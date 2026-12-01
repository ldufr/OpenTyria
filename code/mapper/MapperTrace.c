#pragma once

// `Mapper.exe trace`: the tracer the mapper runs (see MapperTracer.c). It's
// trace-packets (retools/rt_trace_packets.c) with the client messages, the
// official client only, the message names built into the executable, the
// player's position and one status line per step instead of one line per
// message. It detaches from the
// client when its standard input closes so the mapper can stop it without
// leaving breakpoints in the client. Only the Windows build has it since the
// tracer uses the Windows debugging API.

#if PLATFORM_WINDOWS

static DWORD WINAPI MapperTrace_WatchStdin(LPVOID param)
{
    (void)param;
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    char buffer[256];
    DWORD count;
    while (ReadFile(input, buffer, sizeof(buffer), &count, NULL) && count != 0) {
    }
    // Rt_InstallCtrlHandler clears the flag so it's set until the process ends.
    for (;;) {
        rt_stop_requested = 1;
        Sleep(100);
    }
}

static int MapperTrace_Main(int argc, char **argv)
{
    // The mapper reads the status lines as they come.
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD type = input != NULL && input != INVALID_HANDLE_VALUE ? GetFileType(input) : FILE_TYPE_UNKNOWN;
    // A console keeps Ctrl+C. A pipe or a file is the mapper's.
    if (type != FILE_TYPE_CHAR && type != FILE_TYPE_UNKNOWN) {
        HANDLE thread = CreateThread(NULL, 0, MapperTrace_WatchStdin, NULL, 0, NULL);
        if (thread != NULL) {
            CloseHandle(thread);
        }
    }

    // trace-packets with the mapper's options first. The ones given after
    // `trace` (--pid and --log-file) are passed on.
    char *args[64];
    int n_args = 0;
    args[n_args++] = "trace-packets";
    args[n_args++] = "--trace-cmsg";
    args[n_args++] = "--expect-client";
    args[n_args++] = "official";
    args[n_args++] = "--quiet";
    args[n_args++] = "--log";
    // The window shows where the player is and which way to walk.
    args[n_args++] = "--player-pos";
    for (int idx = 1; idx < argc && n_args < (int)ARRAY_SIZE(args) - 1; ++idx) {
        args[n_args++] = argv[idx];
    }
    args[n_args] = NULL;
    return RtTracePackets_Main(n_args, args);
}

#endif // PLATFORM_WINDOWS
