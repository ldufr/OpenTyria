#pragma once

// The database is built from the migrations in `db/`: SQL files named
// `NNNN_description.sql`, applied in order of their number. They're built
// into the executable (see DbMigrations.h). Each one runs in its own
// transaction and is recorded in the `schema_migrations` table, so an
// existing database only gets the migrations it doesn't have yet. To change
// the schema, add a file with the next number; don't edit one that may
// already be applied somewhere.

#include "DbMigrations.h"

#define DB_MIGRATIONS_MAX         256
#define DB_MIGRATION_NAME_MAX     256

typedef struct DbMigration {
    unsigned version;
    char     name[DB_MIGRATION_NAME_MAX];
} DbMigration;

typedef struct DbMigrationList {
    size_t      count;
    DbMigration items[DB_MIGRATIONS_MAX];
} DbMigrationList;

#if !PLATFORM_WINDOWS
// Each SQL file followed by a 0 so it can be passed to sqlite3_exec as is.
# define DB_MIGRATION_INCBIN(version, name)                    \
    ".balign 16\n"                                             \
    "Db_Migration" #version ":\n"                              \
    ".incbin \"" DB_MIGRATIONS_SRC_DIR "/" name "\"\n"         \
    ".byte 0\n"
__asm__(
    ".pushsection .rodata\n"
    DB_MIGRATIONS(DB_MIGRATION_INCBIN)
    ".popsection\n");
# define DB_MIGRATION_EXTERN(version, name) \
    extern const char Db_Migration##version[] __attribute__((visibility("hidden")));
DB_MIGRATIONS(DB_MIGRATION_EXTERN)
#endif

typedef struct DbEmbeddedMigration {
    unsigned    version;
    const char *name;
#if !PLATFORM_WINDOWS
    const char *sql;
#endif
} DbEmbeddedMigration;

#if PLATFORM_WINDOWS
# define DB_MIGRATION_ENTRY(version, name) { version, name },
#else
# define DB_MIGRATION_ENTRY(version, name) { version, name, Db_Migration##version },
#endif
static const DbEmbeddedMigration Db_EmbeddedMigrations[] = {
    DB_MIGRATIONS(DB_MIGRATION_ENTRY)
};

// Copies the SQL of the embedded migration `version` to a new 0 terminated
// buffer for the caller to free.
static int DbMigrate_LoadSql(unsigned version, char **result)
{
    const char *sql = NULL;
    size_t len = 0;
    for (size_t idx = 0; idx < ARRAY_SIZE(Db_EmbeddedMigrations); ++idx) {
        if (Db_EmbeddedMigrations[idx].version != version) {
            continue;
        }
#if PLATFORM_WINDOWS
        HRSRC res = FindResourceA(NULL, MAKEINTRESOURCEA(DB_MIGRATION_RES_BASE + version), MAKEINTRESOURCEA(10) /* RT_RCDATA */);
        HGLOBAL loaded = res ? LoadResource(NULL, res) : NULL;
        sql = loaded ? (const char *)LockResource(loaded) : NULL;
        len = sql ? SizeofResource(NULL, res) : 0;
#else
        sql = Db_EmbeddedMigrations[idx].sql;
        len = strlen(sql);
#endif
        break;
    }

    if (sql == NULL) {
        log_error("Migration %04u isn't built into this executable", version);
        return ERR_UNSUCCESSFUL;
    }

    char *copy;
    if ((copy = malloc(len + 1)) == NULL) {
        return ERR_OUT_OF_MEMORY;
    }
    memcpy(copy, sql, len);
    copy[len] = 0;
    *result = copy;
    return 0;
}

static bool DbMigrate_FileExists(const char *path)
{
    FILE *file;
    if ((file = fopen(path, "rb")) == NULL) {
        return false;
    }
    fclose(file);
    return true;
}

// Lists the migrations built into the executable, sorted by version.
static int DbMigrate_List(DbMigrationList *list)
{
    list->count = 0;
    for (size_t idx = 0; idx < ARRAY_SIZE(Db_EmbeddedMigrations); ++idx) {
        const DbEmbeddedMigration *embedded = &Db_EmbeddedMigrations[idx];
        if (list->count == DB_MIGRATIONS_MAX) {
            log_error("More than %d migrations", DB_MIGRATIONS_MAX);
            return ERR_UNSUCCESSFUL;
        }
        // DB_MIGRATIONS must list them in order. A mistake there would apply
        // them in the wrong order.
        if (idx != 0 && embedded->version <= list->items[idx - 1].version) {
            log_error("Migration '%s' is out of order in DbMigrations.h", embedded->name);
            return ERR_UNSUCCESSFUL;
        }
        DbMigration *migration = &list->items[list->count++];
        migration->version = embedded->version;
        stbsp_snprintf(migration->name, sizeof(migration->name), "%s", embedded->name);
    }
    return 0;
}

static int DbMigrate_Exec(sqlite3 *conn, const char *sql, const char *what)
{
    char *errmsg = NULL;
    int err;
    if ((err = sqlite3_exec(conn, sql, NULL, NULL, &errmsg)) != SQLITE_OK) {
        log_error("Failed to run %s: %s", what, errmsg ? errmsg : sqlite3_errstr(err));
        sqlite3_free(errmsg);
        return ERR_UNSUCCESSFUL;
    }
    return 0;
}

// Runs a query returning one integer, `*result` is 0 if there is no row.
static int DbMigrate_QueryInt(sqlite3 *conn, const char *sql, int64_t *result)
{
    sqlite3_stmt *stmt;
    int err;
    if ((err = sqlite3_prepare_v2(conn, sql, -1, &stmt, NULL)) != SQLITE_OK) {
        log_error("Failed to prepare '%s': %s", sql, sqlite3_errmsg(conn));
        return ERR_UNSUCCESSFUL;
    }

    *result = 0;
    int ret = 0;
    if ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
        *result = sqlite3_column_int64(stmt, 0);
    } else if (err != SQLITE_DONE) {
        log_error("Failed to run '%s': %s", sql, sqlite3_errmsg(conn));
        ret = ERR_UNSUCCESSFUL;
    }

    sqlite3_finalize(stmt);
    return ret;
}

static int DbMigrate_IsApplied(sqlite3 *conn, unsigned version, bool *result)
{
    sqlite3_stmt *stmt;
    if (sqlite3_prepare_v2(conn, "SELECT 1 FROM schema_migrations WHERE version = ?;", -1, &stmt, NULL) != SQLITE_OK) {
        log_error("Failed to read the applied migrations: %s", sqlite3_errmsg(conn));
        return ERR_UNSUCCESSFUL;
    }

    sqlite3_bind_int64(stmt, 1, version);
    int err = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (err != SQLITE_ROW && err != SQLITE_DONE) {
        log_error("Failed to read the applied migrations: %s", sqlite3_errmsg(conn));
        return ERR_UNSUCCESSFUL;
    }

    *result = err == SQLITE_ROW;
    return 0;
}

static int DbMigrate_Record(sqlite3 *conn, const DbMigration *migration)
{
    sqlite3_stmt *stmt;
    if (sqlite3_prepare_v2(conn, "INSERT INTO schema_migrations (version, name) VALUES (?, ?);", -1, &stmt, NULL) != SQLITE_OK) {
        log_error("Failed to record migration '%s': %s", migration->name, sqlite3_errmsg(conn));
        return ERR_UNSUCCESSFUL;
    }

    sqlite3_bind_int64(stmt, 1, migration->version);
    sqlite3_bind_text(stmt, 2, migration->name, -1, SQLITE_STATIC);
    int err = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (err != SQLITE_DONE) {
        log_error("Failed to record migration '%s': %s", migration->name, sqlite3_errmsg(conn));
        return ERR_UNSUCCESSFUL;
    }
    return 0;
}

// Creates `schema_migrations` if needed. A database made by the old
// `db/seed.sql` has the tables of migration 1 but no `schema_migrations`, so
// migration 1 is recorded as applied instead of being run (it starts by
// dropping every table).
static int DbMigrate_EnsureTable(sqlite3 *conn, const DbMigrationList *list)
{
    int ret;
    int64_t has_table;
    if ((ret = DbMigrate_QueryInt(conn, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = 'schema_migrations';", &has_table)) != 0) {
        return ret;
    }
    if (has_table) {
        return 0;
    }

    int64_t legacy_tables;
    if ((ret = DbMigrate_QueryInt(conn,
            "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name IN "
            "('users', 'sessions', 'accounts', 'characters');", &legacy_tables)) != 0) {
        return ret;
    }

    static const char create[] =
        "CREATE TABLE schema_migrations ("
        "    version    INTEGER PRIMARY KEY,"
        "    name       VARCHAR NOT NULL,"
        "    applied_at DATETIME DEFAULT CURRENT_TIMESTAMP"
        ");";

    if ((ret = DbMigrate_Exec(conn, "BEGIN;", "BEGIN")) != 0) {
        return ret;
    }
    if ((ret = DbMigrate_Exec(conn, create, "CREATE TABLE schema_migrations")) == 0 &&
        legacy_tables == 4 && list->items[0].version == 1) {
        log_info("'%s' predates migrations, marking '%s' as applied", sqlite3_db_filename(conn, "main"), list->items[0].name);
        ret = DbMigrate_Record(conn, &list->items[0]);
    }
    if (ret == 0) {
        ret = DbMigrate_Exec(conn, "COMMIT;", "COMMIT");
    }
    if (ret != 0) {
        DbMigrate_Exec(conn, "ROLLBACK;", "ROLLBACK");
    }
    return ret;
}

static int DbMigrate_Apply(sqlite3 *conn, const DbMigration *migration)
{
    int ret;
    char *sql;
    if ((ret = DbMigrate_LoadSql(migration->version, &sql)) != 0) {
        return ret;
    }

    if ((ret = DbMigrate_Exec(conn, "BEGIN;", "BEGIN")) == 0) {
        if ((ret = DbMigrate_Exec(conn, sql, migration->name)) == 0 &&
            (ret = DbMigrate_Record(conn, migration)) == 0) {
            ret = DbMigrate_Exec(conn, "COMMIT;", "COMMIT");
        }
        if (ret != 0) {
            DbMigrate_Exec(conn, "ROLLBACK;", "ROLLBACK");
        }
    }

    free(sql);
    if (ret == 0) {
        log_info("Applied migration '%s'", migration->name);
    }
    return ret;
}

// Creates `db_path` if it doesn't exist and applies the migrations it is
// missing. Stops at the first one that fails, leaving the earlier ones applied.
int Db_Migrate(const char *db_path)
{
    int ret;

    // Static, the list is ~66 KB.
    static DbMigrationList list;
    if ((ret = DbMigrate_List(&list)) != 0) {
        return ret;
    }

    sqlite3 *conn;
    int err;
    if ((err = sqlite3_open(db_path, &conn)) != SQLITE_OK) {
        log_error("Couldn't open the database '%s': %s", db_path, sqlite3_errstr(err));
        sqlite3_close(conn);
        return ERR_UNSUCCESSFUL;
    }

    if ((ret = DbMigrate_EnsureTable(conn, &list)) != 0) {
        sqlite3_close(conn);
        return ret;
    }

    size_t applied = 0;
    for (size_t idx = 0; idx < list.count; ++idx) {
        bool done;
        if ((ret = DbMigrate_IsApplied(conn, list.items[idx].version, &done)) != 0) {
            break;
        }
        if (!done) {
            if ((ret = DbMigrate_Apply(conn, &list.items[idx])) != 0) {
                break;
            }
            ++applied;
        }
    }

    int64_t latest = 0;
    if (ret == 0 && (ret = DbMigrate_QueryInt(conn, "SELECT MAX(version) FROM schema_migrations;", &latest)) == 0) {
        unsigned known = list.items[list.count - 1].version;
        if (known < latest) {
            log_warn(
                "'%s' has migration %04" PRId64 " but the newest this OpenTyria knows is %04u. Is it an older version?",
                db_path, latest, known);
        } else if (applied != 0) {
            log_info("Database '%s' is at migration %04" PRId64, db_path, latest);
        }
    }

    sqlite3_close(conn);
    return ret;
}

// Reads which migrations `db_path` has. Fails if the database doesn't exist.
int Db_GetMigrationStatus(const char *db_path, unsigned *latest, size_t *pending)
{
    int ret;
    static DbMigrationList list;
    if ((ret = DbMigrate_List(&list)) != 0) {
        return ret;
    }

    sqlite3 *conn;
    if (sqlite3_open_v2(db_path, &conn, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        sqlite3_close(conn);
        return ERR_UNSUCCESSFUL;
    }

    int64_t has_table;
    if ((ret = DbMigrate_QueryInt(conn, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = 'schema_migrations';", &has_table)) == 0) {
        if (!has_table) {
            *latest = 0;
            *pending = list.count;
        } else {
            int64_t max_version;
            *pending = 0;
            for (size_t idx = 0; ret == 0 && idx < list.count; ++idx) {
                bool done;
                if ((ret = DbMigrate_IsApplied(conn, list.items[idx].version, &done)) == 0 && !done) {
                    ++*pending;
                }
            }
            if (ret == 0 && (ret = DbMigrate_QueryInt(conn, "SELECT MAX(version) FROM schema_migrations;", &max_version)) == 0) {
                *latest = (unsigned)max_version;
            }
        }
    }

    sqlite3_close(conn);
    return ret;
}

// Recreates `db_path` from every migration, erasing all accounts, characters
// and items. The `settings`, `servers`, and `logs` rows are kept. If a migration
// fails the old database is put back.
int Db_Reset(const char *db_path)
{
    char backup[1024];
    stbsp_snprintf(backup, sizeof(backup), "%s.old", db_path);

    bool had_db = DbMigrate_FileExists(db_path);
    if (had_db) {
        remove(backup);
        if (rename(db_path, backup) != 0) {
            log_error("Couldn't move '%s' to '%s'. Is the database still in use?", db_path, backup);
            return ERR_UNSUCCESSFUL;
        }
    }

    int ret = Db_Migrate(db_path);

    if (ret == 0 && had_db) {
        // Copy the settings over, if the old database had any.
        sqlite3 *conn;
        if (sqlite3_open(db_path, &conn) == SQLITE_OK) {
            sqlite3_stmt *stmt;
            if (sqlite3_prepare_v2(conn, "ATTACH DATABASE ? AS old;", -1, &stmt, NULL) == SQLITE_OK) {
                sqlite3_bind_text(stmt, 1, backup, -1, SQLITE_STATIC);
                int err = sqlite3_step(stmt);
                sqlite3_finalize(stmt);
                if (err == SQLITE_DONE) {
                    int64_t has_settings = 0;
                    DbMigrate_QueryInt(conn,
                        "SELECT COUNT(*) FROM old.sqlite_master WHERE type = 'table' AND name = 'settings';",
                        &has_settings);
                    if (has_settings) {
                        DbMigrate_Exec(conn,
                            "INSERT OR REPLACE INTO main.settings (key, value) SELECT key, value FROM old.settings;",
                            "copy settings");
                    }
                    int64_t has_servers = 0;
                    DbMigrate_QueryInt(conn,
                        "SELECT COUNT(*) FROM old.sqlite_master WHERE type = 'table' AND name = 'servers';",
                        &has_servers);
                    if (has_servers) {
                        DbMigrate_Exec(conn,
                            "INSERT INTO main.servers (id, name, address, generator, prime, server_public, created_at) "
                            "SELECT id, name, address, generator, prime, server_public, created_at FROM old.servers;",
                            "copy servers");
                    }
                    int64_t has_logs = 0;
                    DbMigrate_QueryInt(conn,
                        "SELECT COUNT(*) FROM old.sqlite_master WHERE type = 'table' AND name = 'logs';",
                        &has_logs);
                    if (has_logs) {
                        DbMigrate_Exec(conn,
                            "INSERT INTO main.logs (id, logged_at, level, message) "
                            "SELECT id, logged_at, level, message FROM old.logs;",
                            "copy logs");
                    }
                    DbMigrate_Exec(conn, "DETACH DATABASE old;", "DETACH");
                }
            }
        }
        sqlite3_close(conn);
    }

    if (ret != 0) {
        remove(db_path);
        if (had_db && rename(backup, db_path) != 0) {
            log_error("Couldn't restore '%s' from '%s'", db_path, backup);
        }
        return ret;
    }

    if (had_db) {
        remove(backup);
    }
    if (ret == 0) {
        log_info("Recreated the database '%s' from the migrations", db_path);
    }
    return ret;
}
