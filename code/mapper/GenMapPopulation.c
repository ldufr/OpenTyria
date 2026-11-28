#pragma once

// `Mapper gen-map-population`: writes the population of a map manifest from
// an official trace. Only the mapper uses it so it isn't part of OpenTyria.
//
// Reads a trace recorded with `trace-packets` against the official servers (see
// CLAUDE.md) and writes what OpenTyria sends to populate the map: the NPC
// types, the gadget models, the NPCs and gadgets, the weapons the NPCs hold,
// the map objects and the instance manifest. See GmMapManifest.h.
//
//   Mapper gen-map-population TRACE MAP_ID [NAME] -o data/maps/<MAP_ID>.json
//
// When the output file exists only its population is replaced. The map file,
// spawn points and intro are kept. A new file gets the map file and the spawn
// point of the trace.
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
// then are added. The map objects a cinematic opens or closes aren't kept
// either. The mapper records the cinematic itself (see MapperCinematics.c).

#define GEN_POP_PLAYER_BASE       3
#define GEN_POP_NPC_BASE          2
// The agent_type of WORLD_CREATE_AGENT for a gadget.
#define GEN_POP_AGENT_TYPE_GADGET 2
// Set in the NPC_UPDATE_PROPERTIES flags of the minipets players bring.
#define GEN_POP_NPC_FLAG_MINIPET  0x10000
// GM_MAX_PROPS in GmMapPopulation.h.
#define GEN_POP_MAX_PROPS         4
// How far apart two agents of different visits may stand to be the same one.
#define GEN_POP_SAME_PLACE        1.0f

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

// ---------------------------------------------------------------------------
// What the trace says about the map.

typedef struct GenPopTemplate {
    GenPopFields    *props;
    const JsonValue *models;
} GenPopTemplate;

typedef struct GenPopProp {
    int64_t          id;
    const JsonValue *value;
} GenPopProp;

typedef struct GenPopBefore {
    GenPopFields *name;    // 155
    GenPopFields *effects; // 240
    GenPopFields *scale;   // 154
} GenPopBefore;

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
} GenPopAgent;

typedef struct GenPopGadget {
    uint16_t      header;
    GenPopFields *fields;
} GenPopGadget;

typedef struct GenPopMapObject {
    uint16_t      header;
    GenPopFields *fields;
} GenPopMapObject;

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
typedef struct { int64_t key; GenPopFields *value; } GenPopItemEntry;
typedef struct { int64_t key; const JsonValue *value; } GenPopProfessionEntry;
typedef struct { int64_t key; GenPopAgent value; } GenPopAgentEntry;
typedef struct { int64_t key; GenPopGadget value; } GenPopGadgetEntry;
typedef struct { int64_t key; GenPopBefore value; } GenPopPendingEntry;
typedef struct { int64_t key; int64_t value; } GenPopAliasEntry;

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
    GenPopMapObject       *map_objects;
    bool                   has_manifest;
    uint8_t               *manifest[2];
    // The first INSTANCE_LOAD_SPAWN_POINT. It gives the map file and a spawn
    // point for a map that has no manifest yet.
    GenPopFields          *spawn_point;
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
    // The arenas of the messages that are kept.
    JsonArena         *arenas;
    // Incremented whenever something new is kept.
    uint64_t           changes;
} GenPopCollector;

static void GenPop_Init(GenPopCollector *c, int64_t map_id)
{
    memset(c, 0, sizeof(*c));
    c->map_id = map_id;
}

static void GenPop_FreeActors(GenPopCollector *c)
{
    for (size_t idx = 0; idx < stbds_arrlenu(c->actors); ++idx) {
        stbds_arrfree(c->actors[idx].msgs);
    }
    stbds_arrfree(c->actors);
    c->has_actor = false;
}

static void GenPop_Free(GenPopCollector *c)
{
    GenPop_FreeActors(c);
    for (size_t idx = 0; idx < stbds_hmlenu(c->trace.agents); ++idx) {
        stbds_arrfree(c->trace.agents[idx].value.int_props);
        stbds_arrfree(c->trace.agents[idx].value.float_props);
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

// The agent of an earlier instance that `create` (WORLD_CREATE_AGENT) creates
// again or -1.
static int64_t GenPop_MatchAgent(GenPopCollector *c, const GenPopFields *create)
{
    int64_t agent_id = GenPop_Int(create, 0);
    int64_t model_id = GenPop_Int(create, 1);
    Vec2f pos = GenPop_Vec2(GenPop_Field(create, 4));
    int64_t plane = GenPop_Int(create, 5);

    int64_t same_id = -1;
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
    }
    return same_id;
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

// The agents the cinematic created that are still there are added as if they
// were created now.
static void GenPop_EndCinematic(GenPopCollector *c)
{
    c->in_cinematic = false;
    c->has_current = false;
    c->has_actor = false;
    GenPopActor *actors = c->actors;
    c->actors = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(actors); ++idx) {
        for (size_t jdx = 0; jdx < stbds_arrlenu(actors[idx].msgs); ++jdx) {
            GenPop_FeedFields(c, actors[idx].msgs[jdx].header, actors[idx].msgs[jdx].v);
        }
        c->has_current = false;
        stbds_arrfree(actors[idx].msgs);
    }
    stbds_arrfree(actors);
}

// Reads one message. Returns true when values of `arena` are kept: the caller
// then hands it to GenPop_KeepArena.
static bool GenPop_FeedFields(GenPopCollector *c, int64_t header, GenPopFields *v)
{
    GenPopTrace *trace = &c->trace;
    int64_t map_id = c->map_id;
    bool keep = false;

    if (header == 380) { // INSTANCE_LOAD_HEAD
        ++c->instance;
        c->in_map = false;
        c->has_current = false;
        c->has_phase = false;
        stbds_hmfree(c->pending);
        c->in_cinematic = false;
        c->instance_has_map = false;
        GenPop_FreeActors(c);
    } else if (header == 410) { // INSTANCE_LOAD_INFO
        c->in_map = GenPop_FieldIs(v, 1, map_id);
        c->instance_has_map = true;
        c->has_current = false;
    } else if (header == 153) { // MAP_UPDATE_CURRENT
        if (!c->instance_has_map) {
            c->in_map = GenPop_FieldIs(v, 0, map_id);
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
    } else if (c->in_cinematic && GenPop_FeedCinematic(c, header, v, &keep)) {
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
    } else if (header == 86) { // NPC_UPDATE_PROPERTIES
        int64_t npc_id = GenPop_Int(v, 0);
        if (stbds_hmgeti(trace->templates, npc_id) < 0) {
            GenPopTemplate tmpl = { v, NULL };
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
    } else if (header == 353) { // CREATE_NAMED_ITEM
        int64_t item_key = GEN_POP_KEY(c->instance, GenPop_Int(v, 0));
        if (stbds_hmgeti(trace->items, item_key) < 0) {
            stbds_hmput(trace->items, item_key, v);
            keep = true;
        }
    } else if (header == 346) { // ITEM_SET_PROFESSION
        int64_t item_key = GEN_POP_KEY(c->instance, GenPop_Int(v, 0));
        if (stbds_hmgeti(trace->item_professions, item_key) < 0) {
            stbds_hmput(trace->item_professions, item_key, GenPop_Field(v, 1));
            keep = true;
        }
    } else if (header == 270 || header == 273) { // MANIPULATE_MAP_OBJECT(2)
        bool found = false;
        for (size_t idx = 0; idx < stbds_arrlenu(trace->map_objects) && !found; ++idx) {
            found = trace->map_objects[idx].header == header && GenPop_FieldsEqual(trace->map_objects[idx].fields, v);
        }
        if (!found) {
            GenPopMapObject object = { (uint16_t)header, v };
            stbds_arrput(trace->map_objects, object);
            keep = true;
        }
    } else if (header == 263 || header == 264) { // gadget model
        int64_t model_id = GenPop_Int(v, 0);
        if (stbds_hmgeti(trace->gadgets, model_id) < 0) {
            GenPopGadget gadget = { (uint16_t)header, v };
            stbds_hmput(trace->gadgets, model_id, gadget);
            keep = true;
        }
        c->has_current = false;
    } else if (header == 155 || header == 240 || header == 154) {
        // NPC name, initial effects and scale come first.
        int64_t agent_id = GenPop_Int(v, 0);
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
            else
                before->scale = v;
            keep = true;
        }
    } else if (header == 32) { // WORLD_CREATE_AGENT
        int64_t agent_id = GenPop_Int(v, 0);
        int64_t key = GEN_POP_KEY(c->instance, agent_id);
        GenPopBefore before = {0};
        ptrdiff_t idx = stbds_hmgeti(c->pending, agent_id);
        if (idx >= 0) {
            before = c->pending[idx].value;
            stbds_hmdel(c->pending, agent_id);
        }
        c->has_current = false;
        if (stbds_hmgeti(c->alias, key) < 0) {
            int64_t same = GenPop_MatchAgent(c, v);
            if (same >= 0) {
                stbds_hmgetp(trace->agents, same)->value.seen_in = c->instance;
                stbds_hmput(c->alias, key, same);
            } else {
                GenPopAgent agent = {0};
                agent.create = v;
                agent.before = before;
                agent.instance = c->instance;
                agent.seen_in = c->instance;
                stbds_hmput(trace->agents, key, agent);
                stbds_hmput(c->alias, key, key);
                c->has_current = true;
                c->current = key;
                c->current_id = agent_id;
                keep = true;
            }
        }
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

    int64_t header;
    GenPopFields *v = GenPop_MessageFields(arena, msg, &header);
    bool keep = v != NULL && GenPop_FeedFields(c, header, v);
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

// CREATE_NAMED_ITEM of the item `item_id` of the current instance or NULL.
static GenPopFields* GenPop_FindItem(GenPopCollector *c, int64_t item_id)
{
    ptrdiff_t idx = stbds_hmgeti(c->trace.items, GEN_POP_KEY(c->instance, item_id));
    return idx >= 0 ? c->trace.items[idx].value : NULL;
}

// Whether the agent belongs to the map: players and their minipets don't.
static bool GenPop_KeepAgent(GenPopTrace *trace, const GenPopAgent *agent)
{
    int64_t model_id = GenPop_Int(agent->create, 1);
    int64_t base = model_id >> 28;
    if (base == GEN_POP_PLAYER_BASE) {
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

// The item `item_key` (GEN_POP_KEY) from its CREATE_NAMED_ITEM `v`.
static void GenPop_FillItem(GenPopTrace *trace, int64_t item_key, const GenPopFields *v, GmMapItem *item)
{
    memset(item, 0, sizeof(*item));
    item->file_id = GenPop_U32(v, 1);
    item->item_type = (uint8_t)GenPop_Int(v, 2);
    item->dye_tint = (uint8_t)GenPop_Int(v, 3);
    item->dye_colors = (uint16_t)GenPop_Int(v, 4);
    item->materials = (uint16_t)GenPop_Int(v, 5);
    item->unk1 = (uint8_t)GenPop_Int(v, 6);
    item->flags = GenPop_U32(v, 7);
    item->value = GenPop_U32(v, 8);
    item->model_id = GenPop_U32(v, 9);
    item->quantity = GenPop_U32(v, 10);
    ptrdiff_t prof = stbds_hmgeti(trace->item_professions, item_key);
    if (prof >= 0) {
        item->has_profession = true;
        item->profession = (uint8_t)GenPop_ToInt(trace->item_professions[prof].value);
    }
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

static int GenPop_FindI64(const int64_t *values, int64_t value)
{
    for (size_t idx = 0; idx < stbds_arrlenu(values); ++idx) {
        if (values[idx] == value) {
            return (int)idx;
        }
    }
    return -1;
}

static int GenPop_CompareAgents(const void *left, const void *right)
{
    int64_t a = (*(const GenPopAgentEntry *const *)left)->key;
    int64_t b = (*(const GenPopAgentEntry *const *)right)->key;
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
                            "No CREATE_NAMED_ITEM for item %u of agent %" PRId64, GEN_POP_KEY_ID(item_key), agent_id);
                        continue;
                    }
                    stbds_arrput(used_items, item_key);
                }
            }
        }
    }

    // NPC types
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
    size_t n_items = stbds_arrlenu(used_items);
    GmMapItem *items = GenPop_Calloc(n_items, sizeof(*items));
    for (size_t idx = 0; idx < n_items; ++idx) {
        GenPop_FillItem(trace, used_items[idx], stbds_hmget(trace->items, used_items[idx]), &items[idx]);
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
        GenPop_FillProps(src->int_props, agent->int_props, &agent->n_int_props);
        GenPop_FillProps(src->float_props, agent->float_props, &agent->n_float_props);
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
// INSTANCE_LOAD_SPAWN_POINT. Returns false when the trace has none.
static bool GenPop_SetSpawnPoint(GenPopCollector *c, GmMapConfig *config)
{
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

// Reads the next line into `*line`. Returns false at the end of the file.
static bool GenPop_ReadLine(FILE *file, char **line, size_t *len)
{
    stbds_arrsetlen(*line, 0);
    int c;
    while ((c = fgetc(file)) != EOF && c != '\n') {
        stbds_arrput(*line, (char)c);
    }
    *len = stbds_arrlenu(*line);
    return c != EOF || *len != 0;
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

static int GenPop_Collect(const char *path, GenPopCollector *c)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "Couldn't open '%s'\n", path);
        return 1;
    }

    int ret = 0;
    size_t line_no = 0;
    char *line = NULL;
    size_t len;
    while (GenPop_ReadLine(file, &line, &len)) {
        ++line_no;
        JsonArena arena;
        JsonValue msg;
        bool ok;
        if (!GenPop_ParseLine(line, len, &arena, &msg, &ok)) {
            continue;
        }
        char error[256];
        if (!ok) {
            JsonArena_Free(&arena);
            stbsp_snprintf(error, sizeof(error), "invalid JSON");
        } else if (GenPop_Feed(c, &arena, &msg, error, sizeof(error)) == 0) {
            continue;
        }
        fprintf(stderr, "%s:%zu: %s\n", path, line_no, error);
        ret = 1;
        break;
    }

    stbds_arrfree(line);
    fclose(file);
    return ret;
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

#define GEN_POP_USAGE "TRACE MAP_ID [NAME] [-o FILE]"

int GenMapPopulation_Main(int argc, char **argv)
{
    const char *positional[3] = {0};
    int n_positional = 0;
    const char *output = NULL;
    bool valid = true;
    for (int idx = 1; idx < argc; ++idx) {
        if ((strcmp(argv[idx], "-o") == 0 || strcmp(argv[idx], "--output") == 0) && idx + 1 < argc) {
            output = argv[++idx];
        } else if (argv[idx][0] != '-' && n_positional < 3) {
            positional[n_positional++] = argv[idx];
        } else {
            valid = false;
            break;
        }
    }
    if (!valid || n_positional < 2) {
        fprintf(stderr,
            "Usage: Mapper gen-map-population " GEN_POP_USAGE "\n"
            "\n"
            "Writes the manifest of the map MAP_ID with the population of an official\n"
            "trace recorded with `trace-packets`. When FILE exists only its population\n"
            "is replaced. NAME names the map in the manifest, for example\n"
            "`Mapper gen-map-population official-map.jsonl 148 AscalonCityPreSearing\n"
            "-o data/maps/148.json`.\n");
        return 2;
    }

    const char *path = positional[0];
    const char *name = positional[2];
    char *end;
    int64_t map_id = strtoll(positional[1], &end, 10);
    if (*positional[1] == '\0' || *end != '\0' || map_id <= 0 || map_id > MAPPER_MAX_MAP_ID) {
        fprintf(stderr, "Invalid map id '%s'\n", positional[1]);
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
    if (GenPop_Collect(path, &collector) != 0) {
        return 1;
    }

    static GmMapManifest manifest;
    if (existing != NULL) {
        manifest.config = existing->config;
        memcpy(manifest.name, existing->name, sizeof(manifest.name));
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
        fprintf(stderr, "%s: %s\n", path, error);
        return 1;
    }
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
