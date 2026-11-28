#pragma once

// Key/value application settings in the `settings` table (db/0002_settings.sql).

#define DB_SETTING_DATA_DIR           "data_dir"
#define DB_SETTING_DHM_GENERATOR      "dhm_generator"
#define DB_SETTING_DHM_PRIME          "dhm_prime"
#define DB_SETTING_DHM_SERVER_PRIVATE "dhm_server_private"
#define DB_SETTING_DHM_SERVER_PUBLIC  "dhm_server_public"
// The name and address of this computer's server as others see them in their
// Servers panel. An empty address means the public address is looked up.
#define DB_SETTING_SERVER_NAME        "server_name"
#define DB_SETTING_SERVER_ADDRESS     "server_address"
// "1" to record the messages the server exchanges with the clients (see
// msgtrace.h) and "0" not to. When it isn't set debug builds record them.
#define DB_SETTING_TRACE_MESSAGES     "trace_messages"

// Copies the value of `key` into `result`. Returns 0 with `*found = false`
// if the key isn't set.
int Db_GetSetting(const char *db_path, const char *key, char *result, size_t size, bool *found)
{
    *found = false;

    sqlite3 *conn;
    if (sqlite3_open_v2(db_path, &conn, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        log_error("Couldn't open the database '%s' to read the settings", db_path);
        sqlite3_close(conn);
        return ERR_UNSUCCESSFUL;
    }
    sqlite3_busy_timeout(conn, DB_BUSY_TIMEOUT_MS);

    int ret = 0;
    sqlite3_stmt *stmt;
    if (sqlite3_prepare_v2(conn, "SELECT value FROM settings WHERE key = ?;", -1, &stmt, NULL) != SQLITE_OK) {
        log_error("Failed to read the setting '%s': %s", key, sqlite3_errmsg(conn));
        sqlite3_close(conn);
        return ERR_UNSUCCESSFUL;
    }

    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_STATIC);
    int err = sqlite3_step(stmt);
    if (err == SQLITE_ROW) {
        const char *value = (const char *)sqlite3_column_text(stmt, 0);
        stbsp_snprintf(result, (int)size, "%s", value ? value : "");
        *found = true;
    } else if (err != SQLITE_DONE) {
        log_error("Failed to read the setting '%s': %s", key, sqlite3_errmsg(conn));
        ret = ERR_UNSUCCESSFUL;
    }

    sqlite3_finalize(stmt);
    sqlite3_close(conn);
    return ret;
}

// Saves every key/value pair or none of them.
int Db_SetSettings(const char *db_path, const char *const *keys, const char *const *values, size_t count)
{
    sqlite3 *conn;
    if (sqlite3_open_v2(db_path, &conn, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK) {
        log_error("Couldn't open the database '%s' to save the settings", db_path);
        sqlite3_close(conn);
        return ERR_UNSUCCESSFUL;
    }
    sqlite3_busy_timeout(conn, DB_BUSY_TIMEOUT_MS);

    static const char sql[] =
        "INSERT INTO settings (key, value) VALUES (?, ?) "
        "ON CONFLICT (key) DO UPDATE SET value = excluded.value, updated_at = CURRENT_TIMESTAMP;";

    if (sqlite3_exec(conn, "BEGIN;", NULL, NULL, NULL) != SQLITE_OK) {
        log_error("Failed to save the settings: %s", sqlite3_errmsg(conn));
        sqlite3_close(conn);
        return ERR_UNSUCCESSFUL;
    }

    int ret = 0;
    sqlite3_stmt *stmt;
    if (sqlite3_prepare_v2(conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("Failed to save the settings: %s", sqlite3_errmsg(conn));
        ret = ERR_UNSUCCESSFUL;
    } else {
        for (size_t idx = 0; idx < count && ret == 0; ++idx) {
            sqlite3_bind_text(stmt, 1, keys[idx], -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 2, values[idx], -1, SQLITE_STATIC);
            if (sqlite3_step(stmt) != SQLITE_DONE) {
                log_error("Failed to save the setting '%s': %s", keys[idx], sqlite3_errmsg(conn));
                ret = ERR_UNSUCCESSFUL;
            }
            sqlite3_reset(stmt);
        }
        sqlite3_finalize(stmt);
    }

    if (ret == 0 && sqlite3_exec(conn, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
        log_error("Failed to save the settings: %s", sqlite3_errmsg(conn));
        ret = ERR_UNSUCCESSFUL;
    }
    if (ret != 0) {
        sqlite3_exec(conn, "ROLLBACK;", NULL, NULL, NULL);
    }

    sqlite3_close(conn);
    return ret;
}

int Db_SetSetting(const char *db_path, const char *key, const char *value)
{
    return Db_SetSettings(db_path, &key, &value, 1);
}

// The server keys (see DhmKeys.c) are stored as decimal strings, one setting
// per value. They are kept when the database is reset so patched clients
// keep working.
static const char *const Db_KeySettings[] = {
    DB_SETTING_DHM_GENERATOR,
    DB_SETTING_DHM_PRIME,
    DB_SETTING_DHM_SERVER_PRIVATE,
    DB_SETTING_DHM_SERVER_PUBLIC,
};

static mbedtls_mpi* Db_KeyValue(DhmKeys *keys, size_t idx)
{
    mbedtls_mpi *values[] = { &keys->generator, &keys->prime, &keys->server_private, &keys->server_public };
    STATIC_ASSERT(ARRAY_SIZE(values) == ARRAY_SIZE(Db_KeySettings));
    return values[idx];
}

// Loads the server keys. Returns 0 with `*found = false` if none are saved
// yet. Keys that are only partly saved or don't match are an error.
int Db_LoadKeys(const char *db_path, DhmKeys *keys, bool *found)
{
    *found = false;

    size_t count = 0;
    for (size_t idx = 0; idx < ARRAY_SIZE(Db_KeySettings); ++idx) {
        char value[DHM_DECIMAL_MAX];
        bool has_value;
        int ret;
        if ((ret = Db_GetSetting(db_path, Db_KeySettings[idx], value, sizeof(value), &has_value)) != 0) {
            return ret;
        }
        if (!has_value) {
            continue;
        }
        if (mbedtls_mpi_read_string(Db_KeyValue(keys, idx), 10, value) != 0) {
            log_error("The setting '%s' in '%s' isn't a number", Db_KeySettings[idx], db_path);
            return ERR_UNSUCCESSFUL;
        }
        ++count;
    }

    if (count == 0) {
        return 0;
    }
    if (count != ARRAY_SIZE(Db_KeySettings)) {
        log_error("Only some of the server keys are saved in '%s'", db_path);
        return ERR_UNSUCCESSFUL;
    }

    int ret;
    if ((ret = DhmKeys_Validate(keys, true, db_path, false)) != 0) {
        return ret;
    }
    *found = true;
    return 0;
}

// Replaces the server keys in one transaction.
int Db_SaveKeys(const char *db_path, const DhmKeys *keys)
{
    char values[ARRAY_SIZE(Db_KeySettings)][DHM_DECIMAL_MAX];
    const char *value_ptrs[ARRAY_SIZE(Db_KeySettings)];
    for (size_t idx = 0; idx < ARRAY_SIZE(Db_KeySettings); ++idx) {
        int ret;
        if ((ret = DhmKeys_ToDecimal(Db_KeyValue((DhmKeys *)keys, idx), values[idx], sizeof(values[idx]))) != 0) {
            return ret;
        }
        value_ptrs[idx] = values[idx];
    }
    return Db_SetSettings(db_path, Db_KeySettings, value_ptrs, ARRAY_SIZE(Db_KeySettings));
}
