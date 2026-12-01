#pragma once

#define LAUNCHER_CLIENT_EXE      "Gw.exe"
#define LAUNCHER_PATCHED_EXE     "Gw.custom.exe"
// Patched with the keys of another player's server. A separate copy so it can
// run next to Gw.custom.exe.
#define LAUNCHER_REMOTE_EXE      "Gw.remote.exe"
#define LAUNCHER_LOCAL_HOST      "127.0.0.1"
#define LAUNCHER_PATH_MAX        1024
// Where the keys were kept before they moved to the database.
#define LAUNCHER_OLD_KEYS_PATH   "keys.txt"

typedef enum LauncherTask {
    LauncherTask_None,
    LauncherTask_Checks,
    LauncherTask_ResetDatabase,
    LauncherTask_RegenerateKeys,
    LauncherTask_RestoreDatabase,
} LauncherTask;

typedef struct Launcher {
    // Only read and written on the GUI thread. The background task works on
    // `task_data_dir` and Launcher_PollTask copies it back.
    char            data_dir[LAUNCHER_PATH_MAX];
    char            last_error[1024];
    // Guards `last_error`, `checks`, `client_keys`, `task_done` and
    // `task_data_dir`.
    Mutex           mutex;
    bool            capture_errors;
    LauncherLogSink sink;
    void           *sink_param;
    WebGate         webgate;
    bool            webgate_started;
    Server          server;
    bool            running;
    // Gw.custom.exe was patched since the server started.
    bool            patched;
    // DB_SETTING_TRACE_MESSAGES or -1 until it's read. Guarded by `mutex`.
    int             trace_messages;

    LauncherCheckStatus checks[LauncherCheck_Count];
    // What another computer needs to patch its client (no private key). Set
    // by the keys check and empty until it passes.
    char                client_keys[DHM_KEYS_TEXT_MAX];
    // The build of Gw.exe in the data folder. Set by the data folder check and
    // 0 until it passes or if the build wasn't found.
    uint32_t            client_build;

    // The background task. `task` is only used on the GUI thread.
    Thread          task_thread;
    LauncherTask    task;
    bool            task_done;
    char            task_data_dir[LAUNCHER_PATH_MAX];
    // The backup LauncherTask_RestoreDatabase restores.
    char            task_backup_path[LAUNCHER_PATH_MAX];
} Launcher;

static Launcher g_Launcher;

// In Servers.c.
static void Servers_Init(void);
static void Servers_Shutdown(void);
static void Servers_Reload(void);
static void Servers_GetLocalAddress(char *result, size_t size);

static bool Launcher_FileExists(const char *path)
{
    FILE *file;
    if ((file = fopen(path, "rb")) == NULL) {
        return false;
    }
    fclose(file);
    return true;
}

static void Launcher_JoinPath(char *result, size_t size, const char *dir, const char *name)
{
    size_t len = strlen(dir);
    bool has_sep = len != 0 && (dir[len - 1] == '/' || dir[len - 1] == '\\');
    stbsp_snprintf(result, (int)size, "%s%s%s", dir, has_sep ? "" : "/", name);
}

static void Launcher_LogSink(unsigned level, const char *line, void *param)
{
    UNREFERENCED_PARAMETER(param);
    Launcher *launcher = &g_Launcher;

    DbLogs_Push(level, line);

    if (level == LOG_ERROR && launcher->capture_errors) {
        sys_mutex_lock(&launcher->mutex);
        stbsp_snprintf(launcher->last_error, sizeof(launcher->last_error), "%s", line);
        sys_mutex_unlock(&launcher->mutex);
    }

    if (launcher->sink) {
        launcher->sink(level, line, launcher->sink_param);
    }
}

void Launcher_SetLogSink(LauncherLogSink sink, void *param)
{
    g_Launcher.sink = sink;
    g_Launcher.sink_param = param;
}

void Launcher_LogError(const char *message)
{
    log_error("%s", message);
}

static void Launcher_BeginAction(void)
{
    sys_mutex_lock(&g_Launcher.mutex);
    g_Launcher.last_error[0] = 0;
    g_Launcher.capture_errors = true;
    sys_mutex_unlock(&g_Launcher.mutex);
}

static void Launcher_EndAction(void)
{
    g_Launcher.capture_errors = false;
}

static void Launcher_ClearError(void)
{
    sys_mutex_lock(&g_Launcher.mutex);
    g_Launcher.last_error[0] = 0;
    sys_mutex_unlock(&g_Launcher.mutex);
}

static void Launcher_SetCheck(LauncherCheck check, LauncherCheckState state, const char *fmt, ...)
{
    LauncherCheckStatus *status = &g_Launcher.checks[check];
    sys_mutex_lock(&g_Launcher.mutex);
    status->state = state;
    va_list ap;
    va_start(ap, fmt);
    stbsp_vsnprintf(status->detail, sizeof(status->detail), fmt, ap);
    va_end(ap);
    sys_mutex_unlock(&g_Launcher.mutex);
}

// Fails the check with the last logged error or `fallback` if nothing was logged.
static void Launcher_FailCheck(LauncherCheck check, const char *fallback)
{
    char error[sizeof(g_Launcher.last_error)];
    sys_mutex_lock(&g_Launcher.mutex);
    stbsp_snprintf(error, sizeof(error), "%s", g_Launcher.last_error[0] ? g_Launcher.last_error : fallback);
    sys_mutex_unlock(&g_Launcher.mutex);

    // Drop the "[time] ERROR: " prefix the log adds.
    const char *message = error;
    const char *time_end = strstr(error, "] ");
    if (error[0] == '[' && time_end != NULL) {
        const char *level_end = strstr(time_end, ": ");
        if (level_end != NULL) {
            message = level_end + 2;
        }
    }
    Launcher_SetCheck(check, LauncherCheckState_Failed, "%s", message);
}

static bool Launcher_GetExePath(const char *argv0, char *result, size_t size)
{
#if PLATFORM_WINDOWS
    UNREFERENCED_PARAMETER(argv0);
    DWORD len = GetModuleFileNameA(NULL, result, (DWORD)size);
    return len != 0 && len < size;
#else
    ssize_t len = readlink("/proc/self/exe", result, size - 1);
    if (len <= 0) {
        if (argv0 == NULL) {
            return false;
        }
        stbsp_snprintf(result, (int)size, "%s", argv0);
        return true;
    }
    result[len] = 0;
    return true;
#endif
}

static bool Launcher_ParentDir(char *path)
{
    char *slash = strrchr(path, '/');
    char *backslash = strrchr(path, '\\');
    if (slash == NULL || (backslash != NULL && slash < backslash)) {
        slash = backslash;
    }
    if (slash == NULL || slash == path) {
        return false;
    }
    *slash = 0;
    return true;
}

static bool Launcher_CheckDataFolder(const char *dir, char *reason, size_t size)
{
    char dat[LAUNCHER_PATH_MAX], snapshot[LAUNCHER_PATH_MAX], exe[LAUNCHER_PATH_MAX];
    Launcher_JoinPath(dat, sizeof(dat), dir, "Gw.dat");
    Launcher_JoinPath(snapshot, sizeof(snapshot), dir, "Gw.snapshot");
    Launcher_JoinPath(exe, sizeof(exe), dir, LAUNCHER_CLIENT_EXE);

    bool has_dat = Launcher_FileExists(dat);
    bool has_snapshot = Launcher_FileExists(snapshot);
    if (!has_dat && !has_snapshot) {
        stbsp_snprintf(reason, (int)size, "No Gw.dat or Gw.snapshot in '%s'", dir);
        return false;
    }

    if (!Launcher_FileExists(exe)) {
        stbsp_snprintf(reason, (int)size, "No %s in '%s' (it's needed to make the patched client)", LAUNCHER_CLIENT_EXE, dir);
        return false;
    }

    stbsp_snprintf(
        reason, (int)size, "%s (%s%s%s)", dir,
        has_dat ? "Gw.dat" : "",
        has_dat && has_snapshot ? " + " : "",
        has_snapshot ? "Gw.snapshot" : "");
    return true;
}

static void Launcher_SaveDataFolder(const char *dir)
{
    if (Db_SetSetting(Db_DefaultPath(), DB_SETTING_DATA_DIR, dir) != 0) {
        log_warn("Couldn't save the data folder to '%s'", Db_DefaultPath());
    }
}

// Common install folders, tried when no data folder is saved yet. Writes the
// first one that can be used to `result` or leaves it empty.
static void Launcher_FindDataFolder(char *result, size_t size)
{
    char candidates[2][LAUNCHER_PATH_MAX];
    size_t count = 0;

#if PLATFORM_WINDOWS
    stbsp_snprintf(candidates[count++], LAUNCHER_PATH_MAX, "%s", "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Guild Wars");
    stbsp_snprintf(candidates[count++], LAUNCHER_PATH_MAX, "%s", "C:\\Program Files (x86)\\Guild Wars");
#else
    const char *home = getenv("HOME");
    if (home != NULL && home[0] != 0) {
        Launcher_JoinPath(candidates[count++], LAUNCHER_PATH_MAX, home, ".steam/steam/steamapps/common/Guild Wars");
    }
#endif

    result[0] = 0;
    for (size_t idx = 0; idx < count; ++idx) {
        char reason[1024];
        if (Launcher_CheckDataFolder(candidates[idx], reason, sizeof(reason))) {
            stbsp_snprintf(result, (int)size, "%s", candidates[idx]);
            log_info("Found the Guild Wars folder: %s", reason);
            return;
        }
    }

    log_info("No Guild Wars folder in the usual places");
}

// The saved data folder or, if none is saved, the first usual install folder
// that can be used. Writes an empty string if neither is found.
static void Launcher_LoadDataFolder(char *result, size_t size)
{
    bool found = false;
    if (Db_GetSetting(Db_DefaultPath(), DB_SETTING_DATA_DIR, result, size, &found) != 0 || !found) {
        result[0] = 0;
    }

    if (result[0] == 0) {
        Launcher_FindDataFolder(result, size);
        if (result[0] != 0) {
            Launcher_SaveDataFolder(result);
        }
    }
}

// For `OpenTyria server`: loads the data folder into `g_Launcher.data_dir`.
// The database must be migrated first.
void Launcher_LoadSettings(void)
{
    Launcher_LoadDataFolder(g_Launcher.data_dir, sizeof(g_Launcher.data_dir));
}

// Where the database was kept before it moved to the app data folder, relative
// to the repository root.
#define LAUNCHER_OLD_DB_PATH "db/database.db"

// Looks for the old database in the working directory and then up from the
// executable (it used to find the repository root the same way).
static bool Launcher_FindOldDatabase(const char *argv0, char *result, size_t size)
{
    if (Launcher_FileExists(LAUNCHER_OLD_DB_PATH)) {
        stbsp_snprintf(result, (int)size, "%s", LAUNCHER_OLD_DB_PATH);
        return true;
    }

    char dir[LAUNCHER_PATH_MAX];
    if (!Launcher_GetExePath(argv0, dir, sizeof(dir))) {
        return false;
    }
    for (int depth = 0; depth < 6 && Launcher_ParentDir(dir); ++depth) {
        Launcher_JoinPath(result, size, dir, LAUNCHER_OLD_DB_PATH);
        if (Launcher_FileExists(result)) {
            return true;
        }
    }
    return false;
}

void Launcher_CopyOldDatabase(const char *argv0)
{
    const char *db_path = Db_DefaultPath();
    if (Launcher_FileExists(db_path)) {
        return;
    }

    char old_path[LAUNCHER_PATH_MAX];
    if (!Launcher_FindOldDatabase(argv0, old_path, sizeof(old_path))) {
        return;
    }

    // A copy and not a move: the old file stays in case this goes wrong.
    if (Db_Snapshot(old_path, db_path) == 0) {
        log_info(
            "Copied the database from '%s' to '%s'. The old file isn't used anymore and can be deleted.",
            old_path, db_path);
    } else {
        log_error("Couldn't copy the database from '%s' to '%s'", old_path, db_path);
    }
}

int Launcher_Init(const char *argv0)
{
    sys_mutex_init(&g_Launcher.mutex);
    g_Launcher.trace_messages = -1;
    // Lines are queued from now on and saved once the database check passed.
    DbLogs_Init(Db_DefaultPath());
    log_set_sink(Launcher_LogSink, NULL);
    Servers_Init();
    Launcher_CopyOldDatabase(argv0);
    log_info("Saving the database in '%s'", Db_DefaultPath());
    return 0;
}

const char* Launcher_CheckTitle(LauncherCheck check)
{
    switch (check) {
    case LauncherCheck_Database:   return "Checking the database...";
    case LauncherCheck_Keys:       return "Checking the keys...";
    case LauncherCheck_DataFolder: return "Finding the data folder...";
    default:                       return "";
    }
}

void Launcher_GetCheckStatus(LauncherCheck check, LauncherCheckStatus *status)
{
    sys_mutex_lock(&g_Launcher.mutex);
    *status = g_Launcher.checks[check];
    sys_mutex_unlock(&g_Launcher.mutex);
}

static void Launcher_RunDatabaseCheck(void)
{
    Launcher_SetCheck(LauncherCheck_Database, LauncherCheckState_Running, "");
    Launcher_ClearError();

    unsigned latest;
    size_t pending;
    if (Db_Migrate(Db_DefaultPath()) != 0) {
        Launcher_FailCheck(LauncherCheck_Database, "Couldn't apply the database migrations");
    } else if (Db_GetMigrationStatus(Db_DefaultPath(), &latest, &pending) != 0) {
        Launcher_FailCheck(LauncherCheck_Database, "Couldn't read the database");
    } else {
        Launcher_SetCheck(LauncherCheck_Database, LauncherCheckState_Passed, "%s is up to date (migration %04u)", Db_DefaultPath(), latest);
        // The `logs` table exists now.
        DbLogs_SetEnabled(true);
        return;
    }
    DbLogs_SetEnabled(false);
}

static void Launcher_SetClientKeys(const DhmKeys *keys)
{
    char text[DHM_KEYS_TEXT_MAX] = {0};
    if (keys != NULL && DhmKeys_Format(keys, false, text, sizeof(text)) != 0) {
        text[0] = 0;
    }
    sys_mutex_lock(&g_Launcher.mutex);
    stbsp_snprintf(g_Launcher.client_keys, sizeof(g_Launcher.client_keys), "%s", text);
    sys_mutex_unlock(&g_Launcher.mutex);
}

bool Launcher_GetClientKeys(char *result, size_t size)
{
    sys_mutex_lock(&g_Launcher.mutex);
    bool has_keys = g_Launcher.client_keys[0] != 0;
    if (result != NULL && size != 0) {
        stbsp_snprintf(result, (int)size, "%s", g_Launcher.client_keys);
    }
    sys_mutex_unlock(&g_Launcher.mutex);
    return has_keys;
}

static void Launcher_RunKeysCheck(bool regenerate)
{
    Launcher_SetCheck(LauncherCheck_Keys, LauncherCheckState_Running, "");
    Launcher_ClearError();
    Launcher_SetClientKeys(NULL);

    if (Launcher_FileExists(LAUNCHER_OLD_KEYS_PATH)) {
        log_warn(
            "%s isn't used anymore. The keys are kept in %s now. Delete %s since it holds a "
            "private key. To keep using its keys run `OpenTyria import-keys %s` first.",
            LAUNCHER_OLD_KEYS_PATH, Db_DefaultPath(), LAUNCHER_OLD_KEYS_PATH, LAUNCHER_OLD_KEYS_PATH);
    }

    DhmKeys keys;
    DhmKeys_Init(&keys);

    if (!regenerate) {
        bool found;
        if (Db_LoadKeys(Db_DefaultPath(), &keys, &found) != 0) {
            // Don't replace keys the user may want to look at.
            Launcher_SetCheck(
                LauncherCheck_Keys, LauncherCheckState_Failed,
                "The keys in %s are incomplete or invalid. Regenerate the keys in Servers.", Db_DefaultPath());
            DhmKeys_Free(&keys);
            return;
        }
        if (found) {
            Launcher_SetClientKeys(&keys);
            Launcher_SetCheck(LauncherCheck_Keys, LauncherCheckState_Passed, "Saved in %s", Db_DefaultPath());
            DhmKeys_Free(&keys);
            return;
        }
    }

    log_info("Generating %d bits Diffie-Hellman keys...", DHM_KEY_BITS);
    if (DhmKeys_Generate(&keys) == 0 && Db_SaveKeys(Db_DefaultPath(), &keys) == 0) {
        log_info("Saved new keys to '%s'", Db_DefaultPath());
        Launcher_SetClientKeys(&keys);
        Launcher_SetCheck(LauncherCheck_Keys, LauncherCheckState_Passed, "Generated new keys in %s", Db_DefaultPath());
    } else {
        Launcher_FailCheck(LauncherCheck_Keys, "Couldn't generate the keys");
    }
    DhmKeys_Free(&keys);
}

static void Launcher_SetClientBuild(uint32_t build)
{
    sys_mutex_lock(&g_Launcher.mutex);
    g_Launcher.client_build = build;
    sys_mutex_unlock(&g_Launcher.mutex);
}

uint32_t Launcher_GetClientBuild(void)
{
    sys_mutex_lock(&g_Launcher.mutex);
    uint32_t build = g_Launcher.client_build;
    sys_mutex_unlock(&g_Launcher.mutex);
    return build;
}

const char* Launcher_Version(void)
{
    return OPENTYRIA_VERSION;
}

void Launcher_GetVersionText(char *result, size_t size)
{
    uint32_t build = Launcher_GetClientBuild();
    if (build != 0) {
        // U+00B7 middle dot between the two.
        stbsp_snprintf(result, (int)size, "OpenTyria %s \xC2\xB7 Guild Wars build %" PRIu32, OPENTYRIA_VERSION, build);
    } else {
        stbsp_snprintf(result, (int)size, "OpenTyria %s", OPENTYRIA_VERSION);
    }
}

// Checks `dir` and saves it if it can be used. Fails the check if `dir` is empty.
static bool Launcher_CheckAndSaveDataFolder(const char *dir)
{
    char reason[1024];
    Launcher_SetClientBuild(0);
    if (dir[0] == 0) {
        Launcher_SetCheck(
            LauncherCheck_DataFolder, LauncherCheckState_Failed,
            "Guild Wars wasn't found. Enter the folder with Gw.dat in the settings.");
        return false;
    }

    if (!Launcher_CheckDataFolder(dir, reason, sizeof(reason))) {
        log_error("%s", reason);
        Launcher_SetCheck(LauncherCheck_DataFolder, LauncherCheckState_Failed, "%s", reason);
        return false;
    }

    Launcher_SaveDataFolder(dir);
    log_info("Data folder: %s", reason);

    // Only shown in the launcher so the check still passes without it.
    char exe[LAUNCHER_PATH_MAX];
    uint32_t build;
    Launcher_JoinPath(exe, sizeof(exe), dir, LAUNCHER_CLIENT_EXE);
    if (PatchGw_GetClientBuild(exe, &build) == 0) {
        log_info("Guild Wars build: %" PRIu32, build);
        Launcher_SetClientBuild(build);
    }
    Launcher_SetCheck(LauncherCheck_DataFolder, LauncherCheckState_Passed, "%s", reason);
    return true;
}

// Uses `dir` if it isn't empty (the folder in use before the database was
// reset) and the saved or usual install folder otherwise.
static void Launcher_RunDataFolderCheck(char *dir, size_t size)
{
    Launcher_SetCheck(LauncherCheck_DataFolder, LauncherCheckState_Running, "");
    if (dir[0] == 0) {
        Launcher_LoadDataFolder(dir, size);
    }
    Launcher_CheckAndSaveDataFolder(dir);
}

static void Launcher_TaskThread(void *param)
{
    LauncherTask task = (LauncherTask)(intptr_t)param;
    Launcher *launcher = &g_Launcher;

    char dir[LAUNCHER_PATH_MAX];
    sys_mutex_lock(&launcher->mutex);
    stbsp_snprintf(dir, sizeof(dir), "%s", launcher->task_data_dir);
    sys_mutex_unlock(&launcher->mutex);

    switch (task) {
    case LauncherTask_Checks:
        Launcher_RunDatabaseCheck();
        Launcher_RunKeysCheck(false);
        Launcher_RunDataFolderCheck(dir, sizeof(dir));
        break;
    case LauncherTask_ResetDatabase:
        Launcher_SetCheck(LauncherCheck_Database, LauncherCheckState_Running, "");
        Launcher_ClearError();
        log_info("Resetting the database...");
        // Db_Reset moves the database away. The database check enables it again.
        DbLogs_SetEnabled(false);
        if (Db_Reset(Db_DefaultPath()) != 0) {
            Launcher_FailCheck(LauncherCheck_Database, "Couldn't reset the database");
        } else {
            Launcher_RunDatabaseCheck();
        }
        Launcher_RunKeysCheck(false);
        Launcher_RunDataFolderCheck(dir, sizeof(dir));
        break;
    case LauncherTask_RegenerateKeys:
        Launcher_RunKeysCheck(true);
        break;
    case LauncherTask_RestoreDatabase: {
        char backup[LAUNCHER_PATH_MAX];
        sys_mutex_lock(&launcher->mutex);
        stbsp_snprintf(backup, sizeof(backup), "%s", launcher->task_backup_path);
        sys_mutex_unlock(&launcher->mutex);

        Launcher_SetCheck(LauncherCheck_Database, LauncherCheckState_Running, "");
        Launcher_ClearError();
        log_info("Restoring the database from '%s'...", backup);
        DbLogs_SetEnabled(false);
        if (Db_Restore(backup, Db_DefaultPath()) != 0) {
            Launcher_FailCheck(LauncherCheck_Database, "Couldn't restore the database");
        } else {
            // Applies the migrations newer than the backup.
            Launcher_RunDatabaseCheck();
        }
        Launcher_RunKeysCheck(false);
        // The data folder saved in the backup may not exist on this computer.
        dir[0] = 0;
        Launcher_RunDataFolderCheck(dir, sizeof(dir));
        break;
    }
    default:
        break;
    }

    sys_mutex_lock(&launcher->mutex);
    stbsp_snprintf(launcher->task_data_dir, sizeof(launcher->task_data_dir), "%s", dir);
    launcher->task_done = true;
    sys_mutex_unlock(&launcher->mutex);
}

static int Launcher_StartTask(LauncherTask task)
{
    Launcher *launcher = &g_Launcher;
    if (launcher->task != LauncherTask_None) {
        log_error("Wait for the current checks to finish");
        return ERR_UNSUCCESSFUL;
    }
    if (launcher->running) {
        // The server uses the database, keys and data folder.
        log_error("The settings can't change while the server is running");
        return ERR_UNSUCCESSFUL;
    }

    Launcher_BeginAction();

    sys_mutex_lock(&launcher->mutex);
    launcher->task_done = false;
    stbsp_snprintf(launcher->task_data_dir, sizeof(launcher->task_data_dir), "%s", launcher->data_dir);
    for (int check = 0; check < LauncherCheck_Count; ++check) {
        if (task != LauncherTask_RegenerateKeys || check == LauncherCheck_Keys) {
            launcher->checks[check].state = LauncherCheckState_Pending;
            launcher->checks[check].detail[0] = 0;
        }
    }
    sys_mutex_unlock(&launcher->mutex);

    launcher->task = task;
    // The thread is detached and reports through `task_done`.
    if (sys_thread_create(&launcher->task_thread, Launcher_TaskThread, (void *)(intptr_t)task) != 0) {
        log_error("Couldn't start the checks thread");
        launcher->task = LauncherTask_None;
        for (int check = 0; check < LauncherCheck_Count; ++check) {
            if (launcher->checks[check].state == LauncherCheckState_Pending) {
                Launcher_FailCheck((LauncherCheck)check, "Couldn't start the checks");
            }
        }
        Launcher_EndAction();
        return ERR_UNSUCCESSFUL;
    }
    sys_thread_detach(&launcher->task_thread);
    return 0;
}

int Launcher_StartChecks(void)
{
    return Launcher_StartTask(LauncherTask_Checks);
}

int Launcher_StartResetDatabase(void)
{
    return Launcher_StartTask(LauncherTask_ResetDatabase);
}

int Launcher_StartRegenerateKeys(void)
{
    return Launcher_StartTask(LauncherTask_RegenerateKeys);
}

int Launcher_StartRestoreDatabase(const char *path)
{
    if (path == NULL || path[0] == 0) {
        Launcher_BeginAction();
        log_error("No backup was picked");
        Launcher_EndAction();
        return ERR_UNSUCCESSFUL;
    }
    sys_mutex_lock(&g_Launcher.mutex);
    stbsp_snprintf(g_Launcher.task_backup_path, sizeof(g_Launcher.task_backup_path), "%s", path);
    sys_mutex_unlock(&g_Launcher.mutex);
    return Launcher_StartTask(LauncherTask_RestoreDatabase);
}

void Launcher_GetBackupFolder(char *result, size_t size)
{
    // So the file picker opens in it even before the first backup.
    sys_create_dir(Db_BackupFolder());
    stbsp_snprintf(result, (int)size, "%s", Db_BackupFolder());
}

int Launcher_BackupDatabase(char *result, size_t size)
{
    Launcher_BeginAction();

    char path[LAUNCHER_PATH_MAX];
    Db_DefaultBackupPath(path, sizeof(path));
    // The backup starts over whenever another connection writes so the log
    // waits until it's done.
    bool was_saving_logs = DbLogs_SetEnabled(false);
    int ret = Db_Backup(Db_DefaultPath(), path);
    DbLogs_SetEnabled(was_saving_logs);
    if (ret == 0 && result != NULL && size != 0) {
        stbsp_snprintf(result, (int)size, "%s", path);
    }

    Launcher_EndAction();
    return ret;
}

int Launcher_ClearLogs(void)
{
    if (g_Launcher.task != LauncherTask_None) {
        Launcher_BeginAction();
        log_error("Wait for the current checks to finish");
        Launcher_EndAction();
        return ERR_UNSUCCESSFUL;
    }
    Launcher_BeginAction();
    int ret = DbLogs_Clear();
    Launcher_EndAction();
    return ret;
}

bool Launcher_PollTask(void)
{
    Launcher *launcher = &g_Launcher;
    if (launcher->task == LauncherTask_None) {
        return false;
    }

    sys_mutex_lock(&launcher->mutex);
    bool done = launcher->task_done;
    if (done) {
        stbsp_snprintf(launcher->data_dir, sizeof(launcher->data_dir), "%s", launcher->task_data_dir);
    }
    sys_mutex_unlock(&launcher->mutex);
    if (!done) {
        return true;
    }

    // Resetting or restoring the database replaces the servers.
    if (launcher->task == LauncherTask_ResetDatabase || launcher->task == LauncherTask_RestoreDatabase ||
        launcher->task == LauncherTask_Checks) {
        Servers_Reload();
    }

    launcher->task = LauncherTask_None;
    Launcher_EndAction();
    return false;
}

bool Launcher_IsBusy(void)
{
    return g_Launcher.task != LauncherTask_None;
}

int Launcher_SetDataFolder(const char *path)
{
    Launcher *launcher = &g_Launcher;
    if (launcher->task != LauncherTask_None || launcher->running) {
        log_error("The data folder can't change while the checks or the server run");
        return ERR_UNSUCCESSFUL;
    }

    Launcher_BeginAction();
    stbsp_snprintf(launcher->data_dir, sizeof(launcher->data_dir), "%s", path);
    bool ok = Launcher_CheckAndSaveDataFolder(launcher->data_dir);
    Launcher_EndAction();
    return ok ? 0 : ERR_UNSUCCESSFUL;
}

const char* Launcher_GetDataFolder(void)
{
    return g_Launcher.data_dir;
}

bool Launcher_CanStart(void)
{
    if (Launcher_IsBusy()) {
        return false;
    }
    for (int check = 0; check < LauncherCheck_Count; ++check) {
        LauncherCheckStatus status;
        Launcher_GetCheckStatus((LauncherCheck)check, &status);
        if (status.state != LauncherCheckState_Passed) {
            return false;
        }
    }
    return true;
}

bool Launcher_IsRunning(void)
{
    return g_Launcher.running;
}

bool Launcher_GetTraceMessages(void)
{
    sys_mutex_lock(&g_Launcher.mutex);
    int value = g_Launcher.trace_messages;
    sys_mutex_unlock(&g_Launcher.mutex);
    if (value < 0) {
        value = Server_TraceSettingEnabled() ? 1 : 0;
        sys_mutex_lock(&g_Launcher.mutex);
        g_Launcher.trace_messages = value;
        sys_mutex_unlock(&g_Launcher.mutex);
    }
    return value != 0;
}

int Launcher_SetTraceMessages(bool enabled)
{
    Launcher_BeginAction();
    int ret = Db_SetSetting(Db_DefaultPath(), DB_SETTING_TRACE_MESSAGES, enabled ? "1" : "0");
    if (ret == 0) {
        sys_mutex_lock(&g_Launcher.mutex);
        g_Launcher.trace_messages = enabled ? 1 : 0;
        sys_mutex_unlock(&g_Launcher.mutex);

        // A running server starts or stops recording right away.
        if (g_Launcher.running) {
            if (enabled) {
                ret = MsgTrace_Start(NULL);
            } else {
                MsgTrace_Stop();
            }
        }
    }
    Launcher_EndAction();
    return ret;
}

void Launcher_GetTracesFolder(char *result, size_t size)
{
    if (MsgTrace_GetFolder(result, size) != 0 && size != 0) {
        result[0] = 0;
    }
}

// Launches the patched client `exe_name` (in `dir`) against the server at
// `host`.
static int Launcher_SpawnClient(const char *dir, const char *exe_name, const char *host)
{
    char exe[LAUNCHER_PATH_MAX];
    Launcher_JoinPath(exe, sizeof(exe), dir, exe_name);

#if PLATFORM_WINDOWS
    char cmdline[LAUNCHER_PATH_MAX * 2];
    stbsp_snprintf(cmdline, sizeof(cmdline), "\"%s\" -authsrv %s -portal %s", exe, host, host);

    STARTUPINFOA si = {0};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {0};
    if (!CreateProcessA(exe, cmdline, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) {
        log_error("Couldn't launch '%s' (err: %lu)", exe, GetLastError());
        return ERR_UNSUCCESSFUL;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    log_info("Launched %s -authsrv %s -portal %s", exe, host, host);
    return 0;
#else
    // Guild Wars is a Windows program; run it with Wine (or whatever
    // $OPENTYRIA_WINE points to, e.g. a Proton `wine` binary).
    const char *wine = getenv("OPENTYRIA_WINE");
    if (wine == NULL || wine[0] == 0) {
        wine = "wine";
    }

    // Report exec failures through a pipe that closes on a successful exec.
    int fds[2];
    if (pipe(fds) != 0) {
        log_error("pipe failed (err: %d)", errno);
        return ERR_UNSUCCESSFUL;
    }
    fcntl(fds[1], F_SETFD, FD_CLOEXEC);

    pid_t pid = fork();
    if (pid < 0) {
        log_error("fork failed (err: %d)", errno);
        close(fds[0]);
        close(fds[1]);
        return ERR_UNSUCCESSFUL;
    }

    if (pid == 0) {
        // Double fork so the client is re-parented to init and reaped there.
        close(fds[0]);
        setsid();
        pid_t grandchild = fork();
        if (grandchild < 0) {
            int fork_err = errno;
            ssize_t ignored = write(fds[1], &fork_err, sizeof(fork_err));
            (void)ignored;
            _exit(127);
        } else if (grandchild != 0) {
            _exit(0);
        }

        int child_err = 0;
        if (chdir(dir) != 0) {
            child_err = errno;
        } else {
            char *const args[] = {
                (char *)wine, (char *)exe_name,
                "-authsrv", (char *)host, "-portal", (char *)host, NULL,
            };
            execvp(wine, args);
            child_err = errno;
        }
        ssize_t ignored = write(fds[1], &child_err, sizeof(child_err));
        (void)ignored;
        _exit(127);
    }

    close(fds[1]);
    waitpid(pid, NULL, 0);
    int child_err = 0;
    ssize_t count = read(fds[0], &child_err, sizeof(child_err));
    close(fds[0]);

    if (count == (ssize_t)sizeof(child_err)) {
        if (child_err == ENOENT) {
            log_error("Couldn't run '%s'. Install Wine or set OPENTYRIA_WINE to a wine binary.", wine);
        } else {
            log_error("Couldn't run '%s %s' in '%s' (errno: %d)", wine, exe_name, dir, child_err);
        }
        return ERR_UNSUCCESSFUL;
    }

    log_info("Launched %s %s -authsrv %s -portal %s (in %s)", wine, exe_name, host, host, dir);
    return 0;
#endif
}

int Launcher_LaunchClient(void)
{
    Launcher_BeginAction();
    int ret = Launcher_SpawnClient(g_Launcher.data_dir, LAUNCHER_PATCHED_EXE, LAUNCHER_LOCAL_HOST);
    Launcher_EndAction();
    return ret;
}

const char* Launcher_PlayStepTitle(LauncherPlayStep step)
{
    switch (step) {
    case LauncherPlayStep_Patch:   return "Patching Gw.exe...";
    case LauncherPlayStep_WebGate: return "Starting the webgate...";
    case LauncherPlayStep_Server:  return "Starting the server...";
    case LauncherPlayStep_Client:  return "Launching Guild Wars...";
    default:                       return "";
    }
}

// Patches Gw.exe in the data folder into `exe_name` with `keys`.
static int Launcher_PatchWith(const char *exe_name, const DhmKeys *keys)
{
    const char *dir = g_Launcher.data_dir;
    char input[LAUNCHER_PATH_MAX], output[LAUNCHER_PATH_MAX];
    Launcher_JoinPath(input, sizeof(input), dir, LAUNCHER_CLIENT_EXE);
    Launcher_JoinPath(output, sizeof(output), dir, exe_name);
    return PatchGw(input, output, keys);
}

static int Launcher_Patch(void)
{

    DhmKeys keys;
    DhmKeys_Init(&keys);
    bool found;
    int ret = Db_LoadKeys(Db_DefaultPath(), &keys, &found);
    if (ret == 0 && !found) {
        log_error("There are no keys in '%s'. Run the checks again.", Db_DefaultPath());
        ret = ERR_UNSUCCESSFUL;
    }
    if (ret == 0) {
        ret = Launcher_PatchWith(LAUNCHER_PATCHED_EXE, &keys);
    }
    DhmKeys_Free(&keys);
    return ret;
}

int Launcher_RunPlayStep(LauncherPlayStep step)
{
    Launcher *launcher = &g_Launcher;
    int ret = 0;

    Launcher_BeginAction();
    switch (step) {
    case LauncherPlayStep_WebGate:
        if (launcher->running) {
            break;
        }
        if (!Launcher_CanStart()) {
            log_error("Wait for every check to pass before starting the server");
            ret = ERR_UNSUCCESSFUL;
            break;
        }
        if (!launcher->webgate_started) {
            if ((ret = WebGate_Start(&launcher->webgate, WEBGATE_DEFAULT_PORT)) == 0) {
                launcher->webgate_started = true;
            }
        }
        break;
    case LauncherPlayStep_Server:
        if (!launcher->running) {
            char address[LAUNCHER_SERVER_ADDRESS_MAX];
            Servers_GetLocalAddress(address, sizeof(address));
            if ((ret = Server_Start(&launcher->server, launcher->data_dir, address)) == 0) {
                launcher->running = true;
                launcher->webgate.player_count = &launcher->server.auth.player_count;
            } else if (launcher->webgate_started) {
                WebGate_Stop(&launcher->webgate);
                launcher->webgate_started = false;
            }
        }
        break;
    case LauncherPlayStep_Patch:
        // Patch once per server start so the client always has the current
        // keys. They can't change while the server runs.
        if (!launcher->patched) {
            if ((ret = Launcher_Patch()) == 0) {
                launcher->patched = true;
            }
        }
        break;
    case LauncherPlayStep_Client:
        // The servers stay up even if the client can't start so the user can
        // fix that and press the button again.
        ret = Launcher_SpawnClient(launcher->data_dir, LAUNCHER_PATCHED_EXE, LAUNCHER_LOCAL_HOST);
        break;
    default:
        break;
    }
    Launcher_EndAction();
    return ret;
}

int Launcher_Start(void)
{
    for (int step = 0; step < LauncherPlayStep_Count; ++step) {
        int ret = Launcher_RunPlayStep((LauncherPlayStep)step);
        if (ret != 0) {
            return ret;
        }
    }
    return 0;
}

void Launcher_StopServer(void)
{
    g_Launcher.webgate.player_count = NULL;
    if (g_Launcher.webgate_started) {
        WebGate_Stop(&g_Launcher.webgate);
        g_Launcher.webgate_started = false;
    }
    if (g_Launcher.running) {
        Server_Stop(&g_Launcher.server);
        g_Launcher.running = false;
        g_Launcher.patched = false;
    }
}

void Launcher_Shutdown(void)
{
    Launcher_StopServer();
    Servers_Shutdown();
    DbLogs_Shutdown();
}
