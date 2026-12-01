#pragma once

// What else happens on a map: where the player left it and to which map
// (portals and travel), the mission (objectives, progress and the reward),
// the items that came out of chests and the items found on the ground.
// MapperCore.c writes it with the spawn points, the map objects that changed
// during play and the gadgets in `<map id>.world.json`.

#define MAPPER_MAX_GROUND_ITEMS 200
#define MAPPER_MAX_MISSION_MSGS 20
#define MAPPER_SAME_EXIT        300.0f

// Where the player left the map (a `map_exit` line, see MapperArchive.c).
typedef struct MapperExit {
    uint32_t to_map_id;
    // "portal" (walked out), "travel" (the world map), "mission" (entered the
    // mission), "return" (back to the outpost), "guild_hall", "dialog" (an NPC
    // sent the party), "district" (the same map) or "unknown".
    char     kind[16];
    bool     has_pos;
    Vec2f    pos;
    bool     live;
    uint32_t seen;
} MapperExit;

typedef struct MapperObjective2 {
    uint32_t objective_id;
    uint32_t type;
    char    *add;      // MISSION_OBJECTIVE_ADD
    char   **updates;  // MISSION_OBJECTIVE_UPDATE_STRING, every different one
    uint32_t completed;
} MapperObjective2;

// The different fields of a message with how often each came.
typedef struct MapperSeenMsg {
    uint16_t header;
    char    *fields;
    uint32_t seen;
} MapperSeenMsg;

typedef struct MapperGroundItem {
    char    *item;
    Vec2f    pos;
    uint16_t plane;
    int64_t  ms_after_load;
} MapperGroundItem;

// The items that came out of a gadget the player opened.
typedef struct MapperChestDrops {
    int64_t     key;
    MapperDrop *drops;
    uint32_t    opened;
} MapperChestDrops;

typedef struct MapperWorld {
    MapperExit       *exits;
    MapperObjective2 *objectives;
    MapperSeenMsg    *mission;
    MapperGroundItem *ground;
    MapperChestDrops *chests;
    // The gadget the player opened last (INTERACT_GADGET or OPEN_CHEST) in
    // this instance or -1.
    int64_t           chest_key;
    Vec2f             chest_pos;
    int64_t           chest_ms;
    uint64_t          changes;
} MapperWorld;

static void MapperWorld_Init(MapperWorld *world)
{
    memset(world, 0, sizeof(*world));
    world->chest_key = -1;
}

static void MapperWorld_Free(MapperWorld *world)
{
    stbds_arrfree(world->exits);
    for (size_t idx = 0; idx < stbds_arrlenu(world->objectives); ++idx) {
        free(world->objectives[idx].add);
        for (size_t jdx = 0; jdx < stbds_arrlenu(world->objectives[idx].updates); ++jdx) {
            free(world->objectives[idx].updates[jdx]);
        }
        stbds_arrfree(world->objectives[idx].updates);
    }
    stbds_arrfree(world->objectives);
    for (size_t idx = 0; idx < stbds_arrlenu(world->mission); ++idx) {
        free(world->mission[idx].fields);
    }
    stbds_arrfree(world->mission);
    for (size_t idx = 0; idx < stbds_arrlenu(world->ground); ++idx) {
        free(world->ground[idx].item);
    }
    stbds_arrfree(world->ground);
    for (size_t idx = 0; idx < stbds_arrlenu(world->chests); ++idx) {
        for (size_t jdx = 0; jdx < stbds_arrlenu(world->chests[idx].drops); ++jdx) {
            free(world->chests[idx].drops[jdx].item);
        }
        stbds_arrfree(world->chests[idx].drops);
    }
    stbds_arrfree(world->chests);
    MapperWorld_Init(world);
}

static void MapperWorld_NewInstance(MapperWorld *world)
{
    world->chest_key = -1;
}

// A `map_exit` line of the mapper.
static void MapperWorld_FeedExit(MapperWorld *world, const JsonValue *msg)
{
    MapperExit exit = {0};
    const JsonValue *to = Json_Get(msg, "to_map_id");
    if (!GenPop_IsNumber(to)) {
        return;
    }
    exit.to_map_id = (uint32_t)GenPop_ToInt(to);
    const JsonValue *kind = Json_Get(msg, "kind");
    for (size_t idx = 0; kind != NULL && kind->type == JsonType_String && idx < kind->len && idx + 1 < sizeof(exit.kind); ++idx) {
        exit.kind[idx] = kind->str[idx] < 0x80 ? (char)kind->str[idx] : '?';
    }
    const JsonValue *pos = Json_Get(msg, "position");
    if (pos != NULL && pos->type == JsonType_Array && pos->count >= 2 && GenPop_IsNumber(&pos->items[0]) && GenPop_IsNumber(&pos->items[1])) {
        exit.has_pos = true;
        exit.pos.x = GenPop_ToFloat(&pos->items[0]);
        exit.pos.y = GenPop_ToFloat(&pos->items[1]);
    }
    const JsonValue *live = Json_Get(msg, "live");
    exit.live = live != NULL && live->type == JsonType_Bool && live->boolean;
    exit.seen = 1;
    for (size_t idx = 0; idx < stbds_arrlenu(world->exits); ++idx) {
        MapperExit *other = &world->exits[idx];
        bool same_place = other->has_pos == exit.has_pos && (!exit.has_pos || GenPop_Distance(other->pos, exit.pos) < MAPPER_SAME_EXIT);
        if (other->to_map_id == exit.to_map_id && strcmp(other->kind, exit.kind) == 0 && same_place) {
            ++other->seen;
            ++world->changes;
            return;
        }
    }
    stbds_arrput(world->exits, exit);
    ++world->changes;
}

static MapperObjective2* MapperWorld_Objective(MapperWorld *world, uint32_t objective_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(world->objectives); ++idx) {
        if (world->objectives[idx].objective_id == objective_id) {
            return &world->objectives[idx];
        }
    }
    MapperObjective2 objective = {0};
    objective.objective_id = objective_id;
    stbds_arrput(world->objectives, objective);
    return &stbds_arrlast(world->objectives);
}

static bool MapperWorld_AddUniqueText(char ***list, char *fields)
{
    for (size_t idx = 0; idx < stbds_arrlenu(*list); ++idx) {
        if (strcmp((*list)[idx], fields) == 0) {
            free(fields);
            return false;
        }
    }
    stbds_arrput(*list, fields);
    return true;
}

static void MapperWorld_SeeMsg(MapperWorld *world, uint16_t header, const GenPopFields *v)
{
    char *fields = Mapper_FieldsJson(v);
    size_t of_header = 0;
    for (size_t idx = 0; idx < stbds_arrlenu(world->mission); ++idx) {
        MapperSeenMsg *msg = &world->mission[idx];
        if (msg->header == header) {
            ++of_header;
            if (strcmp(msg->fields, fields) == 0) {
                ++msg->seen;
                free(fields);
                return;
            }
        }
    }
    if (of_header >= MAPPER_MAX_MISSION_MSGS) {
        free(fields);
        return;
    }
    MapperSeenMsg msg = { header, fields, 1 };
    stbds_arrput(world->mission, msg);
    ++world->changes;
}

// A message of the server.
static void MapperWorld_Feed(MapperWorld *world, int64_t header, const GenPopFields *v)
{
    switch (header) {
    case 187: { // MISSION_OBJECTIVE_ADD
        MapperObjective2 *objective = MapperWorld_Objective(world, GenPop_U32(v, 0));
        if (objective->add == NULL) {
            objective->type = GenPop_U32(v, 1);
            objective->add = Mapper_FieldsJson(v);
            ++world->changes;
        }
        break;
    }
    case 188: // MISSION_OBJECTIVE_COMPLETE
        ++MapperWorld_Objective(world, GenPop_U32(v, 0))->completed;
        ++world->changes;
        break;
    case 189: // MISSION_OBJECTIVE_UPDATE_STRING
        if (MapperWorld_AddUniqueText(&MapperWorld_Objective(world, GenPop_U32(v, 0))->updates, Mapper_FieldsJson(v))) {
            ++world->changes;
        }
        break;
    case 185: case 186:             // MISSION_INFOBOX_ADD, MISSION_STREAM_START
    case 108:                       // DUNGEON_REWARD
    case 250: case 251:             // VANQUISH_PROGRESS, VANQUISH_COMPLETE
    case 379:                       // INSTANCE_SHOW_WIN
    case 417: case 419:             // CREATE_MISSION_PROGRESS, UPDATE_MISSION_PROGRESS
        MapperWorld_SeeMsg(world, (uint16_t)header, v);
        break;
    }
}

// The player opened the gadget `key` at `pos`.
static void MapperWorld_OpenGadget(MapperWorld *world, int64_t key, Vec2f pos, int64_t time_ms)
{
    world->chest_key = key;
    world->chest_pos = pos;
    world->chest_ms = time_ms;
}

static MapperChestDrops* MapperWorld_Chest(MapperWorld *world, int64_t key)
{
    for (size_t idx = 0; idx < stbds_arrlenu(world->chests); ++idx) {
        if (world->chests[idx].key == key) {
            return &world->chests[idx];
        }
    }
    MapperChestDrops chest = { key, NULL, 0 };
    stbds_arrput(world->chests, chest);
    return &stbds_arrlast(world->chests);
}

// An item on the ground that isn't the drop of an NPC (see MapperMobs.c).
static void MapperWorld_OnItemAgent(MapperWorld *world, GenPopCollector *pop, int64_t time_ms, int64_t ms_after_load, const GenPopFields *v)
{
    int64_t item_id = GenPop_Int(v, 1);
    Vec2f pos = GenPop_Vec2(GenPop_Field(v, 4));
    char *item = Mapper_ItemJson(&pop->trace, GEN_POP_KEY(pop->instance, item_id));
    if (item == NULL) {
        char *missing = NULL;
        Json_Appendf(&missing, "{\"id\": %u, \"missing\": true}", (unsigned)item_id);
        item = Mapper_StrDup(missing, stbds_arrlenu(missing));
        stbds_arrfree(missing);
    }
    if (world->chest_key >= 0 && time_ms - world->chest_ms <= MAPPER_DROP_MS &&
        GenPop_Distance(world->chest_pos, pos) < MAPPER_DROP_DISTANCE) {
        MapperChestDrops *chest = MapperWorld_Chest(world, world->chest_key);
        for (size_t idx = 0; idx < stbds_arrlenu(chest->drops); ++idx) {
            if (strcmp(chest->drops[idx].item, item) == 0) {
                ++chest->drops[idx].count;
                free(item);
                ++world->changes;
                return;
            }
        }
        MapperDrop drop = { item, 1, 0 };
        stbds_arrput(chest->drops, drop);
        ++world->changes;
        return;
    }
    if (stbds_arrlenu(world->ground) >= MAPPER_MAX_GROUND_ITEMS) {
        free(item);
        return;
    }
    MapperGroundItem ground = { item, pos, (uint16_t)GenPop_Int(v, 5), ms_after_load };
    stbds_arrput(world->ground, ground);
    ++world->changes;
}

static void MapperWorld_WriteDrops(char **out, const MapperDrop *drops, const char *indent)
{
    stbds_arrput(*out, '[');
    for (size_t idx = 0; idx < stbds_arrlenu(drops); ++idx) {
        Json_Appendf(out, "%s\n%s  {\"count\": %u, \"item\": %s}", idx ? "," : "", indent, drops[idx].count, drops[idx].item);
    }
    if (stbds_arrlenu(drops) != 0) {
        Json_Appendf(out, "\n%s", indent);
    }
    stbds_arrput(*out, ']');
}

// The members of `<map id>.world.json` that come from MapperWorld.
static void MapperWorld_Write(char **out, const MapperWorld *world)
{
    Json_Appendf(out, ",\n  \"exits\": [");
    for (size_t idx = 0; idx < stbds_arrlenu(world->exits); ++idx) {
        const MapperExit *exit = &world->exits[idx];
        Json_Appendf(out, "%s\n    {\"to_map_id\": %u, \"kind\": \"%s\", \"seen\": %u", idx ? "," : "",
            exit->to_map_id, exit->kind, exit->seen);
        if (exit->has_pos) {
            Json_Appendf(out, ", \"position\": ");
            GmManifest_WriteVec2(out, exit->pos);
            Json_Appendf(out, ", \"position_live\": %s", exit->live ? "true" : "false");
        }
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s],\n  \"mission\": {\"objectives\": [", stbds_arrlenu(world->exits) ? "\n  " : "");
    for (size_t idx = 0; idx < stbds_arrlenu(world->objectives); ++idx) {
        const MapperObjective2 *objective = &world->objectives[idx];
        Json_Appendf(out, "%s\n      {\"objective_id\": %u, \"type\": %u, \"completed\": %u, \"add\": %s, \"updates\": [",
            idx ? "," : "", objective->objective_id, objective->type, objective->completed,
            objective->add != NULL ? objective->add : "null");
        for (size_t jdx = 0; jdx < stbds_arrlenu(objective->updates); ++jdx) {
            Json_Appendf(out, "%s%s", jdx ? ", " : "", objective->updates[jdx]);
        }
        Json_Appendf(out, "]}");
    }
    Json_Appendf(out, "%s],\n    \"messages\": [", stbds_arrlenu(world->objectives) ? "\n    " : "");
    for (size_t idx = 0; idx < stbds_arrlenu(world->mission); ++idx) {
        const MapperSeenMsg *msg = &world->mission[idx];
        Json_Appendf(out, "%s\n      {\"name\": \"%s\", \"header\": %u, \"seen\": %u, \"fields\": %s}", idx ? "," : "",
            Mapper_MsgName(false, msg->header), (unsigned)msg->header, msg->seen, msg->fields);
    }
    Json_Appendf(out, "%s]},\n  \"ground_items\": [", stbds_arrlenu(world->mission) ? "\n    " : "");
    for (size_t idx = 0; idx < stbds_arrlenu(world->ground); ++idx) {
        const MapperGroundItem *ground = &world->ground[idx];
        GmPos pos = { 0 };
        pos.v2 = ground->pos;
        pos.plane = ground->plane;
        Json_Appendf(out, "%s\n    {\"position\": ", idx ? "," : "");
        GmManifest_WritePos(out, pos);
        Json_Appendf(out, ", \"ms_after_load\": %" PRId64 ", \"item\": %s}", ground->ms_after_load, ground->item);
    }
    Json_Appendf(out, "%s]", stbds_arrlenu(world->ground) ? "\n  " : "");
}
