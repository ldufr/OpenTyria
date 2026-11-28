#pragma once

// With no arguments OpenTyria opens the setup GUI. `sqlite3` is the regular
// sqlite shell (deps/sqlite-amalgamation-*/shell.c) compiled in.

#if !defined(OPENTYRIA_NO_SQLITE_SHELL)
int sqlite3_shell_main(int argc, char **argv);
#endif

static Server *volatile g_MainServer;

// Only asks the loop to stop: freeing the server isn't safe in a signal
// handler. A second Ctrl+C (or SIGTERM) ends the process right away.
static void signal_handler(int signum)
{
    Server *server = g_MainServer;
    if (server != NULL) {
        server->keep_running = false;
    }
    signal(signum, SIG_DFL);
}

static void Main_PrintUsage(FILE *out)
{
    fprintf(out,
        "Usage: OpenTyria [command] [options]\n"
        "\n"
        "With no command, opens the setup and launch window.\n"
        "\n"
        "Commands:\n"
        "  server [--data-dir DIR] [--address HOST] [--trace-msgs | --no-trace-msgs]\n"
        "         [--trace-file PATH]\n"
        "                                   Run the server without the GUI. DIR holds\n"
        "                                   Gw.dat/Gw.snapshot (default: the folder\n"
        "                                   saved by the GUI, else the current folder).\n"
        "                                   HOST is the address players outside the\n"
        "                                   local network connect to (default: the one\n"
        "                                   saved by the GUI). Forward TCP ports 6112\n"
        "                                   and %d to this computer for them.\n"
        "                                   --trace-msgs records every message with the\n"
        "                                   clients in the traces folder of the app data\n"
        "                                   folder (default: the GUI setting, on in debug\n"
        "                                   builds). --trace-file appends to PATH instead.\n"
        "  migrate [--db PATH]              Create the database or apply the migrations\n"
        "                                   it's missing (default PATH: %s).\n"
        "                                   The GUI and `server` also do this on startup.\n"
        "  seed [--db PATH]                 Recreate the database from the migrations,\n"
        "                                   erasing all accounts and characters.\n"
        "  backup [-o FILE] [--db PATH]     Write a gzip compressed copy of the database\n"
        "                                   to FILE (default: a dated file in %s).\n"
        "                                   Works while the server runs.\n"
        "  restore FILE [--db PATH]         Replace the database with the backup FILE.\n"
        "                                   Stop the server first.\n"
        "  gen-keys [-o FILE]               Generate new Diffie-Hellman keys and print\n"
        "                                   them or write them to FILE. The GUI and\n"
        "                                   `server` keep their own keys in the database.\n"
        "  import-keys FILE [--db PATH]     Replace the keys in the database with the\n"
        "                                   ones in FILE (for example an old keys.txt).\n"
        "  export-keys [-o FILE] [--public] [--db PATH]\n"
        "                                   Print the keys in the database or write them\n"
        "                                   to FILE. --public leaves out the private key.\n"
        "                                   The rest is what another computer needs to\n"
        "                                   patch its client.\n"
        "  patch-gw INPUT [KEYS] [--output OUT] [--db PATH]\n"
        "                                   Patch Gw.exe with the keys in the KEYS file\n"
        "                                   or else in the database (default output:\n"
        "                                   INPUT with .custom before the extension).\n"
        "  webgate [--port PORT]            Run the login webgate (default port %d).\n"
#if !defined(OPENTYRIA_NO_SQLITE_SHELL)
        "  sqlite3 [ARGS...]                The sqlite3 command-line shell.\n"
#endif
        "  help                             Show this message.\n"
        "\n"
        "Code generators (run from the repository root):\n"
        "  gen-msgnames [OPCODES] [-o FILE] Write msgnames.h from OPCODES (default:\n"
        "                                   %s).\n",
        WEBGATE_DEFAULT_PORT, Db_DefaultPath(), Db_BackupFolder(), WEBGATE_DEFAULT_PORT,
        GEN_MSGNAMES_DEFAULT_OPCODES);

#if PLATFORM_WINDOWS
    fprintf(out, "\nReverse engineering tools (attach to a running Gw.exe):\n");
    ReTools_PrintUsage(out);
#endif
}

// Returns the value after `name` at argv[*idx], or NULL.
static const char* Main_OptionValue(int argc, char **argv, int *idx, const char *name)
{
    if (strcmp(argv[*idx], name) != 0) {
        return NULL;
    }
    if (argc <= *idx + 1) {
        fprintf(stderr, "Missing value for '%s'\n", name);
        exit(2);
    }
    return argv[++*idx];
}

static int Main_UnknownArgument(const char *arg)
{
    fprintf(stderr, "Unknown argument '%s'. Run `OpenTyria help`.\n", arg);
    return 2;
}

static int Main_RunServer(const char *data_dir, const char *address);

static int Main_Server(int argc, char **argv)
{
    const char *data_dir = NULL;
    const char *address = NULL;
    for (int idx = 1; idx < argc; ++idx) {
        const char *val;
        if ((val = Main_OptionValue(argc, argv, &idx, "--data-dir")) != NULL) {
            data_dir = val;
        } else if ((val = Main_OptionValue(argc, argv, &idx, "--address")) != NULL) {
            address = val;
        } else if (strcmp(argv[idx], "--trace-msgs") == 0) {
            Server_TraceOverride = 1;
        } else if (strcmp(argv[idx], "--no-trace-msgs") == 0) {
            Server_TraceOverride = 0;
        } else if ((val = Main_OptionValue(argc, argv, &idx, "--trace-file")) != NULL) {
            Server_TraceOverride = 1;
            Server_TraceFile = val;
        } else {
            return Main_UnknownArgument(argv[idx]);
        }
    }

    // Saves the log to the database like the launcher does.
    DbLogs_Init(Db_DefaultPath());
    log_set_sink(DbLogs_Sink, NULL);
    int ret = Main_RunServer(data_dir, address);
    DbLogs_Shutdown();
    log_set_sink(NULL, NULL);
    return ret;
}

static int Main_RunServer(const char *data_dir, const char *address)
{
    if (Db_Migrate(Db_DefaultPath()) != 0) {
        return 1;
    }
    DbLogs_SetEnabled(true);

    if (data_dir == NULL) {
        Launcher_LoadSettings();
        data_dir = g_Launcher.data_dir[0] ? g_Launcher.data_dir : ".";
    }

    char saved_address[256] = {0};
    if (address == NULL) {
        bool found;
        if (Db_GetSetting(Db_DefaultPath(), DB_SETTING_SERVER_ADDRESS, saved_address, sizeof(saved_address), &found) == 0 && found) {
            address = saved_address;
        }
    }

    static Server server;
    if (Server_Setup(&server, data_dir, address) != 0) {
        return 1;
    }

    g_MainServer = &server;
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    Server_Loop(&server);
    signal(SIGINT, SIG_DFL);
    signal(SIGTERM, SIG_DFL);
    g_MainServer = NULL;
    Server_Free(&server);
    return 0;
}

// `migrate` and `seed`: both take an optional `--db PATH`.
static int Main_Database(int argc, char **argv, bool reset)
{
    const char *db_path = Db_DefaultPath();
    for (int idx = 1; idx < argc; ++idx) {
        const char *val;
        if ((val = Main_OptionValue(argc, argv, &idx, "--db")) != NULL) {
            db_path = val;
        } else {
            return Main_UnknownArgument(argv[idx]);
        }
    }

    int ret = reset ? Db_Reset(db_path) : Db_Migrate(db_path);
    return ret == 0 ? 0 : 1;
}

static int Main_GenKeys(int argc, char **argv)
{
    const char *output = NULL;
    for (int idx = 1; idx < argc; ++idx) {
        const char *val;
        if ((val = Main_OptionValue(argc, argv, &idx, "-o")) != NULL ||
            (val = Main_OptionValue(argc, argv, &idx, "--output")) != NULL) {
            output = val;
        } else {
            return Main_UnknownArgument(argv[idx]);
        }
    }

    DhmKeys keys;
    DhmKeys_Init(&keys);

    int ret;
    if ((ret = DhmKeys_Generate(&keys)) == 0) {
        ret = output ? DhmKeys_Save(&keys, true, output) : DhmKeys_Write(&keys, true, stdout);
    }

    DhmKeys_Free(&keys);
    return ret == 0 ? 0 : 1;
}

// Loads the keys saved in `db_path` and fails if there are none yet.
static int Main_LoadDbKeys(const char *db_path, DhmKeys *keys)
{
    bool found;
    int ret = Db_LoadKeys(db_path, keys, &found);
    if (ret == 0 && !found) {
        log_error(
            "There are no keys in '%s' yet. Open the GUI or run `OpenTyria server` once to "
            "generate them, or run `OpenTyria import-keys FILE`.", db_path);
        ret = ERR_UNSUCCESSFUL;
    }
    return ret;
}

static int Main_ImportKeys(int argc, char **argv)
{
    const char *input = NULL;
    const char *db_path = Db_DefaultPath();
    for (int idx = 1; idx < argc; ++idx) {
        const char *val;
        if ((val = Main_OptionValue(argc, argv, &idx, "--db")) != NULL) {
            db_path = val;
        } else if (argv[idx][0] != '-' && input == NULL) {
            input = argv[idx];
        } else {
            return Main_UnknownArgument(argv[idx]);
        }
    }

    if (input == NULL) {
        fprintf(stderr, "Usage: OpenTyria import-keys FILE [--db PATH]\n");
        return 2;
    }

    if (Db_Migrate(db_path) != 0) {
        return 1;
    }

    DhmKeys keys;
    DhmKeys_Init(&keys);
    int ret;
    if ((ret = DhmKeys_Load(&keys, input, true, false)) == 0 && (ret = Db_SaveKeys(db_path, &keys)) == 0) {
        log_info(
            "Imported the keys from '%s' into '%s'. Clients patched with the previous keys "
            "must be patched again.", input, db_path);
    }
    DhmKeys_Free(&keys);
    return ret == 0 ? 0 : 1;
}

static int Main_ExportKeys(int argc, char **argv)
{
    const char *output = NULL;
    const char *db_path = Db_DefaultPath();
    bool include_private = true;
    for (int idx = 1; idx < argc; ++idx) {
        const char *val;
        if ((val = Main_OptionValue(argc, argv, &idx, "-o")) != NULL ||
            (val = Main_OptionValue(argc, argv, &idx, "--output")) != NULL) {
            output = val;
        } else if ((val = Main_OptionValue(argc, argv, &idx, "--db")) != NULL) {
            db_path = val;
        } else if (strcmp(argv[idx], "--public") == 0) {
            include_private = false;
        } else {
            return Main_UnknownArgument(argv[idx]);
        }
    }

    DhmKeys keys;
    DhmKeys_Init(&keys);
    int ret;
    if ((ret = Main_LoadDbKeys(db_path, &keys)) == 0) {
        ret = output ? DhmKeys_Save(&keys, include_private, output) : DhmKeys_Write(&keys, include_private, stdout);
    }
    DhmKeys_Free(&keys);
    return ret == 0 ? 0 : 1;
}

static int Main_PatchGw(int argc, char **argv)
{
    const char *positional[2] = {0};
    int positional_count = 0;
    const char *output = NULL;
    const char *db_path = Db_DefaultPath();
    for (int idx = 1; idx < argc; ++idx) {
        const char *val;
        if ((val = Main_OptionValue(argc, argv, &idx, "--output")) != NULL) {
            output = val;
        } else if ((val = Main_OptionValue(argc, argv, &idx, "--db")) != NULL) {
            db_path = val;
        } else if (argv[idx][0] != '-' && positional_count < 2) {
            positional[positional_count++] = argv[idx];
        } else {
            return Main_UnknownArgument(argv[idx]);
        }
    }

    if (positional_count == 0) {
        fprintf(stderr, "Usage: OpenTyria patch-gw INPUT [KEYS_FILE] [--output OUT] [--db PATH]\n");
        return 2;
    }

    char default_output[1024];
    if (output == NULL) {
        PatchGw_DefaultOutputPath(positional[0], default_output, sizeof(default_output));
        output = default_output;
    }

    DhmKeys keys;
    DhmKeys_Init(&keys);
    int ret;
    if (positional_count == 2) {
        // The private key isn't needed. A file from `export-keys --public` is enough.
        log_info("[+] Key's file: %s", positional[1]);
        ret = DhmKeys_Load(&keys, positional[1], false, false);
    } else {
        log_info("[+] Keys from: %s", db_path);
        ret = Main_LoadDbKeys(db_path, &keys);
    }
    if (ret == 0) {
        ret = PatchGw(positional[0], output, &keys);
    }
    DhmKeys_Free(&keys);
    return ret == 0 ? 0 : 1;
}

static int Main_Backup(int argc, char **argv)
{
    const char *output = NULL;
    const char *db_path = Db_DefaultPath();
    for (int idx = 1; idx < argc; ++idx) {
        const char *val;
        if ((val = Main_OptionValue(argc, argv, &idx, "-o")) != NULL ||
            (val = Main_OptionValue(argc, argv, &idx, "--output")) != NULL) {
            output = val;
        } else if ((val = Main_OptionValue(argc, argv, &idx, "--db")) != NULL) {
            db_path = val;
        } else {
            return Main_UnknownArgument(argv[idx]);
        }
    }

    char path[1024];
    if (output == NULL) {
        Db_DefaultBackupPath(path, sizeof(path));
        output = path;
    }
    return Db_Backup(db_path, output) == 0 ? 0 : 1;
}

static int Main_Restore(int argc, char **argv)
{
    const char *input = NULL;
    const char *db_path = Db_DefaultPath();
    for (int idx = 1; idx < argc; ++idx) {
        const char *val;
        if ((val = Main_OptionValue(argc, argv, &idx, "--db")) != NULL) {
            db_path = val;
        } else if (input == NULL && argv[idx][0] != '-') {
            input = argv[idx];
        } else {
            return Main_UnknownArgument(argv[idx]);
        }
    }
    if (input == NULL) {
        fprintf(stderr, "Usage: OpenTyria restore FILE [--db PATH]\n");
        return 2;
    }
    // Brings an older backup up to date.
    if (Db_Restore(input, db_path) != 0 || Db_Migrate(db_path) != 0) {
        return 1;
    }
    return 0;
}

static int Main_WebGate(int argc, char **argv)
{
    unsigned long port = WEBGATE_DEFAULT_PORT;
    for (int idx = 1; idx < argc; ++idx) {
        const char *val;
        if ((val = Main_OptionValue(argc, argv, &idx, "--port")) != NULL) {
            port = strtoul(val, NULL, 10);
            if (port == 0 || 65535 < port) {
                fprintf(stderr, "Invalid port '%s'\n", val);
                return 2;
            }
        } else {
            return Main_UnknownArgument(argv[idx]);
        }
    }

    static WebGate gate;
    if (WebGate_Listen(&gate, (uint16_t)port) != 0) {
        return 1;
    }
    WebGate_Serve(&gate);
    return 0;
}

int main(int argc, char **argv)
{
#if PLATFORM_LINUX
    // A client closing its socket mid-send must not kill the server.
    signal(SIGPIPE, SIG_IGN);
#endif

    const char *command = argc < 2 ? NULL : argv[1];

#if !defined(OPENTYRIA_NO_SQLITE_SHELL)
    // The shell does its own setup and argument parsing.
    if (command != NULL && strcmp(command, "sqlite3") == 0) {
        return sqlite3_shell_main(argc - 1, argv + 1);
    }
#endif

    int ret;
    if ((ret = sys_init()) != 0) {
        fprintf(stderr, "Failed to initialize the system layer (ret: %d)\n", ret);
        return 1;
    }

    // Every file OpenTyria writes for itself goes to the app data folder.
    if ((ret = Db_InitPaths()) != 0) {
        fprintf(stderr, "Couldn't create the folder to keep the database in\n");
        sys_free();
        return 1;
    }
    MsgTrace_Init();

    int sub_argc = argc - 1;
    char **sub_argv = argv + 1;

    if (command != NULL) {
        // Launcher_Init does it for the GUI where the log is shown.
        Launcher_CopyOldDatabase(argv[0]);
    }

    if (command == NULL) {
        Launcher_Init(argv[0]);
        ret = Gui_Run(argc, argv);
        Launcher_Shutdown();
    } else if (strcmp(command, "server") == 0) {
        ret = Main_Server(sub_argc, sub_argv);
    } else if (strcmp(command, "migrate") == 0) {
        ret = Main_Database(sub_argc, sub_argv, false);
    } else if (strcmp(command, "seed") == 0) {
        ret = Main_Database(sub_argc, sub_argv, true);
    } else if (strcmp(command, "backup") == 0) {
        ret = Main_Backup(sub_argc, sub_argv);
    } else if (strcmp(command, "restore") == 0) {
        ret = Main_Restore(sub_argc, sub_argv);
    } else if (strcmp(command, "gen-keys") == 0) {
        ret = Main_GenKeys(sub_argc, sub_argv);
    } else if (strcmp(command, "import-keys") == 0) {
        ret = Main_ImportKeys(sub_argc, sub_argv);
    } else if (strcmp(command, "export-keys") == 0) {
        ret = Main_ExportKeys(sub_argc, sub_argv);
    } else if (strcmp(command, "patch-gw") == 0) {
        ret = Main_PatchGw(sub_argc, sub_argv);
    } else if (strcmp(command, "webgate") == 0) {
        ret = Main_WebGate(sub_argc, sub_argv);
    } else if (strcmp(command, "gen-msgnames") == 0) {
        ret = GenMsgNames_Main(sub_argc, sub_argv);
    } else if (strcmp(command, "help") == 0 || strcmp(command, "--help") == 0 || strcmp(command, "-h") == 0) {
        Main_PrintUsage(stdout);
        ret = 0;
#if PLATFORM_WINDOWS
    } else if (ReTools_IsCommand(command)) {
        ret = ReTools_Main(sub_argc, sub_argv);
#endif
    } else {
        fprintf(stderr, "Unknown command '%s'\n\n", command);
        Main_PrintUsage(stderr);
        ret = 2;
    }

    if (sys_free() != 0) {
        log_warn("Didn't uninitialize correctly");
    }

    return ret;
}
