#pragma once

// The background thread behind the GUI (see Mapper.h) and `Mapper replay`.
//
// The messages of the trace go to the map the client is on. INSTANCE_LOAD_HEAD
// starts loading a map. The messages that follow are held until
// INSTANCE_LOAD_INFO or MAP_UPDATE_CURRENT tells the map id. They then go to
// that map like everything after them until the next INSTANCE_LOAD_HEAD. A
// MAP_UPDATE_CURRENT for another map doesn't move them: the instance is the
// map INSTANCE_LOAD_INFO named. The Nightfall intro for example is an instance
// of map 514 that shows map 490 and plays a cinematic before it sends the
// player to 490. Only the map the client is on is kept in memory. The others
// are saved when the client leaves them and only their summary stays.

// How often the tracer is looked for and how long Gw.exe has to run before
// the mapper attaches (the client is still starting before that).
#define MAPPER_FIND_CLIENT_MS 2000
#define MAPPER_CLIENT_AGE_MS  10000
#define MAPPER_RETRY_MS       10000
#define MAPPER_PUBLISH_MS     1000
// How much of the trace is read at a time.
#define MAPPER_READ_CHUNK     (1024 * 1024)

typedef struct MapperCached {
    MapperMapInfo info;
    // An stb_ds array.
    MapperNeed   *needs;
    uint64_t      last_save_ms;
    uint64_t      last_new_ms;
} MapperCached;

// What a map still needs in the published state.
typedef struct MapperNeedList {
    uint32_t    map_id;
    MapperNeed *needs;
} MapperNeedList;

typedef struct MapperState {
    Mutex             mutex;
    bool              mutex_ready;
    MapperSnapshot   *published;
    // What every recorded map still needs. Under the mutex.
    MapperNeedList   *published_needs;
    // Requests from the GUI. Under the mutex.
    bool              auto_attach;
    bool              detach_requested;
    bool              save_requested;
    bool              stop_requested;
    Thread            thread;
    bool              thread_running;

    // Only used by the background thread or `replay`.
    char              out_dir[1024];
    MapperMap        *current;
    MapperCached     *cached;
    // Every map of GmMaps.h with its id and name.
    MapperMapInfo    *known;
    bool              loading;
    // INSTANCE_LOAD_INFO of the current instance named its map.
    bool              instance_has_map;
    char            **pending;
    uint64_t          messages;
    char              activity[256];
    MapperSnapshot   *work;
    // The last things the player did with the most recent first and when.
    uint32_t          n_actions;
    MapperAction      actions[MAPPER_MAX_ACTIONS];
    uint64_t          action_ms[MAPPER_MAX_ACTIONS];

    MapperChild       child;
    MapperTracerState tracer;
    char              tracer_text[512];
    char              last_error[512];
    uint32_t          client_pid;
    uint64_t          client_seen_ms;
    // A client the tracer refused (a patched one). It isn't tried again.
    uint32_t          refused_pid;
    uint64_t          next_find_ms;

    // The walkable areas read so far (Mapper_GetShape) and the one the window
    // asks for next. Under the mutex.
    MapperShape     **shapes;
    uint32_t          shape_request;

    FILE             *tail;
    // The trace of the running tracer. Empty once it stopped.
    char              tail_path[1024];
    // The last trace for the window.
    char              shown_path[1024];
    char             *tail_line;
} MapperState;

static MapperState g_Mapper;

static void Mapper_Log(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    stbsp_vsnprintf(g_Mapper.activity, sizeof(g_Mapper.activity), fmt, args);
    va_end(args);
}

static MapperCached* Mapper_FindCached(uint32_t map_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(g_Mapper.cached); ++idx) {
        if (g_Mapper.cached[idx].info.map_id == map_id) {
            return &g_Mapper.cached[idx];
        }
    }
    return NULL;
}

// Keeps the summary of a map that isn't in memory.
static void Mapper_Cache(MapperMap *map, uint64_t now_ms)
{
    MapperCached *cached = Mapper_FindCached(map->map_id);
    if (cached == NULL) {
        MapperCached entry = {0};
        stbds_arrput(g_Mapper.cached, entry);
        cached = &stbds_arrlast(g_Mapper.cached);
    }
    // The player isn't there so the distances mean nothing.
    map->has_player_pos = false;
    stbds_arrfree(cached->needs);
    Mapper_BuildInfo(map, false, now_ms, &cached->info, &cached->needs);
    cached->last_save_ms = map->last_save_ms;
    cached->last_new_ms = map->last_new_ms;
}

static void Mapper_SaveCurrent(uint64_t now_ms, bool force)
{
    MapperMap *map = g_Mapper.current;
    if (map == NULL) {
        return;
    }
    if (map->trace != NULL) {
        fflush(map->trace);
    }
    bool changed = Mapper_Changes(map) != map->saved_changes;
    bool due = map->last_save_ms == 0 || now_ms - map->last_save_ms >= MAPPER_SAVE_INTERVAL_MS;
    if (changed && (force || due)) {
        Mapper_SaveMap(map, g_Mapper.out_dir, now_ms);
    }
}

static void Mapper_LeaveMap(uint64_t now_ms)
{
    MapperMap *map = g_Mapper.current;
    if (map == NULL) {
        return;
    }
    Mapper_FinishDialog(map);
    Mapper_SaveCurrent(now_ms, true);
    Mapper_Cache(map, now_ms);
    Mapper_FreeMap(map);
    g_Mapper.current = NULL;
}

static void Mapper_Publish(uint64_t now_ms);

static void Mapper_EnterMap(uint32_t map_id, uint64_t now_ms)
{
    if (g_Mapper.current != NULL && g_Mapper.current->map_id == map_id) {
        return;
    }
    Mapper_LeaveMap(now_ms);
    Mapper_Log("Reading what was recorded on map %u before", (unsigned)map_id);
    Mapper_Publish(now_ms);
    g_Mapper.current = Mapper_LoadMap(map_id, g_Mapper.out_dir, false);
    if (g_Mapper.current == NULL) {
        Mapper_Log("Out of memory");
        return;
    }
    // What was recorded before is read. What comes now is the player's.
    g_Mapper.current->live = true;
    // The map is in memory so its summary is built from it from now on.
    for (size_t idx = 0; idx < stbds_arrlenu(g_Mapper.cached); ++idx) {
        if (g_Mapper.cached[idx].info.map_id == map_id) {
            stbds_arrfree(g_Mapper.cached[idx].needs);
            stbds_arrdel(g_Mapper.cached, idx);
            break;
        }
    }
    Mapper_Log("Recording map %u", (unsigned)map_id);
}

// Adds an action at the front. The same action again only moves to the front
// so clicking an NPC a few times doesn't push everything else out.
static void Mapper_PushAction(const MapperAction *action, uint64_t now_ms)
{
    uint32_t count = g_Mapper.n_actions;
    uint32_t found = count;
    for (uint32_t idx = 0; idx < count; ++idx) {
        if (g_Mapper.actions[idx].map_id == action->map_id && strcmp(g_Mapper.actions[idx].text, action->text) == 0) {
            found = idx;
            break;
        }
    }
    bool needed = action->needed || (found < count && g_Mapper.actions[found].needed);
    uint32_t shift = found < count ? found : min_u32(count, MAPPER_MAX_ACTIONS - 1);
    memmove(&g_Mapper.actions[1], &g_Mapper.actions[0], shift * sizeof(g_Mapper.actions[0]));
    memmove(&g_Mapper.action_ms[1], &g_Mapper.action_ms[0], shift * sizeof(g_Mapper.action_ms[0]));
    g_Mapper.actions[0] = *action;
    g_Mapper.actions[0].needed = needed;
    g_Mapper.action_ms[0] = now_ms;
    if (found == count && count < MAPPER_MAX_ACTIONS) {
        ++g_Mapper.n_actions;
    }
}

// Hands a line to the current map and adds it to the map's trace.
static void Mapper_FeedCurrent(const char *line, size_t len, uint64_t now_ms)
{
    MapperMap *map = g_Mapper.current;
    if (map->trace != NULL) {
        fwrite(line, 1, len, map->trace);
        fputc('\n', map->trace);
    }
    uint64_t before = Mapper_Changes(map);
    Mapper_FeedLine(map, line, len);
    if (Mapper_Changes(map) != before) {
        map->last_new_ms = now_ms;
    }
    for (size_t idx = 0; idx < stbds_arrlenu(map->actions); ++idx) {
        Mapper_PushAction(&map->actions[idx], now_ms);
    }
    stbds_arrsetlen(map->actions, 0);
}

// Whether `line` holds `text`.
static bool Mapper_LineHas(const char *line, size_t len, const char *text)
{
    size_t n = strlen(text);
    for (size_t idx = 0; idx + n <= len; ++idx) {
        if (line[idx] == text[0] && memcmp(line + idx, text, n) == 0) {
            return true;
        }
    }
    return false;
}

static bool Mapper_JsonFloat(const JsonValue *value, float *result)
{
    if (value == NULL || value->type != JsonType_Number) {
        return false;
    }
    *result = value->is_int ? (float)value->i : (float)value->d;
    return true;
}

// A `player_pos` line of the tracer (see `--player-pos` in
// rt_trace_packets.c). It's not a message so the map's trace doesn't keep it.
static bool Mapper_ProcessPlayerPos(const char *line, size_t len)
{
    if (!Mapper_LineHas(line, len, "\"hook\":\"player_pos\"")) {
        return false;
    }
    JsonArena arena;
    JsonValue msg;
    bool ok;
    if (!GenPop_ParseLine(line, len, &arena, &msg, &ok)) {
        return true;
    }
    float x, y;
    // The client's agents are those of the previous map while one loads.
    if (ok && !g_Mapper.loading && g_Mapper.current != NULL &&
        Json_StrEq(Json_Get(&msg, "hook"), "player_pos") &&
        Mapper_JsonFloat(Json_Get(&msg, "x"), &x) && Mapper_JsonFloat(Json_Get(&msg, "y"), &y)) {
        Mapper_SetPlayerPos(g_Mapper.current, x, y);
    }
    JsonArena_Free(&arena);
    return true;
}

static void Mapper_FreePending(void)
{
    for (size_t idx = 0; idx < stbds_arrlenu(g_Mapper.pending); ++idx) {
        free(g_Mapper.pending[idx]);
    }
    stbds_arrfree(g_Mapper.pending);
}

// Finds the header and the first fields of a line without keeping it. Returns
// false for a line that isn't a game message.
static bool Mapper_Peek(const char *line, size_t len, bool *from_server, int64_t *header, int64_t *fields, size_t n_fields)
{
    JsonArena arena;
    JsonValue msg;
    bool ok;
    if (!GenPop_ParseLine(line, len, &arena, &msg, &ok)) {
        return false;
    }
    bool result = false;
    if (ok && Json_StrEq(Json_Get(&msg, "channel"), "game")) {
        bool recv = Json_StrEq(Json_Get(&msg, "hook"), "recv");
        bool send = Json_StrEq(Json_Get(&msg, "hook"), "send");
        JsonValue *value = Json_Get(&msg, "header");
        if ((recv || send) && value != NULL && value->type == JsonType_Number) {
            *from_server = recv;
            *header = value->is_int ? value->i : (int64_t)value->d;
            JsonValue *list = Json_Get(&msg, "fields");
            for (size_t idx = 0; idx < n_fields; ++idx) {
                fields[idx] = -1;
                if (list != NULL && list->type == JsonType_Array && idx < list->count) {
                    JsonValue *v = Json_Get(&list->items[idx], "v");
                    if (v != NULL && v->type == JsonType_Number) {
                        fields[idx] = v->is_int ? v->i : (int64_t)v->d;
                    }
                }
            }
            result = true;
        }
    }
    JsonArena_Free(&arena);
    return result;
}

// One line of the trace. See the top of the file.
static void Mapper_ProcessLine(const char *line, size_t len, uint64_t now_ms)
{
    if (Mapper_ProcessPlayerPos(line, len)) {
        return;
    }
    bool from_server;
    int64_t header, fields[2];
    if (!Mapper_Peek(line, len, &from_server, &header, fields, ARRAY_SIZE(fields))) {
        return;
    }
    ++g_Mapper.messages;

    int64_t map_id = -1;
    if (from_server && header == 410) { // INSTANCE_LOAD_INFO
        map_id = fields[1];
    } else if (from_server && header == 153) { // MAP_UPDATE_CURRENT
        map_id = fields[0];
    }
    // An id that isn't in GmMaps.h is recorded too so it can be added.
    if (map_id == 0 || map_id > MAPPER_MAX_MAP_ID) {
        map_id = -1;
    }

    if (from_server && header == 380) { // INSTANCE_LOAD_HEAD
        if (g_Mapper.current != NULL) {
            Mapper_FinishDialog(g_Mapper.current);
            Mapper_SaveCurrent(now_ms, true);
        }
        Mapper_FreePending();
        g_Mapper.loading = true;
        g_Mapper.instance_has_map = false;
        Mapper_Log("Loading a map");
    }
    if (from_server && header == 410 && map_id >= 0) {
        g_Mapper.instance_has_map = true;
    }

    if (g_Mapper.loading) {
        char *copy = malloc(len + 1);
        if (copy != NULL) {
            memcpy(copy, line, len);
            copy[len] = 0;
            stbds_arrput(g_Mapper.pending, copy);
        }
        if (map_id >= 0) {
            g_Mapper.loading = false;
            Mapper_EnterMap((uint32_t)map_id, now_ms);
            if (g_Mapper.current != NULL) {
                Mapper_Log("Recording map %u", (unsigned)map_id);
                for (size_t idx = 0; idx < stbds_arrlenu(g_Mapper.pending); ++idx) {
                    Mapper_FeedCurrent(g_Mapper.pending[idx], strlen(g_Mapper.pending[idx]), now_ms);
                }
            }
            Mapper_FreePending();
        } else if (stbds_arrlenu(g_Mapper.pending) > MAPPER_MAX_PENDING_LINES) {
            g_Mapper.loading = false;
            Mapper_FreePending();
            Mapper_LeaveMap(now_ms);
            Mapper_Log("A map loaded without its id. Waiting for the next one.");
        }
        return;
    }

    // The map changed without loading an instance that names its map
    // (character creation does that).
    if (map_id >= 0 && header == 153 && !g_Mapper.instance_has_map &&
        (g_Mapper.current == NULL || g_Mapper.current->map_id != (uint32_t)map_id)) {
        Mapper_EnterMap((uint32_t)map_id, now_ms);
    }
    if (g_Mapper.current != NULL) {
        Mapper_FeedCurrent(line, len, now_ms);
    }
}

// ---------------------------------------------------------------------------
// The snapshot

static int Mapper_CompareIds(const void *left, const void *right);

// Every map of GmMaps.h but MapId_None by map id.
static void Mapper_InitKnownMaps(void)
{
    static const uint32_t ids[] = {
        #define X(name, val) val,
        MapIdDefs
        #undef X
    };
    for (size_t idx = 0; idx < ARRAY_SIZE(ids) && stbds_arrlenu(g_Mapper.known) < MAPPER_MAX_MAPS; ++idx) {
        if (ids[idx] == MapId_None) {
            continue;
        }
        MapperMapInfo info = {0};
        info.map_id = ids[idx];
        info.known = true;
        Mapper_MapName(ids[idx], info.name, sizeof(info.name));
        info.map_file_id = Mapper_EmbeddedFileId(ids[idx]);
        info.seconds_since_save = -1;
        info.seconds_since_new = -1;
        stbds_arrput(g_Mapper.known, info);
    }
}

static void Mapper_FreeNeedLists(MapperNeedList **lists)
{
    for (size_t idx = 0; idx < stbds_arrlenu(*lists); ++idx) {
        stbds_arrfree((*lists)[idx].needs);
    }
    stbds_arrfree(*lists);
}

static MapperNeed* Mapper_CopyNeeds(const MapperNeed *needs)
{
    MapperNeed *copy = NULL;
    if (stbds_arrlenu(needs) != 0) {
        memcpy(stbds_arraddnptr(copy, stbds_arrlenu(needs)), needs, stbds_arrlenu(needs) * sizeof(*needs));
    }
    return copy;
}

static void Mapper_Publish(uint64_t now_ms)
{
    MapperSnapshot *snap = g_Mapper.work;
    if (snap == NULL) {
        return;
    }
    uint64_t version = snap->version + 1;
    memset(snap, 0, offsetof(MapperSnapshot, maps));
    snap->version = version;
    snap->tracer = g_Mapper.tracer;
    stbsp_snprintf(snap->tracer_text, sizeof(snap->tracer_text), "%s", g_Mapper.tracer_text);
    snap->current_map = g_Mapper.current != NULL ? g_Mapper.current->map_id : 0;
    snap->loading = g_Mapper.loading;
    stbsp_snprintf(snap->activity, sizeof(snap->activity), "%s", g_Mapper.activity);
    stbsp_snprintf(snap->trace_path, sizeof(snap->trace_path), "%s", g_Mapper.shown_path);
    stbsp_snprintf(snap->output_dir, sizeof(snap->output_dir), "%s", g_Mapper.out_dir);
    snap->messages = g_Mapper.messages;
    if (g_Mapper.current != NULL && g_Mapper.current->has_player_pos) {
        snap->has_player_pos = true;
        snap->player_pos_live = g_Mapper.current->live_pos;
        snap->player_x = g_Mapper.current->player_pos.x;
        snap->player_y = g_Mapper.current->player_pos.y;
    }
    snap->n_actions = g_Mapper.n_actions;
    for (uint32_t idx = 0; idx < g_Mapper.n_actions; ++idx) {
        snap->actions[idx] = g_Mapper.actions[idx];
        snap->actions[idx].seconds_ago = (int64_t)((now_ms - g_Mapper.action_ms[idx]) / 1000);
    }

    // Every map of GmMaps.h plus the recorded maps that aren't in it.
    uint32_t *ids = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(g_Mapper.known); ++idx) {
        stbds_arrput(ids, g_Mapper.known[idx].map_id);
    }
    for (size_t idx = 0; idx < stbds_arrlenu(g_Mapper.cached); ++idx) {
        if (!g_Mapper.cached[idx].info.known) {
            stbds_arrput(ids, g_Mapper.cached[idx].info.map_id);
        }
    }
    if (g_Mapper.current != NULL && !Mapper_IsKnownMap(g_Mapper.current->map_id)) {
        stbds_arrput(ids, g_Mapper.current->map_id);
    }
    if (stbds_arrlenu(ids) > 1) {
        qsort(ids, stbds_arrlenu(ids), sizeof(*ids), Mapper_CompareIds);
    }

    MapperNeedList *lists = NULL;
    uint32_t n_maps = 0;
    for (size_t idx = 0; idx < stbds_arrlenu(ids) && n_maps < MAPPER_MAX_MAPS; ++idx) {
        uint32_t map_id = ids[idx];
        MapperMapInfo *info = &snap->maps[n_maps++];
        MapperCached *cached;
        if (g_Mapper.current != NULL && g_Mapper.current->map_id == map_id) {
            MapperNeedList list = { map_id, NULL };
            Mapper_BuildInfo(g_Mapper.current, true, now_ms, info, &list.needs);
            stbds_arrput(lists, list);
        } else if ((cached = Mapper_FindCached(map_id)) != NULL) {
            *info = cached->info;
            info->seconds_since_save = cached->last_save_ms != 0 ? (int64_t)((now_ms - cached->last_save_ms) / 1000) : -1;
            info->seconds_since_new = cached->last_new_ms != 0 ? (int64_t)((now_ms - cached->last_new_ms) / 1000) : -1;
            MapperNeedList list = { map_id, Mapper_CopyNeeds(cached->needs) };
            stbds_arrput(lists, list);
        } else {
            memset(info, 0, sizeof(*info));
            info->map_id = map_id;
            info->seconds_since_save = -1;
            info->seconds_since_new = -1;
            for (size_t jdx = 0; jdx < stbds_arrlenu(g_Mapper.known); ++jdx) {
                if (g_Mapper.known[jdx].map_id == map_id) {
                    *info = g_Mapper.known[jdx];
                    break;
                }
            }
        }
    }
    stbds_arrfree(ids);
    snap->n_maps = n_maps;

    if (!g_Mapper.mutex_ready) {
        Mapper_FreeNeedLists(&lists);
        return;
    }
    sys_mutex_lock(&g_Mapper.mutex);
    snap->auto_attach = g_Mapper.auto_attach;
    MapperSnapshot *published = g_Mapper.published;
    memcpy(published, snap, offsetof(MapperSnapshot, maps) + n_maps * sizeof(snap->maps[0]));
    MapperNeedList *old = g_Mapper.published_needs;
    g_Mapper.published_needs = lists;
    sys_mutex_unlock(&g_Mapper.mutex);
    Mapper_FreeNeedLists(&old);
}

// ---------------------------------------------------------------------------
// The tracer and its trace

static void Mapper_SetTracer(MapperTracerState state, const char *fmt, ...)
{
    g_Mapper.tracer = state;
    va_list args;
    va_start(args, fmt);
    stbsp_vsnprintf(g_Mapper.tracer_text, sizeof(g_Mapper.tracer_text), fmt, args);
    va_end(args);
}

// Reads what the tracer wrote since the last call.
static void Mapper_ReadTrace(uint64_t now_ms)
{
    if (g_Mapper.tail == NULL && g_Mapper.tail_path[0] != 0) {
        // The tracer creates it once it found the client.
        g_Mapper.tail = fopen(g_Mapper.tail_path, "rb");
    }
    if (g_Mapper.tail == NULL) {
        return;
    }
    static char buffer[64 * 1024];
    size_t total = 0;
    size_t count;
    while (total < MAPPER_READ_CHUNK && (count = fread(buffer, 1, sizeof(buffer), g_Mapper.tail)) != 0) {
        total += count;
        size_t start = 0;
        for (size_t idx = 0; idx < count; ++idx) {
            if (buffer[idx] != '\n') {
                continue;
            }
            if (stbds_arrlenu(g_Mapper.tail_line) != 0) {
                memcpy(stbds_arraddnptr(g_Mapper.tail_line, idx - start), buffer + start, idx - start);
                Mapper_ProcessLine(g_Mapper.tail_line, stbds_arrlenu(g_Mapper.tail_line), now_ms);
                stbds_arrsetlen(g_Mapper.tail_line, 0);
            } else {
                Mapper_ProcessLine(buffer + start, idx - start, now_ms);
            }
            start = idx + 1;
        }
        if (start < count) {
            memcpy(stbds_arraddnptr(g_Mapper.tail_line, count - start), buffer + start, count - start);
        }
    }
    // Keeps reading once the tracer wrote more.
    clearerr(g_Mapper.tail);
}

static void Mapper_CloseTrace(uint64_t now_ms)
{
    Mapper_ReadTrace(now_ms);
    if (g_Mapper.tail != NULL) {
        fclose(g_Mapper.tail);
        g_Mapper.tail = NULL;
    }
    // A new tracer writes a new trace. This one was read to its end.
    g_Mapper.tail_path[0] = 0;
    stbds_arrsetlen(g_Mapper.tail_line, 0);
}

static void Mapper_OnTracerLine(const char *line, void *param)
{
    (void)param;
    if (strncmp(line, "Client: ", 8) == 0) {
        Mapper_SetTracer(MapperTracer_Starting, "Found the %s client, attaching", line + 8);
    } else if (strncmp(line, "Start debugging process", 23) == 0) {
        Mapper_SetTracer(MapperTracer_Attached, "Attached to Gw.exe. Enter a map to record it.");
    } else if (strncmp(line, "[ERROR] ", 8) == 0) {
        stbsp_snprintf(g_Mapper.last_error, sizeof(g_Mapper.last_error), "%s", line + 8);
    }
}

static void Mapper_StopTracer(uint64_t now_ms)
{
    if (g_Mapper.child.running) {
        MapperTracer_Stop(&g_Mapper.child, 10000);
    }
    Mapper_CloseTrace(now_ms);
}

static void Mapper_SuperviseTracer(uint64_t now_ms, bool auto_attach, bool detach)
{
    if (g_Mapper.child.running) {
        if (detach || !auto_attach) {
            Mapper_SetTracer(MapperTracer_Starting, "Detaching from Gw.exe");
            Mapper_Publish(now_ms);
            Mapper_StopTracer(now_ms);
            Mapper_SetTracer(auto_attach ? MapperTracer_Waiting : MapperTracer_Off,
                auto_attach ? "Detached. Attaching again soon." : "Attaching is off");
            g_Mapper.next_find_ms = now_ms + MAPPER_RETRY_MS;
            return;
        }
        int exit_code = 0;
        if (MapperTracer_Poll(&g_Mapper.child, Mapper_OnTracerLine, NULL, &exit_code)) {
            return;
        }
        Mapper_CloseTrace(now_ms);
        if (strstr(g_Mapper.last_error, "Expected the official client") != NULL) {
            g_Mapper.refused_pid = g_Mapper.client_pid;
            Mapper_SetTracer(MapperTracer_Failed, "%s. The mapper only records the unmodified client.", g_Mapper.last_error);
        } else if (exit_code != 0) {
            Mapper_SetTracer(MapperTracer_Failed, "The tracer stopped: %s. Trying again in a few seconds.",
                g_Mapper.last_error[0] ? g_Mapper.last_error : "no reason given");
        } else {
            Mapper_SetTracer(MapperTracer_Waiting, "Gw.exe closed");
        }
        g_Mapper.next_find_ms = now_ms + MAPPER_RETRY_MS;
        return;
    }

    if (!auto_attach) {
        Mapper_SetTracer(MapperTracer_Off, "Attaching is off");
        return;
    }
    if (now_ms < g_Mapper.next_find_ms) {
        return;
    }
    g_Mapper.next_find_ms = now_ms + MAPPER_FIND_CLIENT_MS;

    uint32_t pid;
    char problem[512] = {0};
    if (!MapperTracer_FindClient(&pid, problem, sizeof(problem))) {
        g_Mapper.client_pid = 0;
        g_Mapper.refused_pid = 0;
        Mapper_SetTracer(MapperTracer_Waiting, "Waiting for Gw.exe. Start Guild Wars%s.",
            PLATFORM_WINDOWS ? "" : " from Steam");
        return;
    }
    if (pid != g_Mapper.client_pid) {
        g_Mapper.client_pid = pid;
        g_Mapper.client_seen_ms = now_ms;
    }
    if (pid == g_Mapper.refused_pid) {
        return;
    }
    if (problem[0] != 0) {
        Mapper_SetTracer(MapperTracer_Failed, "%s", problem);
        return;
    }
    if (now_ms - g_Mapper.client_seen_ms < MAPPER_CLIENT_AGE_MS) {
        Mapper_SetTracer(MapperTracer_Waiting, "Found Gw.exe. Attaching once it started.");
        return;
    }

    char error[512];
    char tail_path[1024];
    g_Mapper.last_error[0] = 0;
    if (MapperTracer_Start(&g_Mapper.child, pid, tail_path, sizeof(tail_path), error, sizeof(error)) != 0) {
        Mapper_SetTracer(MapperTracer_Failed, "%s", error);
        g_Mapper.next_find_ms = now_ms + MAPPER_RETRY_MS;
        return;
    }
    stbsp_snprintf(g_Mapper.tail_path, sizeof(g_Mapper.tail_path), "%s", tail_path);
    stbsp_snprintf(g_Mapper.shown_path, sizeof(g_Mapper.shown_path), "%s", tail_path);
    Mapper_SetTracer(MapperTracer_Starting, "Starting the tracer");
}

// ---------------------------------------------------------------------------
// The background thread

static int Mapper_InitOutput(void)
{
    stbsp_snprintf(g_Mapper.out_dir, sizeof(g_Mapper.out_dir), "%s%smapper", Db_AppDataFolder(), PLATFORM_WINDOWS ? "\\" : "/");
    return sys_create_dir(g_Mapper.out_dir);
}

static int Mapper_CompareIds(const void *left, const void *right)
{
    uint32_t a = *(const uint32_t *)left, b = *(const uint32_t *)right;
    return (a > b) - (a < b);
}

// The maps that have a trace in the output folder.
static uint32_t* Mapper_ListMaps(const char *dir)
{
    uint32_t *ids = NULL;
#if PLATFORM_WINDOWS
    char pattern[1100];
    stbsp_snprintf(pattern, sizeof(pattern), "%s\\*.jsonl", dir);
    WIN32_FIND_DATAA data;
    HANDLE find = FindFirstFileA(pattern, &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            const char *name = data.cFileName;
#else
    DIR *handle = opendir(dir);
    struct dirent *entry;
    while (handle != NULL && (entry = readdir(handle)) != NULL) {
        {
            const char *name = entry->d_name;
#endif
            char *end;
            unsigned long id = strtoul(name, &end, 10);
            if (end != name && strcmp(end, ".jsonl") == 0 && id != 0 && id <= MAPPER_MAX_MAP_ID) {
                stbds_arrput(ids, (uint32_t)id);
            }
#if PLATFORM_WINDOWS
        } while (FindNextFileA(find, &data));
        FindClose(find);
    }
#else
        }
    }
    if (handle != NULL) {
        closedir(handle);
    }
#endif
    if (stbds_arrlenu(ids) > 1) {
        qsort(ids, stbds_arrlenu(ids), sizeof(*ids), Mapper_CompareIds);
    }
    return ids;
}

// The summary of every map recorded in an earlier session.
static void Mapper_ReadSavedMaps(void)
{
    uint32_t *ids = Mapper_ListMaps(g_Mapper.out_dir);
    for (size_t idx = 0; idx < stbds_arrlenu(ids) && idx < MAPPER_MAX_MAPS; ++idx) {
        uint64_t now_ms = sys_get_monotonic_time_ms();
        Mapper_Log("Reading what was recorded before (map %u, %zu of %zu)",
            (unsigned)ids[idx], idx + 1, stbds_arrlenu(ids));
        Mapper_Publish(now_ms);
        MapperMap *map = Mapper_LoadMap(ids[idx], g_Mapper.out_dir, true);
        if (map != NULL) {
            Mapper_Cache(map, now_ms);
            Mapper_FreeMap(map);
        }
    }
    stbds_arrfree(ids);
    Mapper_Log("Waiting for a map to load");
}

static const MapperShape* Mapper_FindShape(uint32_t map_file_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(g_Mapper.shapes); ++idx) {
        if (g_Mapper.shapes[idx]->map_file_id == map_file_id) {
            return g_Mapper.shapes[idx];
        }
    }
    return NULL;
}

// Reads the walkable area the window asked for.
static void Mapper_LoadRequestedShape(void)
{
    sys_mutex_lock(&g_Mapper.mutex);
    uint32_t file_id = g_Mapper.shape_request;
    g_Mapper.shape_request = 0;
    bool known = file_id == 0 || Mapper_FindShape(file_id) != NULL;
    sys_mutex_unlock(&g_Mapper.mutex);
    if (known) {
        return;
    }
    MapperShape *shape = MapperShape_Load(file_id);
    if (shape == NULL) {
        return;
    }
    sys_mutex_lock(&g_Mapper.mutex);
    stbds_arrput(g_Mapper.shapes, shape);
    sys_mutex_unlock(&g_Mapper.mutex);
}

// The smallest part of the game shown: about the size of a small outpost.
#define MAPPER_VIEW_MIN_EXTENT 3000.0f

void Mapper_FitView(const MapperSnapshot *snap, const MapperMapInfo *info, const MapperShape *shape,
    float width, float height, MapperView *view)
{
    float min_x = FLT_MAX, min_y = FLT_MAX, max_x = -FLT_MAX, max_y = -FLT_MAX;
    uint32_t n_needs = info != NULL && snap->needs_map == info->map_id ? snap->n_needs : 0;
    for (uint32_t idx = 0; idx < n_needs; ++idx) {
        const MapperNeed *need = &snap->needs[idx];
        if (need->has_pos) {
            min_x = fminf(min_x, need->x);
            max_x = fmaxf(max_x, need->x);
            min_y = fminf(min_y, need->y);
            max_y = fmaxf(max_y, need->y);
        }
    }
    if (info != NULL && info->current && snap->has_player_pos) {
        min_x = fminf(min_x, snap->player_x);
        max_x = fmaxf(max_x, snap->player_x);
        min_y = fminf(min_y, snap->player_y);
        max_y = fmaxf(max_y, snap->player_y);
    }
    if (min_x > max_x && shape != NULL && shape->n_traps != 0) {
        min_x = shape->min_x;
        max_x = shape->max_x;
        min_y = shape->min_y;
        max_y = shape->max_y;
    }
    if (min_x > max_x) {
        min_x = max_x = min_y = max_y = 0.0f;
    }
    view->center_x = (min_x + max_x) / 2;
    view->center_y = (min_y + max_y) / 2;
    // A margin so the dots on the edge aren't cut.
    float extent_x = fmaxf(max_x - min_x, MAPPER_VIEW_MIN_EXTENT) * 1.15f;
    float extent_y = fmaxf(max_y - min_y, MAPPER_VIEW_MIN_EXTENT) * 1.15f;
    view->scale = fminf(fmaxf(width, 1.0f) / extent_x, fmaxf(height, 1.0f) / extent_y);
}

int Mapper_NeedAt(const MapperSnapshot *snap, const MapperView *view, float width, float height,
    float sx, float sy, float radius)
{
    int found = -1;
    float best = radius * radius;
    for (uint32_t idx = 0; idx < snap->n_needs; ++idx) {
        const MapperNeed *need = &snap->needs[idx];
        if (!need->has_pos) {
            continue;
        }
        float x, y;
        MapperView_ToScreen(view, width, height, need->x, need->y, &x, &y);
        float distance = (x - sx) * (x - sx) + (y - sy) * (y - sy);
        if (distance <= best) {
            best = distance;
            found = (int)idx;
        }
    }
    return found;
}

const MapperShape* Mapper_GetShape(uint32_t map_file_id)
{
    if (map_file_id == 0 || !g_Mapper.mutex_ready) {
        return NULL;
    }
    sys_mutex_lock(&g_Mapper.mutex);
    const MapperShape *shape = Mapper_FindShape(map_file_id);
    if (shape == NULL) {
        g_Mapper.shape_request = map_file_id;
    }
    sys_mutex_unlock(&g_Mapper.mutex);
    return shape;
}

static void Mapper_ThreadMain(void *param)
{
    (void)param;
    Mapper_ReadSavedMaps();
    uint64_t last_publish = 0;
    for (;;) {
        sys_mutex_lock(&g_Mapper.mutex);
        bool stop = g_Mapper.stop_requested;
        bool auto_attach = g_Mapper.auto_attach;
        bool detach = g_Mapper.detach_requested;
        bool save = g_Mapper.save_requested;
        g_Mapper.detach_requested = false;
        g_Mapper.save_requested = false;
        sys_mutex_unlock(&g_Mapper.mutex);

        uint64_t now_ms = sys_get_monotonic_time_ms();
        if (stop) {
            break;
        }
        Mapper_SuperviseTracer(now_ms, auto_attach, detach);
        Mapper_ReadTrace(now_ms);
        Mapper_LoadRequestedShape();
        Mapper_SaveCurrent(now_ms, save);
        if (save || now_ms - last_publish >= MAPPER_PUBLISH_MS) {
            Mapper_Publish(now_ms);
            last_publish = now_ms;
        }
        sys_sleep_ms(100);
    }

    uint64_t now_ms = sys_get_monotonic_time_ms();
    Mapper_SetTracer(MapperTracer_Off, "Stopping");
    Mapper_StopTracer(now_ms);
    Mapper_LeaveMap(now_ms);
    Mapper_FreePending();
    Mapper_Publish(now_ms);
}

int Mapper_Start(bool auto_attach)
{
    if (Mapper_InitOutput() != 0) {
        return ERR_UNSUCCESSFUL;
    }
    g_Mapper.published = calloc(1, sizeof(*g_Mapper.published));
    g_Mapper.work = calloc(1, sizeof(*g_Mapper.work));
    if (g_Mapper.published == NULL || g_Mapper.work == NULL) {
        return ERR_OUT_OF_MEMORY;
    }
    Mapper_InitKnownMaps();
    sys_mutex_init(&g_Mapper.mutex);
    g_Mapper.mutex_ready = true;
    g_Mapper.auto_attach = auto_attach;
    Mapper_SetTracer(auto_attach ? MapperTracer_Waiting : MapperTracer_Off, auto_attach ? "Looking for Gw.exe" : "Attaching is off");
    Mapper_Log("Starting");
    Mapper_Publish(sys_get_monotonic_time_ms());
    int err = sys_thread_create(&g_Mapper.thread, Mapper_ThreadMain, NULL);
    if (err != 0) {
        return err;
    }
    g_Mapper.thread_running = true;
    return 0;
}

void Mapper_Stop(void)
{
    if (!g_Mapper.thread_running) {
        return;
    }
    sys_mutex_lock(&g_Mapper.mutex);
    g_Mapper.stop_requested = true;
    sys_mutex_unlock(&g_Mapper.mutex);
    sys_thread_join(&g_Mapper.thread);
    g_Mapper.thread_running = false;
}

void Mapper_SetAutoAttach(bool enabled)
{
    sys_mutex_lock(&g_Mapper.mutex);
    g_Mapper.auto_attach = enabled;
    g_Mapper.published->auto_attach = enabled;
    sys_mutex_unlock(&g_Mapper.mutex);
}

void Mapper_Detach(void)
{
    sys_mutex_lock(&g_Mapper.mutex);
    g_Mapper.detach_requested = true;
    sys_mutex_unlock(&g_Mapper.mutex);
}

void Mapper_SaveNow(void)
{
    sys_mutex_lock(&g_Mapper.mutex);
    g_Mapper.save_requested = true;
    sys_mutex_unlock(&g_Mapper.mutex);
}

void Mapper_GetSnapshot(MapperSnapshot *snapshot, uint32_t needs_map)
{
    sys_mutex_lock(&g_Mapper.mutex);
    const MapperSnapshot *published = g_Mapper.published;
    memcpy(snapshot, published, offsetof(MapperSnapshot, needs));
    memcpy(&snapshot->n_maps, &published->n_maps,
        offsetof(MapperSnapshot, maps) - offsetof(MapperSnapshot, n_maps) + published->n_maps * sizeof(published->maps[0]));
    snapshot->needs_map = needs_map != 0 ? needs_map : published->current_map;
    snapshot->n_needs = 0;
    for (size_t idx = 0; idx < stbds_arrlenu(g_Mapper.published_needs); ++idx) {
        const MapperNeedList *list = &g_Mapper.published_needs[idx];
        if (list->map_id == snapshot->needs_map) {
            snapshot->n_needs = (uint32_t)min_size_t(stbds_arrlenu(list->needs), MAPPER_MAX_NEEDS);
            memcpy(snapshot->needs, list->needs, snapshot->n_needs * sizeof(*list->needs));
            break;
        }
    }
    sys_mutex_unlock(&g_Mapper.mutex);
}

const char* Mapper_TracerStateName(MapperTracerState state)
{
    switch (state) {
    case MapperTracer_Off:      return "Off";
    case MapperTracer_Waiting:  return "Waiting";
    case MapperTracer_Starting: return "Attaching";
    case MapperTracer_Attached: return "Attached";
    case MapperTracer_Failed:   return "Failed";
    }
    return "?";
}

void Mapper_OpenOutputDir(void)
{
    char dir[1024];
    sys_mutex_lock(&g_Mapper.mutex);
    stbsp_snprintf(dir, sizeof(dir), "%s", g_Mapper.published->output_dir);
    sys_mutex_unlock(&g_Mapper.mutex);
    MapperTracer_OpenFolder(dir);
}

// ---------------------------------------------------------------------------
// `Mapper replay`: the traces given are read as if the client played them.

static void Mapper_PrintInfo(const MapperMapInfo *info, const MapperNeed *needs)
{
    printf("Map %u %s: %u visit%s, %u NPC types, %u agents, %u gadget models, %u items, %u map objects, "
        "instance manifest %s, spawn point %s\n",
        (unsigned)info->map_id, info->name, info->visits, info->visits == 1 ? "" : "s", info->npc_types,
        info->agents, info->gadget_models, info->items, info->map_objects,
        info->has_instance_manifest ? "found" : "missing", info->has_spawn_point ? "found" : "missing");
    printf("  %u merchant%s (%u with stock), %u dialog%s of %u NPC%s, %u quest giver%s, %u cinematic%s\n",
        info->merchants, info->merchants == 1 ? "" : "s", info->merchants_with_stock,
        info->dialogs, info->dialogs == 1 ? "" : "s", info->dialog_npcs, info->dialog_npcs == 1 ? "" : "s",
        info->quest_givers, info->quest_givers == 1 ? "" : "s", info->cinematics, info->cinematics == 1 ? "" : "s");
    if (info->error[0] != 0) {
        printf("  Error: %s\n", info->error);
    }
    if (info->map_file_id != 0) {
        // What the window's map shows.
        MapperShape *shape = MapperShape_Load(info->map_file_id);
        if (shape != NULL && shape->error[0] != 0) {
            printf("  Map file %u: %s\n", (unsigned)info->map_file_id, shape->error);
        } else if (shape != NULL) {
            printf("  Map file %u: %u walkable trapezoids on %u plane%s from (%.0f, %.0f) to (%.0f, %.0f)\n",
                (unsigned)info->map_file_id, shape->n_traps, shape->n_planes, shape->n_planes == 1 ? "" : "s",
                (double)shape->min_x, (double)shape->min_y, (double)shape->max_x, (double)shape->max_y);
        }
        if (shape != NULL) {
            stbds_arrfree(shape->traps);
            free(shape);
        }
    }
    for (size_t idx = 0; idx < stbds_arrlenu(needs); ++idx) {
        const MapperNeed *need = &needs[idx];
        if (need->has_pos) {
            printf("  - [%s] %s (%.0f, %.0f)\n", Mapper_NeedKindName(need->kind), need->text, (double)need->x, (double)need->y);
        } else {
            printf("  - [%s] %s\n", Mapper_NeedKindName(need->kind), need->text);
        }
    }
}

static int Mapper_ReplayMain(int argc, char **argv)
{
    const char **paths = NULL;
    const char *out_dir = NULL;
    for (int idx = 1; idx < argc; ++idx) {
        if ((strcmp(argv[idx], "--out") == 0 || strcmp(argv[idx], "-o") == 0) && idx + 1 < argc) {
            out_dir = argv[++idx];
        } else if (argv[idx][0] != '-') {
            stbds_arrput(paths, argv[idx]);
        } else {
            stbds_arrsetlen(paths, 0);
            break;
        }
    }
    if (stbds_arrlenu(paths) == 0) {
        fprintf(stderr, "Usage: Mapper replay TRACE... [--out DIR]\n");
        stbds_arrfree(paths);
        return 2;
    }
    if (out_dir != NULL) {
        stbsp_snprintf(g_Mapper.out_dir, sizeof(g_Mapper.out_dir), "%s", out_dir);
        if (sys_create_dir(g_Mapper.out_dir) != 0) {
            fprintf(stderr, "Couldn't create '%s'\n", out_dir);
            return 1;
        }
    } else if (Mapper_InitOutput() != 0) {
        fprintf(stderr, "Couldn't create the output folder\n");
        return 1;
    }

    int ret = 0;
    for (size_t idx = 0; idx < stbds_arrlenu(paths); ++idx) {
        FILE *file = fopen(paths[idx], "rb");
        if (file == NULL) {
            fprintf(stderr, "Couldn't open '%s'\n", paths[idx]);
            ret = 1;
            continue;
        }
        char *line = NULL;
        size_t len;
        while (GenPop_ReadLine(file, &line, &len)) {
            Mapper_ProcessLine(line, len, sys_get_monotonic_time_ms());
        }
        stbds_arrfree(line);
        fclose(file);
    }
    stbds_arrfree(paths);

    uint64_t now_ms = sys_get_monotonic_time_ms();
    Mapper_LeaveMap(now_ms);
    Mapper_FreePending();
    printf("%" PRIu64 " messages. The files are in '%s'.\n", g_Mapper.messages, g_Mapper.out_dir);
    // The window shows these above what's still needed.
    for (uint32_t idx = g_Mapper.n_actions; idx-- > 0;) {
        printf("%s %s\n", g_Mapper.actions[idx].needed ? "Needed:" : "Action:", g_Mapper.actions[idx].text);
    }
    for (size_t idx = 0; idx < stbds_arrlenu(g_Mapper.cached); ++idx) {
        Mapper_PrintInfo(&g_Mapper.cached[idx].info, g_Mapper.cached[idx].needs);
        if (g_Mapper.cached[idx].info.error[0] != 0) {
            ret = 1;
        }
    }
    return ret;
}
