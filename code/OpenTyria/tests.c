#pragma once

void expect_parse_u16_equals(const char *input, uint16_t expected)
{
    uint16_t result;
    assert(parse_u16(&result, input, strlen(input), 0));
    assert(result == expected);
}

void test_parse_u16()
{
    uint16_t result;
    expect_parse_u16_equals("0", 0);
    expect_parse_u16_equals("-0", 0);
    expect_parse_u16_equals("+0", 0);
    expect_parse_u16_equals("001", 1);
    expect_parse_u16_equals("0b011", 3);
    expect_parse_u16_equals("0o11", 9);
    expect_parse_u16_equals("0x11", 17);
    expect_parse_u16_equals("00000", 0);
    assert(parse_u16(&result, "0x10000", strlen("0x10000"), 0) == false);
    assert(parse_u16(&result, "0x1", strlen("0x1"), 10) == false);
    assert(parse_u16(&result, "0b0", strlen("0b0"), 10) == false);
}

bool parse_ipv4_cstr(SocketAddr *result, const char *input)
{
    return parse_ipv4(&result->v4, input, strlen(input));
}

bool parse_ipv6_cstr(SocketAddr *result, const char *input)
{
    return parse_ipv6(&result->v6, input, strlen(input));
}

void test_parse_ipv4()
{
    SocketAddr result;
    assert(parse_ipv4_cstr(&result, "1.2.3.4:80") == true);
    assert(parse_ipv4_cstr(&result, "1.2.3.4:65535") == true);
    assert(parse_ipv4_cstr(&result, "1.2.3.4:65536") == false);
    assert(parse_ipv4_cstr(&result, ":65536") == false);
    assert(parse_ipv4_cstr(&result, "1.2.3.4") == false);
}

void test_parse_ipv6()
{
    SocketAddr result;
    assert(parse_ipv6_cstr(&result, "[e9c2:e2e3:ea8b:9f36:e151:9b65:b631:c87d]:80") == true);
    assert(parse_ipv6_cstr(&result, "[e9c2:e2e3:ea8b:9f36:e151:9b65:b631:c87d]:65535") == true);
    assert(parse_ipv6_cstr(&result, "[e9c2:e2e3:ea8b:9f36:e151:9b65:b631:c87d]:65536") == false);
    assert(parse_ipv6_cstr(&result, ":65536") == false);
    assert(parse_ipv6_cstr(&result, "e9c2:e2e3:ea8b:9f36:e151:9b65:b631:c87d:80") == false);
    assert(parse_ipv6_cstr(&result, "e9c2:e2e3:ea8b:9f36:e151:9b65:b631:c87d") == false);
}

void test_webgate_rate_limit()
{
    static WebGateRateLimit limit;
    uint8_t a[16] = {192, 168, 1, 2};
    uint8_t b[16] = {10, 0, 0, 1};
    uint64_t minute = 60 * 1000;
    assert(WebGate_RateLimitHit(&limit, a, 1000, minute) == 0);
    // Again within the minute: limited with the time left.
    assert(WebGate_RateLimitHit(&limit, a, 31000, minute) == 30000);
    // Another address isn't.
    assert(WebGate_RateLimitHit(&limit, b, 31000, minute) == 0);
    assert(WebGate_RateLimitHit(&limit, a, 61000, minute) == 0);

    // Once full the oldest address is forgotten.
    memset(&limit, 0, sizeof(limit));
    for (unsigned idx = 0; idx < WEBGATE_RATE_LIMIT_SLOTS; ++idx) {
        uint8_t ip[16] = {1, 2, (uint8_t)(idx >> 8), (uint8_t)idx};
        assert(WebGate_RateLimitHit(&limit, ip, 1000 + idx, minute) == 0);
    }
    assert(WebGate_RateLimitHit(&limit, a, 2000, minute) == 0);
    uint8_t first[16] = {1, 2, 0, 0};
    assert(WebGate_RateLimitHit(&limit, first, 3000, minute) == 0);
}

static void test_write_file(const char *path, const uint8_t *data, size_t size)
{
    FILE *file = fopen(path, "wb");
    assert(file != NULL);
    assert(fwrite(data, 1, size, file) == size);
    fclose(file);
}

void test_gzip_round_trip()
{
    const char *input = "test_gzip_input.bin";
    const char *packed = "test_gzip_input.bin.gz";
    const char *output = "test_gzip_output.bin";

    // Compressible text with some noise, larger than one chunk.
    size_t size = 3 * DB_BACKUP_CHUNK + 123;
    uint8_t *data = malloc(size);
    assert(data != NULL);
    uint32_t state = 12345;
    for (size_t idx = 0; idx < size; ++idx) {
        state = state * 1103515245 + 12345;
        data[idx] = (idx % 7 == 0) ? (uint8_t)(state >> 16) : (uint8_t)('a' + idx % 26);
    }
    test_write_file(input, data, size);

    assert(Db_GzipFile(input, packed) == 0);
    assert(Db_GunzipFile(packed, output) == 0);

    array_uint8_t result = {0};
    assert(PatchGw_ReadFile(output, &result) == 0);
    assert(result.len == size);
    assert(memcmp(result.ptr, data, size) == 0);
    array_free(&result);

    // A damaged file is refused and leaves no output behind.
    array_uint8_t gz = {0};
    assert(PatchGw_ReadFile(packed, &gz) == 0);
    gz.ptr[gz.len - 6] ^= 0xFF;
    test_write_file(packed, gz.ptr, gz.len);
    array_free(&gz);
    remove(output);
    assert(Db_GunzipFile(packed, output) != 0);
    assert(fopen(output, "rb") == NULL);

    // Not gzip at all.
    assert(Db_GunzipFile(input, output) != 0);

    remove(input);
    remove(packed);
    remove(output);
    free(data);
}

void test_connection_details()
{
    const char *details =
        "# OpenTyria server. Paste this in Servers > Add server.\n"
        "name           = Bob's Server \n"
        "address        = example.org\r\n"
        "generator      = 2\n";
    char value[256];
    assert(Servers_DetailsValue(details, "name", value, sizeof(value)));
    assert(strcmp(value, "Bob's Server") == 0);
    assert(Servers_DetailsValue(details, "address", value, sizeof(value)));
    assert(strcmp(value, "example.org") == 0);
    assert(!Servers_DetailsValue(details, "server_private", value, sizeof(value)));
    // Comments don't count.
    assert(!Servers_DetailsValue("# name = x\n", "name", value, sizeof(value)));
    // "names" isn't "name".
    assert(!Servers_DetailsValue("names = x\n", "name", value, sizeof(value)));

    assert(Servers_IsValidAddress("203.0.113.5"));
    assert(Servers_IsValidAddress("my-host.example.org"));
    assert(!Servers_IsValidAddress(""));
    assert(!Servers_IsValidAddress("host:6112"));
    assert(!Servers_IsValidAddress("two words"));

    int players;
    assert(Servers_ParsePlayers("{\"players\":12}", &players) && players == 12);
    assert(!Servers_ParsePlayers("{\"error\":\"rate limited\"}", &players));
}

void test_http_response()
{
    char ok[] = "HTTP/1.0 200 OK\r\nContent-Type: application/json\r\n\r\n{\"players\":3}";
    HttpResponse response = {0};
    assert(Http_ParseResponse(ok, strlen(ok), &response));
    assert(response.status == 200 && response.retry_after == 0);
    int players;
    assert(Servers_ParsePlayers(response.body, &players) && players == 3);

    char limited[] = "HTTP/1.0 429 Too Many Requests\r\nretry-after: 42\r\n\r\n{}";
    memset(&response, 0, sizeof(response));
    assert(Http_ParseResponse(limited, strlen(limited), &response));
    assert(response.status == 429 && response.retry_after == 42);

    char garbage[] = "SSH-2.0-OpenSSH\r\n";
    assert(!Http_ParseResponse(garbage, strlen(garbage), &response));
}

void test_game_address()
{
    AuthSrv srv = {0};
    AuthConnection conn = {0};
    conn.local_addr.af = AddressFamily_V4;
    uint8_t lan_ip[4] = {192, 168, 1, 10};
    memcpy(conn.local_addr.v4.bytes, lan_ip, 4);

    // On this computer: the address it connected to.
    conn.peer_addr.af = AddressFamily_V4;
    uint8_t loopback[4] = {127, 0, 0, 1};
    memcpy(conn.local_addr.v4.bytes, loopback, 4);
    memcpy(conn.peer_addr.v4.bytes, loopback, 4);
    SocketAddr addr = AuthSrv_GameAddressFor(&srv, &conn);
    assert(memcmp(addr.v4.bytes, loopback, 4) == 0 && addr.v4.port == 6112);

    // On the local network: the LAN address even with a public address.
    memcpy(conn.local_addr.v4.bytes, lan_ip, 4);
    uint8_t lan_peer[4] = {192, 168, 1, 20};
    memcpy(conn.peer_addr.v4.bytes, lan_peer, 4);
    srv.has_public_address = true;
    srv.public_address.af = AddressFamily_V4;
    uint8_t public_ip[4] = {203, 0, 113, 5};
    memcpy(srv.public_address.v4.bytes, public_ip, 4);
    addr = AuthSrv_GameAddressFor(&srv, &conn);
    assert(memcmp(addr.v4.bytes, lan_ip, 4) == 0);

    // From the internet: the public address.
    uint8_t remote_peer[4] = {198, 51, 100, 7};
    memcpy(conn.peer_addr.v4.bytes, remote_peer, 4);
    addr = AuthSrv_GameAddressFor(&srv, &conn);
    assert(memcmp(addr.v4.bytes, public_ip, 4) == 0);

    // No public address known: the address it connected to.
    srv.has_public_address = false;
    addr = AuthSrv_GameAddressFor(&srv, &conn);
    assert(memcmp(addr.v4.bytes, lan_ip, 4) == 0);
}

// Each entry into an explorable area gets its own instance and the instance
// closes when its last player leaves. A second character once joined the 490
// of the first one where the chest was already open.
void test_explorable_instances()
{
    AuthSrv srv = {0};
    GmDistrict outpost = {0};
    outpost.map_id = 544;
    outpost.map_type = MapType_MainTown;
    GmDistrict explorable = {0};
    explorable.map_id = 490;
    explorable.map_type = MapType_MainExplorable;

    AuthSrvCtrl_AddGameSrvMetadata(&srv, 1)->district = outpost;
    AuthSrvCtrl_AddGameSrvMetadata(&srv, 2)->district = explorable;

    size_t idx;
    assert(AuthSrvCtrl_FindCompatibleGameSrv(&srv, outpost, &idx) == ERR_OK && srv.games[idx].server_id == 1);
    assert(AuthSrvCtrl_FindCompatibleGameSrv(&srv, explorable, &idx) != ERR_OK);

    // A player is still on the instance.
    GmUuid account_id = {0};
    account_id.time_low = 1;
    AuthSrv_AddConnectedAccount(&srv, account_id)->current_server_id = 2;
    CtrlConnection conn = {0};
    conn.server_id = 2;
    conn.token = 7;
    AuthSrvCtrl_CloseInstanceIfEmpty(&srv, &conn);
    assert(AuthSrvCtrl_GetGameSrvMetadata(&srv, 2) != NULL);
    assert(srv.objects_to_remove.len == 0);

    // It left for the outpost.
    AuthSrv_GetAccount(&srv, account_id)->current_server_id = 1;
    AuthSrvCtrl_CloseInstanceIfEmpty(&srv, &conn);
    assert(AuthSrvCtrl_GetGameSrvMetadata(&srv, 2) == NULL);
    assert(srv.objects_to_remove.len == 1 && srv.objects_to_remove.ptr[0] == 7);

    // An outpost stays open.
    conn.server_id = 1;
    AuthSrv_GetAccount(&srv, account_id)->current_server_id = 0;
    AuthSrvCtrl_CloseInstanceIfEmpty(&srv, &conn);
    assert(AuthSrvCtrl_GetGameSrvMetadata(&srv, 1) != NULL);

    array_free(&srv.objects_to_remove);
    stbds_hmfree(srv.accounts);
    stbds_hmfree(srv.games);
}

// An agent walks through every waypoint a world tick reaches. The escort of
// 490 walked past the waypoints of the gate's bridge (20 to 70 units apart)
// in a 509 ms tick and then away from them without an end. The waypoints and
// the ticks are the ones of that session.
// The path finding off the paths and with a closed door on two planes of
// one trapezoid each and without portals. Plane 0 is slanted: the old
// IsPointInTrap took its cross products from the origin and put points left
// of its left side inside it.
void test_path_off_mesh_and_doors()
{
    static GmPathContext path;
    memset(&path, 0, sizeof(path));
    static PathTrapezoid traps[2];
    static Node sinks[2];
    static Node empty_sink;
    static Node above[2], below[2], left[2], right[2];
    empty_sink.type = NodeType_Sink;
    // Plane 1 is right of plane 0.
    static const float offsets[] = {0.f, 2000.f};
    array_resize(&path.static_data.planes, 2);
    memset(path.static_data.planes.ptr, 0, 2 * sizeof(PathPlane));
    for (uint32_t idx = 0; idx < 2; ++idx) {
        // Bottom from 1000 to 1200, top from 1100 to 1300, y from 0 to 100.
        traps[idx] = (PathTrapezoid) {
            .trap_id = idx, .portal_left = UINT16_MAX, .portal_right = UINT16_MAX,
            .yt = 100.f, .yb = 0.f,
            .xtl = 1100.f + offsets[idx], .xtr = 1300.f + offsets[idx],
            .xbl = 1000.f + offsets[idx], .xbr = 1200.f + offsets[idx],
        };
        sinks[idx].type = NodeType_Sink;
        sinks[idx].sink_node.trap = &traps[idx];
        // The search tree of a real plane sends what is off its paths to a
        // sink without a trapezoid: above the top, below the bottom, left of
        // the left side and right of the right side. An X node sends what is
        // right of its direction to `left`.
        above[idx].type = NodeType_YNode;
        above[idx].ynode.pos = (Vec2f) {0.f, traps[idx].yt};
        above[idx].ynode.above = &empty_sink;
        above[idx].ynode.bellow = &below[idx];
        below[idx].type = NodeType_YNode;
        below[idx].ynode.pos = (Vec2f) {0.f, traps[idx].yb};
        below[idx].ynode.above = &left[idx];
        below[idx].ynode.bellow = &empty_sink;
        left[idx].type = NodeType_XNode;
        left[idx].xnode.pos = (Vec2f) {traps[idx].xbl, traps[idx].yb};
        left[idx].xnode.dir = (Vec2f) {traps[idx].xtl - traps[idx].xbl, traps[idx].yt - traps[idx].yb};
        left[idx].xnode.left = &right[idx];
        left[idx].xnode.right = &empty_sink;
        right[idx].type = NodeType_XNode;
        right[idx].xnode.pos = (Vec2f) {traps[idx].xbr, traps[idx].yb};
        right[idx].xnode.dir = (Vec2f) {traps[idx].xtr - traps[idx].xbr, traps[idx].yt - traps[idx].yb};
        right[idx].xnode.left = &empty_sink;
        right[idx].xnode.right = &sinks[idx];
        PathPlane *plane = &path.static_data.planes.ptr[idx];
        plane->plane_id = (uint16_t)idx;
        plane->trapezoids.ptr = &traps[idx];
        plane->trapezoids.len = 1;
        plane->root_node = &above[idx];
    }
    path.static_data.traps_count = 2;

    assert(IsPointInTrap((GmPos) {1100.f, 50.f, 0}, &traps[0]));
    assert(!IsPointInTrap((GmPos) {1010.f, 90.f, 0}, &traps[0]));
    assert(!IsPointInTrap((GmPos) {1290.f, 10.f, 0}, &traps[0]));

    // A point off the paths snaps into the closest trapezoid.
    GmPos pos = {900.f, 50.f, 0};
    assert(PathSnapToMesh(&path, &pos) == &traps[0] && pos.plane == 0);
    // The closest point is the bottom left corner (1000, 0) moved inside.
    assert(IsPointInTrap(pos, &traps[0]) && pos.x < 1020.f && pos.y < 20.f);

    // A click off the paths goes to the closest point of the trapezoid
    // rather than straight to the click.
    WaypointArray waypoints = {0};
    GmPos src = {1100.f, 50.f, 0};
    assert(PathFinding(&path, src, (GmPos) {1100.f, 400.f, 0}, &waypoints));
    assert(waypoints.len == 1 && IsPointInTrap(waypoints.ptr[0].pos, &traps[0]));
    assert(waypoints.ptr[0].pos.y > 90.f);

    // A blocked plane (a closed door) isn't walkable and nothing snaps into
    // it.
    PathSetPlaneBlocked(&path, 1, true);
    assert(PathIsPlaneBlocked(&path, 1) && !PathIsPlaneBlocked(&path, 0));
    pos = (GmPos) {3150.f, 50.f, 1};
    assert(PathFindTrapezoidAnyPlane(&path, &pos) == &traps[1]);
    assert(PathFindWalkableTrapezoid(&path, &pos) == NULL);
    assert(PathSnapToMesh(&path, &pos) == &traps[0] && pos.plane == 0);
    PathSetPlaneBlocked(&path, 1, false);
    pos = (GmPos) {3150.f, 50.f, 1};
    assert(PathFindWalkableTrapezoid(&path, &pos) == &traps[1]);

    // A keyboard move stops at the edge of the paths rather than going
    // through the wall (Chahbek Village (544) at (4750, -4795)). It doesn't
    // jump the gap to plane 1. A player off the paths goes on until it's on
    // them.
    static GameSrv srv;
    memset(&srv, 0, sizeof(srv));
    srv.map_context.path = path;
    GmAgent agent = {0};
    agent.position = (GmPos) {1100.f, 50.f, 0};
    GmPos point = GameSrv_KeyboardMovePoint(&srv, &agent, (Vec2f) {0.f, 765.f});
    assert(point.x == 1100.f && 90.f <= point.y && point.y <= 100.f);
    point = GameSrv_KeyboardMovePoint(&srv, &agent, (Vec2f) {2000.f, 0.f});
    assert(point.plane == 0 && 1230.f <= point.x && point.x <= 1250.f);
    point = GameSrv_KeyboardMovePoint(&srv, &agent, (Vec2f) {0.f, -40.f});
    assert(point.x == 1100.f && point.y == 10.f);
    agent.position = (GmPos) {900.f, 50.f, 0};
    point = GameSrv_KeyboardMovePoint(&srv, &agent, (Vec2f) {300.f, 0.f});
    assert(point.x == 1200.f && point.y == 50.f);
    // The client slid along the wall to just outside the right side of plane
    // 0 (1250 at y = 50). The move stops at the side rather than going on
    // past the wall until the line is on plane 1 (Chahbek Village (544) at
    // (4146.30, -5236.11)).
    agent.position = (GmPos) {1258.f, 50.f, 0};
    point = GameSrv_KeyboardMovePoint(&srv, &agent, (Vec2f) {2000.f, 0.f});
    assert(point.plane == 0 && IsPointInTrap(point, &traps[0]) && 1240.f <= point.x);
    path = srv.map_context.path;

    array_free(&waypoints);
    array_free(&path.blocked_planes);
    array_free(&path.nodes);
    array_free(&path.prioq);
    array_free(&path.steps);
    array_free(&path.static_data.planes);
}

void test_agent_waypoints()
{
    static GameSrv srv;
    memset(&srv, 0, sizeof(srv));
    GmAgent agent = {0};
    agent.agent_id = 1;
    agent.speed_base = 288.f;
    agent.position = (GmPos) {.x = 8872.f, .y = 4871.f, .plane = 0};
    static const float points[][3] = {
        {8873.36f, 4804.92f, 37}, {8873.71f, 4787.97f, 38}, {8875.19f, 4716.25f, 37},
        {8875.62f, 4695.79f, 0}, {8894.18f, 3796.00f, 6}, {8902.84f, 3376.34f, 6},
    };
    for (size_t idx = 0; idx < ARRAY_SIZE(points); ++idx) {
        Waypoint *waypoint = array_push(&agent.waypoints, 1);
        waypoint->pos = (GmPos) {.x = points[idx][0], .y = points[idx][1], .plane = (uint16_t)points[idx][2]};
    }
    GameSrv_UpdateAgentDestination(&srv, &agent, agent.waypoints.ptr[agent.waypoint_idx++].pos);
    static const int64_t ticks[] = {509, 96, 112, 99, 21, 129, 278, 508};
    for (size_t idx = 0; idx < 200 && agent.speed != 0.f; ++idx) {
        int64_t ms = ticks[idx % ARRAY_SIZE(ticks)];
        srv.current_frame_time += ms;
        srv.last_world_tick = srv.current_frame_time;
        GameSrv_UpdateAgentMovement(&srv, &agent, (float)ms / 1000.f);
    }
    assert(agent.speed == 0.f && agent.position.plane == 6);
    assert(agent.position.x == 8902.84f && agent.position.y == 3376.34f);

    // A waypoint where the agent stands keeps its direction.
    agent.direction = (Vec2f) {1.f, 0.f};
    GameSrv_UpdateAgentDestination(&srv, &agent, agent.position);
    assert(agent.direction.x == 1.f && agent.direction.y == 0.f);
    array_free(&agent.waypoints);
}

static int64_t test_query_int(sqlite3 *conn, const char *sql)
{
    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(conn, sql, -1, &stmt, NULL);
    assert(err == SQLITE_OK);
    err = sqlite3_step(stmt);
    assert(err == SQLITE_ROW);
    int64_t result = sqlite3_column_int64(stmt, 0);
    sqlite3_finalize(stmt);
    return result;
}

void test_db_logs()
{
    const char *path = "test_logs.db";
    remove(path);

    sqlite3 *conn;
    int err = sqlite3_open(path, &conn);
    assert(err == SQLITE_OK);
    char *sql;
    err = DbMigrate_LoadSql(4, &sql);
    assert(err == 0);
    err = sqlite3_exec(conn, sql, NULL, NULL, NULL);
    assert(err == SQLITE_OK);
    free(sql);

    DbLogs_Init(path);
    // Queued while disabled and written once enabled.
    DbLogs_Push(LOG_INFO, "[2026-11-26T10:00:00.123]  info: Hello: world");
    DbLogs_Push(LOG_ERROR, "no prefix");
    DbLogs_Flush();
    assert(test_query_int(conn, "SELECT COUNT(*) FROM logs;") == 0);

    DbLogs_SetEnabled(true);
    DbLogs_Flush();
    assert(test_query_int(conn, "SELECT COUNT(*) FROM logs;") == 2);
    assert(test_query_int(conn,
        "SELECT COUNT(*) FROM logs WHERE logged_at = '2026-11-26T10:00:00.123' "
        "AND level = 'info' AND message = 'Hello: world';") == 1);
    assert(test_query_int(conn,
        "SELECT COUNT(*) FROM logs WHERE logged_at LIKE '____-__-__T__:__:__.___' "
        "AND level = 'error' AND message = 'no prefix';") == 1);

    // The line still queued is dropped too.
    DbLogs_Push(LOG_WARN, "[2026-11-26T10:00:01.000]  warn: queued");
    err = DbLogs_Clear();
    assert(err == 0);
    assert(test_query_int(conn, "SELECT COUNT(*) FROM logs;") == 0);

    // Lines queued after the clear are written by the last flush.
    DbLogs_Push(LOG_INFO, "[2026-11-26T10:00:02.000]  info: after the clear");
    DbLogs_Shutdown();
    assert(test_query_int(conn, "SELECT COUNT(*) FROM logs;") == 1);
    assert(test_query_int(conn, "SELECT COUNT(*) FROM logs WHERE message = 'after the clear';") == 1);

    sqlite3_close(conn);
    remove(path);
}

void test_always_show_login_message()
{
    const char *path = "test_settings.db";
    remove(path);

    Database database = {0};
    int err = sqlite3_open(path, &database.conn);
    assert(err == SQLITE_OK);
    char *sql;
    err = DbMigrate_LoadSql(2, &sql);
    assert(err == 0);
    err = sqlite3_exec(database.conn, sql, NULL, NULL, NULL);
    assert(err == SQLITE_OK);
    free(sql);

    // Off until it's set.
    assert(!Db_AlwaysShowLoginMessage(&database));
    err = Db_SetSetting(path, DB_SETTING_ALWAYS_SHOW_LOGIN_MESSAGE, "1");
    assert(err == 0);
    assert(Db_AlwaysShowLoginMessage(&database));
    err = Db_SetSetting(path, DB_SETTING_ALWAYS_SHOW_LOGIN_MESSAGE, "0");
    assert(err == 0);
    assert(!Db_AlwaysShowLoginMessage(&database));

    sqlite3_close(database.conn);
    remove(path);
}

static int test_blob_length(Database *database, const char *column)
{
    char sql[128];
    stbsp_snprintf(sql, sizeof(sql), "SELECT length(%s) FROM characters;", column);
    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(database->conn, sql, -1, &stmt, NULL);
    assert(err == SQLITE_OK);
    err = sqlite3_step(stmt);
    assert(err == SQLITE_ROW);
    int length = sqlite3_column_type(stmt, 0) == SQLITE_NULL ? -1 : sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return length;
}

// A new character's bitmaps are saved at their real size and read back unchanged
// along with its mode flags.
void test_bitmap_helpers()
{
    Bitmap256 bm = {0};
    assert(bitmap_length(bm) == 0);

    // Setting a bit keeps the other bits of the same word.
    bitmap_set_bit(bm, 4);
    bitmap_set_bit(bm, 5);
    assert(bm.bitmap[0] == 0x30);
    assert(bitmap_length(bm) == 1);

    bitmap_set_bit(bm, 255);
    assert(bitmap_test_bit(bm, 255));
    assert(bitmap_length(bm) == 8);

    // Clearing a bit keeps the other bits of the same word.
    bitmap_clear_bit(bm, 4);
    assert(bm.bitmap[0] == 0x20);

    // Out of range bits read as cleared.
    assert(!bitmap_test_bit(bm, 256));
    assert(!bitmap_test_bit(bm, 1000));

    bitmap_clear(bm);
    assert(bitmap_length(bm) == 0);
}

void test_db_character_bitmaps()
{
    const char *path = "test_characters.db";
    remove(path);

    sqlite3 *conn;
    int err = sqlite3_open(path, &conn);
    assert(err == SQLITE_OK);
    // The characters table, its mode_flags and entered_game columns, the
    // larger map bitmaps and the columns of the items Db_Open prepares.
    static const unsigned versions[] = {1, 5, 6, 7, 9};
    for (size_t idx = 0; idx < ARRAY_SIZE(versions); ++idx) {
        char *sql;
        err = DbMigrate_LoadSql(versions[idx], &sql);
        assert(err == 0);
        err = sqlite3_exec(conn, sql, NULL, NULL, NULL);
        assert(err == SQLITE_OK);
        free(sql);
    }
    sqlite3_close(conn);

    Database database;
    err = Db_Open(&database, path);
    assert(err == 0);

    DbCharacter character = {0};
    character.char_id.time_low = 1;
    character.account_id.time_low = 2;
    bitmap_set_bit(character.unlocked_skills, 0);
    bitmap_set_bit(character.unlocked_skills, 1023);
    bitmap_set_bit(character.unlocked_maps, 148);
    bitmap_set_bit(character.unlocked_maps, 897);
    bitmap_set_bit(character.completed_missions_nm, 1);
    bitmap_set_bit(character.completed_bonuses_nm, 2);
    bitmap_set_bit(character.completed_missions_hm, 3);
    bitmap_set_bit(character.completed_bonuses_hm, 255);
    character.mode_flags = CharModeFlags_ReforgedMode | CharModeFlags_MelandrusAccord;

    static const uint16_t name[] = {'T', 'e', 's', 't'};
    err = Db_CreateCharacter(&database, &character, ARRAY_SIZE(name), name);
    assert(err == 0);

    assert(test_blob_length(&database, "unlocked_skills") == (int)sizeof(character.unlocked_skills));
    assert(test_blob_length(&database, "unlocked_maps") == (int)sizeof(character.unlocked_maps));
    assert(test_blob_length(&database, "completed_missions_nm") == (int)sizeof(character.completed_missions_nm));
    assert(test_blob_length(&database, "completed_bonuses_nm") == (int)sizeof(character.completed_bonuses_nm));
    assert(test_blob_length(&database, "completed_missions_hm") == (int)sizeof(character.completed_missions_hm));
    assert(test_blob_length(&database, "completed_bonuses_hm") == (int)sizeof(character.completed_bonuses_hm));

    DbCharacter loaded;
    memset(&loaded, 0xAB, sizeof(loaded));
    err = Db_GetCharacter(&database, character.account_id, character.char_id, &loaded);
    assert(err == 0);
    assert(memcmp(&loaded.unlocked_skills, &character.unlocked_skills, sizeof(character.unlocked_skills)) == 0);
    assert(memcmp(&loaded.unlocked_maps, &character.unlocked_maps, sizeof(character.unlocked_maps)) == 0);
    assert(memcmp(&loaded.completed_missions_nm, &character.completed_missions_nm, sizeof(character.completed_missions_nm)) == 0);
    assert(memcmp(&loaded.completed_bonuses_nm, &character.completed_bonuses_nm, sizeof(character.completed_bonuses_nm)) == 0);
    assert(memcmp(&loaded.completed_missions_hm, &character.completed_missions_hm, sizeof(character.completed_missions_hm)) == 0);
    assert(memcmp(&loaded.completed_bonuses_hm, &character.completed_bonuses_hm, sizeof(character.completed_bonuses_hm)) == 0);
    assert(loaded.mode_flags == character.mode_flags);
    assert(loaded.entered_game == 0);

    // Every bit set above is still set and the bits around them aren't.
    assert(bitmap_test_bit(loaded.unlocked_skills, 0));
    assert(bitmap_test_bit(loaded.unlocked_skills, 1023));
    assert(!bitmap_test_bit(loaded.unlocked_skills, 1));
    assert(bitmap_length(loaded.unlocked_skills) == 32);
    assert(bitmap_test_bit(loaded.unlocked_maps, 148));
    assert(bitmap_test_bit(loaded.unlocked_maps, 897));
    assert(bitmap_length(loaded.unlocked_maps) == 29);
    assert(bitmap_length(loaded.completed_missions_nm) == 1);
    assert(bitmap_length(loaded.completed_bonuses_hm) == 8);

    err = Db_SetCharacterEnteredGame(&database, character.account_id, character.char_id);
    assert(err == 0);
    err = Db_GetCharacter(&database, character.account_id, character.char_id, &loaded);
    assert(err == 0);
    assert(loaded.entered_game == 1);

    Db_Close(&database);
    remove(path);
}

// Returns the 0 terminated content of `path` or NULL if it can't be read.
static char* test_read_file(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return NULL;
    }
    array_char_t content = {0};
    char buffer[4096];
    size_t count;
    while ((count = fread(buffer, 1, sizeof(buffer), file)) != 0) {
        memcpy(array_push(&content, count), buffer, count);
    }
    fclose(file);
    *array_push(&content, 1) = 0;
    return content.ptr;
}

// Parses "NNNN_description.sql".
static bool test_parse_migration_name(const char *name, unsigned *version)
{
    size_t len = strlen(name);
    if (len < 4 + 1 + 1 + 4 || name[4] != '_' || strcmp(name + len - 4, ".sql") != 0) {
        return false;
    }
    for (size_t idx = 0; idx < 4; ++idx) {
        if (name[idx] < '0' || '9' < name[idx]) {
            return false;
        }
    }
    *version = (unsigned)strtoul(name, NULL, 10);
    return *version != 0;
}

static void test_check_migration_file(const char *name, const char *rc)
{
    unsigned version;
    if (!test_parse_migration_name(name, &version)) {
        return;
    }

    // In DbMigrations.h with the same content as the file.
    char path[512];
    stbsp_snprintf(path, sizeof(path), "db/%s", name);
    char *expected = test_read_file(path);
    assert(expected != NULL);
    char *embedded;
    if (DbMigrate_LoadSql(version, &embedded) != 0) {
        fprintf(stderr, "%s is missing from launcher/DbMigrations.h\n", path);
        assert(!"migration missing from DbMigrations.h");
    }
    assert(strcmp(expected, embedded) == 0);
    free(embedded);
    free(expected);

    // And in OpenTyria.rc with the right ID.
    char line[512];
    stbsp_snprintf(line, sizeof(line), "%u RCDATA \"../../../db/%s\"", DB_MIGRATION_RES_BASE + version, name);
    if (strstr(rc, line) == NULL) {
        fprintf(stderr, "'%s' is missing from win32/OpenTyria.rc\n", line);
        assert(!"migration missing from OpenTyria.rc");
    }
}

// Every `db/NNNN_*.sql` is built into the executable. Run from the repository
// root like the other tests.
void test_db_migrations_embedded()
{
    char *rc = test_read_file("code/OpenTyria/win32/OpenTyria.rc");
    assert(rc != NULL);

    size_t files = 0;
#if PLATFORM_WINDOWS
    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA("db\\*.sql", &data);
    assert(handle != INVALID_HANDLE_VALUE);
    do {
        test_check_migration_file(data.cFileName, rc);
        ++files;
    } while (FindNextFileA(handle, &data));
    FindClose(handle);
#else
    DIR *handle = opendir("db");
    assert(handle != NULL);
    struct dirent *entry;
    while ((entry = readdir(handle)) != NULL) {
        test_check_migration_file(entry->d_name, rc);
        ++files;
    }
    closedir(handle);
#endif
    free(rc);

    static DbMigrationList list;
    assert(DbMigrate_List(&list) == 0);
    assert(list.count != 0 && files != 0);
}

// The fields of `data` as MsgDump_Fields writes them.
static void test_expect_fields(const MsgFormat *format, const uint8_t *data, size_t size, MsgLayout layout, bool ok, const char *expected)
{
    array_char_t out = {0};
    bool ret = MsgDump_Fields(&out, format, data, size, layout);
    *array_push(&out, 1) = 0;
    if (ret != ok || strcmp(out.ptr, expected) != 0) {
        fprintf(stderr, "got      %s (%d)\nexpected %s (%d)\n", out.ptr, (int)ret, expected, (int)ok);
        assert(!"unexpected message fields");
    }
    array_free(&out);
}

void test_msgdump()
{
    // AUTH_SMSG_CHARACTER_INFO: dword, blob 16, dword, string 20, array8 64.
    const MsgFormat *format = MsgFormats_Get(MsgChannel_Auth, false, AUTH_SMSG_CHARACTER_INFO);
    assert(format != NULL && format->header == AUTH_SMSG_CHARACTER_INFO);
    const char *expected =
        "[{\"t\":\"dword\",\"v\":3},{\"t\":\"blob\",\"v\":\"000102030405060708090A0B0C0D0E0F\"},"
        "{\"t\":\"dword\",\"v\":5},{\"t\":\"string\",\"v\":\"H\\\"\\u00E9\"},"
        "{\"t\":\"array8\",\"n\":3,\"v\":\"AABBCC\"}]";

    // As it's sent, unpacked the way the server reads it.
    uint8_t wire[] = {
        0x07, 0x00,
        0x03, 0x00, 0x00, 0x00,
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
        0x05, 0x00, 0x00, 0x00,
        0x03, 0x00, 'H', 0x00, '"', 0x00, 0xE9, 0x00,
        0x03, 0x00, 0xAA, 0xBB, 0xCC,
    };
    static uint8_t unpacked[MSG_MAX_BUFFER_SIZE];
    size_t consumed;
    assert(unpack_msg(*format, &consumed, wire, sizeof(wire), unpacked, sizeof(unpacked)) == 0);
    assert(consumed == sizeof(wire));
    test_expect_fields(format, unpacked, format->unpack_size, MsgLayout_Unpacked, true, expected);

    // As the client holds it: 4 bytes header, aligned fields, the string
    // without a count. Offsets checked against an official trace.
    static uint8_t client[136];
    memset(client, 0xCD, sizeof(client));
    le32enc(&client[0], AUTH_SMSG_CHARACTER_INFO);
    le32enc(&client[4], 3);
    for (int idx = 0; idx < 16; ++idx) {
        client[8 + idx] = (uint8_t)idx;
    }
    le32enc(&client[24], 5);
    le16enc(&client[28], 'H');
    le16enc(&client[30], '"');
    le16enc(&client[32], 0xE9);
    le16enc(&client[34], 0);
    le32enc(&client[68], 3);
    client[72] = 0xAA;
    client[73] = 0xBB;
    client[74] = 0xCC;
    test_expect_fields(format, client, sizeof(client), MsgLayout_Client, true, expected);

    // The size seen in the official trace.
    assert(MsgDump_ClientSize(format) == sizeof(client));

    // The data ends in the string: the fields before it are still written.
    test_expect_fields(format, client, 40, MsgLayout_Client, false,
        "[{\"t\":\"dword\",\"v\":3},{\"t\":\"blob\",\"v\":\"000102030405060708090A0B0C0D0E0F\"},"
        "{\"t\":\"dword\",\"v\":5}]");

    // GAME_SMSG 26: word, then a struct of one dword repeated up to 64 times.
    format = MsgFormats_Get(MsgChannel_Game, false, 26);
    assert(format != NULL && format->fields[2].type == TYPE_NESTED_STRUCT);
    uint8_t nested[2 + 2 + 4 + 2 * 4] = {0};
    le16enc(&nested[0], 26);
    le16enc(&nested[2], 9);
    le32enc(&nested[4], 2);
    le32enc(&nested[8], 10);
    le32enc(&nested[12], 11);
    test_expect_fields(format, nested, sizeof(nested), MsgLayout_Unpacked, true,
        "[{\"t\":\"word\",\"v\":9},{\"t\":\"nested\",\"n\":2,\"v\":[[{\"t\":\"dword\",\"v\":10}],[{\"t\":\"dword\",\"v\":11}]]}]");

    // AUTH_SMSG 26: dword, then a struct of two bytes repeated up to 11
    // times. The client keeps every byte in 4 bytes.
    format = MsgFormats_Get(MsgChannel_Auth, false, 26);
    assert(format != NULL && format->fields[2].type == TYPE_NESTED_STRUCT);
    assert(MsgDump_ClientSize(format) == 4 + 4 + 4 + 11 * 8);
    uint8_t bytes[4 + 4 + 4 + 2 * 8];
    memset(bytes, 0xCD, sizeof(bytes));
    le32enc(&bytes[0], 26);
    le32enc(&bytes[4], 7);
    le32enc(&bytes[8], 2);
    bytes[12] = 1;
    bytes[16] = 2;
    bytes[20] = 3;
    bytes[24] = 4;
    test_expect_fields(format, bytes, sizeof(bytes), MsgLayout_Client, true,
        "[{\"t\":\"dword\",\"v\":7},{\"t\":\"nested\",\"n\":2,\"v\":"
        "[[{\"t\":\"byte\",\"v\":1},{\"t\":\"byte\",\"v\":2}],[{\"t\":\"byte\",\"v\":3},{\"t\":\"byte\",\"v\":4}]]}]");
}

// msgnames.h has every name in opcodes.h. Regenerate it with
// `OpenTyria gen-msgnames -o code/OpenTyria/msgnames.h` when this fails.
void test_msgnames()
{
    FILE *file = fopen("code/OpenTyria/opcodes.h", "rb");
    assert(file != NULL);
    size_t checked = 0;
    char line[1024];
    while (fgets(line, sizeof(line), file) != NULL) {
        char name[256], mask[256];
        unsigned id;
        if (sscanf(line, "#define %255s (%255[A-Z_] | 0x%x)", name, mask, &id) != 3) {
            continue;
        }
        MsgChannel channel = strncmp(name, "AUTH_", 5) == 0 ? MsgChannel_Auth : MsgChannel_Game;
        bool from_client = strstr(name, "_CMSG_") != NULL;
        const char *found = MsgNames_Get(channel, from_client, id);
        // Two names can share an id. The last one is kept.
        if (found == NULL || (strcmp(found, name) != 0 && strcmp(found, "GAME_SMSG_SKILL_ACTIVATED") != 0)) {
            fprintf(stderr, "%s (%u) is '%s' in msgnames.h\n", name, id, found ? found : "(missing)");
            assert(!"msgnames.h is out of date");
        }
        ++checked;
    }
    fclose(file);
    assert(checked > 300);
}

void test_msgtrace()
{
    const char *path = "test_msgtrace.jsonl";
    remove(path);
    assert(MsgTrace_Start(path) == 0);
    assert(MsgTrace_IsRunning());

    const MsgFormat *format = MsgFormats_Get(MsgChannel_Auth, true, 53);
    assert(format != NULL);
    uint8_t wire[] = { 0x35, 0x80, 0x02, 0x00, 0x00, 0x00 };
    static uint8_t unpacked[MSG_MAX_BUFFER_SIZE];
    size_t consumed;
    assert(unpack_msg(*format, &consumed, wire, sizeof(wire), unpacked, sizeof(unpacked)) == 0);
    MsgTrace_Log(MsgChannel_Auth, true, 0, 7, format, unpacked, format->unpack_size, wire, sizeof(wire));
    MsgTrace_Stop();
    assert(!MsgTrace_IsRunning());
    // Dropped once the trace stopped.
    MsgTrace_Log(MsgChannel_Auth, true, 0, 7, format, unpacked, format->unpack_size, wire, sizeof(wire));

    char *content = test_read_file(path);
    assert(content != NULL);
    const char *expected =
        "\"src\":\"server\",\"client\":\"patched\",\"hook\":\"send\",\"channel\":\"auth\",\"srv\":0,\"conn\":7,\"header\":53,"
        "\"name\":\"AUTH_CMSG_ASK_SERVER_RESPONSE\",\"fields\":[{\"t\":\"dword\",\"v\":2}],\"wire\":\"358002000000\"}\n";
    assert(strncmp(content, "{\"time\":\"", 9) == 0);
    char *rest = strstr(content, "\"src\"");
    assert(rest != NULL && strcmp(rest, expected) == 0);
    free(content);
    remove(path);
}

void test_msgpack_nested_struct()
{
    // GAME_SMSG_CREATE_NAMED_ITEM ends with a nested struct of one dword
    // (the modifiers). Every element has to keep its own place.
    MsgFormat format = GAME_SMSG_FORMATS[GAME_SMSG_CREATE_NAMED_ITEM & ~GAME_SMSG_MASK];
    assert(format.unpack_size == sizeof(GameSrv_CreateNamedItem));

    GameSrv_CreateNamedItem item = {0};
    item.header = (uint16_t)format.header;
    item.item_id = 42;
    item.n_name = 2;
    item.name[0] = 'A';
    item.name[1] = 'B';
    item.n_modifiers = 3;
    item.modifiers[0] = 0x11111111;
    item.modifiers[1] = 0x22222222;
    item.modifiers[2] = 0x33333333;

    static uint8_t wire[MSG_MAX_BUFFER_SIZE];
    size_t written;
    assert(pack_msg(format, &written, (const uint8_t *)&item, sizeof(item), wire, sizeof(wire)) == 0);

    // header 2, fixed fields 31, name 2 + 4, count 1, modifiers 12.
    assert(written == 2 + 31 + 6 + 1 + 12);
    const uint8_t *mods = &wire[written - 13];
    assert(mods[0] == 3);
    assert(le32dec(&mods[1]) == 0x11111111);
    assert(le32dec(&mods[5]) == 0x22222222);
    assert(le32dec(&mods[9]) == 0x33333333);

    static uint8_t unpacked[MSG_MAX_BUFFER_SIZE];
    size_t consumed;
    assert(unpack_msg(format, &consumed, wire, written, unpacked, sizeof(unpacked)) == 0);
    assert(consumed == written);
    assert(memcmp(unpacked, &item, sizeof(item)) == 0);
}

static GmMapManifest* test_load_embedded_manifest(uint32_t map_id)
{
    slice_uint8_t data;
    assert(GmMapManifest_GetEmbedded(map_id, &data));
    GmMapManifest *manifest;
    char error[256];
    if (GmMapManifest_Parse((const char *)data.ptr, data.len, &manifest, error, sizeof(error)) != 0) {
        fprintf(stderr, "The built-in manifest of map %u is invalid: %s\n", (unsigned)map_id, error);
        assert(!"invalid built-in manifest");
    }
    return manifest;
}

static void test_check_manifest_file(const char *name, const char *rc)
{
    size_t len = strlen(name);
    if (len < 6 || strcmp(name + len - 5, ".json") != 0) {
        return;
    }
    char *end;
    unsigned long map_id = strtoul(name, &end, 10);
    assert(end == name + len - 5 && "a file in data/maps/ isn't named <map id>.json");

    // Built in with the same content.
    char path[512];
    stbsp_snprintf(path, sizeof(path), "data/maps/%s", name);
    char *expected = test_read_file(path);
    assert(expected != NULL);
    slice_uint8_t embedded;
    if (!GmMapManifest_GetEmbedded((uint32_t)map_id, &embedded)) {
        fprintf(stderr, "%s is missing from GmMapManifests.h\n", path);
        assert(!"manifest missing from GmMapManifests.h");
    }
    assert(embedded.len == strlen(expected) && memcmp(embedded.ptr, expected, embedded.len) == 0);

    // Writing what was read gives the file back so the mapper and the server
    // agree on every field.
    GmMapManifest *manifest = test_load_embedded_manifest((uint32_t)map_id);
    assert((unsigned long)manifest->config.map_id == map_id);
    char *written = NULL;
    GmMapManifest_Write(&written, manifest);
    if (stbds_arrlenu(written) != embedded.len || memcmp(written, embedded.ptr, embedded.len) != 0) {
        // What the writer gives to compare with the file.
        char written_path[512];
        stbsp_snprintf(written_path, sizeof(written_path), "build/written-%s", name);
        FILE *file = fopen(written_path, "wb");
        if (file != NULL) {
            fwrite(written, 1, stbds_arrlenu(written), file);
            fclose(file);
        }
        fprintf(stderr, "%s doesn't read back the same (the writer gives %s). Rewrite it with `Mapper gen-map-population`.\n",
            path, written_path);
        assert(!"manifest doesn't round trip");
    }
    stbds_arrfree(written);
    GmMapManifest_Free(manifest);
    free(expected);

    char line[512];
    stbsp_snprintf(line, sizeof(line), "%lu RCDATA \"../../../data/maps/%s\"", GM_MAP_MANIFEST_RES_BASE + map_id, name);
    if (strstr(rc, line) == NULL) {
        fprintf(stderr, "'%s' is missing from win32/OpenTyria.rc\n", line);
        assert(!"manifest missing from OpenTyria.rc");
    }
}

// Every `data/maps/<map id>.json` is built into the executable and reads
// back the same. Run from the repository root like the other tests.
void test_map_manifests_embedded()
{
    char *rc = test_read_file("code/OpenTyria/win32/OpenTyria.rc");
    assert(rc != NULL);

    size_t files = 0;
#if PLATFORM_WINDOWS
    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA("data\\maps\\*.json", &data);
    assert(handle != INVALID_HANDLE_VALUE);
    do {
        test_check_manifest_file(data.cFileName, rc);
        ++files;
    } while (FindNextFileA(handle, &data));
    FindClose(handle);
#else
    DIR *handle = opendir("data/maps");
    assert(handle != NULL);
    struct dirent *entry;
    while ((entry = readdir(handle)) != NULL) {
        if (strstr(entry->d_name, ".json") != NULL) {
            test_check_manifest_file(entry->d_name, rc);
            ++files;
        }
    }
    closedir(handle);
#endif
    free(rc);

    uint32_t ids[256];
    assert(GmMapManifest_ListEmbedded(ids, ARRAY_SIZE(ids)) == files && files != 0);
}

static void test_expect_invalid_manifest(const char *json, const char *expected_error)
{
    GmMapManifest *manifest = NULL;
    char error[256];
    if (GmMapManifest_Parse(json, strlen(json), &manifest, error, sizeof(error)) == 0) {
        fprintf(stderr, "accepted: %s\n", json);
        assert(!"an invalid manifest was accepted");
    }
    if (strstr(error, expected_error) == NULL) {
        fprintf(stderr, "error '%s' doesn't contain '%s'\n", error, expected_error);
        assert(!"unexpected manifest error");
    }
    assert(manifest == NULL);
}

// A hosted manifest is written by whoever runs the server so the server
// rejects anything that doesn't fit the messages it's sent in.
void test_map_manifest_invalid()
{
    test_expect_invalid_manifest("{", "invalid JSON");
    test_expect_invalid_manifest("[]", "invalid JSON");
    test_expect_invalid_manifest("{\"format\": 2, \"map_id\": 148}", "format: unsupported format");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 1000000}", "map_id: isn't a known map");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"map_file_id\": -1.5}", "map_file_id: expected an integer");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"is_explorable\": 1}", "is_explorable: expected true or false");
    test_expect_invalid_manifest(
        "{\"format\": 1, \"map_id\": 148, \"spawnpoints\": [{\"pos\": [0, 0]}, {\"pos\": [0, 0]}, {\"pos\": [0, 0]},"
        "{\"pos\": [0, 0]}, {\"pos\": [0, 0]}, {\"pos\": [0, 0]}, {\"pos\": [0, 0]}, {\"pos\": [0, 0]}, {\"pos\": [0, 0]},"
        "{\"pos\": [0, 0]}, {\"pos\": [0, 0]}]}", "spawnpoints: has too many elements");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"spawnpoints\": [{\"pos\": [0, 0], \"heading\": 256}]}",
        "spawnpoints[0].heading: expected an integer in range");
    // NPC_UPDATE_PROPERTIES holds 8 code units of name.
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"population\": {\"npcs\": [{\"name\": [1,2,3,4,5,6,7,8,9]}]}}",
        "population.npcs[0].name: has too many elements");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"population\": {\"npcs\": [{\"name\": [65536]}]}}",
        "population.npcs[0].name: expected UTF-16 code units");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"population\": {\"agents\": [{\"model_id\": 5, \"agent_type\": 2, \"position\": [0, 0]}]}}",
        "population.agents[0].model_id: is a gadget model missing from population.gadgets");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"population\": {\"agents\": [{\"position\": [0, 0], \"weapons\": {\"lead\": \"i0\"}}]}}",
        "population.agents[0].lead: names no item of population.items");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"population\": {\"agents\": [{}]}}",
        "population.agents[0].position: expected [x, y] or [x, y, plane]");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"population\": {\"map_objects\": [{\"header\": 271}]}}",
        "population.map_objects[0].header: must be 270 or 273");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"population\": {\"instance_manifest\": [\"0\"]}}",
        "population.instance_manifest: expected a hex string");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"population\": {\"map_objects\": [{\"header\": 270, \"agent\": 0}]}}",
        "population.map_objects[0].agent: names no agent of population.agents");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"story\": {\"on_enter\": [{\"objective_add\": 1}]}}",
        "story.on_enter: names an objective the story doesn't have");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"story\": {\"npcs\": [{\"dialogs\": [{\"do\": [{\"jump\": 1}]}]}]}}",
        "story.npcs[0].dialogs[0].do[0]: expected an object with one known action");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"story\": {\"quests\": [{\"quest_id\": 1}], "
        "\"npcs\": [{\"dialogs\": [{\"do\": [{\"quest_stage\": [1, 1]}]}]}]}}",
        "story.npcs[0].dialogs[0].do: names a quest stage the story doesn't have");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"story\": {\"quests\": [{\"quest_id\": 1, "
        "\"stages\": [{\"open\": [61302]}]}]}}",
        "story.quests[0].stages[0].open: names a map object the population doesn't have");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"story\": {\"npcs\": [{\"markers\": [{\"when\": [{\"quest\": 1, \"state\": \"open\"}]}]}]}}",
        "story.npcs[0].markers[0].when[0].state: expected \"absent\", \"active\" or \"completed\"");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"population\": {\"agents\": [{\"position\": [0, 0]}], \"before_player\": 2}}",
        "population.before_player: expected an integer in range");
    test_expect_invalid_manifest("{\"format\": 1, \"map_id\": 148, \"population\": {\"agents\": [{\"position\": [0, 0], \"profession\": [9]}]}}",
        "population.agents[0].profession: expected [primary, secondary]");

    // The smallest valid manifest. Numbers may be "0x..." strings.
    const char *json = "{\"format\": 1, \"map_id\": 148, \"map_file_id\": \"0x1B97D\"}";
    GmMapManifest *manifest;
    char error[256];
    assert(GmMapManifest_Parse(json, strlen(json), &manifest, error, sizeof(error)) == 0);
    assert(manifest->config.map_file_id == 113021);
    assert(manifest->config.population == NULL && manifest->config.first_entry_cinematic == NULL);
    GmMapManifest_Free(manifest);
}

// A server uses `hosted/<map id>.json` in place of the built-in manifest
// when it's valid.
void test_map_manifest_hosted()
{
#if !PLATFORM_WINDOWS
    char cwd[512], dir[600], hosted[700], path[800];
    assert(getcwd(cwd, sizeof(cwd)) != NULL);
    stbsp_snprintf(dir, sizeof(dir), "%s/build/test-appdata", cwd);
    assert(setenv("XDG_DATA_HOME", dir, 1) == 0);
    assert(Db_InitPaths() == 0);
    stbsp_snprintf(hosted, sizeof(hosted), "%s/hosted", Db_AppDataFolder());
    assert(sys_create_dir(hosted) == 0);
    GmMapManifest_HostedPath(449, path, sizeof(path));
    remove(path);

    GmMapManifest *manifest;
    assert(GmMapManifest_Load(449, &manifest) == 0);
    uint32_t builtin_file_id = manifest->config.map_file_id;
    GmMapManifest_Free(manifest);

    FILE *file = fopen(path, "wb");
    assert(file != NULL);
    fputs("{\"format\": 1, \"map_id\": 449, \"map_file_id\": 1234}", file);
    fclose(file);
    assert(GmMapManifest_Load(449, &manifest) == 0);
    assert(manifest->config.map_file_id == 1234);
    GmMapManifest_Free(manifest);

    // Another map's manifest or an invalid one falls back to the built-in one.
    file = fopen(path, "wb");
    fputs("{\"format\": 1, \"map_id\": 148, \"map_file_id\": 1234}", file);
    fclose(file);
    assert(GmMapManifest_Load(449, &manifest) == 0);
    assert(manifest->config.map_file_id == builtin_file_id);
    GmMapManifest_Free(manifest);

    file = fopen(path, "wb");
    fputs("{\"format\": 1, \"map_id\": 449, ", file);
    fclose(file);
    assert(GmMapManifest_Load(449, &manifest) == 0);
    assert(manifest->config.map_file_id == builtin_file_id);
    GmMapManifest_Free(manifest);
    remove(path);

    // A map without a manifest.
    assert(GmMapManifest_Load(1, &manifest) != 0);
#endif
}

// The structs OpenTyria fills to populate a map match the formats in
// msgdefs.c and the generated data fits in them.
void test_msgpack_map_population()
{
#define EXPECT_UNPACK_SIZE(header, type) \
    assert(GAME_SMSG_FORMATS[(header) & ~GAME_SMSG_MASK].unpack_size == sizeof(type))

    EXPECT_UNPACK_SIZE(GAME_SMSG_NPC_UPDATE_PROPERTIES, GameSrv_NpcUpdateProperties);
    EXPECT_UNPACK_SIZE(GAME_SMSG_NPC_UPDATE_MODEL, GameSrv_NpcUpdateModel);
    EXPECT_UNPACK_SIZE(GAME_SMSG_NPC_UPDATE_WEAPONS, GameSrv_NpcUpdateWeapons);
    EXPECT_UNPACK_SIZE(GAME_SMSG_AGENT_UPDATE_NPC_NAME, GameSrv_AgentUpdateNpcName);
    EXPECT_UNPACK_SIZE(GAME_SMSG_AGENT_DISPLAY_DIALOG, GameSrv_AgentDisplayDialog);
    EXPECT_UNPACK_SIZE(GAME_SMSG_CHAT_MESSAGE_NPC, GameSrv_ChatMessageNpc);
    EXPECT_UNPACK_SIZE(GAME_SMSG_MASK | 122, GameSrv_Unk122);
    EXPECT_UNPACK_SIZE(GAME_SMSG_MASK | 146, GameSrv_Unk146);
    EXPECT_UNPACK_SIZE(GAME_SMSG_AGENT_UPDATE_SCALE, GameSrv_AgentUpdateScale);
    EXPECT_UNPACK_SIZE(GAME_SMSG_MASK | 263, GameSrv_GadgetInfo);
    EXPECT_UNPACK_SIZE(GAME_SMSG_MASK | 264, GameSrv_GadgetModel);
    EXPECT_UNPACK_SIZE(GAME_SMSG_MASK | 277, GameSrv_Unk277);
    EXPECT_UNPACK_SIZE(GAME_SMSG_MASK | 270, GameSrv_ManipulateMapObject);
    EXPECT_UNPACK_SIZE(GAME_SMSG_MASK | 273, GameSrv_ManipulateMapObject2);
    EXPECT_UNPACK_SIZE(GAME_SMSG_WORLD_CREATE_AGENT, GameSrv_CreateAgentMsg);
#undef EXPECT_UNPACK_SIZE

    GmMapManifest *manifest = test_load_embedded_manifest(148);
    const GmMapPopulation *population = manifest->config.population;
    assert(population != NULL);
    assert(population->n_npcs == 24 && population->n_gadgets == 6 && population->n_items == 64);
    assert(population->n_agents == 66 && population->n_map_objects == 2);
    for (size_t idx = 0; idx < population->n_npcs; ++idx) {
        const GmNpcTemplate *npc = &population->npcs[idx];
        assert(npc->n_name <= ARRAY_SIZE(((GameSrv_NpcUpdateProperties *)0)->name));
        assert(npc->n_model_files <= GM_NPC_MAX_MODEL_FILES);
    }
    for (size_t idx = 0; idx < population->n_gadgets; ++idx) {
        const GmGadgetTemplate *gadget = &population->gadgets[idx];
        assert(gadget->n_name <= ARRAY_SIZE(((GameSrv_GadgetInfo *)0)->name));
    }
    for (size_t idx = 0; idx < population->n_agents; ++idx) {
        const GmMapAgent *agent = &population->agents[idx];
        assert(agent->n_name <= ARRAY_SIZE(((GameSrv_AgentUpdateNpcName *)0)->name));
        // The client crashes on a gadget whose model wasn't declared.
        if (agent->agent_type == AgentType_Gadget) {
            bool declared = false;
            for (size_t gadget_idx = 0; gadget_idx < population->n_gadgets; ++gadget_idx) {
                declared |= population->gadgets[gadget_idx].model_id == agent->model_id;
            }
            assert(declared);
        }
        assert(agent->leadhand < (int32_t) population->n_items);
        assert(agent->offhand < (int32_t) population->n_items);
        // Players and their minipets aren't part of the map.
        assert((agent->model_id & CHAR_CLASS_BASE_MASK) != CHAR_CLASS_PLAYER_BASE);
    }
    for (size_t idx = 0; idx < population->n_items; ++idx) {
        assert(population->items[idx].n_name <= 64);
        assert(population->items[idx].n_modifiers <= 64);
    }

    // The official servers send the manifest of map 148 in chunks of 1024
    // and 345 bytes then one of 792 bytes.
    assert(population->manifest[0].len == 1369);
    assert(population->manifest[1].len == 792);
    GmMapManifest_Free(manifest);
}

// The structs OpenTyria fills for the intro match the formats in msgdefs.c
// and the whole script and its lines go through pack_msg.
void test_msgpack_cinematic()
{
    assert(GAME_SMSG_FORMATS[GAME_SMSG_CINEMATIC_DATA & ~GAME_SMSG_MASK].unpack_size == sizeof(GameSrv_CinematicData));
    assert(GAME_SMSG_FORMATS[GAME_SMSG_CINEMATIC_START & ~GAME_SMSG_MASK].unpack_size == sizeof(GameSrv_CinematicStart));
    assert(GAME_SMSG_FORMATS[GAME_SMSG_CINEMATIC_TEXT & ~GAME_SMSG_MASK].unpack_size == sizeof(GameSrv_CinematicText));
    assert(GAME_SMSG_FORMATS[103].unpack_size == sizeof(GameSrv_Unk103));
    assert(GAME_SMSG_FORMATS[GAME_SMSG_INSTANCE_LOAD_SPAWN_POINT & ~GAME_SMSG_MASK].unpack_size == sizeof(GameSrv_SpawnPoint));

    static uint8_t wire[MSG_MAX_BUFFER_SIZE];
    size_t written;

    GmMapManifest *manifest = test_load_embedded_manifest(148);
    const GmCinematic *intro = manifest->config.first_entry_cinematic;
    assert(intro != NULL);

    // The script goes out in two chunks of 1024 and 397 bytes.
    assert(intro->script_size == 1421);
    MsgFormat format = GAME_SMSG_FORMATS[GAME_SMSG_CINEMATIC_DATA & ~GAME_SMSG_MASK];
    static GameSrv_CinematicData data;
    memset(&data, 0, sizeof(data));
    data.header = (uint16_t)format.header;
    data.n_data = sizeof(data.data);
    memcpy(data.data, intro->script, sizeof(data.data));
    assert(pack_msg(format, &written, (const uint8_t *)&data, sizeof(data), wire, sizeof(wire)) == 0);
    assert(memcmp(&wire[written - sizeof(data.data)], intro->script, sizeof(data.data)) == 0);

    format = GAME_SMSG_FORMATS[GAME_SMSG_CINEMATIC_TEXT & ~GAME_SMSG_MASK];
    for (size_t idx = 0; idx < intro->n_texts; ++idx) {
        const GmCinematicText *line = &intro->texts[idx];
        GameSrv_CinematicText text = {0};
        text.header = (uint16_t)format.header;
        text.line = line->line;
        text.agent_id = 89;
        text.n_text = line->n_text;
        memcpy_u16(text.text, line->text, line->n_text);
        assert(pack_msg(format, &written, (const uint8_t *)&text, sizeof(text), wire, sizeof(wire)) == 0);

        // header 2, line 4, agent id 2, the string's length 2 then its 4 code units.
        assert(written == 2 + 4 + 2 + 2 + 2 * line->n_text);
        assert(le32dec(&wire[2]) == line->line);
        assert(le16dec(&wire[6]) == text.agent_id);
        assert(le16dec(&wire[8]) == line->n_text);
        assert(le16dec(&wire[10]) == line->text[0]);
    }
    GmMapManifest_Free(manifest);
}

// On 490 the official servers create the map objects (agents 1 to 7) then
// the player (8) then the chest and the NPCs. The map objects come right after
// their agent and the allies get AGENT_CREATE_NPC, their level and their
// profession first. The allies are created facing (1, 0) and turned to their
// heading right after.
void test_map_population_order()
{
    assert(GAME_SMSG_FORMATS[GAME_SMSG_AGENT_CREATE_NPC & ~GAME_SMSG_MASK].unpack_size == sizeof(GameSrv_AgentCreateNpc));
    assert(GAME_SMSG_FORMATS[GAME_SMSG_INSTANCE_LOAD_INFO & ~GAME_SMSG_MASK].unpack_size == sizeof(GameSrv_InstanceInfo));

    GmMapManifest *manifest = test_load_embedded_manifest(MapId_IslandOfShehkah);
    const GmMapPopulation *population = manifest->config.population;
    assert(population != NULL && population->n_before_player == 7);
    for (size_t idx = 0; idx < population->n_before_player; ++idx) {
        assert(population->agents[idx].agent_type == 3);
    }
    assert(population->agents[7].agent_type == AgentType_Gadget);
    size_t n_allies = 0;
    for (size_t idx = 0; idx < population->n_agents; ++idx) {
        const GmMapAgent *agent = &population->agents[idx];
        if (agent->is_ally) {
            assert(agent->team_token == 0x706C6179 && agent->has_level && agent->has_profession);
            assert(agent->has_rotation && agent->direction.x == 1.f && agent->direction.y == 0.f);
            ++n_allies;
        }
    }
    assert(n_allies == 5);
    for (size_t idx = 0; idx < population->n_map_objects; ++idx) {
        int32_t agent = population->map_objects[idx].agent;
        assert(0 <= agent && agent < (int32_t)population->n_before_player);
    }

    // The keys go through GmMapManifest_Write.
    char *json = NULL;
    GmMapManifest_Write(&json, manifest);
    GmMapManifest *copy;
    char error[256];
    assert(GmMapManifest_Parse(json, stbds_arrlenu(json), &copy, error, sizeof(error)) == 0);
    const GmMapPopulation *again = copy->config.population;
    assert(again->n_before_player == population->n_before_player);
    for (size_t idx = 0; idx < population->n_agents; ++idx) {
        assert(again->agents[idx].is_ally == population->agents[idx].is_ally);
        assert(again->agents[idx].level == population->agents[idx].level);
        assert(again->agents[idx].primary == population->agents[idx].primary);
        assert(again->agents[idx].has_rotation == population->agents[idx].has_rotation);
        assert(again->agents[idx].rotation == population->agents[idx].rotation);
    }
    for (size_t idx = 0; idx < population->n_map_objects; ++idx) {
        assert(again->map_objects[idx].agent == population->map_objects[idx].agent);
    }
    GmMapManifest_Free(copy);
    stbds_arrfree(json);
    GmMapManifest_Free(manifest);

    // A manifest without `before_player` creates every agent with the map.
    manifest = test_load_embedded_manifest(148);
    assert(manifest->config.population->n_before_player == manifest->config.population->n_agents);
    GmMapManifest_Free(manifest);
}

// The Nightfall intro (514) and the cinematic of 556 play on every entry,
// show another map and transfer the player at the end.
void test_entry_cinematics()
{
    assert(GAME_SMSG_FORMATS[GAME_SMSG_INSTANCE_REDIRECT & ~GAME_SMSG_MASK].unpack_size == sizeof(GameSrv_InstanceRedirect));
    assert(GAME_SMSG_FORMATS[GAME_SMSG_AGENT_UPDATE_PROFESSION & ~GAME_SMSG_MASK].unpack_size == sizeof(GameSrv_AgentUpdateProfession));
    assert(GAME_SMSG_FORMATS[GAME_SMSG_AGENT_UPDATE_SPEED_BASE & ~GAME_SMSG_MASK].unpack_size == sizeof(GameSrv_UpdateAgentSpeedBase));
    assert(GAME_SMSG_FORMATS[GAME_SMSG_AGENT_UPDATE_SPEED & ~GAME_SMSG_MASK].unpack_size == sizeof(GameSrv_UpdateAgentSpeed));
    assert(GAME_SMSG_FORMATS[GAME_SMSG_AGENT_UPDATE_DIRECTION & ~GAME_SMSG_MASK].unpack_size == sizeof(GameSrv_UpdateAgentDirection));
    assert(GAME_CMSG_FORMATS[GAME_CMSG_MOVE_IN_DIRECTION & ~GAME_CMSG_MASK].unpack_size == sizeof(GameSrv_MoveInDirection));
    assert(GAME_CMSG_FORMATS[GAME_CMSG_USE_SKILL & ~GAME_CMSG_MASK].unpack_size == sizeof(GameSrv_UseSkill));
    assert(GAME_CMSG_FORMATS[GAME_CMSG_USE_ATTACK_SKILL & ~GAME_CMSG_MASK].unpack_size == sizeof(GameSrv_UseSkill));
    assert(GAME_SMSG_FORMATS[GAME_SMSG_AGENT_UPDATE_ROTATION & ~GAME_SMSG_MASK].unpack_size == sizeof(GameSrv_UpdateAgentRotation));
    assert(GAME_SMSG_FORMATS[404].unpack_size == sizeof(GameSrv_Unk404));
    assert(GAME_SMSG_FORMATS[430].unpack_size == sizeof(GameSrv_Unk430));

    static const struct { uint32_t map_id, shown, transfer, camera; } expected[] = {
        { MapType_514, MapId_IslandOfShehkah, MapId_IslandOfShehkah, 85 },
        { MapType_556, MapId_ChahbekVillage, MapId_ChahbekVillage, 96 },
    };
    for (size_t idx = 0; idx < ARRAY_SIZE(expected); ++idx) {
        GmMapManifest *manifest = test_load_embedded_manifest(expected[idx].map_id);
        const GmCinematic *cinematic = manifest->config.entry_cinematic;
        assert(manifest->config.first_entry_cinematic == NULL);
        assert(cinematic != NULL && cinematic->script_size != 0 && cinematic->n_texts != 0);
        assert(cinematic->shown_map_id == expected[idx].shown);
        assert(cinematic->then_transfer_to == expected[idx].transfer);
        assert(cinematic->camera_agent_id == expected[idx].camera);
        assert(cinematic->start_ms != 0 && cinematic->duration_ms != 0);
        assert(manifest->config.is_explorable);
        GmMapManifest_Free(manifest);
    }

    const char *both = "{\"format\": 1, \"map_id\": 514, \"first_entry_cinematic\": {}, \"entry_cinematic\": {}}";
    GmMapManifest *manifest = NULL;
    char error[256];
    assert(GmMapManifest_Parse(both, strlen(both), &manifest, error, sizeof(error)) != 0);

    // `{player_name}` in a text is replaced by the character's name.
    static GmPlayer player;
    static const uint16_t name[] = { 'A', 'b', 'c' };
    player.character.charname.len = ARRAY_SIZE(name);
    memcpy_u16(player.character.charname.buf, name, ARRAY_SIZE(name));
    uint16_t src[32];
    size_t n_src = 0;
    src[n_src++] = 0x0BA9;
    src[n_src++] = 0x0107;
    for (const char *ch = "{player_name}"; *ch; ++ch) {
        src[n_src++] = (uint16_t)*ch;
    }
    src[n_src++] = 0x0001;
    uint16_t dst[32];
    size_t n_dst = GameSrv_PutPlayerName(dst, ARRAY_SIZE(dst), src, n_src, &player);
    static const uint16_t want[] = { 0x0BA9, 0x0107, 'A', 'b', 'c', 0x0001 };
    assert(n_dst == ARRAY_SIZE(want) && memcmp(dst, want, sizeof(want)) == 0);
    // The text is cut at the size of the message.
    assert(GameSrv_PutPlayerName(dst, 3, src, n_src, &player) == 3);
}

// The structs of the dialogs, quests and objectives match the formats in
// msgdefs.c.
void test_msgpack_story()
{
#define EXPECT_SMSG_SIZE(header, type) \
    assert(GAME_SMSG_FORMATS[(header) & ~GAME_SMSG_MASK].unpack_size == sizeof(type))
#define EXPECT_CMSG_SIZE(header, type) \
    assert(GAME_CMSG_FORMATS[(header) & ~GAME_CMSG_MASK].unpack_size == sizeof(type))

    EXPECT_CMSG_SIZE(GAME_CMSG_INTERACT_LIVING, GameSrv_InteractLiving);
    EXPECT_CMSG_SIZE(GAME_CMSG_SEND_DIALOG, GameSrv_SendDialog);
    EXPECT_CMSG_SIZE(GAME_CMSG_QUEST_REQUEST_INFOS, GameSrv_QuestRequestInfos);
    EXPECT_SMSG_SIZE(GAME_SMSG_AGENT_UPDATE_DESTINATION, GameSrv_AgentUpdateDestination);
    EXPECT_SMSG_SIZE(GAME_SMSG_DIALOG_BODY, GameSrv_DialogBody);
    EXPECT_SMSG_SIZE(GAME_SMSG_DIALOG_SENDER, GameSrv_DialogSender);
    EXPECT_SMSG_SIZE(GAME_SMSG_DIALOG_BUTTON, GameSrv_DialogButton);
    EXPECT_SMSG_SIZE(GAME_SMSG_AGENT_UPDATE_SPEECH_BUBBLE, GameSrv_AgentSpeechBubble);
    EXPECT_SMSG_SIZE(GAME_SMSG_QUEST_ADD, GameSrv_QuestAdd);
    EXPECT_SMSG_SIZE(GAME_SMSG_QUEST_GENERAL_INFO, GameSrv_QuestGeneralInfo);
    EXPECT_SMSG_SIZE(GAME_SMSG_QUEST_DESCRIPTION, GameSrv_QuestDescription);
    EXPECT_SMSG_SIZE(GAME_SMSG_QUEST_UPDATE_MARKER, GameSrv_QuestMarker);
    EXPECT_SMSG_SIZE(GAME_SMSG_QUEST_ADD_MARKER, GameSrv_QuestMarker);
    EXPECT_SMSG_SIZE(GAME_SMSG_MASK | 77, GameSrv_QuestMarker);
    EXPECT_SMSG_SIZE(GAME_SMSG_QUEST_UPDATE_NAME, GameSrv_QuestUpdateName);
    EXPECT_SMSG_SIZE(GAME_SMSG_QUEST_REMOVE, GameSrv_QuestRemove);
    EXPECT_SMSG_SIZE(GAME_SMSG_MISSION_STREAM_START, GameSrv_MissionStreamStart);
    EXPECT_SMSG_SIZE(GAME_SMSG_MISSION_OBJECTIVE_ADD, GameSrv_MissionObjectiveAdd);
    EXPECT_SMSG_SIZE(GAME_SMSG_MISSION_OBJECTIVE_COMPLETE, GameSrv_MissionObjectiveComplete);
    EXPECT_SMSG_SIZE(GAME_SMSG_MISSION_INFOBOX_ADD, GameSrv_MissionInfoboxAdd);
    EXPECT_SMSG_SIZE(GAME_SMSG_MASK | 434, GameSrv_Unk434);
#undef EXPECT_SMSG_SIZE
#undef EXPECT_CMSG_SIZE
}

static GmQuestEntry* test_quest_log(uint32_t quest_id, uint32_t stage, bool completed, GmQuestEntry *log)
{
    GmQuestEntry entry = {quest_id, 490, stage, completed};
    stbds_arrput(log, entry);
    return log;
}

static uint32_t test_first_button(const GmStoryNpc *npc, uint32_t dialog_id, const GmQuestEntry *log)
{
    const GmStoryDialog *dialog = GmStory_FindDialog(npc, dialog_id, log, 0);
    assert(dialog != NULL);
    return dialog->n_buttons != 0 ? dialog->buttons[0].dialog_id : 0;
}

// The dialogs and markers of 490 follow the quest log like the official
// servers in the recorded session.
void test_story_490()
{
    GmMapManifest *manifest = test_load_embedded_manifest(490);
    assert(manifest->has_story);
    const GmStory *story = &manifest->story;
    const GmQuestDef *q675 = GmStory_FindQuest(story, 675);
    const GmQuestDef *q676 = GmStory_FindQuest(story, 676);
    assert(q675 != NULL && q676 != NULL && q675->n_stages == 4 && q676->n_stages == 1);
    assert(isinf(q675->marker.pos.x) && q675->marker.map_id == 898);
    assert(GmStory_FindObjective(story, 546)->infobox == 1);

    // 676 shows Chahbek Village's marker once the player leaves for it.
    GmQuestMarker marker;
    GmStoryText description, objectives;
    GmStory_QuestAtStage(q676, 0, &marker, &description, &objectives);
    assert(marker.map_id == 490 && marker.pos.x == 5348.f);
    GmStory_QuestAtStage(q676, 1, &marker, &description, &objectives);
    assert(marker.map_id == 544 && marker.pos.x == 3482.f && description.len != 0);

    const GmStoryNpc *npc4916 = GmStory_FindNpc(story, 4916);
    const GmStoryNpc *npc4751 = GmStory_FindNpc(story, 4751);
    assert(npc4916 != NULL && npc4751 != NULL);

    // A new character: 675 to give.
    GmQuestEntry *log = NULL;
    assert(GmStory_NpcMarker(npc4916, log, 0) == 5 && GmStory_NpcMarker(npc4751, log, 0) == 0);
    assert(test_first_button(npc4916, 0, log) == 0x0082A303);
    assert(test_first_button(npc4916, 0x0082A303, log) == 0x0082A301);
    const GmStoryDialog *accept = GmStory_FindDialog(npc4916, 0x0082A301, log, 0);
    assert(accept != NULL && accept->body.len == 0);
    bool adds = false;
    for (uint32_t idx = 0; idx < accept->n_actions; ++idx) {
        adds |= accept->actions[idx].type == GmStoryAction_QuestAdd && accept->actions[idx].id == 675;
    }
    assert(adds);
    // A choice of another state isn't answered.
    assert(GmStory_FindDialog(npc4916, 0x0082A307, log, 0) == NULL);

    // 675 taken: no marker and the "in progress" dialog.
    log = test_quest_log(675, 0, false, log);
    assert(GmStory_NpcMarker(npc4916, log, 0) == 0);
    uint64_t tutorial = 0;
    for (uint32_t idx = 0; idx < story->n_flags; ++idx) {
        if (strcmp(story->flags[idx], "tutorial_675") == 0) {
            tutorial = 1ull << idx;
        }
    }
    assert(tutorial != 0);
    const GmStoryDialog *taken = GmStory_FindDialog(npc4916, 0, log, tutorial);
    assert(taken != NULL && taken->n_buttons != 0 && taken->buttons[0].dialog_id == 0x0082A305);
    // A character that comes back with 675 at stage 0 or 1 lost the flags of
    // Kormir's lines. The talk goes on from the walk to the watch post.
    const GmStoryDialog *resume = GmStory_FindDialog(npc4916, 0, log, 0);
    assert(resume != NULL && resume->n_buttons == 0 && resume->actions[1].type == GmStoryAction_QuestStage &&
        resume->actions[1].stage == 1);
    log[0].stage = 1;
    resume = GmStory_FindDialog(npc4916, 0, log, 0);
    assert(resume != NULL && resume->n_after == 1 && resume->after[0].type == GmStoryAction_Script);
    taken = GmStory_FindDialog(npc4916, 0, log, tutorial);
    assert(taken != NULL && taken->n_buttons != 0 && taken->buttons[0].dialog_id == 0x0082A305);
    assert(GmStory_FindDialog(npc4916, 0x0082A301, log, 0) == NULL);

    // 675 waits for its reward.
    log[0].stage = 4;
    assert(GmStory_NpcMarker(npc4916, log, 0) == 4);
    assert(test_first_button(npc4916, 0, log) == 0x0082A307);

    // 675 done: 676 to give, then the npc4751 to talk to.
    log[0].completed = true;
    assert(GmStory_NpcMarker(npc4916, log, 0) == 5);
    assert(test_first_button(npc4916, 0, log) == 0x0082A401);
    log = test_quest_log(676, 0, false, log);
    assert(GmStory_NpcMarker(npc4916, log, 0) == 0 && GmStory_NpcMarker(npc4751, log, 0) == 3);
    assert(test_first_button(npc4751, 0, log) == 0x0082A404);
    assert(test_first_button(npc4751, 0x00000084, log) == 0x00000085);
    const GmStoryDialog *leave = GmStory_FindDialog(npc4751, 0x00000085, log, 0);
    assert(leave != NULL && leave->n_actions != 0);
    assert(leave->actions[leave->n_actions - 1].type == GmStoryAction_Transfer && leave->actions[leave->n_actions - 1].id == 556);
    // Not answered: the window just closes.
    assert(GmStory_FindDialog(npc4751, 0x00000086, log, 0) == NULL);

    log[1].stage = 1;
    assert(GmStory_NpcMarker(npc4751, log, 0) == 0);

    // The other NPCs only talk in a bubble while 675 is taken.
    stbds_arrsetlen(log, 0);
    log = test_quest_log(675, 2, false, log);
    const GmStoryDialog *bubble = GmStory_FindDialog(GmStory_FindNpc(story, 4860), 0, log, 0);
    assert(bubble != NULL && bubble->speech.len != 0 && bubble->body.len == 0);

    stbds_arrfree(log);
    GmMapManifest_Free(manifest);
}

// The quest log and the objectives are kept for each character.
void test_db_story()
{
    const char *path = "test_story.db";
    remove(path);

    sqlite3 *conn;
    int err = sqlite3_open(path, &conn);
    assert(err == SQLITE_OK);
    static const unsigned versions[] = {1, 5, 6, 7, 8, 9, 10};
    for (size_t idx = 0; idx < ARRAY_SIZE(versions); ++idx) {
        char *sql;
        err = DbMigrate_LoadSql(versions[idx], &sql);
        assert(err == 0);
        err = sqlite3_exec(conn, sql, NULL, NULL, NULL);
        assert(err == SQLITE_OK);
        free(sql);
    }
    sqlite3_close(conn);

    Database database;
    err = Db_Open(&database, path);
    assert(err == 0);

    DbCharacter character = {0};
    character.char_id.time_low = 1;
    character.account_id.time_low = 2;
    static const uint16_t name[] = {'Q', 'u', 'e', 's', 't'};
    assert(Db_CreateCharacter(&database, &character, ARRAY_SIZE(name), name) == 0);
    GmUuid other = character.char_id;
    other.time_low = 3;

    GmQuestEntry q675 = {675, 490, 0, false};
    GmQuestEntry q676 = {676, 490, 0, false};
    assert(Db_SetCharacterQuest(&database, character.char_id, &q675) == 0);
    assert(Db_SetCharacterQuest(&database, character.char_id, &q676) == 0);
    q675.stage = 4;
    q675.completed = true;
    assert(Db_SetCharacterQuest(&database, character.char_id, &q675) == 0);

    GmQuestEntry *quests = NULL;
    assert(Db_GetCharacterQuests(&database, character.char_id, &quests) == 0);
    assert(stbds_arrlenu(quests) == 2);
    assert(quests[0].quest_id == 675 && quests[0].stage == 4 && quests[0].completed && quests[0].map_id == 490);
    assert(quests[1].quest_id == 676 && !quests[1].completed);
    assert(Db_GetCharacterQuests(&database, other, &quests) == 0 && stbds_arrlenu(quests) == 0);

    GmObjectiveEntry o546 = {546, false};
    GmObjectiveEntry o547 = {547, false};
    assert(Db_SetCharacterObjective(&database, character.char_id, 490, &o546) == 0);
    assert(Db_SetCharacterObjective(&database, character.char_id, 490, &o547) == 0);
    o546.completed = true;
    assert(Db_SetCharacterObjective(&database, character.char_id, 490, &o546) == 0);
    GmObjectiveEntry *objectives = NULL;
    assert(Db_GetCharacterObjectives(&database, character.char_id, 490, &objectives) == 0);
    assert(stbds_arrlenu(objectives) == 2);
    assert(objectives[0].objective_id == 546 && objectives[0].completed);
    assert(objectives[1].objective_id == 547 && !objectives[1].completed);
    assert(Db_GetCharacterObjectives(&database, character.char_id, 544, &objectives) == 0 && stbds_arrlenu(objectives) == 0);

    // Deleting the character deletes them.
    assert(Db_DeleteCharacter(&database, character.account_id, character.char_id) == 0);
    assert(Db_GetCharacterQuests(&database, character.char_id, &quests) == 0 && stbds_arrlenu(quests) == 0);
    assert(Db_GetCharacterObjectives(&database, character.char_id, 490, &objectives) == 0 && stbds_arrlenu(objectives) == 0);

    stbds_arrfree(quests);
    stbds_arrfree(objectives);
    Db_Close(&database);
    remove(path);
}

// The names of the messages of a server trace from line `*line` on until the
// next line of the client (`send`) or the end. `*line` is moved past them.
static size_t test_trace_names(char **lines, size_t n_lines, size_t *line, char names[][48], size_t max)
{
    size_t count = 0;
    for (; *line < n_lines && count < max; ++*line) {
        const char *name = strstr(lines[*line], "\"name\":\"");
        assert(name != NULL);
        name += 8;
        const char *end = strchr(name, '"');
        size_t len = (size_t)(end - name);
        assert(len < 48);
        memcpy(names[count], name, len);
        names[count][len] = 0;
        ++count;
    }
    return count;
}

// Talks to an NPC or picks a choice and checks the names of the messages the
// server sent back against `expected` (GAME_SMSG_ left out).
static void test_expect_answer(GameSrv *srv, const char *path, size_t *line, const char *const *expected, size_t n_expected)
{
    MsgTrace_Stop();
    char *text = test_read_file(path);
    assert(text != NULL);
    char *lines[512];
    size_t n_lines = 0;
    for (char *cur = strtok(text, "\n"); cur != NULL && n_lines < ARRAY_SIZE(lines); cur = strtok(NULL, "\n")) {
        lines[n_lines++] = cur;
    }
    char names[128][48];
    size_t count = test_trace_names(lines, n_lines, line, names, ARRAY_SIZE(names));
    bool same = count == n_expected;
    for (size_t idx = 0; same && idx < count; ++idx) {
        const char *got = strncmp(names[idx], "GAME_SMSG_", 10) == 0 ? names[idx] + 10 : names[idx];
        same = strcmp(got, expected[idx]) == 0;
    }
    if (!same) {
        fprintf(stderr, "The server answered:\n");
        for (size_t idx = 0; idx < count; ++idx) {
            fprintf(stderr, "  %s\n", names[idx]);
        }
        fprintf(stderr, "at %lld ms in place of:\n", (long long)srv->current_frame_time);
        for (size_t idx = 0; idx < n_expected; ++idx) {
            fprintf(stderr, "  %s\n", expected[idx]);
        }
    }
    assert(same);
    free(text);

    // Appends to the same file.
    assert(MsgTrace_Start(path) == 0);
    UNREFERENCED_PARAMETER(srv);
}

#define TEST_EXPECT_ANSWER(srv, path, line, ...)                                   \
    do {                                                                         \
        static const char *const expected_[] = {__VA_ARGS__};                    \
        test_expect_answer(srv, path, line, expected_, ARRAY_SIZE(expected_));  \
    } while (0)

// Plays the dialogs of 490 in a server without a client. The answers have the
// messages of the official servers in the recorded session in the same order
// with the exceptions noted below. The trace is left in
// `build/test_story_trace.jsonl` to compare its fields with the official one.
static void test_story_advance(GameSrv *srv, int64_t ms)
{
    srv->current_frame_time += ms;
    GameSrv_UpdatePickups(srv);
    GameSrv_UpdateStoryScripts(srv);
}

// A game server on 490 without a client: the player (agent 8) next to 4916
// and the agents 10 to 15 of the recorded sessions.
static GmPlayer* test_story_srv_490(GameSrv *srv, const char *db_path)
{
    remove(db_path);
    sqlite3 *conn_db;
    assert(sqlite3_open(db_path, &conn_db) == SQLITE_OK);
    static const unsigned versions[] = {1, 5, 6, 7, 8, 9, 10};
    for (size_t idx = 0; idx < ARRAY_SIZE(versions); ++idx) {
        char *sql;
        assert(DbMigrate_LoadSql(versions[idx], &sql) == 0);
        assert(sqlite3_exec(conn_db, sql, NULL, NULL, NULL) == SQLITE_OK);
        free(sql);
    }
    sqlite3_close(conn_db);

    memset(srv, 0, sizeof(*srv));
    assert(Db_Open(&srv->database, db_path) == 0);
    srv->district.map_id = MapId_IslandOfShehkah;
    srv->map_manifest = test_load_embedded_manifest(MapId_IslandOfShehkah);
    srv->map_static_config = &srv->map_manifest->config;
    const GmMapPopulation *population = srv->map_static_config->population;

    GmUuid account_id = {0};
    GmUuid char_id = {0};
    char_id.time_low = 7;
    GmPlayer *player = GameSrv_CreatePlayer(srv, 1, account_id, char_id);

    // The connection knows its player like in GameSrvCtrl_HandleTransferConnection.
    GameConnection connection = {0};
    connection.token = 1;
    connection.player_id = player->player_id;
    stbds_hmput(srv->connections, (uintptr_t)1, connection);
    static const uint16_t name[] = {'T', 'e', 's', 't', 'e', 'r'};
    memcpy(player->character.charname.buf, name, sizeof(name));
    player->character.charname.len = ARRAY_SIZE(name);
    player->in_game = true;

    // The bags of the recorded session: the backpack 2 and the equipped
    // items 3.
    GmBag_InitBackpack(&player->bags.backpack, 2);
    GmBag_InitEquippedItems(&player->bags.equipped_items, 3);

    // The agent ids of the recorded session: the player 8, the chest 9, 4916
    // 10, the allies 11 to 14 and 4751 15. Agent n is
    // population.agents[n - 2].
    for (uint32_t id = 1; id <= 15; ++id) {
        GmAgent *agent = GameSrv_CreateAgent(srv);
        assert(agent->agent_id == id);
        if (9 <= id) {
            const GmMapAgent *src = &population->agents[id - 2];
            agent->map_agent = src;
            agent->model_id = src->model_id;
            agent->position = src->position;
            agent->agent_type = src->agent_type;
            agent->speed_base = src->speed_base;
            agent->gadget_state = src->h277;
            agent->player_team_token = src->team_token;
            if (src->has_level) {
                agent->level = src->level;
            }
            GameSrv_SetupMapAgentCombat(srv, population, agent);
        }
        stbds_arrput(player->visible_agents, 9 <= id ? 1 : 0);
    }
    stbds_arrins(player->visible_agents, 0, 0);
    GmAgent *npc4916 = GameSrv_GetAgent(srv, 10);
    GmAgent *player_agent = GameSrv_GetAgent(srv, 8);
    player->agent_id = 8;
    player_agent->speed_base = 288.f;
    player_agent->position = npc4916->position;
    player_agent->position.x -= 50.f;
    player_agent->agent_type = AgentType_Living;
    return player;
}

void test_story_dialogs_490()
{
    const char *db_path = "test_story_srv.db";
    const char *trace_path = "build/test_story_trace.jsonl";
    remove(trace_path);
    static GameSrv srv;
    GmPlayer *player = test_story_srv_490(&srv, db_path);
    uint16_t player_id = player->player_id;
    GmAgent *npc4916 = GameSrv_GetAgent(&srv, 10);
    GmAgent *npc4751 = GameSrv_GetAgent(&srv, 15);
    GmAgent *player_agent = GameSrv_GetAgent(&srv, 8);
    GmUuid char_id = player->char_id;

    // A first entry runs on_enter: objective 546 with its infobox. The
    // official servers loaded the map at 03:16:24.189.
    assert(MsgTrace_Start(trace_path) == 0);
    size_t line = 0;
    srv.current_frame_time = 1000;
    srv.last_world_tick = 1000;
    GameConnection *conn = GameSrv_GetConnection(&srv, 1);
    GameSrv_SendMissionObjectives(&srv, conn, player);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "MISSION_STREAM_START", "MISSION_OBJECTIVE_ADD", "MISSION_INFOBOX_ADD");

    // 03:16:30.798: the talk to 4528 before 6.913 s leaves out hint 9 (the
    // second official run got it when nobody was talked to).
    test_story_advance(&srv, 6609);
    GameSrv_InteractLiving interact = {GAME_CMSG_INTERACT_LIVING, 11, 0};
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "DIALOG_BODY", "DIALOG_SENDER", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_UPDATE_ROTATION");
    interact.agent_id = 10;

    // 03:16:34.100: 4916 calls the player in the chat.
    test_story_advance(&srv, 3301);
    test_expect_answer(&srv, trace_path, &line, NULL, 0);
    test_story_advance(&srv, 1);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_NPC");

    // The marker of 4916 is the story's.
    assert(GameSrv_HasStoryMarker(&srv, npc4916) && GameSrv_HasStoryMarker(&srv, npc4751));

    // 03:16:36: property 11 is sent before the body too.
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "DIALOG_BODY", "DIALOG_SENDER",
        "DIALOG_BUTTON", "DIALOG_BUTTON", "AGENT_PROPERTY_UPDATE_INT", "AGENT_UPDATE_ROTATION");

    // A choice that wasn't offered is ignored.
    GameSrv_SendDialog choice = {GAME_CMSG_SEND_DIALOG, 0x0082A307};
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    test_expect_answer(&srv, trace_path, &line, NULL, 0);

    // 03:16:43
    choice.dialog_id = 0x0082A303;
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "DIALOG_BODY", "DIALOG_SENDER", "DIALOG_BUTTON", "DIALOG_BUTTON",
        "AGENT_PROPERTY_UPDATE_INT");

    // 03:16:44.575 with property 11 [10, 5] before the second chat line.
    choice.dialog_id = 0x0082A301;
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "MISSION_STREAM_START", "MISSION_OBJECTIVE_COMPLETE",
        "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "MISSION_OBJECTIVE_ADD", "MISSION_INFOBOX_ADD",
        "MISSION_OBJECTIVE_ADD", "MISSION_INFOBOX_ADD", "AGENT_PROPERTY_UPDATE_INT", "CHAT_MESSAGE_CORE",
        "CHAT_MESSAGE_SERVER", "QUEST_ADD", "DIALOG_SENDER", "AGENT_PROPERTY_UPDATE_INT");
    assert(GmStory_QuestState(player->quests, 675, NULL) == GmQuestState_Active);

    // 03:16:45 and 03:16:46
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "DIALOG_BODY", "DIALOG_SENDER", "DIALOG_BUTTON",
        "AGENT_PROPERTY_UPDATE_INT", "AGENT_UPDATE_ROTATION");
    choice.dialog_id = 0x0082A305;
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "DIALOG_BODY", "DIALOG_SENDER", "AGENT_PROPERTY_UPDATE_INT");

    // The quest log asks for the description.
    GameSrv_QuestRequestInfos infos = {GAME_CMSG_QUEST_REQUEST_INFOS, 675};
    GameSrv_HandleQuestRequestInfos(&srv, player_id, &infos);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "QUEST_DESCRIPTION");

    // The script of 675 counts from the QUEST_ADD at 03:16:44.575.
    // 03:16:46.545: the name of 4751 which the client doesn't have yet.
    test_story_advance(&srv, 1970);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_UPDATE_NPC_NAME");
    // 03:16:46.962: the first line.
    test_story_advance(&srv, 417);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT");
    // 03:16:51.617 to 03:16:53.118: the allies 13, 12 and 14 walk to 4916.
    test_story_advance(&srv, 4655);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_MOVE_TO_POINT");
    test_story_advance(&srv, 985 + 516);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_MOVE_TO_POINT", "AGENT_MOVE_TO_POINT");
    // 03:16:53.486: the player opens the chest (agent 9). It stands next to
    // it here so it doesn't walk there (2 s in the session). The chest's
    // weapon is agent 16 here and 25 in the session.
    test_story_advance(&srv, 368);
    GmPos near_4916_start = player_agent->position;
    GmAgent *chest = GameSrv_GetAgent(&srv, 9);
    // A weapon for the Dervish, the Warrior, the Ranger and the Monk.
    assert(chest->map_agent->is_chest && chest->map_agent->n_chest_drops == 4);
    player_agent->position = chest->position;
    player_agent->position.x += 50.f;
    GameSrv_InteractAgent open_chest = {GAME_CMSG_INTERACT_GADGET, 9, 0};
    GameSrv_HandleInteractGadget(&srv, player_id, &open_chest);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "GADGET_UNK_277", "CREATE_NAMED_ITEM", "ITEM_UPDATE_OWNER",
        "ITEM_SET_PROFESSION", "ITEM_DROP_SOURCE", "WORLD_CREATE_AGENT");
    assert(chest->chest_opened && chest->gadget_state == 35);
    // It opens once.
    GameSrv_HandleInteractGadget(&srv, player_id, &open_chest);
    test_expect_answer(&srv, trace_path, &line, NULL, 0);
    GmAgent *chest_item_agent = GameSrv_GetAgent(&srv, 16);
    assert(chest_item_agent != NULL && chest_item_agent->agent_type == AgentType_Item);
    uint32_t chest_item_id = chest_item_agent->model_id;
    assert(GameSrv_GetItemById(&srv, chest_item_id)->model_id == 15591);
    // 03:16:56.121 and 03:16:56.920: 14 and 13 turn once they're there.
    test_story_advance(&srv, 3003 + 799 - 368);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_UPDATE_ROTATION", "AGENT_UPDATE_ROTATION");
    // 03:16:56.969: the first hint, the second line and the marker 3 of 4916.
    test_story_advance(&srv, 49);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown", "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_PROPERTY_UPDATE_INT");
    assert(GmStory_NpcMarker(GmStory_FindNpc(GameSrv_Story(&srv), 4916), player->quests, player->story_flags) == 3);
    // 03:16:57.587: 12 turns.
    test_story_advance(&srv, 618);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_UPDATE_ROTATION");
    // 03:16:58.523: the pickup puts the weapon in the first slot of the
    // backpack and queues hint 14. The player is frozen (property 8) for 1 s.
    test_story_advance(&srv, 936);
    GameSrv_InteractAgent pick_up = {GAME_CMSG_INTERACT_ITEM, 16, 0};
    GameSrv_HandleInteractItem(&srv, player_id, &pick_up);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT",
        "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "unknown", "ITEM_MOVED_TO_LOCATION", "WORLD_REMOVE_AGENT");
    assert(player->bags.backpack.items[0] == chest_item_id && GameSrv_GetAgent(&srv, 16) == NULL);
    assert(stbds_arrlenu(player->hint_queue) == 1 && player->hint_queue[0]->id == 14);
    // 03:16:59.588
    test_story_advance(&srv, 1000);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT");
    // 03:17:02.257: the equip sets the flag line 6 waits for.
    test_story_advance(&srv, 2734);
    GameSrv_EquipItem equip = {GAME_CMSG_EQUIP_ITEM, chest_item_id};
    GameSrv_HandleEquipItem(&srv, player_id, &equip);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "ITEM_CHANGE_LOCATION", "unknown");
    assert(player->bags.equipped_items.items[EquippedItemSlot_Weapon] == chest_item_id);
    assert(player->bags.backpack.items[0] == 0);
    const GmStory *story_490 = GameSrv_Story(&srv);
    for (uint32_t idx = 0; idx < story_490->n_flags; ++idx) {
        if (strcmp(story_490->flags[idx], "chest_item_equipped") == 0) {
            assert(player->story_flags & ((uint64_t)1 << idx));
        }
    }
    // The weapon is kept in the database with its name and modifiers.
    DbItemArray db_items = {0};
    assert(Db_GetItems(&srv.database, player->account_id, player->char_id, &db_items) == 0);
    assert(db_items.len == 1 && db_items.ptr[0].bag_model_id == BagModelId_EquippedItems &&
        db_items.ptr[0].slot == EquippedItemSlot_Weapon && db_items.ptr[0].model_id == 15591 &&
        db_items.ptr[0].name.len == 1 && db_items.ptr[0].name.buf[0] == 0x7D52 &&
        db_items.ptr[0].modifiers.len == 2 && db_items.ptr[0].modifiers.buf[1] == 0xA4880604 &&
        db_items.ptr[0].profession == 10);
    array_free(&db_items);
    player_agent->position = near_4916_start;
    // 03:17:11.966: 4916 calls the player again.
    test_story_advance(&srv, 14379 - 936 - 1000 - 2734);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_NPC");

    // 03:17:14.671: the talk clears the marker 3 and 4916 says its line. It
    // turns to the player then to 2.142 rad.
    test_story_advance(&srv, 3023);
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_DISPLAY_DIALOG", "AGENT_UPDATE_ROTATION", "AGENT_UPDATE_ROTATION");
    // 03:17:15.970: hint 14 of the pickup waited 19 s after hint 21.
    test_story_advance(&srv, 981);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown");
    // 03:17:17.854: agent 12 of 4860 (where the script moved it) says its
    // own words.
    GmPos near_4916 = player_agent->position;
    GmAgent *ally12 = GameSrv_GetAgent(&srv, 12);
    GameSrv_WorldTick(&srv);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK");
    assert(ally12->position.x == 10446.f && ally12->position.y == 6527.f);
    player_agent->position = ally12->position;
    player_agent->position.x -= 50.f;
    interact.agent_id = 12;
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_UPDATE_SPEECH_BUBBLE", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_UPDATE_ROTATION");
    interact.agent_id = 10;
    player_agent->position = near_4916;
    // 03:17:19.107 to 03:18:04.060: 4916's lines from the talk at 03:17:14.989.
    test_story_advance(&srv, 4118 - 981);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT");
    // Line 5 queues hint 20 which waits 19 s from hint 14.
    test_story_advance(&srv, 3001 + 6438);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT");
    // 03:17:26.763: a talk while 4916 speaks gives the dialog of 675.
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "DIALOG_BODY", "DIALOG_SENDER", "DIALOG_BUTTON",
        "AGENT_PROPERTY_UPDATE_INT", "AGENT_UPDATE_ROTATION");
    // Lines 6 to 9 (03:17:36.553 to 03:18:01.057) since the player equipped
    // the chest's item. Hint 20 comes before line 6 (03:17:34.968). Hint 26
    // comes with line 6 but waits 19 s from hint 20 (03:17:53.967).
    test_story_advance(&srv, 8007);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown", "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT");
    test_story_advance(&srv, 7991);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT");
    test_story_advance(&srv, 8505 + 8008);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT", "unknown",
        "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT");
    test_story_advance(&srv, 3003);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_UPDATE_SPEECH_BUBBLE", "AGENT_UPDATE_SPEECH_BUBBLE",
        "AGENT_UPDATE_SPEECH_BUBBLE");
    assert(stbds_arrlenu(player->story_runs) == 0);

    // 03:18:09.464: the talk moves 675 to stage 1. It's answered at
    // 03:18:09.965 so hint 100 comes 24 s after hint 26 like the official one.
    test_story_advance(&srv, 5905);
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "CHAT_MESSAGE_CORE",
        "CHAT_MESSAGE_SERVER", "QUEST_UPDATE_NAME", "QUEST_UPDATE_MARKER", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT", "AGENT_UPDATE_ROTATION");
    assert(player->quests[0].stage == 1);

    // 03:18:17.970 to 03:18:55.969: Kormir's lines about the Quest Log with
    // hint 100 and one line of Koss.
    test_story_advance(&srv, 7995);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown", "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT");
    static const int64_t line_ms[] = {7991, 8008, 7990, 6004, 8006};
    for (size_t idx = 0; idx < ARRAY_SIZE(line_ms); ++idx) {
        test_story_advance(&srv, line_ms[idx]);
        TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT");
    }
    // 03:19:03.962 to 03:19:09.249: the escort walks to the gate. The server
    // runs the world before an agent's destination changes.
    test_story_advance(&srv, 7993);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_MOVE_TO_POINT", "AGENT_MOVE_TO_POINT",
        "AGENT_MOVE_TO_POINT");
    test_story_advance(&srv, 1002);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_MOVE_TO_POINT");
    test_story_advance(&srv, 3501);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_MOVE_TO_POINT");
    test_story_advance(&srv, 784);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_MOVE_TO_POINT");
    // 03:19:10.965: message 146 and the gate (door 61302). The official
    // servers sent MANIPULATE_MAP_OBJECT2 1 s after MANIPULATE_MAP_OBJECT.
    test_story_advance(&srv, 1716);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown", "MANIPULATE_MAP_OBJECT", "MANIPULATE_MAP_OBJECT2");
    assert(GameSrv_IsMapObjectOpen(&srv, 61302));
    // 03:19:15.952: stage 2 and "Sunspears, advance!" then the escort goes
    // through the gate.
    test_story_advance(&srv, 4987);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "QUEST_UPDATE_NAME",
        "QUEST_UPDATE_MARKER", "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT", "WORLD_SIMULATION_TICK", "AGENT_MOVE_TO_POINT",
        "AGENT_MOVE_TO_POINT", "AGENT_MOVE_TO_POINT", "AGENT_MOVE_TO_POINT", "AGENT_MOVE_TO_POINT");
    assert(player->quests[0].stage == 2);
    // 03:19:22.609: hint 22 and "A corsair here already?".
    test_story_advance(&srv, 6657);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown", "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT");
    assert(stbds_arrlenu(player->story_runs) == 0);

    // Stage 3 of 675 like at 03:22:48 (without the objective 551 of the
    // event that moves it on). Then 03:23:42: the reward waits and the
    // marker of 4916 is 4.
    slice_uint16_t args = { (const uint16_t *)L"675 3", 5 };
    uint16_t buf[16];
    const char *commands[] = {"675 3", "675 4"};
    for (size_t idx = 0; idx < ARRAY_SIZE(commands); ++idx) {
        size_t len = strlen(commands[idx]);
        for (size_t jdx = 0; jdx < len; ++jdx) {
            buf[jdx] = (uint16_t)commands[idx][jdx];
        }
        args.ptr = buf;
        args.len = len;
        assert(GameSrv_HandleQuestCommand(&srv, player_id, args));
    }
    // `675 3` opens the doors of stage 3 (10185 and 3) before the stage's
    // messages like at 03:22:48. The gate of stage 2 (61302) is open already.
    TEST_EXPECT_ANSWER(&srv, trace_path, &line,
        "MANIPULATE_MAP_OBJECT", "MANIPULATE_MAP_OBJECT2", "MANIPULATE_MAP_OBJECT", "MANIPULATE_MAP_OBJECT2",
        "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "QUEST_UPDATE_NAME", "QUEST_UPDATE_MARKER",
        "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "unknown", "QUEST_DESCRIPTION", "AGENT_PROPERTY_UPDATE_INT");
    assert(stbds_arrlenu(srv.open_map_objects) == 3 && GameSrv_IsMapObjectOpen(&srv, 61302) &&
        GameSrv_IsMapObjectOpen(&srv, 3) && GameSrv_IsMapObjectOpen(&srv, 10185));

    // The player followed Kormir through the gate.
    GameSrv_WorldTick(&srv);
    GmAgent *kormir = GameSrv_GetAgent(&srv, 10);
    GameSrv_CancelAgentMovement(kormir);
    player_agent->position = kormir->position;
    player_agent->position.x -= 50.f;
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK");
    test_story_advance(&srv, 500);

    // 03:24:01 and 03:24:02: the reward of 675 is 2000 XP and level 2 (156,
    // the factions 10, 0, 14, 13 and 9, the attribute points, properties 37
    // and 42, the two lines, the second QUEST_REMOVE, 74 and property 20).
    // The official servers sent property 22 of Kormir before DIALOG_SENDER.
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "DIALOG_BODY", "DIALOG_SENDER", "DIALOG_BUTTON",
        "AGENT_PROPERTY_UPDATE_INT", "AGENT_UPDATE_ROTATION");
    choice.dialog_id = 0x0082A307;
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "MISSION_OBJECTIVE_COMPLETE", "CHAT_MESSAGE_CORE",
        "CHAT_MESSAGE_SERVER", "QUEST_REMOVE", "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "unknown",
        "CHARACTER_FACTION_UPDATE", "CHARACTER_FACTION_UPDATE", "CHARACTER_FACTION_UPDATE",
        "CHARACTER_FACTION_UPDATE", "CHARACTER_FACTION_UPDATE", "AGENT_UPDATE_MAX_ATTRIBUTE_POINTS",
        "AGENT_UPDATE_FREE_ATTRIBUTE_POINTS", "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT",
        "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "QUEST_REMOVE",
        "unknown", "AGENT_PROPERTY_UPDATE_INT", "DIALOG_SENDER", "AGENT_PROPERTY_UPDATE_INT");
    assert(GmStory_QuestState(player->quests, 675, NULL) == GmQuestState_Completed);
    assert(player->character.level == 2 && player->character.experience >= 2000);
    assert(player->character.skill_points == 1 && GameSrv_PlayerFreeAttributePoints(player) == 5);

    // 03:25:46 and 03:25:47: the npc4751's marker changes before
    // DIALOG_SENDER (the official servers sent it twice).
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "DIALOG_BODY", "DIALOG_SENDER", "DIALOG_BUTTON", "DIALOG_BUTTON",
        "AGENT_PROPERTY_UPDATE_INT", "AGENT_UPDATE_ROTATION");
    choice.dialog_id = 0x0082A401;
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "MISSION_STREAM_START", "MISSION_OBJECTIVE_ADD",
        "MISSION_INFOBOX_ADD", "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "QUEST_ADD",
        "AGENT_PROPERTY_UPDATE_INT", "DIALOG_SENDER", "AGENT_PROPERTY_UPDATE_INT");

    // 03:26:03: the npc4751 is far. The player walks to it and the dialog
    // opens when it's there.
    interact.agent_id = 15;
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_UPDATE_DESTINATION");
    assert(player->interact_agent_id == 15);
    player_agent->position = npc4751->position;
    player_agent->position.y += 60.f;
    srv.current_frame_time = srv.last_world_tick + 1;
    GameSrv_UpdateInteractions(&srv);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "DIALOG_BODY", "DIALOG_SENDER",
        "DIALOG_BUTTON", "AGENT_PROPERTY_UPDATE_INT", "AGENT_UPDATE_ROTATION");
    assert(player->interact_agent_id == 0);

    // 03:26:07 to 03:26:12
    choice.dialog_id = 0x0082A404;
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "DIALOG_BODY", "DIALOG_SENDER", "DIALOG_BUTTON",
        "AGENT_PROPERTY_UPDATE_INT");
    choice.dialog_id = 0x00000084;
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "DIALOG_BODY", "DIALOG_SENDER", "DIALOG_BUTTON", "DIALOG_BUTTON",
        "AGENT_PROPERTY_UPDATE_INT");
    choice.dialog_id = 0x00000086;
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "DIALOG_SENDER", "AGENT_PROPERTY_UPDATE_INT");

    // 03:26:09 to 03:26:12: again, then 0x85.
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "DIALOG_BODY", "DIALOG_SENDER", "DIALOG_BUTTON",
        "AGENT_PROPERTY_UPDATE_INT", "AGENT_UPDATE_ROTATION");
    choice.dialog_id = 0x0082A404;
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    choice.dialog_id = 0x00000084;
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "DIALOG_BODY", "DIALOG_SENDER", "DIALOG_BUTTON",
        "AGENT_PROPERTY_UPDATE_INT", "DIALOG_BODY", "DIALOG_SENDER", "DIALOG_BUTTON", "DIALOG_BUTTON",
        "AGENT_PROPERTY_UPDATE_INT");
    size_t ctrl_before = srv.ctrl_conn.outgoing.len;
    choice.dialog_id = 0x00000085;
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "unknown",
        "QUEST_DESCRIPTION", "MAP_UPDATE_CURRENT", "unknown", "DIALOG_SENDER", "AGENT_PROPERTY_UPDATE_INT");
    // Then the transfer to 556.
    assert(srv.ctrl_conn.outgoing.len > ctrl_before);
    CtrlMsg *transfer = (CtrlMsg *)(srv.ctrl_conn.outgoing.ptr + ctrl_before);
    assert(transfer->msg_id == CtrlMsgId_StartPlayerTransfer && transfer->StartPlayerTransfer.district.map_id == 556);

    // Everything is in the database for the next map.
    GmQuestEntry *quests = NULL;
    assert(Db_GetCharacterQuests(&srv.database, char_id, &quests) == 0 && stbds_arrlenu(quests) == 2);
    assert(quests[0].quest_id == 675 && quests[0].completed);
    assert(quests[1].quest_id == 676 && quests[1].stage == 1 && !quests[1].completed);
    stbds_arrfree(quests);
    GmObjectiveEntry *objectives = NULL;
    assert(Db_GetCharacterObjectives(&srv.database, char_id, 490, &objectives) == 0 && stbds_arrlenu(objectives) == 4);
    stbds_arrfree(objectives);

    // Another instance of 490 opens the doors of the completed 675 for the
    // player when it loads.
    stbds_arrfree(srv.open_map_objects);
    stbds_arrfree(player->quests);
    stbds_arrfree(player->objectives);
    GameSrv_LoadPlayerStory(&srv, player);
    assert(stbds_arrlenu(srv.open_map_objects) == 3 && GameSrv_IsMapObjectOpen(&srv, 10185));
    assert(!GameSrv_IsMapObjectOpen(&srv, 24771));

    // 556 then 544: QUEST_GENERAL_INFO and QUEST_ADD_MARKER of 676 from
    // 490's manifest. The marker is only shown on 544.
    srv.district.map_id = 544;
    GameSrv_SendQuestGeneralInfos(&srv, conn, player);
    GameSrv_SendQuestMarkers(&srv, conn, player);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "QUEST_GENERAL_INFO", "QUEST_ADD_MARKER");
    assert(stbds_arrlenu(srv.quest_manifests) == 0);

    MsgTrace_Stop();
    for (size_t idx = 0; idx < stbds_arrlenu(srv.quest_manifests); ++idx) {
        GmMapManifest_Free(srv.quest_manifests[idx]);
    }
    stbds_arrfree(srv.quest_manifests);
    stbds_arrfree(srv.open_map_objects);
    stbds_arrfree(player->quests);
    stbds_arrfree(player->objectives);
    stbds_arrfree(player->visible_agents);
    Db_Close(&srv.database);
    GmMapManifest_Free(srv.map_manifest);
    remove(db_path);
}

// The second official run of 490 (2026-11-29 18:39): nobody is talked to
// before 6.913 s so hint 9 comes, then hint 24 19 s later. 4916 calls the
// player every 10 s until the talk. The player waits for every line but
// never takes the chest's item so 4916 stops after line 5 and message 146
// comes every 10 s from 10 s after the talk.
void test_story_490_waiting()
{
    const char *db_path = "test_story_srv2.db";
    const char *trace_path = "build/test_story_trace2.jsonl";
    remove(trace_path);
    static GameSrv srv;
    GmPlayer *player = test_story_srv_490(&srv, db_path);
    uint16_t player_id = player->player_id;

    assert(MsgTrace_Start(trace_path) == 0);
    size_t line = 0;
    srv.current_frame_time = 1000;
    srv.last_world_tick = 1000;
    GameConnection *conn = GameSrv_GetConnection(&srv, 1);
    GameSrv_SendMissionObjectives(&srv, conn, player);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "MISSION_STREAM_START", "MISSION_OBJECTIVE_ADD", "MISSION_INFOBOX_ADD");

    // 18:39:36.115 hint 9, 18:39:39.118 and 18:39:49.125 the calls, 18:39:55.114
    // hint 24 and 18:39:59.117 the third call.
    test_story_advance(&srv, 6913);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown");
    test_story_advance(&srv, 2998);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_NPC");
    test_story_advance(&srv, 10000);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_NPC");
    test_story_advance(&srv, 6002);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown");
    test_story_advance(&srv, 3998);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_NPC");

    // 18:40:02.089 to 18:40:10.342: the talk, the choice and the accept. The
    // talk starts the calls again and the accept ends them.
    test_story_advance(&srv, 2972);
    GameSrv_InteractLiving interact = {GAME_CMSG_INTERACT_LIVING, 10, 0};
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "DIALOG_BODY", "DIALOG_SENDER",
        "DIALOG_BUTTON", "DIALOG_BUTTON", "AGENT_PROPERTY_UPDATE_INT", "AGENT_UPDATE_ROTATION");
    test_story_advance(&srv, 3651);
    GameSrv_SendDialog choice = {GAME_CMSG_SEND_DIALOG, 0x0082A303};
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "DIALOG_BODY", "DIALOG_SENDER", "DIALOG_BUTTON", "DIALOG_BUTTON",
        "AGENT_PROPERTY_UPDATE_INT");
    test_story_advance(&srv, 4520);
    choice.dialog_id = 0x0082A301;
    GameSrv_HandleSendDialog(&srv, player_id, &choice);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "MISSION_STREAM_START", "MISSION_OBJECTIVE_COMPLETE",
        "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "MISSION_OBJECTIVE_ADD", "MISSION_INFOBOX_ADD",
        "MISSION_OBJECTIVE_ADD", "MISSION_INFOBOX_ADD", "AGENT_PROPERTY_UPDATE_INT", "CHAT_MESSAGE_CORE",
        "CHAT_MESSAGE_SERVER", "QUEST_ADD", "DIALOG_SENDER", "AGENT_PROPERTY_UPDATE_INT");

    // Up to line 2 with hint 21 and marker 3 (18:40:23.957).
    test_story_advance(&srv, 12394);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_UPDATE_NPC_NAME", "AGENT_DISPLAY_DIALOG",
        "AGENT_PROPERTY_UPDATE_INT", "WORLD_SIMULATION_TICK", "AGENT_MOVE_TO_POINT", "AGENT_MOVE_TO_POINT",
        "AGENT_MOVE_TO_POINT", "AGENT_UPDATE_ROTATION",
        "AGENT_UPDATE_ROTATION", "unknown", "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_PROPERTY_UPDATE_INT");
    // 18:40:38.951 and 18:40:53.964: the calls every 15 s until the talk.
    test_story_advance(&srv, 14994);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_UPDATE_ROTATION", "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_NPC");
    test_story_advance(&srv, 15013);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_NPC");

    // 18:40:56.099: line 3, then line 4 and line 5 with hint 20.
    test_story_advance(&srv, 2135);
    GameSrv_HandleInteractLiving(&srv, player_id, &interact);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_DISPLAY_DIALOG", "AGENT_UPDATE_ROTATION", "AGENT_UPDATE_ROTATION");
    test_story_advance(&srv, 4118 + 3001);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "AGENT_DISPLAY_DIALOG",
        "AGENT_PROPERTY_UPDATE_INT");
    // 18:41:06.608: message 146 10 s after the talk since the player hasn't
    // the chest's item, then line 5.
    test_story_advance(&srv, 10005 - 4118 - 3001);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown");
    test_story_advance(&srv, 4118 + 3001 + 6438 - 10005);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown", "AGENT_DISPLAY_DIALOG", "AGENT_PROPERTY_UPDATE_INT");

    // 18:41:16.615 to 18:41:36.599: no line 6 without the item, message 146
    // every 10 s.
    test_story_advance(&srv, 20005 - 13557);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown");
    test_story_advance(&srv, 10000);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown");
    test_story_advance(&srv, 10000);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown");
    assert(player->quests[0].stage == 0);

    MsgTrace_Stop();
    stbds_arrfree(srv.quest_manifests);
    stbds_arrfree(player->quests);
    stbds_arrfree(player->objectives);
    stbds_arrfree(player->visible_agents);
    stbds_arrfree(player->story_runs);
    stbds_arrfree(player->hint_queue);
    Db_Close(&srv.database);
    GmMapManifest_Free(srv.map_manifest);
    remove(db_path);
}

// Gold on the ground, a walk to an item and DROP_ITEM on 490 in a server
// without a client (see GmLoot.c). The answers follow the official ones of
// 03:19:31 to 03:19:46 in the recorded session.
void test_loot_490()
{
    const char *db_path = "test_loot_srv.db";
    const char *trace_path = "build/test_loot_trace.jsonl";
    remove(trace_path);
    static GameSrv srv;
    GmPlayer *player = test_story_srv_490(&srv, db_path);
    uint16_t player_id = player->player_id;
    GmAgent *player_agent = GameSrv_GetAgent(&srv, 8);

    assert(MsgTrace_Start(trace_path) == 0);
    size_t line = 0;
    srv.current_frame_time = 1000;
    srv.last_world_tick = 1000;

    // 03:19:31.385: a mob (agent 12 here) drops gold for the party and more
    // gold further away.
    GmPos pos = player_agent->position;
    pos.x += 30.f;
    GmItem *shared = GameSrv_CreateGoldItem(&srv, 3);
    GmAgent *shared_agent = GameSrv_DropOnGround(&srv, shared->item_id, pos, 0, 12);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "CREATE_NAMED_ITEM", "ITEM_DROP_SOURCE", "WORLD_CREATE_AGENT");
    pos.x += 400.f;
    GmItem *gold = GameSrv_CreateGoldItem(&srv, 2);
    GmAgent *gold_agent = GameSrv_DropOnGround(&srv, gold->item_id, pos, 0, 0);
    uint32_t gold_agent_id = gold_agent->agent_id;
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "CREATE_NAMED_ITEM", "WORLD_CREATE_AGENT");

    // 03:19:34.686: the gold of the party next to the player.
    GameSrv_InteractAgent pick_up = {GAME_CMSG_INTERACT_ITEM, shared_agent->agent_id, 0};
    GameSrv_HandleInteractItem(&srv, player_id, &pick_up);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT", "unknown",
        "UPDATE_GOLD_CHARACTER", "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "WORLD_REMOVE_AGENT");
    assert(player->character.gold == 3);

    // 03:19:32.853: the player walks to the other gold. It's frozen again
    // once the second after the first pickup is over.
    pick_up.agent_id = gold_agent_id;
    GameSrv_HandleInteractItem(&srv, player_id, &pick_up);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_UPDATE_DESTINATION");
    assert(player->interact_agent_id == gold_agent_id && player->interact_kind == GmInteract_Item);
    test_story_advance(&srv, 1500);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT");
    GameSrv_UpdateInteractions(&srv);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_PROPERTY_UPDATE_INT", "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "unknown", "UPDATE_GOLD_CHARACTER",
        "AGENT_STOP_MOVING", "WORLD_REMOVE_AGENT");
    assert(player->character.gold == 5 && player->interact_agent_id == 0 && GameSrv_GetAgent(&srv, gold_agent_id) == NULL);

    // DROP_ITEM takes the item out of its bag and puts it on the ground with
    // ITEM_UPDATE since the client has its id. The pickup puts it in the
    // first free slot.
    GmItem *item = GameSrv_AllocateItem(&srv);
    item->item_type = ItemType_Scythe;
    item->model_id = 1480;
    item->quantity = 1;
    player->bags.backpack.items[3] = item->item_id;
    GameSrv_DropItem drop = {GAME_CMSG_DROP_ITEM, item->item_id, 1};
    assert(GameSrv_HandleDropItem(&srv, player_id, &drop) == ERR_OK);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "ITEM_REMOVE", "ITEM_UPDATE", "WORLD_CREATE_AGENT");
    assert(player->bags.backpack.items[3] == 0);
    GmAgent *dropped = GameSrv_FindAgentByModel(&srv, item->item_id);
    assert(dropped != NULL && dropped->agent_type == AgentType_Item);
    test_story_advance(&srv, 2000);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT");
    pick_up.agent_id = dropped->agent_id;
    GameSrv_HandleInteractItem(&srv, player_id, &pick_up);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT",
        "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "unknown", "ITEM_MOVED_TO_LOCATION", "WORLD_REMOVE_AGENT");
    assert(player->bags.backpack.items[0] == item->item_id);

    // An item that isn't in the bags or can't be equipped is left alone.
    GameSrv_EquipItem equip = {GAME_CMSG_EQUIP_ITEM, 12345};
    GameSrv_HandleEquipItem(&srv, player_id, &equip);
    test_expect_answer(&srv, trace_path, &line, NULL, 0);

    MsgTrace_Stop();
    stbds_arrfree(srv.quest_manifests);
    stbds_arrfree(player->quests);
    stbds_arrfree(player->objectives);
    stbds_arrfree(player->visible_agents);
    stbds_arrfree(player->sent_items);
    stbds_arrfree(player->story_runs);
    stbds_arrfree(player->hint_queue);
    Db_Close(&srv.database);
    GmMapManifest_Free(srv.map_manifest);
    remove(db_path);
}

// The corsairs move 675 on like at 03:19:31 to 03:23:42: the body of the
// first one opens door 3 and Kormir's lessons end with stage 3 (door 10185 and
// objective 551). The death of the last of the six behind it is stage 4.
static void test_story_490_run(GameSrv *srv, int64_t ms)
{
    for (int64_t done = 0; done < ms; done += 100) {
        test_story_advance(srv, 100);
    }
}

void test_story_490_corsairs()
{
    static GameSrv srv;
    GmPlayer *player = test_story_srv_490(&srv, "test_story_srv3.db");
    const GmMapPopulation *population = srv.map_static_config->population;
    GameConnection *conn = GameSrv_GetConnection(&srv, 1);
    srv.current_frame_time = 1000;
    srv.last_world_tick = 1000;

    GmQuestEntry quest = {675, 490, 2, false};
    stbds_arrput(player->quests, quest);
    // A Dervish like the character of the recorded session.
    player->character.primary_profession = 10;
    // The player's agent has the character's level (property 36 [player, 1]
    // like the official load, not 0). The test keeps its own agent 8.
    player->character.level = 1;
    GameSrv_CreatePlayerAgent(&srv, player);
    assert(player->agent_id != 8 && GameSrv_GetAgent(&srv, player->agent_id)->level == 1);
    GameSrv_RemoveAgentById(&srv, player->agent_id);
    player->agent_id = 8;
    player->cinematic = NULL;
    static const uint32_t objective_ids[] = {546, 547, 548};
    for (size_t idx = 0; idx < ARRAY_SIZE(objective_ids); ++idx) {
        GmObjectiveEntry objective = {objective_ids[idx], idx == 0};
        stbds_arrput(player->objectives, objective);
    }
    static const int32_t corsairs[] = {14, 17, 18, 19, 20, 21, 22};
    GmAgent *mobs[ARRAY_SIZE(corsairs)];
    for (size_t idx = 0; idx < ARRAY_SIZE(corsairs); ++idx) {
        GameSrv_CreateMapAgent(&srv, population, (size_t)corsairs[idx]);
        mobs[idx] = GameSrv_PopulationAgent(&srv, corsairs[idx]);
        assert(mobs[idx] != NULL);
    }

    // The first corsair dies and its body goes like GmCombat_RemoveBody.
    // The allies fight the mobs in range so one left alive would die again
    // when they walk past it.
    GameSrv_RunStoryDeathEvent(&srv, conn, player, GmStoryDeath_Death, mobs[0]);
    mobs[0]->is_dead = true;
    test_story_490_run(&srv, 45000);
    GmAgent body = *mobs[0];
    GameSrv_RemoveAgentById(&srv, body.agent_id);
    GameSrv_RunStoryDeathEvent(&srv, conn, player, GmStoryDeath_Removed, &body);
    assert(GameSrv_IsMapObjectOpen(&srv, 3) && !GameSrv_IsMapObjectOpen(&srv, 10185));

    // The player walks to the watch post: its shrine lights up.
    GmAgent *player_agent = GameSrv_GetAgent(&srv, player->agent_id);
    player_agent->model_id = CHAR_CLASS_PLAYER_BASE | player->player_id;
    player_agent->health_max = GameSrv_PlayerMaxHealth(player);
    player_agent->energy_max = GameSrv_PlayerMaxEnergy(player);
    player_agent->health = 1.f;
    const GmSpawnPoint *shrine = &srv.map_static_config->resurrection_points[0];
    assert(shrine->map_object == 24771);
    player_agent->position = shrine->pos;
    player_agent->position.x -= 1200.f;
    GameSrv_UpdateCombat(&srv);
    assert(stbds_arrlenu(srv.active_shrines) == 1 && srv.active_shrines[0] == 24771);
    player_agent->position.x -= 500.f;

    test_story_490_run(&srv, 5000);
    assert(player->objectives[2].completed);
    // 03:20:55: Kormir's demonstration kills the player (morale 85). It
    // comes back at the shrine 12 s later.
    bool died = false;
    for (int64_t ms = 0; ms < 150000; ms += 100) {
        test_story_advance(&srv, 100);
        GameSrv_UpdateCombat(&srv);
        if (player_agent->is_dead && !died) {
            died = true;
            assert(player->morale == 85);
        }
    }
    assert(died && !player_agent->is_dead);
    assert(player_agent->position.x == shrine->pos.x && player_agent->position.y == shrine->pos.y);
    assert(player->quests[0].stage == 3 && GameSrv_IsMapObjectOpen(&srv, 10185));
    assert(stbds_arrlenu(player->objectives) == 4 && player->objectives[3].objective_id == 551);
    // 03:22:11.084: the two skills of the profession and Resurrection Signet.
    assert(player->character.skill1 == 1506 && player->character.skill2 == 1490 && player->character.skill3 == 2);
    assert(bitmap_test_bit(player->character.unlocked_skills, 1506) && bitmap_test_bit(player->character.unlocked_skills, 2));

    // Five of the six aren't enough.
    for (size_t idx = 1; idx + 1 < ARRAY_SIZE(corsairs); ++idx) {
        GameSrv_RunStoryDeathEvent(&srv, conn, player, GmStoryDeath_Death, mobs[idx]);
    }
    test_story_490_run(&srv, 1000);
    assert(player->quests[0].stage == 3);
    GameSrv_RunStoryDeathEvent(&srv, conn, player, GmStoryDeath_Death, mobs[ARRAY_SIZE(corsairs) - 1]);
    test_story_490_run(&srv, 1000);
    assert(player->quests[0].stage == 4);
    test_story_490_run(&srv, 20000);

    // Another body later doesn't take the quest back.
    GameSrv_RunStoryDeathEvent(&srv, conn, player, GmStoryDeath_Removed, &body);
    test_story_490_run(&srv, 160000);
    assert(player->quests[0].stage == 4);

    Db_Close(&srv.database);
    remove("test_story_srv3.db");
}

static void test_combat_advance(GameSrv *srv, int64_t ms)
{
    srv->current_frame_time += ms;
    GameSrv_UpdateSkills(srv);
    GameSrv_UpdateCombat(srv);
    GameSrv_UpdatePickups(srv);
    GameSrv_UpdateStoryScripts(srv);
}

// Kormir (agent 10, an ally) joins the fight of a mob that attacks the
// player and its kill counts for the player. A mob attacks an ally on its
// own and the ally doesn't die. A click on a map without paths walks
// straight.
void test_combat_allies_490()
{
    const char *db_path = "test_combat_srv2.db";
    static GameSrv srv;
    GmPlayer *player = test_story_srv_490(&srv, db_path);
    static const uint8_t key[32] = {2};
    random_init(&srv.random, key);
    const GmMapPopulation *population = srv.map_static_config->population;
    srv.current_frame_time = 1000;
    srv.last_world_tick = 1000;

    GmAgent *player_agent = GameSrv_GetAgent(&srv, 8);
    player_agent->model_id = CHAR_CLASS_PLAYER_BASE | player->player_id;
    player_agent->health_max = 100000;
    player_agent->health = 1.f;
    GmAgent *kormir = GameSrv_GetAgent(&srv, 10);
    assert(kormir != NULL && kormir->map_agent->is_ally);

    GameSrv_CreateMapAgent(&srv, population, 14);
    GmAgent *mob = GameSrv_GetAgent(&srv, 16);
    assert(mob != NULL && mob->combat != NULL);
    mob->health_max = 10;
    uint32_t xp = mob->combat->xp;
    player_agent->position = mob->position;
    player_agent->position.x += 80.f;
    kormir->position = mob->position;
    kormir->position.y += 400.f;
    GameSrv_CancelAgentMovement(kormir);

    // The mob aggroes the player, then Kormir attacks it.
    test_combat_advance(&srv, 100);
    assert(mob->attack_target_id == 8);
    test_combat_advance(&srv, 100);
    assert(kormir->attack_target_id == 16);
    for (int step = 0; step < 100 && !mob->is_dead; ++step) {
        kormir->position = mob->position;
        kormir->position.y += 60.f;
        test_combat_advance(&srv, 100);
    }
    assert(mob->is_dead && mob->killer_id == 8 && player->character.experience == xp);
    assert(kormir->attack_target_id == 0 && mob->attack_target_id == 0);

    // Kormir (level 20) has 480 health like the official hits on him. A
    // second mob aggroes him without the player and Kormir fights back. Its
    // hits don't kill him.
    assert(kormir->health_max == 480);
    GameSrv_CreateMapAgent(&srv, population, 15);
    GmAgent *mob2 = GameSrv_PopulationAgent(&srv, 15);
    assert(mob2 != NULL && mob2->combat != NULL);
    static GmNpcCombat strong;
    strong = *mob2->combat;
    strong.damage_min = 2000;
    strong.damage_max = 2000;
    strong.health = 100000;
    mob2->combat = &strong;
    mob2->health_max = 100000;
    player_agent->position = mob2->position;
    player_agent->position.y += 5000.f;
    kormir->position = mob2->position;
    kormir->position.x += 300.f;
    GameSrv_CancelAgentMovement(kormir);
    test_combat_advance(&srv, 100);
    assert(mob2->attack_target_id == kormir->agent_id);
    for (int step = 0; step < 50; ++step) {
        mob2->position = kormir->position;
        mob2->position.x -= 60.f;
        test_combat_advance(&srv, 100);
    }
    assert(kormir->attack_target_id == mob2->agent_id && !kormir->is_dead && 0.f < kormir->health);

    // The test server has no paths so every click fails path finding.
    GmPos before = player_agent->position;
    GameSrv_MoveToCoord click = {GAME_CMSG_MOVE_TO_COORD, {before.x + 500.f, before.y}, before.plane};
    GameSrv_HandleMoveToCoord(&srv, player->player_id, &click);
    assert(player_agent->speed != 0.f && player_agent->destination.x == before.x + 500.f);

    stbds_arrfree(srv.quest_manifests);
    Db_Close(&srv.database);
    GmMapManifest_Free(srv.map_manifest);
    remove(db_path);
}

// The fights of 490 in a server without a client (see GmCombat.c). The
// answers follow the official ones of the recorded session: the kill of agent
// 16 at 03:19:26 to 03:19:31, the removal of its body (door 3 and objective
// 548) and the death and resurrection of the player at 03:20:55 to 03:21:55.
void test_combat_490()
{
    const char *db_path = "test_combat_srv.db";
    const char *trace_path = "build/test_combat_trace.jsonl";
    remove(trace_path);
    static GameSrv srv;
    GmPlayer *player = test_story_srv_490(&srv, db_path);
    uint16_t player_id = player->player_id;
    static const uint8_t key[32] = {1};
    random_init(&srv.random, key);
    const GmMapPopulation *population = srv.map_static_config->population;

    // The recorded combat of the NPC types is in the manifest: every
    // tutorial visit of the archive (13 deaths of 5131 and the hits of 5121
    // from 3 to 8).
    const GmNpcTemplate *npc5131 = NULL;
    const GmNpcTemplate *npc5121 = NULL;
    for (size_t idx = 0; idx < population->n_npcs; ++idx) {
        if (population->npcs[idx].npc_id == 5131) npc5131 = &population->npcs[idx];
        if (population->npcs[idx].npc_id == 5121) npc5121 = &population->npcs[idx];
    }
    assert(npc5131 != NULL && npc5131->has_combat && npc5131->combat.health == 1 && npc5131->combat.xp == 25);
    assert(npc5131->combat.deaths == 13 && npc5131->combat.n_drops != 0);
    assert(npc5121 != NULL && npc5121->has_combat && npc5121->combat.health == 70 && npc5121->combat.xp == 100);
    assert(npc5121->combat.damage_min == 3 && npc5121->combat.damage_max == 8 && npc5121->combat.attack_ms == 1330);
    assert(srv.map_static_config->n_resurrection_points == 1);

    GmAgent *player_agent = GameSrv_GetAgent(&srv, 8);
    player_agent->model_id = CHAR_CLASS_PLAYER_BASE | player_id;
    player_agent->health_max = GameSrv_PlayerMaxHealth(player);
    player_agent->energy_max = GameSrv_PlayerMaxEnergy(player);
    player_agent->energy_per_sec = GameSrv_PlayerEnergyPerSec(player, player_agent->energy_max);
    player_agent->health = 1.f;
    player_agent->energy = 1.f;
    assert(player_agent->health_max == 125 && player_agent->energy_max == 25);

    // Agent 16: the first mob (population.agents[14], NPC 5131) with drops
    // that always come so the answer is always the same.
    GameSrv_CreateMapAgent(&srv, population, 14);
    GmAgent *mob = GameSrv_GetAgent(&srv, 16);
    assert(mob != NULL && mob->combat == &npc5131->combat && mob->health_max == 1 && GameSrv_IsHostile(mob));
    static GmNpcCombat combat;
    combat = npc5131->combat;
    combat.deaths = 1;
    combat.n_drops = 2;
    combat.drops[0] = (GmNpcDrop) {npc5131->combat.drops[0].item, 1, false, true};
    combat.drops[1] = (GmNpcDrop) {npc5131->combat.drops[1].item, 1, false, false};
    mob->combat = &combat;
    GameSrv_SetFlag(&player->visible_agents, 16, true);
    // Out of its aggro range.
    player_agent->position = mob->position;
    player_agent->position.y += 1500.f;

    assert(MsgTrace_Start(trace_path) == 0);
    size_t line = 0;
    srv.current_frame_time = 1000;
    srv.last_world_tick = 1000;

    // 03:19:26.031: ATTACK_AGENT [16]. The player walks to it.
    GameSrv_AttackAgent attack = {GAME_CMSG_ATTACK_AGENT, 16, 0};
    GameSrv_HandleAttackAgent(&srv, player_id, &attack);
    test_combat_advance(&srv, 0);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_UPDATE_DESTINATION");
    assert(player_agent->attack_target_id == 16 && player_agent->speed != 0.f);

    // 03:19:30.484: next to it the first swing then the hit and the death.
    player_agent->position = mob->position;
    player_agent->position.x += 80.f;
    test_combat_advance(&srv, 100);
    // The mob aggroes the player and swings too.
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "unknown", "AGENT_PROPERTY_UPDATE_INT_TARGET",
        "AGENT_PROPERTY_UPDATE_INT", "unknown", "AGENT_PROPERTY_UPDATE_INT_TARGET");
    assert(mob->attack_target_id == 8 && player_agent->hit_ms != 0);
    test_combat_advance(&srv, 650);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT",
        "WORLD_SIMULATION_TICK", "AGENT_PROPERTY_UPDATE_FLOAT_TARGET", "AGENT_UPDATE_EFFECTS", "CREATE_NAMED_ITEM",
        "ITEM_DROP_SOURCE", "WORLD_CREATE_AGENT", "CHARACTER_FACTION_UPDATE", "CREATE_NAMED_ITEM", "WORLD_CREATE_AGENT",
        "AGENT_STOP_MOVING", "unknown");
    assert(mob->is_dead && player_agent->attack_target_id == 0 && mob->attack_target_id == 0);
    assert(player->character.experience == 25);
    // Property 8 [player, 0] 0.6 s after the death.
    test_combat_advance(&srv, 600);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT");

    // The body goes 45 s after the death. Door 3 opens with it and objective
    // 548 is complete 4.72 s later (03:20:16.388 and 03:20:21.109).
    GmObjectiveEntry objective = {548, false};
    stbds_arrput(player->objectives, objective);
    test_combat_advance(&srv, 45000 - 600);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_REMOVE_AGENT", "MANIPULATE_MAP_OBJECT", "MANIPULATE_MAP_OBJECT2");
    assert(GameSrv_GetAgent(&srv, 16) == NULL && GameSrv_IsMapObjectOpen(&srv, 3));
    test_combat_advance(&srv, 4720);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "MISSION_OBJECTIVE_COMPLETE", "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER");

    // A 5121 (70 health) aggroes the player and its first hit kills it.
    size_t idx5121 = 0;
    while (population->agents[idx5121].model_id != (CHAR_CLASS_MONSTER_BASE | 5121)) {
        ++idx5121;
    }
    GameSrv_CreateMapAgent(&srv, population, idx5121);
    GmAgent *brute = GameSrv_PopulationAgent(&srv, (int32_t)idx5121);
    assert(brute != NULL && brute->combat == &npc5121->combat);
    GameSrv_SetFlag(&player->visible_agents, brute->agent_id, true);
    player_agent->position = brute->position;
    player_agent->position.x += 300.f;
    // Without a hit for long the regeneration would start.
    player_agent->health = 0.01f;
    player_agent->last_combat_ms = 0;
    test_combat_advance(&srv, 0);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_UPDATE_SPEED", "AGENT_UPDATE_DESTINATION");
    brute->position = player_agent->position;
    brute->position.x -= 80.f;
    test_combat_advance(&srv, 100);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_STOP_MOVING", "unknown",
        "AGENT_PROPERTY_UPDATE_INT_TARGET");
    test_combat_advance(&srv, 572);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_PROPERTY_UPDATE_INT", "WORLD_SIMULATION_TICK",
        "AGENT_PROPERTY_UPDATE_FLOAT_TARGET", "unknown", "CHARACTER_FACTION_UPDATE", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_PROPERTY_UPDATE_FLOAT", "AGENT_PROPERTY_UPDATE_INT", "AGENT_UPDATE_EFFECTS", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_PROPERTY_UPDATE_FLOAT", "AGENT_PLAYER_DIE", "unknown", "AGENT_UPDATE_SPEED", "AGENT_MOVE_TO_POINT");
    assert(player_agent->is_dead && player->morale == 85);
    assert(player_agent->health_max == 110 && player_agent->energy_max == 22);

    // 2 s later the countdown and 10 s after it the resurrection at the
    // shrine with the death penalty.
    test_combat_advance(&srv, 2000);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "INSTANCE_COUNTDOWN");
    test_combat_advance(&srv, 10000);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "INSTANCE_COUNTDOWN_STOP", "MISSION_STREAM_START",
        "WORLD_SIMULATION_TICK", "AGENT_UPDATE_DIRECTION", "AGENT_UPDATE_POSITION", "AGENT_UPDATE_EFFECTS",
        "AGENT_PROPERTY_UPDATE_FLOAT", "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_FLOAT",
        "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_FLOAT", "unknown");
    assert(!player_agent->is_dead && player_agent->health == 1.f);
    assert(player_agent->position.plane == 44 && fabsf(player_agent->position.x - 10508.0811f) < 1.f);

    // 60 s after the death the death penalty goes.
    // The player came back at the shrine so it lights up (03:20:21.241 on the
    // official servers, where the player walked by it first).
    test_combat_advance(&srv, 60000 - 12000);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "MANIPULATE_MAP_OBJECT", "unknown", "CHARACTER_FACTION_UPDATE", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_PROPERTY_UPDATE_FLOAT", "AGENT_PROPERTY_UPDATE_INT");
    assert(player->morale == 100 && player_agent->health_max == 125);

    MsgTrace_Stop();
    stbds_arrfree(srv.quest_manifests);
    stbds_arrfree(srv.open_map_objects);
    stbds_arrfree(player->quests);
    stbds_arrfree(player->objectives);
    stbds_arrfree(player->visible_agents);
    stbds_arrfree(player->sent_items);
    stbds_arrfree(player->story_runs);
    stbds_arrfree(player->hint_queue);
    Db_Close(&srv.database);
    GmMapManifest_Free(srv.map_manifest);
    remove(db_path);
}

// The max health and energy of a Warrior and the end of the natural
// regeneration at full health (23:16:41.623 to 23:16:47.629 of the Warrior's
// official trace: three pips of 0.02, 0.04 and 0.06 then property 32
// [player, 0] once the health is full).
void test_combat_regen_490()
{
    const char *db_path = "test_combat_srv3.db";
    const char *trace_path = "build/test_combat_regen_trace.jsonl";
    remove(trace_path);
    static GameSrv srv;
    GmPlayer *player = test_story_srv_490(&srv, db_path);
    srv.current_frame_time = 1000;
    srv.last_world_tick = 1000;

    player->character.primary_profession = Profession_Warrior;
    player->character.level = 1;
    assert(GameSrv_PlayerMaxHealth(player) == 100 && GameSrv_PlayerMaxEnergy(player) == 20);
    assert(fabsf(GameSrv_PlayerEnergyPerSec(player, 20) - 0.033f) < 0.0001f);
    player->morale = 85;
    assert(GameSrv_PlayerMaxHealth(player) == 85 && GameSrv_PlayerMaxEnergy(player) == 17);
    assert(fabsf(GameSrv_PlayerEnergyPerSec(player, 17) - 0.0388f) < 0.0001f);
    player->morale = 100;
    player->character.level = 2;
    assert(GameSrv_PlayerMaxHealth(player) == 120);
    player->character.level = 1;
    // The official Ranger at 23:56:30: 100 health, 25 energy and 0.0396.
    player->character.primary_profession = Profession_Ranger;
    assert(GameSrv_PlayerMaxHealth(player) == 100 && GameSrv_PlayerMaxEnergy(player) == 25);
    assert(fabsf(GameSrv_PlayerEnergyPerSec(player, 25) - 0.0396f) < 0.0001f);
    player->character.primary_profession = Profession_Warrior;

    GmAgent *player_agent = GameSrv_GetAgent(&srv, 8);
    player_agent->model_id = CHAR_CLASS_PLAYER_BASE | player->player_id;
    player_agent->health_max = GameSrv_PlayerMaxHealth(player);
    player_agent->health = 0.76f;
    player_agent->last_combat_ms = srv.current_frame_time;

    assert(MsgTrace_Start(trace_path) == 0);
    size_t line = 0;
    test_combat_advance(&srv, 4999);
    assert(player_agent->regen_pips == 0);
    for (uint32_t pips = 1; pips <= 3; ++pips) {
        test_combat_advance(&srv, pips == 1 ? 1 : 2000);
        TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_PROPERTY_UPDATE_FLOAT");
        assert(player_agent->regen_pips == pips && fabsf(player_agent->health_per_sec - 0.02f * (float)pips) < 0.0001f);
    }
    // Full health 2 s later: property 32 and no more pips.
    player_agent->health = 1.f;
    test_combat_advance(&srv, 2000);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_PROPERTY_UPDATE_INT");
    assert(player_agent->regen_pips == 0 && player_agent->health_per_sec == 0.f);
    test_combat_advance(&srv, 10000);
    assert(player_agent->regen_pips == 0);

    MsgTrace_Stop();
    stbds_arrfree(srv.quest_manifests);
    Db_Close(&srv.database);
    GmMapManifest_Free(srv.map_manifest);
    remove(db_path);
}

static bool test_file_contains(const char *path, const char *text)
{
    char *content = test_read_file(path);
    bool found = content != NULL && strstr(content, text) != NULL;
    free(content);
    return found;
}

// Experience, levels and attributes like the official Dervish on 490: a
// level up (03:24:02.106 to 03:24:02.130 but from a kill), the attribute
// points spent at 03:25:00 to 03:25:38 and the load of 556 after them
// (03:26:13.080 and 03:26:13.098).
void test_level_490()
{
    assert(GmLevel_ExperienceFor(1) == 0 && GmLevel_ExperienceFor(2) == 2000 && GmLevel_ExperienceFor(3) == 4600);
    assert(GmLevel_ExperienceFor(20) == 140600);
    assert(GmLevel_ForExperience(1999) == 1 && GmLevel_ForExperience(2000) == 2 && GmLevel_ForExperience(1000000) == 20);
    assert(GmLevel_AttributePoints(1) == 0 && GmLevel_AttributePoints(2) == 5 && GmLevel_AttributePoints(10) == 45);
    assert(GmLevel_AttributePoints(20) == 170);
    assert(GmLevel_RankCost(1) == 1 && GmLevel_RankCost(2) == 3 && GmLevel_RankCost(12) == 97);

#define EXPECT_SMSG_SIZE(header, type) \
    assert(GAME_SMSG_FORMATS[(header) & ~GAME_SMSG_MASK].unpack_size == sizeof(type))
    EXPECT_SMSG_SIZE(GAME_SMSG_AGENT_UPDATE_ATTRIBUTE_POINTS, GameSrv_UpdateAgentAttributePoints);
    EXPECT_SMSG_SIZE(GAME_SMSG_AGENT_UPDATE_FREE_ATTRIBUTE_POINTS, GameSrv_AgentAttributePointsValue);
    EXPECT_SMSG_SIZE(GAME_SMSG_AGENT_UPDATE_MAX_ATTRIBUTE_POINTS, GameSrv_AgentAttributePointsValue);
    EXPECT_SMSG_SIZE(GAME_SMSG_AGENT_UPDATE_ATTRIBUTE, GameSrv_AgentUpdateAttribute);
    EXPECT_SMSG_SIZE(GAME_SMSG_MASK | 54, GameSrv_Unk54);
    EXPECT_SMSG_SIZE(GAME_SMSG_MASK | 74, GameSrv_Unk74);
    assert(GAME_CMSG_FORMATS[GAME_CMSG_ATTRIBUTE_INCREASE & ~GAME_CMSG_MASK].unpack_size == sizeof(GameSrv_ChangeAttribute));
    assert(GAME_CMSG_FORMATS[GAME_CMSG_ATTRIBUTE_DECREASE & ~GAME_CMSG_MASK].unpack_size == sizeof(GameSrv_ChangeAttribute));
#undef EXPECT_SMSG_SIZE

    const char *db_path = "test_level_srv.db";
    const char *trace_path = "build/test_level_trace.jsonl";
    remove(trace_path);
    static GameSrv srv;
    GmPlayer *player = test_story_srv_490(&srv, db_path);
    uint16_t player_id = player->player_id;
    GameConnection *conn = GameSrv_GetConnection(&srv, 1);
    srv.current_frame_time = 1000;
    srv.last_world_tick = 1000;
    player->character.primary_profession = Profession_Dervish;
    player->character.level = 1;
    player->character.experience = 1975;
    GmAgent *player_agent = GameSrv_GetAgent(&srv, 8);
    player_agent->health_max = GameSrv_PlayerMaxHealth(player);
    player_agent->health = 1.f;
    assert(player_agent->health_max == 125);

    // Level 1 sends no attributes.
    assert(MsgTrace_Start(trace_path) == 0);
    size_t line = 0;
    GameSrv_SendAgentAttributePoints(&srv, conn, player);
    GameSrv_SendPlayerAttributes(&srv, conn, player);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_UPDATE_ATTRIBUTE_POINTS");

    // The kill that reaches 2000.
    GameSrv_GiveExperience(&srv, conn, player, 25, false);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "CHARACTER_FACTION_UPDATE", "CHARACTER_FACTION_UPDATE",
        "CHARACTER_FACTION_UPDATE", "CHARACTER_FACTION_UPDATE", "AGENT_UPDATE_MAX_ATTRIBUTE_POINTS",
        "AGENT_UPDATE_FREE_ATTRIBUTE_POINTS", "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT",
        "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "AGENT_PROPERTY_UPDATE_INT");
    assert(player->character.level == 2 && player->character.experience == 2000);
    assert(player->character.skill_points == 1 && player->character.skill_points_total == 1);
    assert(player_agent->health_max == 145 && GameSrv_PlayerFreeAttributePoints(player) == 5);
    // The same fields as the official ones.
    assert(test_file_contains(trace_path, "{\"t\":\"dword\",\"v\":14},{\"t\":\"dword\",\"v\":1}"));
    assert(test_file_contains(trace_path, "{\"t\":\"dword\",\"v\":37},{\"t\":\"agent\",\"v\":8},{\"t\":\"dword\",\"v\":2}"));
    assert(test_file_contains(trace_path, "{\"t\":\"dword\",\"v\":42},{\"t\":\"agent\",\"v\":8},{\"t\":\"dword\",\"v\":145}"));
    assert(test_file_contains(trace_path, "{\"t\":\"dword\",\"v\":20},{\"t\":\"agent\",\"v\":8},{\"t\":\"dword\",\"v\":7}"));

    // 03:25:00 to 03:25:38: Scythe Mastery, Earth Prayers, Mysticism then
    // Scythe Mastery again (2 points).
    static const uint32_t spent[] = {Attribute_ScytheMastery, Attribute_EarthPrayers, Attribute_Mysticism, Attribute_ScytheMastery};
    static const uint32_t left[] = {4, 3, 2, 0};
    GameSrv_ChangeAttribute change = {GAME_CMSG_ATTRIBUTE_INCREASE, 8, 0, 0};
    for (size_t idx = 0; idx < ARRAY_SIZE(spent); ++idx) {
        change.attribute = spent[idx];
        GameSrv_HandleChangeAttribute(&srv, player_id, &change);
        TEST_EXPECT_ANSWER(&srv, trace_path, &line, "unknown", "AGENT_UPDATE_FREE_ATTRIBUTE_POINTS",
            "AGENT_UPDATE_ATTRIBUTE");
        assert(GameSrv_PlayerFreeAttributePoints(player) == left[idx]);
    }
    assert(player->attributes[Attribute_ScytheMastery] == 2 && player->attributes[Attribute_EarthPrayers] == 1);
    assert(player->attributes[Attribute_Mysticism] == 1 && GmSkills_AttributeRank(player, Attribute_ScytheMastery) == 2);

    // No points left, an attribute of another profession, another agent and
    // a refund in an explorable get no answer.
    change.attribute = Attribute_WindPrayers;
    GameSrv_HandleChangeAttribute(&srv, player_id, &change);
    change.attribute = Attribute_Strength;
    player->character.level = 3;
    GameSrv_HandleChangeAttribute(&srv, player_id, &change);
    change.agent_id = 10;
    change.attribute = Attribute_WindPrayers;
    GameSrv_HandleChangeAttribute(&srv, player_id, &change);
    change.header = GAME_CMSG_ATTRIBUTE_DECREASE;
    change.agent_id = 8;
    change.attribute = Attribute_ScytheMastery;
    GameSrv_HandleChangeAttribute(&srv, player_id, &change);
    test_expect_answer(&srv, trace_path, &line, NULL, 0);
    player->character.level = 2;
    assert(player->attributes[Attribute_ScytheMastery] == 2 && player->attributes[Attribute_Strength] == 0);

    // The ranks are kept and the load of 556 sends [8, 0, 5] and the ranks.
    memset(player->attributes, 0, sizeof(player->attributes));
    GameSrv_LoadPlayerAttributes(&srv, player);
    assert(player->attributes[Attribute_ScytheMastery] == 2 && player->attributes[Attribute_Mysticism] == 1);
    GameSrv_SendAgentAttributePoints(&srv, conn, player);
    GameSrv_SendPlayerAttributes(&srv, conn, player);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "AGENT_UPDATE_ATTRIBUTE_POINTS", "AGENT_UPDATE_ATTRIBUTES");

    MsgTrace_Stop();
    stbds_arrfree(srv.quest_manifests);
    stbds_arrfree(player->visible_agents);
    Db_Close(&srv.database);
    GmMapManifest_Free(srv.map_manifest);
    remove(db_path);
}

// The skills of the Dervish on 490 with their stats from Gw.exe. Vital Boon
// follows the official messages of 03:23:14.687 (a use while the player
// walked and a click during the cast) to 03:23:35.744. Pious Assault on the
// player itself is refused like at 03:22:38.425.
void test_skills_490()
{
    const char *db_path = "test_skills_srv.db";
    const char *trace_path = "build/test_skills_trace.jsonl";
    remove(trace_path);
    static GameSrv srv;
    GmPlayer *player = test_story_srv_490(&srv, db_path);
    uint16_t player_id = player->player_id;
    srv.current_frame_time = 1000;
    srv.last_world_tick = 1000;

    GmSkill vital_boon = {0};
    vital_boon.skill_id = GM_SKILL_VITAL_BOON;
    vital_boon.type = GmSkillType_Enchantment;
    vital_boon.profession = Profession_Dervish;
    vital_boon.attribute = 43;
    vital_boon.energy_cost = 5;
    vital_boon.activation = 1.f;
    vital_boon.aftercast = 0.75f;
    vital_boon.duration0 = 20;
    vital_boon.duration15 = 20;
    vital_boon.recharge = 8;
    vital_boon.scale0 = 75;
    vital_boon.scale15 = 200;
    vital_boon.bonus0 = 40;
    vital_boon.bonus15 = 100;
    vital_boon.caster_body_animation = 1350;
    GmSkills_Add(&vital_boon);
    GmSkill pious_assault = {0};
    pious_assault.skill_id = GM_SKILL_PIOUS_ASSAULT;
    pious_assault.type = GmSkillType_Attack;
    pious_assault.profession = Profession_Dervish;
    pious_assault.attribute = 41;
    pious_assault.target = GmSkillTarget_Foe;
    pious_assault.energy_cost = 5;
    pious_assault.recharge = 12;
    pious_assault.scale0 = 10;
    pious_assault.scale15 = 20;
    GmSkills_Add(&pious_assault);
    assert(GmSkills_Get(GM_SKILL_VITAL_BOON)->recharge == 8 && GmSkills_Get(7) == NULL);
    assert(GmSkills_AtRank(75, 200, 0) == 75 && GmSkills_AtRank(75, 200, 15) == 200 && GmSkills_AtRank(10, 20, 3) == 12);

    player->character.primary_profession = Profession_Dervish;
    player->character.level = 1;
    player->character.skill1 = GM_SKILL_VITAL_BOON;
    player->character.skill2 = GM_SKILL_PIOUS_ASSAULT;
    player->character.skill3 = GM_SKILL_RESURRECTION_SIGNET;
    GmAgent *player_agent = GameSrv_GetAgent(&srv, 8);
    player_agent->model_id = CHAR_CLASS_PLAYER_BASE | player_id;
    player_agent->health_max = GameSrv_PlayerMaxHealth(player);
    player_agent->energy_max = GameSrv_PlayerMaxEnergy(player);
    player_agent->health = 1.f;
    player_agent->energy = 1.f;
    assert(player_agent->health_max == 125 && player_agent->energy_max == 25);

    assert(MsgTrace_Start(trace_path) == 0);
    size_t line = 0;

    // 03:22:38.425: Pious Assault on the player: "Invalid attack target."
    GameSrv_UseSkill use = {GAME_CMSG_USE_ATTACK_SKILL, GM_SKILL_PIOUS_ASSAULT, 0, 8, 0};
    GameSrv_HandleUseSkill(&srv, player_id, &use);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "CHAT_MESSAGE_CORE", "CHAT_MESSAGE_SERVER", "SKILL_INTERUPTED");
    assert(player_agent->energy == 1.f && player_agent->attack_target_id == 0);

    // 03:23:14.687: Vital Boon while the player walks.
    player_agent->speed = player_agent->speed_base;
    player_agent->destination = player_agent->position;
    player_agent->destination.x += 1000.f;
    use = (GameSrv_UseSkill) {GAME_CMSG_USE_SKILL, GM_SKILL_VITAL_BOON, 0, 0, 0};
    GameSrv_HandleUseSkill(&srv, player_id, &use);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "SKILL_ACTIVATE", "AGENT_PROPERTY_UPDATE_FLOAT",
        "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT", "AGENT_STOP_MOVING");
    // Property 62 [player, -0.2] as the official 3192704205.
    assert(test_file_contains(trace_path, "{\"t\":\"dword\",\"v\":62},{\"t\":\"agent\",\"v\":8},{\"t\":\"dword\",\"v\":3192704205}"));
    assert(fabsf(player_agent->energy - 0.8f) < 0.0001f && player_agent->speed == 0.f);
    // A second use during the cast is refused.
    GameSrv_HandleUseSkill(&srv, player_id, &use);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "SKILL_INTERUPTED");

    // +0.334 s: a click during the cast waits.
    test_combat_advance(&srv, 334);
    GameCliMsg click = {0};
    click.move_to_coord = (GameSrv_MoveToCoord) {GAME_CMSG_MOVE_TO_COORD, {player_agent->position.x - 400.f, player_agent->position.y}, 0};
    assert(GameSrv_QueueMoveDuringCast(&srv, player, &click));
    assert(player_agent->speed == 0.f);

    // +1.05 s: the activation ends with the effect.
    test_combat_advance(&srv, 666);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "SKILL_RECHARGE", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_PROPERTY_UPDATE_INT", "EFFECT_APPLIED", "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_UPDATE_EFFECTS", "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT");
    // EFFECT_APPLIED [8, 1506, 0, effect, 20.0] and property 42 [8, 165].
    assert(test_file_contains(trace_path, "{\"t\":\"dword\",\"v\":1101004800}"));
    assert(test_file_contains(trace_path, "{\"t\":\"dword\",\"v\":42},{\"t\":\"agent\",\"v\":8},{\"t\":\"dword\",\"v\":165}"));
    assert(player_agent->health_max == 165 && player_agent->effects == 0x80 && player_agent->n_skill_effects == 1);
    assert(fabsf(player_agent->health - 125.f / 165.f) < 0.0001f);

    // +1.818 s: the aftercast ends then the click is done.
    test_combat_advance(&srv, 750);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "SKILL_CANCEL", "AGENT_PROPERTY_UPDATE_INT",
        "AGENT_MOVE_TO_POINT");
    assert(player_agent->cast_skill_id == 0 && player_agent->speed != 0.f);
    GameSrv_CancelAgentMovement(player_agent);

    // +9.075 s: it recharged.
    test_combat_advance(&srv, 7250);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "SKILL_RECHARGED");
    assert(player->skill_recharge_ms[0] == 0);

    // +21.057 s: the effect ends.
    test_combat_advance(&srv, 12000);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "WORLD_SIMULATION_TICK", "AGENT_PROPERTY_UPDATE_INT", "EFFECT_REMOVED",
        "AGENT_PROPERTY_UPDATE_INT", "AGENT_PROPERTY_UPDATE_INT", "AGENT_UPDATE_EFFECTS", "AGENT_PROPERTY_UPDATE_INT");
    assert(player_agent->health_max == 125 && player_agent->effects == 0 && player_agent->n_skill_effects == 0);
    assert(player_agent->health == 1.f);

    // Resurrection Signet has nobody to target.
    use = (GameSrv_UseSkill) {GAME_CMSG_USE_SKILL, GM_SKILL_RESURRECTION_SIGNET, 0, 8, 0};
    GameSrv_HandleUseSkill(&srv, player_id, &use);
    TEST_EXPECT_ANSWER(&srv, trace_path, &line, "SKILL_INTERUPTED");

    // Pious Assault on a mob: its swing starts with property 50 and the hit
    // ends with its recharge.
    const GmMapPopulation *population = srv.map_static_config->population;
    GameSrv_CreateMapAgent(&srv, population, 14);
    GmAgent *mob = GameSrv_GetAgent(&srv, 16);
    assert(mob != NULL && mob->combat != NULL);
    mob->health_max = 1000;
    GameSrv_SetFlag(&player->visible_agents, 16, true);
    player_agent->position = mob->position;
    player_agent->position.x += 80.f;
    use = (GameSrv_UseSkill) {GAME_CMSG_USE_ATTACK_SKILL, GM_SKILL_PIOUS_ASSAULT, 0, 16, 0};
    GameSrv_HandleUseSkill(&srv, player_id, &use);
    assert(player_agent->attack_target_id == 16 && player_agent->attack_skill_id == GM_SKILL_PIOUS_ASSAULT);
    test_combat_advance(&srv, 100);
    assert(player_agent->swing_skill_id == GM_SKILL_PIOUS_ASSAULT && fabsf(player_agent->energy - 0.6f) < 0.05f);
    assert(test_file_contains(trace_path, "{\"t\":\"dword\",\"v\":50},{\"t\":\"agent\",\"v\":8},{\"t\":\"agent\",\"v\":16},{\"t\":\"dword\",\"v\":1490}"));
    float before = mob->health;
    test_combat_advance(&srv, 700);
    assert(player_agent->swing_skill_id == 0 && player->skill_recharge_ms[1] != 0);
    // The damage of the scythe (4 to 6) and 10 more.
    assert(14.f / 1000.f - 0.0001f <= before - mob->health);

    // A death ends the effects.
    use = (GameSrv_UseSkill) {GAME_CMSG_USE_SKILL, GM_SKILL_VITAL_BOON, 0, 0, 0};
    GameSrv_HandleUseSkill(&srv, player_id, &use);
    test_combat_advance(&srv, 1000);
    assert(player_agent->n_skill_effects == 1 && player_agent->health_max == 165);
    GameSrv_KillAgent(&srv, player_agent, mob);
    assert(player_agent->n_skill_effects == 0 && player_agent->cast_skill_id == 0);

    MsgTrace_Stop();
    stbds_arrfree(srv.quest_manifests);
    Db_Close(&srv.database);
    GmMapManifest_Free(srv.map_manifest);
    remove(db_path);
}

// The chest of 490 drops a weapon of the player's profession: the Dervish's
// scythe (03:16:55), the Warrior's sword (23:07:34), the Ranger's bow
// (23:58:29) and the Monk's Starter Holy Rod (05:44:51) of the official
// traces. A Paragon wasn't recorded and gets the first one's.
void test_chest_professions_490()
{
    static const struct { Profession profession; uint32_t model_id; } cases[] = {
        {Profession_Dervish, 15591},
        {Profession_Warrior, 2982},
        {Profession_Ranger, 477},
        {Profession_Monk, 2787},
        {Profession_Paragon, 15591},
    };
    const char *db_path = "test_chest_srv.db";
    for (size_t idx = 0; idx < ARRAY_SIZE(cases); ++idx) {
        static GameSrv srv;
        GmPlayer *player = test_story_srv_490(&srv, db_path);
        player->character.primary_profession = cases[idx].profession;
        GmAgent *player_agent = GameSrv_GetAgent(&srv, 8);
        GmAgent *chest = GameSrv_GetAgent(&srv, 9);
        player_agent->position = chest->position;
        player_agent->position.x += 50.f;
        GameSrv_InteractAgent open_chest = {GAME_CMSG_INTERACT_GADGET, 9, 0};
        GameSrv_HandleInteractGadget(&srv, player->player_id, &open_chest);
        assert(chest->chest_opened);
        GmAgent *item_agent = GameSrv_GetAgent(&srv, 16);
        assert(item_agent != NULL && item_agent->agent_type == AgentType_Item);
        assert(GameSrv_GetItemById(&srv, item_agent->model_id)->model_id == cases[idx].model_id);
        assert(GameSrv_GetAgent(&srv, 17) == NULL);
        stbds_arrfree(srv.quest_manifests);
        Db_Close(&srv.database);
        GmMapManifest_Free(srv.map_manifest);
    }
    remove(db_path);
}

// A character that left 490 during the tutorial starts it over when it comes
// back (05:53:45 in the Monk's official trace): QUEST_GENERAL_INFO of 675 then
// QUEST_REMOVE before INSTANCE_LOAD_FINISH, its doors closed and the map's
// objectives cleared so `on_enter` gives "Speak to Kormir." again.
void test_story_restart_490()
{
    const char *db_path = "test_restart_srv.db";
    static GameSrv srv;
    GmPlayer *player = test_story_srv_490(&srv, db_path);
    GmUuid char_id = player->char_id;

    // The doors of stages 2 and 3 were open and two objectives sent.
    GmQuestEntry entry = {.quest_id = 675, .map_id = 490, .stage = 3, .completed = false};
    assert(Db_SetCharacterQuest(&srv.database, char_id, &entry) == 0);
    GmObjectiveEntry objective = {546, true};
    assert(Db_SetCharacterObjective(&srv.database, char_id, 490, &objective) == 0);
    objective = (GmObjectiveEntry) {547, false};
    assert(Db_SetCharacterObjective(&srv.database, char_id, 490, &objective) == 0);

    stbds_arrfree(srv.open_map_objects);
    stbds_arrfree(player->quests);
    stbds_arrfree(player->objectives);
    GameSrv_LoadPlayerStory(&srv, player);
    assert(stbds_arrlenu(player->quests) == 0 && stbds_arrlenu(player->objectives) == 0);
    assert(stbds_arrlenu(player->restarted_quests) == 1 && player->restarted_quests[0].quest_id == 675);
    assert(stbds_arrlenu(srv.open_map_objects) == 0);

    // Kept out of the database so the next map doesn't have it either.
    GmQuestEntry *quests = NULL;
    assert(Db_GetCharacterQuests(&srv.database, char_id, &quests) == 0 && stbds_arrlenu(quests) == 0);
    stbds_arrfree(quests);
    GmObjectiveEntry *objectives = NULL;
    assert(Db_GetCharacterObjectives(&srv.database, char_id, 490, &objectives) == 0 && stbds_arrlenu(objectives) == 0);
    stbds_arrfree(objectives);

    // The quest log the client gets still has it until QUEST_REMOVE.
    GameConnection *conn = GameSrv_GetConnection(&srv, player->conn_token);
    assert(conn != NULL);
    size_t before = conn->outgoing.len;
    GameSrv_SendQuestGeneralInfos(&srv, conn, player);
    assert(before < conn->outgoing.len);
    before = conn->outgoing.len;
    GameSrv_SendRestartedQuests(&srv, conn, player);
    assert(before < conn->outgoing.len && stbds_arrlenu(player->restarted_quests) == 0);
    before = conn->outgoing.len;
    GameSrv_SendQuestGeneralInfos(&srv, conn, player);
    assert(before == conn->outgoing.len);

    // A completed 675 stays completed.
    entry.completed = true;
    assert(Db_SetCharacterQuest(&srv.database, char_id, &entry) == 0);
    GameSrv_LoadPlayerStory(&srv, player);
    assert(stbds_arrlenu(player->quests) == 1 && stbds_arrlenu(player->restarted_quests) == 0);

    stbds_arrfree(srv.quest_manifests);
    stbds_arrfree(srv.open_map_objects);
    stbds_arrfree(player->quests);
    stbds_arrfree(player->objectives);
    Db_Close(&srv.database);
    GmMapManifest_Free(srv.map_manifest);
    remove(db_path);
}

int main()
{
    MsgTrace_Init();
    test_parse_u16();
    test_parse_ipv4();
    test_parse_ipv6();
    test_webgate_rate_limit();
    test_gzip_round_trip();
    test_connection_details();
    test_http_response();
    test_game_address();
    test_explorable_instances();
    test_agent_waypoints();
    test_path_off_mesh_and_doors();
    test_db_logs();
    test_always_show_login_message();
    test_bitmap_helpers();
    test_msgpack_cinematic();
    test_msgpack_map_population();
    test_db_character_bitmaps();
    test_db_migrations_embedded();
    test_map_manifests_embedded();
    test_map_manifest_invalid();
    test_msgpack_story();
    test_story_490();
    test_db_story();
    test_entry_cinematics();
    test_map_population_order();
    test_msgdump();
    test_msgnames();
    test_msgtrace();
    test_msgpack_nested_struct();
    // Last since it moves the app data folder.
    test_map_manifest_hosted();
    // Loads the manifest of 556 from the app data folder it set.
    test_story_dialogs_490();
    test_story_490_waiting();
    test_story_490_corsairs();
    test_loot_490();
    test_combat_490();
    test_combat_allies_490();
    test_combat_regen_490();
    test_skills_490();
    test_chest_professions_490();
    test_story_restart_490();
    test_level_490();

    return 0;
}
