#pragma once

// The servers added in the launcher's Servers panel (db/0003_servers.sql).
// Their keys are stored as decimal strings like the local keys in `settings`.

#define DB_SERVER_NAME_MAX    128
#define DB_SERVER_ADDRESS_MAX 256

typedef struct DbServer {
    int64_t id;
    char    name[DB_SERVER_NAME_MAX];
    char    address[DB_SERVER_ADDRESS_MAX];
    char    generator[DHM_DECIMAL_MAX];
    char    prime[DHM_DECIMAL_MAX];
    char    server_public[DHM_DECIMAL_MAX];
} DbServer;

typedef array(DbServer) DbServerArray;

static void Db_CopyColumn(sqlite3_stmt *stmt, int col, char *result, size_t size)
{
    const char *value = (const char *)sqlite3_column_text(stmt, col);
    stbsp_snprintf(result, (int)size, "%s", value ? value : "");
}

// Appends every server to `result` in the order they were added.
int Db_ListServers(const char *db_path, DbServerArray *result)
{
    sqlite3 *conn;
    if (sqlite3_open_v2(db_path, &conn, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        log_error("Couldn't open the database '%s' to read the servers", db_path);
        sqlite3_close(conn);
        return ERR_UNSUCCESSFUL;
    }
    sqlite3_busy_timeout(conn, DB_BUSY_TIMEOUT_MS);

    sqlite3_stmt *stmt;
    if (sqlite3_prepare_v2(conn,
            "SELECT id, name, address, generator, prime, server_public FROM servers ORDER BY id;",
            -1, &stmt, NULL) != SQLITE_OK) {
        log_error("Failed to read the servers: %s", sqlite3_errmsg(conn));
        sqlite3_close(conn);
        return ERR_UNSUCCESSFUL;
    }

    int ret = 0;
    int err;
    while ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
        DbServer *server;
        if ((server = array_push(result, 1)) == NULL) {
            ret = ERR_OUT_OF_MEMORY;
            break;
        }
        server->id = sqlite3_column_int64(stmt, 0);
        Db_CopyColumn(stmt, 1, server->name, sizeof(server->name));
        Db_CopyColumn(stmt, 2, server->address, sizeof(server->address));
        Db_CopyColumn(stmt, 3, server->generator, sizeof(server->generator));
        Db_CopyColumn(stmt, 4, server->prime, sizeof(server->prime));
        Db_CopyColumn(stmt, 5, server->server_public, sizeof(server->server_public));
    }
    if (ret == 0 && err != SQLITE_DONE) {
        log_error("Failed to read the servers: %s", sqlite3_errmsg(conn));
        ret = ERR_UNSUCCESSFUL;
    }

    sqlite3_finalize(stmt);
    sqlite3_close(conn);
    return ret;
}

// Runs `sql` with the text parameters in `values` and nothing to read back.
static int Db_ExecWrite(const char *db_path, const char *sql, const char *const *values, size_t count, int64_t int_value, int64_t *last_id)
{
    sqlite3 *conn;
    if (sqlite3_open_v2(db_path, &conn, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK) {
        log_error("Couldn't open the database '%s'", db_path);
        sqlite3_close(conn);
        return ERR_UNSUCCESSFUL;
    }
    sqlite3_busy_timeout(conn, DB_BUSY_TIMEOUT_MS);

    sqlite3_stmt *stmt;
    if (sqlite3_prepare_v2(conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("Failed to update the servers: %s", sqlite3_errmsg(conn));
        sqlite3_close(conn);
        return ERR_UNSUCCESSFUL;
    }

    for (size_t idx = 0; idx < count; ++idx) {
        sqlite3_bind_text(stmt, (int)idx + 1, values[idx], -1, SQLITE_STATIC);
    }
    if (count == 0) {
        sqlite3_bind_int64(stmt, 1, int_value);
    }

    int ret = 0;
    if (sqlite3_step(stmt) != SQLITE_DONE) {
        log_error("Failed to update the servers: %s", sqlite3_errmsg(conn));
        ret = ERR_UNSUCCESSFUL;
    } else if (last_id != NULL) {
        *last_id = sqlite3_last_insert_rowid(conn);
    }

    sqlite3_finalize(stmt);
    sqlite3_close(conn);
    return ret;
}

int Db_AddServer(const char *db_path, DbServer *server)
{
    const char *values[] = { server->name, server->address, server->generator, server->prime, server->server_public };
    return Db_ExecWrite(db_path,
        "INSERT INTO servers (name, address, generator, prime, server_public) VALUES (?, ?, ?, ?, ?);",
        values, ARRAY_SIZE(values), 0, &server->id);
}

int Db_DeleteServer(const char *db_path, int64_t id)
{
    return Db_ExecWrite(db_path, "DELETE FROM servers WHERE id = ?;", NULL, 0, id, NULL);
}
