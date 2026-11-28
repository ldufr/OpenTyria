#pragma once

// Finds the official client and runs the tracer on it.
//
// The tracer is `Mapper.exe trace` (see MapperTrace.c): trace-packets with the
// options the mapper needs. On Windows it's the mapper itself. On Linux it's
// the 32-bit Windows build run with the Wine of the Proton the game runs with
// in the game's prefix. The tracer stops cleanly when its standard input closes
// so the client keeps running. It's only killed when it doesn't stop in time.

typedef struct MapperChild {
    bool     running;
#if PLATFORM_WINDOWS
    HANDLE   process;
    HANDLE   stdin_write;
    HANDLE   stdout_read;
#else
    pid_t    pid;
    int      stdin_fd;
    int      stdout_fd;
#endif
    // What the tracer printed after the last line break.
    char    *partial;
    int      exit_code;
} MapperChild;

// The trace file: `traces/mapper-<time>.jsonl` in the app data folder.
static int MapperTracer_TracePath(char *result, size_t size)
{
    return MsgTrace_DefaultPath(result, size, "mapper");
}

// Splits what the tracer printed into lines.
static void MapperTracer_OnOutput(MapperChild *child, const char *data, size_t len, void (*on_line)(const char *, void *), void *param)
{
    for (size_t idx = 0; idx < len; ++idx) {
        char ch = data[idx];
        if (ch == '\n' || ch == '\r') {
            if (stbds_arrlenu(child->partial) != 0) {
                stbds_arrput(child->partial, 0);
                on_line(child->partial, param);
                stbds_arrsetlen(child->partial, 0);
            }
        } else {
            stbds_arrput(child->partial, ch);
        }
    }
}

#if PLATFORM_WINDOWS

static bool MapperTracer_FindClient(uint32_t *pid, char *problem, size_t size)
{
    (void)problem;
    (void)size;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return false;
    }
    bool found = false;
    PROCESSENTRY32 entry;
    entry.dwSize = sizeof(entry);
    for (BOOL ok = Process32First(snapshot, &entry); ok && !found; ok = Process32Next(snapshot, &entry)) {
        if (_stricmp(entry.szExeFile, "Gw.exe") == 0) {
            *pid = entry.th32ProcessID;
            found = true;
        }
    }
    CloseHandle(snapshot);
    return found;
}

static int MapperTracer_Start(MapperChild *child, uint32_t pid, char *trace_path, size_t trace_size, char *error, size_t error_size)
{
    memset(child, 0, sizeof(*child));
    if (MapperTracer_TracePath(trace_path, trace_size) != 0) {
        stbsp_snprintf(error, (int)error_size, "Couldn't create the traces folder");
        return ERR_UNSUCCESSFUL;
    }
    char self[MAX_PATH];
    DWORD len = GetModuleFileNameA(NULL, self, sizeof(self));
    if (len == 0 || len == sizeof(self)) {
        stbsp_snprintf(error, (int)error_size, "Couldn't find Mapper.exe");
        return ERR_UNSUCCESSFUL;
    }

    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE stdin_read, stdin_write, stdout_read, stdout_write;
    if (!CreatePipe(&stdin_read, &stdin_write, &sa, 0)) {
        stbsp_snprintf(error, (int)error_size, "Couldn't create a pipe (error %lu)", (unsigned long)GetLastError());
        return ERR_UNSUCCESSFUL;
    }
    if (!CreatePipe(&stdout_read, &stdout_write, &sa, 0)) {
        CloseHandle(stdin_read);
        CloseHandle(stdin_write);
        stbsp_snprintf(error, (int)error_size, "Couldn't create a pipe (error %lu)", (unsigned long)GetLastError());
        return ERR_UNSUCCESSFUL;
    }
    // Only the tracer's ends are inherited.
    SetHandleInformation(stdin_write, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stdout_read, HANDLE_FLAG_INHERIT, 0);

    char cmdline[3000];
    stbsp_snprintf(cmdline, sizeof(cmdline), "\"%s\" trace --pid %u --log-file \"%s\"", self, (unsigned)pid, trace_path);

    STARTUPINFOA si = {0};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = stdin_read;
    si.hStdOutput = stdout_write;
    si.hStdError = stdout_write;
    PROCESS_INFORMATION pi;
    BOOL ok = CreateProcessA(self, cmdline, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    DWORD err = GetLastError();
    CloseHandle(stdin_read);
    CloseHandle(stdout_write);
    if (!ok) {
        CloseHandle(stdin_write);
        CloseHandle(stdout_read);
        stbsp_snprintf(error, (int)error_size, "Couldn't start the tracer (error %lu)", (unsigned long)err);
        return ERR_UNSUCCESSFUL;
    }
    CloseHandle(pi.hThread);
    child->process = pi.hProcess;
    child->stdin_write = stdin_write;
    child->stdout_read = stdout_read;
    child->running = true;
    return 0;
}

static void MapperTracer_Drain(MapperChild *child, void (*on_line)(const char *, void *), void *param)
{
    char buffer[4096];
    DWORD available, read;
    while (PeekNamedPipe(child->stdout_read, NULL, 0, NULL, &available, NULL) && available != 0) {
        if (!ReadFile(child->stdout_read, buffer, min_u32(available, sizeof(buffer)), &read, NULL) || read == 0) {
            break;
        }
        MapperTracer_OnOutput(child, buffer, read, on_line, param);
    }
}

static void MapperTracer_Close(MapperChild *child)
{
    if (child->stdin_write != NULL) {
        CloseHandle(child->stdin_write);
    }
    CloseHandle(child->stdout_read);
    CloseHandle(child->process);
    stbds_arrfree(child->partial);
    child->stdin_write = NULL;
    child->running = false;
}

// Reads what the tracer printed. Returns false once it exited.
static bool MapperTracer_Poll(MapperChild *child, void (*on_line)(const char *, void *), void *param, int *exit_code)
{
    if (!child->running) {
        *exit_code = child->exit_code;
        return false;
    }
    MapperTracer_Drain(child, on_line, param);
    if (WaitForSingleObject(child->process, 0) != WAIT_OBJECT_0) {
        return true;
    }
    MapperTracer_Drain(child, on_line, param);
    DWORD code = 1;
    GetExitCodeProcess(child->process, &code);
    child->exit_code = (int)code;
    *exit_code = child->exit_code;
    MapperTracer_Close(child);
    return false;
}

static void MapperTracer_Stop(MapperChild *child, uint32_t timeout_ms)
{
    if (!child->running) {
        return;
    }
    // The tracer detaches once its standard input closes.
    CloseHandle(child->stdin_write);
    child->stdin_write = NULL;
    if (WaitForSingleObject(child->process, timeout_ms) != WAIT_OBJECT_0) {
        TerminateProcess(child->process, 1);
        WaitForSingleObject(child->process, 2000);
    }
    MapperTracer_Close(child);
}

static void MapperTracer_OpenFolder(const char *dir)
{
    ShellExecuteA(NULL, "open", dir, NULL, NULL, SW_SHOWNORMAL);
}

#else // PLATFORM_WINDOWS

// Reads a whole file of /proc. Returns its size.
static size_t MapperTracer_ReadProc(const char *path, char *buffer, size_t size)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return 0;
    }
    size_t total = 0;
    ssize_t count;
    while (total + 1 < size && (count = read(fd, buffer + total, size - 1 - total)) > 0) {
        total += (size_t)count;
    }
    close(fd);
    buffer[total] = 0;
    return total;
}

// The value of `name` in a /proc/<pid>/environ or NULL.
static const char* MapperTracer_EnvValue(const char *environ_data, size_t len, const char *name)
{
    size_t name_len = strlen(name);
    for (size_t idx = 0; idx < len; idx += strlen(environ_data + idx) + 1) {
        const char *entry = environ_data + idx;
        if (strncmp(entry, name, name_len) == 0 && entry[name_len] == '=') {
            return entry + name_len + 1;
        }
    }
    return NULL;
}

static bool MapperTracer_IsExecutable(const char *path)
{
    return access(path, X_OK) == 0;
}

static bool MapperTracer_IsDir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool MapperTracer_Exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

// Whether argv[0] of a process is Gw.exe. Wine shows the Windows path of the
// program there.
static bool MapperTracer_IsClient(const char *argv0)
{
    const char *base = argv0;
    for (const char *ch = argv0; *ch != 0; ++ch) {
        if (*ch == '\\' || *ch == '/') {
            base = ch + 1;
        }
    }
    return strcasecmp(base, "Gw.exe") == 0;
}

typedef struct MapperClientInfo {
    uint32_t pid;
    char     wine[1024];
    char     prefix[1024];
    bool     wow64;
} MapperClientInfo;

// The Proton folder of a `python3 <proton dir>/proton waitforexitandrun ...`
// process or false.
static bool MapperTracer_FindProton(char *result, size_t size)
{
    DIR *proc = opendir("/proc");
    if (proc == NULL) {
        return false;
    }
    bool found = false;
    struct dirent *entry;
    static char cmdline[8192];
    while (!found && (entry = readdir(proc)) != NULL) {
        if (entry->d_name[0] < '0' || entry->d_name[0] > '9') {
            continue;
        }
        char path[64];
        stbsp_snprintf(path, sizeof(path), "/proc/%s/cmdline", entry->d_name);
        size_t len = MapperTracer_ReadProc(path, cmdline, sizeof(cmdline));
        const char *args[3] = {0};
        size_t n_args = 0;
        for (size_t idx = 0; idx < len && n_args < 3; idx += strlen(cmdline + idx) + 1) {
            args[n_args++] = cmdline + idx;
        }
        if (n_args == 3 && strcmp(args[2], "waitforexitandrun") == 0) {
            size_t arg_len = strlen(args[1]);
            if (arg_len > 7 && strcmp(args[1] + arg_len - 7, "/proton") == 0) {
                stbsp_snprintf(result, (int)size, "%.*s", (int)(arg_len - 7), args[1]);
                found = true;
            }
        }
    }
    closedir(proc);
    return found;
}

static bool MapperTracer_FindClientInfo(MapperClientInfo *info)
{
    memset(info, 0, sizeof(*info));
    DIR *proc = opendir("/proc");
    if (proc == NULL) {
        return false;
    }
    bool found = false;
    struct dirent *entry;
    static char data[64 * 1024];
    while (!found && (entry = readdir(proc)) != NULL) {
        if (entry->d_name[0] < '0' || entry->d_name[0] > '9') {
            continue;
        }
        char path[64];
        stbsp_snprintf(path, sizeof(path), "/proc/%s/cmdline", entry->d_name);
        if (MapperTracer_ReadProc(path, data, sizeof(data)) == 0 || !MapperTracer_IsClient(data)) {
            continue;
        }
        found = true;
        info->pid = (uint32_t)strtoul(entry->d_name, NULL, 10);

        // The Wine that runs the client: wine next to its preloader.
        char exe[1024];
        stbsp_snprintf(path, sizeof(path), "/proc/%s/exe", entry->d_name);
        ssize_t exe_len = readlink(path, exe, sizeof(exe) - 1);
        if (exe_len > 0) {
            exe[exe_len] = 0;
            char *slash = strrchr(exe, '/');
            if (slash != NULL) {
                *slash = 0;
                stbsp_snprintf(info->wine, sizeof(info->wine), "%s/wine", exe);
                if (!MapperTracer_IsExecutable(info->wine)) {
                    info->wine[0] = 0;
                }
            }
        }

        stbsp_snprintf(path, sizeof(path), "/proc/%s/environ", entry->d_name);
        size_t len = MapperTracer_ReadProc(path, data, sizeof(data));
        const char *prefix = MapperTracer_EnvValue(data, len, "WINEPREFIX");
        const char *compat = MapperTracer_EnvValue(data, len, "STEAM_COMPAT_DATA_PATH");
        const char *wow64 = MapperTracer_EnvValue(data, len, "PROTON_USE_WOW64");
        if (prefix != NULL) {
            stbsp_snprintf(info->prefix, sizeof(info->prefix), "%s", prefix);
        } else if (compat != NULL) {
            stbsp_snprintf(info->prefix, sizeof(info->prefix), "%s/pfx", compat);
        }
        info->wow64 = wow64 != NULL && strcmp(wow64, "1") == 0;
    }
    closedir(proc);
    if (!found) {
        return false;
    }

    const char *home = getenv("HOME");
    if (info->wine[0] == 0) {
        char proton[1024];
        if (MapperTracer_FindProton(proton, sizeof(proton))) {
            stbsp_snprintf(info->wine, sizeof(info->wine), "%s/files/bin/wine", proton);
        } else if (home != NULL) {
            stbsp_snprintf(info->wine, sizeof(info->wine), "%s/.local/share/Steam/steamapps/common/Proton - Experimental/files/bin/wine", home);
        }
    }
    if (info->prefix[0] == 0 && home != NULL) {
        const char *roots[] = { "/.local/share/Steam", "/.steam/steam" };
        for (size_t idx = 0; idx < ARRAY_SIZE(roots) && info->prefix[0] == 0; ++idx) {
            char dir[1024];
            stbsp_snprintf(dir, sizeof(dir), "%s%s/steamapps/compatdata/29720/pfx", home, roots[idx]);
            if (MapperTracer_IsDir(dir)) {
                stbsp_snprintf(info->prefix, sizeof(info->prefix), "%s", dir);
            }
        }
    }
    return true;
}

static bool MapperTracer_FindClient(uint32_t *pid, char *problem, size_t size)
{
    MapperClientInfo info;
    if (!MapperTracer_FindClientInfo(&info)) {
        return false;
    }
    *pid = info.pid;
    if (info.wow64) {
        stbsp_snprintf(problem, (int)size,
            "The client runs with PROTON_USE_WOW64=1 and exits when a debugger attaches. "
            "Remove it from the Steam launch options and restart the game.");
    } else if (info.wine[0] == 0 || !MapperTracer_IsExecutable(info.wine)) {
        stbsp_snprintf(problem, (int)size, "Couldn't find the Wine of the Proton the game runs with");
    } else if (info.prefix[0] == 0) {
        stbsp_snprintf(problem, (int)size, "Couldn't find the game's Proton prefix (Steam app 29720)");
    }
    return true;
}

// The 32-bit Windows mapper that runs inside the game's prefix: $MAPPER_TRACER,
// Mapper.exe next to this program, then the one `make mapper` builds.
static bool MapperTracer_FindTracerExe(char *result, size_t size)
{
    const char *env = getenv("MAPPER_TRACER");
    if (env != NULL && env[0] != 0) {
        stbsp_snprintf(result, (int)size, "%s", env);
        return MapperTracer_Exists(result);
    }
    char self[1024];
    ssize_t len = readlink("/proc/self/exe", self, sizeof(self) - 1);
    if (len <= 0) {
        return false;
    }
    self[len] = 0;
    char *slash = strrchr(self, '/');
    if (slash == NULL) {
        return false;
    }
    *slash = 0;
    stbsp_snprintf(result, (int)size, "%s/Mapper.exe", self);
    if (MapperTracer_Exists(result)) {
        return true;
    }
    // build/linux/<config>/Mapper -> build/windows-x86/<config>/Mapper.exe
    const char *config = strrchr(self, '/');
    const char *configs[] = { config != NULL ? config + 1 : "debug", "release", "debug" };
    for (size_t idx = 0; idx < ARRAY_SIZE(configs); ++idx) {
        stbsp_snprintf(result, (int)size, "%s/../../windows-x86/%s/Mapper.exe", self, configs[idx]);
        if (MapperTracer_Exists(result)) {
            return true;
        }
    }
    return false;
}

// Where the tracer writes the trace as Wine sees it. Z: is the root of the
// Linux file system in a Proton prefix so the trace goes to the app data
// folder. A prefix without Z: gets it in its own app data folder.
static int MapperTracer_WinePath(const char *prefix, char *linux_path, size_t linux_size, char *wine_path, size_t wine_size)
{
    char z_drive[1100];
    stbsp_snprintf(z_drive, sizeof(z_drive), "%s/dosdevices/z:", prefix);
    if (MapperTracer_Exists(z_drive)) {
        if (MapperTracer_TracePath(linux_path, linux_size) != 0) {
            return ERR_UNSUCCESSFUL;
        }
        stbsp_snprintf(wine_path, (int)wine_size, "Z:%s", linux_path);
        for (char *ch = wine_path; *ch != 0; ++ch) {
            if (*ch == '/') {
                *ch = '\\';
            }
        }
        return 0;
    }

    char dir[1100];
    stbsp_snprintf(dir, sizeof(dir), "%s/drive_c/users/steamuser/AppData/Local/OpenTyria/traces", prefix);
    if (sys_create_dir(dir) != 0) {
        return ERR_UNSUCCESSFUL;
    }
    UtcTime now;
    sys_get_utc_time(&now);
    char name[64];
    stbsp_snprintf(name, sizeof(name), "mapper-%04d%02d%02d-%02d%02d%02d.jsonl",
        now.year, now.month, now.day, now.hour, now.minute, now.second);
    stbsp_snprintf(linux_path, (int)linux_size, "%s/%s", dir, name);
    stbsp_snprintf(wine_path, (int)wine_size, "C:\\users\\steamuser\\AppData\\Local\\OpenTyria\\traces\\%s", name);
    return 0;
}

extern char **environ;

static int MapperTracer_Pipe(int fds[2])
{
    if (pipe(fds) != 0) {
        return -1;
    }
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    return 0;
}

static int MapperTracer_Start(MapperChild *child, uint32_t pid, char *trace_path, size_t trace_size, char *error, size_t error_size)
{
    (void)pid;
    memset(child, 0, sizeof(*child));
    child->stdin_fd = -1;
    child->stdout_fd = -1;

    MapperClientInfo info;
    if (!MapperTracer_FindClientInfo(&info)) {
        stbsp_snprintf(error, (int)error_size, "Gw.exe isn't running anymore");
        return ERR_UNSUCCESSFUL;
    }
    char tracer[1024];
    if (!MapperTracer_FindTracerExe(tracer, sizeof(tracer))) {
        stbsp_snprintf(error, (int)error_size,
            "Mapper.exe (the 32-bit Windows build that attaches to the client) wasn't found. "
            "Build it with `make mapper` or put it next to this program.");
        return ERR_UNSUCCESSFUL;
    }
    char wine_path[1100];
    if (MapperTracer_WinePath(info.prefix, trace_path, trace_size, wine_path, sizeof(wine_path)) != 0) {
        stbsp_snprintf(error, (int)error_size, "Couldn't create the traces folder");
        return ERR_UNSUCCESSFUL;
    }

    // Everything the child needs is prepared here: only async-signal-safe
    // calls may follow fork in a program with threads.
    char **envp = NULL;
    char prefix_var[1100], debug_var[] = "WINEDEBUG=-all";
    stbsp_snprintf(prefix_var, sizeof(prefix_var), "WINEPREFIX=%s", info.prefix);
    for (char **env = environ; *env != NULL; ++env) {
        if (strncmp(*env, "WINEPREFIX=", 11) != 0 && strncmp(*env, "WINEDEBUG=", 10) != 0) {
            stbds_arrput(envp, *env);
        }
    }
    stbds_arrput(envp, prefix_var);
    stbds_arrput(envp, debug_var);
    stbds_arrput(envp, NULL);
    char *args[] = { info.wine, tracer, "trace", "--log-file", wine_path, NULL };

    int in_pipe[2], out_pipe[2];
    if (MapperTracer_Pipe(in_pipe) != 0) {
        stbds_arrfree(envp);
        stbsp_snprintf(error, (int)error_size, "Couldn't create a pipe (errno %d)", errno);
        return ERR_UNSUCCESSFUL;
    }
    if (MapperTracer_Pipe(out_pipe) != 0) {
        close(in_pipe[0]);
        close(in_pipe[1]);
        stbds_arrfree(envp);
        stbsp_snprintf(error, (int)error_size, "Couldn't create a pipe (errno %d)", errno);
        return ERR_UNSUCCESSFUL;
    }

    pid_t child_pid = fork();
    if (child_pid == 0) {
        dup2(in_pipe[0], 0);
        dup2(out_pipe[1], 1);
        dup2(out_pipe[1], 2);
        execve(info.wine, args, envp);
        static const char msg[] = "[ERROR] Couldn't run Wine\n";
        ssize_t ignored = write(1, msg, sizeof(msg) - 1);
        (void)ignored;
        _exit(127);
    }
    int fork_errno = errno;
    stbds_arrfree(envp);
    close(in_pipe[0]);
    close(out_pipe[1]);
    if (child_pid < 0) {
        close(in_pipe[1]);
        close(out_pipe[0]);
        stbsp_snprintf(error, (int)error_size, "Couldn't start the tracer (errno %d)", fork_errno);
        return ERR_UNSUCCESSFUL;
    }
    fcntl(out_pipe[0], F_SETFL, fcntl(out_pipe[0], F_GETFL) | O_NONBLOCK);
    child->pid = child_pid;
    child->stdin_fd = in_pipe[1];
    child->stdout_fd = out_pipe[0];
    child->running = true;
    return 0;
}

static void MapperTracer_Drain(MapperChild *child, void (*on_line)(const char *, void *), void *param)
{
    char buffer[4096];
    ssize_t count;
    while ((count = read(child->stdout_fd, buffer, sizeof(buffer))) > 0) {
        MapperTracer_OnOutput(child, buffer, (size_t)count, on_line, param);
    }
}

static void MapperTracer_Close(MapperChild *child, int status)
{
    child->exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    if (child->stdin_fd >= 0) {
        close(child->stdin_fd);
    }
    close(child->stdout_fd);
    stbds_arrfree(child->partial);
    child->stdin_fd = -1;
    child->stdout_fd = -1;
    child->running = false;
}

static bool MapperTracer_Poll(MapperChild *child, void (*on_line)(const char *, void *), void *param, int *exit_code)
{
    if (!child->running) {
        *exit_code = child->exit_code;
        return false;
    }
    MapperTracer_Drain(child, on_line, param);
    int status;
    if (waitpid(child->pid, &status, WNOHANG) != child->pid) {
        return true;
    }
    MapperTracer_Drain(child, on_line, param);
    MapperTracer_Close(child, status);
    *exit_code = child->exit_code;
    return false;
}

static void MapperTracer_Stop(MapperChild *child, uint32_t timeout_ms)
{
    if (!child->running) {
        return;
    }
    // The tracer detaches once its standard input closes.
    close(child->stdin_fd);
    child->stdin_fd = -1;
    int status = 0;
    for (uint32_t waited = 0; waited < timeout_ms; waited += 50) {
        if (waitpid(child->pid, &status, WNOHANG) == child->pid) {
            MapperTracer_Close(child, status);
            return;
        }
        sys_sleep_ms(50);
    }
    kill(child->pid, SIGKILL);
    waitpid(child->pid, &status, 0);
    MapperTracer_Close(child, status);
}

static void MapperTracer_OpenFolder(const char *dir)
{
    pid_t pid = fork();
    if (pid == 0) {
        // Detached so the file manager outlives the mapper.
        if (fork() == 0) {
            execlp("xdg-open", "xdg-open", dir, (char *)NULL);
        }
        _exit(0);
    }
    if (pid > 0) {
        waitpid(pid, NULL, 0);
    }
}

#endif // PLATFORM_WINDOWS
