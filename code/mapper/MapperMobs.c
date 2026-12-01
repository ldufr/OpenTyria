#pragma once

// What the NPCs of a map do: where they walk (their patrol), when they start
// to fight and how far from the player they were then (aggro), the skills
// they use, the properties the server sends about them (health, energy,
// attacks), when they die and what they drop. Saved in `<map id>.mobs.json`
// and merged by NPC id over every map into `mobs/<npc id>.json` by
// `Mapper extract`.
//
// - An agent dies when bit 0x10 of its AGENT_UPDATE_EFFECTS gets set.
// - The server sends ITEM_DROP_SOURCE (360: the item agent and the agent it
//   came from) before the WORLD_CREATE_AGENT of an item that dropped. An item
//   whose source is an NPC that died is its drop.
// - An item on the ground (WORLD_CREATE_AGENT of an item) without a source
//   created less than MAPPER_DROP_MS after an NPC died and closer than
//   MAPPER_DROP_DISTANCE to it is its drop. Otherwise it's from the chest the
//   player opened (see MapperWorld.c) or it's just on the ground.
// - An NPC of a hostile team (see Mapper_IsHostileTeam) is engaged the first
//   time in a visit it's in a combat message: AGENT_PROPERTY_UPDATE_INT_TARGET
//   or _FLOAT_TARGET, AGENT_PROJECTILE_LAUNCHED or one of the skill messages
//   (226 to 232). The distance to the player then is its aggro distance.
// - The two agents of AGENT_PROPERTY_UPDATE_*_TARGET are written as fields 1
//   and 2 without saying which is the caster: that isn't confirmed yet.
// - The skill messages are counted by header since their names aren't
//   confirmed either (see opcodes.h).

#define MAPPER_EFFECT_DEAD   0x10
#define MAPPER_DROP_MS       5000
#define MAPPER_DROP_DISTANCE 600.0f
#define MAPPER_TRACK_STEP    100.0f
#define MAPPER_MAX_TRACK     300

typedef struct MapperTrackPoint {
    int64_t  t_ms;
    Vec2f    pos;
    uint16_t plane;
} MapperTrackPoint;

typedef struct MapperMobVisit {
    uint32_t          visit;
    MapperTrackPoint *track;
    bool              engaged;
    float             aggro_distance;
    int64_t           aggro_ms;
    bool              died;
} MapperMobVisit;

// What AGENT_PROPERTY_UPDATE_INT or _FLOAT said about an agent.
typedef struct MapperPropRange {
    uint16_t header;
    uint32_t prop;
    double   min;
    double   max;
    uint32_t count;
} MapperPropRange;

typedef struct MapperDrop {
    // The item like Mapper_WriteItem writes it.
    char    *item;
    uint32_t count;
    // ITEM_UPDATE_OWNER gave it to someone.
    uint32_t reserved;
} MapperDrop;

typedef struct MapperMob {
    uint32_t         model_id;
    uint32_t         team;
    MapperMobVisit  *visits;
    // a: header, b: skill id
    MapperCount     *skills;
    // a: header * 10 + the field the agent was in (1 or 2), b: property
    MapperCount     *combat;
    MapperPropRange *props;
    uint32_t         deaths;
    MapperDrop      *drops;
    // Drops whose CREATE_NAMED_ITEM or CREATE_UNNAMED_ITEM wasn't sent.
    uint32_t         missing_drops;
} MapperMob;

typedef struct { int64_t key; MapperMob value; } MapperMobEntry;
typedef struct { int64_t key; uint32_t value; } MapperEffectEntry;

typedef struct MapperDeath {
    int64_t key;
    Vec2f   pos;
    int64_t time_ms;
} MapperDeath;

// A drop of the instance by item id: who dropped it.
typedef struct MapperDropRef {
    int64_t mob_key;
    size_t  drop;
} MapperDropRef;
typedef struct { int64_t key; MapperDropRef value; } MapperDropRefEntry;
// The agent an item agent came from (ITEM_DROP_SOURCE) by item agent id.
typedef struct { int64_t key; int64_t value; } MapperItemSourceEntry;

typedef struct MapperMobs {
    // By the key of the agent in the collector.
    MapperMobEntry     *mobs;
    // The state of the instance.
    MapperEffectEntry  *effects;
    MapperDeath        *deaths;
    MapperDropRefEntry *drop_refs;
    MapperItemSourceEntry *item_sources;
    uint64_t            changes;
} MapperMobs;

static void MapperMobs_FreeMob(MapperMob *mob)
{
    for (size_t idx = 0; idx < stbds_arrlenu(mob->visits); ++idx) {
        stbds_arrfree(mob->visits[idx].track);
    }
    stbds_arrfree(mob->visits);
    stbds_arrfree(mob->skills);
    stbds_arrfree(mob->combat);
    stbds_arrfree(mob->props);
    for (size_t idx = 0; idx < stbds_arrlenu(mob->drops); ++idx) {
        free(mob->drops[idx].item);
    }
    stbds_arrfree(mob->drops);
}

static void MapperMobs_Free(MapperMobs *mobs)
{
    for (size_t idx = 0; idx < stbds_hmlenu(mobs->mobs); ++idx) {
        MapperMobs_FreeMob(&mobs->mobs[idx].value);
    }
    stbds_hmfree(mobs->mobs);
    stbds_hmfree(mobs->effects);
    stbds_arrfree(mobs->deaths);
    stbds_hmfree(mobs->drop_refs);
    stbds_hmfree(mobs->item_sources);
    memset(mobs, 0, sizeof(*mobs));
}

static void MapperMobs_NewInstance(MapperMobs *mobs)
{
    stbds_hmfree(mobs->effects);
    stbds_arrsetlen(mobs->deaths, 0);
    stbds_hmfree(mobs->drop_refs);
    stbds_hmfree(mobs->item_sources);
}

// The record of the NPC `agent_id` of the instance or NULL when it isn't an
// NPC of the map.
static MapperMob* MapperMobs_Get(MapperMobs *mobs, GenPopCollector *pop, int64_t agent_id, int64_t *key_out)
{
    int64_t key = GenPop_AgentKey(pop, agent_id);
    GenPopAgent *agent = key >= 0 ? GenPop_FindAgent(pop, key) : NULL;
    if (agent == NULL) {
        return NULL;
    }
    uint32_t model_id = GenPop_U32(agent->create, 1);
    if ((model_id >> 28) != GEN_POP_NPC_BASE) {
        return NULL;
    }
    if (key_out != NULL) {
        *key_out = key;
    }
    ptrdiff_t idx = stbds_hmgeti(mobs->mobs, key);
    if (idx < 0) {
        MapperMob mob = {0};
        mob.model_id = model_id;
        mob.team = GenPop_U32(agent->create, 11);
        stbds_hmput(mobs->mobs, key, mob);
        idx = stbds_hmgeti(mobs->mobs, key);
    }
    return &mobs->mobs[idx].value;
}

static MapperMobVisit* MapperMobs_Visit(MapperMob *mob, uint32_t visit)
{
    for (size_t idx = 0; idx < stbds_arrlenu(mob->visits); ++idx) {
        if (mob->visits[idx].visit == visit) {
            return &mob->visits[idx];
        }
    }
    MapperMobVisit entry = {0};
    entry.visit = visit;
    entry.aggro_distance = -1.0f;
    entry.aggro_ms = -1;
    stbds_arrput(mob->visits, entry);
    return &stbds_arrlast(mob->visits);
}

// Where the agent `agent_id` of the instance is according to the collector.
static bool MapperMobs_AgentPos(GenPopCollector *pop, int64_t agent_id, GenPopPoint *pos)
{
    ptrdiff_t idx = stbds_hmgeti(pop->positions, agent_id);
    if (idx < 0) {
        return false;
    }
    *pos = pop->positions[idx].value;
    return true;
}

typedef struct MapperMobContext {
    GenPopCollector *pop;
    uint32_t         visit;
    int64_t          time_ms;
    int64_t          ms_after_load;
    bool             has_player_pos;
    Vec2f            player_pos;
} MapperMobContext;

static void MapperMobs_Engage(MapperMobs *mobs, const MapperMobContext *ctx, int64_t agent_id)
{
    MapperMob *mob = MapperMobs_Get(mobs, ctx->pop, agent_id, NULL);
    if (mob == NULL || !Mapper_IsHostileTeam(mob->team)) {
        return;
    }
    MapperMobVisit *visit = MapperMobs_Visit(mob, ctx->visit);
    if (visit->engaged) {
        return;
    }
    visit->engaged = true;
    visit->aggro_ms = ctx->ms_after_load;
    GenPopPoint pos;
    if (ctx->has_player_pos && MapperMobs_AgentPos(ctx->pop, agent_id, &pos)) {
        visit->aggro_distance = GenPop_Distance(pos.pos, ctx->player_pos);
    }
    ++mobs->changes;
}

static void MapperMobs_Prop(MapperMob *mob, uint16_t header, uint32_t prop, double value)
{
    for (size_t idx = 0; idx < stbds_arrlenu(mob->props); ++idx) {
        MapperPropRange *range = &mob->props[idx];
        if (range->header == header && range->prop == prop) {
            range->min = fmin(range->min, value);
            range->max = fmax(range->max, value);
            ++range->count;
            return;
        }
    }
    MapperPropRange range = { header, prop, value, value, 1 };
    stbds_arrput(mob->props, range);
}

static double MapperMobs_FloatBits(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof(value));
    return (double)value;
}

// A message of the server. Runs before the collector reads it.
static void MapperMobs_Feed(MapperMobs *mobs, const MapperMobContext *ctx, int64_t header, const GenPopFields *v)
{
    GenPopCollector *pop = ctx->pop;
    switch (header) {
    case 360: // ITEM_DROP_SOURCE
        stbds_hmput(mobs->item_sources, GenPop_Int(v, 0), GenPop_AgentKey(pop, GenPop_Int(v, 1)));
        break;
    case 41: case 42: case 44: { // AGENT_MOVE_TO_POINT, AGENT_UPDATE_DESTINATION, AGENT_UPDATE_POSITION
        MapperMob *mob = MapperMobs_Get(mobs, pop, GenPop_Int(v, 0), NULL);
        if (mob == NULL) {
            break;
        }
        MapperMobVisit *visit = MapperMobs_Visit(mob, ctx->visit);
        MapperTrackPoint point = { ctx->ms_after_load, GenPop_Vec2(GenPop_Field(v, 1)), (uint16_t)GenPop_Int(v, 2) };
        size_t count = stbds_arrlenu(visit->track);
        if (count >= MAPPER_MAX_TRACK) {
            break;
        }
        if (count != 0 && visit->track[count - 1].plane == point.plane &&
            GenPop_Distance(visit->track[count - 1].pos, point.pos) < MAPPER_TRACK_STEP) {
            break;
        }
        stbds_arrput(visit->track, point);
        ++mobs->changes;
        break;
    }
    case 160: case 163: { // AGENT_PROPERTY_UPDATE_INT_TARGET, _FLOAT_TARGET
        uint32_t prop = GenPop_U32(v, 0);
        for (size_t field = 1; field <= 2; ++field) {
            int64_t agent_id = GenPop_Int(v, field);
            MapperMob *mob = MapperMobs_Get(mobs, pop, agent_id, NULL);
            if (mob != NULL) {
                Mapper_Count(&mob->combat, (uint32_t)(header * 10 + field), prop, 1);
                MapperMobs_Engage(mobs, ctx, agent_id);
                ++mobs->changes;
            }
        }
        break;
    }
    case 164: { // AGENT_PROJECTILE_LAUNCHED
        MapperMob *mob = MapperMobs_Get(mobs, pop, GenPop_Int(v, 0), NULL);
        if (mob != NULL) {
            Mapper_Count(&mob->combat, 164 * 10 + 1, 0, 1);
            MapperMobs_Engage(mobs, ctx, GenPop_Int(v, 0));
            ++mobs->changes;
        }
        break;
    }
    case 226: case 227: case 228: case 229: case 230: case 231: case 232: { // the skill messages
        MapperMob *mob = MapperMobs_Get(mobs, pop, GenPop_Int(v, 0), NULL);
        if (mob != NULL) {
            Mapper_Count(&mob->skills, (uint32_t)header, GenPop_U32(v, 1), 1);
            MapperMobs_Engage(mobs, ctx, GenPop_Int(v, 0));
            ++mobs->changes;
        }
        break;
    }
    case 159: case 162: { // AGENT_PROPERTY_UPDATE_INT, _FLOAT
        MapperMob *mob = MapperMobs_Get(mobs, pop, GenPop_Int(v, 1), NULL);
        if (mob != NULL) {
            uint32_t value = GenPop_U32(v, 2);
            MapperMobs_Prop(mob, (uint16_t)header, GenPop_U32(v, 0), header == 162 ? MapperMobs_FloatBits(value) : (double)(int32_t)value);
            ++mobs->changes;
        }
        break;
    }
    case 241: { // AGENT_UPDATE_EFFECTS
        int64_t agent_id = GenPop_Int(v, 0);
        uint32_t effects = GenPop_U32(v, 1);
        ptrdiff_t idx = stbds_hmgeti(mobs->effects, agent_id);
        uint32_t before = idx >= 0 ? mobs->effects[idx].value : 0;
        stbds_hmput(mobs->effects, agent_id, effects);
        if ((before & MAPPER_EFFECT_DEAD) != 0 || (effects & MAPPER_EFFECT_DEAD) == 0) {
            break;
        }
        int64_t key;
        MapperMob *mob = MapperMobs_Get(mobs, pop, agent_id, &key);
        if (mob == NULL) {
            break;
        }
        ++mob->deaths;
        MapperMobs_Visit(mob, ctx->visit)->died = true;
        GenPopPoint pos;
        if (MapperMobs_AgentPos(pop, agent_id, &pos)) {
            MapperDeath death = { key, pos.pos, ctx->time_ms };
            if (stbds_arrlenu(mobs->deaths) >= 64) {
                stbds_arrdel(mobs->deaths, 0);
            }
            stbds_arrput(mobs->deaths, death);
        }
        ++mobs->changes;
        break;
    }
    case 309: { // ITEM_UPDATE_OWNER
        ptrdiff_t idx = stbds_hmgeti(mobs->drop_refs, GenPop_Int(v, 0));
        if (idx >= 0) {
            MapperDropRef ref = mobs->drop_refs[idx].value;
            ptrdiff_t mob = stbds_hmgeti(mobs->mobs, ref.mob_key);
            if (mob >= 0 && ref.drop < stbds_arrlenu(mobs->mobs[mob].value.drops)) {
                ++mobs->mobs[mob].value.drops[ref.drop].reserved;
                ++mobs->changes;
            }
        }
        break;
    }
    }
}

static void MapperMobs_AddDrop(MapperMob *mob, char *item, MapperDrop **added)
{
    for (size_t idx = 0; idx < stbds_arrlenu(mob->drops); ++idx) {
        if (strcmp(mob->drops[idx].item, item) == 0) {
            ++mob->drops[idx].count;
            free(item);
            *added = &mob->drops[idx];
            return;
        }
    }
    MapperDrop drop = { item, 1, 0 };
    stbds_arrput(mob->drops, drop);
    *added = &stbds_arrlast(mob->drops);
}

// An item on the ground was created (WORLD_CREATE_AGENT `v` of an item).
// Returns true when it's the drop of an NPC that just died.
static bool MapperMobs_OnItemAgent(MapperMobs *mobs, const MapperMobContext *ctx, const GenPopFields *v)
{
    int64_t item_id = GenPop_Int(v, 1);
    Vec2f pos = GenPop_Vec2(GenPop_Field(v, 4));
    const MapperDeath *best = NULL;
    ptrdiff_t source = stbds_hmgeti(mobs->item_sources, GenPop_Int(v, 0));
    if (source >= 0) {
        // The server said where it came from: a chest when it isn't an NPC
        // that died.
        int64_t key = mobs->item_sources[source].value;
        for (size_t idx = 0; idx < stbds_arrlenu(mobs->deaths) && best == NULL; ++idx) {
            if (key >= 0 && mobs->deaths[idx].key == key) {
                best = &mobs->deaths[idx];
            }
        }
        stbds_hmdel(mobs->item_sources, GenPop_Int(v, 0));
    } else {
        float best_distance = MAPPER_DROP_DISTANCE;
        for (size_t idx = 0; idx < stbds_arrlenu(mobs->deaths); ++idx) {
            const MapperDeath *death = &mobs->deaths[idx];
            float distance = GenPop_Distance(death->pos, pos);
            if (ctx->time_ms - death->time_ms <= MAPPER_DROP_MS && distance < best_distance) {
                best = death;
                best_distance = distance;
            }
        }
    }
    if (best == NULL) {
        return false;
    }
    ptrdiff_t idx = stbds_hmgeti(mobs->mobs, best->key);
    if (idx < 0) {
        return false;
    }
    MapperMob *mob = &mobs->mobs[idx].value;
    char *item = Mapper_ItemJson(&ctx->pop->trace, GEN_POP_KEY(ctx->pop->instance, item_id));
    if (item == NULL) {
        ++mob->missing_drops;
    } else {
        MapperDrop *drop;
        MapperMobs_AddDrop(mob, item, &drop);
        MapperDropRef ref = { best->key, (size_t)(drop - mob->drops) };
        stbds_hmput(mobs->drop_refs, item_id, ref);
    }
    ++mobs->changes;
    return true;
}

// "char" for the team token 0x63686172 or its number when it isn't four
// letters.
static void MapperMobs_WriteTeam(char **out, uint32_t team)
{
    char text[5];
    bool printable = true;
    for (int idx = 0; idx < 4; ++idx) {
        text[idx] = (char)(team >> (24 - idx * 8));
        printable = printable && text[idx] >= 'a' && text[idx] <= 'z';
    }
    text[4] = 0;
    if (printable) {
        Json_Appendf(out, "\"%s\"", text);
    } else {
        Json_Appendf(out, "\"0x%08X\"", team);
    }
}

// What `mob` did: the parts of an agent of `<map id>.mobs.json` that
// `mobs/<npc id>.json` has too.
static void MapperMobs_WriteStats(char **out, const MapperMob *mob, const char *indent)
{
    Json_Appendf(out, ",\n%s\"skills\": [", indent);
    for (size_t idx = 0; idx < stbds_arrlenu(mob->skills); ++idx) {
        const MapperCount *count = &mob->skills[idx];
        Json_Appendf(out, "%s{\"header\": %u, \"name\": \"%s\", \"skill_id\": %u, \"count\": %u}", idx ? ", " : "",
            count->a, Mapper_MsgName(false, (uint16_t)count->a), count->b, count->count);
    }
    Json_Appendf(out, "],\n%s\"combat\": [", indent);
    for (size_t idx = 0; idx < stbds_arrlenu(mob->combat); ++idx) {
        const MapperCount *count = &mob->combat[idx];
        Json_Appendf(out, "%s{\"name\": \"%s\", \"agent_field\": %u, \"prop\": %u, \"count\": %u}", idx ? ", " : "",
            Mapper_MsgName(false, (uint16_t)(count->a / 10)), count->a % 10, count->b, count->count);
    }
    Json_Appendf(out, "],\n%s\"properties\": [", indent);
    for (size_t idx = 0; idx < stbds_arrlenu(mob->props); ++idx) {
        const MapperPropRange *range = &mob->props[idx];
        Json_Appendf(out, "%s{\"name\": \"%s\", \"prop\": %u, \"min\": %.9g, \"max\": %.9g, \"count\": %u}", idx ? ", " : "",
            Mapper_MsgName(false, range->header), range->prop, range->min, range->max, range->count);
    }
    Json_Appendf(out, "],\n%s\"deaths\": %u, \"missing_drop_items\": %u, \"drops\": [", indent, mob->deaths, mob->missing_drops);
    for (size_t idx = 0; idx < stbds_arrlenu(mob->drops); ++idx) {
        const MapperDrop *drop = &mob->drops[idx];
        Json_Appendf(out, "%s\n%s  {\"count\": %u, \"reserved\": %u, \"item\": %s}", idx ? "," : "", indent,
            drop->count, drop->reserved, drop->item);
    }
    if (stbds_arrlenu(mob->drops) != 0) {
        Json_Appendf(out, "\n%s", indent);
    }
    stbds_arrput(*out, ']');
}

static int MapperMobs_CompareKeys(const void *left, const void *right)
{
    int64_t a = *(const int64_t *)left, b = *(const int64_t *)right;
    return (a > b) - (a < b);
}

// `<map id>.mobs.json`: every NPC that walked, fought, died or was spawned
// during play.
static void MapperMobs_Write(char **out, MapperMobs *mobs, GenPopCollector *pop, uint32_t map_id)
{
    int64_t *keys = NULL;
    for (size_t idx = 0; idx < stbds_hmlenu(pop->trace.agents); ++idx) {
        const GenPopAgent *agent = &pop->trace.agents[idx].value;
        int64_t key = pop->trace.agents[idx].key;
        bool npc = (GenPop_Int(agent->create, 1) >> 28) == GEN_POP_NPC_BASE;
        if (npc && (agent->spawned || stbds_hmgeti(mobs->mobs, key) >= 0)) {
            stbds_arrput(keys, key);
        }
    }
    if (stbds_arrlenu(keys) > 1) {
        qsort(keys, stbds_arrlenu(keys), sizeof(*keys), MapperMobs_CompareKeys);
    }

    Json_Appendf(out, "{\n  \"format\": 1,\n  \"map_id\": %u,\n  \"agents\": [", (unsigned)map_id);
    for (size_t idx = 0; idx < stbds_arrlenu(keys); ++idx) {
        GenPopAgent *agent = GenPop_FindAgent(pop, keys[idx]);
        uint32_t model_id = GenPop_U32(agent->create, 1);
        Json_Appendf(out, "%s\n    {\"npc_id\": %u", idx ? "," : "", model_id & 0x0FFFFFFF);
        char *name = Mapper_AgentName(&pop->trace, agent);
        if (name != NULL) {
            Json_Appendf(out, ", \"name_text\": ");
            MapperText_AppendJsonString(out, name);
            free(name);
        }
        Json_Appendf(out, ", \"model_id\": \"0x%08X\", \"team\": ", model_id);
        MapperMobs_WriteTeam(out, GenPop_U32(agent->create, 11));
        Json_Appendf(out, ", \"position\": ");
        GmManifest_WritePos(out, GenPop_AgentPos(agent));
        Json_Appendf(out, ", \"seen_at_load\": %s, \"in_population\": %s",
            agent->at_load ? "true" : "false", GenPop_KeepAgent(&pop->trace, agent) ? "true" : "false");
        if (agent->party) {
            Json_Appendf(out, ", \"party\": true");
        }
        if (agent->spawned || agent->spawn_ms >= 0) {
            Json_Appendf(out, ", \"spawned\": {\"ms_after_load\": %" PRId64 ", \"distance_to_player\": %.0f}",
                agent->spawn_ms, (double)agent->spawn_distance);
        }
        ptrdiff_t mob_idx = stbds_hmgeti(mobs->mobs, keys[idx]);
        if (mob_idx >= 0) {
            const MapperMob *mob = &mobs->mobs[mob_idx].value;
            Json_Appendf(out, ",\n      \"visits\": [");
            for (size_t jdx = 0; jdx < stbds_arrlenu(mob->visits); ++jdx) {
                const MapperMobVisit *visit = &mob->visits[jdx];
                Json_Appendf(out, "%s\n        {\"visit\": %u, \"died\": %s, \"aggro\": ", jdx ? "," : "",
                    visit->visit, visit->died ? "true" : "false");
                if (visit->engaged) {
                    Json_Appendf(out, "{\"ms_after_load\": %" PRId64 ", \"distance_to_player\": ", visit->aggro_ms);
                    if (visit->aggro_distance >= 0) {
                        Json_Appendf(out, "%.0f}", (double)visit->aggro_distance);
                    } else {
                        Json_Appendf(out, "null}");
                    }
                } else {
                    Json_Appendf(out, "null");
                }
                Json_Appendf(out, ", \"track\": [");
                for (size_t kdx = 0; kdx < stbds_arrlenu(visit->track); ++kdx) {
                    const MapperTrackPoint *point = &visit->track[kdx];
                    Json_Appendf(out, "%s[%" PRId64 ", %.0f, %.0f, %u]", kdx ? ", " : "", point->t_ms,
                        (double)point->pos.x, (double)point->pos.y, (unsigned)point->plane);
                }
                Json_Appendf(out, "]}");
            }
            Json_Appendf(out, "%s]", stbds_arrlenu(mob->visits) ? "\n      " : "");
            MapperMobs_WriteStats(out, mob, "      ");
        }
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s]\n}\n", stbds_arrlenu(keys) ? "\n  " : "");
    stbds_arrfree(keys);
}
