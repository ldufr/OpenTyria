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
    // The characters table, its mode_flags and entered_game columns and the
    // larger map bitmaps.
    static const unsigned versions[] = {1, 5, 6, 7};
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
        fprintf(stderr, "%s doesn't read back the same. Rewrite it with `Mapper gen-map-population`.\n", path);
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
    test_db_logs();
    test_always_show_login_message();
    test_bitmap_helpers();
    test_msgpack_cinematic();
    test_msgpack_map_population();
    test_db_character_bitmaps();
    test_db_migrations_embedded();
    test_map_manifests_embedded();
    test_map_manifest_invalid();
    test_msgdump();
    test_msgnames();
    test_msgtrace();
    test_msgpack_nested_struct();
    // Last since it moves the app data folder.
    test_map_manifest_hosted();

    return 0;
}
