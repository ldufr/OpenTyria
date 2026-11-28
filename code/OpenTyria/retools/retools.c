#pragma once

// Reverse-engineering tools. They attach to a running 32-bit Guild Wars client
// so they only exist in the Windows build. rt_process.c, rt_pygw.c and
// rt_msgs.c hold the code they share.

#include "rt_process.c"
#include "rt_pygw.c"
#include "rt_msgs.c"
#include "rt_trace_packets.c"
#include "rt_trace_pathfinding.c"
#include "rt_dump_msgdefs.c"
#include "rt_draw_map.c"
#include "rt_packet_diff.c"

typedef struct ReToolCommand {
    const char *name;
    int       (*main)(int argc, char **argv);
    const char *usage;
} ReToolCommand;

static const ReToolCommand retools_commands[] = {
    { "trace-packets",     RtTracePackets_Main,     RT_TRACE_PACKETS_USAGE "  Print the messages a running client sends and receives and log them to a file" },
    { "trace-pathfinding", RtTracePathfinding_Main, "[--proc Gw.exe] [--pid PID]  Print the path finding calls of a running client" },
    { "dump-msgdefs",      RtDumpMsgdefs_Main,      "[--proc Gw.exe] [--pid PID] [--out-dir code/OpenTyria]  Regenerate msgdefs.c/msgdefs.info from a running client" },
    { "draw-map",          RtDrawMap_Main,          "[--proc Gw.exe] [--pid PID] [--camera]  Draw the walkable mesh of the client's current map" },
    { "packet-diff",       RtPacketDiff_Main,       "[--proc Gw.exe] [--pid PID] [--size-addr A] [--data-addr A]  Compare a client buffer to a captured one" },
};

bool ReTools_IsCommand(const char *name)
{
    for (size_t idx = 0; idx < ARRAY_SIZE(retools_commands); ++idx) {
        if (strcmp(retools_commands[idx].name, name) == 0)
            return true;
    }
    return false;
}

int ReTools_Main(int argc, char **argv)
{
    for (size_t idx = 0; idx < ARRAY_SIZE(retools_commands); ++idx) {
        if (strcmp(retools_commands[idx].name, argv[0]) == 0)
            return retools_commands[idx].main(argc, argv);
    }
    fprintf(stderr, "Unknown command '%s'\n", argv[0]);
    return 1;
}

void ReTools_PrintUsage(FILE *out)
{
    for (size_t idx = 0; idx < ARRAY_SIZE(retools_commands); ++idx) {
        fprintf(out, "  %-18s %s\n", retools_commands[idx].name, retools_commands[idx].usage);
    }
}
