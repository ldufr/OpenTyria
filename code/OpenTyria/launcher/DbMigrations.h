#pragma once

// Every migration in `db/`, in order. The SQL files are built into the
// executable so it doesn't need the repository to run. To add one:
//   1. Add `db/NNNN_description.sql` with the next number.
//   2. Add a line for it below.
//   3. Add a line for it to win32/OpenTyria.rc with the ID 1000 + NNNN.
// The unit tests fail if a file in `db/` is missing from either list.
//
// X(version, file name)
#define DB_MIGRATIONS(X)                  \
    X(1, "0001_initial_seed.sql")         \
    X(2, "0002_settings.sql")             \
    X(3, "0003_servers.sql")              \
    X(4, "0004_logs.sql")                 \
    X(5, "0005_character_mode_flags.sql") \
    X(6, "0006_character_entered_game.sql") \
    X(7, "0007_character_map_bitmaps.sql") \
    X(8, "0008_character_quests.sql")     \
    X(9, "0009_item_details.sql")     \
    X(10, "0010_character_attributes.sql")

// The Windows resource ID of a migration (see win32/OpenTyria.rc).
#define DB_MIGRATION_RES_BASE 1000

// The folder `.incbin` reads the SQL files from on Linux. The Makefile passes
// its absolute path. This default works when building from the repository root.
#ifndef DB_MIGRATIONS_SRC_DIR
# define DB_MIGRATIONS_SRC_DIR "db"
#endif
