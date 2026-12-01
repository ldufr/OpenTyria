#pragma once

// What isn't about one map: `Mapper extract` reads every map of the archive and
// writes into the folder it's given (the mapper folder by default):
//
//   quests/<quest id>.json  A quest: its messages, markers, the NPCs that give
//                           it and those it's completed with and the reward.
//   mobs/<npc id>.json      An NPC type: its NPC_UPDATE_PROPERTIES, the maps
//                           it's on, its teams, skills, combat, properties,
//                           deaths, drops and aggro distances.
//   items/<model id>.json   An item (by model id or `f<file id>` for an item
//                           without one) with every definition seen and where
//                           it came from: drops, chests, merchants, quotes and
//                           the ground.
//   names.json              The English names of every NPC type, item, and
//                           quest above with their ids (see MapperText.c).
//
// The mapper runs it when the tracer stops (detached or Gw.exe closed) and when
// it closes. `Mapper replay` runs it when it's done. Run it
// with `--out data` to write into the repository's data folders (names.json
// goes to data/names.json).
//
// `Mapper index` puts every line of the archive in an SQLite database to look
// for patterns with SQL (see docs/maps.md).

#define MAPPER_MAX_AGGRO 200

typedef struct ExtractMob {
    uint32_t     npc_id;
    // The name of the NPC type and the other names its agents got
    // (AGENT_UPDATE_NPC_NAME).
    char        *name;
    char       **agent_names;
    char        *template_fields;
    char        *model_files;
    // a: map id, count: agents
    MapperCount *maps;
    // a: team token
    MapperCount *teams;
    MapperMob    stats;
    float       *aggro;
    uint32_t     spawned;
} ExtractMob;

typedef struct ExtractSource {
    char     kind[16];
    uint32_t map_id;
    // The NPC or the gadget's model or 0.
    uint32_t id;
    bool     has_price;
    uint32_t price;
    uint32_t count;
} ExtractSource;

typedef struct ExtractItemDef {
    char          *item;
    ExtractSource *sources;
} ExtractItemDef;

typedef struct ExtractItem {
    char            key[32];
    ExtractItemDef *defs;
} ExtractItem;

typedef struct Extract {
    MapperQuestInfo *quests;
    ExtractMob      *mobs;
    ExtractItem     *items;
} Extract;

static ExtractMob* Extract_Mob(Extract *ex, uint32_t npc_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(ex->mobs); ++idx) {
        if (ex->mobs[idx].npc_id == npc_id) {
            return &ex->mobs[idx];
        }
    }
    ExtractMob mob = {0};
    mob.npc_id = npc_id;
    stbds_arrput(ex->mobs, mob);
    return &stbds_arrlast(ex->mobs);
}

// The key of the item `item` (written like Mapper_WriteItem) into `key`.
static bool Extract_ItemKey(const char *item, char *key, size_t size)
{
    JsonArena arena = {0};
    JsonValue value;
    bool ok = Json_Parse(item, strlen(item), &arena, &value);
    if (ok) {
        const JsonValue *model = Json_Get(&value, "model_id"), *file = Json_Get(&value, "file_id");
        int64_t model_id = GenPop_IsNumber(model) ? (model->is_int ? model->i : (int64_t)model->d) : 0;
        int64_t file_id = GenPop_IsNumber(file) ? (file->is_int ? file->i : (int64_t)file->d) : 0;
        if (model_id != 0) {
            stbsp_snprintf(key, (int)size, "%" PRId64, model_id);
        } else if (file_id != 0) {
            stbsp_snprintf(key, (int)size, "f%" PRId64, file_id);
        } else {
            ok = false;
        }
    }
    JsonArena_Free(&arena);
    return ok;
}

// Where the item `item` came from. Doesn't take `item`.
static void Extract_AddItem(Extract *ex, const char *item, const char *kind, uint32_t map_id, uint32_t id,
    bool has_price, uint32_t price, uint32_t count)
{
    char key[32];
    if (item == NULL || !Extract_ItemKey(item, key, sizeof(key))) {
        return;
    }
    ExtractItem *entry = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(ex->items) && entry == NULL; ++idx) {
        if (strcmp(ex->items[idx].key, key) == 0) {
            entry = &ex->items[idx];
        }
    }
    if (entry == NULL) {
        ExtractItem added = {0};
        stbsp_snprintf(added.key, sizeof(added.key), "%s", key);
        stbds_arrput(ex->items, added);
        entry = &stbds_arrlast(ex->items);
    }
    ExtractItemDef *def = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(entry->defs) && def == NULL; ++idx) {
        if (strcmp(entry->defs[idx].item, item) == 0) {
            def = &entry->defs[idx];
        }
    }
    if (def == NULL) {
        ExtractItemDef added = { Mapper_StrDup(item, strlen(item)), NULL };
        stbds_arrput(entry->defs, added);
        def = &stbds_arrlast(entry->defs);
    }
    for (size_t idx = 0; idx < stbds_arrlenu(def->sources); ++idx) {
        ExtractSource *source = &def->sources[idx];
        if (strcmp(source->kind, kind) == 0 && source->map_id == map_id && source->id == id &&
            source->has_price == has_price && source->price == price) {
            source->count += count;
            return;
        }
    }
    ExtractSource source = {0};
    stbsp_snprintf(source.kind, sizeof(source.kind), "%s", kind);
    source.map_id = map_id;
    source.id = id;
    source.has_price = has_price;
    source.price = price;
    source.count = count;
    stbds_arrput(def->sources, source);
}

// Moves the quests of a map into `ex`.
static void Extract_TakeQuests(Extract *ex, MapperQuests *quests)
{
    for (size_t idx = 0; idx < stbds_arrlenu(quests->list); ++idx) {
        MapperQuestInfo *src = &quests->list[idx];
        MapperQuestInfo *dst = NULL;
        for (size_t jdx = 0; jdx < stbds_arrlenu(ex->quests) && dst == NULL; ++jdx) {
            if (ex->quests[jdx].quest_id == src->quest_id) {
                dst = &ex->quests[jdx];
            }
        }
        if (dst == NULL) {
            MapperQuestInfo added = {0};
            added.quest_id = src->quest_id;
            stbds_arrput(ex->quests, added);
            dst = &stbds_arrlast(ex->quests);
        }
        char **fields[] = { &src->add, &src->general, &src->name, &src->description };
        char **into[] = { &dst->add, &dst->general, &dst->name, &dst->description };
        for (size_t f = 0; f < ARRAY_SIZE(fields); ++f) {
            if (*into[f] == NULL) {
                *into[f] = *fields[f];
                *fields[f] = NULL;
            }
        }
        for (size_t jdx = 0; jdx < stbds_arrlenu(src->markers); ++jdx) {
            if (!MapperWorld_AddUniqueText(&dst->markers, src->markers[jdx])) {
                // Freed by MapperWorld_AddUniqueText.
            }
        }
        stbds_arrfree(src->markers);
        for (size_t jdx = 0; jdx < stbds_arrlenu(src->givers); ++jdx) {
            stbds_arrput(dst->givers, src->givers[jdx]);
        }
        stbds_arrfree(src->givers);
        for (size_t jdx = 0; jdx < stbds_arrlenu(src->completions); ++jdx) {
            stbds_arrput(dst->completions, src->completions[jdx]);
        }
        stbds_arrfree(src->completions);
        dst->removed += src->removed;
    }
}

static void Extract_MergeCounts(MapperCount **into, const MapperCount *from)
{
    for (size_t idx = 0; idx < stbds_arrlenu(from); ++idx) {
        Mapper_Count(into, from[idx].a, from[idx].b, from[idx].count);
    }
}

// The mobs of a map. Takes the drops of `map->mobs`.
static void Extract_TakeMobs(Extract *ex, MapperMap *map)
{
    GenPopCollector *pop = &map->pop;
    for (size_t idx = 0; idx < stbds_hmlenu(pop->trace.agents); ++idx) {
        GenPopAgent *agent = &pop->trace.agents[idx].value;
        uint32_t model_id = GenPop_U32(agent->create, 1);
        if ((model_id >> 28) != GEN_POP_NPC_BASE || agent->party) {
            continue;
        }
        uint32_t npc_id = model_id & 0x0FFFFFFF;
        ExtractMob *mob = Extract_Mob(ex, npc_id);
        Mapper_Count(&mob->maps, map->map_id, 0, 1);
        Mapper_Count(&mob->teams, GenPop_U32(agent->create, 11), 0, 1);
        mob->spawned += agent->spawned ? 1 : 0;
        if (agent->before.name != NULL) {
            char *name = Mapper_AgentName(&pop->trace, agent);
            bool known = name == NULL || stbds_arrlenu(mob->agent_names) >= 16;
            for (size_t jdx = 0; !known && jdx < stbds_arrlenu(mob->agent_names); ++jdx) {
                known = strcmp(mob->agent_names[jdx], name) == 0;
            }
            if (known) {
                free(name);
            } else {
                stbds_arrput(mob->agent_names, name);
            }
        }
        if (mob->template_fields == NULL) {
            ptrdiff_t tmpl = stbds_hmgeti(pop->trace.templates, npc_id);
            if (tmpl >= 0) {
                const GenPopFields *props = pop->trace.templates[tmpl].value.props;
                if (mob->name == NULL && props != NULL && props->n > 8) {
                    mob->name = MapperText_DecodeJson(props->v[8]);
                }
                mob->template_fields = Mapper_FieldsJson(pop->trace.templates[tmpl].value.props);
                if (pop->trace.templates[tmpl].value.models != NULL) {
                    char *out = NULL;
                    Mapper_WriteJson(&out, pop->trace.templates[tmpl].value.models);
                    mob->model_files = Mapper_StrDup(out, stbds_arrlenu(out));
                    stbds_arrfree(out);
                }
            }
        }
        ptrdiff_t found = stbds_hmgeti(map->mobs.mobs, pop->trace.agents[idx].key);
        if (found < 0) {
            continue;
        }
        MapperMob *src = &map->mobs.mobs[found].value;
        Extract_MergeCounts(&mob->stats.skills, src->skills);
        Extract_MergeCounts(&mob->stats.combat, src->combat);
        for (size_t jdx = 0; jdx < stbds_arrlenu(src->props); ++jdx) {
            const MapperPropRange *range = &src->props[jdx];
            bool merged = false;
            for (size_t kdx = 0; kdx < stbds_arrlenu(mob->stats.props) && !merged; ++kdx) {
                MapperPropRange *into = &mob->stats.props[kdx];
                if (into->header == range->header && into->prop == range->prop) {
                    into->min = fmin(into->min, range->min);
                    into->max = fmax(into->max, range->max);
                    into->count += range->count;
                    merged = true;
                }
            }
            if (!merged) {
                stbds_arrput(mob->stats.props, *range);
            }
        }
        mob->stats.deaths += src->deaths;
        mob->stats.missing_drops += src->missing_drops;
        for (size_t jdx = 0; jdx < stbds_arrlenu(src->drops); ++jdx) {
            MapperDrop *drop = &src->drops[jdx];
            Extract_AddItem(ex, drop->item, "drop", map->map_id, npc_id, false, 0, drop->count);
            MapperDrop *added;
            uint32_t count = drop->count, reserved = drop->reserved;
            MapperMobs_AddDrop(&mob->stats, drop->item, &added);
            drop->item = NULL;
            // AddDrop counted it once.
            added->count += count - 1;
            added->reserved += reserved;
        }
        stbds_arrsetlen(src->drops, 0);
        for (size_t jdx = 0; jdx < stbds_arrlenu(src->visits); ++jdx) {
            if (src->visits[jdx].engaged && src->visits[jdx].aggro_distance >= 0 && stbds_arrlenu(mob->aggro) < MAPPER_MAX_AGGRO) {
                stbds_arrput(mob->aggro, src->visits[jdx].aggro_distance);
            }
        }
    }
}

// The items of a map: merchants, quotes, chests and the ground.
static void Extract_TakeItems(Extract *ex, MapperMap *map)
{
    GenPopCollector *pop = &map->pop;
    for (size_t idx = 0; idx < stbds_hmlenu(map->npcs); ++idx) {
        const MapperNpc *npc = &map->npcs[idx].value;
        uint32_t npc_id = Mapper_NpcId(map, map->npcs[idx].key);
        if (npc->has_stock) {
            for (size_t jdx = 0; jdx < stbds_arrlenu(npc->stock.items); ++jdx) {
                char *item = Mapper_ItemJson(&pop->trace, npc->stock.items[jdx]);
                bool has_price = jdx < stbds_arrlenu(npc->stock.prices);
                Extract_AddItem(ex, item, npc->stock.trader ? "trader" : "merchant", map->map_id, npc_id,
                    has_price, has_price ? npc->stock.prices[jdx] : 0, 1);
                free(item);
            }
        }
        for (size_t jdx = 0; jdx < stbds_arrlenu(npc->quotes); ++jdx) {
            Extract_AddItem(ex, npc->quotes[jdx].item, "quote", map->map_id, npc_id, true, npc->quotes[jdx].price, npc->quotes[jdx].seen);
        }
    }
    for (size_t idx = 0; idx < stbds_arrlenu(map->world.chests); ++idx) {
        const MapperChestDrops *chest = &map->world.chests[idx];
        GenPopAgent *agent = GenPop_FindAgent(pop, chest->key);
        uint32_t model_id = agent != NULL ? GenPop_U32(agent->create, 1) : 0;
        for (size_t jdx = 0; jdx < stbds_arrlenu(chest->drops); ++jdx) {
            Extract_AddItem(ex, chest->drops[jdx].item, "chest", map->map_id, model_id, false, 0, chest->drops[jdx].count);
        }
    }
    for (size_t idx = 0; idx < stbds_arrlenu(map->world.ground); ++idx) {
        Extract_AddItem(ex, map->world.ground[idx].item, "ground", map->map_id, 0, false, 0, 1);
    }
}

static int Extract_WriteFile(const char *dir, const char *name, char **out, int *errors)
{
    char path[1200];
    stbsp_snprintf(path, sizeof(path), "%s%s%s.json", dir, MAPPER_SEP, name);
    int err = Mapper_WriteFile(path, *out, stbds_arrlenu(*out));
    if (err != 0) {
        fprintf(stderr, "Couldn't write '%s'\n", path);
        ++*errors;
    }
    stbds_arrsetlen(*out, 0);
    return err;
}

static int Extract_CreateDir(const char *out_dir, const char *name, char *result, size_t size)
{
    stbsp_snprintf(result, (int)size, "%s%s%s", out_dir, MAPPER_SEP, name);
    return sys_create_dir(result);
}

// The name of the first definition of `item` that has one.
static char* Extract_ItemName(const ExtractItem *item)
{
    char *result = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(item->defs) && result == NULL; ++idx) {
        JsonArena arena = {0};
        JsonValue value;
        if (Json_Parse(item->defs[idx].item, strlen(item->defs[idx].item), &arena, &value)) {
            const JsonValue *name = Json_Get(&value, "name_text");
            if (name != NULL && name->type == JsonType_String) {
                // Back to UTF-8 from the UTF-16 the reader keeps.
                result = MapperText_ToUtf8(name->str, name->len);
            } else {
                result = MapperText_DecodeJson(Json_Get(&value, "name"));
            }
        }
        JsonArena_Free(&arena);
    }
    return result;
}

static int Extract_CompareMobs(const void *left, const void *right)
{
    uint32_t a = (*(const ExtractMob *const *)left)->npc_id, b = (*(const ExtractMob *const *)right)->npc_id;
    return a < b ? -1 : a > b;
}

static int Extract_CompareItems(const void *left, const void *right)
{
    const char *a = (*(const ExtractItem *const *)left)->key, *b = (*(const ExtractItem *const *)right)->key;
    // Model ids by number and the `f<file id>` keys after them.
    bool fa = a[0] == 'f', fb = b[0] == 'f';
    if (fa != fb) {
        return fa ? 1 : -1;
    }
    unsigned long na = strtoul(a + fa, NULL, 10), nb = strtoul(b + fb, NULL, 10);
    return na < nb ? -1 : na > nb;
}

static int Extract_CompareQuests(const void *left, const void *right)
{
    uint32_t a = (*(const MapperQuestInfo *const *)left)->quest_id, b = (*(const MapperQuestInfo *const *)right)->quest_id;
    return a < b ? -1 : a > b;
}

// `names.json`: one line per NPC type, item, and quest with its id and its
// English name so the ids of a trace can be looked up.
static void Extract_WriteNames(Extract *ex, const char *out_dir, char **out, int *errors)
{
    stbds_arrsetlen(*out, 0);
    Json_Appendf(out, "{\n  \"format\": 1,\n  \"language\": \"English\",\n  \"npcs\": [");
    ExtractMob **mobs = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(ex->mobs); ++idx) {
        stbds_arrput(mobs, &ex->mobs[idx]);
    }
    if (stbds_arrlenu(mobs) > 1) {
        qsort(mobs, stbds_arrlenu(mobs), sizeof(*mobs), Extract_CompareMobs);
    }
    for (size_t idx = 0; idx < stbds_arrlenu(mobs); ++idx) {
        const ExtractMob *mob = mobs[idx];
        Json_Appendf(out, "%s\n    {\"npc_id\": %u, \"name\": ", idx ? "," : "", mob->npc_id);
        if (mob->name != NULL) {
            MapperText_AppendJsonString(out, mob->name);
        } else {
            Json_Appendf(out, "null");
        }
        if (stbds_arrlenu(mob->agent_names) != 0) {
            Json_Appendf(out, ", \"agent_names\": [");
            for (size_t jdx = 0; jdx < stbds_arrlenu(mob->agent_names); ++jdx) {
                Json_Appendf(out, "%s", jdx ? ", " : "");
                MapperText_AppendJsonString(out, mob->agent_names[jdx]);
            }
            stbds_arrput(*out, ']');
        }
        Json_Appendf(out, ", \"maps\": [");
        for (size_t jdx = 0; jdx < stbds_arrlenu(mob->maps); ++jdx) {
            Json_Appendf(out, "%s%u", jdx ? ", " : "", mob->maps[jdx].a);
        }
        Json_Appendf(out, "]}");
    }
    stbds_arrfree(mobs);

    Json_Appendf(out, "%s],\n  \"items\": [", stbds_arrlenu(ex->mobs) ? "\n  " : "");
    ExtractItem **items = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(ex->items); ++idx) {
        stbds_arrput(items, &ex->items[idx]);
    }
    if (stbds_arrlenu(items) > 1) {
        qsort(items, stbds_arrlenu(items), sizeof(*items), Extract_CompareItems);
    }
    for (size_t idx = 0; idx < stbds_arrlenu(items); ++idx) {
        char *name = Extract_ItemName(items[idx]);
        Json_Appendf(out, "%s\n    {\"key\": \"%s\", \"name\": ", idx ? "," : "", items[idx]->key);
        if (name != NULL) {
            MapperText_AppendJsonString(out, name);
        } else {
            Json_Appendf(out, "null");
        }
        stbds_arrput(*out, '}');
        free(name);
    }
    stbds_arrfree(items);

    Json_Appendf(out, "%s],\n  \"quests\": [", stbds_arrlenu(ex->items) ? "\n  " : "");
    MapperQuestInfo **quests = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(ex->quests); ++idx) {
        stbds_arrput(quests, &ex->quests[idx]);
    }
    if (stbds_arrlenu(quests) > 1) {
        qsort(quests, stbds_arrlenu(quests), sizeof(*quests), Extract_CompareQuests);
    }
    for (size_t idx = 0; idx < stbds_arrlenu(quests); ++idx) {
        char *name = MapperQuests_Name(quests[idx]);
        Json_Appendf(out, "%s\n    {\"quest_id\": %u, \"name\": ", idx ? "," : "", quests[idx]->quest_id);
        if (name != NULL) {
            MapperText_AppendJsonString(out, name);
        } else {
            Json_Appendf(out, "null");
        }
        stbds_arrput(*out, '}');
        free(name);
    }
    stbds_arrfree(quests);
    Json_Appendf(out, "%s]\n}\n", stbds_arrlenu(ex->quests) ? "\n  " : "");
    Extract_WriteFile(out_dir, "names", out, errors);
}

static void Extract_Write(Extract *ex, const char *out_dir, int *errors)
{
    char dir[1100];
    char *out = NULL;
    char name[32];
    if (Extract_CreateDir(out_dir, "quests", dir, sizeof(dir)) == 0) {
        for (size_t idx = 0; idx < stbds_arrlenu(ex->quests); ++idx) {
            Json_Appendf(&out, "{\n  \"format\": 1,\n  \"quest\": ");
            MapperQuests_WriteInfo(&out, &ex->quests[idx]);
            Json_Appendf(&out, "\n}\n");
            stbsp_snprintf(name, sizeof(name), "%u", ex->quests[idx].quest_id);
            Extract_WriteFile(dir, name, &out, errors);
        }
    } else {
        ++*errors;
    }
    if (Extract_CreateDir(out_dir, "mobs", dir, sizeof(dir)) == 0) {
        for (size_t idx = 0; idx < stbds_arrlenu(ex->mobs); ++idx) {
            const ExtractMob *mob = &ex->mobs[idx];
            Json_Appendf(&out, "{\n  \"format\": 1,\n  \"npc_id\": %u", mob->npc_id);
            if (mob->name != NULL) {
                Json_Appendf(&out, ",\n  \"name_text\": ");
                MapperText_AppendJsonString(&out, mob->name);
            }
            if (stbds_arrlenu(mob->agent_names) != 0) {
                Json_Appendf(&out, ",\n  \"agent_names\": [");
                for (size_t jdx = 0; jdx < stbds_arrlenu(mob->agent_names); ++jdx) {
                    Json_Appendf(&out, "%s", jdx ? ", " : "");
                    MapperText_AppendJsonString(&out, mob->agent_names[jdx]);
                }
                stbds_arrput(out, ']');
            }
            Json_Appendf(&out, ",\n  \"npc_update_properties\": %s,\n  \"model_files\": %s,\n  \"maps\": [",
                mob->template_fields != NULL ? mob->template_fields : "null",
                mob->model_files != NULL ? mob->model_files : "null");
            for (size_t jdx = 0; jdx < stbds_arrlenu(mob->maps); ++jdx) {
                Json_Appendf(&out, "%s{\"map_id\": %u, \"agents\": %u}", jdx ? ", " : "", mob->maps[jdx].a, mob->maps[jdx].count);
            }
            Json_Appendf(&out, "],\n  \"teams\": [");
            for (size_t jdx = 0; jdx < stbds_arrlenu(mob->teams); ++jdx) {
                Json_Appendf(&out, "%s", jdx ? ", " : "");
                MapperMobs_WriteTeam(&out, mob->teams[jdx].a);
            }
            Json_Appendf(&out, "],\n  \"spawned_during_play\": %u,\n  \"aggro_distances\": [", mob->spawned);
            for (size_t jdx = 0; jdx < stbds_arrlenu(mob->aggro); ++jdx) {
                Json_Appendf(&out, "%s%.0f", jdx ? ", " : "", (double)mob->aggro[jdx]);
            }
            stbds_arrput(out, ']');
            MapperMobs_WriteStats(&out, &mob->stats, "  ");
            Json_Appendf(&out, "\n}\n");
            stbsp_snprintf(name, sizeof(name), "%u", mob->npc_id);
            Extract_WriteFile(dir, name, &out, errors);
        }
    } else {
        ++*errors;
    }
    if (Extract_CreateDir(out_dir, "items", dir, sizeof(dir)) == 0) {
        for (size_t idx = 0; idx < stbds_arrlenu(ex->items); ++idx) {
            const ExtractItem *item = &ex->items[idx];
            Json_Appendf(&out, "{\n  \"format\": 1,\n  \"key\": \"%s\"", item->key);
            char *name = Extract_ItemName(item);
            if (name != NULL) {
                Json_Appendf(&out, ",\n  \"name_text\": ");
                MapperText_AppendJsonString(&out, name);
                free(name);
            }
            Json_Appendf(&out, ",\n  \"definitions\": [");
            for (size_t jdx = 0; jdx < stbds_arrlenu(item->defs); ++jdx) {
                const ExtractItemDef *def = &item->defs[jdx];
                Json_Appendf(&out, "%s\n    {\"item\": %s,\n      \"sources\": [", jdx ? "," : "", def->item);
                for (size_t kdx = 0; kdx < stbds_arrlenu(def->sources); ++kdx) {
                    const ExtractSource *source = &def->sources[kdx];
                    Json_Appendf(&out, "%s\n        {\"kind\": \"%s\", \"map_id\": %u", kdx ? "," : "", source->kind, source->map_id);
                    if (strcmp(source->kind, "chest") == 0) {
                        Json_Appendf(&out, ", \"gadget_model_id\": \"0x%08X\"", source->id);
                    } else if (source->id != 0) {
                        Json_Appendf(&out, ", \"npc_id\": %u", source->id);
                    }
                    if (source->has_price) {
                        Json_Appendf(&out, ", \"price\": %u", source->price);
                    }
                    Json_Appendf(&out, ", \"count\": %u}", source->count);
                }
                Json_Appendf(&out, "\n      ]}");
            }
            Json_Appendf(&out, "\n  ]\n}\n");
            Extract_WriteFile(dir, item->key, &out, errors);
        }
    } else {
        ++*errors;
    }
    Extract_WriteNames(ex, out_dir, &out, errors);
    stbds_arrfree(out);
}

static void Extract_Free(Extract *ex)
{
    for (size_t idx = 0; idx < stbds_arrlenu(ex->quests); ++idx) {
        MapperQuests_FreeInfo(&ex->quests[idx]);
    }
    stbds_arrfree(ex->quests);
    for (size_t idx = 0; idx < stbds_arrlenu(ex->mobs); ++idx) {
        ExtractMob *mob = &ex->mobs[idx];
        free(mob->name);
        for (size_t jdx = 0; jdx < stbds_arrlenu(mob->agent_names); ++jdx) {
            free(mob->agent_names[jdx]);
        }
        stbds_arrfree(mob->agent_names);
        free(mob->template_fields);
        free(mob->model_files);
        stbds_arrfree(mob->maps);
        stbds_arrfree(mob->teams);
        MapperMobs_FreeMob(&mob->stats);
        stbds_arrfree(mob->aggro);
    }
    stbds_arrfree(ex->mobs);
    for (size_t idx = 0; idx < stbds_arrlenu(ex->items); ++idx) {
        for (size_t jdx = 0; jdx < stbds_arrlenu(ex->items[idx].defs); ++jdx) {
            free(ex->items[idx].defs[jdx].item);
            stbds_arrfree(ex->items[idx].defs[jdx].sources);
        }
        stbds_arrfree(ex->items[idx].defs);
    }
    stbds_arrfree(ex->items);
}

// Writes quests/, mobs/ and items/ into `out_dir` from every map of the
// archive in `from_dir`. Returns the number of files that couldn't be written.
static int Mapper_Extract(const char *from_dir, const char *out_dir, bool verbose)
{
    // Every file of the archive is read, the one this session writes too.
    bool truncate = g_MapperSessionTruncate;
    g_MapperSessionTruncate = false;
    Extract ex = {0};
    uint32_t *ids = MapperArchive_ListMaps(from_dir);
    for (size_t idx = 0; idx < stbds_arrlenu(ids); ++idx) {
        MapperMap *map = Mapper_LoadMap(ids[idx], from_dir, true);
        if (map == NULL) {
            continue;
        }
        jmp_buf jump;
        jmp_buf *saved = gen_pop.jump;
        gen_pop.jump = &jump;
        if (setjmp(jump) == 0) {
            Extract_TakeMobs(&ex, map);
            Extract_TakeItems(&ex, map);
            Extract_TakeQuests(&ex, &map->quests);
        } else if (verbose) {
            fprintf(stderr, "Map %u: %s\n", (unsigned)ids[idx], gen_pop.error);
        }
        gen_pop.jump = saved;
        Mapper_FreeMap(map);
    }
    g_MapperSessionTruncate = truncate;
    int errors = 0;
    Extract_Write(&ex, out_dir, &errors);
    if (verbose) {
        printf("%zu quests, %zu NPC types and %zu items in '%s'.\n", stbds_arrlenu(ex.quests), stbds_arrlenu(ex.mobs),
            stbds_arrlenu(ex.items), out_dir);
    }
    Extract_Free(&ex);
    stbds_arrfree(ids);
    return errors;
}

static int Mapper_ExtractMain(int argc, char **argv)
{
    char from[1024], out[1024];
    stbsp_snprintf(from, sizeof(from), "%s%smapper", Db_AppDataFolder(), MAPPER_SEP);
    stbsp_snprintf(out, sizeof(out), "%s", from);
    for (int idx = 1; idx < argc; ++idx) {
        if ((strcmp(argv[idx], "--out") == 0 || strcmp(argv[idx], "-o") == 0) && idx + 1 < argc) {
            stbsp_snprintf(out, sizeof(out), "%s", argv[++idx]);
        } else if (strcmp(argv[idx], "--from") == 0 && idx + 1 < argc) {
            stbsp_snprintf(from, sizeof(from), "%s", argv[++idx]);
        } else {
            fprintf(stderr, "Usage: Mapper extract [--from DIR] [--out DIR]\n");
            return 2;
        }
    }
    if (sys_create_dir(out) != 0) {
        fprintf(stderr, "Couldn't create '%s'\n", out);
        return 1;
    }
    return Mapper_Extract(from, out, true) == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// `Mapper index`

typedef struct IndexState {
    sqlite3_stmt *insert;
    uint32_t      map_id;
    const char   *file;
    int64_t       seq;
    int64_t       rows;
    int           err;
} IndexState;

static void Index_Text(sqlite3_stmt *stmt, int col, const JsonValue *value)
{
    if (value == NULL || value->type != JsonType_String) {
        sqlite3_bind_null(stmt, col);
        return;
    }
    char *text = malloc(value->len + 1);
    if (text == NULL) {
        sqlite3_bind_null(stmt, col);
        return;
    }
    for (size_t idx = 0; idx < value->len; ++idx) {
        text[idx] = value->str[idx] < 0x80 ? (char)value->str[idx] : '?';
    }
    text[value->len] = 0;
    sqlite3_bind_text(stmt, col, text, (int)value->len, free);
}

static void Index_Line(const char *line, size_t len, void *param)
{
    IndexState *state = param;
    JsonArena arena = {0};
    JsonValue msg;
    if (len == 0 || !Json_Parse(line, len, &arena, &msg)) {
        JsonArena_Free(&arena);
        return;
    }
    sqlite3_stmt *stmt = state->insert;
    sqlite3_reset(stmt);
    sqlite3_bind_int(stmt, 1, (int)state->map_id);
    sqlite3_bind_text(stmt, 2, state->file, -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 3, state->seq++);
    Index_Text(stmt, 4, Json_Get(&msg, "time"));
    Index_Text(stmt, 5, Json_Get(&msg, "hook"));
    Index_Text(stmt, 6, Json_Get(&msg, "channel"));
    const JsonValue *header = Json_Get(&msg, "header");
    if (GenPop_IsNumber(header)) {
        sqlite3_bind_int64(stmt, 7, header->is_int ? header->i : (int64_t)header->d);
    } else {
        sqlite3_bind_null(stmt, 7);
    }
    Index_Text(stmt, 8, Json_Get(&msg, "name"));
    // The first agent of the fields.
    sqlite3_bind_null(stmt, 9);
    const JsonValue *fields = Json_Get(&msg, "fields");
    for (size_t idx = 0; fields != NULL && fields->type == JsonType_Array && idx < fields->count; ++idx) {
        if (Json_StrEq(Json_Get(&fields->items[idx], "t"), "agent")) {
            const JsonValue *v = Json_Get(&fields->items[idx], "v");
            if (GenPop_IsNumber(v)) {
                sqlite3_bind_int64(stmt, 9, v->is_int ? v->i : (int64_t)v->d);
            }
            break;
        }
    }
    sqlite3_bind_text(stmt, 10, line, (int)len, SQLITE_TRANSIENT);
    if (sqlite3_step(stmt) != SQLITE_DONE) {
        state->err = 1;
    } else {
        ++state->rows;
    }
    JsonArena_Free(&arena);
}

static int Mapper_IndexMain(int argc, char **argv)
{
    char from[1024], db_path[1100];
    stbsp_snprintf(from, sizeof(from), "%s%smapper", Db_AppDataFolder(), MAPPER_SEP);
    db_path[0] = 0;
    for (int idx = 1; idx < argc; ++idx) {
        if (strcmp(argv[idx], "--db") == 0 && idx + 1 < argc) {
            stbsp_snprintf(db_path, sizeof(db_path), "%s", argv[++idx]);
        } else if (strcmp(argv[idx], "--from") == 0 && idx + 1 < argc) {
            stbsp_snprintf(from, sizeof(from), "%s", argv[++idx]);
        } else {
            fprintf(stderr, "Usage: Mapper index [--from DIR] [--db PATH]\n");
            return 2;
        }
    }
    if (db_path[0] == 0) {
        stbsp_snprintf(db_path, sizeof(db_path), "%s%sindex.db", from, MAPPER_SEP);
    }
    sqlite3 *db;
    if (sqlite3_open(db_path, &db) != SQLITE_OK) {
        fprintf(stderr, "Couldn't open '%s'\n", db_path);
        sqlite3_close(db);
        return 1;
    }
    const char *schema =
        "DROP TABLE IF EXISTS messages;"
        "CREATE TABLE messages (map_id INTEGER, file TEXT, seq INTEGER, time TEXT, hook TEXT, channel TEXT,"
        " header INTEGER, name TEXT, agent INTEGER, line TEXT);";
    char *error = NULL;
    if (sqlite3_exec(db, schema, NULL, NULL, &error) != SQLITE_OK) {
        fprintf(stderr, "Couldn't create the table: %s\n", error);
        sqlite3_free(error);
        sqlite3_close(db);
        return 1;
    }
    IndexState state = {0};
    if (sqlite3_prepare_v2(db, "INSERT INTO messages VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)", -1, &state.insert, NULL) != SQLITE_OK) {
        fprintf(stderr, "Couldn't prepare the insert: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return 1;
    }
    sqlite3_exec(db, "BEGIN", NULL, NULL, NULL);
    uint32_t *ids = MapperArchive_ListMaps(from);
    for (size_t idx = 0; idx < stbds_arrlenu(ids); ++idx) {
        // Converts an older `<map id>.jsonl` first.
        MapperArchive_MigrateLegacy(from, ids[idx]);
        char dir[1024];
        MapperArchive_MapDir(from, ids[idx], dir, sizeof(dir));
        char **names = MapperArchive_ListDir(dir, ".jsonl.gz");
        for (size_t jdx = 0; jdx < stbds_arrlenu(names); ++jdx) {
            char path[1200];
            stbsp_snprintf(path, sizeof(path), "%s%s%s", dir, MAPPER_SEP, names[jdx]);
            state.map_id = ids[idx];
            state.file = names[jdx];
            state.seq = 0;
            MapperArchive_ReadFile(path, Index_Line, &state);
        }
        MapperArchive_FreeNames(names);
    }
    stbds_arrfree(ids);
    sqlite3_finalize(state.insert);
    const char *indexes =
        "CREATE INDEX messages_map_header ON messages (map_id, header);"
        "CREATE INDEX messages_name ON messages (name);"
        "CREATE INDEX messages_agent ON messages (map_id, agent);"
        "COMMIT;";
    if (sqlite3_exec(db, indexes, NULL, NULL, &error) != SQLITE_OK) {
        fprintf(stderr, "Couldn't create the indexes: %s\n", error);
        sqlite3_free(error);
        state.err = 1;
    }
    sqlite3_close(db);
    printf("%" PRId64 " lines in '%s'.\n", state.rows, db_path);
    return state.err;
}
