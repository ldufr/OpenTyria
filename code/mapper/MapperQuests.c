#pragma once

// The quests the server told the client about on a map. Saved in
// `<map id>.quests.json` and merged over every map into `quests/<quest id>.json`
// by `Mapper extract` (see MapperExtract.c).
//
// The quest log is sent again on every map so most quests show up on every
// map. What only happens where the quest is given or completed is what the
// NPC's dialog choice caused: QUEST_ADD after a choice makes that NPC the
// giver and QUEST_REMOVE after one makes it the one the quest is completed
// with. The messages that came with QUEST_REMOVE are the reward (gold, items,
// experience and skills).

typedef struct MapperQuestNpc {
    uint32_t  map_id;
    uint32_t  npc_id;
    uint32_t  model_id;
    GmPos     pos;
    // The dialog choice that did it or 0 when it came from talking.
    uint32_t  dialog_id;
    uint32_t  seen;
    // MapperOutcome of what came with it for a completion: the reward.
    MapperOutcome *outcomes;
} MapperQuestNpc;

typedef struct MapperQuestInfo {
    uint32_t        quest_id;
    // The JSON arrays of the fields of the first of each message.
    char           *add;         // QUEST_ADD
    char           *general;     // QUEST_GENERAL_INFO
    char           *name;        // QUEST_UPDATE_NAME
    char           *description; // QUEST_DESCRIPTION
    // QUEST_ADD_MARKER and QUEST_UPDATE_MARKER: every different one.
    char          **markers;
    MapperQuestNpc *givers;
    MapperQuestNpc *completions;
    uint32_t        removed;
    // The last message about it was QUEST_REMOVE. The server can send it
    // twice for one completion.
    bool            was_removed;
} MapperQuestInfo;

typedef struct MapperQuests {
    MapperQuestInfo *list;
    uint64_t         changes;
} MapperQuests;

static void MapperQuests_FreeNpcs(MapperQuestNpc **npcs)
{
    for (size_t idx = 0; idx < stbds_arrlenu(*npcs); ++idx) {
        Mapper_FreeOutcomes(&(*npcs)[idx].outcomes);
    }
    stbds_arrfree(*npcs);
}

static void MapperQuests_FreeInfo(MapperQuestInfo *info)
{
    free(info->add);
    free(info->general);
    free(info->name);
    free(info->description);
    for (size_t idx = 0; idx < stbds_arrlenu(info->markers); ++idx) {
        free(info->markers[idx]);
    }
    stbds_arrfree(info->markers);
    MapperQuests_FreeNpcs(&info->givers);
    MapperQuests_FreeNpcs(&info->completions);
}

static void MapperQuests_Free(MapperQuests *quests)
{
    for (size_t idx = 0; idx < stbds_arrlenu(quests->list); ++idx) {
        MapperQuests_FreeInfo(&quests->list[idx]);
    }
    stbds_arrfree(quests->list);
    memset(quests, 0, sizeof(*quests));
}

static MapperQuestInfo* MapperQuests_Get(MapperQuests *quests, uint32_t quest_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(quests->list); ++idx) {
        if (quests->list[idx].quest_id == quest_id) {
            return &quests->list[idx];
        }
    }
    MapperQuestInfo info = {0};
    info.quest_id = quest_id;
    stbds_arrput(quests->list, info);
    return &stbds_arrlast(quests->list);
}

// Keeps the fields in `*slot` when it's empty.
static bool MapperQuests_KeepFirst(char **slot, const GenPopFields *v)
{
    if (*slot != NULL) {
        return false;
    }
    *slot = Mapper_FieldsJson(v);
    return true;
}

static bool MapperQuests_AddMarker(MapperQuestInfo *info, const GenPopFields *v)
{
    char *fields = Mapper_FieldsJson(v);
    for (size_t idx = 0; idx < stbds_arrlenu(info->markers); ++idx) {
        if (strcmp(info->markers[idx], fields) == 0) {
            free(fields);
            return false;
        }
    }
    stbds_arrput(info->markers, fields);
    return true;
}

// A message of the server.
static void MapperQuests_Feed(MapperQuests *quests, int64_t header, const GenPopFields *v)
{
    bool changed = false;
    switch (header) {
    case 73: // QUEST_ADD
        MapperQuests_Get(quests, GenPop_U32(v, 0))->was_removed = false;
        changed = MapperQuests_KeepFirst(&MapperQuests_Get(quests, GenPop_U32(v, 0))->add, v);
        break;
    case 80: // QUEST_GENERAL_INFO
        MapperQuests_Get(quests, GenPop_U32(v, 0))->was_removed = false;
        changed = MapperQuests_KeepFirst(&MapperQuests_Get(quests, GenPop_U32(v, 0))->general, v);
        break;
    case 84: // QUEST_UPDATE_NAME
        changed = MapperQuests_KeepFirst(&MapperQuests_Get(quests, GenPop_U32(v, 0))->name, v);
        break;
    case 76: // QUEST_DESCRIPTION
        changed = MapperQuests_KeepFirst(&MapperQuests_Get(quests, GenPop_U32(v, 0))->description, v);
        break;
    case 81: // QUEST_UPDATE_MARKER
    case 83: // QUEST_ADD_MARKER
        changed = MapperQuests_AddMarker(MapperQuests_Get(quests, GenPop_U32(v, 0)), v);
        break;
    case 82: { // QUEST_REMOVE
        MapperQuestInfo *info = MapperQuests_Get(quests, GenPop_U32(v, 0));
        if (!info->was_removed) {
            info->was_removed = true;
            ++info->removed;
            changed = true;
        }
        break;
    }
    }
    if (changed) {
        ++quests->changes;
    }
}

static MapperQuestNpc* MapperQuests_Npc(MapperQuestNpc **npcs, uint32_t map_id, uint32_t npc_id, uint32_t model_id, GmPos pos, uint32_t dialog_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(*npcs); ++idx) {
        MapperQuestNpc *npc = &(*npcs)[idx];
        if (npc->map_id == map_id && npc->npc_id == npc_id && npc->dialog_id == dialog_id && GenPop_Distance(npc->pos.v2, pos.v2) < 100.0f) {
            return npc;
        }
    }
    MapperQuestNpc npc = { map_id, npc_id, model_id, pos, dialog_id, 0, NULL };
    stbds_arrput(*npcs, npc);
    return &stbds_arrlast(*npcs);
}

// The player did something with the NPC `model_id` at `pos` and the server
// sent `msgs` back. Takes over nothing.
static void MapperQuests_OnOutcome(MapperQuests *quests, uint32_t map_id, uint32_t npc_id, uint32_t model_id, GmPos pos, uint32_t dialog_id,
    const MapperMsg *msgs, const MapperQuest *log)
{
    for (size_t idx = 0; idx < stbds_arrlenu(msgs); ++idx) {
        const MapperMsg *msg = &msgs[idx];
        if (msg->from_client || (msg->header != 73 && msg->header != 82)) {
            continue;
        }
        uint32_t quest_id = (uint32_t)strtoul(msg->fields + 1, NULL, 10);
        // The server can send the same QUEST_ADD or QUEST_REMOVE twice in one
        // outcome. It's one quest given or completed.
        bool again = false;
        for (size_t jdx = 0; jdx < idx && !again; ++jdx) {
            again = !msgs[jdx].from_client && msgs[jdx].header == msg->header &&
                (uint32_t)strtoul(msgs[jdx].fields + 1, NULL, 10) == quest_id;
        }
        if (again) {
            continue;
        }
        MapperQuestInfo *info = MapperQuests_Get(quests, quest_id);
        if (msg->header == 73) {
            ++MapperQuests_Npc(&info->givers, map_id, npc_id, model_id, pos, dialog_id)->seen;
        } else {
            MapperQuestNpc *npc = MapperQuests_Npc(&info->completions, map_id, npc_id, model_id, pos, dialog_id);
            ++npc->seen;
            MapperMsg *copy = NULL;
            for (size_t jdx = 0; jdx < stbds_arrlenu(msgs); ++jdx) {
                MapperMsg m = msgs[jdx];
                m.fields = Mapper_StrDup(m.fields, strlen(m.fields));
                stbds_arrput(copy, m);
            }
            Mapper_AddOutcome(&npc->outcomes, &copy, log);
        }
        ++quests->changes;
    }
}

static void MapperQuests_WriteFields(char **out, const char *key, const char *fields)
{
    if (fields != NULL) {
        Json_Appendf(out, ",\n      \"%s\": %s", key, fields);
    }
}

static void MapperQuests_WriteNpcs(char **out, const char *key, const MapperQuestNpc *npcs)
{
    Json_Appendf(out, ",\n      \"%s\": [", key);
    for (size_t idx = 0; idx < stbds_arrlenu(npcs); ++idx) {
        const MapperQuestNpc *npc = &npcs[idx];
        Json_Appendf(out, "%s\n        {\"map_id\": %u, \"npc_id\": %u, \"model_id\": \"0x%08X\", \"position\": ",
            idx ? "," : "", npc->map_id, npc->npc_id, npc->model_id);
        GmManifest_WritePos(out, npc->pos);
        Json_Appendf(out, ", \"dialog_id\": \"0x%08X\", \"seen\": %u", npc->dialog_id, npc->seen);
        if (stbds_arrlenu(npc->outcomes) != 0) {
            Json_Appendf(out, ",\n          \"reward\": ");
            Mapper_WriteOutcomes(out, npc->outcomes, "          ");
        }
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s]", stbds_arrlenu(npcs) ? "\n      " : "");
}

// The English name of the quest (QUEST_GENERAL_INFO or QUEST_ADD) to free or
// NULL.
static char* MapperQuests_Name(const MapperQuestInfo *info)
{
    char *name = MapperText_FieldInFields(info->general, 3);
    return name != NULL ? name : MapperText_FieldInFields(info->add, 6);
}

// One quest like `quests/<quest id>.json` holds it.
static void MapperQuests_WriteInfo(char **out, const MapperQuestInfo *info)
{
    Json_Appendf(out, "{\"quest_id\": %u", info->quest_id);
    MapperText_AppendOwned(out, " ", "name_text", MapperQuests_Name(info));
    MapperText_AppendOwned(out, " ", "giver_text", MapperText_FieldInFields(info->general != NULL ? info->general : info->add,
        info->general != NULL ? 4 : 7));
    MapperText_AppendOwned(out, "\n      ", "objectives_text", MapperText_FieldInFields(info->name, 1));
    MapperText_AppendOwned(out, "\n      ", "description_text", MapperText_FieldInFields(info->description, 1));
    MapperQuests_WriteFields(out, "quest_add", info->add);
    MapperQuests_WriteFields(out, "general_info", info->general);
    MapperQuests_WriteFields(out, "name", info->name);
    MapperQuests_WriteFields(out, "description", info->description);
    Json_Appendf(out, ",\n      \"markers\": [");
    for (size_t idx = 0; idx < stbds_arrlenu(info->markers); ++idx) {
        Json_Appendf(out, "%s%s", idx ? ", " : "", info->markers[idx]);
    }
    Json_Appendf(out, "], \"removed\": %u", info->removed);
    MapperQuests_WriteNpcs(out, "givers", info->givers);
    MapperQuests_WriteNpcs(out, "completions", info->completions);
    stbds_arrput(*out, '}');
}

// `<map id>.quests.json`.
static void MapperQuests_Write(char **out, const MapperQuests *quests, uint32_t map_id)
{
    Json_Appendf(out, "{\n  \"format\": 1,\n  \"map_id\": %u,\n  \"quests\": [", (unsigned)map_id);
    for (size_t idx = 0; idx < stbds_arrlenu(quests->list); ++idx) {
        Json_Appendf(out, "%s\n    ", idx ? "," : "");
        MapperQuests_WriteInfo(out, &quests->list[idx]);
    }
    Json_Appendf(out, "%s]\n}\n", stbds_arrlenu(quests->list) ? "\n  " : "");
}
