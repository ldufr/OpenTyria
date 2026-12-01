#pragma once

// Attaches to a running client and prints the messages it sends and
// receives.
//
// Every hooked message is also written to a log file with one JSON object per
// line:
//
//   {"time":"2026-11-25T10:15:00.123Z","src":"client","client":"official","hook":"recv",
//    "channel":"auth","header":3,"name":"AUTH_SMSG_REQUEST_RESPONSE","exact":false,
//    "size":24,"fields":[{"t":"dword","v":2},{"t":"dword","v":0}],"data":"03000000..."}
//
// `data` is the message as the client holds it in memory (the decoded struct
// and not the encrypted bytes on the wire). Only `send` knows the real size.
// For the other hooks the size is an upper bound from the message's format in
// msgdefs.c so `data` can end with bytes that aren't part of the message. The
// console filter for noisy messages doesn't apply to the log.
//
// `fields` is `data` decoded with the message's format in msgdefs.c the same
// way the server's own trace is (see msgtrace.h and msgdump.h) so the two can
// be compared field by field. `auth_send` holds one 4 bytes slot per field
// with a pointer in place of a blob, string or array. Its fields are only
// decoded when every field is a 4 bytes number.
//
// `client` is "patched" when the client was patched for OpenTyria (see
// PatchGw.c) and "official" when it's the unmodified client. It's read from
// the client's memory when the tracer attaches so it doesn't depend on the
// name of the executable. The default log file is
// `traces/trace-packets-<client>-<time>.jsonl`. `--expect-client official` or
// `--expect-client patched` refuses to attach to the other kind.
//
// The log is on by default in debug builds. `--log` turns it on in release
// builds and `--no-log` turns it off. `--quiet` only prints the lines about
// attaching and leaves out one line per message.
//
// `--player-pos` also writes where the player is about four times a second
// while it changes. The position is read from the client's memory like
// `draw-map` does and the line has no channel or header so the tools that read
// messages skip it:
//
//   {"time":"2026-11-25T10:15:00.123Z","src":"client","client":"official","hook":"player_pos",
//    "name":"player_pos","agent":12,"x":1234.5,"y":-678.9,"plane":0}

#if (defined(_MSC_VER) && defined(_DEBUG)) || (!defined(_MSC_VER) && !defined(NDEBUG))
# define RT_TRACE_LOG_DEFAULT true
#else
# define RT_TRACE_LOG_DEFAULT false
#endif

#define RT_TRACE_PACKETS_USAGE "[--proc Gw.exe] [--pid PID] [--opcodes PATH] [--trace-cmsg] [--expect-client official|patched] [--log | --no-log] [--log-file PATH] [--quiet] [--player-pos]"

// How often `--player-pos` reads the position.
#define RT_PLAYER_POS_MS 250

typedef struct RtTracePackets {
    RtProcess *proc;
    uint32_t   auth_send_packet_ctx;
    FILE      *log;
    // "official", "patched" or "unknown" (see RtTracePackets_ClientKind).
    const char *client;
    bool        quiet;

    // `--player-pos`: the pointers RtGw_Init finds (see rt_pygw.c).
    bool        player_pos;
    // `--player-pos` was given but the agents weren't found.
    bool        player_pos_missing;
    // The step of RtTracePackets_ReadPlayerPos that failed last or NULL.
    const char *pos_failed_step;
    uint32_t    gw_ctx;
    uint32_t    agent_ptr;
    uint64_t    next_pos_ms;
    bool        has_last_pos;
    uint32_t    last_agent;
    RtAgentPos  last_pos;
} RtTracePackets;

// Whether the client was patched for OpenTyria. PatchGw.c always renames the
// mutex "AN-Mutex-Window" to "AN-Futex-Window". The other patches can be left
// out (the login message hook) or are harder to find (the keys).
static const char* RtTracePackets_ClientKind(RtScanner *scanner)
{
    static const char patched[] = "AN-Futex-Window";
    static const char official[] = "AN-Mutex-Window";
    uint32_t addr;
    if (Rt_ScannerFindBytes(scanner, (const uint8_t *)patched, sizeof(patched) - 1, 0, &addr))
        return "patched";
    if (Rt_ScannerFindBytes(scanner, (const uint8_t *)official, sizeof(official) - 1, 0, &addr))
        return "official";
    return "unknown";
}

// Upper bound of a message's size in the client's memory: its size with every
// string and array full.
static size_t RtTracePackets_SizeBound(const MsgFormat *formats, size_t count, uint32_t header)
{
    if (count <= header)
        return 256;
    return min_size_t(MsgDump_ClientSize(&formats[header]), MSG_MAX_BUFFER_SIZE);
}

// Whether `data` of an `auth_send` can be decoded (see the top of the file).
static bool RtTracePackets_AllDwords(const MsgFormat *format)
{
    for (size_t idx = 0; idx < format->count; ++idx) {
        FieldType type = format->fields[idx].type;
        if (type != TYPE_MSG_HEADER && type != TYPE_DWORD && type != TYPE_AGENT_ID && type != TYPE_FLOAT)
            return false;
    }
    return true;
}

static void RtTracePackets_Log(
    RtTracePackets *tp, const char *hook, MsgChannel channel, bool from_client,
    uint32_t header, const char *name, uint32_t addr, size_t size, bool exact)
{
    if (tp->log == NULL)
        return;

    static uint8_t data[MSG_MAX_BUFFER_SIZE];
    size = min_size_t(size, sizeof(data));

    // The bound can go past the end of the message into memory that isn't
    // mapped. In that case read up to the end of the message's page.
    SIZE_T read = 0;
    if (!ReadProcessMemory(tp->proc->handle, (LPCVOID)(uintptr_t)addr, data, size, &read) || read != size) {
        size_t to_page_end = 0x1000 - (addr & 0xFFF);
        size = min_size_t(size, to_page_end);
        if (!ReadProcessMemory(tp->proc->handle, (LPCVOID)(uintptr_t)addr, data, size, &read) || read != size)
            size = 0;
    }

    UtcTime now;
    sys_get_utc_time(&now);

    fprintf(tp->log,
        "{\"time\":\"%04d-%02d-%02dT%02d:%02d:%02d.%03dZ\",\"src\":\"client\",\"client\":\"%s\",\"hook\":\"%s\",\"channel\":\"%s\","
        "\"header\":%" PRIu32 ",\"name\":\"%s\",\"exact\":%s,\"size\":%zu,",
        now.year, now.month, now.day, now.hour, now.minute, now.second, now.millisecond,
        tp->client, hook, channel == MsgChannel_Auth ? "auth" : "game", header, name ? name : "unknown",
        exact ? "true" : "false", size);

    const MsgFormat *format = MsgFormats_Get(channel, from_client, header);
    bool is_args = strcmp(hook, "auth_send") == 0;
    if (format != NULL && format->header == header && (!is_args || RtTracePackets_AllDwords(format))) {
        array_char_t fields = {0};
        bool ok = MsgDump_Fields(&fields, format, data, size, MsgLayout_Client);
        fputs("\"fields\":", tp->log);
        fwrite(fields.ptr, 1, fields.len, tp->log);
        // The read stopped before the end of the message.
        fputs(ok ? "," : ",\"truncated\":true,", tp->log);
        array_free(&fields);
    }

    fputs("\"data\":\"", tp->log);
    for (size_t idx = 0; idx < size; ++idx)
        fprintf(tp->log, "%02X", data[idx]);
    fputs("\"}\n", tp->log);

    // Flush so the file can be followed while the client runs.
    fflush(tp->log);
}

static FILE* RtTracePackets_OpenLog(const char *path, const char *client, char *result, size_t size)
{
    char prefix[64];
    snprintf(prefix, sizeof(prefix), "trace-packets-%s", client);
    if (path != NULL) {
        snprintf(result, size, "%s", path);
    } else if (MsgTrace_DefaultPath(result, size, prefix) != 0) {
        fprintf(stderr, "[ERROR] Couldn't create the traces folder\n");
        return NULL;
    }

    FILE *file = fopen(result, "wb");
    if (file == NULL)
        fprintf(stderr, "[ERROR] Couldn't open '%s' for writing\n", result);
    return file;
}

// Rt_Read without the error. The structures are missing or half built while
// a map loads.
static bool RtTracePackets_Peek(RtTracePackets *tp, uint32_t addr, void *dst, size_t size)
{
    SIZE_T read = 0;
    return addr != 0 && ReadProcessMemory(tp->proc->handle, (LPCVOID)(uintptr_t)addr, dst, size, &read) && read == size;
}

#define RT_PEEK(tp, addr, dst) RtTracePackets_Peek((tp), (addr), (dst), sizeof(*(dst)))

// RtGw_GetAgentIdByPlayerId and RtGw_GetAgentPos without the errors. Sets
// `*failed` to the step that failed.
static bool RtTracePackets_ReadPlayerPos(RtTracePackets *tp, uint32_t *agent_id, RtAgentPos *pos, const char **failed)
{
    uint32_t ctx, game_ctx, char_ctx, world_ctx, player_id, agent;
    RtArray players, agents;
    #define RT_POS_STEP(name, cond) if (!(cond)) { *failed = name; return false; }
    RT_POS_STEP("gw_ctx", RT_PEEK(tp, tp->gw_ctx, &ctx));
    RT_POS_STEP("game_ctx", RT_PEEK(tp, ctx + 24, &game_ctx));
    RT_POS_STEP("char_ctx", RT_PEEK(tp, game_ctx + 0x44, &char_ctx));
    RT_POS_STEP("world_ctx", RT_PEEK(tp, game_ctx + 0x2C, &world_ctx));
    RT_POS_STEP("player_id", RT_PEEK(tp, char_ctx + 0x2A4, &player_id));
    RT_POS_STEP("players", RT_PEEK(tp, world_ctx + 0x80C, &players));
    RT_POS_STEP("player_id_range", player_id < players.len);
    RT_POS_STEP("player", RT_PEEK(tp, players.buf + player_id * 0x4C, agent_id));
    RT_POS_STEP("agent_id", *agent_id != 0);
    RT_POS_STEP("agents", RT_PEEK(tp, tp->agent_ptr, &agents));
    RT_POS_STEP("agent_id_range", *agent_id < agents.len);
    RT_POS_STEP("agent", RT_PEEK(tp, agents.buf + *agent_id * 4, &agent));
    RT_POS_STEP("pos", RT_PEEK(tp, agent + 0x74, pos));
    RT_POS_STEP("pos_finite", isfinite(pos->x) && isfinite(pos->y));
    #undef RT_POS_STEP
    *failed = NULL;
    return true;
}

// A `player_pos_unreadable` line with the step that failed. The tools that
// read messages skip it (it has no channel) and the mapper shows it.
static void RtTracePackets_LogPosFailure(RtTracePackets *tp, const char *step)
{
    UtcTime now;
    sys_get_utc_time(&now);
    fprintf(tp->log,
        "{\"time\":\"%04d-%02d-%02dT%02d:%02d:%02d.%03dZ\",\"src\":\"client\",\"client\":\"%s\",\"hook\":\"player_pos_unreadable\","
        "\"name\":\"player_pos_unreadable\",\"step\":\"%s\"}\n",
        now.year, now.month, now.day, now.hour, now.minute, now.second, now.millisecond, tp->client, step);
    fflush(tp->log);
}

// Writes the player's position when it changed. Called between the debug
// events and from the hooks since the client can hit them for a long time
// without a pause.
static void RtTracePackets_LogPlayerPos(RtTracePackets *tp)
{
    if (!tp->player_pos || tp->log == NULL) {
        return;
    }
    uint64_t now_ms = sys_get_monotonic_time_ms();
    if (now_ms < tp->next_pos_ms) {
        return;
    }
    tp->next_pos_ms = now_ms + RT_PLAYER_POS_MS;

    uint32_t agent_id;
    RtAgentPos pos;
    const char *failed;
    bool read = RtTracePackets_ReadPlayerPos(tp, &agent_id, &pos, &failed);
    // Once each time the step that fails changes. It fails for a moment
    // while a map loads.
    if (failed != tp->pos_failed_step) {
        tp->pos_failed_step = failed;
        if (failed != NULL) {
            RtTracePackets_LogPosFailure(tp, failed);
        }
    }
    if (!read) {
        return;
    }
    if (tp->has_last_pos && agent_id == tp->last_agent && pos.plane == tp->last_pos.plane &&
        fabsf(pos.x - tp->last_pos.x) < 1.0f && fabsf(pos.y - tp->last_pos.y) < 1.0f) {
        return;
    }
    tp->has_last_pos = true;
    tp->last_agent = agent_id;
    tp->last_pos = pos;

    UtcTime now;
    sys_get_utc_time(&now);
    fprintf(tp->log,
        "{\"time\":\"%04d-%02d-%02dT%02d:%02d:%02d.%03dZ\",\"src\":\"client\",\"client\":\"%s\",\"hook\":\"player_pos\","
        "\"name\":\"player_pos\",\"agent\":%" PRIu32 ",\"x\":%.1f,\"y\":%.1f,\"plane\":%" PRIu32 "}\n",
        now.year, now.month, now.day, now.hour, now.minute, now.second, now.millisecond,
        tp->client, agent_id, (double)pos.x, (double)pos.y, pos.plane);
    fflush(tp->log);
}

static void RtTracePackets_OnSendPacket(void *user, RtHookCall *call)
{
    // stdcall(LPVOID ctx, DWORD size, LPVOID packet)
    RtTracePackets *tp = user;
    RtTracePackets_LogPlayerPos(tp);
    uint32_t header;
    if (!RT_READ(tp->proc, call->args[2], &header))
        return;
    const char *name = Rt_MsgName(rt_msg_names.game_cmsg, header);
    if (!tp->quiet)
        printf("SendPacket: %" PRIu32 ", 0x%" PRIX32 ", %s\n", header, header, name ? name : "unknown");
    RtTracePackets_Log(tp, "send", MsgChannel_Game, true, header, name, call->args[2], call->args[1], true);
}

static void RtTracePackets_OnAuthSendPacket(void *user, RtHookCall *call)
{
    // stdcall(LPVOID ctx, LPVOID packet)
    RtTracePackets *tp = user;
    uint32_t ctx = call->args[0];
    uint32_t header;
    if (!RT_READ(tp->proc, call->args[1], &header))
        return;

    // The client sends these so they're named and sized from the CMSG tables.
    // They used to be looked up in the SMSG tables.
    const char *name;
    size_t size;
    bool is_auth = ctx == tp->auth_send_packet_ctx;
    if (is_auth) {
        name = Rt_MsgName(rt_msg_names.auth_cmsg, header);
        size = RtTracePackets_SizeBound(AUTH_CMSG_FORMATS, ARRAY_SIZE(AUTH_CMSG_FORMATS), header);
    } else {
        name = Rt_MsgName(rt_msg_names.game_cmsg, header);
        size = RtTracePackets_SizeBound(GAME_CMSG_FORMATS, ARRAY_SIZE(GAME_CMSG_FORMATS), header);
    }

    if (!tp->quiet) {
        printf("AuthSendPacket: (ctx: %" PRIX32 ") %" PRIu32 ", 0x%" PRIX32 ", %s\n",
            ctx, header, header, name ? name : "unknown");
    }
    RtTracePackets_Log(tp, "auth_send", is_auth ? MsgChannel_Auth : MsgChannel_Game, true, header, name, call->args[1], size, false);
}

static void RtTracePackets_OnRecvPacket(void *user, RtHookCall *call)
{
    RtTracePackets *tp = user;
    RtProcess *proc = tp->proc;
    RtContext32 *ctx = call->ctx;
    RtTracePackets_LogPlayerPos(tp);

    uint32_t packet, header;
    if (!RT_READ(proc, ctx->Esp, &packet) || !RT_READ(proc, packet, &header))
        return;

    const char *name;
    size_t size;
    bool is_auth = ctx->Esi == tp->auth_send_packet_ctx;
    if (is_auth) {
        name = Rt_MsgName(rt_msg_names.auth_smsg, header);
        size = RtTracePackets_SizeBound(AUTH_SMSG_FORMATS, ARRAY_SIZE(AUTH_SMSG_FORMATS), header);
    } else {
        name = Rt_MsgName(rt_msg_names.game_smsg, header);
        size = RtTracePackets_SizeBound(GAME_SMSG_FORMATS, ARRAY_SIZE(GAME_SMSG_FORMATS), header);
    }
    if (name == NULL)
        name = "unknown";

    RtTracePackets_Log(tp, "recv", is_auth ? MsgChannel_Auth : MsgChannel_Game, false, header, name, packet, size, false);
    if (tp->quiet)
        return;

    static const char *ignored[] = {
        "GAME_SMSG_AGENT_MOVEMENT_TICK",
        "GAME_SMSG_AGENT_UPDATE_DIRECTION",
        "GAME_SMSG_AGENT_MOVE_TO_POINT",
        "GAME_SMSG_AGENT_UPDATE_SPEED",
        "GAME_SMSG_AGENT_UPDATE_ROTATION",
        "GAME_SMSG_AGENT_ATTR_UPDATE_INT",
        "GAME_SMSG_WORLD_SIMULATION_TICK",
        "GAME_SMSG_PING_REQUEST",
    };
    for (size_t idx = 0; idx < ARRAY_SIZE(ignored); ++idx) {
        if (strcmp(name, ignored[idx]) == 0)
            return;
    }

    printf("RecvPacket (%" PRIX32 "): %" PRIu32 ", 0x%" PRIX32 ", %s\n", (uint32_t)ctx->Esi, header, header, name);

    uint32_t d[28];
    if (strcmp(name, "GAME_SMSG_AGENT_PROPERTY_UPDATE_INT") == 0) {
        if (Rt_Read(proc, packet + 4, d, 3 * 4))
            printf("prop_id = %" PRIu32 ", agent_id = %" PRIu32 ", val = %" PRIu32 "\n", d[0], d[1], d[2]);
    } else if (strcmp(name, "GAME_SMSG_AGENT_UPDATE_SPEED_BASE") == 0) {
        if (Rt_Read(proc, packet + 4, d, 2 * 4))
            printf("agent_id = %" PRIu32 ", speed = %g\n", d[0], Rt_F32(d[1]));
    } else if (strcmp(name, "GAME_SMSG_AGENT_UPDATE_EFFECTS") == 0) {
        if (Rt_Read(proc, packet + 4, d, 2 * 4))
            printf("agent_id = %" PRIu32 ", val = %" PRIu32 "\n", d[0], d[1]);
    } else if (strcmp(name, "GAME_SMSG_CREATE_NAMED_ITEM") == 0) {
        if (Rt_Read(proc, packet + 4, d, 11 * 4)) {
            printf(">> item_id = %" PRIu32 ", file_id = 0x%" PRIX32 ", item_type = %" PRIu32
                ", dye_tint = %" PRIu32 ", dye_colors = %" PRIu32 ", materials = %" PRIu32
                ", unk1 = %" PRIu32 ", flags = 0x%" PRIX32 ", value = %" PRIu32
                ", model_id = %" PRIu32 ", quantity = %" PRIu32 "\n",
                d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7], d[8], d[9], d[10]);
        }
    } else if (strcmp(name, "GAME_SMSG_WORLD_CREATE_AGENT") == 0) {
        // 'IIIIffIffIffIIIIIIIffffIIffI'
        if (Rt_Read(proc, packet + 4, d, 28 * 4)) {
            printf(">> agent_id = %" PRIu32 ", model_id = %" PRIu32 ", agent_type = %" PRIu32
                ", h000B = %" PRIu32 ", pos_x = %g, pos_y = %g, plane = %" PRIu32
                ", direction_x = %g, direction_y = %g, h001E = %" PRIu32
                ", speed_base = %g, h0023 = %g, h0027 = %" PRIu32 ", model_type = %" PRIu32
                ", h002F = %" PRIu32 ", h0033 = %" PRIu32 ", h0037 = %" PRIu32
                ", h003B = %" PRIu32 ", h003F = %" PRIu32
                ", h0043_x = %g, h0043_y = %g, h004B_x = %g, h004B_y = %g"
                ", h0053 = %" PRIu32 ", h0055 = %" PRIu32
                ", h0059_x = %g, h0059_y = %g, h0061 = %" PRIu32 "\n",
                d[0], d[1], d[2], d[3], Rt_F32(d[4]), Rt_F32(d[5]), d[6],
                Rt_F32(d[7]), Rt_F32(d[8]), d[9],
                Rt_F32(d[10]), Rt_F32(d[11]), d[12], d[13],
                d[14], d[15], d[16], d[17], d[18],
                Rt_F32(d[19]), Rt_F32(d[20]), Rt_F32(d[21]), Rt_F32(d[22]),
                d[23], d[24],
                Rt_F32(d[25]), Rt_F32(d[26]), d[27]);
        }
    }
}

static int RtTracePackets_Main(int argc, char **argv)
{
    RtProcArgs proc_args = { "Gw.exe", 0 };
    const char *opcodes_path = RT_DEFAULT_OPCODES_PATH;
    bool trace_cmsg = false;
    bool log_enabled = RT_TRACE_LOG_DEFAULT;
    const char *log_path = NULL;
    const char *expect_client = NULL;
    bool quiet = false;
    bool player_pos = false;

    for (int idx = 1; idx < argc; ++idx) {
        int ret = Rt_ParseProcArg(&proc_args, argc, argv, &idx);
        if (ret < 0)
            return 1;
        if (ret > 0)
            continue;
        if (strcmp(argv[idx], "--opcodes") == 0 && idx + 1 < argc) {
            opcodes_path = argv[++idx];
        } else if (strcmp(argv[idx], "--trace-cmsg") == 0) {
            trace_cmsg = true;
        } else if (strcmp(argv[idx], "--expect-client") == 0 && idx + 1 < argc &&
                   (strcmp(argv[idx + 1], "official") == 0 || strcmp(argv[idx + 1], "patched") == 0)) {
            expect_client = argv[++idx];
        } else if (strcmp(argv[idx], "--log") == 0) {
            log_enabled = true;
        } else if (strcmp(argv[idx], "--no-log") == 0) {
            log_enabled = false;
        } else if (strcmp(argv[idx], "--quiet") == 0) {
            quiet = true;
        } else if (strcmp(argv[idx], "--player-pos") == 0) {
            player_pos = true;
        } else if (strcmp(argv[idx], "--log-file") == 0 && idx + 1 < argc) {
            log_enabled = true;
            log_path = argv[++idx];
        } else {
            fprintf(stderr, "usage: OpenTyria trace-packets " RT_TRACE_PACKETS_USAGE "\n");
            return 1;
        }
    }

    if (!Rt_LoadMsgNames(opcodes_path))
        return 1;

    RtProcess proc;
    if (!Rt_OpenProcess(&proc, proc_args.proc_name, proc_args.pid))
        return 1;

    RtScanner scanner;
    if (!Rt_ScannerInit(&scanner, &proc)) {
        Rt_CloseProcess(&proc);
        return 1;
    }

    bool ok = true;
    uint32_t smsg_addr = 0, cmsg_addr = 0, auth_send_packet_addr = 0;
    uint32_t tmp, auth_ctx, base_addr;
    RtTracePackets tp = {0};
    tp.proc = &proc;
    tp.quiet = quiet;

    ok = ok && Rt_ScannerFind(&scanner, "\xFF\x46\x3C\x41", +0x45, &smsg_addr);
    if (ok && trace_cmsg)
        ok = Rt_ScannerFind(&scanner, "\xF7\xD8\xC7\x47\x54\x01\x00\x00\x00\x1B\xC0\x25", -0xBF, &cmsg_addr);
    ok = ok && Rt_ScannerFind(&scanner, "\xC7\x47\x54\x00\x00\x00\x00\x8B\x47\x54\xF7", -0xB1, &auth_send_packet_addr);

    ok = ok && Rt_ScannerFind(&scanner, "\x6A\x02\x50\xFF\x71\x14\xC7\x45\xF8\x0D\x00", -0xD, &tmp);
    ok = ok && RT_READ(&proc, tmp, &auth_ctx);
    ok = ok && RT_READ(&proc, auth_ctx, &tmp);
    ok = ok && RT_READ(&proc, tmp + 0x14, &tp.auth_send_packet_ctx);

    ok = ok && Rt_ScannerFind(&scanner, "\x50\x6A\x0F\x6A\x00\xFF\x35", +7, &tmp);
    ok = ok && RT_READ(&proc, tmp, &base_addr);
    if (ok)
        printf("base_addr = 0x%08" PRIX32 "\n", base_addr);

    // The position isn't worth failing for. RtGw_Init reads the same pointers.
    if (ok && player_pos) {
        if (Rt_ScannerFindBytes(&scanner, (const uint8_t *)"\x8b\x0c\x90\x85\xc9\x74\x19", 7, -0x4, &tmp) &&
            RT_PEEK(&tp, tmp, &tp.agent_ptr)) {
            tp.player_pos = true;
            tp.gw_ctx = base_addr;
        } else {
            printf("Couldn't find the agents so the player's position isn't written\n");
            tp.player_pos_missing = true;
        }
    }

    tp.client = RtTracePackets_ClientKind(&scanner);
    printf("Client: %s\n", tp.client);

    Rt_ScannerFree(&scanner);
    if (!ok) {
        Rt_CloseProcess(&proc);
        return 1;
    }
    if (expect_client != NULL && strcmp(tp.client, expect_client) != 0) {
        fprintf(stderr, "[ERROR] Expected the %s client but '%s' (pid %lu) is %s\n",
            expect_client, proc.name, (unsigned long)proc.pid,
            strcmp(tp.client, "unknown") == 0 ? "neither patched nor official" : tp.client);
        Rt_CloseProcess(&proc);
        return 1;
    }

    if (log_enabled) {
        char path[MAX_PATH];
        tp.log = RtTracePackets_OpenLog(log_path, tp.client, path, sizeof(path));
        if (tp.log == NULL) {
            Rt_CloseProcess(&proc);
            return 1;
        }
        printf("Logging messages to '%s'\n", path);
        if (tp.player_pos_missing) {
            RtTracePackets_LogPosFailure(&tp, "agent_scan");
        }
    }

    Rt_InstallCtrlHandler();

    RtDebugger dbg;
    if (!Rt_DebuggerAttach(&dbg, &proc)) {
        if (tp.log != NULL)
            fclose(tp.log);
        Rt_CloseProcess(&proc);
        return 1;
    }

    Rt_DebuggerAddHook(&dbg, smsg_addr, RtCallConv_Rawcall, 0, RtTracePackets_OnRecvPacket, &tp);
    Rt_DebuggerAddHook(&dbg, auth_send_packet_addr, RtCallConv_Stdcall, 2, RtTracePackets_OnAuthSendPacket, &tp);
    if (trace_cmsg)
        Rt_DebuggerAddHook(&dbg, cmsg_addr, RtCallConv_Stdcall, 3, RtTracePackets_OnSendPacket, &tp);

    printf("Start debugging process %s, %lu\n", proc.name, (unsigned long)proc.pid);
    fflush(stdout);
    while (!rt_stop_requested && !dbg.process_exited) {
        Rt_DebuggerPoll(&dbg, 32);
        RtTracePackets_LogPlayerPos(&tp);
    }

    Rt_DebuggerDetach(&dbg);
    if (tp.log != NULL)
        fclose(tp.log);
    Rt_CloseProcess(&proc);
    return 0;
}
