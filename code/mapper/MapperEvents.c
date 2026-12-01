#pragma once

// What the recorders of the mapper share: messages kept as they came, what the
// server sent back after the player did something (an outcome) and the items
// written like in `<map id>.npcs.json`.

// The team tokens of NPCs that don't fight ('nonc') and of the player's
// allies ('play').
#define MAPPER_TEAM_NONCOMBATANT 0x6E6F6E63u
#define MAPPER_TEAM_PLAYER       0x706C6179u
#define MAPPER_PROP_APPLY_MARKER 11
// What the files of the mapper say in place of the character's name.
#define MAPPER_PLAYER_NAME "{player_name}"

// What the server sends back after the player did something is what came in
// this time.
#define MAPPER_EFFECT_MS     3000
// How long the outcome of talking to an NPC waits for its answer while the
// player walks to it and how much of what came just before the answer is kept.
#define MAPPER_WALK_MS       15000
#define MAPPER_REPLY_LEAD_MS 500
// At most this many messages of one outcome are kept.
#define MAPPER_MAX_EFFECTS   60
// At most this many different outcomes of one thing are kept.
#define MAPPER_MAX_OUTCOMES  8

// A message kept as it came. `fields` is the JSON array of the values of its
// fields.
typedef struct MapperMsg {
    // From the first message of what it's part of.
    int64_t  t_ms;
    bool     from_client;
    uint16_t header;
    char    *fields;
} MapperMsg;

static char* Mapper_StrDup(const char *text, size_t len)
{
    char *copy = malloc(len + 1);
    if (copy == NULL) {
        GenPop_Fail("out of memory");
    }
    memcpy(copy, text, len);
    copy[len] = 0;
    return copy;
}

// Json_Write with floats written like the manifest writes them (the game's
// floats have 9 significant digits) and the game's encoded strings written
// like the manifest writes text: an array of the UTF-16 code units. They hold
// surrogates that don't make pairs which many JSON readers (jq for one)
// refuse. A string of printable ASCII stays a string.
static void Mapper_WriteJson(char **out, const JsonValue *value)
{
    if (value == NULL) {
        Json_Appendf(out, "null");
        return;
    }
    if (value->type == JsonType_String) {
        bool text = true;
        for (size_t idx = 0; idx < value->len && text; ++idx) {
            text = 0x20 <= value->str[idx] && value->str[idx] < 0x7F;
        }
        if (!text) {
            stbds_arrput(*out, '[');
            for (size_t idx = 0; idx < value->len; ++idx) {
                Json_Appendf(out, "%s%u", idx ? ", " : "", (unsigned)value->str[idx]);
            }
            stbds_arrput(*out, ']');
            return;
        }
    }
    switch (value->type) {
    case JsonType_Number:
        if (value->is_int) {
            Json_Appendf(out, "%" PRId64, value->i);
        } else {
            Json_Appendf(out, "%.9g", value->d);
        }
        break;
    case JsonType_Array:
        stbds_arrput(*out, '[');
        for (size_t idx = 0; idx < value->count; ++idx) {
            if (idx != 0) {
                stbds_arrput(*out, ',');
            }
            Mapper_WriteJson(out, &value->items[idx]);
        }
        stbds_arrput(*out, ']');
        break;
    case JsonType_Object:
        stbds_arrput(*out, '{');
        for (size_t idx = 0; idx < value->count; ++idx) {
            if (idx != 0) {
                stbds_arrput(*out, ',');
            }
            Json_WriteString(out, value->members[idx].key, value->members[idx].key_len);
            stbds_arrput(*out, ':');
            Mapper_WriteJson(out, &value->members[idx].value);
        }
        stbds_arrput(*out, '}');
        break;
    default:
        Json_Write(out, value);
        break;
    }
}

// The values of the fields as a JSON array in a string to free.
static char* Mapper_FieldsJson(const GenPopFields *v)
{
    char *out = NULL;
    stbds_arrput(out, '[');
    for (size_t idx = 0; idx < v->n; ++idx) {
        if (idx != 0) {
            stbds_arrput(out, ',');
        }
        Mapper_WriteJson(&out, v->v[idx]);
    }
    stbds_arrput(out, ']');
    char *result = Mapper_StrDup(out, stbds_arrlenu(out));
    stbds_arrfree(out);
    return result;
}

static void Mapper_FreeMsgs(MapperMsg **msgs)
{
    for (size_t idx = 0; idx < stbds_arrlenu(*msgs); ++idx) {
        free((*msgs)[idx].fields);
    }
    stbds_arrfree(*msgs);
}

static const char* Mapper_MsgName(bool from_client, uint16_t header)
{
    const char *name = MsgNames_Get(MsgChannel_Game, from_client, header);
    return name != NULL ? name : "unknown";
}

static void Mapper_WriteMsg(char **out, const MapperMsg *msg)
{
    Json_Appendf(out, "{\"t\": %" PRId64 ", \"name\": \"%s\", \"header\": %u, \"fields\": %s}",
        msg->t_ms, Mapper_MsgName(msg->from_client, msg->header), (unsigned)msg->header, msg->fields);
}

// `[msg, ...]` with one message per line at `indent`.
static void Mapper_WriteMsgs(char **out, const MapperMsg *msgs, const char *indent)
{
    stbds_arrput(*out, '[');
    for (size_t idx = 0; idx < stbds_arrlenu(msgs); ++idx) {
        Json_Appendf(out, "%s\n%s  ", idx ? "," : "", indent);
        Mapper_WriteMsg(out, &msgs[idx]);
    }
    if (stbds_arrlenu(msgs) != 0) {
        Json_Appendf(out, "\n%s", indent);
    }
    stbds_arrput(*out, ']');
}

static void Mapper_WriteQuests(char **out, const MapperQuest *quests)
{
    stbds_arrput(*out, '[');
    for (size_t idx = 0; idx < stbds_arrlenu(quests); ++idx) {
        Json_Appendf(out, "%s{\"quest_id\": %u, \"flags\": \"0x%X\"}", idx ? ", " : "", quests[idx].quest_id, quests[idx].flags);
    }
    stbds_arrput(*out, ']');
}

static bool Mapper_SameQuests(const MapperQuest *left, const MapperQuest *right)
{
    size_t n = stbds_arrlenu(left);
    if (n != stbds_arrlenu(right)) {
        return false;
    }
    for (size_t idx = 0; idx < n; ++idx) {
        if (left[idx].quest_id != right[idx].quest_id || left[idx].flags != right[idx].flags) {
            return false;
        }
    }
    return true;
}

static MapperQuest* Mapper_CopyQuests(const MapperQuest *quests)
{
    MapperQuest *copy = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(quests); ++idx) {
        stbds_arrput(copy, quests[idx]);
    }
    return copy;
}

// What the server sent back after the player did something. The same
// messages seen again only count once more: `signature` is the names of the
// messages that came.
typedef struct MapperOutcome {
    char        *signature;
    uint32_t     count;
    MapperMsg   *msgs;
    // The quest log when the player did it.
    MapperQuest *quests;
} MapperOutcome;

static char* Mapper_Signature(const MapperMsg *msgs)
{
    char *out = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(msgs); ++idx) {
        bool seen = false;
        for (size_t jdx = 0; jdx < idx && !seen; ++jdx) {
            seen = msgs[jdx].header == msgs[idx].header && msgs[jdx].from_client == msgs[idx].from_client;
        }
        if (!seen) {
            Json_Appendf(&out, "%s%s%u", stbds_arrlenu(out) ? "," : "", msgs[idx].from_client ? "c" : "", (unsigned)msgs[idx].header);
        }
    }
    char *result = Mapper_StrDup(out != NULL ? out : "", stbds_arrlenu(out));
    stbds_arrfree(out);
    return result;
}

// Adds an outcome. Takes over `*msgs`. Returns true when it wasn't seen before.
static bool Mapper_AddOutcome(MapperOutcome **list, MapperMsg **msgs, const MapperQuest *quests)
{
    char *signature = Mapper_Signature(*msgs);
    for (size_t idx = 0; idx < stbds_arrlenu(*list); ++idx) {
        MapperOutcome *outcome = &(*list)[idx];
        if (strcmp(outcome->signature, signature) == 0) {
            ++outcome->count;
            free(signature);
            Mapper_FreeMsgs(msgs);
            return false;
        }
    }
    if (stbds_arrlenu(*list) >= MAPPER_MAX_OUTCOMES) {
        free(signature);
        Mapper_FreeMsgs(msgs);
        return false;
    }
    MapperOutcome outcome = { signature, 1, *msgs, Mapper_CopyQuests(quests) };
    *msgs = NULL;
    stbds_arrput(*list, outcome);
    return true;
}

static void Mapper_FreeOutcomes(MapperOutcome **list)
{
    for (size_t idx = 0; idx < stbds_arrlenu(*list); ++idx) {
        free((*list)[idx].signature);
        Mapper_FreeMsgs(&(*list)[idx].msgs);
        stbds_arrfree((*list)[idx].quests);
    }
    stbds_arrfree(*list);
}

static void Mapper_WriteOutcomes(char **out, const MapperOutcome *list, const char *indent)
{
    char inner[32];
    stbsp_snprintf(inner, sizeof(inner), "%s    ", indent);
    stbds_arrput(*out, '[');
    for (size_t idx = 0; idx < stbds_arrlenu(list); ++idx) {
        const MapperOutcome *outcome = &list[idx];
        Json_Appendf(out, "%s\n%s  {\"seen\": %u, \"quests_before\": ", idx ? "," : "", indent, outcome->count);
        Mapper_WriteQuests(out, outcome->quests);
        Json_Appendf(out, ", \"messages\": ");
        Mapper_WriteMsgs(out, outcome->msgs, inner);
        stbds_arrput(*out, '}');
    }
    if (stbds_arrlenu(list) != 0) {
        Json_Appendf(out, "\n%s", indent);
    }
    stbds_arrput(*out, ']');
}

// Whether a message of the server can be what the player's action caused.
// Movement, combat and the other players are left out. `v` is its fields.
static bool Mapper_IsEffect(int64_t header, const GenPopFields *v)
{
    switch (header) {
    case 32: case 33:                                   // agents created or removed
    case 48: case 55:                                   // character info, attribute points
    case 73: case 76: case 80: case 81: case 82:        // quests
    case 83: case 84:
    case 93: case 94: case 95:                          // chat: game, server, NPC
    case 108:                                           // DUNGEON_REWARD
    case 126: case 128: case 129:                       // dialogs
    case 131: case 132: case 134:                       // windows
    case 148: case 153:                                 // unlocked maps, current map
    case 158: case 165:                                 // NPC text
    case 182: case 183:                                 // professions
    case 185: case 186: case 187: case 188: case 189:   // mission
    case 195: case 196: case 198: case 204: case 205:   // merchants and traders
    case 217: case 218: case 219:                       // skills
    case 233: case 238: case 245:                       // faction, titles
    case 247: case 249:                                 // prices
    case 256: case 258: case 260: case 261:             // cinematics
    case 266: case 267: case 268:                       // signposts
    case 270: case 273:                                 // map objects
    case 277:                                           // GADGET_UNK_277: a chest opens
    case 309: case 313: case 318: case 320: case 321:   // items and gold
    case 324: case 331: case 333: case 335: case 336:
    case 340: case 346: case 351: case 353: case 354:
    case 360:                                           // ITEM_DROP_SOURCE
    case 380: case 401: case 422:                       // travel
    case 417: case 419:                                 // mission progress
    case 448: case 449: case 451: case 452:             // henchmen and heroes
        return true;
    case 159: // AGENT_PROPERTY_UPDATE_INT: quest markers and level up
        return v->n >= 1 && (GenPop_FieldIs(v, 0, MAPPER_PROP_APPLY_MARKER) ||
            GenPop_FieldIs(v, 0, AgentProperty_RemoveMarker) || GenPop_FieldIs(v, 0, AgentProperty_LevelUp));
    }
    return false;
}

// The encoded name of an agent: its AGENT_UPDATE_NPC_NAME or the name of its
// NPC type (NPC_UPDATE_PROPERTIES). NULL when there's none.
static const JsonValue* Mapper_AgentNameValue(GenPopTrace *trace, const GenPopAgent *agent)
{
    if (agent->before.name != NULL && agent->before.name->n > 1) {
        return agent->before.name->v[1];
    }
    if (agent->create == NULL || agent->create->n <= 1) {
        return NULL;
    }
    uint32_t model_id = GenPop_U32(agent->create, 1);
    if ((model_id >> 28) != GEN_POP_NPC_BASE) {
        return NULL;
    }
    ptrdiff_t found = stbds_hmgeti(trace->templates, model_id & 0x0FFFFFFF);
    if (found < 0 || trace->templates[found].value.props == NULL || trace->templates[found].value.props->n <= 8) {
        return NULL;
    }
    return trace->templates[found].value.props->v[8];
}

// The English name of an agent (see MapperText.c) to free or NULL.
static char* Mapper_AgentName(GenPopTrace *trace, const GenPopAgent *agent)
{
    return agent != NULL ? MapperText_DecodeJson(Mapper_AgentNameValue(trace, agent)) : NULL;
}

// "Kormir (NPC 4916)" or "NPC 4916" when the name isn't known.
static void Mapper_NpcLabel(GenPopTrace *trace, const GenPopAgent *agent, uint32_t npc_id, char *result, size_t size)
{
    char *name = Mapper_AgentName(trace, agent);
    if (name != NULL && name[0] != 0) {
        stbsp_snprintf(result, (int)size, "%s (NPC %u)", name, npc_id);
    } else {
        stbsp_snprintf(result, (int)size, "NPC %u", npc_id);
    }
    free(name);
}

// The item `key` (GEN_POP_KEY) like `<map id>.npcs.json` writes it.
static void Mapper_WriteItem(char **out, GenPopTrace *trace, int64_t key, void ***allocs)
{
    ptrdiff_t found = stbds_hmgeti(trace->items, key);
    if (found < 0) {
        Json_Appendf(out, "{\"id\": %u, \"missing\": true}", GEN_POP_KEY_ID(key));
        return;
    }
    void ***saved = gen_pop.allocs;
    gen_pop.allocs = allocs;
    GmMapItem item;
    GenPop_FillItem(trace, key, &trace->items[found].value, &item);
    gen_pop.allocs = saved;
    Json_Appendf(out, "{\"file_id\": %u, \"item_type\": %u, \"dye_tint\": %u, \"dye_colors\": %u, "
        "\"materials\": %u, \"unk1\": %u, \"flags\": \"0x%08X\", \"value\": %u, \"model_id\": %u, \"quantity\": %u",
        item.file_id, (unsigned)item.item_type, (unsigned)item.dye_tint, (unsigned)item.dye_colors,
        (unsigned)item.materials, (unsigned)item.unk1, item.flags, item.value, item.model_id, item.quantity);
    if (trace->items[found].value.unnamed) {
        Json_Appendf(out, ", \"unnamed\": true");
    }
    if (item.has_profession) {
        Json_Appendf(out, ", \"profession\": %u", (unsigned)item.profession);
    }
    Json_Appendf(out, ", \"name\": ");
    GmManifest_WriteText(out, item.name, item.n_name);
    char *name = item.n_name != 0 ? MapperText_Decode(item.name, item.n_name) : NULL;
    if (name != NULL) {
        Json_Appendf(out, ", \"name_text\": ");
        MapperText_AppendJsonString(out, name);
        free(name);
    }
    if (item.n_modifiers != 0) {
        Json_Appendf(out, ", \"modifiers\": [");
        for (uint32_t idx = 0; idx < item.n_modifiers; ++idx) {
            Json_Appendf(out, "%s\"0x%08X\"", idx ? ", " : "", item.modifiers[idx]);
        }
        stbds_arrput(*out, ']');
    }
    stbds_arrput(*out, '}');
}

static void Mapper_FreeAllocs(void ***allocs)
{
    for (size_t idx = 0; idx < stbds_arrlenu(*allocs); ++idx) {
        free((*allocs)[idx]);
    }
    stbds_arrfree(*allocs);
}

// The item `key` written like Mapper_WriteItem in a string to free or NULL
// when it's unknown.
static char* Mapper_ItemJson(GenPopTrace *trace, int64_t key)
{
    if (stbds_hmgeti(trace->items, key) < 0) {
        return NULL;
    }
    char *out = NULL;
    void **allocs = NULL;
    Mapper_WriteItem(&out, trace, key, &allocs);
    Mapper_FreeAllocs(&allocs);
    char *result = Mapper_StrDup(out, stbds_arrlenu(out));
    stbds_arrfree(out);
    return result;
}

// A team that fights the player: not 'nonc' (NPCs that don't fight), not
// 'play' (the player's allies) and not 0 (gadgets).
static bool Mapper_IsHostileTeam(uint32_t team)
{
    return team != 0 && team != MAPPER_TEAM_NONCOMBATANT && team != MAPPER_TEAM_PLAYER;
}

// A counter of something seen: `a` and `b` say what.
typedef struct MapperCount {
    uint32_t a;
    uint32_t b;
    uint32_t count;
} MapperCount;

static void Mapper_Count(MapperCount **counts, uint32_t a, uint32_t b, uint32_t n)
{
    for (size_t idx = 0; idx < stbds_arrlenu(*counts); ++idx) {
        if ((*counts)[idx].a == a && (*counts)[idx].b == b) {
            (*counts)[idx].count += n;
            return;
        }
    }
    MapperCount count = { a, b, n };
    stbds_arrput(*counts, count);
}
