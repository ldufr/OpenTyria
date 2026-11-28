#pragma once

// The startup checks, settings and "Play" action behind the GUI. This header
// only uses standard C types so the GUI front ends can be built as their own
// translation unit (the GTK front end is compiled without `-fshort-wchar`).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The checks run in this order when the launcher opens.
typedef enum LauncherCheck {
    LauncherCheck_Database,
    LauncherCheck_Keys,
    LauncherCheck_DataFolder,

    LauncherCheck_Count,
} LauncherCheck;

typedef enum LauncherCheckState {
    LauncherCheckState_Pending,
    LauncherCheckState_Running,
    LauncherCheckState_Passed,
    LauncherCheckState_Failed,
} LauncherCheckState;

typedef struct LauncherCheckStatus {
    LauncherCheckState state;
    // What was found or why the check failed. Empty while pending or running.
    char               detail[1024];
} LauncherCheckStatus;

// What "Play" does the first time, in order. "Start server" stops before
// LauncherPlayStep_Patch. Steps already done are skipped so later presses only
// launch the client again.
typedef enum LauncherPlayStep {
    LauncherPlayStep_WebGate,
    LauncherPlayStep_Server,
    LauncherPlayStep_Patch,
    LauncherPlayStep_Client,

    LauncherPlayStep_Count,
} LauncherPlayStep;

// Same values as LOG_ERROR... in logs.h.
typedef void (*LauncherLogSink)(unsigned level, const char *line, void *param);

// Sets up the log and copies the database from the repository's old
// `db/database.db` if the app data folder has none yet (see
// Launcher_CopyOldDatabase in Launcher.c). Call Db_InitPaths first.
int  Launcher_Init(const char *argv0);
void Launcher_SetLogSink(LauncherLogSink sink, void *param);

// The sentence shown for the check, for example "Checking the database...".
const char* Launcher_CheckTitle(LauncherCheck check);
void        Launcher_GetCheckStatus(LauncherCheck check, LauncherCheckStatus *status);

// Each of these runs on a background thread. Only one runs at a time and they
// return non-zero if another one is still running. Call Launcher_PollTask from
// the GUI thread (from a timer) until it returns false.
//
// Runs every check in order. Keys are generated and saved in the database if
// it has none yet.
int  Launcher_StartChecks(void);
// Recreates the database (erasing all accounts, characters and items but
// keeping the settings) then runs every check again.
int  Launcher_StartResetDatabase(void);
// Replaces the keys in the database with new ones then checks them again.
int  Launcher_StartRegenerateKeys(void);
// Replaces the database with the backup at `path` (see
// Launcher_BackupDatabase) then runs every check again.
int  Launcher_StartRestoreDatabase(const char *path);
bool Launcher_PollTask(void);
bool Launcher_IsBusy(void);

// Checks `path` again as the data folder and saves it if it can be used.
// Runs on the calling thread (it only looks for a few files). Returns non-zero
// if the folder can't be used; the data folder check then shows why.
int         Launcher_SetDataFolder(const char *path);
const char* Launcher_GetDataFolder(void);
// The build of Gw.exe in the data folder: the number the client sends the
// server when it connects. 0 if the data folder check didn't pass or the build
// wasn't found.
uint32_t    Launcher_GetClientBuild(void);

// The version of OpenTyria (see version.h) for example "0.1.0".
const char* Launcher_Version(void);
// The line shown above the progress bar: the version of OpenTyria and the
// Guild Wars build once it's known.
void        Launcher_GetVersionText(char *result, size_t size);

// The generator, the prime, and the server public key in the key file format
// (see `OpenTyria patch-gw`). It's what another computer needs to patch its
// client and never holds the private key. Copies them to `result` if it isn't
// NULL. Returns false until the keys check passed.
bool Launcher_GetClientKeys(char *result, size_t size);

// Writes a gzip compressed copy of the database to the backup folder and the
// path it was written to into `result`. Runs on the calling thread and also
// works while the server runs.
int         Launcher_BackupDatabase(char *result, size_t size);
// Empties the log saved in the database. The lines in the GUI stay. Runs on
// the calling thread and also works while the server runs.
int         Launcher_ClearLogs(void);
// The folder backups are written to: `backups` in the app data folder.
void        Launcher_GetBackupFolder(char *result, size_t size);

// Logs `message` as an error. The GUI uses it to say what failed: the reason
// was already logged by the Launcher_* call.
void        Launcher_LogError(const char *message);

// Whether the server records every message it exchanges with the clients in
// the traces folder (DB_SETTING_TRACE_MESSAGES). On by default in debug
// builds.
bool        Launcher_GetTraceMessages(void);
// Saves the setting. A running server starts or stops recording right away.
int         Launcher_SetTraceMessages(bool enabled);
// `traces` in the app data folder. It's created if it doesn't exist.
void        Launcher_GetTracesFolder(char *result, size_t size);

// Every check passed and no background task is running.
bool Launcher_CanStart(void);
bool Launcher_IsRunning(void);

// The text shown on the progress bar while the step runs.
const char* Launcher_PlayStepTitle(LauncherPlayStep step);
// Runs one step of "Play". The steps must run in order and stop at the first
// failure. If the server step fails the webgate is stopped again.
int  Launcher_RunPlayStep(LauncherPlayStep step);
// Every step of "Play" in a row. Steps already done are skipped.
int  Launcher_Start(void);
// Launches the patched client again once the server runs.
int  Launcher_LaunchClient(void);
// Stops the webgate and the server started by "Play" or "Start server".
void Launcher_StopServer(void);
void Launcher_Shutdown(void);

// --- Servers -----------------------------------------------------------------
//
// This computer's server plus the servers added from the connection details
// other players copied from their Servers panel. A background thread looks up
// this computer's public address and asks every other server how many players
// it has once a minute.

#define LAUNCHER_SERVER_NAME_MAX    128
#define LAUNCHER_SERVER_ADDRESS_MAX 256
#define LAUNCHER_SERVERS_MAX        64
#define LAUNCHER_DEFAULT_SERVER_NAME "My Server"

typedef struct LauncherServer {
    // 0 for this computer's server.
    int64_t id;
    char    name[LAUNCHER_SERVER_NAME_MAX];
    // What the user entered. Empty for this computer's server means the
    // public address is used.
    char    address[LAUNCHER_SERVER_ADDRESS_MAX];
    // The server answered (this computer's: it's running). `players` is only
    // meaningful then.
    bool    online;
    int     players;
} LauncherServer;

// Copies this computer's server and then the others to `result`. Returns how
// many were copied.
size_t      Launcher_GetServers(LauncherServer *result, size_t max);
// Changes whenever servers are added or removed or the database is replaced
// so the GUI knows to rebuild its rows.
unsigned    Launcher_GetServersRevision(void);
// Asks the background thread to look up the addresses and player counts now.
void        Launcher_RefreshServers(void);
// The public address found for this computer. Returns false until it's known.
bool        Launcher_GetPublicAddress(char *result, size_t size);
// Saves the name and address of this computer's server. An empty name is
// replaced with LAUNCHER_DEFAULT_SERVER_NAME. An empty address means the
// public address is used. The address is used from the next server start.
int         Launcher_SetLocalServer(const char *name, const char *address);
// The largest login message in bytes with the null character.
#define LAUNCHER_LOGIN_MESSAGE_MAX  (16 * 1024)
// The text patched clients show on the EULA screen after login in place of
// the user agreement. They ask the server for it once when they start. Empty
// means they show the user agreement. Lines end with "\n".
void        Launcher_GetLoginMessage(char *result, size_t size);
// Saves the login message. Line ends are saved as "\n" and the end of the
// text is trimmed. Clients already running keep the message they have.
int         Launcher_SetLoginMessage(const char *message);
// Whether the login message shows on every login. Otherwise it only shows
// until the account accepts it.
bool        Launcher_GetAlwaysShowLoginMessage(void);
// Applies from the next login.
int         Launcher_SetAlwaysShowLoginMessage(bool always);
// What another player pastes in their "Add server": the name, the address and
// the keys of this computer's server (never its private key). Returns false
// if the keys check didn't pass or no address is known yet.
bool        Launcher_GetConnectionDetails(char *result, size_t size);
// Saves a server from connection details. Logs why the text can't be used.
int         Launcher_AddServer(const char *details);
int         Launcher_RemoveServer(int64_t id);
// Patches a copy of Gw.exe with the keys of the server `id` (not this
// computer's) and launches it against that server. Only needs the data
// folder check to pass.
int         Launcher_ConnectServer(int64_t id);

// Implemented by the GUI front end (gui/gui_gtk.c or gui/gui_win32.c).
int Gui_Run(int argc, char **argv);
