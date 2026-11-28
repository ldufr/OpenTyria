#pragma once

// Records every message the auth and game servers exchange with the clients
// in a file with one JSON object per line:
//
//   {"time":"2026-11-25T10:15:00.123Z","src":"server","client":"patched","hook":"recv",
//    "channel":"auth","srv":0,"conn":7,"header":3,"name":"AUTH_SMSG_REQUEST_RESPONSE",
//    "fields":[{"t":"dword","v":2},{"t":"dword","v":0}],"wire":"0300..."}
//
// `hook` reads like in a `trace-packets` trace: `recv` is a message the client
// receives (sent by the server) and `send` is one the client sends. `srv` is
// the game server's id (0 for the auth server). `conn` is the connection. The
// format of `fields` is in msgdump.h. `wire` is the message as it's sent
// before the encryption. `client` is always "patched" because only a client
// patched with the server's keys gets past the key exchange. It's there so
// the field reads the same as in a `trace-packets` trace.
//
// By default the file is `traces/server-<time>.jsonl` in the app data folder.

#if (defined(_MSC_VER) && defined(_DEBUG)) || (!defined(_MSC_VER) && !defined(NDEBUG))
# define MSGTRACE_DEFAULT_ENABLED true
#else
# define MSGTRACE_DEFAULT_ENABLED false
#endif

// Called once from main before any thread can log.
void MsgTrace_Init(void);

// The folder the traces go to: `traces` in the app data folder. It's created
// if it doesn't exist.
int  MsgTrace_GetFolder(char *result, size_t size);
// `<traces folder>/<prefix>-YYYYMMDD-HHMMSS.jsonl` with the current UTC time.
int  MsgTrace_DefaultPath(char *result, size_t size, const char *prefix);

// Starts writing to `path` or to MsgTrace_DefaultPath with the prefix
// "server" if it's NULL. A trace already running is stopped first.
int  MsgTrace_Start(const char *path);
void MsgTrace_Stop(void);
bool MsgTrace_IsRunning(void);
// The file of the running trace. Empty when no trace runs.
void MsgTrace_GetPath(char *result, size_t size);

// `msg` is the unpacked message of `format` and `wire` the packed bytes. Can
// be called from any thread. Does nothing when no trace runs.
void MsgTrace_Log(
    MsgChannel channel, bool from_client, uint32_t server_id, uintptr_t conn,
    const MsgFormat *format, const uint8_t *msg, size_t msg_size,
    const uint8_t *wire, size_t wire_size);
