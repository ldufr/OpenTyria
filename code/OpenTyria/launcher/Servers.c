#pragma once

// The Servers panel behind the GUI: this computer's server, the servers added
// from connection details and a background thread that finds the public
// address and the player counts.
//
// The GUI thread loads the list from the database (Servers_Reload) and the
// background thread only works on a copy so it never opens the database while
// it's being reset or restored.

// How often the player counts are asked for. The webgate answers each
// address once per WEBGATE_PLAYERS_INTERVAL_MS anyway.
#define SERVERS_REFRESH_MS        (60 * 1000)
// How often the public address is looked up again once known.
#define SERVERS_PUBLIC_REFRESH_MS (30 * 60 * 1000)
#define SERVERS_TICK_MS           200
#define SERVERS_PUBLIC_IP_HOST    "api.ipify.org"
#define SERVERS_DETAILS_MAX       DHM_KEYS_FILE_MAX

typedef struct ServersEntry {
    DbServer server;
    bool     online;
    int      players;
} ServersEntry;

typedef struct Servers {
    // Guards everything below but `thread`, `stop` and `refresh`.
    Mutex         mutex;
    Thread        thread;
    bool          thread_started;
    bool volatile stop;
    bool volatile refresh;

    bool          loaded;
    unsigned      revision;
    char          local_name[LAUNCHER_SERVER_NAME_MAX];
    char          local_address[LAUNCHER_SERVER_ADDRESS_MAX];
    char          login_message[LAUNCHER_LOGIN_MESSAGE_MAX];
    bool          always_show_login_message;
    char          public_address[64];
    ServersEntry  entries[LAUNCHER_SERVERS_MAX];
    size_t        count;
} Servers;

static Servers g_Servers;

static void Servers_Trim(const char *input, char *result, size_t size)
{
    while (*input == ' ' || *input == '\t' || *input == '\r' || *input == '\n') {
        ++input;
    }
    size_t len = strlen(input);
    while (len != 0 && (input[len - 1] == ' ' || input[len - 1] == '\t' || input[len - 1] == '\r' || input[len - 1] == '\n')) {
        --len;
    }
    if (size <= len) {
        len = size - 1;
    }
    memcpy(result, input, len);
    result[len] = 0;
}

// A host name or IPv4 address. Ports aren't supported: Guild Wars always
// uses 6112 and the webgate 6601.
static bool Servers_IsValidAddress(const char *address)
{
    if (address[0] == 0) {
        return false;
    }
    for (const char *c = address; *c != 0; ++c) {
        bool ok = ('a' <= *c && *c <= 'z') || ('A' <= *c && *c <= 'Z') || ('0' <= *c && *c <= '9') || *c == '.' || *c == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

static void Servers_GetLocalAddress(char *result, size_t size)
{
    sys_mutex_lock(&g_Servers.mutex);
    stbsp_snprintf(result, (int)size, "%s", g_Servers.local_address[0] ? g_Servers.local_address : g_Servers.public_address);
    sys_mutex_unlock(&g_Servers.mutex);
}

// Reads `"players":N` out of the webgate's reply.
static bool Servers_ParsePlayers(const char *body, int *result)
{
    const char *key = strstr(body, "\"players\"");
    if (key == NULL) {
        return false;
    }
    const char *colon = strchr(key, ':');
    if (colon == NULL) {
        return false;
    }
    char *end;
    long value = strtol(colon + 1, &end, 10);
    if (end == colon + 1 || value < 0 || INT32_MAX < value) {
        return false;
    }
    *result = (int)value;
    return true;
}

static void Servers_LookupPublicAddress(void)
{
    HttpResponse response;
    if (Http_Get(SERVERS_PUBLIC_IP_HOST, 80, "/", &response) != 0 || response.status != 200) {
        log_debug("Couldn't look up the public address with %s", SERVERS_PUBLIC_IP_HOST);
        return;
    }

    char address[64];
    Servers_Trim(response.body, address, sizeof(address));
    unsigned a, b, c, d;
    char extra;
    if (sscanf(address, "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) != 4 || 255 < a || 255 < b || 255 < c || 255 < d) {
        log_debug("%s answered '%s' which isn't an IPv4 address", SERVERS_PUBLIC_IP_HOST, address);
        return;
    }

    sys_mutex_lock(&g_Servers.mutex);
    bool changed = strcmp(g_Servers.public_address, address) != 0;
    stbsp_snprintf(g_Servers.public_address, sizeof(g_Servers.public_address), "%s", address);
    sys_mutex_unlock(&g_Servers.mutex);
    if (changed) {
        log_info("Public address: %s", address);
    }
}

static void Servers_Update(uint64_t *next_public_lookup)
{
    struct { int64_t id; char host[LAUNCHER_SERVER_ADDRESS_MAX]; } targets[LAUNCHER_SERVERS_MAX];
    size_t count;
    bool lookup_public;

    sys_mutex_lock(&g_Servers.mutex);
    count = g_Servers.count;
    for (size_t idx = 0; idx < count; ++idx) {
        targets[idx].id = g_Servers.entries[idx].server.id;
        stbsp_snprintf(targets[idx].host, sizeof(targets[idx].host), "%s", g_Servers.entries[idx].server.address);
    }
    lookup_public = g_Servers.local_address[0] == 0 &&
        (g_Servers.public_address[0] == 0 || *next_public_lookup <= sys_get_monotonic_time_ms());
    sys_mutex_unlock(&g_Servers.mutex);

    if (lookup_public) {
        Servers_LookupPublicAddress();
        *next_public_lookup = sys_get_monotonic_time_ms() + SERVERS_PUBLIC_REFRESH_MS;
    }

    for (size_t idx = 0; idx < count && !g_Servers.stop; ++idx) {
        HttpResponse response;
        bool answered = Http_Get(targets[idx].host, WEBGATE_DEFAULT_PORT, "/api/players", &response) == 0;
        int players = 0;
        bool online = answered && response.status == 200 && Servers_ParsePlayers(response.body, &players);
        // Asked too soon (for example by another launcher behind the same
        // router): keep what is known.
        bool keep = answered && response.status == 429;

        sys_mutex_lock(&g_Servers.mutex);
        for (size_t entry_idx = 0; entry_idx < g_Servers.count; ++entry_idx) {
            ServersEntry *entry = &g_Servers.entries[entry_idx];
            if (entry->server.id == targets[idx].id) {
                if (keep) {
                    entry->online = true;
                } else {
                    entry->online = online;
                    entry->players = players;
                }
                break;
            }
        }
        sys_mutex_unlock(&g_Servers.mutex);
    }
}

static void Servers_ThreadMain(void *param)
{
    UNREFERENCED_PARAMETER(param);
    uint64_t next_update = 0;
    uint64_t next_public_lookup = 0;
    while (!g_Servers.stop) {
        sys_mutex_lock(&g_Servers.mutex);
        bool loaded = g_Servers.loaded;
        sys_mutex_unlock(&g_Servers.mutex);

        uint64_t now = sys_get_monotonic_time_ms();
        if (loaded && (g_Servers.refresh || next_update <= now)) {
            g_Servers.refresh = false;
            next_update = now + SERVERS_REFRESH_MS;
            Servers_Update(&next_public_lookup);
        }
        sys_sleep_ms(SERVERS_TICK_MS);
    }
}

static void Servers_Init(void)
{
    sys_mutex_init(&g_Servers.mutex);
    stbsp_snprintf(g_Servers.local_name, sizeof(g_Servers.local_name), "%s", LAUNCHER_DEFAULT_SERVER_NAME);
    if (sys_thread_create(&g_Servers.thread, Servers_ThreadMain, NULL) == 0) {
        g_Servers.thread_started = true;
    } else {
        log_warn("Couldn't start the thread looking up the servers");
    }
}

static void Servers_Shutdown(void)
{
    if (g_Servers.thread_started) {
        g_Servers.stop = true;
        sys_thread_join(&g_Servers.thread);
        g_Servers.thread_started = false;
    }
}

// Loads the local server's settings and the other servers from the database.
static void Servers_Reload(void)
{
    char name[LAUNCHER_SERVER_NAME_MAX] = {0};
    char address[LAUNCHER_SERVER_ADDRESS_MAX] = {0};
    bool found;
    if (Db_GetSetting(Db_DefaultPath(), DB_SETTING_SERVER_NAME, name, sizeof(name), &found) != 0 || !found || name[0] == 0) {
        stbsp_snprintf(name, sizeof(name), "%s", LAUNCHER_DEFAULT_SERVER_NAME);
    }
    if (Db_GetSetting(Db_DefaultPath(), DB_SETTING_SERVER_ADDRESS, address, sizeof(address), &found) != 0 || !found) {
        address[0] = 0;
    }

    char *message = calloc(1, LAUNCHER_LOGIN_MESSAGE_MAX);
    if (message != NULL && (Db_GetSetting(Db_DefaultPath(), DB_SETTING_LOGIN_MESSAGE, message, LAUNCHER_LOGIN_MESSAGE_MAX, &found) != 0 || !found)) {
        message[0] = 0;
    }
    char always[8] = {0};
    if (Db_GetSetting(Db_DefaultPath(), DB_SETTING_ALWAYS_SHOW_LOGIN_MESSAGE, always, sizeof(always), &found) != 0 || !found) {
        always[0] = 0;
    }

    DbServerArray list = {0};
    if (Db_ListServers(Db_DefaultPath(), &list) != 0) {
        array_clear(&list);
    }

    sys_mutex_lock(&g_Servers.mutex);
    stbsp_snprintf(g_Servers.local_name, sizeof(g_Servers.local_name), "%s", name);
    stbsp_snprintf(g_Servers.local_address, sizeof(g_Servers.local_address), "%s", address);
    stbsp_snprintf(g_Servers.login_message, sizeof(g_Servers.login_message), "%s", message ? message : "");
    g_Servers.always_show_login_message = strcmp(always, "1") == 0;
    free(message);

    ServersEntry *entries = malloc(sizeof(g_Servers.entries));
    if (entries != NULL) {
        size_t count = min_size_t(list.len, ARRAY_SIZE(g_Servers.entries));
        for (size_t idx = 0; idx < count; ++idx) {
            ServersEntry *entry = &entries[idx];
            entry->server = list.ptr[idx];
            entry->online = false;
            entry->players = 0;
            // Keep the counts already known.
            for (size_t old = 0; old < g_Servers.count; ++old) {
                if (g_Servers.entries[old].server.id == entry->server.id) {
                    entry->online = g_Servers.entries[old].online;
                    entry->players = g_Servers.entries[old].players;
                    break;
                }
            }
        }
        memcpy(g_Servers.entries, entries, count * sizeof(*entries));
        g_Servers.count = count;
        free(entries);
    }
    g_Servers.loaded = true;
    g_Servers.revision += 1;
    sys_mutex_unlock(&g_Servers.mutex);

    array_free(&list);
}

size_t Launcher_GetServers(LauncherServer *result, size_t max)
{
    if (max == 0) {
        return 0;
    }

    sys_mutex_lock(&g_Servers.mutex);
    LauncherServer *local = &result[0];
    memset(local, 0, sizeof(*local));
    stbsp_snprintf(local->name, sizeof(local->name), "%s", g_Servers.local_name);
    stbsp_snprintf(local->address, sizeof(local->address), "%s", g_Servers.local_address);
    local->online = g_Launcher.running;
    local->players = g_Launcher.running ? (int)g_Launcher.server.auth.player_count : 0;

    size_t count = 1;
    for (size_t idx = 0; idx < g_Servers.count && count < max; ++idx, ++count) {
        const ServersEntry *entry = &g_Servers.entries[idx];
        LauncherServer *dst = &result[count];
        memset(dst, 0, sizeof(*dst));
        dst->id = entry->server.id;
        stbsp_snprintf(dst->name, sizeof(dst->name), "%s", entry->server.name);
        stbsp_snprintf(dst->address, sizeof(dst->address), "%s", entry->server.address);
        dst->online = entry->online;
        dst->players = entry->players;
    }
    sys_mutex_unlock(&g_Servers.mutex);
    return count;
}

unsigned Launcher_GetServersRevision(void)
{
    sys_mutex_lock(&g_Servers.mutex);
    unsigned revision = g_Servers.revision;
    sys_mutex_unlock(&g_Servers.mutex);
    return revision;
}

void Launcher_RefreshServers(void)
{
    g_Servers.refresh = true;
}

bool Launcher_GetPublicAddress(char *result, size_t size)
{
    sys_mutex_lock(&g_Servers.mutex);
    bool found = g_Servers.public_address[0] != 0;
    stbsp_snprintf(result, (int)size, "%s", g_Servers.public_address);
    sys_mutex_unlock(&g_Servers.mutex);
    return found;
}

int Launcher_SetLocalServer(const char *name, const char *address)
{
    Launcher_BeginAction();

    char clean_name[LAUNCHER_SERVER_NAME_MAX], clean_address[LAUNCHER_SERVER_ADDRESS_MAX];
    Servers_Trim(name, clean_name, sizeof(clean_name));
    Servers_Trim(address, clean_address, sizeof(clean_address));
    if (clean_name[0] == 0) {
        stbsp_snprintf(clean_name, sizeof(clean_name), "%s", LAUNCHER_DEFAULT_SERVER_NAME);
    }

    int ret = 0;
    if (clean_address[0] != 0 && !Servers_IsValidAddress(clean_address)) {
        log_error("'%s' isn't a host name or IPv4 address (leave it empty to use the public address)", clean_address);
        ret = ERR_UNSUCCESSFUL;
    } else {
        const char *keys[] = { DB_SETTING_SERVER_NAME, DB_SETTING_SERVER_ADDRESS };
        const char *values[] = { clean_name, clean_address };
        ret = Db_SetSettings(Db_DefaultPath(), keys, values, ARRAY_SIZE(keys));
    }

    if (ret == 0) {
        bool had_address;
        sys_mutex_lock(&g_Servers.mutex);
        had_address = g_Servers.local_address[0] != 0;
        stbsp_snprintf(g_Servers.local_name, sizeof(g_Servers.local_name), "%s", clean_name);
        stbsp_snprintf(g_Servers.local_address, sizeof(g_Servers.local_address), "%s", clean_address);
        sys_mutex_unlock(&g_Servers.mutex);
        if (had_address && clean_address[0] == 0) {
            Launcher_RefreshServers();
        }
    }

    Launcher_EndAction();
    return ret;
}

void Launcher_GetLoginMessage(char *result, size_t size)
{
    sys_mutex_lock(&g_Servers.mutex);
    stbsp_snprintf(result, (int)size, "%s", g_Servers.login_message);
    sys_mutex_unlock(&g_Servers.mutex);
}

int Launcher_SetLoginMessage(const char *message)
{
    Launcher_BeginAction();
    char *clean = malloc(LAUNCHER_LOGIN_MESSAGE_MAX);
    if (clean == NULL) {
        log_error("Out of memory saving the login message");
        Launcher_EndAction();
        return ERR_UNSUCCESSFUL;
    }

    // "\r\n" and "\r" become "\n" and the space at the end is dropped.
    size_t len = 0;
    for (const char *c = message; *c != 0; ++c) {
        char ch = *c;
        if (ch == '\r') {
            if (c[1] == '\n') {
                continue;
            }
            ch = '\n';
        }
        if (len + 1 >= LAUNCHER_LOGIN_MESSAGE_MAX) {
            log_error("The login message is longer than %d bytes", LAUNCHER_LOGIN_MESSAGE_MAX - 1);
            free(clean);
            Launcher_EndAction();
            return ERR_UNSUCCESSFUL;
        }
        clean[len++] = ch;
    }
    while (len != 0 && (clean[len - 1] == ' ' || clean[len - 1] == '\t' || clean[len - 1] == '\n')) {
        --len;
    }
    clean[len] = 0;

    int ret = Db_SetSetting(Db_DefaultPath(), DB_SETTING_LOGIN_MESSAGE, clean);
    if (ret == 0) {
        sys_mutex_lock(&g_Servers.mutex);
        stbsp_snprintf(g_Servers.login_message, sizeof(g_Servers.login_message), "%s", clean);
        sys_mutex_unlock(&g_Servers.mutex);
    }
    Launcher_EndAction();

    free(clean);
    return ret;
}

bool Launcher_GetAlwaysShowLoginMessage(void)
{
    sys_mutex_lock(&g_Servers.mutex);
    bool always = g_Servers.always_show_login_message;
    sys_mutex_unlock(&g_Servers.mutex);
    return always;
}

int Launcher_SetAlwaysShowLoginMessage(bool always)
{
    Launcher_BeginAction();
    int ret = Db_SetSetting(Db_DefaultPath(), DB_SETTING_ALWAYS_SHOW_LOGIN_MESSAGE, always ? "1" : "0");
    if (ret == 0) {
        sys_mutex_lock(&g_Servers.mutex);
        g_Servers.always_show_login_message = always;
        sys_mutex_unlock(&g_Servers.mutex);
    }
    Launcher_EndAction();
    return ret;
}

bool Launcher_GetConnectionDetails(char *result, size_t size)
{
    char keys[DHM_KEYS_TEXT_MAX];
    if (!Launcher_GetClientKeys(keys, sizeof(keys))) {
        return false;
    }

    char name[LAUNCHER_SERVER_NAME_MAX];
    sys_mutex_lock(&g_Servers.mutex);
    stbsp_snprintf(name, sizeof(name), "%s", g_Servers.local_name);
    sys_mutex_unlock(&g_Servers.mutex);

    char address[LAUNCHER_SERVER_ADDRESS_MAX];
    Servers_GetLocalAddress(address, sizeof(address));
    if (address[0] == 0) {
        return false;
    }

    int written = stbsp_snprintf(
        result, (int)size,
        "# OpenTyria server. Paste this in Servers > Add server.\n"
        "%-14s = %s\n"
        "%-14s = %s\n"
        "%s",
        "name", name, "address", address, keys);
    return 0 < written && (size_t)written < size;
}

// Finds `key = value` in `text` and copies the trimmed value. Lines starting
// with '#' are comments.
static bool Servers_DetailsValue(const char *text, const char *key, char *result, size_t size)
{
    size_t key_len = strlen(key);
    const char *line = text;
    while (line != NULL && *line != 0) {
        const char *next = strchr(line, '\n');
        size_t line_len = next ? (size_t)(next - line) : strlen(line);
        const char *start = line;
        while (start < line + line_len && (*start == ' ' || *start == '\t')) {
            ++start;
        }
        if (*start != '#' && (size_t)(line + line_len - start) > key_len && strncmp(start, key, key_len) == 0) {
            const char *after = start + key_len;
            while (after < line + line_len && (*after == ' ' || *after == '\t')) {
                ++after;
            }
            if (after < line + line_len && *after == '=') {
                char value[LAUNCHER_SERVER_ADDRESS_MAX];
                size_t value_len = min_size_t((size_t)(line + line_len - after - 1), sizeof(value) - 1);
                memcpy(value, after + 1, value_len);
                value[value_len] = 0;
                Servers_Trim(value, result, size);
                return true;
            }
        }
        line = next ? next + 1 : NULL;
    }
    return false;
}

int Launcher_AddServer(const char *details)
{
    Launcher_BeginAction();
    int ret = ERR_UNSUCCESSFUL;

    DhmKeys keys;
    DhmKeys_Init(&keys);
    char *copy = NULL;
    DbServer server = {0};
    char ignored[8];

    if (details == NULL || strlen(details) >= SERVERS_DETAILS_MAX) {
        log_error("That isn't what Copy connection details copies");
        goto cleanup;
    }
    if (Servers_DetailsValue(details, "server_private", ignored, sizeof(ignored))) {
        log_error("Those are a server's private keys. Only paste what Copy connection details copies.");
        goto cleanup;
    }

    if (!Servers_DetailsValue(details, "address", server.address, sizeof(server.address)) || server.address[0] == 0) {
        log_error("The connection details have no address");
        goto cleanup;
    }
    if (!Servers_IsValidAddress(server.address)) {
        log_error("The address '%s' isn't a host name or IPv4 address", server.address);
        goto cleanup;
    }
    if (!Servers_DetailsValue(details, "name", server.name, sizeof(server.name)) || server.name[0] == 0) {
        stbsp_snprintf(server.name, sizeof(server.name), "%s", server.address);
    }

    // DhmKeys_Parse writes into the text.
    if ((copy = malloc(strlen(details) + 1)) == NULL) {
        ret = ERR_OUT_OF_MEMORY;
        goto cleanup;
    }
    strcpy(copy, details);
    if (DhmKeys_Parse(&keys, copy, "the connection details", false, false) != 0) {
        goto cleanup;
    }
    if (DhmKeys_ToDecimal(&keys.generator, server.generator, sizeof(server.generator)) != 0 ||
        DhmKeys_ToDecimal(&keys.prime, server.prime, sizeof(server.prime)) != 0 ||
        DhmKeys_ToDecimal(&keys.server_public, server.server_public, sizeof(server.server_public)) != 0) {
        log_error("The keys in the connection details are too big");
        goto cleanup;
    }

    sys_mutex_lock(&g_Servers.mutex);
    bool full = ARRAY_SIZE(g_Servers.entries) <= g_Servers.count;
    sys_mutex_unlock(&g_Servers.mutex);
    if (full) {
        log_error("There can't be more than %d servers. Remove one first.", LAUNCHER_SERVERS_MAX);
        goto cleanup;
    }

    if ((ret = Db_AddServer(Db_DefaultPath(), &server)) == 0) {
        log_info("Added the server '%s' (%s)", server.name, server.address);
        Servers_Reload();
        Launcher_RefreshServers();
    }

cleanup:
    free(copy);
    DhmKeys_Free(&keys);
    Launcher_EndAction();
    return ret;
}

int Launcher_RemoveServer(int64_t id)
{
    Launcher_BeginAction();
    int ret = Db_DeleteServer(Db_DefaultPath(), id);
    if (ret == 0) {
        Servers_Reload();
    }
    Launcher_EndAction();
    return ret;
}

int Launcher_ConnectServer(int64_t id)
{
    Launcher *launcher = &g_Launcher;
    Launcher_BeginAction();
    int ret = ERR_UNSUCCESSFUL;

    DhmKeys keys;
    DhmKeys_Init(&keys);

    LauncherCheckStatus folder;
    Launcher_GetCheckStatus(LauncherCheck_DataFolder, &folder);
    if (launcher->task != LauncherTask_None) {
        log_error("Wait for the checks to finish");
        goto cleanup;
    }
    if (folder.state != LauncherCheckState_Passed) {
        log_error("Set the Guild Wars data folder in the settings first");
        goto cleanup;
    }

    DbServer server;
    bool found = false;
    sys_mutex_lock(&g_Servers.mutex);
    for (size_t idx = 0; idx < g_Servers.count; ++idx) {
        if (g_Servers.entries[idx].server.id == id) {
            server = g_Servers.entries[idx].server;
            found = true;
            break;
        }
    }
    sys_mutex_unlock(&g_Servers.mutex);
    if (!found) {
        log_error("That server was removed");
        goto cleanup;
    }

    if (mbedtls_mpi_read_string(&keys.generator, 10, server.generator) != 0 ||
        mbedtls_mpi_read_string(&keys.prime, 10, server.prime) != 0 ||
        mbedtls_mpi_read_string(&keys.server_public, 10, server.server_public) != 0 ||
        DhmKeys_Validate(&keys, false, server.name, false) != 0) {
        log_error("The keys saved for '%s' are invalid. Remove the server and add it again.", server.name);
        goto cleanup;
    }

    log_info("Connecting to '%s' (%s)", server.name, server.address);
    if ((ret = Launcher_PatchWith(LAUNCHER_REMOTE_EXE, &keys)) == 0) {
        ret = Launcher_SpawnClient(launcher->data_dir, LAUNCHER_REMOTE_EXE, server.address);
    }

cleanup:
    DhmKeys_Free(&keys);
    Launcher_EndAction();
    return ret;
}
