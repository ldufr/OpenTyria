#pragma once

// With no arguments the mapper opens its window. See Mapper.h and
// docs/maps.md.

int Gui_MapperRun(int argc, char **argv);

static void MapperMain_PrintUsage(FILE *out)
{
    fprintf(out,
        "Usage: Mapper [command]\n"
        "\n"
        "With no command, opens the window that attaches to the official client and\n"
        "records the maps it enters into map manifests in %s%smapper.\n"
        "\n"
        "Commands:\n"
        "  replay TRACE... [--out DIR]  Read traces recorded with `trace-packets` or the\n"
        "                               mapper as if the client played them now and\n"
        "                               save the maps they enter (default DIR: the\n"
        "                               folder above). Prints what each map misses.\n"
        "  gen-map-population TRACE MAP_ID [NAME] [-o FILE]\n"
        "                               Write the population of the map MAP_ID from\n"
        "                               an official trace into its manifest. FILE\n"
        "                               keeps everything but its population.\n"
#if PLATFORM_WINDOWS
        "  trace [--pid PID] [--log-file PATH]\n"
        "                               The tracer the window runs: trace-packets for\n"
        "                               the official client. It stops when its\n"
        "                               standard input closes.\n"
#endif
        "  help                         Show this message.\n",
        Db_AppDataFolder(), PLATFORM_WINDOWS ? "\\" : "/");
}

int main(int argc, char **argv)
{
#if PLATFORM_LINUX
    signal(SIGPIPE, SIG_IGN);
#endif
    const char *command = argc < 2 ? NULL : argv[1];

    int ret;
    if ((ret = sys_init()) != 0) {
        fprintf(stderr, "Failed to initialize the system layer (ret: %d)\n", ret);
        return 1;
    }
    if ((ret = Db_InitPaths()) != 0) {
        fprintf(stderr, "Couldn't create the app data folder\n");
        sys_free();
        return 1;
    }
    MsgTrace_Init();

    if (command == NULL) {
        ret = Gui_MapperRun(argc, argv);
    } else if (strcmp(command, "replay") == 0) {
        ret = Mapper_ReplayMain(argc - 1, argv + 1);
    } else if (strcmp(command, "gen-map-population") == 0) {
        ret = GenMapPopulation_Main(argc - 1, argv + 1);
#if PLATFORM_WINDOWS
    } else if (strcmp(command, "trace") == 0) {
        ret = MapperTrace_Main(argc - 1, argv + 1);
#endif
    } else if (strcmp(command, "help") == 0 || strcmp(command, "--help") == 0 || strcmp(command, "-h") == 0) {
        MapperMain_PrintUsage(stdout);
        ret = 0;
    } else {
        fprintf(stderr, "Unknown command '%s'\n\n", command);
        MapperMain_PrintUsage(stderr);
        ret = 2;
    }

    sys_free();
    return ret;
}
