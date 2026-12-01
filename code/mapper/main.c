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
        "  gen-map-population TRACE... MAP_ID [NAME] [-o FILE]\n"
        "                               Write the population of the map MAP_ID from\n"
        "                               official traces (plain or .jsonl.gz) into\n"
        "                               its manifest. FILE keeps everything but its\n"
        "                               population and the chest drops of the\n"
        "                               professions the traces don't have.\n"
        "  extract [--from DIR] [--out DIR]\n"
        "                               Write quests/, mobs/, items/, and names.json\n"
        "                               into DIR from every map of the archive.\n"
        "                               `--out data` writes into the repository's data\n"
        "                               folders.\n"
        "  index [--from DIR] [--db PATH]\n"
        "                               Put every line of the archive in an SQLite\n"
        "                               database (default: DIR/index.db) to query.\n"
        "  skills [--from DIR] [--all] [--json]\n"
        "                               List the skills of the professions (every\n"
        "                               skill of Gw.exe with --all) with what was\n"
        "                               recorded of them on every map of the archive.\n"
        "  text [--gw-dir DIR] WORD... | --trace TRACE [-o OUT]\n"
        "                               Print the English text of an encoded string or\n"
        "                               add the texts of its strings to every line of\n"
        "                               a trace. See `Mapper text --help`.\n"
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
    MapperText_Init();

    if (command == NULL) {
        ret = Gui_MapperRun(argc, argv);
    } else if (strcmp(command, "replay") == 0) {
        ret = Mapper_ReplayMain(argc - 1, argv + 1);
    } else if (strcmp(command, "gen-map-population") == 0) {
        ret = GenMapPopulation_Main(argc - 1, argv + 1);
    } else if (strcmp(command, "extract") == 0) {
        ret = Mapper_ExtractMain(argc - 1, argv + 1);
    } else if (strcmp(command, "index") == 0) {
        ret = Mapper_IndexMain(argc - 1, argv + 1);
    } else if (strcmp(command, "skills") == 0) {
        ret = Mapper_SkillsMain(argc - 1, argv + 1);
    } else if (strcmp(command, "text") == 0) {
        ret = Mapper_TextMain(argc - 1, argv + 1);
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
