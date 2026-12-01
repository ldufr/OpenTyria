#pragma once

// The auth server and the game servers it spawns. This used to be `main`; it's
// split in setup and loop so the GUI can run it on a thread.

// Every interface so players on other computers can connect. The routers in
// front of them must forward these ports (and the webgate's) to this computer.
static const char *Server_Addresses[] = {
    "0.0.0.0:6112",
    "0.0.0.0:6113",
};

static const char Server_InternalAddress[] = "127.0.0.1:1337";

// Set by `server --trace-msgs` and `--no-trace-msgs`. -1 uses the setting
// DB_SETTING_TRACE_MESSAGES. `Server_TraceFile` is the file given with
// `--trace-file` and NULL for a new file in the traces folder.
static int         Server_TraceOverride = -1;
static const char *Server_TraceFile;

// Whether DB_SETTING_TRACE_MESSAGES is on. MSGTRACE_DEFAULT_ENABLED if it
// isn't set or can't be read.
bool Server_TraceSettingEnabled(void)
{
    char value[8];
    bool found;
    if (Db_GetSetting(Db_DefaultPath(), DB_SETTING_TRACE_MESSAGES, value, sizeof(value), &found) != 0 || !found) {
        return MSGTRACE_DEFAULT_ENABLED;
    }
    return strcmp(value, "1") == 0;
}

static void Server_StartTrace(void)
{
    bool enabled = Server_TraceOverride >= 0 ? Server_TraceOverride != 0 : Server_TraceSettingEnabled();
    if (enabled) {
        // A failure is logged and the server runs without the trace.
        MsgTrace_Start(Server_TraceFile);
    }
}

typedef struct Server {
    AuthSrv       auth;
    Thread        thread;
    bool volatile keep_running;
    bool          running;
} Server;

// Loads the keys from the database and generates them if there are none yet,
// as the launcher's keys check does.
int Server_LoadKeys(const char *db_path)
{
    DhmKeys keys;
    DhmKeys_Init(&keys);

    bool found;
    int ret = Db_LoadKeys(db_path, &keys, &found);
    if (ret == 0 && !found) {
        log_info("No keys in '%s' yet. Generating %d bits Diffie-Hellman keys...", db_path, DHM_KEY_BITS);
        if ((ret = DhmKeys_Generate(&keys)) == 0 && (ret = Db_SaveKeys(db_path, &keys)) == 0) {
            log_info("Saved new keys to '%s'. Patch Gw.exe with them (`OpenTyria patch-gw Gw.exe`).", db_path);
        }
    }
    if (ret != 0) {
        DhmKeys_Free(&keys);
        return ret;
    }

    mbedtls_mpi_free(&prime_modulus);
    mbedtls_mpi_free(&server_private);
    mbedtls_mpi_init(&prime_modulus);
    mbedtls_mpi_init(&server_private);
    if ((ret = mbedtls_mpi_copy(&prime_modulus, &keys.prime)) != 0 ||
        (ret = mbedtls_mpi_copy(&server_private, &keys.server_private)) != 0) {
        log_error("Failed to copy the keys (ret: %d)", ret);
    }

    DhmKeys_Free(&keys);
    return ret;
}

// `data_dir` is the folder with Gw.dat and/or Gw.snapshot. `public_address`
// is the host name or IPv4 address players outside the local network reach
// this computer on. It may be empty or NULL if it isn't known.
int Server_Setup(Server *server, const char *data_dir, const char *public_address)
{
    int ret;

    memset(server, 0, sizeof(*server));
    server->keep_running = true;

    stbsp_snprintf(GameSrv_DataDir, sizeof(GameSrv_DataDir), "%s", data_dir);
    // The game servers only read the table once it's loaded.
    GmSkills_LoadFromExe(data_dir);

    if ((ret = Server_LoadKeys(Db_DefaultPath())) != 0) {
        return ret;
    }

    if ((ret = AuthSrv_Setup(&server->auth)) != 0) {
        log_error("Failed to initialize a server");
        return ret;
    }

    for (size_t idx = 0; idx < ARRAY_SIZE(Server_Addresses); ++idx) {
        const char *addr = Server_Addresses[idx];
        if (AuthSrv_Bind(&server->auth, addr, strlen(addr)) != ERR_OK) {
            log_error("Failed to bind the address '%s', is another OpenTyria running?", addr);
            AuthSrv_Free(&server->auth);
            return ERR_UNSUCCESSFUL;
        }
    }

    const char *addr = Server_InternalAddress;
    if (AuthSrv_Bind(&server->auth, addr, sizeof(Server_InternalAddress) - 1) != ERR_OK) {
        log_error("Failed to bind the internal address '%s'", addr);
        AuthSrv_Free(&server->auth);
        return ERR_UNSUCCESSFUL;
    }

    if (!parse_addr(&server->auth.internal_address, addr, sizeof(Server_InternalAddress) - 1)) {
        log_error("Failed to parse the internal address '%s'", addr);
        AuthSrv_Free(&server->auth);
        return ERR_UNSUCCESSFUL;
    }

    char host[256];
    uint16_t port = 0;
    if (public_address != NULL && public_address[0] != 0) {
        if (Net_SplitHostPort(public_address, host, sizeof(host), &port) &&
            Net_ResolveIpv4(host, server->auth.public_address.v4.bytes)) {
            server->auth.public_address.af = AddressFamily_V4;
            server->auth.public_address.v4.port = 6112;
            server->auth.has_public_address = true;
            log_info("Players outside the local network are sent to %s", host);
        } else {
            log_warn("Couldn't resolve the server address '%s'. Only players on the local network can play.", public_address);
        }
    }

    Server_StartTrace();
    log_info("Server listening on %s and %s", Server_Addresses[0], Server_Addresses[1]);
    return 0;
}

void Server_Loop(Server *server)
{
    while (server->keep_running) {
        AuthSrv_Update(&server->auth);
    }
}

static void Server_ThreadMain(void *param)
{
    Server_Loop((Server *)param);
}

int Server_Start(Server *server, const char *data_dir, const char *public_address)
{
    int ret;
    if ((ret = Server_Setup(server, data_dir, public_address)) != 0) {
        return ret;
    }

    if ((ret = sys_thread_create(&server->thread, Server_ThreadMain, server)) != 0) {
        log_error("Couldn't start the server thread (err: %d)", ret);
        AuthSrv_Free(&server->auth);
        return ERR_UNSUCCESSFUL;
    }

    server->running = true;
    return 0;
}

// Closes every socket of a server set up with Server_Setup once its loop
// returned so the server can start again. The game servers quit on their own
// once their control connection closes.
void Server_Free(Server *server)
{
    AuthSrv *auth = &server->auth;
    size_t n_objects = stbds_hmlen(auth->objects);
    for (size_t idx = 0; idx < n_objects; ++idx) {
        IoObject *obj = &auth->objects[idx].value;
        switch (obj->type) {
        case IoObjectType_Listener:
            IoSource_free(&obj->listener);
            break;
        case IoObjectType_Connection:
            Connection_Free(&obj->connection);
            break;
        case IoObjectType_AuthConnection:
            AuthConnection_Free(&obj->auth_connection);
            break;
        case IoObjectType_CtrlConnection:
            CtrlConn_Free(&obj->ctrl_connection);
            break;
        default:
            break;
        }
    }

    AuthSrv_Free(auth);
    // The game servers may still send a few messages while they quit. Those
    // aren't recorded.
    MsgTrace_Stop();
    log_info("Server stopped");
}

// Stops the thread of a server started with Server_Start and frees it.
void Server_Stop(Server *server)
{
    if (!server->running) {
        return;
    }

    server->keep_running = false;
    sys_thread_join(&server->thread);
    Server_Free(server);
    server->running = false;
}
