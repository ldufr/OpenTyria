#pragma once

// The cinematics the official servers play on a map and what the character and
// the instance looked like when each one started. They're saved in
// `<map id>.cinematics.json` (see MapperCin_Write).
//
// A cinematic is made of these messages:
//
//   CINEMATIC_DATA      The script in chunks of 1024 bytes and an empty one.
//   CINEMATIC_DATA_END
//   CINEMATIC_START     Twice: 0 then 1.
//   CINEMATIC_TEXT      The lines that are said: an id the script refers to, the
//                       agent that says it and the text. The agent can be one
//                       the cinematic only creates later.
//   ...                 The server plays the actors like in a normal game: it
//                       creates agents, moves them, makes them fight, and
//                       removes them.
//   CINEMATIC_END       It ran to its end. CINEMATIC_SKIP_EVERYONE when the
//                       party skipped it (the client sends SKIP_CINEMATIC).
//
// It can come with the instance (an intro) or later while the player walks
// around or talks to an NPC. No message says why the server started it so the
// mapper keeps what the server had told the client by then: whether the spawn
// point announced a cinematic, the time since the map loaded, the last thing
// the player did, where the player was, the quest log, the mission objectives,
// and whether the map was unlocked and its mission completed. The condition is
// what the recordings of one cinematic have in common and what the
// recordings of the map without it don't have.

// An action the player did this long before a cinematic may have started it.
#define MAPPER_CIN_RECENT_MS 10000
#define MAPPER_PLAYER_BASE   3

typedef enum MapperActKind {
    MapperAct_None,
    MapperAct_Interact,
    MapperAct_Dialog,
    MapperAct_Move,
} MapperActKind;

// QUEST_GENERAL_INFO or QUEST_ADD. What `flags` means isn't known: the official
// servers send 0 or 32 (0x20).
typedef struct MapperQuest {
    uint32_t quest_id;
    uint32_t flags;
} MapperQuest;

// MISSION_OBJECTIVE_ADD and MISSION_OBJECTIVE_COMPLETE.
typedef struct MapperObjective {
    uint32_t objective_id;
    uint32_t type;
    bool     completed;
} MapperObjective;

// What the server told the client about the character and the instance so far.
// It starts over at INSTANCE_LOAD_HEAD.
typedef struct MapperContext {
    // INSTANCE_LOAD_INFO and MAP_UPDATE_CURRENT. 0 when they didn't come.
    uint32_t         instance_map_id;
    uint32_t         shown_map_id;
    // The is_cinematic byte of INSTANCE_LOAD_SPAWN_POINT.
    bool             has_spawn_flag;
    uint32_t         spawn_flag;
    // INSTANCE_LOAD_FINISH or -1.
    int64_t          load_finish_ms;
    // MAP_UPDATE_UNLOCKED_LIST: bitmaps by map id (stb_ds arrays).
    bool             has_unlocked;
    uint32_t        *unlocked_maps;
    uint32_t        *completed_missions;
    MapperQuest     *quests;
    MapperObjective *objectives;
    // WORLD_UPDATE_CONTROLLED_AGENT before the cinematic: the player's agent.
    uint32_t         controlled_agent;
    // The agent the player talks to: INTERACT_LIVING or DIALOG_SENDER.
    uint32_t         talking_agent;
    // The last thing the player did.
    MapperActKind    act;
    int64_t          act_ms;
    uint32_t         act_dialog_id;
    uint32_t         act_npc_id;
    bool             act_has_pos;
    Vec2f            act_pos;
} MapperContext;

// Where the player is according to the map (see MapperMap.player_pos).
typedef struct MapperWhere {
    bool  has_pos;
    bool  live;
    Vec2f pos;
} MapperWhere;

// The context when a cinematic started.
typedef struct MapperTrigger {
    char             time[40];
    // "entry", "dialog", "interact" or "walk". See MapperCin_Kind.
    const char      *kind;
    uint32_t         instance_map_id;
    uint32_t         shown_map_id;
    bool             has_spawn_flag;
    uint32_t         spawn_flag;
    int64_t          ms_after_load;
    bool             has_unlocked;
    bool             map_unlocked;
    bool             mission_completed;
    MapperActKind    act;
    int64_t          act_ms_before;
    uint32_t         act_dialog_id;
    uint32_t         act_npc_id;
    bool             act_has_pos;
    Vec2f            act_pos;
    MapperWhere      where;
    MapperQuest     *quests;
    MapperObjective *objectives;
} MapperTrigger;

typedef struct MapperCinText {
    uint32_t  line;
    uint32_t  agent_id;
    // The model of the agent once the cinematic ended or 0.
    uint32_t  model_id;
    uint16_t *text;
    size_t    n_text;
} MapperCinText;

// An agent the cinematic created. The times are from the first message of the
// cinematic. `removed_ms` is -1 when it's still there at the end.
typedef struct MapperCinActor {
    uint32_t agent_id;
    uint32_t model_id;
    GmPos    pos;
    int64_t  created_ms;
    int64_t  removed_ms;
} MapperCinActor;

typedef struct MapperCinEvent {
    int64_t t_ms;
    // The line of the trace.
    char   *line;
} MapperCinEvent;

typedef struct { int64_t key; GmPos value; } MapperCinPosEntry;
typedef struct { int64_t key; float value; } MapperCinRotEntry;

typedef struct MapperCinematic {
    uint8_t           *script;
    bool               script_done;
    MapperCinText     *texts;
    MapperCinActor    *actors;
    // Every game message from the first one of the cinematic to its end but the
    // pings and the simulation ticks.
    MapperCinEvent    *timeline;
    MapperTrigger      trigger;
    int64_t            first_ms;
    // CINEMATIC_START or -1.
    int64_t            start_ms;
    int64_t            end_ms;
    bool               skipped;
    uint32_t           player_agent;
    bool               has_end_pos;
    GmPos              end_pos;
    bool               has_end_rot;
    float              end_rot;
    // The last AGENT_UPDATE_POSITION and AGENT_UPDATE_ROTATION of every agent.
    MapperCinPosEntry *positions;
    MapperCinRotEntry *rotations;
} MapperCinematic;

typedef struct MapperCinematics {
    MapperContext    ctx;
    // The cinematic that plays or NULL.
    MapperCinematic *recording;
    // Those that ended in the order they ended.
    MapperCinematic *done;
    uint64_t         changes;
} MapperCinematics;

static void MapperCin_FreeTrigger(MapperTrigger *trigger)
{
    stbds_arrfree(trigger->quests);
    stbds_arrfree(trigger->objectives);
}

static void MapperCin_FreeCinematic(MapperCinematic *cin)
{
    stbds_arrfree(cin->script);
    for (size_t idx = 0; idx < stbds_arrlenu(cin->texts); ++idx) {
        free(cin->texts[idx].text);
    }
    stbds_arrfree(cin->texts);
    stbds_arrfree(cin->actors);
    for (size_t idx = 0; idx < stbds_arrlenu(cin->timeline); ++idx) {
        free(cin->timeline[idx].line);
    }
    stbds_arrfree(cin->timeline);
    MapperCin_FreeTrigger(&cin->trigger);
    stbds_hmfree(cin->positions);
    stbds_hmfree(cin->rotations);
    memset(cin, 0, sizeof(*cin));
}

static void MapperCin_ResetContext(MapperContext *ctx)
{
    stbds_arrfree(ctx->unlocked_maps);
    stbds_arrfree(ctx->completed_missions);
    stbds_arrfree(ctx->quests);
    stbds_arrfree(ctx->objectives);
    memset(ctx, 0, sizeof(*ctx));
    ctx->load_finish_ms = -1;
}

static void MapperCin_Init(MapperCinematics *cins)
{
    memset(cins, 0, sizeof(*cins));
    cins->ctx.load_finish_ms = -1;
}

static void MapperCin_DropRecording(MapperCinematics *cins)
{
    if (cins->recording != NULL) {
        MapperCin_FreeCinematic(cins->recording);
        free(cins->recording);
        cins->recording = NULL;
    }
}

static void MapperCin_Free(MapperCinematics *cins)
{
    MapperCin_DropRecording(cins);
    for (size_t idx = 0; idx < stbds_arrlenu(cins->done); ++idx) {
        MapperCin_FreeCinematic(&cins->done[idx]);
    }
    stbds_arrfree(cins->done);
    MapperCin_ResetContext(&cins->ctx);
}

static int64_t MapperCin_DaysFromCivil(int64_t y, int64_t m, int64_t d)
{
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    int64_t yoe = y - era * 400;
    int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

// The `time` of a line ("2026-11-28T19:42:36.074Z") in ms since 1970 or -1.
// `text` gets it as it's written.
static int64_t MapperCin_ParseTime(const JsonValue *value, char *text, size_t size)
{
    text[0] = 0;
    if (value == NULL || value->type != JsonType_String || value->len >= size) {
        return -1;
    }
    for (size_t idx = 0; idx < value->len; ++idx) {
        text[idx] = value->str[idx] < 0x80 ? (char)value->str[idx] : '?';
    }
    text[value->len] = 0;
    int y, mo, d, h, mi, s, ms = 0;
    if (sscanf(text, "%d-%d-%dT%d:%d:%d.%d", &y, &mo, &d, &h, &mi, &s, &ms) < 6) {
        return -1;
    }
    int64_t days = MapperCin_DaysFromCivil(y, mo, d);
    return ((days * 24 + h) * 60 + mi) * 60000 + (int64_t)s * 1000 + ms;
}

// The model of the agent `agent_id` of the current instance or 0.
static uint32_t MapperCin_ModelOf(GenPopCollector *pop, int64_t agent_id)
{
    int64_t key = GenPop_AgentKey(pop, agent_id);
    GenPopAgent *agent = key >= 0 ? GenPop_FindAgent(pop, key) : NULL;
    return agent != NULL ? GenPop_U32(agent->create, 1) : 0;
}

static uint32_t MapperCin_NpcIdOf(GenPopCollector *pop, int64_t agent_id)
{
    uint32_t model_id = MapperCin_ModelOf(pop, agent_id);
    return (model_id >> 28) == GEN_POP_NPC_BASE ? model_id & 0x0FFFFFFF : 0;
}

static bool MapperCin_Bit(const uint32_t *bitmap, uint32_t bit)
{
    return bit / 32 < stbds_arrlenu(bitmap) && ((bitmap[bit / 32] >> (bit % 32)) & 1) != 0;
}

static void MapperCin_ReadBitmap(uint32_t **bitmap, const JsonValue *value)
{
    stbds_arrsetlen(*bitmap, 0);
    if (value == NULL || value->type != JsonType_Array) {
        return;
    }
    for (size_t idx = 0; idx < value->count; ++idx) {
        stbds_arrput(*bitmap, (uint32_t)GenPop_ToInt(&value->items[idx]));
    }
}

static void MapperCin_SetQuest(MapperContext *ctx, uint32_t quest_id, uint32_t flags)
{
    for (size_t idx = 0; idx < stbds_arrlenu(ctx->quests); ++idx) {
        if (ctx->quests[idx].quest_id == quest_id) {
            ctx->quests[idx].flags = flags;
            return;
        }
    }
    MapperQuest quest = { quest_id, flags };
    stbds_arrput(ctx->quests, quest);
}

static MapperObjective* MapperCin_Objective(MapperContext *ctx, uint32_t objective_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(ctx->objectives); ++idx) {
        if (ctx->objectives[idx].objective_id == objective_id) {
            return &ctx->objectives[idx];
        }
    }
    MapperObjective objective = { objective_id, 0, false };
    stbds_arrput(ctx->objectives, objective);
    return &stbds_arrlast(ctx->objectives);
}

// What a message says about the character and the instance.
static void MapperCin_FeedContext(MapperContext *ctx, GenPopCollector *pop, int64_t time_ms, bool from_client, int64_t header, GenPopFields *v)
{
    if (from_client) {
        if (header == 57) { // INTERACT_LIVING
            ctx->talking_agent = GenPop_U32(v, 0);
            ctx->act = MapperAct_Interact;
            ctx->act_ms = time_ms;
            ctx->act_dialog_id = 0;
            ctx->act_npc_id = MapperCin_NpcIdOf(pop, ctx->talking_agent);
            ctx->act_has_pos = false;
        } else if (header == 59) { // SEND_DIALOG
            ctx->act = MapperAct_Dialog;
            ctx->act_ms = time_ms;
            ctx->act_dialog_id = GenPop_U32(v, 0);
            ctx->act_npc_id = MapperCin_NpcIdOf(pop, ctx->talking_agent);
            ctx->act_has_pos = false;
        } else if (header == 61 || header == 62) { // the player moves
            ctx->act = MapperAct_Move;
            ctx->act_ms = time_ms;
            ctx->act_dialog_id = 0;
            ctx->act_npc_id = 0;
            ctx->act_has_pos = true;
            ctx->act_pos = GenPop_Vec2(GenPop_Field(v, 0));
        }
        return;
    }

    switch (header) {
    case 410: // INSTANCE_LOAD_INFO
        ctx->instance_map_id = GenPop_U32(v, 1);
        break;
    case 153: // MAP_UPDATE_CURRENT
        ctx->shown_map_id = GenPop_U32(v, 0);
        break;
    case 406: // INSTANCE_LOAD_SPAWN_POINT
        if (v->n > 4 && GenPop_IsNumber(v->v[4])) {
            ctx->has_spawn_flag = true;
            ctx->spawn_flag = GenPop_U32(v, 4);
        }
        break;
    case 398: // INSTANCE_LOAD_FINISH
        ctx->load_finish_ms = time_ms;
        break;
    case 148: // MAP_UPDATE_UNLOCKED_LIST
        if (v->n >= 5) {
            ctx->has_unlocked = true;
            MapperCin_ReadBitmap(&ctx->completed_missions, GenPop_Field(v, 0));
            MapperCin_ReadBitmap(&ctx->unlocked_maps, GenPop_Field(v, 4));
        }
        break;
    case 80: // QUEST_GENERAL_INFO
        MapperCin_SetQuest(ctx, GenPop_U32(v, 0), GenPop_U32(v, 1));
        break;
    case 73: // QUEST_ADD
        MapperCin_SetQuest(ctx, GenPop_U32(v, 0), GenPop_U32(v, 4));
        break;
    case 82: // QUEST_REMOVE
        for (size_t idx = 0; idx < stbds_arrlenu(ctx->quests); ++idx) {
            if (ctx->quests[idx].quest_id == GenPop_U32(v, 0)) {
                stbds_arrdel(ctx->quests, idx);
                break;
            }
        }
        break;
    case 187: // MISSION_OBJECTIVE_ADD
        MapperCin_Objective(ctx, GenPop_U32(v, 0))->type = GenPop_U32(v, 1);
        break;
    case 188: // MISSION_OBJECTIVE_COMPLETE
        MapperCin_Objective(ctx, GenPop_U32(v, 0))->completed = true;
        break;
    case 129: // DIALOG_SENDER
        ctx->talking_agent = GenPop_U32(v, 0);
        break;
    case 34: // WORLD_UPDATE_CONTROLLED_AGENT
        // A cinematic hands the control to other agents. This is only read
        // outside of them.
        ctx->controlled_agent = GenPop_U32(v, 0);
        break;
    }
}

// Why the cinematic probably started.
static const char* MapperCin_Kind(const MapperContext *ctx, int64_t time_ms)
{
    // It came with the instance before the player did anything.
    if ((ctx->has_spawn_flag && ctx->spawn_flag != 0) || ctx->load_finish_ms < 0 ||
        ctx->act == MapperAct_None || ctx->act_ms < ctx->load_finish_ms) {
        return "entry";
    }
    bool recent = time_ms - ctx->act_ms <= MAPPER_CIN_RECENT_MS;
    if (recent && ctx->act == MapperAct_Dialog) {
        return "dialog";
    }
    if (recent && ctx->act == MapperAct_Interact) {
        return "interact";
    }
    return "walk";
}

static void MapperCin_Snapshot(const MapperContext *ctx, const MapperWhere *where, int64_t time_ms, const char *time_text, MapperTrigger *trigger)
{
    memset(trigger, 0, sizeof(*trigger));
    stbsp_snprintf(trigger->time, sizeof(trigger->time), "%s", time_text);
    trigger->kind = MapperCin_Kind(ctx, time_ms);
    trigger->instance_map_id = ctx->instance_map_id;
    trigger->shown_map_id = ctx->shown_map_id;
    trigger->has_spawn_flag = ctx->has_spawn_flag;
    trigger->spawn_flag = ctx->spawn_flag;
    trigger->ms_after_load = ctx->load_finish_ms >= 0 ? time_ms - ctx->load_finish_ms : -1;
    trigger->has_unlocked = ctx->has_unlocked;
    trigger->map_unlocked = MapperCin_Bit(ctx->unlocked_maps, ctx->instance_map_id);
    trigger->mission_completed = MapperCin_Bit(ctx->completed_missions, ctx->instance_map_id);
    trigger->act = ctx->act;
    trigger->act_ms_before = ctx->act != MapperAct_None ? time_ms - ctx->act_ms : -1;
    trigger->act_dialog_id = ctx->act_dialog_id;
    trigger->act_npc_id = ctx->act_npc_id;
    trigger->act_has_pos = ctx->act_has_pos;
    trigger->act_pos = ctx->act_pos;
    trigger->where = *where;
    for (size_t idx = 0; idx < stbds_arrlenu(ctx->quests); ++idx) {
        stbds_arrput(trigger->quests, ctx->quests[idx]);
    }
    for (size_t idx = 0; idx < stbds_arrlenu(ctx->objectives); ++idx) {
        stbds_arrput(trigger->objectives, ctx->objectives[idx]);
    }
}

// The model of the agent `agent_id` for the cinematic: the first actor with
// that id or the agent of the instance.
static uint32_t MapperCin_SpeakerModel(const MapperCinematic *cin, GenPopCollector *pop, uint32_t agent_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(cin->actors); ++idx) {
        if (cin->actors[idx].agent_id == agent_id) {
            return cin->actors[idx].model_id;
        }
    }
    return MapperCin_ModelOf(pop, agent_id);
}

static MapperCinematic* MapperCin_Finish(MapperCinematics *cins, GenPopCollector *pop, int64_t time_ms)
{
    MapperCinematic *cin = cins->recording;
    cins->recording = NULL;
    cin->end_ms = time_ms;
    for (size_t idx = 0; idx < stbds_arrlenu(cin->texts); ++idx) {
        cin->texts[idx].model_id = MapperCin_SpeakerModel(cin, pop, cin->texts[idx].agent_id);
    }
    cin->player_agent = cins->ctx.controlled_agent;
    ptrdiff_t pos = stbds_hmgeti(cin->positions, cin->player_agent);
    if (pos >= 0) {
        cin->has_end_pos = true;
        cin->end_pos = cin->positions[pos].value;
    }
    ptrdiff_t rot = stbds_hmgeti(cin->rotations, cin->player_agent);
    if (rot >= 0) {
        cin->has_end_rot = true;
        cin->end_rot = cin->rotations[rot].value;
    }
    stbds_hmfree(cin->positions);
    stbds_hmfree(cin->rotations);
    stbds_arrput(cins->done, *cin);
    free(cin);
    ++cins->changes;
    return &stbds_arrlast(cins->done);
}

static bool MapperCin_IsNoise(bool from_client, int64_t header)
{
    if (from_client) {
        return header == 9 || header == 13; // PING_REPLY, PING_REQUEST
    }
    return header == 12 || header == 13 || header == 30; // PING_REQUEST, PING_REPLY, WORLD_SIMULATION_TICK
}

static char* MapperCin_CopyLine(const char *line, size_t len)
{
    char *copy = malloc(len + 1);
    if (copy == NULL) {
        GenPop_Fail("out of memory");
    }
    memcpy(copy, line, len);
    copy[len] = 0;
    return copy;
}

static uint16_t* MapperCin_CopyText(const JsonValue *value, size_t *count)
{
    *count = 0;
    if (value == NULL || value->type != JsonType_String) {
        return NULL;
    }
    uint16_t *text = malloc(value->len * sizeof(*text) + 1);
    if (text == NULL) {
        GenPop_Fail("out of memory");
    }
    memcpy(text, value->str, value->len * sizeof(*text));
    *count = value->len;
    return text;
}

// Reads one game message. Returns the cinematic that ended with it or NULL.
static MapperCinematic* MapperCin_Feed(MapperCinematics *cins, GenPopCollector *pop, const MapperWhere *where,
    int64_t time_ms, const char *time_text, const char *line, size_t len, bool from_client, int64_t header, GenPopFields *v)
{
    MapperContext *ctx = &cins->ctx;
    if (!from_client && header == 380) { // INSTANCE_LOAD_HEAD
        // A cinematic the client left before its end isn't kept.
        MapperCin_DropRecording(cins);
        MapperCin_ResetContext(ctx);
        return NULL;
    }

    if (cins->recording == NULL && !from_client && (header == 260 || header == 256)) {
        MapperCinematic *cin = calloc(1, sizeof(*cin));
        if (cin == NULL) {
            GenPop_Fail("out of memory");
        }
        cin->first_ms = time_ms;
        cin->start_ms = -1;
        MapperCin_Snapshot(ctx, where, time_ms, time_text, &cin->trigger);
        cins->recording = cin;
    }

    MapperCinematic *cin = cins->recording;
    if (cin == NULL) {
        MapperCin_FeedContext(ctx, pop, time_ms, from_client, header, v);
        return NULL;
    }

    int64_t t_ms = time_ms >= 0 && cin->first_ms >= 0 ? time_ms - cin->first_ms : 0;
    if (!MapperCin_IsNoise(from_client, header)) {
        MapperCinEvent event = { t_ms, MapperCin_CopyLine(line, len) };
        stbds_arrput(cin->timeline, event);
    }
    if (from_client) {
        if (header == 99) { // SKIP_CINEMATIC
            cin->skipped = true;
        }
        return NULL;
    }

    switch (header) {
    case 260: // CINEMATIC_DATA
        if (!cin->script_done) {
            size_t before = stbds_arrlenu(cin->script);
            GenPop_AppendHex(&cin->script, GenPop_Field(v, 0));
            cin->script_done = stbds_arrlenu(cin->script) == before;
        }
        break;
    case 256: // CINEMATIC_START
        if (cin->start_ms < 0) {
            cin->start_ms = time_ms;
        }
        break;
    case 258: { // CINEMATIC_TEXT
        MapperCinText text = {0};
        text.line = GenPop_U32(v, 0);
        text.agent_id = GenPop_U32(v, 1);
        text.text = MapperCin_CopyText(GenPop_Field(v, 2), &text.n_text);
        stbds_arrput(cin->texts, text);
        break;
    }
    case 32: { // WORLD_CREATE_AGENT
        MapperCinActor actor = {0};
        actor.agent_id = GenPop_U32(v, 0);
        actor.model_id = GenPop_U32(v, 1);
        actor.pos.v2 = GenPop_Vec2(GenPop_Field(v, 4));
        actor.pos.plane = (uint16_t)GenPop_Int(v, 5);
        actor.created_ms = t_ms;
        actor.removed_ms = -1;
        stbds_arrput(cin->actors, actor);
        break;
    }
    case 33: // WORLD_REMOVE_AGENT
        for (size_t idx = 0; idx < stbds_arrlenu(cin->actors); ++idx) {
            if (cin->actors[idx].agent_id == GenPop_U32(v, 0) && cin->actors[idx].removed_ms < 0) {
                cin->actors[idx].removed_ms = t_ms;
            }
        }
        break;
    case 44: { // AGENT_UPDATE_POSITION
        GmPos pos;
        pos.v2 = GenPop_Vec2(GenPop_Field(v, 1));
        pos.plane = (uint16_t)GenPop_Int(v, 2);
        stbds_hmput(cin->positions, GenPop_Int(v, 0), pos);
        break;
    }
    case 46: { // AGENT_UPDATE_ROTATION: the angle is a float sent as a dword
        uint32_t bits = GenPop_U32(v, 1);
        float angle;
        memcpy(&angle, &bits, sizeof(angle));
        stbds_hmput(cin->rotations, GenPop_Int(v, 0), angle);
        break;
    }
    case 254: // CINEMATIC_SKIP_EVERYONE
        cin->skipped = true;
        return MapperCin_Finish(cins, pop, time_ms);
    case 261: // CINEMATIC_END
        return MapperCin_Finish(cins, pop, time_ms);
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// The cinematics of a map grouped by script: the same cinematic seen again is
// one more trigger of it.

static bool MapperCin_SameScript(const MapperCinematic *left, const MapperCinematic *right)
{
    size_t len = stbds_arrlenu(left->script);
    return len == stbds_arrlenu(right->script) && (len == 0 || memcmp(left->script, right->script, len) == 0);
}

// The index of the first cinematic of `done` with the script of `cin`.
static size_t MapperCin_GroupOf(const MapperCinematics *cins, size_t cin)
{
    for (size_t idx = 0; idx < cin; ++idx) {
        if (MapperCin_SameScript(&cins->done[idx], &cins->done[cin])) {
            return idx;
        }
    }
    return cin;
}

// The recording of the group of `first` that's written: the first one watched
// to the end or `first`.
static const MapperCinematic* MapperCin_Best(const MapperCinematics *cins, size_t first)
{
    for (size_t idx = first; idx < stbds_arrlenu(cins->done); ++idx) {
        if (MapperCin_GroupOf(cins, idx) == first && !cins->done[idx].skipped) {
            return &cins->done[idx];
        }
    }
    return &cins->done[first];
}

static uint32_t MapperCin_Count(const MapperCinematics *cins)
{
    uint32_t count = 0;
    for (size_t idx = 0; idx < stbds_arrlenu(cins->done); ++idx) {
        count += MapperCin_GroupOf(cins, idx) == idx ? 1 : 0;
    }
    return count;
}

static bool MapperCin_IsNew(const MapperCinematics *cins, const MapperCinematic *cin)
{
    size_t at = (size_t)(cin - cins->done);
    size_t first = MapperCin_GroupOf(cins, at);
    if (first == at) {
        return true;
    }
    // The first one watched to the end.
    return !cin->skipped && MapperCin_Best(cins, first) == cin;
}

static const char* MapperCin_ActName(MapperActKind act)
{
    switch (act) {
    case MapperAct_None:     return "none";
    case MapperAct_Interact: return "interact";
    case MapperAct_Dialog:   return "dialog";
    case MapperAct_Move:     return "move";
    }
    return "none";
}

static const char* MapperCin_SpeakerKind(uint32_t model_id)
{
    if (model_id == 0) {
        return "unknown";
    }
    switch (model_id >> 28) {
    case MAPPER_PLAYER_BASE: return "player";
    case GEN_POP_NPC_BASE:   return "npc";
    }
    return "gadget";
}

static void MapperCin_WriteTrigger(char **out, const MapperTrigger *trigger, bool skipped, bool first)
{
    Json_Appendf(out, "%s\n        {\"time\": \"%s\", \"kind\": \"%s\", \"skipped\": %s, \"instance_map_id\": %u",
        first ? "" : ",", trigger->time, trigger->kind, skipped ? "true" : "false", trigger->instance_map_id);
    if (trigger->shown_map_id != 0) {
        Json_Appendf(out, ", \"shown_map_id\": %u", trigger->shown_map_id);
    }
    if (trigger->has_spawn_flag) {
        Json_Appendf(out, ", \"spawn_cinematic_flag\": %u", trigger->spawn_flag);
    }
    if (trigger->ms_after_load >= 0) {
        Json_Appendf(out, ", \"ms_after_load\": %" PRId64, trigger->ms_after_load);
    } else {
        Json_Appendf(out, ", \"ms_after_load\": null");
    }
    if (trigger->has_unlocked) {
        Json_Appendf(out, ", \"map_unlocked\": %s, \"mission_completed\": %s",
            trigger->map_unlocked ? "true" : "false", trigger->mission_completed ? "true" : "false");
    }
    Json_Appendf(out, ",\n          \"last_action\": {\"kind\": \"%s\"", MapperCin_ActName(trigger->act));
    if (trigger->act != MapperAct_None) {
        Json_Appendf(out, ", \"ms_before\": %" PRId64, trigger->act_ms_before);
    }
    if (trigger->act == MapperAct_Dialog) {
        Json_Appendf(out, ", \"dialog_id\": \"0x%08X\"", trigger->act_dialog_id);
    }
    if (trigger->act_npc_id != 0) {
        Json_Appendf(out, ", \"npc_id\": %u", trigger->act_npc_id);
    }
    if (trigger->act_has_pos) {
        Json_Appendf(out, ", \"to\": ");
        GmManifest_WriteVec2(out, trigger->act_pos);
    }
    stbds_arrput(*out, '}');
    if (trigger->where.has_pos) {
        Json_Appendf(out, ",\n          \"player_position\": ");
        GmManifest_WriteVec2(out, trigger->where.pos);
        Json_Appendf(out, ", \"player_position_live\": %s", trigger->where.live ? "true" : "false");
    }
    Json_Appendf(out, ",\n          \"quests\": [");
    for (size_t idx = 0; idx < stbds_arrlenu(trigger->quests); ++idx) {
        Json_Appendf(out, "%s{\"quest_id\": %u, \"flags\": \"0x%X\"}", idx ? ", " : "",
            trigger->quests[idx].quest_id, trigger->quests[idx].flags);
    }
    Json_Appendf(out, "],\n          \"objectives\": [");
    for (size_t idx = 0; idx < stbds_arrlenu(trigger->objectives); ++idx) {
        const MapperObjective *objective = &trigger->objectives[idx];
        Json_Appendf(out, "%s{\"objective_id\": %u, \"type\": %u, \"completed\": %s}", idx ? ", " : "",
            objective->objective_id, objective->type, objective->completed ? "true" : "false");
    }
    Json_Appendf(out, "]}");
}

// One message of the timeline without the fields only `trace-packets` has.
static void MapperCin_WriteEvent(char **out, const MapperCinEvent *event)
{
    JsonArena arena;
    JsonValue msg;
    bool ok;
    if (!GenPop_ParseLine(event->line, strlen(event->line), &arena, &msg, &ok) || !ok) {
        JsonArena_Free(&arena);
        Json_Appendf(out, "{\"t\": %" PRId64 ", \"invalid\": true}", event->t_ms);
        return;
    }
    Json_Appendf(out, "{\"t\": %" PRId64, event->t_ms);
    static const char *const keys[] = { "hook", "header", "name", "fields" };
    for (size_t idx = 0; idx < ARRAY_SIZE(keys); ++idx) {
        const JsonValue *value = Json_Get(&msg, keys[idx]);
        if (value != NULL) {
            Json_Appendf(out, ", \"%s\": ", keys[idx]);
            Json_Write(out, value);
        }
    }
    stbds_arrput(*out, '}');
    JsonArena_Free(&arena);
}

// `<map id>.cinematics.json`: every cinematic seen on the map, one per script.
// The fields of each one come from the first recording watched to the end (or
// the first one when every recording was skipped). `triggers` has the context
// of every recording (see MapperTrigger). The times of `actors` and `timeline`
// are in ms from the first message of the cinematic. `duration_ms` is from
// CINEMATIC_START to CINEMATIC_END and null when it was skipped. Encoded
// strings are written like in the manifest.
static void MapperCin_Write(char **out, const MapperCinematics *cins, uint32_t map_id)
{
    Json_Appendf(out, "{\n  \"format\": 1,\n  \"map_id\": %u,\n  \"cinematics\": [", (unsigned)map_id);
    size_t written = 0;
    for (size_t group = 0; group < stbds_arrlenu(cins->done); ++group) {
        if (MapperCin_GroupOf(cins, group) != group) {
            continue;
        }
        const MapperCinematic *best = MapperCin_Best(cins, group);
        uint32_t seen = 0, watched = 0;
        for (size_t idx = group; idx < stbds_arrlenu(cins->done); ++idx) {
            if (MapperCin_GroupOf(cins, idx) == group) {
                ++seen;
                watched += cins->done[idx].skipped ? 0 : 1;
            }
        }
        Json_Appendf(out, "%s\n    {\"seen\": %u, \"watched\": %u, \"skipped\": %s",
            written++ ? "," : "", seen, watched, best->skipped ? "true" : "false");
        if (!best->skipped && best->start_ms >= 0 && best->end_ms >= best->start_ms) {
            Json_Appendf(out, ", \"duration_ms\": %" PRId64, best->end_ms - best->start_ms);
        } else {
            Json_Appendf(out, ", \"duration_ms\": null");
        }
        Json_Appendf(out, ", \"player_agent\": %u", best->player_agent);
        if (best->has_end_pos) {
            Json_Appendf(out, ",\n      \"end_position\": ");
            GmManifest_WritePos(out, best->end_pos);
        }
        if (best->has_end_rot) {
            Vec2f direction = { cosf(best->end_rot), sinf(best->end_rot) };
            Json_Appendf(out, ", \"end_direction\": ");
            GmManifest_WriteVec2(out, direction);
        }
        Json_Appendf(out, ",\n      \"script\": ");
        GmManifest_WriteHex(out, best->script, stbds_arrlenu(best->script));

        Json_Appendf(out, ",\n      \"texts\": [");
        for (size_t idx = 0; idx < stbds_arrlenu(best->texts); ++idx) {
            const MapperCinText *text = &best->texts[idx];
            Json_Appendf(out, "%s\n        {\"line\": %u, \"agent_id\": %u, \"speaker\": \"%s\", \"speaker_model_id\": \"0x%08X\", \"text\": ",
                idx ? "," : "", text->line, text->agent_id, MapperCin_SpeakerKind(text->model_id), text->model_id);
            GmManifest_WriteText(out, text->text, text->n_text);
            stbds_arrput(*out, '}');
        }
        Json_Appendf(out, "%s],\n      \"actors\": [", stbds_arrlenu(best->texts) ? "\n      " : "");
        for (size_t idx = 0; idx < stbds_arrlenu(best->actors); ++idx) {
            const MapperCinActor *actor = &best->actors[idx];
            Json_Appendf(out, "%s\n        {\"agent_id\": %u, \"model_id\": \"0x%08X\", \"position\": ",
                idx ? "," : "", actor->agent_id, actor->model_id);
            GmManifest_WritePos(out, actor->pos);
            Json_Appendf(out, ", \"created_ms\": %" PRId64 ", \"removed_ms\": ", actor->created_ms);
            if (actor->removed_ms >= 0) {
                Json_Appendf(out, "%" PRId64 "}", actor->removed_ms);
            } else {
                Json_Appendf(out, "null}");
            }
        }
        Json_Appendf(out, "%s],\n      \"triggers\": [", stbds_arrlenu(best->actors) ? "\n      " : "");
        bool first = true;
        for (size_t idx = group; idx < stbds_arrlenu(cins->done); ++idx) {
            if (MapperCin_GroupOf(cins, idx) == group) {
                MapperCin_WriteTrigger(out, &cins->done[idx].trigger, cins->done[idx].skipped, first);
                first = false;
            }
        }
        Json_Appendf(out, "\n      ],\n      \"timeline\": [");
        for (size_t idx = 0; idx < stbds_arrlenu(best->timeline); ++idx) {
            Json_Appendf(out, "%s\n        ", idx ? "," : "");
            MapperCin_WriteEvent(out, &best->timeline[idx]);
        }
        Json_Appendf(out, "%s]}", stbds_arrlenu(best->timeline) ? "\n      " : "");
    }
    Json_Appendf(out, "%s]\n}\n", written ? "\n  " : "");
}
