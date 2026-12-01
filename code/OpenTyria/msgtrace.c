#pragma once

typedef struct MsgTrace {
    Mutex         mutex;
    bool          mutex_ready;
    FILE         *file;
    char          path[1024];
    // Read without the mutex so a server doesn't take it for every message
    // when no trace runs.
    bool volatile running;
} MsgTrace;

static MsgTrace g_MsgTrace;

#if PLATFORM_WINDOWS
# define MSGTRACE_SEP "\\"
#else
# define MSGTRACE_SEP "/"
#endif

void MsgTrace_Init(void)
{
    if (!g_MsgTrace.mutex_ready) {
        sys_mutex_init(&g_MsgTrace.mutex);
        g_MsgTrace.mutex_ready = true;
    }
}

int MsgTrace_GetFolder(char *result, size_t size)
{
    stbsp_snprintf(result, (int)size, "%s" MSGTRACE_SEP "traces", Db_AppDataFolder());
    return sys_create_dir(result);
}

int MsgTrace_DefaultPath(char *result, size_t size, const char *prefix)
{
    char dir[1024];
    int ret;
    if ((ret = MsgTrace_GetFolder(dir, sizeof(dir))) != 0) {
        return ret;
    }

    UtcTime now;
    sys_get_utc_time(&now);
    stbsp_snprintf(result, (int)size, "%s" MSGTRACE_SEP "%s-%04d%02d%02d-%02d%02d%02d.jsonl",
        dir, prefix, now.year, now.month, now.day, now.hour, now.minute, now.second);
    return 0;
}

void MsgTrace_Stop(void)
{
    if (!g_MsgTrace.mutex_ready) {
        return;
    }
    sys_mutex_lock(&g_MsgTrace.mutex);
    g_MsgTrace.running = false;
    if (g_MsgTrace.file != NULL) {
        fclose(g_MsgTrace.file);
        g_MsgTrace.file = NULL;
        log_info("Stopped recording messages to '%s'", g_MsgTrace.path);
    }
    g_MsgTrace.path[0] = 0;
    sys_mutex_unlock(&g_MsgTrace.mutex);
}

int MsgTrace_Start(const char *path)
{
    MsgTrace_Init();

    char buffer[1024];
    if (path == NULL) {
        if (MsgTrace_DefaultPath(buffer, sizeof(buffer), "server") != 0) {
            log_error("Couldn't create the traces folder so the messages aren't recorded");
            return ERR_UNSUCCESSFUL;
        }
        path = buffer;
    }

    // Lines are appended so a trace given with `--trace-file` can span several
    // runs of the server.
    FILE *file = fopen(path, "ab");
    if (file == NULL) {
        log_error("Couldn't open '%s' to record the messages", path);
        return ERR_UNSUCCESSFUL;
    }

    MsgTrace_Stop();
    sys_mutex_lock(&g_MsgTrace.mutex);
    g_MsgTrace.file = file;
    stbsp_snprintf(g_MsgTrace.path, sizeof(g_MsgTrace.path), "%s", path);
    g_MsgTrace.running = true;
    sys_mutex_unlock(&g_MsgTrace.mutex);

    log_info("Recording messages to '%s'", path);
    return 0;
}

bool MsgTrace_IsRunning(void)
{
    return g_MsgTrace.running;
}

void MsgTrace_GetPath(char *result, size_t size)
{
    if (!g_MsgTrace.mutex_ready) {
        if (size != 0) {
            result[0] = 0;
        }
        return;
    }
    sys_mutex_lock(&g_MsgTrace.mutex);
    stbsp_snprintf(result, (int)size, "%s", g_MsgTrace.path);
    sys_mutex_unlock(&g_MsgTrace.mutex);
}

// The line without the time so it can be built before taking the mutex.
static void MsgTrace_FormatLine(
    array_char_t *line, MsgChannel channel, bool from_client, uint32_t server_id, uintptr_t conn,
    const MsgFormat *format, const uint8_t *msg, size_t msg_size,
    const uint8_t *wire, size_t wire_size)
{
    uint32_t header = format->header;
    const char *name = MsgNames_Get(channel, from_client, header);
    appendf(line,
        "\"src\":\"server\",\"client\":\"patched\",\"hook\":\"%s\",\"channel\":\"%s\",\"srv\":%" PRIu32 ",\"conn\":%" PRIuPTR
        ",\"header\":%" PRIu32 ",\"name\":",
        from_client ? "send" : "recv", channel == MsgChannel_Auth ? "auth" : "game",
        server_id, conn, header);
    MsgDump_JsonString(line, name != NULL ? name : "unknown");
    appendf(line, ",\"fields\":");
    if (!MsgDump_Fields(line, format, msg, msg_size, MsgLayout_Unpacked)) {
        appendf(line, ",\"truncated\":true");
    }
    appendf(line, ",\"wire\":\"");
    MsgDump_Hex(line, wire, wire_size);
    appendf(line, "\"}\n");
}

void MsgTrace_Log(
    MsgChannel channel, bool from_client, uint32_t server_id, uintptr_t conn,
    const MsgFormat *format, const uint8_t *msg, size_t msg_size,
    const uint8_t *wire, size_t wire_size)
{
    if (!g_MsgTrace.running) {
        return;
    }

    array_char_t line = {0};
    MsgTrace_FormatLine(&line, channel, from_client, server_id, conn, format, msg, msg_size, wire, wire_size);

    UtcTime now;
    sys_get_utc_time(&now);
    char time[64];
    int n_time = stbsp_snprintf(time, sizeof(time), "{\"time\":\"%04d-%02d-%02dT%02d:%02d:%02d.%03dZ\",",
        now.year, now.month, now.day, now.hour, now.minute, now.second, now.millisecond);

    sys_mutex_lock(&g_MsgTrace.mutex);
    if (g_MsgTrace.file != NULL) {
        fwrite(time, 1, (size_t)n_time, g_MsgTrace.file);
        fwrite(line.ptr, 1, line.len, g_MsgTrace.file);
        // Flushed so the file can be read while the server runs.
        fflush(g_MsgTrace.file);
    }
    sys_mutex_unlock(&g_MsgTrace.mutex);

    array_free(&line);
}
