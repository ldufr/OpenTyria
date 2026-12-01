#pragma once

// `Mapper gen-map-population`: writes the population of a map manifest from
// an official trace. Only the mapper uses it so it isn't part of OpenTyria.
//
// Reads a trace recorded with `trace-packets` against the official servers (see
// CLAUDE.md) and writes what OpenTyria sends to populate the map: the NPC
// types, the gadget models, the NPCs and gadgets, the weapons the NPCs hold,
// the map objects and the instance manifest. See GmMapManifest.h.
//
//   Mapper gen-map-population TRACE... MAP_ID [NAME] -o data/maps/<MAP_ID>.json
//
// Several traces (plain or .jsonl.gz like the files of the mapper's archive)
// are read in order like the visits of one recording. When the output file
// exists only its population is replaced. The map file, spawn points, intro and
// story are kept and so are the chest drops of the professions the traces don't
// have (GenPop_KeepChestDrops). A new file gets the map file and the spawn point
// of the trace.
//
// Player characters and their minipets aren't part of the map so they're left
// out. An agent is written as the official servers created it the first time it
// appeared in the trace. The official servers only send the agents near the
// camera so an agent that never got close to it isn't in the trace.
//
// A trace can hold several visits of the map. Each INSTANCE_LOAD_HEAD starts a
// new instance where agent and item ids start over. An agent of a later visit
// is the same as one of an earlier visit when it has the same model and stands
// at the same place or when it has the same model and the same agent id (an NPC
// that walks around). Every other agent is added. The mapper (code/mapper) feeds
// the messages one at a time with GenPop_Feed while the client plays.
//
// A cinematic creates actors that play their part and are removed before it
// ends. They aren't part of the map. The messages about an agent created
// during a cinematic are held until it ends and only the agents still there
// then are added. A map that only plays a cinematic (the Nightfall intro)
// transfers the player right after its end so the agents left then aren't
// added when TRANSFER_GAME_SERVER_INFO follows the end before anything else
// happens. The map objects a cinematic opens or closes aren't kept either. The mapper records the cinematic itself (see MapperCinematics.c).
//
// Some agents are seen but aren't part of the map so they're kept out of the
// population:
//
//   - Items on the ground (loot and dropped items). Their item ids only exist
//     in the instance they were seen in. The items a chest drops when it
//     opens (ITEM_DROP_SOURCE names the gadget) are kept with the chest as
//     its `chest` with the 277 it got when it opened.
//   - Heroes and henchmen of the party (PARTY_HERO_ADD and
//     PARTY_HENCHMAN_ADD).
//   - Agents created during play close to the player: spirits, summons and
//     ambushes. The official servers send the agents that come into range at
//     about 4000 units or more so an agent created closer than
//     GEN_POP_SPAWN_DISTANCE more than GEN_POP_LOAD_GRACE_MS after the map
//     loaded was spawned there. The mapper lists them in `<map id>.mobs.json`.
//
// The position of an agent is where it was when the client first saw it. An
// agent that walks is often first seen on its way so a sighting made while the
// map loads (when the agents stand where they spawn) replaces it. The places
// an agent walked to are kept in `track` so an agent of a later visit that's
// first seen somewhere on that way is the same one.
//
// The agents are written in the order of their ids. Another agent at the id
// of an earlier visit's belongs to another population of the map (a visit
// that took another branch of the story) and is left out. `before_player` says how many have an id below the
// player's agent in the first visit: on 490 the official
// servers create the map objects then the player then the chest and the NPCs.
// The allies of the player get AGENT_CREATE_NPC, their level and their
// profession before WORLD_CREATE_AGENT and they're kept with the agent.
//
// An NPC type whose agents fought gets `combat`: their max health, the time
// between their attacks, the damage of their hits, the experience of their
// death and what they dropped (see GenPop_FeedCombat). The items they dropped
// come after those of the chests.
//
// A map object (MANIPULATE_MAP_OBJECT) sent while the map loads or right after
// the agent it belongs to is its initial state. The one sent right after an
// agent keeps the agent so the server sends it with it. One sent later during play
// is a change (a gate a quest opens for example) and it's kept apart in
// `object_changes`.

#define GEN_POP_PLAYER_BASE       3
#define GEN_POP_NPC_BASE          2
// The agent_type of WORLD_CREATE_AGENT for a gadget.
#define GEN_POP_AGENT_TYPE_GADGET 2
// Set in the NPC_UPDATE_PROPERTIES flags of the minipets players bring.
#define GEN_POP_NPC_FLAG_MINIPET  0x10000
// GM_MAP_AGENT_MAX_PROPS in GmMapPopulation.h.
#define GEN_POP_MAX_PROPS         GM_MAP_AGENT_MAX_PROPS
// How far apart two agents of different visits may stand to be the same one.
#define GEN_POP_SAME_PLACE        1.0f
// How close to the way an agent of an earlier visit walked an agent with the
// same model must be first seen to be the same one.
#define GEN_POP_SAME_TRACK        500.0f
// The places of the way of an agent closer than this to the last one kept
// aren't kept.
#define GEN_POP_TRACK_STEP        200.0f
#define GEN_POP_MAX_TRACK         64
// See the top of the file.
#define GEN_POP_SPAWN_DISTANCE    3500.0f
#define GEN_POP_LOAD_GRACE_MS     5000
// The official servers create the NPCs facing (1, 0) and turn them to their
// heading with AGENT_UPDATE_ROTATION 50 to 200 ms later (490 and 544). Only
// the first rotation that comes within this time is the heading.
#define GEN_POP_ROTATION_MS       1000
// The agent_type of WORLD_CREATE_AGENT for an item on the ground.
#define GEN_POP_AGENT_TYPE_ITEM   4

// An agent or item id in an instance. The ids start over in every instance.
#define GEN_POP_KEY(instance, id) (((int64_t)(instance) << 32) | (int64_t)(uint32_t)(id))
#define GEN_POP_KEY_ID(key)       ((uint32_t)((uint64_t)(key) & 0xFFFFFFFF))

// ---------------------------------------------------------------------------
// The fields of a message: the `v` of every element of `fields`.

typedef struct GenPopFields {
    // NULL for a field without a value.
    const JsonValue **v;
    size_t            n;
} GenPopFields;

// Where a failure goes. The command line prints it with the line of the trace
// and exits. GenPop_Feed and GenPop_Build return it instead.
typedef struct GenPop {
    jmp_buf *jump;
    char     error[256];
    // The allocations of GenPop_Build.
    void  ***allocs;
} GenPop;

static GenPop gen_pop;

static void GenPop_Fail(const char *what)
{
    stbsp_snprintf(gen_pop.error, sizeof(gen_pop.error), "%s", what);
    if (gen_pop.jump != NULL) {
        longjmp(*gen_pop.jump, 1);
    }
    fprintf(stderr, "%s\n", what);
    exit(1);
}

static void* GenPop_Alloc(JsonArena *arena, size_t size)
{
    void *ptr = JsonArena_Alloc(arena, size);
    if (ptr == NULL) {
        GenPop_Fail("out of memory");
    }
    return ptr;
}

static const JsonValue* GenPop_Field(const GenPopFields *fields, size_t idx)
{
    if (fields == NULL || fields->n <= idx) {
        GenPop_Fail("a message has fewer fields than expected");
    }
    return fields->v[idx];
}

static bool GenPop_IsNumber(const JsonValue *value)
{
    return value != NULL && value->type == JsonType_Number;
}

static int64_t GenPop_ToInt(const JsonValue *value)
{
    if (!GenPop_IsNumber(value)) {
        GenPop_Fail("expected a number");
    }
    return value->is_int ? value->i : (int64_t)value->d;
}

static int64_t GenPop_Int(const GenPopFields *fields, size_t idx)
{
    return GenPop_ToInt(GenPop_Field(fields, idx));
}

// Python's `==` between a field and a number: false when the field isn't one.
static bool GenPop_FieldIs(const GenPopFields *fields, size_t idx, int64_t expected)
{
    const JsonValue *value = GenPop_Field(fields, idx);
    if (!GenPop_IsNumber(value)) {
        return false;
    }
    return value->is_int ? value->i == expected : value->d == (double)expected;
}

static bool GenPop_FieldsEqual(const GenPopFields *left, const GenPopFields *right)
{
    if (left->n != right->n) {
        return false;
    }
    for (size_t idx = 0; idx < left->n; ++idx) {
        const JsonValue *a = left->v[idx], *b = right->v[idx];
        if (a == NULL || b == NULL ? a != b : !Json_Equal(a, b)) {
            return false;
        }
    }
    return true;
}

static float GenPop_ToFloat(const JsonValue *value)
{
    if (!GenPop_IsNumber(value)) {
        GenPop_Fail("expected a float");
    }
    return value->is_int ? (float)value->i : (float)value->d;
}

static Vec2f GenPop_Vec2(const JsonValue *value)
{
    if (value == NULL || value->type != JsonType_Array || value->count < 2) {
        GenPop_Fail("expected a position or direction in an array");
    }
    Vec2f result = { GenPop_ToFloat(&value->items[0]), GenPop_ToFloat(&value->items[1]) };
    return result;
}

static int64_t GenPop_DaysFromCivil(int64_t y, int64_t m, int64_t d)
{
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    int64_t yoe = y - era * 400;
    int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

// The `time` of a line ("2026-11-28T19:42:36.074Z") in ms since 1970 or -1.
// `text` gets it as it's written when it isn't NULL.
static int64_t GenPop_ParseTime(const JsonValue *value, char *text, size_t size)
{
    char buffer[40];
    if (text == NULL) {
        text = buffer;
        size = sizeof(buffer);
    }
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
    int64_t days = GenPop_DaysFromCivil(y, mo, d);
    return ((days * 24 + h) * 60 + mi) * 60000 + (int64_t)s * 1000 + ms;
}

static float GenPop_Distance(Vec2f a, Vec2f b)
{
    float dx = a.x - b.x, dy = a.y - b.y;
    return sqrtf(dx * dx + dy * dy);
}

// ---------------------------------------------------------------------------
// What the trace says about the map.

// CREATE_NAMED_ITEM (353) or CREATE_UNNAMED_ITEM (351).
typedef struct GenPopItem {
    GenPopFields *fields;
    bool          unnamed;
} GenPopItem;

// An item a mob dropped when it died (see GenPop_FeedCombat). The same item
// dropped by several deaths of the NPC type counts once per death.
typedef struct GenPopDrop {
    GenPopItem       item;
    const JsonValue *profession;
    int64_t          count;
    bool             owner;
    bool             source;
} GenPopDrop;

// How the agents of an NPC type fought. -1 for what wasn't seen.
typedef struct GenPopCombat {
    bool        seen;
    int64_t     health;
    int64_t     attack_ms;
    int64_t     damage_min;
    int64_t     damage_max;
    int64_t     xp;
    int64_t     deaths;
    GenPopDrop *drops;
} GenPopCombat;

typedef struct GenPopTemplate {
    GenPopFields    *props;
    const JsonValue *models;
    GenPopCombat     combat;
} GenPopTemplate;

typedef struct GenPopProp {
    int64_t          id;
    const JsonValue *value;
} GenPopProp;

typedef struct GenPopBefore {
    GenPopFields *name;       // 155
    GenPopFields *effects;    // 240
    GenPopFields *scale;      // 154
    // The allies of the player (team 'play') get AGENT_CREATE_NPC, their level
    // (AGENT_PROPERTY_UPDATE_INT 36) and AGENT_UPDATE_PROFESSION first.
    GenPopFields *create_npc; // 170
    GenPopFields *level;      // 159 with property 36
    GenPopFields *profession; // 166
} GenPopBefore;

// A place an agent was at.
typedef struct GenPopPoint {
    Vec2f    pos;
    uint16_t plane;
} GenPopPoint;

typedef struct GenPopAgent {
    GenPopFields *create;
    GenPopBefore  before;
    GenPopFields *weapons; // 109
    GenPopFields *h277;
    GenPopProp   *int_props;
    GenPopProp   *float_props;
    // The instance it was created in. Its weapons are items of that instance.
    int64_t       instance;
    // The last instance it was created or found again in. It's found at most
    // once per instance.
    int64_t       seen_in;
    // `create` was sent while the map loaded so it's where the agent spawns.
    bool          at_load;
    // Every sighting was created during play close to the player (see the top
    // of the file). Cleared by a sighting that wasn't.
    bool          spawned;
    // The time since the map loaded and the distance to the player when it was
    // first created during play or -1.
    int64_t       spawn_ms;
    float         spawn_distance;
    // A hero or henchman of the party.
    bool          party;
    // Where it walked over every visit (stb_ds array, at most GEN_POP_MAX_TRACK).
    GenPopPoint  *track;
    // More AGENT_PROPERTY_UPDATE than GmMapAgent can hold followed it.
    bool          props_dropped;
    // The angle (the bits of a float) of the AGENT_UPDATE_ROTATION that turned
    // it to its heading right after a creation facing (1, 0) or NULL.
    const JsonValue *rotation;
    // A gadget that dropped items (ITEM_DROP_SOURCE): a chest. `chest_h277`
    // is the last 277 it got before its first drop and `chest_drops` the
    // GEN_POP_KEY of the items it dropped with the primary profession of the
    // player it dropped them for (`chest_drop_professions`, 0 when it isn't
    // known). It keeps the drops of the first instance of each profession
    // (`chest_instances` with `chest_instance_professions`) because the
    // chest of 490 drops a weapon of the player's profession.
    GenPopFields    *chest_h277;
    int64_t         *chest_drops;
    uint8_t         *chest_drop_professions;
    int64_t         *chest_instances;
    uint8_t         *chest_instance_professions;
} GenPopAgent;

typedef struct GenPopGadget {
    uint16_t      header;
    GenPopFields *fields;
} GenPopGadget;

typedef struct GenPopMapObject {
    uint16_t      header;
    GenPopFields *fields;
    // The key in `trace.agents` of the agent it was sent right after or -1.
    int64_t       agent_key;
} GenPopMapObject;

// A map object that changed during play (see the top of the file).
typedef struct GenPopObjectChange {
    uint16_t      header;
    GenPopFields *fields;
    int64_t       instance;
    // From INSTANCE_LOAD_FINISH or -1.
    int64_t       ms_after_load;
} GenPopObjectChange;

// An INSTANCE_LOAD_SPAWN_POINT with the map the player came from (0 when it
// isn't known).
typedef struct GenPopSpawn {
    uint32_t      from_map_id;
    GenPopFields *fields;
    uint32_t      seen;
} GenPopSpawn;

// A message about an agent created during a cinematic.
typedef struct GenPopHeld {
    int64_t       header;
    GenPopFields *v;
} GenPopHeld;

// An agent created during a cinematic with its messages in the order they came:
// the ones sent before WORLD_CREATE_AGENT, WORLD_CREATE_AGENT and the ones that
// follow it.
typedef struct GenPopActor {
    int64_t     agent_id;
    GenPopHeld *msgs;
} GenPopActor;

typedef struct { int64_t key; GenPopTemplate value; } GenPopTemplateEntry;
typedef struct { int64_t key; GenPopItem value; } GenPopItemEntry;
typedef struct { int64_t key; const JsonValue *value; } GenPopProfessionEntry;
typedef struct { int64_t key; GenPopAgent value; } GenPopAgentEntry;
typedef struct { int64_t key; GenPopGadget value; } GenPopGadgetEntry;
typedef struct { int64_t key; GenPopBefore value; } GenPopPendingEntry;
typedef struct { int64_t key; int64_t value; } GenPopAliasEntry;
typedef struct { int64_t key; GenPopPoint value; } GenPopPosEntry;
typedef struct { int64_t key; bool value; } GenPopFlagEntry;
typedef struct { int64_t key; GenPopFields *value; } GenPopFieldsEntry;
// An agent created facing (1, 0) that may still turn to its heading.
typedef struct GenPopTurn {
    int64_t time_ms;
    // The key it's kept under in `trace.agents`.
    int64_t key;
} GenPopTurn;
typedef struct { int64_t key; GenPopTurn value; } GenPopTurnEntry;

typedef struct GenPopTrace {
    // By NPC id.
    GenPopTemplateEntry   *templates;
    // By GEN_POP_KEY of the item.
    GenPopItemEntry       *items;
    GenPopProfessionEntry *item_professions;
    // By GEN_POP_KEY of the instance the agent was first created in.
    GenPopAgentEntry      *agents;
    // The gadget models by model id. 263 or 264 declares one before the first
    // gadget that uses it like NPC_UPDATE_PROPERTIES does for an NPC.
    GenPopGadgetEntry     *gadgets;
    // The initial state of the map objects: the first one of each header and
    // object id.
    GenPopMapObject       *map_objects;
    GenPopObjectChange    *object_changes;
    bool                   has_manifest;
    uint8_t               *manifest[2];
    // The first INSTANCE_LOAD_SPAWN_POINT. It gives the map file and a spawn
    // point for a map that has no manifest yet.
    GenPopFields          *spawn_point;
    // Every different spawn point.
    GenPopSpawn           *spawn_points;
    // Field 2 of the first INSTANCE_LOAD_INFO of the map: 1 for an explorable
    // area and 0 for an outpost. -1 before it.
    int                    explorable;
    // The GEN_POP_KEY of the player's agent in the first instance or -1. The
    // agents with a lower key were created before the player.
    int64_t                player_key;
} GenPopTrace;

// Reads the messages of one map.
typedef struct GenPopCollector {
    int64_t            map_id;
    GenPopTrace        trace;
    // Incremented by every INSTANCE_LOAD_HEAD.
    int64_t            instance;
    bool               in_map;
    // INSTANCE_LOAD_INFO of the instance named its map. A MAP_UPDATE_CURRENT
    // for another map then doesn't change `in_map` (see Mapper.c).
    bool               instance_has_map;
    // The agent the messages after WORLD_CREATE_AGENT are about.
    bool               has_current;
    int64_t            current;
    int64_t            current_id;
    // The messages the official servers send before WORLD_CREATE_AGENT by
    // agent id.
    GenPopPendingEntry *pending;
    bool               has_phase;
    int64_t            manifest_phase;
    uint8_t           *manifest_data[2];
    // The GEN_POP_KEY of every agent created to the key it's kept under in
    // `trace.agents`.
    GenPopAliasEntry  *alias;
    // From the first CINEMATIC_DATA or CINEMATIC_START to CINEMATIC_END or
    // CINEMATIC_SKIP_EVERYONE.
    bool               in_cinematic;
    // The agents the cinematic created that are still there in the order it
    // created them. The messages after WORLD_CREATE_AGENT are about the last
    // one while `has_actor`.
    GenPopActor       *actors;
    bool               has_actor;
    // The cinematic ended and `actors` waits for what follows: they're added
    // unless the player is transferred first (see GenPop_AfterCinematic).
    bool               actors_ended;
    // The arenas of the messages that are kept.
    JsonArena         *arenas;
    // Incremented whenever something new is kept.
    uint64_t           changes;

    // The time of the message being read in ms since 1970 or -1.
    int64_t            time_ms;
    // INSTANCE_LOAD_FINISH of the instance or -1.
    int64_t            load_finish_ms;
    // The map of the last INSTANCE_LOAD_INFO or MAP_UPDATE_CURRENT of any map.
    uint32_t           last_map_seen;
    // The map the mapper says the player came from (a `map_enter` line of the
    // mapper, 0 when it doesn't know) for the next INSTANCE_LOAD_HEAD or -1.
    int64_t            next_from_map;
    // The map the player came from to this instance or 0.
    uint32_t           from_map_id;
    // WORLD_UPDATE_CONTROLLED_AGENT and where it is.
    int64_t            player_agent;
    // The primary profession of the player of the instance
    // (PLAYER_UPDATE_PROFESSION) or 0.
    uint8_t            player_profession;
    bool               has_player_pos;
    Vec2f              player_pos;
    // The last place of every agent of the instance by agent id.
    GenPopPosEntry    *positions;
    // The agent ids of the heroes and henchmen of the instance.
    GenPopFlagEntry   *party;
    // By agent id: the agents of the instance waiting for their first
    // AGENT_UPDATE_ROTATION (see GEN_POP_ROTATION_MS).
    GenPopTurnEntry   *turns;
    // The last 277 of every gadget during play by agent id and the agent of
    // the last ITEM_DROP_SOURCE of every item agent by agent id. A chest gets
    // 277 when it opens then its items get ITEM_DROP_SOURCE right before their
    // WORLD_CREATE_AGENT.
    GenPopFieldsEntry *gadget_states;
    GenPopAliasEntry  *drop_sources;
    // The header of the last message of the map the server sent but the ticks.
    int64_t            last_header;
    // GenPop_EndCinematic adds the actors: they're never spawned agents.
    bool               adding_actors;
    // The combat of the instance (see GenPop_FeedCombat): the max health of
    // the agents by agent id, the items ITEM_UPDATE_OWNER gave to an agent by
    // item id, the agents that died and the last death (-1 for none) with
    // its NPC id and time.
    GenPopAliasEntry  *max_health;
    GenPopFlagEntry   *owned_items;
    GenPopFlagEntry   *dead_agents;
    int64_t            dying_agent;
    int64_t            dying_npc;
    int64_t            dying_ms;
} GenPopCollector;

static void GenPop_Init(GenPopCollector *c, int64_t map_id)
{
    memset(c, 0, sizeof(*c));
    c->map_id = map_id;
    c->time_ms = -1;
    c->load_finish_ms = -1;
    c->player_agent = -1;
    c->next_from_map = -1;
    c->trace.explorable = -1;
    c->trace.player_key = -1;
    c->dying_agent = -1;
}

static void GenPop_FreeActors(GenPopCollector *c)
{
    for (size_t idx = 0; idx < stbds_arrlenu(c->actors); ++idx) {
        stbds_arrfree(c->actors[idx].msgs);
    }
    stbds_arrfree(c->actors);
    c->has_actor = false;
    c->actors_ended = false;
}

static void GenPop_Free(GenPopCollector *c)
{
    GenPop_FreeActors(c);
    for (size_t idx = 0; idx < stbds_hmlenu(c->trace.agents); ++idx) {
        stbds_arrfree(c->trace.agents[idx].value.int_props);
        stbds_arrfree(c->trace.agents[idx].value.float_props);
        stbds_arrfree(c->trace.agents[idx].value.track);
        stbds_arrfree(c->trace.agents[idx].value.chest_drops);
        stbds_arrfree(c->trace.agents[idx].value.chest_drop_professions);
        stbds_arrfree(c->trace.agents[idx].value.chest_instances);
        stbds_arrfree(c->trace.agents[idx].value.chest_instance_professions);
    }
    stbds_arrfree(c->trace.object_changes);
    stbds_arrfree(c->trace.spawn_points);
    stbds_hmfree(c->positions);
    stbds_hmfree(c->party);
    stbds_hmfree(c->turns);
    stbds_hmfree(c->gadget_states);
    stbds_hmfree(c->drop_sources);
    stbds_hmfree(c->max_health);
    stbds_hmfree(c->owned_items);
    stbds_hmfree(c->dead_agents);
    for (size_t idx = 0; idx < stbds_hmlenu(c->trace.templates); ++idx) {
        stbds_arrfree(c->trace.templates[idx].value.combat.drops);
    }
    stbds_hmfree(c->trace.templates);
    stbds_hmfree(c->trace.items);
    stbds_hmfree(c->trace.item_professions);
    stbds_hmfree(c->trace.agents);
    stbds_hmfree(c->trace.gadgets);
    stbds_arrfree(c->trace.map_objects);
    stbds_arrfree(c->trace.manifest[0]);
    stbds_arrfree(c->trace.manifest[1]);
    stbds_hmfree(c->pending);
    stbds_arrfree(c->manifest_data[0]);
    stbds_arrfree(c->manifest_data[1]);
    stbds_hmfree(c->alias);
    for (size_t idx = 0; idx < stbds_arrlenu(c->arenas); ++idx) {
        JsonArena_Free(&c->arenas[idx]);
    }
    stbds_arrfree(c->arenas);
    memset(c, 0, sizeof(*c));
}

// Takes over `arena` so the values of the message stay valid until GenPop_Free.
static void GenPop_KeepArena(GenPopCollector *c, JsonArena *arena)
{
    stbds_arrput(c->arenas, *arena);
    arena->blocks = NULL;
}

static void GenPop_AppendHex(uint8_t **data, const JsonValue *value)
{
    if (value == NULL || value->type != JsonType_String || value->len % 2 != 0) {
        GenPop_Fail("expected a hex string");
    }
    for (size_t idx = 0; idx < value->len; idx += 2) {
        int hi = value->str[idx] < 0x80 ? Json_HexDigit((char)value->str[idx]) : -1;
        int lo = value->str[idx + 1] < 0x80 ? Json_HexDigit((char)value->str[idx + 1]) : -1;
        if (hi < 0 || lo < 0) {
            GenPop_Fail("expected a hex string");
        }
        stbds_arrput(*data, (uint8_t)(hi * 16 + lo));
    }
}

static void GenPop_SetProp(GenPopProp **props, int64_t id, const JsonValue *value)
{
    for (size_t idx = 0; idx < stbds_arrlenu(*props); ++idx) {
        if ((*props)[idx].id == id) {
            return;
        }
    }
    GenPopProp prop = { id, value };
    stbds_arrput(*props, prop);
}

// The fields of a message of the trace or NULL when it isn't a message the
// game server sent.
static GenPopFields* GenPop_MessageFields(JsonArena *arena, const JsonValue *msg, int64_t *header)
{
    if (!Json_StrEq(Json_Get(msg, "channel"), "game") || !Json_StrEq(Json_Get(msg, "hook"), "recv")) {
        return NULL;
    }
    JsonValue *header_value = Json_Get(msg, "header");
    if (header_value == NULL) {
        GenPop_Fail("a message has no header");
    }
    *header = GenPop_ToInt(header_value);

    GenPopFields *v = GenPop_Alloc(arena, sizeof(*v));
    JsonValue *fields = Json_Get(msg, "fields");
    v->n = fields != NULL && fields->type == JsonType_Array ? fields->count : 0;
    v->v = GenPop_Alloc(arena, v->n * sizeof(*v->v) + 1);
    for (size_t idx = 0; idx < v->n; ++idx) {
        v->v[idx] = Json_Get(&fields->items[idx], "v");
    }
    return v;
}

// Whether the earlier agent `agent` walked close to `pos`.
static bool GenPop_NearTrack(const GenPopAgent *agent, Vec2f pos, int64_t plane)
{
    for (size_t idx = 0; idx < stbds_arrlenu(agent->track); ++idx) {
        if (agent->track[idx].plane == plane && GenPop_Distance(agent->track[idx].pos, pos) < GEN_POP_SAME_TRACK) {
            return true;
        }
    }
    return false;
}

// The agent of an earlier instance that `create` (WORLD_CREATE_AGENT) creates
// again or -1. The same model at the same place first, then the same model and
// agent id, then the same model first seen on the way an earlier agent walked.
static int64_t GenPop_MatchAgent(GenPopCollector *c, const GenPopFields *create)
{
    int64_t agent_id = GenPop_Int(create, 0);
    int64_t model_id = GenPop_Int(create, 1);
    Vec2f pos = GenPop_Vec2(GenPop_Field(create, 4));
    int64_t plane = GenPop_Int(create, 5);

    int64_t same_id = -1;
    int64_t near_track = -1;
    float near_distance = FLT_MAX;
    for (size_t idx = 0; idx < stbds_hmlenu(c->trace.agents); ++idx) {
        GenPopAgent *agent = &c->trace.agents[idx].value;
        if (agent->seen_in == c->instance || GenPop_Int(agent->create, 1) != model_id) {
            continue;
        }
        Vec2f other = GenPop_Vec2(GenPop_Field(agent->create, 4));
        if (GenPop_Int(agent->create, 5) == plane &&
            fabsf(other.x - pos.x) < GEN_POP_SAME_PLACE && fabsf(other.y - pos.y) < GEN_POP_SAME_PLACE) {
            return c->trace.agents[idx].key;
        }
        if (same_id < 0 && GenPop_Int(agent->create, 0) == agent_id) {
            same_id = c->trace.agents[idx].key;
        }
        // Only an agent that walked: two agents of a group standing close
        // to each other have the same model too.
        if (stbds_arrlenu(agent->track) > 1 && GenPop_NearTrack(agent, pos, plane)) {
            float distance = GenPop_Distance(other, pos);
            if (distance < near_distance) {
                near_distance = distance;
                near_track = c->trace.agents[idx].key;
            }
        }
    }
    return same_id >= 0 ? same_id : near_track;
}

static void GenPop_AddTrack(GenPopAgent *agent, Vec2f pos, uint16_t plane)
{
    size_t count = stbds_arrlenu(agent->track);
    if (count >= GEN_POP_MAX_TRACK) {
        return;
    }
    if (count != 0 && agent->track[count - 1].plane == plane && GenPop_Distance(agent->track[count - 1].pos, pos) < GEN_POP_TRACK_STEP) {
        return;
    }
    GenPopPoint point = { pos, plane };
    stbds_arrput(agent->track, point);
}

// An agent of the instance is at `pos`. Returns whether a place was added to
// the way of an agent of the map.
static bool GenPop_MoveAgent(GenPopCollector *c, int64_t agent_id, Vec2f pos, uint16_t plane)
{
    GenPopPoint point = { pos, plane };
    stbds_hmput(c->positions, agent_id, point);
    if (agent_id == c->player_agent) {
        c->has_player_pos = true;
        c->player_pos = pos;
    }
    ptrdiff_t alias = stbds_hmgeti(c->alias, GEN_POP_KEY(c->instance, agent_id));
    if (alias < 0) {
        return false;
    }
    ptrdiff_t idx = stbds_hmgeti(c->trace.agents, c->alias[alias].value);
    if (idx < 0) {
        return false;
    }
    GenPopAgent *agent = &c->trace.agents[idx].value;
    size_t before = stbds_arrlenu(agent->track);
    GenPop_AddTrack(agent, pos, plane);
    return stbds_arrlenu(agent->track) != before;
}

// How long ago the map finished loading or -1.
static int64_t GenPop_MsAfterLoad(const GenPopCollector *c)
{
    return c->load_finish_ms >= 0 && c->time_ms >= 0 ? c->time_ms - c->load_finish_ms : -1;
}

// Whether the agent `create` creates was created during play close to the
// player (see the top of the file).
static bool GenPop_IsSpawned(const GenPopCollector *c, const GenPopFields *create, float *distance)
{
    *distance = -1.0f;
    int64_t model_id = GenPop_Int(create, 1);
    // Items on the ground are kept out of the population anyway.
    if (c->adding_actors || (model_id >> 28) == GEN_POP_PLAYER_BASE || !c->has_player_pos ||
        GenPop_FieldIs(create, 2, GEN_POP_AGENT_TYPE_ITEM)) {
        return false;
    }
    *distance = GenPop_Distance(GenPop_Vec2(GenPop_Field(create, 4)), c->player_pos);
    int64_t after_load = GenPop_MsAfterLoad(c);
    return after_load > GEN_POP_LOAD_GRACE_MS && *distance < GEN_POP_SPAWN_DISTANCE;
}

static void GenPop_MarkParty(GenPopCollector *c, int64_t agent_id)
{
    stbds_hmput(c->party, agent_id, true);
    ptrdiff_t alias = stbds_hmgeti(c->alias, GEN_POP_KEY(c->instance, agent_id));
    if (alias >= 0) {
        ptrdiff_t idx = stbds_hmgeti(c->trace.agents, c->alias[alias].value);
        if (idx >= 0 && !c->trace.agents[idx].value.party) {
            c->trace.agents[idx].value.party = true;
            ++c->changes;
        }
    }
}

static bool GenPop_FeedFields(GenPopCollector *c, int64_t header, GenPopFields *v);

static void GenPop_HoldActorMsg(GenPopActor *actor, int64_t header, GenPopFields *v)
{
    GenPopHeld held = { header, v };
    stbds_arrput(actor->msgs, held);
}

// The messages about the agents a cinematic creates (see the top of the file).
// Returns true when the message was taken care of here and sets `*keep` when
// its values are kept.
static bool GenPop_FeedCinematic(GenPopCollector *c, int64_t header, GenPopFields *v, bool *keep)
{
    if (header == 32) { // WORLD_CREATE_AGENT
        int64_t agent_id = GenPop_Int(v, 0);
        c->has_current = false;
        c->has_actor = false;
        // An agent that was there before the cinematic is sent again.
        if (stbds_hmgeti(c->alias, GEN_POP_KEY(c->instance, agent_id)) >= 0) {
            return false;
        }
        GenPopActor actor = { agent_id, NULL };
        ptrdiff_t idx = stbds_hmgeti(c->pending, agent_id);
        if (idx >= 0) {
            GenPopBefore before = c->pending[idx].value;
            stbds_hmdel(c->pending, agent_id);
            if (before.name != NULL)
                GenPop_HoldActorMsg(&actor, 155, before.name);
            if (before.effects != NULL)
                GenPop_HoldActorMsg(&actor, 240, before.effects);
            if (before.scale != NULL)
                GenPop_HoldActorMsg(&actor, 154, before.scale);
            if (before.create_npc != NULL)
                GenPop_HoldActorMsg(&actor, 170, before.create_npc);
            if (before.level != NULL)
                GenPop_HoldActorMsg(&actor, 159, before.level);
            if (before.profession != NULL)
                GenPop_HoldActorMsg(&actor, 166, before.profession);
        }
        GenPop_HoldActorMsg(&actor, header, v);
        stbds_arrput(c->actors, actor);
        c->has_actor = true;
        *keep = true;
        return true;
    }
    if (header == 109 || header == 277 || header == 159 || header == 162) {
        // The agent is the first field of NPC_UPDATE_WEAPONS and 277 and the
        // second of AGENT_PROPERTY_UPDATE_INT/FLOAT.
        size_t field = header == 159 || header == 162 ? 1 : 0;
        if (c->has_actor && GenPop_FieldIs(v, field, stbds_arrlast(c->actors).agent_id)) {
            GenPop_HoldActorMsg(&stbds_arrlast(c->actors), header, v);
            *keep = true;
            return true;
        }
        c->has_actor = false;
        return false;
    }
    c->has_actor = false;
    if (header == 33) { // WORLD_REMOVE_AGENT
        int64_t agent_id = GenPop_Int(v, 0);
        for (size_t idx = stbds_arrlenu(c->actors); idx-- > 0;) {
            if (c->actors[idx].agent_id == agent_id) {
                stbds_arrfree(c->actors[idx].msgs);
                stbds_arrdel(c->actors, idx);
            }
        }
        return false;
    }
    // MANIPULATE_MAP_OBJECT(2): the cinematic opens or closes something.
    return header == 270 || header == 273;
}

// The cinematic ended. The agents it created that are still there wait for
// GenPop_AfterCinematic.
static void GenPop_EndCinematic(GenPopCollector *c)
{
    c->in_cinematic = false;
    c->has_current = false;
    c->has_actor = false;
    c->actors_ended = stbds_arrlenu(c->actors) != 0;
}

// The agents the cinematic created that are still there are added as if they
// were created now.
static void GenPop_AddActors(GenPopCollector *c)
{
    GenPopActor *actors = c->actors;
    c->actors = NULL;
    c->actors_ended = false;
    c->adding_actors = true;
    for (size_t idx = 0; idx < stbds_arrlenu(actors); ++idx) {
        for (size_t jdx = 0; jdx < stbds_arrlenu(actors[idx].msgs); ++jdx) {
            GenPop_FeedFields(c, actors[idx].msgs[jdx].header, actors[idx].msgs[jdx].v);
        }
        c->has_current = false;
        stbds_arrfree(actors[idx].msgs);
    }
    c->adding_actors = false;
    stbds_arrfree(actors);
}

// A message after the end of a cinematic whose actors wait. The official
// servers send the map, the properties and the speeds of the agents before
// they transfer the player. Returns true when the message was taken care of
// here.
static bool GenPop_AfterCinematic(GenPopCollector *c, int64_t header, GenPopFields *v, bool *keep)
{
    switch (header) {
    case 380: // INSTANCE_LOAD_HEAD
    case 422: // TRANSFER_GAME_SERVER_INFO
        GenPop_FreeActors(c);
        return false;
    case 159: case 162: // AGENT_PROPERTY_UPDATE_INT/FLOAT
        for (size_t idx = 0; idx < stbds_arrlenu(c->actors); ++idx) {
            if (GenPop_FieldIs(v, 1, c->actors[idx].agent_id)) {
                GenPop_HoldActorMsg(&c->actors[idx], header, v);
                *keep = true;
                return true;
            }
        }
        return false;
    case 30:  // WORLD_SIMULATION_TICK
    case 39:  // AGENT_UPDATE_SPEED_BASE
    case 153: // MAP_UPDATE_CURRENT
    case 434:
        return false;
    }
    GenPop_AddActors(c);
    return false;
}

// Whether a map object message that follows a message `last_header` belongs to
// the agent just created: the messages sent with a new agent.
static bool GenPop_FollowsCreation(int64_t last_header)
{
    switch (last_header) {
    case 32: case 109: case 154: case 155: case 159: case 162: case 240:
    case 263: case 264: case 270: case 273: case 277:
        return true;
    }
    return false;
}

static bool GenPop_SameSpawn(const GenPopSpawn *spawn, uint32_t from_map_id, const GenPopFields *v)
{
    if (spawn->from_map_id != from_map_id) {
        return false;
    }
    Vec2f a = GenPop_Vec2(GenPop_Field(spawn->fields, 1)), b = GenPop_Vec2(GenPop_Field(v, 1));
    return GenPop_Distance(a, b) < 50.0f && GenPop_Int(spawn->fields, 2) == GenPop_Int(v, 2);
}

// WORLD_CREATE_AGENT in the map outside of a cinematic.
static int64_t GenPop_AgentKey(GenPopCollector *c, int64_t agent_id);
static GenPopAgent* GenPop_FindAgent(GenPopCollector *c, int64_t key);

// An item agent whose ITEM_DROP_SOURCE named a gadget: a chest dropped it.
// The chest keeps the items it dropped the first time it was opened for each
// profession of the player and the 277 it got when it first opened. Returns
// true when it kept something.
static bool GenPop_AddChestDrop(GenPopCollector *c, GenPopFields *create)
{
    int64_t agent_id = GenPop_Int(create, 0);
    ptrdiff_t idx = stbds_hmgeti(c->drop_sources, agent_id);
    if (!GenPop_FieldIs(create, 2, GEN_POP_AGENT_TYPE_ITEM) || idx < 0) {
        return false;
    }
    int64_t source_id = c->drop_sources[idx].value;
    stbds_hmdel(c->drop_sources, agent_id);
    GenPopAgent *source = GenPop_FindAgent(c, GenPop_AgentKey(c, source_id));
    if (source == NULL || !GenPop_FieldIs(source->create, 2, GEN_POP_AGENT_TYPE_GADGET)) {
        return false;
    }
    bool kept_instance = false;
    for (size_t idx = 0; idx < stbds_arrlenu(source->chest_instances); ++idx) {
        if (source->chest_instances[idx] == c->instance) {
            kept_instance = true;
            break;
        }
        if (source->chest_instance_professions[idx] == c->player_profession) {
            return false;
        }
    }
    if (stbds_arrlenu(source->chest_drops) >= GM_MAP_AGENT_MAX_DROPS) {
        return false;
    }
    if (!kept_instance) {
        if (stbds_arrlenu(source->chest_instances) == 0) {
            ptrdiff_t state = stbds_hmgeti(c->gadget_states, source_id);
            source->chest_h277 = state >= 0 ? c->gadget_states[state].value : NULL;
        }
        stbds_arrput(source->chest_instances, c->instance);
        stbds_arrput(source->chest_instance_professions, c->player_profession);
    }
    stbds_arrput(source->chest_drops, GEN_POP_KEY(c->instance, GenPop_Int(create, 1)));
    stbds_arrput(source->chest_drop_professions, c->player_profession);
    return true;
}

static bool GenPop_CreateAgent(GenPopCollector *c, GenPopFields *v)
{
    GenPopTrace *trace = &c->trace;
    int64_t agent_id = GenPop_Int(v, 0);
    int64_t key = GEN_POP_KEY(c->instance, agent_id);
    Vec2f pos = GenPop_Vec2(GenPop_Field(v, 4));
    uint16_t plane = (uint16_t)GenPop_Int(v, 5);
    GenPopPoint point = { pos, plane };
    stbds_hmput(c->positions, agent_id, point);
    if (agent_id == c->player_agent) {
        c->has_player_pos = true;
        c->player_pos = pos;
    }
    bool dropped = GenPop_AddChestDrop(c, v);

    GenPopBefore before = {0};
    ptrdiff_t idx = stbds_hmgeti(c->pending, agent_id);
    if (idx >= 0) {
        before = c->pending[idx].value;
        stbds_hmdel(c->pending, agent_id);
    }
    c->has_current = false;
    stbds_hmdel(c->turns, agent_id);
    if (stbds_hmgeti(c->alias, key) >= 0) {
        return dropped;
    }
    Vec2f direction = GenPop_Vec2(GenPop_Field(v, 6));
    bool faces_east = direction.x == 1.f && direction.y == 0.f && c->time_ms >= 0;

    float distance;
    bool spawned = GenPop_IsSpawned(c, v, &distance);
    bool at_load = c->load_finish_ms < 0 || GenPop_MsAfterLoad(c) <= GEN_POP_LOAD_GRACE_MS;
    bool party = stbds_hmgeti(c->party, agent_id) >= 0;
    int64_t same = GenPop_MatchAgent(c, v);
    if (same >= 0) {
        GenPopAgent *agent = &stbds_hmgetp(trace->agents, same)->value;
        agent->seen_in = c->instance;
        stbds_hmput(c->alias, key, same);
        bool changed = false;
        if (agent->spawned && !spawned) {
            agent->spawned = false;
            changed = true;
        }
        if (party && !agent->party) {
            agent->party = true;
            changed = true;
        }
        // Where it spawns is better than where it was first seen.
        if (at_load && !agent->at_load) {
            agent->create = v;
            agent->at_load = true;
            changed = true;
        }
        size_t before_track = stbds_arrlenu(agent->track);
        GenPop_AddTrack(agent, pos, plane);
        changed = changed || stbds_arrlenu(agent->track) != before_track;
        if (faces_east && agent->rotation == NULL) {
            GenPopTurn turn = { c->time_ms, same };
            stbds_hmput(c->turns, agent_id, turn);
        }
        return changed || dropped;
    }

    GenPopAgent agent = {0};
    agent.create = v;
    agent.before = before;
    agent.instance = c->instance;
    agent.seen_in = c->instance;
    agent.at_load = at_load;
    agent.spawned = spawned;
    agent.spawn_ms = spawned ? GenPop_MsAfterLoad(c) : -1;
    agent.spawn_distance = spawned ? distance : -1.0f;
    agent.party = party;
    GenPop_AddTrack(&agent, pos, plane);
    stbds_hmput(trace->agents, key, agent);
    stbds_hmput(c->alias, key, key);
    if (faces_east) {
        GenPopTurn turn = { c->time_ms, key };
        stbds_hmput(c->turns, agent_id, turn);
    }
    c->has_current = true;
    c->current = key;
    c->current_id = agent_id;
    return true;
}

// ---------------------------------------------------------------------------
// Combat: how the NPC types fought and what they dropped (the `combat` of the
// NPC types, see GmMapPopulation.h). What the official servers sent on 490:
//
//   53 [agent, seconds, 1.0]                 the time between the attacks of
//                                            the agent (floats)
//   AGENT_PROPERTY_UPDATE_INT [42, agent, n] its max health
//   AGENT_PROPERTY_UPDATE_FLOAT_TARGET [16 or 17, target, source, value]
//                                            a hit: `value` is the damage
//                                            over the target's max health
//                                            (negative)
//   AGENT_UPDATE_EFFECTS [agent, 16]         a death. Within
//                                            GEN_POP_DEATH_MS come the XP
//                                            (CHARACTER_FACTION_UPDATE [0,
//                                            xp]) and the items it drops: an
//                                            item, ITEM_UPDATE_OWNER when
//                                            it's for the player,
//                                            ITEM_DROP_SOURCE [item agent,
//                                            mob] for some and the item's
//                                            WORLD_CREATE_AGENT.
#define GEN_POP_DEATH_MS         1000
#define GEN_POP_EFFECT_DEAD      0x10
#define GEN_POP_FACTION_XP       0

static GenPopItem* GenPop_FindItem(GenPopCollector *c, int64_t item_id);

static float GenPop_BitsToFloat(int64_t bits)
{
    uint32_t value = (uint32_t)bits;
    float result;
    memcpy(&result, &value, sizeof(result));
    return result;
}

// The combat of the NPC type of an agent of the instance or NULL when it isn't
// an NPC.
static GenPopCombat* GenPop_AgentCombat(GenPopCollector *c, int64_t agent_id, int64_t *npc_id)
{
    GenPopAgent *agent = GenPop_FindAgent(c, GenPop_AgentKey(c, agent_id));
    if (agent == NULL) {
        return NULL;
    }
    int64_t model_id = GenPop_Int(agent->create, 1);
    if ((model_id >> 28) != GEN_POP_NPC_BASE) {
        return NULL;
    }
    ptrdiff_t idx = stbds_hmgeti(c->trace.templates, model_id & 0x0FFFFFFF);
    if (idx < 0) {
        return NULL;
    }
    if (npc_id != NULL) {
        *npc_id = model_id & 0x0FFFFFFF;
    }
    GenPopCombat *combat = &c->trace.templates[idx].value.combat;
    combat->seen = true;
    return combat;
}

// The fields of two items but their ids.
static bool GenPop_SameItem(const GenPopFields *left, const GenPopFields *right)
{
    if (left->n != right->n) {
        return false;
    }
    for (size_t idx = 1; idx < left->n; ++idx) {
        const JsonValue *a = left->v[idx], *b = right->v[idx];
        if (a == NULL || b == NULL ? a != b : !Json_Equal(a, b)) {
            return false;
        }
    }
    return true;
}

// An item agent created right after a death: a drop of the mob unless a
// gadget dropped it.
static bool GenPop_AddMobDrop(GenPopCollector *c, GenPopFields *create)
{
    if (c->dying_agent < 0 || c->time_ms < 0 || c->dying_ms < 0 || GEN_POP_DEATH_MS < c->time_ms - c->dying_ms ||
        !GenPop_FieldIs(create, 2, GEN_POP_AGENT_TYPE_ITEM))
    {
        return false;
    }
    int64_t agent_id = GenPop_Int(create, 0);
    int64_t item_id = GenPop_Int(create, 1);
    ptrdiff_t source_idx = stbds_hmgeti(c->drop_sources, agent_id);
    bool source = source_idx >= 0 && c->drop_sources[source_idx].value == c->dying_agent;
    if (source_idx >= 0 && !source) {
        return false;
    }
    GenPopItem *item = GenPop_FindItem(c, item_id);
    ptrdiff_t tmpl_idx = stbds_hmgeti(c->trace.templates, c->dying_npc);
    if (item == NULL || tmpl_idx < 0) {
        return false;
    }
    GenPopCombat *combat = &c->trace.templates[tmpl_idx].value.combat;
    bool owner = stbds_hmgeti(c->owned_items, item_id) >= 0;
    ptrdiff_t prof_idx = stbds_hmgeti(c->trace.item_professions, GEN_POP_KEY(c->instance, item_id));
    const JsonValue *profession = prof_idx >= 0 ? c->trace.item_professions[prof_idx].value : NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(combat->drops); ++idx) {
        GenPopDrop *drop = &combat->drops[idx];
        if (drop->owner == owner && drop->source == source && drop->item.unnamed == item->unnamed &&
            GenPop_SameItem(drop->item.fields, item->fields))
        {
            ++drop->count;
            return true;
        }
    }
    if (stbds_arrlenu(combat->drops) >= GM_NPC_MAX_DROPS) {
        return false;
    }
    GenPopDrop drop = { *item, profession, 1, owner, source };
    stbds_arrput(combat->drops, drop);
    return true;
}

// Reads what a message says about the combat. It doesn't change how the other
// messages are read. Returns true when something new was kept.
static bool GenPop_FeedCombat(GenPopCollector *c, int64_t header, GenPopFields *v)
{
    GenPopCombat *combat;
    if (header == 159 && v->n == 3 && GenPop_FieldIs(v, 0, 42)) { // AGENT_PROPERTY_UPDATE_INT 42
        int64_t agent_id = GenPop_Int(v, 1);
        int64_t value = GenPop_Int(v, 2);
        stbds_hmput(c->max_health, agent_id, value);
        if ((combat = GenPop_AgentCombat(c, agent_id, NULL)) != NULL && combat->health != value) {
            combat->health = value;
            return true;
        }
    } else if (header == 53 && v->n == 3) { // the time between attacks
        if ((combat = GenPop_AgentCombat(c, GenPop_Int(v, 0), NULL)) != NULL && combat->attack_ms < 0) {
            combat->attack_ms = (int64_t)(GenPop_BitsToFloat(GenPop_Int(v, 1)) * 1000.f + 0.5f);
            return true;
        }
    } else if (header == 163 && v->n == 4 && (GenPop_FieldIs(v, 0, 16) || GenPop_FieldIs(v, 0, 17))) {
        // AGENT_PROPERTY_UPDATE_FLOAT_TARGET: a hit
        ptrdiff_t idx = stbds_hmgeti(c->max_health, GenPop_Int(v, 1));
        float value = GenPop_BitsToFloat(GenPop_Int(v, 3));
        if (idx < 0 || 0.f <= value || (combat = GenPop_AgentCombat(c, GenPop_Int(v, 2), NULL)) == NULL) {
            return false;
        }
        int64_t damage = (int64_t)(-value * (float)c->max_health[idx].value + 0.5f);
        bool changed = false;
        if (0 < damage && (combat->damage_min < 0 || damage < combat->damage_min)) {
            combat->damage_min = damage;
            changed = true;
        }
        if (0 < damage && combat->damage_max < damage) {
            combat->damage_max = damage;
            changed = true;
        }
        return changed;
    } else if (header == 241 && v->n == 2) { // AGENT_UPDATE_EFFECTS
        int64_t agent_id = GenPop_Int(v, 0);
        int64_t npc_id;
        if ((GenPop_Int(v, 1) & GEN_POP_EFFECT_DEAD) == 0 || stbds_hmgeti(c->dead_agents, agent_id) >= 0 ||
            (combat = GenPop_AgentCombat(c, agent_id, &npc_id)) == NULL)
        {
            return false;
        }
        stbds_hmput(c->dead_agents, agent_id, true);
        ++combat->deaths;
        c->dying_agent = agent_id;
        c->dying_npc = npc_id;
        c->dying_ms = c->time_ms;
        return true;
    } else if (header == 238 && v->n == 2 && GenPop_FieldIs(v, 0, GEN_POP_FACTION_XP)) { // CHARACTER_FACTION_UPDATE
        ptrdiff_t idx = stbds_hmgeti(c->trace.templates, c->dying_npc);
        if (c->dying_agent < 0 || idx < 0 || c->time_ms < 0 || GEN_POP_DEATH_MS < c->time_ms - c->dying_ms) {
            return false;
        }
        combat = &c->trace.templates[idx].value.combat;
        int64_t xp = GenPop_Int(v, 1);
        if (combat->xp != xp) {
            combat->xp = xp;
            return true;
        }
    } else if (header == 309 && 2 <= v->n) { // ITEM_UPDATE_OWNER
        stbds_hmput(c->owned_items, GenPop_Int(v, 0), true);
    } else if (header == 32) { // WORLD_CREATE_AGENT
        return GenPop_AddMobDrop(c, v);
    }
    return false;
}

// Reads one message. Returns true when values of `arena` are kept: the caller
// then hands it to GenPop_KeepArena.
static bool GenPop_FeedFields(GenPopCollector *c, int64_t header, GenPopFields *v)
{
    GenPopTrace *trace = &c->trace;
    int64_t map_id = c->map_id;
    bool keep = false;
    int64_t last_header = c->last_header;
    if (c->in_map && header != 30) {
        c->last_header = header;
    }
    if (c->actors_ended && GenPop_AfterCinematic(c, header, v, &keep)) {
        return keep;
    }
    // Before WORLD_CREATE_AGENT takes the drop source of an item agent.
    if (c->in_map && !c->in_cinematic && GenPop_FeedCombat(c, header, v)) {
        ++c->changes;
    }

    if (header == 380) { // INSTANCE_LOAD_HEAD
        ++c->instance;
        c->in_map = false;
        c->has_current = false;
        c->has_phase = false;
        stbds_hmfree(c->pending);
        c->in_cinematic = false;
        c->instance_has_map = false;
        GenPop_FreeActors(c);
        c->load_finish_ms = -1;
        c->player_agent = -1;
        c->player_profession = 0;
        c->has_player_pos = false;
        stbds_hmfree(c->positions);
        stbds_hmfree(c->party);
        stbds_hmfree(c->turns);
        stbds_hmfree(c->gadget_states);
        stbds_hmfree(c->drop_sources);
        stbds_hmfree(c->max_health);
        stbds_hmfree(c->owned_items);
        stbds_hmfree(c->dead_agents);
        c->dying_agent = -1;
        c->last_header = header;
        c->from_map_id = c->next_from_map >= 0 ? (uint32_t)c->next_from_map : c->last_map_seen;
        c->next_from_map = -1;
    } else if (header == 410) { // INSTANCE_LOAD_INFO
        c->in_map = GenPop_FieldIs(v, 1, map_id);
        c->instance_has_map = true;
        c->has_current = false;
        if (c->in_map && trace->explorable < 0 && GenPop_IsNumber(GenPop_Field(v, 2))) {
            trace->explorable = GenPop_Int(v, 2) != 0;
            ++c->changes;
        }
        if (GenPop_IsNumber(GenPop_Field(v, 1))) {
            c->last_map_seen = (uint32_t)GenPop_Int(v, 1);
        }
    } else if (header == 153) { // MAP_UPDATE_CURRENT
        if (!c->instance_has_map) {
            c->in_map = GenPop_FieldIs(v, 0, map_id);
        }
        if (GenPop_IsNumber(GenPop_Field(v, 0))) {
            c->last_map_seen = (uint32_t)GenPop_Int(v, 0);
        }
    } else if (header == 260 || header == 256) { // CINEMATIC_DATA, CINEMATIC_START
        if (!c->in_cinematic) {
            c->in_cinematic = true;
            c->has_current = false;
            c->has_actor = false;
        }
    } else if (header == 261 || header == 254) { // CINEMATIC_END, CINEMATIC_SKIP_EVERYONE
        GenPop_EndCinematic(c);
    } else if (!c->in_map) {
    } else if (header == 398) { // INSTANCE_LOAD_FINISH
        c->has_current = false;
        if (c->load_finish_ms < 0) {
            c->load_finish_ms = c->time_ms;
        }
    } else if (header == 183) { // PLAYER_UPDATE_PROFESSION [agent, primary, secondary, ..]
        // Only the player's own agent gets it.
        c->player_profession = (uint8_t)GenPop_Int(v, 1);
    } else if (header == 34) { // WORLD_UPDATE_CONTROLLED_AGENT
        // A cinematic hands the control to its actors. The player is the one
        // controlled outside of them.
        c->has_current = false;
        if (!c->in_cinematic) {
            c->player_agent = GenPop_Int(v, 0);
            if (trace->player_key < 0) {
                trace->player_key = GEN_POP_KEY(c->instance, c->player_agent);
                ++c->changes;
            }
            ptrdiff_t idx = stbds_hmgeti(c->positions, c->player_agent);
            if (idx >= 0) {
                c->has_player_pos = true;
                c->player_pos = c->positions[idx].value.pos;
            }
        }
    } else if (header == 41 || header == 42 || header == 44) {
        // AGENT_MOVE_TO_POINT, AGENT_UPDATE_DESTINATION, AGENT_UPDATE_POSITION
        c->has_current = false;
        c->has_actor = false;
        if (GenPop_MoveAgent(c, GenPop_Int(v, 0), GenPop_Vec2(GenPop_Field(v, 1)), (uint16_t)GenPop_Int(v, 2))) {
            ++c->changes;
        }
    } else if (header == 448 || header == 451) { // PARTY_HENCHMAN_ADD, PARTY_HERO_ADD
        c->has_current = false;
        c->has_actor = false;
        GenPop_MarkParty(c, GenPop_Int(v, header == 448 ? 1 : 2));
    } else if (c->in_cinematic && GenPop_FeedCinematic(c, header, v, &keep)) {
    } else if (header == 46) { // AGENT_UPDATE_ROTATION
        c->has_current = false;
        int64_t agent_id = GenPop_Int(v, 0);
        ptrdiff_t idx = stbds_hmgeti(c->turns, agent_id);
        if (idx >= 0) {
            GenPopTurn turn = c->turns[idx].value;
            stbds_hmdel(c->turns, agent_id);
            GenPopAgent *agent = &stbds_hmgetp(trace->agents, turn.key)->value;
            if (agent->rotation == NULL && c->time_ms - turn.time_ms <= GEN_POP_ROTATION_MS &&
                GenPop_IsNumber(GenPop_Field(v, 1))) {
                agent->rotation = GenPop_Field(v, 1);
                keep = true;
            }
        }
    } else if (header == 409) { // INSTANCE_MANIFEST_PHASE
        const JsonValue *phase = GenPop_Field(v, 0);
        c->has_phase = GenPop_IsNumber(phase);
        c->manifest_phase = c->has_phase ? GenPop_ToInt(phase) : 0;
        if (c->has_phase && c->manifest_phase == 0) {
            stbds_arrsetlen(c->manifest_data[0], 0);
            stbds_arrsetlen(c->manifest_data[1], 0);
        }
    } else if (header == 407) { // INSTANCE_MANIFEST_DATA
        if (c->has_phase && (c->manifest_phase == 0 || c->manifest_phase == 1)) {
            GenPop_AppendHex(&c->manifest_data[c->manifest_phase], GenPop_Field(v, 0));
        }
    } else if (header == 408) { // INSTANCE_MANIFEST_DONE
        // The one sent with the map. The others come with the intro.
        if (GenPop_FieldIs(v, 0, 0) && GenPop_FieldIs(v, 1, map_id) && !trace->has_manifest) {
            trace->has_manifest = true;
            for (size_t phase = 0; phase < 2; ++phase) {
                for (size_t idx = 0; idx < stbds_arrlenu(c->manifest_data[phase]); ++idx) {
                    stbds_arrput(trace->manifest[phase], c->manifest_data[phase][idx]);
                }
            }
            ++c->changes;
        }
        c->has_phase = false;
    } else if (header == 406) { // INSTANCE_LOAD_SPAWN_POINT
        if (trace->spawn_point == NULL) {
            trace->spawn_point = v;
            keep = true;
        }
        c->has_player_pos = true;
        c->player_pos = GenPop_Vec2(GenPop_Field(v, 1));
        bool found = false;
        for (size_t idx = 0; idx < stbds_arrlenu(trace->spawn_points) && !found; ++idx) {
            if (GenPop_SameSpawn(&trace->spawn_points[idx], c->from_map_id, v)) {
                ++trace->spawn_points[idx].seen;
                found = true;
            }
        }
        if (!found) {
            GenPopSpawn spawn = { c->from_map_id, v, 1 };
            stbds_arrput(trace->spawn_points, spawn);
            keep = true;
        }
    } else if (header == 86) { // NPC_UPDATE_PROPERTIES
        int64_t npc_id = GenPop_Int(v, 0);
        if (stbds_hmgeti(trace->templates, npc_id) < 0) {
            GenPopTemplate tmpl = {0};
            tmpl.props = v;
            tmpl.combat.health = -1;
            tmpl.combat.attack_ms = -1;
            tmpl.combat.damage_min = -1;
            tmpl.combat.damage_max = -1;
            tmpl.combat.xp = -1;
            stbds_hmput(trace->templates, npc_id, tmpl);
            keep = true;
        }
        c->has_current = false;
    } else if (header == 87) { // NPC_UPDATE_MODEL
        ptrdiff_t idx = stbds_hmgeti(trace->templates, GenPop_Int(v, 0));
        if (idx >= 0 && trace->templates[idx].value.models == NULL) {
            const JsonValue *models = GenPop_Field(v, 1);
            if (models == NULL || models->type != JsonType_Array) {
                GenPop_Fail("expected the model files in an array");
            }
            trace->templates[idx].value.models = models;
            keep = true;
        }
    } else if (header == 353 || header == 351) { // CREATE_NAMED_ITEM, CREATE_UNNAMED_ITEM
        int64_t item_key = GEN_POP_KEY(c->instance, GenPop_Int(v, 0));
        if (stbds_hmgeti(trace->items, item_key) < 0) {
            GenPopItem item = { v, header == 351 };
            stbds_hmput(trace->items, item_key, item);
            keep = true;
        }
    } else if (header == 354) { // ITEM_UPDATE
        // Same fields as CREATE_NAMED_ITEM. The server defines gold dropped on
        // the ground with it and reuses the ids of items picked up so it
        // replaces what was there.
        int64_t item_key = GEN_POP_KEY(c->instance, GenPop_Int(v, 0));
        GenPopItem item = { v, false };
        stbds_hmput(trace->items, item_key, item);
        keep = true;
    } else if (header == 346) { // ITEM_SET_PROFESSION
        int64_t item_key = GEN_POP_KEY(c->instance, GenPop_Int(v, 0));
        if (stbds_hmgeti(trace->item_professions, item_key) < 0) {
            stbds_hmput(trace->item_professions, item_key, GenPop_Field(v, 1));
            keep = true;
        }
    } else if (header == 270 || header == 273) { // MANIPULATE_MAP_OBJECT(2)
        bool initial = c->load_finish_ms < 0 || GenPop_FollowsCreation(last_header);
        bool found = false;
        for (size_t idx = 0; idx < stbds_arrlenu(trace->map_objects) && !found; ++idx) {
            found = trace->map_objects[idx].header == header &&
                GenPop_Int(trace->map_objects[idx].fields, 0) == GenPop_Int(v, 0);
        }
        if (initial && !found) {
            // The official servers send the map objects of an agent of type 3
            // right after it.
            int64_t agent_key = c->has_current && GenPop_FollowsCreation(last_header) ? c->current : -1;
            GenPopMapObject object = { (uint16_t)header, v, agent_key };
            stbds_arrput(trace->map_objects, object);
            keep = true;
        } else if (!initial) {
            GenPopObjectChange change = { (uint16_t)header, v, c->instance, GenPop_MsAfterLoad(c) };
            stbds_arrput(trace->object_changes, change);
            keep = true;
        }
    } else if (header == 263 || header == 264) { // GADGET_INFO, GADGET_MODEL
        int64_t model_id = GenPop_Int(v, 0);
        if (stbds_hmgeti(trace->gadgets, model_id) < 0) {
            GenPopGadget gadget = { (uint16_t)header, v };
            stbds_hmput(trace->gadgets, model_id, gadget);
            keep = true;
        }
        c->has_current = false;
    } else if (header == 155 || header == 240 || header == 154 || header == 170 || header == 166 ||
               (header == 159 && GenPop_FieldIs(v, 0, 36) && !(c->has_current && GenPop_FieldIs(v, 1, c->current_id)))) {
        // NPC name, initial effects, scale and the messages of an ally come
        // first.
        int64_t agent_id = GenPop_Int(v, header == 159 ? 1 : 0);
        if (!c->has_current || agent_id != c->current_id) {
            c->has_current = false;
            ptrdiff_t idx = stbds_hmgeti(c->pending, agent_id);
            if (idx < 0) {
                GenPopBefore before = {0};
                stbds_hmput(c->pending, agent_id, before);
                idx = stbds_hmgeti(c->pending, agent_id);
            }
            GenPopBefore *before = &c->pending[idx].value;
            if (header == 155)
                before->name = v;
            else if (header == 240)
                before->effects = v;
            else if (header == 154)
                before->scale = v;
            else if (header == 170)
                before->create_npc = v;
            else if (header == 159)
                before->level = v;
            else
                before->profession = v;
            keep = true;
        }
    } else if (header == 32) { // WORLD_CREATE_AGENT
        keep = GenPop_CreateAgent(c, v);
    } else if (header == 277 && !(c->has_current && GenPop_FieldIs(v, 0, c->current_id))) {
        // A gadget that changed during play: a chest that opens.
        c->has_current = false;
        stbds_hmput(c->gadget_states, GenPop_Int(v, 0), v);
        keep = true;
    } else if (header == 360) { // ITEM_DROP_SOURCE
        c->has_current = false;
        stbds_hmput(c->drop_sources, GenPop_Int(v, 0), GenPop_Int(v, 1));
    } else if (header == 109 || header == 277) { // NPC_UPDATE_WEAPONS and gadget 277
        if (c->has_current && GenPop_FieldIs(v, 0, c->current_id)) {
            GenPopAgent *agent = &stbds_hmgetp(trace->agents, c->current)->value;
            GenPopFields **slot = header == 109 ? &agent->weapons : &agent->h277;
            if (*slot == NULL) {
                *slot = v;
                keep = true;
            }
        }
    } else if (header == 159 || header == 162) { // AGENT_PROPERTY_UPDATE_INT/FLOAT
        if (v->n != 3) {
            GenPop_Fail("expected 3 fields in AGENT_PROPERTY_UPDATE_INT/FLOAT");
        }
        if (c->has_current && GenPop_FieldIs(v, 1, c->current_id)) {
            GenPopAgent *agent = &stbds_hmgetp(trace->agents, c->current)->value;
            GenPop_SetProp(header == 159 ? &agent->int_props : &agent->float_props, GenPop_Int(v, 0), GenPop_Field(v, 2));
            keep = true;
        }
    } else {
        // Any other message ends the messages about the agent.
        c->has_current = false;
    }

    if (keep) {
        ++c->changes;
    }
    return keep;
}

// A line the mapper writes itself (`"hook":"mapper"`, see MapperArchive.c).
static void GenPop_FeedMapperLine(GenPopCollector *c, const JsonValue *msg)
{
    if (Json_StrEq(Json_Get(msg, "name"), "map_enter")) {
        const JsonValue *from = Json_Get(msg, "from_map_id");
        if (GenPop_IsNumber(from)) {
            c->next_from_map = GenPop_ToInt(from);
        }
    }
}

// Reads one line of the trace parsed into `msg` whose values are in `arena`.
// Takes over the arena when it keeps values of it and frees it otherwise.
// Returns non-zero with the reason in `error` when the message can't be read.
// The arena is then kept since a value may already be stored.
static int GenPop_Feed(GenPopCollector *c, JsonArena *arena, const JsonValue *msg, char *error, size_t error_size)
{
    jmp_buf jump;
    jmp_buf *saved = gen_pop.jump;
    gen_pop.jump = &jump;
    if (setjmp(jump) != 0) {
        gen_pop.jump = saved;
        stbsp_snprintf(error, (int)error_size, "%s", gen_pop.error);
        GenPop_KeepArena(c, arena);
        return 1;
    }

    if (Json_StrEq(Json_Get(msg, "hook"), "mapper")) {
        GenPop_FeedMapperLine(c, msg);
        gen_pop.jump = saved;
        JsonArena_Free(arena);
        return 0;
    }
    int64_t header;
    GenPopFields *v = GenPop_MessageFields(arena, msg, &header);
    bool keep = false;
    if (v != NULL) {
        c->time_ms = GenPop_ParseTime(Json_Get(msg, "time"), NULL, 0);
        keep = GenPop_FeedFields(c, header, v);
    }
    gen_pop.jump = saved;
    if (keep) {
        GenPop_KeepArena(c, arena);
    } else {
        JsonArena_Free(arena);
    }
    return 0;
}

// The key in `trace.agents` of the agent `agent_id` of the current instance or
// -1 when it wasn't created.
static int64_t GenPop_AgentKey(GenPopCollector *c, int64_t agent_id)
{
    ptrdiff_t idx = stbds_hmgeti(c->alias, GEN_POP_KEY(c->instance, agent_id));
    return idx >= 0 ? c->alias[idx].value : -1;
}

static GenPopAgent* GenPop_FindAgent(GenPopCollector *c, int64_t key)
{
    ptrdiff_t idx = stbds_hmgeti(c->trace.agents, key);
    return idx >= 0 ? &c->trace.agents[idx].value : NULL;
}

// CREATE_NAMED_ITEM or CREATE_UNNAMED_ITEM of the item `item_id` of the
// current instance or NULL.
static GenPopItem* GenPop_FindItem(GenPopCollector *c, int64_t item_id)
{
    ptrdiff_t idx = stbds_hmgeti(c->trace.items, GEN_POP_KEY(c->instance, item_id));
    return idx >= 0 ? &c->trace.items[idx].value : NULL;
}

static bool GenPop_IsItemAgent(const GenPopAgent *agent)
{
    return GenPop_FieldIs(agent->create, 2, GEN_POP_AGENT_TYPE_ITEM);
}

// Whether the agent belongs to the map: players, their minipets, the party,
// items on the ground and the agents spawned during play don't (see the top
// of the file).
static bool GenPop_KeepAgent(GenPopTrace *trace, const GenPopAgent *agent)
{
    int64_t model_id = GenPop_Int(agent->create, 1);
    int64_t base = model_id >> 28;
    if (base == GEN_POP_PLAYER_BASE || agent->party || agent->spawned || GenPop_IsItemAgent(agent)) {
        return false;
    }
    if (base == GEN_POP_NPC_BASE) {
        ptrdiff_t idx = stbds_hmgeti(trace->templates, model_id & 0x0FFFFFFF);
        if (idx < 0) {
            return false;
        }
        if (GenPop_Int(trace->templates[idx].value.props, 5) & GEN_POP_NPC_FLAG_MINIPET) {
            return false;
        }
    }
    return true;
}


// ---------------------------------------------------------------------------
// The output: the trace is turned into the structs a server reads from a
// manifest then GmMapManifest_Write writes them. Everything GenPop_Build
// allocates is added to the list it's given.

typedef enum GenPopWarningKind {
    // A gadget whose model wasn't declared with 263 or 264.
    GenPopWarning_GadgetModel,
    // A weapon whose CREATE_NAMED_ITEM wasn't sent.
    GenPopWarning_Item,
    // More AGENT_PROPERTY_UPDATE followed an agent than GmMapAgent holds.
    GenPopWarning_Props,
    // An agent of a later visit had the id of another agent of an earlier one.
    GenPopWarning_IdTaken,
} GenPopWarningKind;

// Something the manifest misses.
typedef struct GenPopWarning {
    GenPopWarningKind kind;
    char              text[192];
    // The agent it's about.
    GmPos             pos;
} GenPopWarning;

static void* GenPop_Calloc(size_t count, size_t size)
{
    void *ptr = calloc(count != 0 ? count : 1, size);
    if (ptr == NULL) {
        GenPop_Fail("out of memory");
    }
    if (gen_pop.allocs != NULL) {
        stbds_arrput(*gen_pop.allocs, ptr);
    }
    return ptr;
}

static uint32_t GenPop_U32(const GenPopFields *fields, size_t idx)
{
    return (uint32_t)GenPop_Int(fields, idx);
}

// An encoded string or NULL for a field without one.
static const uint16_t* GenPop_Text(const JsonValue *value, size_t max, uint32_t *count)
{
    *count = 0;
    if (value == NULL || value->type == JsonType_Null) {
        return NULL;
    }
    if (value->type != JsonType_String) {
        GenPop_Fail("expected a string");
    }
    if (value->len > max) {
        GenPop_Fail("a string is longer than the message allows");
    }
    uint16_t *text = GenPop_Calloc(value->len, sizeof(*text));
    memcpy(text, value->str, value->len * sizeof(*text));
    *count = (uint32_t)value->len;
    return text;
}

static GmPos GenPop_AgentPos(const GenPopAgent *agent)
{
    GmPos pos;
    pos.v2 = GenPop_Vec2(GenPop_Field(agent->create, 4));
    pos.plane = (uint16_t)GenPop_Int(agent->create, 5);
    return pos;
}

// The modifiers of CREATE_NAMED_ITEM: the first field of each element.
static size_t GenPop_ItemModifiers(const GenPopFields *item, uint32_t *mods, size_t max)
{
    const JsonValue *nested = GenPop_Field(item, 12);
    if (nested == NULL || nested->type == JsonType_Null) {
        return 0;
    }
    if (nested->type != JsonType_Array || nested->count > max) {
        GenPop_Fail("expected the item modifiers in an array");
    }
    for (size_t idx = 0; idx < nested->count; ++idx) {
        const JsonValue *elem = &nested->items[idx];
        if (elem->type != JsonType_Array || elem->count == 0) {
            GenPop_Fail("expected the item modifiers in an array");
        }
        mods[idx] = (uint32_t)GenPop_ToInt(Json_Get(&elem->items[0], "v"));
    }
    return nested->count;
}

// The item `item_key` (GEN_POP_KEY) from its CREATE_NAMED_ITEM or
// CREATE_UNNAMED_ITEM. The fields of both are the same up to `value`. An
// unnamed item has no model, quantity, name or modifiers so it gets a quantity
// of 1.
static void GenPop_FillItemFrom(const GenPopItem *src, const JsonValue *profession, GmMapItem *item)
{
    const GenPopFields *v = src->fields;
    memset(item, 0, sizeof(*item));
    item->file_id = GenPop_U32(v, 1);
    item->item_type = (uint8_t)GenPop_Int(v, 2);
    item->dye_tint = (uint8_t)GenPop_Int(v, 3);
    item->dye_colors = (uint16_t)GenPop_Int(v, 4);
    item->materials = (uint16_t)GenPop_Int(v, 5);
    item->unk1 = (uint8_t)GenPop_Int(v, 6);
    item->flags = GenPop_U32(v, 7);
    item->value = GenPop_U32(v, 8);
    if (profession != NULL) {
        item->has_profession = true;
        item->profession = (uint8_t)GenPop_ToInt(profession);
    }
    if (src->unnamed) {
        item->quantity = 1;
        return;
    }
    item->model_id = GenPop_U32(v, 9);
    item->quantity = GenPop_U32(v, 10);
    item->name = GenPop_Text(GenPop_Field(v, 11), ARRAY_SIZE(((GmItem *)0)->name.data), &item->n_name);
    uint32_t mods[ARRAY_SIZE(((GmItem *)0)->modifiers.data)];
    size_t n_mods = GenPop_ItemModifiers(v, mods, ARRAY_SIZE(mods));
    if (n_mods != 0) {
        uint32_t *copy = GenPop_Calloc(n_mods, sizeof(*copy));
        memcpy(copy, mods, n_mods * sizeof(*copy));
        item->modifiers = copy;
        item->n_modifiers = (uint32_t)n_mods;
    }
}

static void GenPop_FillItem(GenPopTrace *trace, int64_t item_key, const GenPopItem *src, GmMapItem *item)
{
    ptrdiff_t prof = stbds_hmgeti(trace->item_professions, item_key);
    GenPop_FillItemFrom(src, prof >= 0 ? trace->item_professions[prof].value : NULL, item);
}

static int GenPop_FindI64(const int64_t *values, int64_t value)
{
    for (size_t idx = 0; idx < stbds_arrlenu(values); ++idx) {
        if (values[idx] == value) {
            return (int)idx;
        }
    }
    return -1;
}

// By agent id then by the instance the agent was first created in. The
// official servers give an agent of the map the same id in every instance so
// the order doesn't depend on which visit saw it first (a visit that never
// came close to agents 4 and 5 of 490 put them after all of its own).
static int GenPop_CompareAgents(const void *left, const void *right)
{
    int64_t a = (*(const GenPopAgentEntry *const *)left)->key;
    int64_t b = (*(const GenPopAgentEntry *const *)right)->key;
    uint32_t a_id = GEN_POP_KEY_ID(a);
    uint32_t b_id = GEN_POP_KEY_ID(b);
    if (a_id != b_id) {
        return (a_id > b_id) - (a_id < b_id);
    }
    return (a > b) - (a < b);
}

static void GenPop_FillProps(const GenPopProp *props, GmMapAgentProp *result, uint32_t *count)
{
    size_t n_props = min_size_t(stbds_arrlenu(props), GEN_POP_MAX_PROPS);
    for (size_t idx = 0; idx < n_props; ++idx) {
        result[idx].prop_id = (uint32_t)props[idx].id;
        result[idx].value = (uint32_t)GenPop_ToInt(props[idx].value);
    }
    *count = (uint32_t)n_props;
}

// The item key of a weapon of an agent or -1 for none.
static int64_t GenPop_WeaponKey(const GenPopAgent *agent, size_t idx)
{
    int64_t item_id = GenPop_Int(agent->weapons, idx);
    return item_id != 0 ? GEN_POP_KEY(agent->instance, item_id) : -1;
}

static void GenPop_Warn(GenPopWarning **warnings, GenPopWarningKind kind, const GenPopAgent *agent, const char *fmt, ...)
{
    GenPopWarning warning = {0};
    warning.kind = kind;
    warning.pos = GenPop_AgentPos(agent);
    va_list args;
    va_start(args, fmt);
    stbsp_vsnprintf(warning.text, sizeof(warning.text), fmt, args);
    va_end(args);
    stbds_arrput(*warnings, warning);
}

static void GenPop_BuildPopulation(GenPopTrace *trace, GmMapPopulation *population, GenPopWarning **warnings)
{
    GenPopAgentEntry **kept = NULL;
    for (size_t idx = 0; idx < stbds_hmlenu(trace->agents); ++idx) {
        if (GenPop_KeepAgent(trace, &trace->agents[idx].value)) {
            stbds_arrput(kept, &trace->agents[idx]);
        }
    }
    if (stbds_arrlenu(kept) != 0) {
        qsort(kept, stbds_arrlenu(kept), sizeof(*kept), GenPop_CompareAgents);
    }
    // The same model at the same id is always one agent (GenPop_MatchAgent)
    // so another agent at the id of an earlier visit's belongs to another
    // population of the map: on 490 "Take the Shortcut" (677) had other mobs
    // at the ids of the tutorial's. Only the earlier visit's is kept so the
    // ids of its agents stay those of the official servers.
    for (size_t idx = 1; idx < stbds_arrlenu(kept);) {
        uint32_t agent_id = GEN_POP_KEY_ID(kept[idx]->key);
        if (agent_id != GEN_POP_KEY_ID(kept[idx - 1]->key)) {
            ++idx;
            continue;
        }
        GenPopAgent *agent = &kept[idx]->value;
        GenPop_Warn(warnings, GenPopWarning_IdTaken, agent,
            "Agent %u (model 0x%08" PRIX64 ") of visit %" PRId64 " has the id of another agent of an earlier visit and is left out",
            agent_id, GenPop_Int(agent->create, 1), (int64_t)(kept[idx]->key >> 32));
        stbds_arrdel(kept, idx);
    }
    size_t n_kept = stbds_arrlenu(kept);

    int64_t *used_templates = NULL;
    int64_t *used_gadgets = NULL;
    int64_t *used_items = NULL;
    for (size_t idx = 0; idx < n_kept; ++idx) {
        int64_t agent_id = GEN_POP_KEY_ID(kept[idx]->key);
        GenPopAgent *agent = &kept[idx]->value;
        int64_t model_id = GenPop_Int(agent->create, 1);
        if (GenPop_FieldIs(agent->create, 2, GEN_POP_AGENT_TYPE_GADGET) && GenPop_FindI64(used_gadgets, model_id) < 0) {
            if (stbds_hmgeti(trace->gadgets, model_id) >= 0) {
                stbds_arrput(used_gadgets, model_id);
            } else {
                GenPop_Warn(warnings, GenPopWarning_GadgetModel, agent,
                    "No 263 or 264 for the model %" PRId64 " of gadget %" PRId64, model_id, agent_id);
            }
        }
        if ((model_id >> 28) == GEN_POP_NPC_BASE) {
            int64_t npc_id = model_id & 0x0FFFFFFF;
            if (GenPop_FindI64(used_templates, npc_id) < 0) {
                stbds_arrput(used_templates, npc_id);
            }
        }
        if (agent->weapons != NULL) {
            for (size_t jdx = 1; jdx < agent->weapons->n; ++jdx) {
                int64_t item_key = GenPop_WeaponKey(agent, jdx);
                if (item_key >= 0 && GenPop_FindI64(used_items, item_key) < 0) {
                    if (stbds_hmgeti(trace->items, item_key) < 0) {
                        GenPop_Warn(warnings, GenPopWarning_Item, agent,
                            "No CREATE_NAMED_ITEM or CREATE_UNNAMED_ITEM for item %u of agent %" PRId64, GEN_POP_KEY_ID(item_key), agent_id);
                        continue;
                    }
                    stbds_arrput(used_items, item_key);
                }
            }
        }
    }
    // The items of the chests come after the weapons.
    for (size_t idx = 0; idx < n_kept; ++idx) {
        int64_t agent_id = GEN_POP_KEY_ID(kept[idx]->key);
        GenPopAgent *agent = &kept[idx]->value;
        for (size_t jdx = 0; jdx < stbds_arrlenu(agent->chest_drops); ++jdx) {
            int64_t item_key = agent->chest_drops[jdx];
            if (GenPop_FindI64(used_items, item_key) < 0) {
                if (stbds_hmgeti(trace->items, item_key) < 0) {
                    GenPop_Warn(warnings, GenPopWarning_Item, agent,
                        "No CREATE_NAMED_ITEM or ITEM_UPDATE for item %u of chest %" PRId64, GEN_POP_KEY_ID(item_key), agent_id);
                    continue;
                }
                stbds_arrput(used_items, item_key);
            }
        }
    }

    // The drops of the mobs come after the items of the chests.
    size_t n_kept_items = stbds_arrlenu(used_items);
    size_t n_drop_items = 0;
    for (size_t idx = 0; idx < stbds_arrlenu(used_templates); ++idx) {
        n_drop_items += stbds_arrlenu(stbds_hmget(trace->templates, used_templates[idx]).combat.drops);
    }

    // NPC types
    size_t next_drop_item = n_kept_items;
    size_t n_npcs = stbds_arrlenu(used_templates);
    GmNpcTemplate *npcs = GenPop_Calloc(n_npcs, sizeof(*npcs));
    for (size_t idx = 0; idx < n_npcs; ++idx) {
        int64_t npc_id = used_templates[idx];
        GenPopTemplate tmpl = stbds_hmget(trace->templates, npc_id);
        GenPopFields *props = tmpl.props;
        GmNpcTemplate *npc = &npcs[idx];
        npc->npc_id = (uint32_t)npc_id;
        npc->file_id = GenPop_U32(props, 1);
        npc->h0008 = GenPop_U32(props, 2);
        npc->scale = GenPop_U32(props, 3);
        npc->h0010 = GenPop_U32(props, 4);
        npc->flags = GenPop_U32(props, 5);
        npc->profession = (uint8_t)GenPop_Int(props, 6);
        npc->level = (uint8_t)GenPop_Int(props, 7);
        npc->name = GenPop_Text(GenPop_Field(props, 8), ARRAY_SIZE(((GameSrv_NpcUpdateProperties *)0)->name), &npc->n_name);
        if (tmpl.models != NULL) {
            if (tmpl.models->count > GM_NPC_MAX_MODEL_FILES) {
                GenPop_Fail("an NPC has more model files than GM_NPC_MAX_MODEL_FILES");
            }
            npc->has_model = true;
            npc->n_model_files = (uint32_t)tmpl.models->count;
            for (size_t jdx = 0; jdx < tmpl.models->count; ++jdx) {
                npc->model_files[jdx] = (uint32_t)GenPop_ToInt(&tmpl.models->items[jdx]);
            }
        }
        const GenPopCombat *src = &tmpl.combat;
        if (src->seen && (src->health >= 0 || src->attack_ms >= 0 || src->damage_max >= 0 || src->deaths != 0)) {
            GmNpcCombat *combat = &npc->combat;
            npc->has_combat = true;
            combat->health = src->health >= 0 ? (uint32_t)src->health : 0;
            combat->attack_ms = src->attack_ms >= 0 ? (uint32_t)src->attack_ms : 0;
            combat->damage_min = src->damage_min >= 0 ? (uint32_t)src->damage_min : 0;
            combat->damage_max = src->damage_max >= 0 ? (uint32_t)src->damage_max : 0;
            combat->xp = src->xp >= 0 ? (uint32_t)src->xp : 0;
            combat->deaths = (uint32_t)src->deaths;
            for (size_t jdx = 0; jdx < stbds_arrlenu(src->drops); ++jdx) {
                GmNpcDrop *drop = &combat->drops[combat->n_drops++];
                drop->item = (int32_t)next_drop_item++;
                drop->count = (uint32_t)src->drops[jdx].count;
                drop->owner = src->drops[jdx].owner;
                drop->source = src->drops[jdx].source;
            }
        }
    }

    // Gadget models
    size_t n_gadgets = stbds_arrlenu(used_gadgets);
    GmGadgetTemplate *gadgets = GenPop_Calloc(n_gadgets, sizeof(*gadgets));
    for (size_t idx = 0; idx < n_gadgets; ++idx) {
        int64_t model_id = used_gadgets[idx];
        GenPopGadget src = stbds_hmget(trace->gadgets, model_id);
        GmGadgetTemplate *gadget = &gadgets[idx];
        gadget->model_id = (uint32_t)model_id;
        if (src.header == 263) {
            gadget->has_info = true;
            gadget->h1 = GenPop_U32(src.fields, 1);
            gadget->h2 = GenPop_U32(src.fields, 2);
            gadget->h3 = (uint8_t)GenPop_Int(src.fields, 3);
            gadget->name = GenPop_Text(GenPop_Field(src.fields, 4), ARRAY_SIZE(((GameSrv_GadgetInfo *)0)->name), &gadget->n_name);
        }
    }

    // Items
    size_t n_items = n_kept_items + n_drop_items;
    GmMapItem *items = GenPop_Calloc(n_items, sizeof(*items));
    for (size_t idx = 0; idx < n_kept_items; ++idx) {
        GenPop_FillItem(trace, used_items[idx], &stbds_hmgetp(trace->items, used_items[idx])->value, &items[idx]);
    }
    for (size_t idx = 0, item = n_kept_items; idx < n_npcs; ++idx) {
        const GenPopCombat *src = &stbds_hmgetp(trace->templates, used_templates[idx])->value.combat;
        for (size_t jdx = 0; jdx < stbds_arrlenu(src->drops); ++jdx) {
            GenPop_FillItemFrom(&src->drops[jdx].item, src->drops[jdx].profession, &items[item++]);
        }
    }

    // Agents
    GmMapAgent *agents = GenPop_Calloc(n_kept, sizeof(*agents));
    for (size_t idx = 0; idx < n_kept; ++idx) {
        GenPopAgent *src = &kept[idx]->value;
        GenPopFields *c = src->create;
        GmMapAgent *agent = &agents[idx];
        agent->model_id = GenPop_U32(c, 1);
        agent->agent_type = (uint8_t)GenPop_Int(c, 2);
        agent->h000B = (uint8_t)GenPop_Int(c, 3);
        agent->position = GenPop_AgentPos(src);
        agent->direction = GenPop_Vec2(GenPop_Field(c, 6));
        agent->h001E = (uint8_t)GenPop_Int(c, 7);
        agent->speed_base = GenPop_ToFloat(GenPop_Field(c, 8));
        agent->h0023 = GenPop_ToFloat(GenPop_Field(c, 9));
        agent->h0027 = GenPop_U32(c, 10);
        agent->team_token = GenPop_U32(c, 11);
        agent->h003F = GenPop_U32(c, 16);
        if (src->before.effects != NULL && src->before.effects->n != 0) {
            agent->has_effects = true;
            agent->effects = GenPop_U32(src->before.effects, 1);
        }
        if (src->before.name != NULL && src->before.name->n != 0) {
            agent->name = GenPop_Text(GenPop_Field(src->before.name, 1), ARRAY_SIZE(((GameSrv_AgentUpdateNpcName *)0)->name), &agent->n_name);
        }
        if (src->before.scale != NULL && src->before.scale->n != 0) {
            agent->has_scale = true;
            agent->scale = GenPop_U32(src->before.scale, 1);
        }
        agent->is_ally = src->before.create_npc != NULL;
        if (src->before.level != NULL && src->before.level->n == 3) {
            agent->has_level = true;
            agent->level = GenPop_U32(src->before.level, 2);
        }
        if (src->before.profession != NULL && src->before.profession->n >= 3) {
            agent->has_profession = true;
            agent->primary = (uint8_t)GenPop_Int(src->before.profession, 1);
            agent->secondary = (uint8_t)GenPop_Int(src->before.profession, 2);
        }
        agent->leadhand = -1;
        agent->offhand = -1;
        if (src->weapons != NULL && src->weapons->n != 0) {
            agent->has_weapons = true;
            agent->leadhand = GenPop_FindI64(used_items, GenPop_WeaponKey(src, 1));
            agent->offhand = GenPop_FindI64(used_items, GenPop_WeaponKey(src, 2));
        }
        if (src->h277 != NULL && src->h277->n != 0) {
            agent->has_h277 = true;
            agent->h277 = GenPop_U32(src->h277, 1);
        }
        if (stbds_arrlenu(src->chest_drops) != 0) {
            agent->is_chest = true;
            agent->chest_h277 = src->chest_h277 != NULL ? GenPop_U32(src->chest_h277, 1) : 0;
            for (size_t jdx = 0; jdx < stbds_arrlenu(src->chest_drops); ++jdx) {
                int item = GenPop_FindI64(used_items, src->chest_drops[jdx]);
                if (item >= 0) {
                    agent->chest_drop_professions[agent->n_chest_drops] = src->chest_drop_professions[jdx];
                    agent->chest_drops[agent->n_chest_drops++] = item;
                }
            }
        }
        GenPop_FillProps(src->int_props, agent->int_props, &agent->n_int_props);
        GenPop_FillProps(src->float_props, agent->float_props, &agent->n_float_props);
        if (src->rotation != NULL) {
            uint32_t bits = (uint32_t)GenPop_ToInt(src->rotation);
            agent->has_rotation = true;
            memcpy(&agent->rotation, &bits, sizeof(agent->rotation));
        }
        if (stbds_arrlenu(src->int_props) > GEN_POP_MAX_PROPS || stbds_arrlenu(src->float_props) > GEN_POP_MAX_PROPS) {
            GenPop_Warn(warnings, GenPopWarning_Props, src,
                "Agent %u has more properties than GM_MAP_AGENT_MAX_PROPS. The others are left out.", GEN_POP_KEY_ID(kept[idx]->key));
        }
    }

    // Map objects
    size_t n_objects = stbds_arrlenu(trace->map_objects);
    GmMapObjectUpdate *objects = GenPop_Calloc(n_objects, sizeof(*objects));
    for (size_t idx = 0; idx < n_objects; ++idx) {
        GenPopMapObject *src = &trace->map_objects[idx];
        objects[idx].header = src->header;
        objects[idx].object_id = (uint16_t)GenPop_Int(src->fields, 0);
        objects[idx].value1 = GenPop_U32(src->fields, 1);
        objects[idx].value2 = GenPop_U32(src->fields, 2);
        objects[idx].agent = -1;
        for (size_t jdx = 0; jdx < n_kept && src->agent_key >= 0; ++jdx) {
            if (kept[jdx]->key == src->agent_key) {
                objects[idx].agent = (int32_t)jdx;
                break;
            }
        }
    }

    // The agents created before the player. The others come after it.
    size_t n_before_player = n_kept;
    if (trace->player_key >= 0) {
        n_before_player = 0;
        while (n_before_player < n_kept && GEN_POP_KEY_ID(kept[n_before_player]->key) < GEN_POP_KEY_ID(trace->player_key)) {
            ++n_before_player;
        }
    }

    population->npcs = npcs;
    population->n_npcs = n_npcs;
    population->gadgets = gadgets;
    population->n_gadgets = n_gadgets;
    population->items = items;
    population->n_items = n_items;
    population->agents = agents;
    population->n_agents = n_kept;
    population->map_objects = objects;
    population->n_map_objects = n_objects;
    population->n_before_player = n_before_player;
    if (trace->has_manifest) {
        for (size_t phase = 0; phase < 2; ++phase) {
            population->manifest[phase].ptr = trace->manifest[phase];
            population->manifest[phase].len = stbds_arrlenu(trace->manifest[phase]);
        }
    }

    stbds_arrfree(kept);
    stbds_arrfree(used_templates);
    stbds_arrfree(used_gadgets);
    stbds_arrfree(used_items);
}

// Builds the population of what the collector read. Every allocation is added
// to `*allocs` (an stb_ds array) and what's missing to `*warnings`. The
// instance manifest points into the collector. Returns non-zero with the reason
// in `error` when the trace can't be turned into a population.
static int GenPop_Build(GenPopCollector *c, GmMapPopulation *population, void ***allocs, GenPopWarning **warnings, char *error, size_t error_size)
{
    jmp_buf jump;
    jmp_buf *saved_jump = gen_pop.jump;
    void ***saved_allocs = gen_pop.allocs;
    gen_pop.jump = &jump;
    gen_pop.allocs = allocs;
    if (setjmp(jump) != 0) {
        gen_pop.jump = saved_jump;
        gen_pop.allocs = saved_allocs;
        stbsp_snprintf(error, (int)error_size, "%s", gen_pop.error);
        memset(population, 0, sizeof(*population));
        return 1;
    }
    memset(population, 0, sizeof(*population));
    GenPop_BuildPopulation(&c->trace, population, warnings);
    gen_pop.jump = saved_jump;
    gen_pop.allocs = saved_allocs;
    return 0;
}

// Sets the map file and the spawn point of a new manifest from the first
// INSTANCE_LOAD_SPAWN_POINT and whether it's explorable from the first
// INSTANCE_LOAD_INFO. Returns false when the trace has no spawn point.
static bool GenPop_SetSpawnPoint(GenPopCollector *c, GmMapConfig *config)
{
    if (c->trace.explorable >= 0) {
        config->is_explorable = c->trace.explorable != 0;
    }
    GenPopFields *spawn = c->trace.spawn_point;
    if (spawn == NULL) {
        return false;
    }
    jmp_buf jump;
    jmp_buf *saved = gen_pop.jump;
    gen_pop.jump = &jump;
    if (setjmp(jump) != 0) {
        gen_pop.jump = saved;
        return false;
    }
    config->map_file_id = GenPop_U32(spawn, 0);
    config->n_spawnpoints = 1;
    config->spawnpoints[0].pos.v2 = GenPop_Vec2(GenPop_Field(spawn, 1));
    config->spawnpoints[0].pos.plane = (uint16_t)GenPop_Int(spawn, 2);
    config->spawnpoints[0].heading = (uint8_t)GenPop_Int(spawn, 3);
    gen_pop.jump = saved;
    return true;
}

static bool GenPop_IsSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

// Parses one line of a trace. Returns false for an empty line. `*ok` is false
// when it isn't valid JSON.
static bool GenPop_ParseLine(const char *line, size_t len, JsonArena *arena, JsonValue *msg, bool *ok)
{
    const char *start = line, *end = line + len;
    while (start < end && GenPop_IsSpace(*start))
        ++start;
    while (start < end && GenPop_IsSpace(end[-1]))
        --end;
    *ok = true;
    if (start == end) {
        return false;
    }
    memset(arena, 0, sizeof(*arena));
    *ok = Json_Parse(start, (size_t)(end - start), arena, msg);
    return true;
}

// MapperArchive.c comes after this file in the unity build (build_mapper.c).
typedef void (*MapperLineFn)(const char *line, size_t len, void *param);
static int MapperArchive_ReadFile(const char *path, MapperLineFn fn, void *param);

typedef struct GenPopCollectState {
    GenPopCollector *c;
    const char      *path;
    size_t           line_no;
    bool             failed;
} GenPopCollectState;

static void GenPop_CollectLine(const char *line, size_t len, void *param)
{
    GenPopCollectState *state = param;
    ++state->line_no;
    if (state->failed) {
        return;
    }
    JsonArena arena;
    JsonValue msg;
    bool ok;
    if (!GenPop_ParseLine(line, len, &arena, &msg, &ok)) {
        return;
    }
    char error[256];
    if (!ok) {
        JsonArena_Free(&arena);
        stbsp_snprintf(error, sizeof(error), "invalid JSON");
    } else if (GenPop_Feed(state->c, &arena, &msg, error, sizeof(error)) == 0) {
        return;
    }
    fprintf(stderr, "%s:%zu: %s\n", state->path, state->line_no, error);
    state->failed = true;
}

// Reads a trace: a `trace-packets` trace, a mapper trace or a file of the
// archive, plain or compressed with gzip.
static int GenPop_Collect(const char *path, GenPopCollector *c)
{
    GenPopCollectState state = {c, path, 0, false};
    if (MapperArchive_ReadFile(path, GenPop_CollectLine, &state) != 0) {
        fprintf(stderr, "Couldn't open '%s'\n", path);
        return 1;
    }
    return state.failed ? 1 : 0;
}

// Reads the manifest at `path` when it exists. Returns false when it exists
// but couldn't be read.
static bool GenPop_ReadExisting(const char *path, GmMapManifest **result)
{
    *result = NULL;
    bool exists;
    array_uint8_t content = {0};
    int err = GmMapManifest_ReadFile(path, &content, &exists);
    if (!exists) {
        return true;
    }
    if (err != 0) {
        fprintf(stderr, "Couldn't read '%s'\n", path);
        array_free(&content);
        return false;
    }
    char error[256];
    err = GmMapManifest_Parse((const char *)content.ptr, content.len, result, error, sizeof(error));
    array_free(&content);
    if (err != 0) {
        fprintf(stderr, "'%s' isn't a valid manifest: %s\n", path, error);
        return false;
    }
    return true;
}

// The chest of 490 drops a weapon of the player's profession so one trace has
// one of them. The drops of the professions the traces don't have are kept
// from the existing manifest for the chest of the same model at the same
// place. Their items are added after the others.
static void GenPop_KeepChestDrops(GmMapPopulation *population, const GmMapPopulation *old)
{
    if (old == NULL) {
        return;
    }
    GmMapItem *items = NULL;
    GmMapAgent *agents = NULL;
    for (size_t idx = 0; idx < population->n_agents; ++idx) {
        const GmMapAgent *agent = &population->agents[idx];
        if (!agent->is_chest) {
            continue;
        }
        const GmMapAgent *match = NULL;
        for (size_t jdx = 0; jdx < old->n_agents && match == NULL; ++jdx) {
            const GmMapAgent *candidate = &old->agents[jdx];
            if (candidate->is_chest && candidate->model_id == agent->model_id &&
                GenPop_Distance(candidate->position.v2, agent->position.v2) < 1.f)
            {
                match = candidate;
            }
        }
        if (match == NULL) {
            continue;
        }
        for (uint32_t drop = 0; drop < match->n_chest_drops; ++drop) {
            uint8_t profession = match->chest_drop_professions[drop];
            int32_t item_idx = match->chest_drops[drop];
            const GmMapAgent *current = agents != NULL ? &agents[idx] : agent;
            bool known = false;
            for (uint32_t jdx = 0; jdx < current->n_chest_drops; ++jdx) {
                known = known || current->chest_drop_professions[jdx] == profession;
            }
            if (known || item_idx < 0 || old->n_items <= (size_t)item_idx ||
                GM_MAP_AGENT_MAX_DROPS <= current->n_chest_drops)
            {
                continue;
            }
            // Copied once so the population's arrays can be changed.
            if (agents == NULL) {
                agents = malloc(population->n_agents * sizeof(*agents));
                memcpy(agents, population->agents, population->n_agents * sizeof(*agents));
                for (size_t jdx = 0; jdx < population->n_items; ++jdx) {
                    stbds_arrput(items, population->items[jdx]);
                }
            }
            GmMapAgent *chest = &agents[idx];
            chest->chest_drops[chest->n_chest_drops] = (int32_t)stbds_arrlenu(items);
            chest->chest_drop_professions[chest->n_chest_drops] = profession;
            ++chest->n_chest_drops;
            stbds_arrput(items, old->items[item_idx]);
            fprintf(stderr, "Kept the drop of profession %u of the chest of agent %zu from the existing manifest\n",
                (unsigned)profession, idx);
        }
    }
    if (agents != NULL) {
        population->agents = agents;
        population->items = items;
        population->n_items = stbds_arrlenu(items);
    }
}

#define GEN_POP_USAGE "TRACE... MAP_ID [NAME] [-o FILE]"

int GenMapPopulation_Main(int argc, char **argv)
{
    // The traces come before the map id (the first argument that's only
    // digits) and the name after it.
    const char **traces = NULL;
    const char *map_arg = NULL;
    const char *name = NULL;
    const char *output = NULL;
    bool valid = true;
    for (int idx = 1; idx < argc; ++idx) {
        const char *arg = argv[idx];
        if ((strcmp(arg, "-o") == 0 || strcmp(arg, "--output") == 0) && idx + 1 < argc) {
            output = argv[++idx];
        } else if (arg[0] == '-') {
            valid = false;
            break;
        } else if (map_arg == NULL && arg[strspn(arg, "0123456789")] == '\0') {
            map_arg = arg;
        } else if (map_arg == NULL) {
            stbds_arrput(traces, arg);
        } else if (name == NULL) {
            name = arg;
        } else {
            valid = false;
            break;
        }
    }
    if (!valid || map_arg == NULL || stbds_arrlenu(traces) == 0) {
        fprintf(stderr,
            "Usage: Mapper gen-map-population " GEN_POP_USAGE "\n"
            "\n"
            "Writes the manifest of the map MAP_ID with the population of official\n"
            "traces recorded with `trace-packets` or the mapper (plain or .jsonl.gz like\n"
            "the files of the mapper's archive). The traces are read in order like the\n"
            "visits of one recording. When FILE exists only its population is replaced\n"
            "and the chest drops of the professions the traces don't have are kept.\n"
            "NAME names the map in the manifest, for example\n"
            "`Mapper gen-map-population official-map.jsonl 148 AscalonCityPreSearing\n"
            "-o data/maps/148.json` or `Mapper gen-map-population\n"
            "~/.local/share/opentyria/mapper/archive/490/*.jsonl.gz 490 -o data/maps/490.json`.\n");
        return 2;
    }

    char *end;
    int64_t map_id = strtoll(map_arg, &end, 10);
    if (*map_arg == '\0' || *end != '\0' || map_id <= 0 || map_id > MAPPER_MAX_MAP_ID) {
        fprintf(stderr, "Invalid map id '%s'\n", map_arg);
        return 2;
    }
    MapId known;
    if (MapId_FromInt((int)map_id, &known) != 0) {
        fprintf(stderr, "Map id %" PRId64 " isn't in MapIdDefs in code/OpenTyria/GmMaps.h. Add it there so OpenTyria can host the map.\n", map_id);
    }

    GmMapManifest *existing = NULL;
    if (output != NULL && !GenPop_ReadExisting(output, &existing)) {
        return 1;
    }
    if (existing != NULL && (int64_t)existing->config.map_id != map_id) {
        fprintf(stderr, "'%s' is the manifest of map %u\n", output, (unsigned)existing->config.map_id);
        return 1;
    }

    static GenPopCollector collector;
    GenPop_Init(&collector, map_id);
    for (size_t idx = 0; idx < stbds_arrlenu(traces); ++idx) {
        if (GenPop_Collect(traces[idx], &collector) != 0) {
            return 1;
        }
    }

    static GmMapManifest manifest;
    if (existing != NULL) {
        manifest.config = existing->config;
        memcpy(manifest.name, existing->name, sizeof(manifest.name));
        // The story is written by hand (see GmStory.h).
        manifest.story_json = existing->story_json;
    } else {
        manifest.config.map_id = (MapId)map_id;
        if (!GenPop_SetSpawnPoint(&collector, &manifest.config)) {
            fprintf(stderr, "No INSTANCE_LOAD_SPAWN_POINT in the trace. Set map_file_id in the manifest.\n");
        }
    }
    if (name != NULL) {
        stbsp_snprintf(manifest.name, sizeof(manifest.name), "%s", name);
    }

    void **allocs = NULL;
    GenPopWarning *warnings = NULL;
    char error[256];
    if (GenPop_Build(&collector, &manifest.population, &allocs, &warnings, error, sizeof(error)) != 0) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    GenPop_KeepChestDrops(&manifest.population, existing != NULL ? existing->config.population : NULL);
    for (size_t idx = 0; idx < stbds_arrlenu(warnings); ++idx) {
        fprintf(stderr, "%s\n", warnings[idx].text);
    }
    manifest.config.population = &manifest.population;

    char *out = NULL;
    GmMapManifest_Write(&out, &manifest);

    // Written only once everything was read so a bad trace leaves the old
    // file in place.
    int ret = 0;
    FILE *file = output ? fopen(output, "wb") : stdout;
    if (file == NULL) {
        fprintf(stderr, "Couldn't write '%s'\n", output);
        ret = 1;
    } else {
        size_t len = stbds_arrlenu(out);
        if (fwrite(out, 1, len, file) != len || fflush(file) != 0) {
            ret = 1;
        }
        if (output != NULL && fclose(file) != 0) {
            ret = 1;
        }
        if (ret != 0) {
            fprintf(stderr, "Couldn't write '%s'\n", output ? output : "stdout");
        }
    }

    const GmMapPopulation *population = &manifest.population;
    fprintf(stderr, "%zu NPC types, %zu gadget models, %zu items, %zu agents, %zu map objects, manifest %s\n",
        population->n_npcs, population->n_gadgets, population->n_items, population->n_agents,
        population->n_map_objects, collector.trace.has_manifest ? "found" : "missing");

    stbds_arrfree(out);
    // `existing`, the collector and the population are freed when the process
    // ends.
    return ret;
}
