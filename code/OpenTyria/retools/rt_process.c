#pragma once

// The process access the reverse-engineering tools share: finding a process
// by name, reading and writing its memory, scanning its main module for byte
// patterns and a small debugger that replaces instructions with `int3` to call
// hooks.
//
// The target (Gw.exe) is a 32-bit process. When OpenTyria is built as a 64-bit
// executable, the target runs under WOW64 and its registers are accessed with
// `Wow64GetThreadContext`. When OpenTyria is a 32-bit executable, the regular
// `GetThreadContext` is used.

#include <tlhelp32.h>

#if defined(_WIN64)
typedef WOW64_CONTEXT RtContext32;
# define RT_CONTEXT32_FULL WOW64_CONTEXT_FULL
static BOOL Rt_GetContext32(HANDLE thread, RtContext32 *ctx) { return Wow64GetThreadContext(thread, ctx); }
static BOOL Rt_SetContext32(HANDLE thread, const RtContext32 *ctx) { return Wow64SetThreadContext(thread, ctx); }
#else
typedef CONTEXT RtContext32;
# define RT_CONTEXT32_FULL CONTEXT_FULL
static BOOL Rt_GetContext32(HANDLE thread, RtContext32 *ctx) { return GetThreadContext(thread, ctx); }
static BOOL Rt_SetContext32(HANDLE thread, const RtContext32 *ctx) { return SetThreadContext(thread, ctx); }
#endif

#define RT_TRAP_FLAG 0x100

// Exception codes a 64-bit debugger receives for a WOW64 process.
#ifndef STATUS_WX86_SINGLE_STEP
# define STATUS_WX86_SINGLE_STEP ((DWORD)0x4000001E)
#endif
#ifndef STATUS_WX86_BREAKPOINT
# define STATUS_WX86_BREAKPOINT ((DWORD)0x4000001F)
#endif

static volatile LONG rt_stop_requested;

static BOOL WINAPI Rt_CtrlHandler(DWORD type)
{
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT) {
        rt_stop_requested = 1;
        return TRUE;
    }
    return FALSE;
}

static void Rt_InstallCtrlHandler(void)
{
    rt_stop_requested = 0;
    SetConsoleCtrlHandler(Rt_CtrlHandler, TRUE);
}

static void Rt_PrintWin32Error(const char *what)
{
    DWORD err = GetLastError();
    char msg[512] = {0};
    DWORD len = FormatMessageA(
        FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL, err, 0, msg, sizeof(msg), NULL);
    while (len > 0 && (msg[len - 1] == '\n' || msg[len - 1] == '\r')) {
        msg[--len] = 0;
    }
    fprintf(stderr, "[ERROR] %s: %s (0x%08lX)\n", what, len ? msg : "Unknown error", (unsigned long)err);
}

static float Rt_F32(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static void Rt_WideToUtf8(const WCHAR *src, char *dst, size_t size)
{
    if (WideCharToMultiByte(CP_UTF8, 0, src, -1, dst, (int)size, NULL, NULL) == 0) {
        dst[0] = 0;
    }
}

// -----------------------------------------------------------------------------
// Process

typedef struct RtProcess {
    DWORD     pid;
    HANDLE    handle;
    uint32_t  base;       // Main module base address.
    uint32_t  size;       // Main module image size.
    char      name[MAX_PATH];
} RtProcess;

// Returns the number of processes with the given executable name (case
// insensitive). Up to `max` pids are written into `pids`.
static size_t Rt_FindProcesses(const char *name, DWORD *pids, size_t max)
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        Rt_PrintWin32Error("CreateToolhelp32Snapshot");
        return 0;
    }

    size_t count = 0;
    PROCESSENTRY32W entry;
    entry.dwSize = sizeof(entry);
    for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry)) {
        char exe[MAX_PATH * 3];
        Rt_WideToUtf8(entry.szExeFile, exe, sizeof(exe));
        if (_stricmp(exe, name) == 0) {
            if (count < max)
                pids[count] = entry.th32ProcessID;
            ++count;
        }
    }

    CloseHandle(snapshot);
    return count;
}

static bool Rt_ReadMainModule(RtProcess *proc)
{
    HANDLE snapshot;
    for (;;) {
        snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, proc->pid);
        // The snapshot can fail with ERROR_BAD_LENGTH while the target loads modules.
        if (snapshot != INVALID_HANDLE_VALUE || GetLastError() != ERROR_BAD_LENGTH)
            break;
    }

    if (snapshot == INVALID_HANDLE_VALUE) {
        Rt_PrintWin32Error("CreateToolhelp32Snapshot(modules)");
        return false;
    }

    MODULEENTRY32W entry;
    entry.dwSize = sizeof(entry);
    if (!Module32FirstW(snapshot, &entry)) {
        Rt_PrintWin32Error("Module32First");
        CloseHandle(snapshot);
        return false;
    }

    proc->base = (uint32_t)(uintptr_t)entry.modBaseAddr;
    proc->size = (uint32_t)entry.modBaseSize;
    Rt_WideToUtf8(entry.szModule, proc->name, sizeof(proc->name));
    CharLowerA(proc->name);

    CloseHandle(snapshot);
    return true;
}

static void Rt_CloseProcess(RtProcess *proc)
{
    if (proc->handle) {
        CloseHandle(proc->handle);
        proc->handle = NULL;
    }
}

static bool Rt_OpenProcessById(RtProcess *proc, DWORD pid)
{
    memset(proc, 0, sizeof(*proc));
    proc->pid = pid;
    if ((proc->handle = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid)) == NULL) {
        Rt_PrintWin32Error("OpenProcess");
        return false;
    }

#if defined(_WIN64)
    BOOL wow64 = FALSE;
    if (!IsWow64Process(proc->handle, &wow64) || !wow64) {
        fprintf(stderr, "[ERROR] Process %lu is not a 32-bit process, only 32-bit targets are supported\n", (unsigned long)pid);
        Rt_CloseProcess(proc);
        return false;
    }
#endif

    if (!Rt_ReadMainModule(proc)) {
        Rt_CloseProcess(proc);
        return false;
    }

    return true;
}

// Opens the single process named `name`, or the process `pid` if it isn't 0.
static bool Rt_OpenProcess(RtProcess *proc, const char *name, DWORD pid)
{
    if (pid != 0) {
        return Rt_OpenProcessById(proc, pid);
    }

    DWORD pids[16];
    size_t count = Rt_FindProcesses(name, pids, ARRAY_SIZE(pids));
    if (count == 0) {
        fprintf(stderr, "[ERROR] No process named '%s' was found\n", name);
        return false;
    }

    if (count > 1) {
        fprintf(stderr, "[ERROR] %zu processes are named '%s', select one with --pid:\n", count, name);
        for (size_t idx = 0; idx < count && idx < ARRAY_SIZE(pids); ++idx) {
            fprintf(stderr, "    %lu\n", (unsigned long)pids[idx]);
        }
        return false;
    }

    return Rt_OpenProcessById(proc, pids[0]);
}

static bool Rt_Read(RtProcess *proc, uint32_t addr, void *dst, size_t size)
{
    SIZE_T read = 0;
    if (!ReadProcessMemory(proc->handle, (LPCVOID)(uintptr_t)addr, dst, size, &read) || read != size) {
        fprintf(stderr, "[ERROR] Failed to read %zu bytes at 0x%08" PRIX32 " (err: %lu)\n",
            size, addr, (unsigned long)GetLastError());
        return false;
    }
    return true;
}

#define RT_READ(proc, addr, dst) Rt_Read((proc), (addr), (dst), sizeof(*(dst)))

static bool Rt_Write(RtProcess *proc, uint32_t addr, const void *src, size_t size)
{
    LPVOID ptr = (LPVOID)(uintptr_t)addr;
    DWORD old_protect;
    BOOL protected = VirtualProtectEx(proc->handle, ptr, size, PAGE_EXECUTE_READWRITE, &old_protect);

    SIZE_T written = 0;
    BOOL ok = WriteProcessMemory(proc->handle, ptr, src, size, &written);
    if (!ok || written != size) {
        Rt_PrintWin32Error("WriteProcessMemory");
    }

    if (protected) {
        DWORD ignored;
        VirtualProtectEx(proc->handle, ptr, size, old_protect, &ignored);
    }

    FlushInstructionCache(proc->handle, NULL, 0);
    return ok && written == size;
}

// -----------------------------------------------------------------------------
// Scanner

typedef struct RtScanner {
    uint32_t  base;
    uint8_t  *buffer;
    size_t    size;
} RtScanner;

static bool Rt_ScannerInit(RtScanner *scanner, RtProcess *proc)
{
    scanner->base = proc->base;
    scanner->size = proc->size;
    if ((scanner->buffer = calloc(1, scanner->size)) == NULL) {
        fprintf(stderr, "[ERROR] Out of memory\n");
        return false;
    }

    // Read page by page, so a single unreadable page doesn't fail the scan.
    const size_t page = 0x1000;
    for (size_t offset = 0; offset < scanner->size; offset += page) {
        size_t chunk = (scanner->size - offset < page) ? (scanner->size - offset) : page;
        SIZE_T read;
        ReadProcessMemory(proc->handle, (LPCVOID)(uintptr_t)(scanner->base + offset),
            scanner->buffer + offset, chunk, &read);
    }

    return true;
}

static void Rt_ScannerFree(RtScanner *scanner)
{
    free(scanner->buffer);
    scanner->buffer = NULL;
}

static bool Rt_ScannerFindBytes(RtScanner *scanner, const uint8_t *pattern, size_t len, int32_t offset, uint32_t *result)
{
    if (len == 0 || scanner->size < len)
        return false;

    for (size_t idx = 0; idx <= scanner->size - len; ++idx) {
        if (scanner->buffer[idx] == pattern[0] && memcmp(scanner->buffer + idx, pattern, len) == 0) {
            *result = (uint32_t)(scanner->base + idx + offset);
            return true;
        }
    }

    return false;
}

static bool Rt_ScannerFindImpl(RtScanner *scanner, const char *pattern, size_t len, int32_t offset, uint32_t *result, const char *expr)
{
    if (!Rt_ScannerFindBytes(scanner, (const uint8_t *)pattern, len, offset, result)) {
        fprintf(stderr, "[ERROR] Couldn't find the pattern %s\n", expr);
        return false;
    }
    return true;
}

// `pattern` must be a string literal, for instance "\x50\x6A\x0F".
#define Rt_ScannerFind(scanner, pattern, offset, result) \
    Rt_ScannerFindImpl((scanner), (pattern), sizeof(pattern) - 1, (offset), (result), #pattern)

// -----------------------------------------------------------------------------
// Debugger

typedef enum RtCallConv {
    RtCallConv_Stdcall,
    RtCallConv_Fastcall,
    RtCallConv_Thiscall,
    RtCallConv_Rawcall,
} RtCallConv;

#define RT_MAX_HOOK_ARGS 16

typedef struct RtHookCall {
    RtProcess   *proc;
    RtContext32 *ctx;
    DWORD        thread_id;
    // Arguments of the hooked function, read according to the calling
    // convention. Every argument is 32 bits wide, `Rt_F32` converts floats.
    uint32_t     args[RT_MAX_HOOK_ARGS];
    size_t       argc;
} RtHookCall;

typedef void (*RtHookFn)(void *user, RtHookCall *call);

typedef struct RtBreakpoint {
    uint32_t    addr;
    uint8_t     original;
    bool        enabled;
    RtCallConv  conv;
    size_t      argc;
    RtHookFn    fn;
    void       *user;
} RtBreakpoint;

typedef struct RtPendingStep {
    DWORD    thread_id;
    uint32_t addr;
} RtPendingStep;

typedef struct RtDebugger {
    RtProcess     *proc;
    bool           attached;
    bool           exiting;
    bool           process_exited;
    bool           seen_attach_breakpoint;
    RtBreakpoint  *breakpoints;    // stb_ds array
    RtPendingStep *pending_steps;  // stb_ds array, one per thread at most
} RtDebugger;

static bool Rt_BreakpointEnable(RtDebugger *dbg, RtBreakpoint *bp)
{
    const uint8_t int3 = 0xCC;
    bp->enabled = true;
    return Rt_Write(dbg->proc, bp->addr, &int3, 1);
}

static bool Rt_BreakpointDisable(RtDebugger *dbg, RtBreakpoint *bp)
{
    bp->enabled = false;
    return Rt_Write(dbg->proc, bp->addr, &bp->original, 1);
}

static RtBreakpoint *Rt_DebuggerFindBreakpoint(RtDebugger *dbg, uintptr_t addr)
{
    for (size_t idx = 0; idx < (size_t)arrlen(dbg->breakpoints); ++idx) {
        if (dbg->breakpoints[idx].addr == addr)
            return &dbg->breakpoints[idx];
    }
    return NULL;
}

static bool Rt_DebuggerAttach(RtDebugger *dbg, RtProcess *proc)
{
    memset(dbg, 0, sizeof(*dbg));
    dbg->proc = proc;

    if (!DebugActiveProcess(proc->pid)) {
        Rt_PrintWin32Error("DebugActiveProcess");
        return false;
    }

    DebugSetProcessKillOnExit(FALSE);
    dbg->attached = true;
    return true;
}

static bool Rt_DebuggerAddHook(RtDebugger *dbg, uint32_t addr, RtCallConv conv, size_t argc, RtHookFn fn, void *user)
{
    assert(argc <= RT_MAX_HOOK_ARGS);

    RtBreakpoint *existing = Rt_DebuggerFindBreakpoint(dbg, addr);
    if (existing != NULL) {
        Rt_BreakpointDisable(dbg, existing);
        arrdel(dbg->breakpoints, existing - dbg->breakpoints);
    }

    RtBreakpoint bp = {0};
    bp.addr = addr;
    bp.conv = conv;
    bp.argc = argc;
    bp.fn = fn;
    bp.user = user;
    if (!RT_READ(dbg->proc, addr, &bp.original)) {
        return false;
    }

    arrput(dbg->breakpoints, bp);
    return Rt_BreakpointEnable(dbg, &arrlast(dbg->breakpoints));
}

static HANDLE Rt_OpenThread(DWORD thread_id)
{
    HANDLE thread = OpenThread(
        THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME | THREAD_QUERY_INFORMATION,
        FALSE, thread_id);
    if (thread == NULL) {
        Rt_PrintWin32Error("OpenThread");
    }
    return thread;
}

static DWORD Rt_DebuggerOnSingleStep(RtDebugger *dbg, DWORD thread_id)
{
    // The single step is done on the instruction that the `int3` replaced.
    // The breakpoint may have been removed in the mean time, in which case it
    // stays disabled.
    for (size_t idx = 0; idx < (size_t)arrlen(dbg->pending_steps); ++idx) {
        if (dbg->pending_steps[idx].thread_id != thread_id)
            continue;

        uint32_t addr = dbg->pending_steps[idx].addr;
        arrdelswap(dbg->pending_steps, idx);

        RtBreakpoint *bp = Rt_DebuggerFindBreakpoint(dbg, addr);
        if (bp != NULL && !dbg->exiting) {
            Rt_BreakpointEnable(dbg, bp);
        }
        return DBG_CONTINUE;
    }

    return DBG_EXCEPTION_NOT_HANDLED;
}

static DWORD Rt_DebuggerOnBreakpoint(RtDebugger *dbg, DWORD thread_id, uintptr_t addr)
{
    RtBreakpoint *bp = Rt_DebuggerFindBreakpoint(dbg, addr);
    if (bp == NULL) {
        // The first breakpoint is the one raised by `DebugActiveProcess`.
        if (!dbg->seen_attach_breakpoint) {
            dbg->seen_attach_breakpoint = true;
            return DBG_CONTINUE;
        }
        return DBG_EXCEPTION_NOT_HANDLED;
    }

    Rt_BreakpointDisable(dbg, bp);

    // When single stepping, we don't know whether the next instruction jumps
    // elsewhere, so the breakpoint address is saved to re-enable it after the
    // single step. A thread can't hit two breakpoints before the single step.
    bool found = false;
    for (size_t idx = 0; idx < (size_t)arrlen(dbg->pending_steps); ++idx) {
        if (dbg->pending_steps[idx].thread_id == thread_id) {
            fprintf(stderr, "[WARN] Thread %lu already had a breakpoint to restore\n", (unsigned long)thread_id);
            dbg->pending_steps[idx].addr = bp->addr;
            found = true;
        }
    }
    if (!found) {
        RtPendingStep step = { thread_id, bp->addr };
        arrput(dbg->pending_steps, step);
    }

    HANDLE thread = Rt_OpenThread(thread_id);
    if (thread == NULL) {
        return DBG_CONTINUE;
    }

    RtContext32 ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.ContextFlags = RT_CONTEXT32_FULL;
    if (!Rt_GetContext32(thread, &ctx)) {
        Rt_PrintWin32Error("GetThreadContext");
        CloseHandle(thread);
        return DBG_CONTINUE;
    }

    RtHookCall call = {0};
    call.proc = dbg->proc;
    call.ctx = &ctx;
    call.thread_id = thread_id;

    bool args_ok = true;
    if (bp->conv != RtCallConv_Rawcall) {
        size_t argc = bp->argc;
        if (argc >= 1 && (bp->conv == RtCallConv_Fastcall || bp->conv == RtCallConv_Thiscall))
            call.args[call.argc++] = ctx.Ecx;
        if (argc >= 2 && bp->conv == RtCallConv_Fastcall)
            call.args[call.argc++] = ctx.Edx;

        size_t stack_args = argc - call.argc;
        if (stack_args != 0) {
            args_ok = Rt_Read(dbg->proc, ctx.Esp + 4, &call.args[call.argc], stack_args * sizeof(uint32_t));
            call.argc += stack_args;
        }
    }

    if (args_ok) {
        bp->fn(bp->user, &call);
    }

    // Execute the original instruction in single step, to re-enable the
    // breakpoint after it.
    ctx.Eip -= 1;
    if (!dbg->exiting)
        ctx.EFlags |= RT_TRAP_FLAG;
    if (!Rt_SetContext32(thread, &ctx)) {
        Rt_PrintWin32Error("SetThreadContext");
    }

    CloseHandle(thread);
    return DBG_CONTINUE;
}

static DWORD Rt_DebuggerOnException(RtDebugger *dbg, const DEBUG_EVENT *evt)
{
    const EXCEPTION_DEBUG_INFO *info = &evt->u.Exception;
    if (info->dwFirstChance != 1)
        return DBG_EXCEPTION_NOT_HANDLED;

    DWORD code = info->ExceptionRecord.ExceptionCode;
    uintptr_t addr = (uintptr_t)info->ExceptionRecord.ExceptionAddress;

    if (code == EXCEPTION_SINGLE_STEP || code == STATUS_WX86_SINGLE_STEP)
        return Rt_DebuggerOnSingleStep(dbg, evt->dwThreadId);
    if (code == EXCEPTION_BREAKPOINT || code == STATUS_WX86_BREAKPOINT)
        return Rt_DebuggerOnBreakpoint(dbg, evt->dwThreadId, addr);
    return DBG_EXCEPTION_NOT_HANDLED;
}

// Process every pending debug event, waiting up to `timeout_ms` for each.
static void Rt_DebuggerPoll(RtDebugger *dbg, DWORD timeout_ms)
{
    DEBUG_EVENT evt;
    while (WaitForDebugEvent(&evt, timeout_ms)) {
        DWORD status = DBG_CONTINUE;

        if (evt.dwProcessId != dbg->proc->pid) {
            status = DBG_EXCEPTION_NOT_HANDLED;
        } else {
            switch (evt.dwDebugEventCode) {
            case CREATE_PROCESS_DEBUG_EVENT:
                if (evt.u.CreateProcessInfo.hFile)
                    CloseHandle(evt.u.CreateProcessInfo.hFile);
                break;
            case LOAD_DLL_DEBUG_EVENT:
                if (evt.u.LoadDll.hFile)
                    CloseHandle(evt.u.LoadDll.hFile);
                break;
            case EXIT_PROCESS_DEBUG_EVENT:
                // The process is gone, the breakpoints can't be restored.
                arrfree(dbg->breakpoints);
                arrfree(dbg->pending_steps);
                dbg->process_exited = true;
                printf("Process %lu exited\n", (unsigned long)dbg->proc->pid);
                break;
            case EXCEPTION_DEBUG_EVENT:
                status = Rt_DebuggerOnException(dbg, &evt);
                break;
            default:
                break;
            }
        }

        ContinueDebugEvent(evt.dwProcessId, evt.dwThreadId, status);
        if (dbg->process_exited)
            break;
    }

    fflush(stdout);
}

static void Rt_DebuggerDetach(RtDebugger *dbg)
{
    if (!dbg->attached)
        return;

    dbg->exiting = true;

    if (!dbg->process_exited) {
        HANDLE threads[1024];
        size_t thread_count = 0;

        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snapshot != INVALID_HANDLE_VALUE) {
            THREADENTRY32 entry;
            entry.dwSize = sizeof(entry);
            for (BOOL ok = Thread32First(snapshot, &entry); ok; ok = Thread32Next(snapshot, &entry)) {
                if (entry.th32OwnerProcessID != dbg->proc->pid || thread_count == ARRAY_SIZE(threads))
                    continue;
                HANDLE thread = Rt_OpenThread(entry.th32ThreadID);
                if (thread != NULL) {
                    SuspendThread(thread);
                    threads[thread_count++] = thread;
                }
            }
            CloseHandle(snapshot);
        }

        for (size_t idx = 0; idx < (size_t)arrlen(dbg->breakpoints); ++idx) {
            Rt_BreakpointDisable(dbg, &dbg->breakpoints[idx]);
        }

        for (size_t idx = 0; idx < thread_count; ++idx) {
            RtContext32 ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.ContextFlags = RT_CONTEXT32_FULL;
            if (Rt_GetContext32(threads[idx], &ctx)) {
                ctx.EFlags &= ~RT_TRAP_FLAG;
                Rt_SetContext32(threads[idx], &ctx);
            }
            ResumeThread(threads[idx]);
            CloseHandle(threads[idx]);
        }

        // Process the remaining debug events before detaching, otherwise the
        // target might crash on a breakpoint we no longer handle.
        Rt_DebuggerPoll(dbg, 50);
        DebugActiveProcessStop(dbg->proc->pid);
    }

    arrfree(dbg->breakpoints);
    arrfree(dbg->pending_steps);
    dbg->attached = false;
}

// -----------------------------------------------------------------------------
// Command line helpers shared by the tools.

typedef struct RtProcArgs {
    const char *proc_name;
    DWORD       pid;
} RtProcArgs;

// Parses `--proc NAME` and `--pid PID`. Returns 1 if the argument at `*idx` was
// consumed, 0 if it isn't one of them, -1 on error.
static int Rt_ParseProcArg(RtProcArgs *args, int argc, char **argv, int *idx)
{
    const char *arg = argv[*idx];
    if (strcmp(arg, "--proc") == 0 || strcmp(arg, "--pid") == 0) {
        if (*idx + 1 >= argc) {
            fprintf(stderr, "[ERROR] '%s' requires a value\n", arg);
            return -1;
        }
        const char *value = argv[++(*idx)];
        if (arg[2] == 'p' && arg[3] == 'r') {
            args->proc_name = value;
        } else {
            args->pid = (DWORD)strtoul(value, NULL, 0);
        }
        return 1;
    }
    return 0;
}

// Parses the arguments of a tool that takes only `--proc`/`--pid`.
static bool Rt_ParseOnlyProcArgs(RtProcArgs *args, int argc, char **argv, const char *usage)
{
    for (int idx = 1; idx < argc; ++idx) {
        int ret = Rt_ParseProcArg(args, argc, argv, &idx);
        if (ret < 0)
            return false;
        if (ret == 0) {
            if (strcmp(argv[idx], "-h") != 0 && strcmp(argv[idx], "--help") != 0)
                fprintf(stderr, "[ERROR] Unknown argument '%s'\n", argv[idx]);
            fprintf(stderr, "usage: OpenTyria %s %s\n", argv[0], usage);
            return false;
        }
    }
    return true;
}
