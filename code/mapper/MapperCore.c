#pragma once

// The maps the mapper records. Every message of the trace goes to the map the
// client is on. Each map has the files below in the output folder:
//
//   <map id>.jsonl       Every message exchanged on the map over every visit
//                        (the lines of the trace as they are). It's read again
//                        when the map is entered so nothing is lost between
//                        sessions.
//   <map id>.json        The manifest (see GmMapManifest.h) built from the
//                        messages like `gen-map-population` does. An existing
//                        file keeps everything but its population. A new one
//                        starts from the built-in manifest when there's one.
//   <map id>.npcs.json   What the manifest has no room for yet: the dialogs and
//                        the stock of the merchants (see Mapper_WriteNpcs).
//   <map id>.cinematics.json
//                        The cinematics played on the map with what triggered
//                        them (see MapperCinematics.c). Only written once the
//                        map has one.
//
// The population comes from GenPopCollector (GenMapPopulation.c). The
// rest of the file follows the NPCs the player talks to.

// The team token of NPCs that aren't hostile ('nonc').
#define MAPPER_TEAM_NONCOMBATANT 0x6E6F6E63u
#define MAPPER_PROP_APPLY_MARKER 11
// The first field of MERCHANT_WINDOW_OPEN for a weaponsmith's customize window.
// The second field is the fee. It has no stock.
#define MAPPER_WINDOW_WEAPONSMITH 4
// A map whose messages before its id came are dropped past this.
#define MAPPER_MAX_PENDING_LINES 20000
// A need closer than this to the player is "Here" in place of a direction.
#define MAPPER_HERE_DISTANCE 250.0f

typedef struct MapperButton {
    uint32_t  icon;
    uint16_t *label;
    size_t    n_label;
    uint32_t  dialog_id;
    uint32_t  skill_id;
} MapperButton;

// DIALOG_BODY and the DIALOG_BUTTON that follow.
typedef struct MapperDialog {
    // The dialog id the client sent to get there or 0 for the first dialog of
    // a talk.
    uint32_t      after;
    uint16_t     *body;
    size_t        n_body;
    MapperButton *buttons;
} MapperDialog;

// The items of a merchant or trader window.
typedef struct MapperStock {
    // The first field of MERCHANT_WINDOW_OPEN or TRADER_WINDOW_OPEN.
    uint32_t  window;
    bool      trader;
    // GEN_POP_KEY of the items. Their CREATE_NAMED_ITEM is in the collector.
    int64_t  *items;
    // ITEM_PRICES
    uint32_t *prices;
} MapperStock;

typedef struct MapperNpc {
    bool          interacted;
    bool          has_marker;
    uint32_t      marker;
    MapperDialog *dialogs;
    // The dialog ids the client sent while talking to it.
    uint32_t     *picked;
    // Its window opened as a merchant or trader.
    bool          merchant;
    bool          has_stock;
    MapperStock   stock;
    // Its window opened as a weaponsmith with this fee.
    bool          weaponsmith;
    uint32_t      customize_fee;
} MapperNpc;

typedef struct { int64_t key; MapperNpc value; } MapperNpcEntry;

typedef struct MapperMap {
    uint32_t        map_id;
    char            name[96];
    GenPopCollector pop;
    // By the key of the agent in the collector.
    MapperNpcEntry *npcs;
    MapperCinematics cins;
    uint32_t        visits;
    // The manifest the population is written into: the saved one, the
    // built-in one or none.
    GmMapManifest  *base;
    bool            base_invalid;

    // The state of the current instance.
    bool            has_draft;
    MapperDialog    draft;
    int64_t         draft_npc;
    // The NPC the player talks to and the dialog id it picked last.
    int64_t         talking_to;
    uint32_t        last_pick;
    int64_t         window_owner;
    MapperStock     window;
    bool            has_player_pos;
    Vec2f           player_pos;
    // The position comes from the client's memory (Mapper_SetPlayerPos) so the
    // messages don't move it.
    bool            live_pos;
    // The lines come from the client as it plays and not from the saved trace.
    // Only those make actions.
    bool            live;
    // What the player did since Mapper.c took them (an stb_ds array).
    MapperAction   *actions;

    FILE           *trace;
    uint64_t        npc_changes;
    // pop.changes + npc_changes when it was last saved.
    uint64_t        saved_changes;
    uint64_t        last_save_ms;
    uint64_t        last_new_ms;
    uint64_t        lines;
    uint64_t        bad_lines;
    char            error[256];
} MapperMap;

static void Mapper_FreeStock(MapperStock *stock)
{
    stbds_arrfree(stock->items);
    stbds_arrfree(stock->prices);
    memset(stock, 0, sizeof(*stock));
}

static void Mapper_FreeDialog(MapperDialog *dialog)
{
    free(dialog->body);
    for (size_t idx = 0; idx < stbds_arrlenu(dialog->buttons); ++idx) {
        free(dialog->buttons[idx].label);
    }
    stbds_arrfree(dialog->buttons);
    memset(dialog, 0, sizeof(*dialog));
}

static void Mapper_FreeMap(MapperMap *map)
{
    if (map == NULL) {
        return;
    }
    for (size_t idx = 0; idx < stbds_hmlenu(map->npcs); ++idx) {
        MapperNpc *npc = &map->npcs[idx].value;
        for (size_t jdx = 0; jdx < stbds_arrlenu(npc->dialogs); ++jdx) {
            Mapper_FreeDialog(&npc->dialogs[jdx]);
        }
        stbds_arrfree(npc->dialogs);
        stbds_arrfree(npc->picked);
        Mapper_FreeStock(&npc->stock);
    }
    stbds_hmfree(map->npcs);
    stbds_arrfree(map->actions);
    MapperCin_Free(&map->cins);
    Mapper_FreeDialog(&map->draft);
    Mapper_FreeStock(&map->window);
    GenPop_Free(&map->pop);
    GmMapManifest_Free(map->base);
    if (map->trace != NULL) {
        fclose(map->trace);
    }
    free(map);
}

// "AscalonCityPreSearing" for MapId_AscalonCityPreSearing.
static void Mapper_MapIdName(uint32_t map_id, char *result, size_t size)
{
    MapId known;
    if (MapId_FromInt((int)map_id, &known) != 0) {
        stbsp_snprintf(result, (int)size, "Map%u", (unsigned)map_id);
        return;
    }
    const char *name = MapId_ToString(known);
    const char *underscore = strchr(name, '_');
    stbsp_snprintf(result, (int)size, "%s", underscore != NULL ? underscore + 1 : name);
}

// "Ascalon City Pre Searing" for "AscalonCityPreSearing".
static void Mapper_DisplayName(const char *name, char *result, size_t size);

// The name a map is shown with: the one of its built-in manifest or the one of
// its MapId. GmMaps.h has no name for some ids (MapType_<id>).
static bool Mapper_IsKnownMap(uint32_t map_id)
{
    MapId known;
    return map_id != MapId_None && map_id <= INT32_MAX && MapId_FromInt((int)map_id, &known) == 0;
}

static void Mapper_MapName(uint32_t map_id, char *result, size_t size)
{
    if (!Mapper_IsKnownMap(map_id)) {
        stbsp_snprintf(result, (int)size, "Not in OpenTyria yet");
        return;
    }
    char name[96] = {0};
    slice_uint8_t embedded;
    GmMapManifest *manifest = NULL;
    char error[256];
    if (GmMapManifest_GetEmbedded(map_id, &embedded) &&
        GmMapManifest_Parse((const char *)embedded.ptr, embedded.len, &manifest, error, sizeof(error)) == 0) {
        stbsp_snprintf(name, sizeof(name), "%s", manifest->name);
        GmMapManifest_Free(manifest);
    }
    MapId known;
    if (name[0] == 0 && MapId_FromInt((int)map_id, &known) == 0 && strncmp(MapId_ToString(known), "MapType_", 8) == 0) {
        stbsp_snprintf(result, (int)size, "No name");
        return;
    }
    if (name[0] == 0) {
        Mapper_MapIdName(map_id, name, sizeof(name));
    }
    Mapper_DisplayName(name, result, size);
}

// The map file of the built-in manifest of `map_id` or 0.
static uint32_t Mapper_EmbeddedFileId(uint32_t map_id)
{
    slice_uint8_t embedded;
    GmMapManifest *manifest = NULL;
    char error[256];
    uint32_t file_id = 0;
    if (Mapper_IsKnownMap(map_id) && GmMapManifest_GetEmbedded(map_id, &embedded) &&
        GmMapManifest_Parse((const char *)embedded.ptr, embedded.len, &manifest, error, sizeof(error)) == 0) {
        file_id = manifest->config.map_file_id;
        GmMapManifest_Free(manifest);
    }
    return file_id;
}

// "Ascalon City Pre Searing" for "AscalonCityPreSearing".
static void Mapper_DisplayName(const char *name, char *result, size_t size)
{
    size_t len = 0;
    for (const char *ch = name; *ch != 0 && len + 2 < size; ++ch) {
        bool upper = *ch >= 'A' && *ch <= 'Z';
        bool digit = *ch >= '0' && *ch <= '9';
        if (ch != name && len != 0 && result[len - 1] != ' ') {
            bool prev_lower = ch[-1] >= 'a' && ch[-1] <= 'z';
            bool prev_digit = ch[-1] >= '0' && ch[-1] <= '9';
            if ((upper && (prev_lower || prev_digit)) || (digit && prev_lower)) {
                result[len++] = ' ';
            }
        }
        result[len++] = *ch;
    }
    result[len] = 0;
}

static MapperNpc* Mapper_Npc(MapperMap *map, int64_t key)
{
    ptrdiff_t idx = stbds_hmgeti(map->npcs, key);
    if (idx < 0) {
        MapperNpc npc = {0};
        stbds_hmput(map->npcs, key, npc);
        idx = stbds_hmgeti(map->npcs, key);
    }
    return &map->npcs[idx].value;
}

static MapperNpc* Mapper_FindNpc(MapperMap *map, int64_t key)
{
    ptrdiff_t idx = stbds_hmgeti(map->npcs, key);
    return idx >= 0 ? &map->npcs[idx].value : NULL;
}

static void Mapper_AddAction(MapperMap *map, bool needed, const char *fmt, ...)
{
    if (!map->live) {
        return;
    }
    MapperAction action = {0};
    action.needed = needed;
    action.map_id = map->map_id;
    va_list args;
    va_start(args, fmt);
    stbsp_vsnprintf(action.text, sizeof(action.text), fmt, args);
    va_end(args);
    stbds_arrput(map->actions, action);
}

// The NPC id of the agent `key` like the needs show it or 0 when it isn't an
// NPC.
static uint32_t Mapper_NpcId(MapperMap *map, int64_t key)
{
    GenPopAgent *agent = key >= 0 ? GenPop_FindAgent(&map->pop, key) : NULL;
    if (agent == NULL) {
        return 0;
    }
    uint32_t model_id = GenPop_U32(agent->create, 1);
    return (model_id >> 28) == GEN_POP_NPC_BASE ? model_id & 0x0FFFFFFF : 0;
}

// Whether the list shows "Talk to NPC" for `npc` (see Mapper_BuildInfo).
static bool Mapper_Talked(const MapperNpc *npc)
{
    return npc->interacted || stbds_arrlenu(npc->dialogs) != 0 || npc->merchant || npc->weaponsmith;
}

static uint16_t* Mapper_CopyText(const JsonValue *value, size_t *count)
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

static bool Mapper_TextEqual(const uint16_t *left, size_t n_left, const uint16_t *right, size_t n_right)
{
    return n_left == n_right && (n_left == 0 || memcmp(left, right, n_left * sizeof(*left)) == 0);
}

static bool Mapper_DialogEqual(const MapperDialog *left, const MapperDialog *right)
{
    if (!Mapper_TextEqual(left->body, left->n_body, right->body, right->n_body) ||
        stbds_arrlenu(left->buttons) != stbds_arrlenu(right->buttons)) {
        return false;
    }
    for (size_t idx = 0; idx < stbds_arrlenu(left->buttons); ++idx) {
        const MapperButton *a = &left->buttons[idx], *b = &right->buttons[idx];
        if (a->icon != b->icon || a->dialog_id != b->dialog_id || a->skill_id != b->skill_id ||
            !Mapper_TextEqual(a->label, a->n_label, b->label, b->n_label)) {
            return false;
        }
    }
    return true;
}

// Whether `npc` already has `dialog`.
static bool Mapper_HasDialog(const MapperNpc *npc, const MapperDialog *dialog)
{
    for (size_t idx = 0; idx < stbds_arrlenu(npc->dialogs); ++idx) {
        if (Mapper_DialogEqual(&npc->dialogs[idx], dialog)) {
            return true;
        }
    }
    return false;
}

// Adds the dialog that's being received to its NPC. A dialog the NPC already
// has is dropped.
static void Mapper_FinishDialog(MapperMap *map)
{
    if (!map->has_draft) {
        return;
    }
    map->has_draft = false;
    if (map->draft_npc < 0) {
        Mapper_FreeDialog(&map->draft);
        return;
    }
    MapperNpc *npc = Mapper_Npc(map, map->draft_npc);
    if (Mapper_HasDialog(npc, &map->draft)) {
        Mapper_FreeDialog(&map->draft);
        return;
    }
    // The quest giver's dialog was missing.
    bool needed = npc->has_marker && stbds_arrlenu(npc->dialogs) == 0;
    stbds_arrput(npc->dialogs, map->draft);
    memset(&map->draft, 0, sizeof(map->draft));
    ++map->npc_changes;
    Mapper_AddAction(map, needed, "Got a new dialog of NPC %u", Mapper_NpcId(map, map->draft_npc));
}

static void Mapper_AddUnique(uint32_t **values, uint32_t value)
{
    for (size_t idx = 0; idx < stbds_arrlenu(*values); ++idx) {
        if ((*values)[idx] == value) {
            return;
        }
    }
    stbds_arrput(*values, value);
}

// Whether picking `dialog_id` with `npc` is a choice the list still asks for
// (see Mapper_UnpickedChoices).
static bool Mapper_IsUnpickedChoice(const MapperNpc *npc, uint32_t dialog_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(npc->picked); ++idx) {
        if (npc->picked[idx] == dialog_id) {
            return false;
        }
    }
    bool offered = false;
    for (size_t idx = 0; idx < stbds_arrlenu(npc->dialogs); ++idx) {
        const MapperDialog *dialog = &npc->dialogs[idx];
        if (dialog->after == dialog_id) {
            return false;
        }
        for (size_t jdx = 0; jdx < stbds_arrlenu(dialog->buttons); ++jdx) {
            offered = offered || dialog->buttons[jdx].dialog_id == dialog_id;
        }
    }
    return offered;
}

// The window of `map->window_owner` opened.
static void Mapper_OpenWindow(MapperMap *map, uint32_t window, bool trader)
{
    if (map->window_owner < 0) {
        Mapper_FreeStock(&map->window);
        return;
    }
    MapperNpc *npc = Mapper_Npc(map, map->window_owner);
    uint32_t npc_id = Mapper_NpcId(map, map->window_owner);
    map->window.window = window;
    map->window.trader = trader;
    // The list asks to talk to a merchant again when its window opened
    // without its stock.
    bool was_missing_stock = npc->merchant && !npc->has_stock;
    bool first_window = !npc->merchant;
    if (!npc->merchant) {
        npc->merchant = true;
        ++map->npc_changes;
    }
    // The largest stock seen is kept.
    size_t n_items = stbds_arrlenu(map->window.items);
    if (n_items != 0 && (!npc->has_stock || stbds_arrlenu(npc->stock.items) < n_items)) {
        bool larger = npc->has_stock;
        Mapper_FreeStock(&npc->stock);
        npc->stock = map->window;
        npc->has_stock = true;
        memset(&map->window, 0, sizeof(map->window));
        ++map->npc_changes;
        Mapper_AddAction(map, was_missing_stock, "Got %s stock of %s NPC %u (%zu items)",
            larger ? "a larger" : "the", trader ? "trader" : "merchant", npc_id, n_items);
    } else {
        Mapper_FreeStock(&map->window);
        if (first_window) {
            Mapper_AddAction(map, false, "Opened the window of %s NPC %u without its stock",
                trader ? "trader" : "merchant", npc_id);
        }
    }
    map->window_owner = -1;
}

// The customize window of `map->window_owner` opened.
static void Mapper_OpenWeaponsmith(MapperMap *map, uint32_t fee)
{
    Mapper_FreeStock(&map->window);
    if (map->window_owner >= 0) {
        MapperNpc *npc = Mapper_Npc(map, map->window_owner);
        if (!npc->weaponsmith || npc->customize_fee != fee) {
            npc->weaponsmith = true;
            npc->customize_fee = fee;
            ++map->npc_changes;
            Mapper_AddAction(map, false, "Got the weaponsmith window of NPC %u (fee %u)",
                Mapper_NpcId(map, map->window_owner), fee);
        }
    }
    map->window_owner = -1;
}

static void Mapper_NewInstance(MapperMap *map)
{
    Mapper_FinishDialog(map);
    Mapper_FreeStock(&map->window);
    map->draft_npc = -1;
    map->talking_to = -1;
    map->window_owner = -1;
    map->last_pick = 0;
    map->live_pos = false;
    ++map->visits;
    Mapper_AddAction(map, false, "Entered map %u (visit %u)", (unsigned)map->map_id, map->visits);
}

// What the client and the server say about the NPCs. Runs before the collector
// reads the same message so the agent ids are those of the instance so far.
static void Mapper_FeedNpcs(MapperMap *map, bool from_client, int64_t header, GenPopFields *v)
{
    GenPopCollector *pop = &map->pop;
    if (from_client) {
        if (header == 57) { // INTERACT_LIVING
            Mapper_FinishDialog(map);
            map->talking_to = GenPop_AgentKey(pop, GenPop_Int(v, 0));
            map->last_pick = 0;
            if (map->talking_to >= 0) {
                MapperNpc *npc = Mapper_Npc(map, map->talking_to);
                bool talked = Mapper_Talked(npc);
                if (!npc->interacted) {
                    npc->interacted = true;
                    ++map->npc_changes;
                }
                GenPopAgent *agent = GenPop_FindAgent(pop, map->talking_to);
                uint32_t npc_id = Mapper_NpcId(map, map->talking_to);
                if (npc_id != 0) {
                    // The list asks to talk to the NPCs that aren't hostile.
                    bool needed = !talked && GenPop_U32(agent->create, 11) == MAPPER_TEAM_NONCOMBATANT;
                    Mapper_AddAction(map, needed, "Talked to NPC %u%s", npc_id, talked ? " again" : "");
                }
                // The player walks up to the NPC.
                if (agent != NULL && !map->live_pos) {
                    map->player_pos = GenPop_AgentPos(agent).v2;
                    map->has_player_pos = true;
                }
            }
        } else if (header == 59) { // SEND_DIALOG
            Mapper_FinishDialog(map);
            map->last_pick = GenPop_U32(v, 0);
            if (map->talking_to >= 0) {
                MapperNpc *npc = Mapper_Npc(map, map->talking_to);
                bool needed = Mapper_IsUnpickedChoice(npc, map->last_pick);
                size_t before = stbds_arrlenu(npc->picked);
                Mapper_AddUnique(&npc->picked, map->last_pick);
                if (stbds_arrlenu(npc->picked) != before) {
                    ++map->npc_changes;
                }
                Mapper_AddAction(map, needed, "Picked dialog choice 0x%X of NPC %u%s", map->last_pick,
                    Mapper_NpcId(map, map->talking_to), stbds_arrlenu(npc->picked) != before ? "" : " again");
            }
        } else if ((header == 61 || header == 62) && !map->live_pos) { // the player moves
            map->player_pos = GenPop_Vec2(GenPop_Field(v, 0));
            map->has_player_pos = true;
        }
        return;
    }

    if (header == 380) { // INSTANCE_LOAD_HEAD
        Mapper_NewInstance(map);
    } else if (header == 406 && !map->live_pos) { // INSTANCE_LOAD_SPAWN_POINT
        map->player_pos = GenPop_Vec2(GenPop_Field(v, 1));
        map->has_player_pos = true;
    } else if (header == 128) { // DIALOG_BODY
        Mapper_FinishDialog(map);
        map->has_draft = true;
        map->draft_npc = map->talking_to;
        map->draft.after = map->last_pick;
        map->draft.body = Mapper_CopyText(GenPop_Field(v, 0), &map->draft.n_body);
    } else if (header == 129) { // DIALOG_SENDER
        int64_t key = GenPop_AgentKey(pop, GenPop_Int(v, 0));
        if (map->has_draft) {
            map->draft_npc = key;
        }
        if (key >= 0) {
            map->talking_to = key;
        }
    } else if (header == 126) { // DIALOG_BUTTON
        if (map->has_draft) {
            MapperButton button = {0};
            button.icon = GenPop_U32(v, 0);
            button.label = Mapper_CopyText(GenPop_Field(v, 1), &button.n_label);
            button.dialog_id = GenPop_U32(v, 2);
            button.skill_id = GenPop_U32(v, 3);
            stbds_arrput(map->draft.buttons, button);
        }
    } else if (header == 196) { // MERCHANT_WINDOW_UPDATE_OWNER
        Mapper_FreeStock(&map->window);
        map->window_owner = GenPop_AgentKey(pop, GenPop_Int(v, 0));
    } else if (header == 132) { // WINDOW_ADD_ITEMS
        const JsonValue *ids = GenPop_Field(v, 0);
        if (map->window_owner >= 0 && ids != NULL && ids->type == JsonType_Array) {
            for (size_t idx = 0; idx < ids->count; ++idx) {
                stbds_arrput(map->window.items, GEN_POP_KEY(pop->instance, GenPop_ToInt(&ids->items[idx])));
            }
        }
    } else if (header == 249) { // ITEM_PRICES
        const JsonValue *prices = GenPop_Field(v, 0);
        if (map->window_owner >= 0 && prices != NULL && prices->type == JsonType_Array) {
            for (size_t idx = 0; idx < prices->count; ++idx) {
                stbds_arrput(map->window.prices, (uint32_t)GenPop_ToInt(&prices->items[idx]));
            }
        }
    } else if (header == 195) { // MERCHANT_WINDOW_OPEN
        if (GenPop_U32(v, 0) == MAPPER_WINDOW_WEAPONSMITH) {
            Mapper_OpenWeaponsmith(map, GenPop_U32(v, 1));
        } else {
            Mapper_OpenWindow(map, GenPop_U32(v, 0), false);
        }
    } else if (header == 205) { // TRADER_WINDOW_OPEN
        Mapper_OpenWindow(map, GenPop_U32(v, 0), true);
    } else if (header == 159) { // AGENT_PROPERTY_UPDATE_INT
        if (GenPop_FieldIs(v, 0, MAPPER_PROP_APPLY_MARKER)) {
            int64_t key = GenPop_AgentKey(pop, GenPop_Int(v, 1));
            if (key >= 0) {
                MapperNpc *npc = Mapper_Npc(map, key);
                if (!npc->has_marker) {
                    npc->has_marker = true;
                    npc->marker = GenPop_U32(v, 2);
                    ++map->npc_changes;
                }
            }
        }
    } else if (header == 33) { // WORLD_REMOVE_AGENT
        Mapper_FinishDialog(map);
    }
}

// Records the cinematics. Runs before the collector reads the message like
// Mapper_FeedNpcs.
static void Mapper_FeedCinematics(MapperMap *map, const JsonValue *msg, const char *line, size_t len,
    bool from_client, int64_t header, GenPopFields *v)
{
    char time_text[40];
    int64_t time_ms = MapperCin_ParseTime(Json_Get(msg, "time"), time_text, sizeof(time_text));
    MapperWhere where = { map->has_player_pos, map->live_pos, map->player_pos };
    MapperCinematic *cin = MapperCin_Feed(&map->cins, &map->pop, &where, time_ms, time_text, line, len, from_client, header, v);
    if (cin == NULL) {
        return;
    }
    bool is_new = MapperCin_IsNew(&map->cins, cin);
    if (cin->skipped) {
        Mapper_AddAction(map, false, "Recorded a cinematic that was skipped (%s). Watch it to the end to get all of it.",
            cin->trigger.kind);
    } else {
        Mapper_AddAction(map, is_new, "Recorded a%s cinematic (%s, %zu lines, %zu actors, %" PRId64 " s)",
            is_new ? " new" : "", cin->trigger.kind, stbds_arrlenu(cin->texts), stbds_arrlenu(cin->actors),
            cin->start_ms >= 0 ? (cin->end_ms - cin->start_ms) / 1000 : 0);
    }
}

// Reads one line of the trace into `map`. Returns false when the line isn't a
// valid message.
static bool Mapper_FeedLine(MapperMap *map, const char *line, size_t len)
{
    JsonArena arena;
    JsonValue msg;
    bool ok;
    if (!GenPop_ParseLine(line, len, &arena, &msg, &ok)) {
        return true;
    }
    ++map->lines;
    if (!ok) {
        JsonArena_Free(&arena);
        ++map->bad_lines;
        return false;
    }

    bool from_client = Json_StrEq(Json_Get(&msg, "hook"), "send");
    JsonValue *header = Json_Get(&msg, "header");
    JsonValue *fields = Json_Get(&msg, "fields");
    if (Json_StrEq(Json_Get(&msg, "channel"), "game") && (from_client || Json_StrEq(Json_Get(&msg, "hook"), "recv")) &&
        header != NULL && header->type == JsonType_Number && fields != NULL && fields->type == JsonType_Array) {
        GenPopFields v;
        v.n = fields->count;
        v.v = JsonArena_Alloc(&arena, v.n * sizeof(*v.v) + 1);
        if (v.v == NULL) {
            JsonArena_Free(&arena);
            ++map->bad_lines;
            return false;
        }
        for (size_t idx = 0; idx < v.n; ++idx) {
            v.v[idx] = Json_Get(&fields->items[idx], "v");
        }
        int64_t id = header->is_int ? header->i : (int64_t)header->d;
        // Each one on its own so a message one of them can't read still
        // reaches the other.
        jmp_buf jump;
        jmp_buf *saved = gen_pop.jump;
        gen_pop.jump = &jump;
        if (setjmp(jump) == 0) {
            Mapper_FeedCinematics(map, &msg, line, len, from_client, id, &v);
        } else {
            ++map->bad_lines;
        }
        if (setjmp(jump) == 0) {
            Mapper_FeedNpcs(map, from_client, id, &v);
        } else {
            ++map->bad_lines;
        }
        gen_pop.jump = saved;
    }

    // The list asks to travel to the map again until both came.
    bool had_load = map->pop.trace.has_manifest && map->pop.trace.spawn_point != NULL;
    char error[256];
    if (GenPop_Feed(&map->pop, &arena, &msg, error, sizeof(error)) != 0) {
        ++map->bad_lines;
        return false;
    }
    if (!had_load && map->pop.trace.has_manifest && map->pop.trace.spawn_point != NULL) {
        Mapper_AddAction(map, true, "Got the messages sent while map %u loads", (unsigned)map->map_id);
    }
    return true;
}

// Where the player is according to the client's memory.
static void Mapper_SetPlayerPos(MapperMap *map, float x, float y)
{
    map->player_pos.x = x;
    map->player_pos.y = y;
    map->has_player_pos = true;
    map->live_pos = true;
}

static uint64_t Mapper_Changes(const MapperMap *map)
{
    return map->pop.changes + map->npc_changes + map->cins.changes;
}

// ---------------------------------------------------------------------------
// Files

static void Mapper_MapPath(const char *dir, uint32_t map_id, const char *suffix, char *result, size_t size)
{
    stbsp_snprintf(result, (int)size, "%s%s%u%s", dir, PLATFORM_WINDOWS ? "\\" : "/", (unsigned)map_id, suffix);
}

// Writes `data` to `path` through a temporary file so a crash never leaves
// half a file.
static int Mapper_WriteFile(const char *path, const char *data, size_t len)
{
    char tmp[1100];
    stbsp_snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *file = fopen(tmp, "wb");
    if (file == NULL) {
        return ERR_UNSUCCESSFUL;
    }
    bool ok = fwrite(data, 1, len, file) == len;
    ok = fclose(file) == 0 && ok;
    if (!ok) {
        remove(tmp);
        return ERR_UNSUCCESSFUL;
    }
#if PLATFORM_WINDOWS
    if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) {
        remove(tmp);
        return ERR_UNSUCCESSFUL;
    }
#else
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return ERR_UNSUCCESSFUL;
    }
#endif
    return 0;
}

// The manifest the population is written into. See the top of the file.
static void Mapper_LoadBase(MapperMap *map, const char *dir)
{
    // GmMapManifest_Parse refuses a map that isn't in GmMaps.h so its manifest
    // is written again from the trace every time.
    if (!Mapper_IsKnownMap(map->map_id)) {
        return;
    }
    char path[1024];
    Mapper_MapPath(dir, map->map_id, ".json", path, sizeof(path));
    char error[256];
    bool exists;
    array_uint8_t content = {0};
    int err = GmMapManifest_ReadFile(path, &content, &exists);
    if (exists) {
        if (err == 0) {
            err = GmMapManifest_Parse((const char *)content.ptr, content.len, &map->base, error, sizeof(error));
        } else {
            stbsp_snprintf(error, sizeof(error), "couldn't read it");
        }
        array_free(&content);
        if (err != 0) {
            map->base_invalid = true;
            stbsp_snprintf(map->error, sizeof(map->error), "'%s' isn't a valid manifest (%s) so it isn't overwritten", path, error);
        } else if ((uint32_t)map->base->config.map_id != map->map_id) {
            map->base_invalid = true;
            stbsp_snprintf(map->error, sizeof(map->error), "'%s' is the manifest of map %u so it isn't overwritten", path, (unsigned)map->base->config.map_id);
            GmMapManifest_Free(map->base);
            map->base = NULL;
        }
        return;
    }
    array_free(&content);

    slice_uint8_t embedded;
    if (GmMapManifest_GetEmbedded(map->map_id, &embedded) &&
        GmMapManifest_Parse((const char *)embedded.ptr, embedded.len, &map->base, error, sizeof(error)) != 0) {
        map->base = NULL;
    }
}

static void Mapper_WriteManifest(MapperMap *map, char **out, void ***allocs)
{
    static GmMapManifest manifest;
    memset(&manifest, 0, sizeof(manifest));
    if (map->base != NULL) {
        manifest.config = map->base->config;
        memcpy(manifest.name, map->base->name, sizeof(manifest.name));
    } else {
        // A map that isn't in GmMaps.h yet keeps its id too.
        manifest.config.map_id = (MapId)map->map_id;
        Mapper_MapIdName(map->map_id, manifest.name, sizeof(manifest.name));
        GenPop_SetSpawnPoint(&map->pop, &manifest.config);
    }
    GenPopWarning *warnings = NULL;
    char error[256];
    if (GenPop_Build(&map->pop, &manifest.population, allocs, &warnings, error, sizeof(error)) != 0) {
        stbsp_snprintf(map->error, sizeof(map->error), "Couldn't build the population: %s", error);
        stbds_arrfree(warnings);
        return;
    }
    stbds_arrfree(warnings);
    manifest.config.population = &manifest.population;
    GmMapManifest_Write(out, &manifest);
}

static void Mapper_WriteItem(char **out, GenPopTrace *trace, int64_t key, void ***allocs)
{
    GenPopFields *v = stbds_hmget(trace->items, key);
    if (v == NULL) {
        Json_Appendf(out, "{\"id\": %u, \"missing\": true}", GEN_POP_KEY_ID(key));
        return;
    }
    gen_pop.allocs = allocs;
    GmMapItem item;
    GenPop_FillItem(trace, key, v, &item);
    gen_pop.allocs = NULL;
    Json_Appendf(out, "{\"file_id\": %u, \"item_type\": %u, \"dye_tint\": %u, \"dye_colors\": %u, "
        "\"materials\": %u, \"unk1\": %u, \"flags\": \"0x%08X\", \"value\": %u, \"model_id\": %u, \"quantity\": %u",
        item.file_id, (unsigned)item.item_type, (unsigned)item.dye_tint, (unsigned)item.dye_colors,
        (unsigned)item.materials, (unsigned)item.unk1, item.flags, item.value, item.model_id, item.quantity);
    if (item.has_profession) {
        Json_Appendf(out, ", \"profession\": %u", (unsigned)item.profession);
    }
    Json_Appendf(out, ", \"name\": ");
    GmManifest_WriteText(out, item.name, item.n_name);
    if (item.n_modifiers != 0) {
        Json_Appendf(out, ", \"modifiers\": [");
        for (uint32_t idx = 0; idx < item.n_modifiers; ++idx) {
            Json_Appendf(out, "%s\"0x%08X\"", idx ? ", " : "", item.modifiers[idx]);
        }
        stbds_arrput(*out, ']');
    }
    stbds_arrput(*out, '}');
}

static void Mapper_WriteDialog(char **out, const MapperDialog *dialog, bool first)
{
    Json_Appendf(out, "%s\n        {\"after\": \"0x%08X\", \"body\": ", first ? "" : ",", dialog->after);
    GmManifest_WriteText(out, dialog->body, dialog->n_body);
    Json_Appendf(out, ", \"buttons\": [");
    for (size_t idx = 0; idx < stbds_arrlenu(dialog->buttons); ++idx) {
        const MapperButton *button = &dialog->buttons[idx];
        Json_Appendf(out, "%s{\"icon\": %u, \"dialog_id\": \"0x%08X\", \"skill_id\": \"0x%08X\", \"label\": ",
            idx ? ", " : "", button->icon, button->dialog_id, button->skill_id);
        GmManifest_WriteText(out, button->label, button->n_label);
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "]}");
}

static int Mapper_CompareKeys(const void *left, const void *right)
{
    int64_t a = *(const int64_t *)left, b = *(const int64_t *)right;
    return (a > b) - (a < b);
}

// `<map id>.npcs.json`: every NPC that showed a dialog, a quest marker or a
// merchant or weaponsmith window. The strings are encoded like in the manifest. `after` is
// the dialog id the player picked to get the dialog (0 when talking to the
// NPC). `picked` holds the dialog ids the player picked. Items are written
// with the keys of the manifest's items.
static void Mapper_WriteNpcs(MapperMap *map, char **out, void ***allocs)
{
    GenPopCollector *pop = &map->pop;
    int64_t *keys = NULL;
    for (size_t idx = 0; idx < stbds_hmlenu(map->npcs); ++idx) {
        const MapperNpc *npc = &map->npcs[idx].value;
        bool draft = map->has_draft && map->draft_npc == map->npcs[idx].key;
        if (stbds_arrlenu(npc->dialogs) != 0 || draft || npc->has_marker || npc->merchant || npc->weaponsmith) {
            stbds_arrput(keys, map->npcs[idx].key);
        }
    }
    if (stbds_arrlenu(keys) != 0) {
        qsort(keys, stbds_arrlenu(keys), sizeof(*keys), Mapper_CompareKeys);
    }

    Json_Appendf(out, "{\n  \"format\": 1,\n  \"map_id\": %u,\n  \"npcs\": [", (unsigned)map->map_id);
    size_t written = 0;
    for (size_t idx = 0; idx < stbds_arrlenu(keys); ++idx) {
        const MapperNpc *npc = Mapper_FindNpc(map, keys[idx]);
        GenPopAgent *agent = GenPop_FindAgent(pop, keys[idx]);
        if (agent == NULL) {
            continue;
        }
        uint32_t model_id = GenPop_U32(agent->create, 1);
        GmPos pos = GenPop_AgentPos(agent);
        Json_Appendf(out, "%s\n    {\"npc_id\": %u, \"model_id\": \"0x%08X\", \"position\": ",
            written++ ? "," : "", model_id & 0x0FFFFFFF, model_id);
        GmManifest_WritePos(out, pos);
        if (npc->has_marker) {
            Json_Appendf(out, ", \"quest_marker\": %u", npc->marker);
        }
        bool draft = map->has_draft && map->draft_npc == keys[idx] && !Mapper_HasDialog(npc, &map->draft);
        if (stbds_arrlenu(npc->dialogs) != 0 || draft) {
            Json_Appendf(out, ",\n      \"dialogs\": [");
            for (size_t jdx = 0; jdx < stbds_arrlenu(npc->dialogs); ++jdx) {
                Mapper_WriteDialog(out, &npc->dialogs[jdx], jdx == 0);
            }
            if (draft) {
                Mapper_WriteDialog(out, &map->draft, stbds_arrlenu(npc->dialogs) == 0);
            }
            Json_Appendf(out, "\n      ]");
        }
        if (stbds_arrlenu(npc->picked) != 0) {
            Json_Appendf(out, ",\n      \"picked\": [");
            for (size_t jdx = 0; jdx < stbds_arrlenu(npc->picked); ++jdx) {
                Json_Appendf(out, "%s\"0x%08X\"", jdx ? ", " : "", npc->picked[jdx]);
            }
            stbds_arrput(*out, ']');
        }
        if (npc->weaponsmith) {
            Json_Appendf(out, ",\n      \"weaponsmith\": {\"fee\": %u}", npc->customize_fee);
        }
        if (npc->merchant) {
            const MapperStock *stock = &npc->stock;
            Json_Appendf(out, ",\n      \"stock\": {\"window\": %u, \"trader\": %s, \"items\": [",
                stock->window, stock->trader ? "true" : "false");
            for (size_t jdx = 0; jdx < stbds_arrlenu(stock->items); ++jdx) {
                Json_Appendf(out, "%s\n        ", jdx ? "," : "");
                Mapper_WriteItem(out, &pop->trace, stock->items[jdx], allocs);
            }
            Json_Appendf(out, "%s]", stbds_arrlenu(stock->items) ? "\n      " : "");
            if (stbds_arrlenu(stock->prices) != 0) {
                Json_Appendf(out, ", \"prices\": [");
                for (size_t jdx = 0; jdx < stbds_arrlenu(stock->prices); ++jdx) {
                    Json_Appendf(out, "%s%u", jdx ? ", " : "", stock->prices[jdx]);
                }
                stbds_arrput(*out, ']');
            }
            stbds_arrput(*out, '}');
        }
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s]\n}\n", written ? "\n  " : "");
    stbds_arrfree(keys);
}

static void Mapper_FreeAllocs(void ***allocs)
{
    for (size_t idx = 0; idx < stbds_arrlenu(*allocs); ++idx) {
        free((*allocs)[idx]);
    }
    stbds_arrfree(*allocs);
}

// Writes the manifest and the NPCs of `map`. Returns non-zero with the reason
// in `map->error`.
static int Mapper_SaveMap(MapperMap *map, const char *dir, uint64_t now_ms)
{
    if (map->trace != NULL) {
        fflush(map->trace);
    }
    if (map->base_invalid) {
        return ERR_UNSUCCESSFUL;
    }
    map->error[0] = 0;

    void **allocs = NULL;
    char *out = NULL;
    char path[1024];
    jmp_buf jump;
    jmp_buf *saved = gen_pop.jump;
    gen_pop.jump = &jump;
    if (setjmp(jump) != 0) {
        gen_pop.jump = saved;
        gen_pop.allocs = NULL;
        stbsp_snprintf(map->error, sizeof(map->error), "Couldn't write the map: %s", gen_pop.error);
        Mapper_FreeAllocs(&allocs);
        stbds_arrfree(out);
        return ERR_UNSUCCESSFUL;
    }

    Mapper_WriteManifest(map, &out, &allocs);
    if (map->error[0] == 0) {
        Mapper_MapPath(dir, map->map_id, ".json", path, sizeof(path));
        if (Mapper_WriteFile(path, out, stbds_arrlenu(out)) != 0) {
            stbsp_snprintf(map->error, sizeof(map->error), "Couldn't write '%s'", path);
        }
    }
    stbds_arrsetlen(out, 0);
    if (map->error[0] == 0) {
        Mapper_WriteNpcs(map, &out, &allocs);
        Mapper_MapPath(dir, map->map_id, ".npcs.json", path, sizeof(path));
        if (Mapper_WriteFile(path, out, stbds_arrlenu(out)) != 0) {
            stbsp_snprintf(map->error, sizeof(map->error), "Couldn't write '%s'", path);
        }
    }
    stbds_arrsetlen(out, 0);
    if (map->error[0] == 0 && stbds_arrlenu(map->cins.done) != 0) {
        MapperCin_Write(&out, &map->cins, map->map_id);
        Mapper_MapPath(dir, map->map_id, ".cinematics.json", path, sizeof(path));
        if (Mapper_WriteFile(path, out, stbds_arrlenu(out)) != 0) {
            stbsp_snprintf(map->error, sizeof(map->error), "Couldn't write '%s'", path);
        }
    }
    gen_pop.jump = saved;
    Mapper_FreeAllocs(&allocs);
    stbds_arrfree(out);

    if (map->error[0] != 0) {
        return ERR_UNSUCCESSFUL;
    }
    map->saved_changes = Mapper_Changes(map);
    map->last_save_ms = now_ms;
    return 0;
}

// Reads `<map id>.jsonl` again and opens it to add the new messages unless
// `read_only`.
static MapperMap* Mapper_LoadMap(uint32_t map_id, const char *dir, bool read_only)
{
    MapperMap *map = calloc(1, sizeof(*map));
    if (map == NULL) {
        return NULL;
    }
    map->map_id = map_id;
    GenPop_Init(&map->pop, map_id);
    MapperCin_Init(&map->cins);
    map->draft_npc = -1;
    map->talking_to = -1;
    map->window_owner = -1;
    Mapper_LoadBase(map, dir);
    if (map->base != NULL && map->base->name[0] != 0) {
        Mapper_DisplayName(map->base->name, map->name, sizeof(map->name));
    } else {
        Mapper_MapName(map_id, map->name, sizeof(map->name));
    }

    char path[1024];
    Mapper_MapPath(dir, map_id, ".jsonl", path, sizeof(path));
    FILE *file = fopen(path, "rb");
    if (file != NULL) {
        char *line = NULL;
        size_t len;
        while (GenPop_ReadLine(file, &line, &len)) {
            Mapper_FeedLine(map, line, len);
        }
        stbds_arrfree(line);
        fclose(file);
    }
    // Nothing new until a message comes.
    map->saved_changes = Mapper_Changes(map);
    if (!read_only) {
        map->trace = fopen(path, "ab");
        if (map->trace == NULL) {
            stbsp_snprintf(map->error, sizeof(map->error), "Couldn't open '%s' to add the messages to it", path);
        }
    }
    return map;
}

// ---------------------------------------------------------------------------
// What's still missing.

static float Mapper_Distance(const MapperMap *map, GmPos pos)
{
    if (!map->has_player_pos) {
        return -1.0f;
    }
    float dx = pos.x - map->player_pos.x, dy = pos.y - map->player_pos.y;
    return sqrtf(dx * dx + dy * dy);
}

// The compass direction of (dx, dy) on the game's map (see
// MAPPER_NORTH_IS_POSITIVE_Y).
static const char* Mapper_Direction(float dx, float dy)
{
    static const char *const names[] = { "E", "NE", "N", "NW", "W", "SW", "S", "SE" };
    float angle = atan2f(MAPPER_NORTH_IS_POSITIVE_Y ? dy : -dy, dx);
    // An eighth of a turn.
    int sector = (int)floorf(angle / 0.785398163f + 0.5f);
    return names[(sector % 8 + 8) % 8];
}

static void Mapper_AddNeed(MapperNeed **needs, const MapperMap *map, MapperNeedKind kind, const GmPos *pos, const char *fmt, ...)
{
    MapperNeed need = {0};
    need.kind = kind;
    need.distance = -1.0f;
    if (pos != NULL) {
        need.has_pos = true;
        need.x = pos->x;
        need.y = pos->y;
        need.distance = Mapper_Distance(map, *pos);
        if (need.distance >= 0) {
            const char *direction = need.distance < MAPPER_HERE_DISTANCE ? "Here"
                : Mapper_Direction(pos->x - map->player_pos.x, pos->y - map->player_pos.y);
            stbsp_snprintf(need.direction, sizeof(need.direction), "%s", direction);
        }
    }
    va_list args;
    va_start(args, fmt);
    stbsp_vsnprintf(need.text, sizeof(need.text), fmt, args);
    va_end(args);
    stbds_arrput(*needs, need);
}

static int Mapper_CompareNeeds(const void *left, const void *right)
{
    const MapperNeed *a = left, *b = right;
    if (a->kind != b->kind) {
        return a->kind < b->kind ? -1 : 1;
    }
    // Unknown distances last.
    float da = a->distance < 0 ? FLT_MAX : a->distance;
    float db = b->distance < 0 ? FLT_MAX : b->distance;
    return (da > db) - (da < db);
}

// How many dialog choices of `npc` the player didn't pick. Choices that lead
// to a dialog that was seen count as picked.
static uint32_t Mapper_UnpickedChoices(const MapperNpc *npc)
{
    uint32_t *seen = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(npc->picked); ++idx) {
        Mapper_AddUnique(&seen, npc->picked[idx]);
    }
    for (size_t idx = 0; idx < stbds_arrlenu(npc->dialogs); ++idx) {
        Mapper_AddUnique(&seen, npc->dialogs[idx].after);
    }
    uint32_t *missing = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(npc->dialogs); ++idx) {
        const MapperDialog *dialog = &npc->dialogs[idx];
        for (size_t jdx = 0; jdx < stbds_arrlenu(dialog->buttons); ++jdx) {
            uint32_t id = dialog->buttons[jdx].dialog_id;
            bool found = false;
            for (size_t kdx = 0; kdx < stbds_arrlenu(seen) && !found; ++kdx) {
                found = seen[kdx] == id;
            }
            if (!found) {
                Mapper_AddUnique(&missing, id);
            }
        }
    }
    uint32_t count = (uint32_t)stbds_arrlenu(missing);
    stbds_arrfree(seen);
    stbds_arrfree(missing);
    return count;
}

// The summary of `map` and what it still needs (an stb_ds array of at most
// MAPPER_MAX_NEEDS) into `*result`.
static void Mapper_BuildInfo(MapperMap *map, bool current, uint64_t now_ms, MapperMapInfo *info, MapperNeed **result)
{
    memset(info, 0, sizeof(*info));
    info->map_id = map->map_id;
    stbsp_snprintf(info->name, sizeof(info->name), "%s", map->name);
    info->current = current;
    info->known = Mapper_IsKnownMap(map->map_id);
    info->recorded = true;
    info->visits = map->visits;
    info->seconds_since_save = map->last_save_ms != 0 ? (int64_t)((now_ms - map->last_save_ms) / 1000) : -1;
    info->seconds_since_new = map->last_new_ms != 0 ? (int64_t)((now_ms - map->last_new_ms) / 1000) : -1;
    stbsp_snprintf(info->error, sizeof(info->error), "%s", map->error);

    GenPopCollector *pop = &map->pop;
    info->has_instance_manifest = pop->trace.has_manifest;
    info->has_spawn_point = pop->trace.spawn_point != NULL;
    // What the server sent first then the manifest.
    GmMapConfig sent = {0};
    if (GenPop_SetSpawnPoint(pop, &sent) && sent.map_file_id != 0) {
        info->map_file_id = sent.map_file_id;
    } else if (map->base != NULL) {
        info->map_file_id = map->base->config.map_file_id;
    }

    MapperNeed *needs = NULL;
    void **allocs = NULL;
    GenPopWarning *warnings = NULL;
    GmMapPopulation population;
    char error[256];
    if (GenPop_Build(pop, &population, &allocs, &warnings, error, sizeof(error)) == 0) {
        info->npc_types = (uint32_t)population.n_npcs;
        info->agents = (uint32_t)population.n_agents;
        info->gadget_models = (uint32_t)population.n_gadgets;
        info->items = (uint32_t)population.n_items;
        info->map_objects = (uint32_t)population.n_map_objects;
    } else if (info->error[0] == 0) {
        stbsp_snprintf(info->error, sizeof(info->error), "Couldn't build the population: %s", error);
    }

    if (!info->known) {
        Mapper_AddNeed(&needs, map, MapperNeed_AddMapId, NULL,
            "Map id %u isn't in MapIdDefs in code/OpenTyria/GmMaps.h. Add it there (and its manifest to "
            "data/maps) so OpenTyria can host the map.", (unsigned)map->map_id);
    }
    if (!info->has_instance_manifest || !info->has_spawn_point) {
        Mapper_AddNeed(&needs, map, MapperNeed_Map, NULL,
            "The messages sent while the map loads are missing. Travel to the map again "
            "(another district works) with the mapper attached.");
    }
    for (size_t idx = 0; idx < stbds_arrlenu(warnings); ++idx) {
        MapperNeedKind kind = warnings[idx].kind == GenPopWarning_GadgetModel ? MapperNeed_GadgetModel : MapperNeed_Item;
        Mapper_AddNeed(&needs, map, kind, &warnings[idx].pos, "%s. Enter the map again to get it.", warnings[idx].text);
    }
    stbds_arrfree(warnings);
    Mapper_FreeAllocs(&allocs);

    jmp_buf jump;
    jmp_buf *saved = gen_pop.jump;
    gen_pop.jump = &jump;
    if (setjmp(jump) == 0) {
        for (size_t idx = 0; idx < stbds_hmlenu(map->npcs); ++idx) {
            const MapperNpc *npc = &map->npcs[idx].value;
            if (npc->merchant) {
                ++info->merchants;
                info->merchants_with_stock += npc->has_stock ? 1 : 0;
            }
            if (stbds_arrlenu(npc->dialogs) != 0) {
                ++info->dialog_npcs;
                info->dialogs += (uint32_t)stbds_arrlenu(npc->dialogs);
            }
            info->quest_givers += npc->has_marker ? 1 : 0;
        }

        info->cinematics = MapperCin_Count(&map->cins);
        for (size_t idx = 0; idx < stbds_arrlenu(map->cins.done); ++idx) {
            if (MapperCin_GroupOf(&map->cins, idx) != idx || !MapperCin_Best(&map->cins, idx)->skipped) {
                continue;
            }
            const MapperTrigger *trigger = &map->cins.done[idx].trigger;
            GmPos pos = {0};
            pos.v2 = trigger->where.pos;
            Mapper_AddNeed(&needs, map, MapperNeed_Cinematic, trigger->where.has_pos ? &pos : NULL,
                "A cinematic (%s) was skipped. Trigger it again and watch it to the end to record what its actors do.",
                trigger->kind);
        }

        for (size_t idx = 0; idx < stbds_hmlenu(pop->trace.agents); ++idx) {
            int64_t key = pop->trace.agents[idx].key;
            GenPopAgent *agent = &pop->trace.agents[idx].value;
            uint32_t model_id = GenPop_U32(agent->create, 1);
            if ((model_id >> 28) != GEN_POP_NPC_BASE || !GenPop_KeepAgent(&pop->trace, agent)) {
                continue;
            }
            uint32_t npc_id = model_id & 0x0FFFFFFF;
            GmPos pos = GenPop_AgentPos(agent);
            const MapperNpc *npc = Mapper_FindNpc(map, key);
            bool talked = npc != NULL && Mapper_Talked(npc);
            if (npc != NULL && npc->has_marker && stbds_arrlenu(npc->dialogs) == 0) {
                Mapper_AddNeed(&needs, map, MapperNeed_QuestGiver, &pos,
                    "Talk to NPC %u. It has a quest marker and its dialog wasn't seen.", npc_id);
            } else if (npc != NULL && npc->merchant && !npc->has_stock) {
                Mapper_AddNeed(&needs, map, MapperNeed_Merchant, &pos,
                    "Talk to merchant NPC %u again. Its window opened without its stock.", npc_id);
            } else if (!talked && GenPop_U32(agent->create, 11) == MAPPER_TEAM_NONCOMBATANT) {
                Mapper_AddNeed(&needs, map, MapperNeed_Npc, &pos,
                    "Talk to NPC %u. It may be a merchant or have a dialog.", npc_id);
            }
            if (npc != NULL) {
                uint32_t unpicked = Mapper_UnpickedChoices(npc);
                if (unpicked != 0) {
                    Mapper_AddNeed(&needs, map, MapperNeed_DialogChoice, &pos,
                        "NPC %u has %u dialog choice%s that weren't picked.", npc_id, unpicked, unpicked == 1 ? "" : "s");
                }
            }
        }
    }
    gen_pop.jump = saved;

    if (stbds_arrlenu(needs) != 0) {
        qsort(needs, stbds_arrlenu(needs), sizeof(*needs), Mapper_CompareNeeds);
    }
    info->n_needs = (uint32_t)min_size_t(stbds_arrlenu(needs), MAPPER_MAX_NEEDS);
    stbds_arrsetlen(needs, info->n_needs);
    *result = needs;
}

uint32_t Mapper_NeedKindColor(MapperNeedKind kind)
{
    switch (kind) {
    case MapperNeed_AddMapId:     return 0x9AA0A6;
    case MapperNeed_Map:          return 0x9AA0A6;
    case MapperNeed_QuestGiver:   return 0xF2C14E;
    case MapperNeed_Merchant:     return 0x4EA8F2;
    case MapperNeed_Npc:          return 0x6CCB5F;
    case MapperNeed_DialogChoice: return 0xC58AF0;
    case MapperNeed_GadgetModel:  return 0xEE8A5A;
    case MapperNeed_Item:         return 0xEE8A5A;
    case MapperNeed_Cinematic:    return 0xE57373;
    }
    return 0xFFFFFF;
}

const char* Mapper_NeedKindName(MapperNeedKind kind)
{
    switch (kind) {
    case MapperNeed_AddMapId:     return "Add map id";
    case MapperNeed_Map:          return "Map";
    case MapperNeed_QuestGiver:   return "Quest giver";
    case MapperNeed_Merchant:     return "Merchant";
    case MapperNeed_Npc:          return "NPC";
    case MapperNeed_DialogChoice: return "Dialog";
    case MapperNeed_GadgetModel:  return "Gadget";
    case MapperNeed_Item:         return "Item";
    case MapperNeed_Cinematic:    return "Cinematic";
    }
    return "?";
}
