#pragma once

// Saves every log line to the `logs` table (db/0004_logs.sql). Logging only
// queues the line. A background thread writes the queue in one transaction
// every DB_LOGS_FLUSH_MS so a log call never waits on the database.
//
// Nothing is written while disabled. The launcher enables it once the
// database check passed and disables it while the database is reset,
// restored or backed up. Lines logged meanwhile stay queued.

#define DB_LOGS_FLUSH_MS  500
#define DB_LOGS_TICK_MS   50
// Past this many queued lines the oldest ones are dropped.
#define DB_LOGS_QUEUE_MAX 10000

typedef struct DbLogsLine {
    unsigned level;
    char    *text;
} DbLogsLine;

typedef array(DbLogsLine) DbLogsLineArray;

typedef struct DbLogs {
    bool            initialized;
    char            db_path[1024];

    // Guards `queue`, `dropped` and `closed`.
    Mutex           queue_mutex;
    DbLogsLineArray queue;
    // Lines dropped since the last write because the queue was full.
    size_t          dropped;
    bool            closed;

    // Held while the database is open and while `enabled` changes so nothing
    // has the database open once DbLogs_SetEnabled(false) returns.
    Mutex           write_mutex;
    bool            enabled;
    // The last write failed. Only the first failure in a row is logged.
    bool            failing;

    Thread          thread;
    bool            thread_started;
    bool volatile   stop;
} DbLogs;

static DbLogs g_DbLogs;

static void DbLogs_FreeLines(DbLogsLineArray *lines)
{
    for (size_t idx = 0; idx < lines->len; ++idx) {
        free(lines->ptr[idx].text);
    }
    array_free(lines);
}

// Drops the oldest lines past DB_LOGS_QUEUE_MAX. The queue mutex must be held.
static void DbLogs_TrimQueue(DbLogs *logs)
{
    if (logs->queue.len <= DB_LOGS_QUEUE_MAX) {
        return;
    }
    size_t count = logs->queue.len - DB_LOGS_QUEUE_MAX;
    for (size_t idx = 0; idx < count; ++idx) {
        free(logs->queue.ptr[idx].text);
    }
    array_remove_range_ordered(&logs->queue, 0, count);
    logs->dropped += count;
}

// Called for every log line from whichever thread logged.
static void DbLogs_Push(unsigned level, const char *line)
{
    DbLogs *logs = &g_DbLogs;
    if (!logs->initialized) {
        return;
    }

    size_t size = strlen(line) + 1;
    char *text;
    if ((text = malloc(size)) == NULL) {
        return;
    }
    memcpy(text, line, size);

    sys_mutex_lock(&logs->queue_mutex);
    DbLogsLine *entry = NULL;
    if (!logs->closed && (entry = array_push(&logs->queue, 1)) != NULL) {
        entry->level = level;
        entry->text = text;
        DbLogs_TrimQueue(logs);
    }
    sys_mutex_unlock(&logs->queue_mutex);

    if (entry == NULL) {
        free(text);
    }
}

// Splits "[time] level: message" as logs.c formats it. `*time` is NULL if
// the line doesn't look like that and the whole line is the message.
static void DbLogs_Split(const char *line, const char **time, int *time_len, const char **message)
{
    *time = NULL;
    *time_len = 0;
    *message = line;

    const char *time_end;
    if (line[0] != '[' || (time_end = strchr(line, ']')) == NULL) {
        return;
    }
    const char *level_end;
    if ((level_end = strstr(time_end, ": ")) == NULL) {
        return;
    }
    *time = line + 1;
    *time_len = (int)(time_end - line - 1);
    *message = level_end + 2;
}

static int DbLogs_Fail(sqlite3 *conn, char *error, size_t size)
{
    if (error[0] == 0) {
        stbsp_snprintf(error, (int)size, "%s", conn != NULL ? sqlite3_errmsg(conn) : "out of memory");
    }
    return ERR_UNSUCCESSFUL;
}

// Writes `lines` in one transaction. A line saying how many were dropped
// comes first if `dropped` isn't 0. Writes why it failed to `error`.
static int DbLogs_Write(const char *db_path, const DbLogsLineArray *lines, size_t dropped, char *error, size_t size)
{
    error[0] = 0;

    sqlite3 *conn;
    if (sqlite3_open_v2(db_path, &conn, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK) {
        int ret = DbLogs_Fail(conn, error, size);
        sqlite3_close(conn);
        return ret;
    }
    sqlite3_busy_timeout(conn, DB_BUSY_TIMEOUT_MS);

    // A line without a time gets the time it's written at, in the same format.
    static const char sql[] =
        "INSERT INTO logs (logged_at, level, message) "
        "VALUES (COALESCE(?, strftime('%Y-%m-%dT%H:%M:%f', 'now')), ?, ?);";

    int ret = 0;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_exec(conn, "BEGIN IMMEDIATE;", NULL, NULL, NULL) != SQLITE_OK) {
        ret = DbLogs_Fail(conn, error, size);
    } else if (sqlite3_prepare_v2(conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        ret = DbLogs_Fail(conn, error, size);
    }

    if (ret == 0 && dropped != 0) {
        char message[128];
        stbsp_snprintf(message, sizeof(message), "%zu log lines were dropped because they couldn't be saved in time", dropped);
        sqlite3_bind_null(stmt, 1);
        sqlite3_bind_text(stmt, 2, log_print_level_s(LOG_WARN), -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, message, -1, SQLITE_STATIC);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            ret = DbLogs_Fail(conn, error, size);
        }
        sqlite3_reset(stmt);
    }

    for (size_t idx = 0; ret == 0 && idx < lines->len; ++idx) {
        const char *time, *message;
        int time_len;
        DbLogs_Split(lines->ptr[idx].text, &time, &time_len, &message);
        if (time != NULL) {
            sqlite3_bind_text(stmt, 1, time, time_len, SQLITE_STATIC);
        } else {
            sqlite3_bind_null(stmt, 1);
        }
        sqlite3_bind_text(stmt, 2, log_print_level_s(lines->ptr[idx].level), -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, message, -1, SQLITE_STATIC);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            ret = DbLogs_Fail(conn, error, size);
        }
        sqlite3_reset(stmt);
    }
    sqlite3_finalize(stmt);

    if (ret == 0 && sqlite3_exec(conn, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
        ret = DbLogs_Fail(conn, error, size);
    }
    if (ret != 0) {
        sqlite3_exec(conn, "ROLLBACK;", NULL, NULL, NULL);
    }

    sqlite3_close(conn);
    return ret;
}

// Writes the queued lines. If that fails they're queued again in front of
// the lines logged meanwhile and the next flush tries again.
static void DbLogs_Flush(void)
{
    DbLogs *logs = &g_DbLogs;
    char error[512] = {0};
    bool report = false;

    sys_mutex_lock(&logs->write_mutex);
    if (logs->enabled) {
        sys_mutex_lock(&logs->queue_mutex);
        DbLogsLineArray batch = logs->queue;
        size_t dropped = logs->dropped;
        memset(&logs->queue, 0, sizeof(logs->queue));
        logs->dropped = 0;
        sys_mutex_unlock(&logs->queue_mutex);

        if (batch.len == 0 && dropped == 0) {
            // Nothing to write.
        } else if (DbLogs_Write(logs->db_path, &batch, dropped, error, sizeof(error)) == 0) {
            DbLogs_FreeLines(&batch);
            logs->failing = false;
        } else {
            sys_mutex_lock(&logs->queue_mutex);
            if (array_insert(&batch, logs->queue.len, logs->queue.ptr) == 0) {
                array_free(&logs->queue);
                logs->queue = batch;
            } else {
                // Out of memory: keep the newer lines.
                logs->dropped += batch.len;
                DbLogs_FreeLines(&batch);
            }
            logs->dropped += dropped;
            DbLogs_TrimQueue(logs);
            sys_mutex_unlock(&logs->queue_mutex);

            report = !logs->failing;
            logs->failing = true;
        }
    }
    sys_mutex_unlock(&logs->write_mutex);

    if (report) {
        // Queued like any other line and saved once writing works again.
        log_warn("Couldn't save the log to '%s': %s. Trying again.", logs->db_path, error);
    }
}

static void DbLogs_ThreadMain(void *param)
{
    UNREFERENCED_PARAMETER(param);
    uint64_t next_flush = 0;
    while (!g_DbLogs.stop) {
        uint64_t now = sys_get_monotonic_time_ms();
        if (next_flush <= now) {
            next_flush = now + DB_LOGS_FLUSH_MS;
            DbLogs_Flush();
        }
        sys_sleep_ms(DB_LOGS_TICK_MS);
    }
    DbLogs_Flush();
}

// Starts the thread writing to `db_path`, disabled. Lines are queued from now on.
static void DbLogs_Init(const char *db_path)
{
    DbLogs *logs = &g_DbLogs;
    if (logs->initialized) {
        return;
    }
    stbsp_snprintf(logs->db_path, sizeof(logs->db_path), "%s", db_path);
    sys_mutex_init(&logs->queue_mutex);
    sys_mutex_init(&logs->write_mutex);
    logs->initialized = true;

    if (sys_thread_create(&logs->thread, DbLogs_ThreadMain, NULL) == 0) {
        logs->thread_started = true;
    } else {
        log_warn("Couldn't start the thread saving the log to the database");
    }
}

// Returns whether it was enabled. Once it returns false the log writer
// doesn't have the database open.
static bool DbLogs_SetEnabled(bool enabled)
{
    DbLogs *logs = &g_DbLogs;
    if (!logs->initialized) {
        return false;
    }
    sys_mutex_lock(&logs->write_mutex);
    bool was_enabled = logs->enabled;
    logs->enabled = enabled;
    sys_mutex_unlock(&logs->write_mutex);
    return was_enabled;
}

// Empties the `logs` table. The lines still queued are dropped too so lines
// logged before the table was cleared don't show up afterwards.
static int DbLogs_Clear(void)
{
    DbLogs *logs = &g_DbLogs;
    if (!logs->initialized) {
        log_error("The log isn't saved to the database");
        return ERR_UNSUCCESSFUL;
    }

    char error[512] = {0};
    int ret = 0;

    sys_mutex_lock(&logs->write_mutex);
    sys_mutex_lock(&logs->queue_mutex);
    DbLogs_FreeLines(&logs->queue);
    logs->dropped = 0;
    sys_mutex_unlock(&logs->queue_mutex);

    sqlite3 *conn;
    if (sqlite3_open_v2(logs->db_path, &conn, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK) {
        ret = DbLogs_Fail(conn, error, sizeof(error));
    } else {
        sqlite3_busy_timeout(conn, DB_BUSY_TIMEOUT_MS);
        if (sqlite3_exec(conn, "DELETE FROM logs;", NULL, NULL, NULL) != SQLITE_OK) {
            ret = DbLogs_Fail(conn, error, sizeof(error));
        }
    }
    sqlite3_close(conn);
    sys_mutex_unlock(&logs->write_mutex);

    if (ret != 0) {
        log_error("Couldn't clear the log in '%s': %s", logs->db_path, error);
    } else {
        log_info("Cleared the log in '%s'", logs->db_path);
    }
    return ret;
}

// Writes what is still queued (if enabled) and stops the thread. Lines logged
// afterwards aren't saved.
static void DbLogs_Shutdown(void)
{
    DbLogs *logs = &g_DbLogs;
    if (!logs->initialized) {
        return;
    }
    if (logs->thread_started) {
        logs->stop = true;
        sys_thread_join(&logs->thread);
        logs->thread_started = false;
    }

    sys_mutex_lock(&logs->queue_mutex);
    logs->closed = true;
    DbLogs_FreeLines(&logs->queue);
    sys_mutex_unlock(&logs->queue_mutex);
}

// The log sink for `OpenTyria server`, which has no launcher.
static void DbLogs_Sink(unsigned level, const char *line, void *param)
{
    UNREFERENCED_PARAMETER(param);
    DbLogs_Push(level, line);
}
