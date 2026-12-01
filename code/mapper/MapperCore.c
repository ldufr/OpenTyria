#pragma once

// The maps the mapper records. Every message of the trace goes to the map the
// client is on. Each map has the files below in the output folder:
//
//   archive/<map id>/    Every message exchanged on the map over every visit
//                        (see MapperArchive.c). It's read again when the map is
//                        entered so nothing is lost between sessions.
//   <map id>.json        The manifest (see GmMapManifest.h) built from the
//                        messages like `gen-map-population` does. An existing
//                        file keeps everything but its population. A new one
//                        starts from the built-in manifest when there's one.
//   <map id>.npcs.json   What the manifest has no room for yet about the NPCs:
//                        their dialogs with the quest log they were seen with,
//                        what each dialog choice and talking to them caused,
//                        their quest markers, what they say, the stock of the
//                        merchants and the prices traders quoted (see
//                        Mapper_WriteNpcs).
//   <map id>.world.json  The spawn points by the map the player came from,
//                        where the player left the map, the map objects that
//                        changed during play, the gadgets (signposts and
//                        chests), the mission and the items on the ground.
//   <map id>.mobs.json   What the NPCs did: patrols, aggro, combat, deaths and
//                        drops (see MapperMobs.c).
//   <map id>.quests.json The quests (see MapperQuests.c).
//   <map id>.skills.json The skills used on the map (see MapperSkills.c). Only
//                        written once one was.
//   <map id>.cinematics.json
//                        The cinematics played on the map with what triggered
//                        them (see MapperCinematics.c). Only written once the
//                        map has one.
//
// The population comes from GenPopCollector (GenMapPopulation.c). The
// rest of the file follows the NPCs the player talks to.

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

// DIALOG_BODY and the DIALOG_BUTTON that follow or SIGNPOST_BODY and the
// SIGNPOST_BUTTON that follow.
typedef struct MapperDialog {
    // The dialog id the client sent to get there or 0 for the first dialog of
    // a talk.
    uint32_t      after;
    bool          signpost;
    uint16_t     *body;
    size_t        n_body;
    MapperButton *buttons;
    // The different quest logs it was seen with (stb_ds arrays).
    MapperQuest **logs;
    // The quest log while it's received.
    MapperQuest  *draft_log;
} MapperDialog;

// What picking a dialog choice of an NPC caused.
typedef struct MapperChoice {
    uint32_t       dialog_id;
    MapperOutcome *outcomes;
} MapperChoice;

// AGENT_PROPERTY_UPDATE_INT 11 (a quest marker) or 12 (removed).
typedef struct MapperMarkerChange {
    // The marker or -1 when it was removed.
    int64_t      marker;
    // The dialog choice picked last with the NPC or 0.
    uint32_t     after_dialog;
    MapperQuest *quests;
} MapperMarkerChange;

// The price a trader quoted for an item (REQUEST_QUOTE and ITEM_PRICE_QUOTE).
typedef struct MapperQuote {
    char    *request;
    char    *item;
    uint32_t price;
    uint32_t seen;
} MapperQuote;

// TRANSACT_ITEMS and what came back.
typedef struct MapperTrade {
    char      *request;
    MapperMsg *msgs;
} MapperTrade;

#define MAPPER_MAX_MARKERS 32
#define MAPPER_MAX_SPEECH  32
#define MAPPER_MAX_QUOTES  200
#define MAPPER_MAX_TRADES  50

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
    MapperMarkerChange *markers;
    // CHAT_MESSAGE_NPC, AGENT_UPDATE_SPEECH_BUBBLE and AGENT_DISPLAY_DIALOG.
    MapperSeenMsg *speech;
    // What talking to it (or interacting with a gadget) caused.
    MapperOutcome *talks;
    MapperChoice  *choices;
    MapperQuote   *quotes;
    MapperTrade   *trades;
    // OPEN_CHEST for a gadget.
    uint32_t       opened;
} MapperNpc;

// What the player did that the messages that follow can be the outcome of.
typedef enum MapperEffectKind {
    MapperEffect_None,
    MapperEffect_Talk,
    MapperEffect_Dialog,
    MapperEffect_Gadget,
    MapperEffect_Quote,
    MapperEffect_Trade,
} MapperEffectKind;

typedef struct MapperEffects {
    MapperEffectKind kind;
    // The NPC or gadget it's about.
    int64_t          key;
    uint32_t         dialog_id;
    int64_t          start_ms;
    // When the NPC talked to first answered or -1 (see Mapper_EffectMsg).
    int64_t          reply_ms;
    char            *request;
    MapperMsg       *msgs;
    MapperQuest     *quests;
} MapperEffects;

typedef struct { int64_t key; MapperNpc value; } MapperNpcEntry;

typedef struct MapperMap {
    uint32_t        map_id;
    char            name[96];
    GenPopCollector pop;
    // By the key of the agent in the collector.
    MapperNpcEntry *npcs;
    MapperCinematics cins;
    MapperQuests    quests;
    MapperSkills    skills;
    MapperMobs      mobs;
    MapperWorld     world;
    MapperEffects   effects;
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
    // The NPC whose merchant or trader window opened last. The quotes and
    // trades are about it.
    int64_t         open_npc;
    // The time of the line being read in ms since 1970 or -1.
    int64_t         time_ms;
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

    MapperArchiveWriter archive;
    uint64_t        npc_changes;
    // pop.changes + npc_changes when it was last saved.
    uint64_t        saved_changes;
    uint64_t        last_save_ms;
    uint64_t        last_new_ms;
    // The last `player_pos` line kept (see MapperArchive.c).
    int64_t         pos_kept_ms;
    Vec2f           pos_kept;
    uint64_t        lines;
    // The player moved or did something outside a cinematic on a visit. An
    // instance that only plays a cinematic and sends the player on (the
    // Nightfall intro on 514) has no NPC to talk to.
    bool            played;
    // The character's name as it's written in the lines (INSTANCE_LOAD_PLAYER_NAME)
    // or NULL. See Mapper_HideName.
    char           *player_name;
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
    for (size_t idx = 0; idx < stbds_arrlenu(dialog->logs); ++idx) {
        stbds_arrfree(dialog->logs[idx]);
    }
    stbds_arrfree(dialog->logs);
    stbds_arrfree(dialog->draft_log);
    memset(dialog, 0, sizeof(*dialog));
}

static void Mapper_FreeEffects(MapperEffects *effects)
{
    free(effects->request);
    Mapper_FreeMsgs(&effects->msgs);
    stbds_arrfree(effects->quests);
    memset(effects, 0, sizeof(*effects));
}

static void Mapper_FreeNpc(MapperNpc *npc)
{
    for (size_t jdx = 0; jdx < stbds_arrlenu(npc->dialogs); ++jdx) {
        Mapper_FreeDialog(&npc->dialogs[jdx]);
    }
    stbds_arrfree(npc->dialogs);
    stbds_arrfree(npc->picked);
    Mapper_FreeStock(&npc->stock);
    for (size_t idx = 0; idx < stbds_arrlenu(npc->markers); ++idx) {
        stbds_arrfree(npc->markers[idx].quests);
    }
    stbds_arrfree(npc->markers);
    for (size_t idx = 0; idx < stbds_arrlenu(npc->speech); ++idx) {
        free(npc->speech[idx].fields);
    }
    stbds_arrfree(npc->speech);
    Mapper_FreeOutcomes(&npc->talks);
    for (size_t idx = 0; idx < stbds_arrlenu(npc->choices); ++idx) {
        Mapper_FreeOutcomes(&npc->choices[idx].outcomes);
    }
    stbds_arrfree(npc->choices);
    for (size_t idx = 0; idx < stbds_arrlenu(npc->quotes); ++idx) {
        free(npc->quotes[idx].request);
        free(npc->quotes[idx].item);
    }
    stbds_arrfree(npc->quotes);
    for (size_t idx = 0; idx < stbds_arrlenu(npc->trades); ++idx) {
        free(npc->trades[idx].request);
        Mapper_FreeMsgs(&npc->trades[idx].msgs);
    }
    stbds_arrfree(npc->trades);
}

static void Mapper_FreeMap(MapperMap *map)
{
    if (map == NULL) {
        return;
    }
    for (size_t idx = 0; idx < stbds_hmlenu(map->npcs); ++idx) {
        Mapper_FreeNpc(&map->npcs[idx].value);
    }
    stbds_hmfree(map->npcs);
    stbds_arrfree(map->actions);
    free(map->player_name);
    MapperCin_Free(&map->cins);
    MapperQuests_Free(&map->quests);
    MapperSkills_Free(&map->skills);
    MapperMobs_Free(&map->mobs);
    MapperWorld_Free(&map->world);
    Mapper_FreeEffects(&map->effects);
    Mapper_FreeDialog(&map->draft);
    Mapper_FreeStock(&map->window);
    GenPop_Free(&map->pop);
    GmMapManifest_Free(map->base);
    MapperArchive_Flush(&map->archive);
    MapperArchive_FreeWriter(&map->archive);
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

// The agent `key` like the actions and the needs show it: "Kormir (NPC 4916)"
// or "NPC 4916" when its name isn't known.
static void Mapper_NpcKeyLabel(MapperMap *map, int64_t key, char *result, size_t size)
{
    GenPopAgent *agent = key >= 0 ? GenPop_FindAgent(&map->pop, key) : NULL;
    Mapper_NpcLabel(&map->pop.trace, agent, Mapper_NpcId(map, key), result, size);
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
    if (left->signpost != right->signpost || !Mapper_TextEqual(left->body, left->n_body, right->body, right->n_body) ||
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

// The index of `dialog` in the dialogs of `npc` or -1.
static ptrdiff_t Mapper_FindDialog(const MapperNpc *npc, const MapperDialog *dialog)
{
    for (size_t idx = 0; idx < stbds_arrlenu(npc->dialogs); ++idx) {
        if (Mapper_DialogEqual(&npc->dialogs[idx], dialog)) {
            return (ptrdiff_t)idx;
        }
    }
    return -1;
}

static bool Mapper_HasDialog(const MapperNpc *npc, const MapperDialog *dialog)
{
    return Mapper_FindDialog(npc, dialog) >= 0;
}

// Adds the quest log `log` to those `dialog` was seen with. Returns true when
// it's a new one.
static bool Mapper_AddLog(MapperDialog *dialog, const MapperQuest *log)
{
    for (size_t idx = 0; idx < stbds_arrlenu(dialog->logs); ++idx) {
        if (Mapper_SameQuests(dialog->logs[idx], log)) {
            return false;
        }
    }
    stbds_arrput(dialog->logs, Mapper_CopyQuests(log));
    return true;
}

// Adds the dialog that's being received to its NPC. A dialog the NPC already
// has only adds the quest log it was seen with.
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
    ptrdiff_t found = Mapper_FindDialog(npc, &map->draft);
    if (found >= 0) {
        if (Mapper_AddLog(&npc->dialogs[found], map->draft.draft_log)) {
            ++map->npc_changes;
        }
        Mapper_FreeDialog(&map->draft);
        return;
    }
    // The quest giver's dialog was missing.
    bool needed = npc->has_marker && stbds_arrlenu(npc->dialogs) == 0;
    Mapper_AddLog(&map->draft, map->draft.draft_log);
    stbds_arrfree(map->draft.draft_log);
    map->draft.draft_log = NULL;
    stbds_arrput(npc->dialogs, map->draft);
    memset(&map->draft, 0, sizeof(map->draft));
    ++map->npc_changes;
    Mapper_AddAction(map, needed, "Got a new %s of %s %u", stbds_arrlast(npc->dialogs).signpost ? "signpost" : "dialog",
        Mapper_NpcId(map, map->draft_npc) != 0 ? "NPC" : "gadget", Mapper_NpcId(map, map->draft_npc));
}

// Starts a dialog or a signpost that's being received.
static void Mapper_StartDialog(MapperMap *map, bool signpost, const JsonValue *body)
{
    Mapper_FinishDialog(map);
    map->has_draft = true;
    map->draft_npc = map->talking_to;
    map->draft.after = map->last_pick;
    map->draft.signpost = signpost;
    map->draft.body = Mapper_CopyText(body, &map->draft.n_body);
    map->draft.draft_log = Mapper_CopyQuests(map->cins.ctx.quests);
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
    map->open_npc = map->window_owner;
    MapperNpc *npc = Mapper_Npc(map, map->window_owner);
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
        char label[160];
        Mapper_NpcKeyLabel(map, map->window_owner, label, sizeof(label));
        Mapper_AddAction(map, was_missing_stock, "Got %s stock of %s %s (%zu items)",
            larger ? "a larger" : "the", trader ? "trader" : "merchant", label, n_items);
    } else {
        Mapper_FreeStock(&map->window);
        if (first_window) {
            char label[160];
            Mapper_NpcKeyLabel(map, map->window_owner, label, sizeof(label));
            Mapper_AddAction(map, false, "Opened the window of %s %s without its stock",
                trader ? "trader" : "merchant", label);
        }
    }
    map->window_owner = -1;
}

// The customize window of `map->window_owner` opened.
static void Mapper_OpenWeaponsmith(MapperMap *map, uint32_t fee)
{
    Mapper_FreeStock(&map->window);
    if (map->window_owner >= 0) {
        map->open_npc = map->window_owner;
        MapperNpc *npc = Mapper_Npc(map, map->window_owner);
        if (!npc->weaponsmith || npc->customize_fee != fee) {
            npc->weaponsmith = true;
            npc->customize_fee = fee;
            ++map->npc_changes;
            char label[160];
            Mapper_NpcKeyLabel(map, map->window_owner, label, sizeof(label));
            Mapper_AddAction(map, false, "Got the weaponsmith window of %s (fee %u)", label, fee);
        }
    }
    map->window_owner = -1;
}

static MapperChoice* Mapper_Choice(MapperNpc *npc, uint32_t dialog_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(npc->choices); ++idx) {
        if (npc->choices[idx].dialog_id == dialog_id) {
            return &npc->choices[idx];
        }
    }
    MapperChoice choice = { dialog_id, NULL };
    stbds_arrput(npc->choices, choice);
    return &stbds_arrlast(npc->choices);
}

// The quotes of ITEM_PRICE_QUOTE in what came after REQUEST_QUOTE.
static void Mapper_AddQuotes(MapperMap *map, MapperNpc *npc, const MapperEffects *effects)
{
    for (size_t idx = 0; idx < stbds_arrlenu(effects->msgs); ++idx) {
        const MapperMsg *msg = &effects->msgs[idx];
        if (msg->from_client || msg->header != 247) {
            continue;
        }
        char *end;
        unsigned long item_id = strtoul(msg->fields + 1, &end, 10);
        uint32_t price = *end == ',' ? (uint32_t)strtoul(end + 1, NULL, 10) : 0;
        char *item = Mapper_ItemJson(&map->pop.trace, GEN_POP_KEY(map->pop.instance, item_id));
        const char *request = effects->request != NULL ? effects->request : "null";
        bool found = false;
        for (size_t jdx = 0; jdx < stbds_arrlenu(npc->quotes) && !found; ++jdx) {
            MapperQuote *quote = &npc->quotes[jdx];
            if (quote->price == price && strcmp(quote->request, request) == 0 &&
                (quote->item == NULL ? item == NULL : item != NULL && strcmp(quote->item, item) == 0)) {
                ++quote->seen;
                found = true;
            }
        }
        if (found || stbds_arrlenu(npc->quotes) >= MAPPER_MAX_QUOTES) {
            free(item);
            continue;
        }
        MapperQuote quote = { Mapper_StrDup(request, strlen(request)), item, price, 1 };
        stbds_arrput(npc->quotes, quote);
        ++map->npc_changes;
    }
}

// Keeps what came after the player did something with what it was about.
static void Mapper_CommitEffects(MapperMap *map)
{
    MapperEffects *effects = &map->effects;
    if (effects->kind == MapperEffect_None || effects->key < 0) {
        Mapper_FreeEffects(effects);
        return;
    }
    if (effects->reply_ms < 0) {
        // The NPC didn't answer: only what came right after the click.
        size_t kept = 0;
        for (size_t idx = 0; idx < stbds_arrlenu(effects->msgs); ++idx) {
            if (effects->msgs[idx].t_ms > MAPPER_EFFECT_MS) {
                free(effects->msgs[idx].fields);
            } else {
                effects->msgs[kept++] = effects->msgs[idx];
            }
        }
        stbds_arrsetlen(effects->msgs, kept);
    }
    MapperNpc *npc = Mapper_Npc(map, effects->key);
    GenPopAgent *agent = GenPop_FindAgent(&map->pop, effects->key);
    switch (effects->kind) {
    case MapperEffect_Talk:
    case MapperEffect_Dialog:
    case MapperEffect_Gadget: {
        if (agent != NULL) {
            uint32_t model_id = GenPop_U32(agent->create, 1);
            uint32_t npc_id = (model_id >> 28) == GEN_POP_NPC_BASE ? model_id & 0x0FFFFFFF : 0;
            MapperQuests_OnOutcome(&map->quests, map->map_id, npc_id, model_id, GenPop_AgentPos(agent),
                effects->dialog_id, effects->msgs, effects->quests);
        }
        MapperOutcome **list = effects->kind == MapperEffect_Dialog
            ? &Mapper_Choice(npc, effects->dialog_id)->outcomes : &npc->talks;
        if (Mapper_AddOutcome(list, &effects->msgs, effects->quests)) {
            ++map->npc_changes;
        }
        break;
    }
    case MapperEffect_Quote:
        Mapper_AddQuotes(map, npc, effects);
        break;
    case MapperEffect_Trade:
        if (stbds_arrlenu(npc->trades) < MAPPER_MAX_TRADES) {
            const char *request = effects->request != NULL ? effects->request : "null";
            MapperTrade trade = { Mapper_StrDup(request, strlen(request)), effects->msgs };
            effects->msgs = NULL;
            stbds_arrput(npc->trades, trade);
            ++map->npc_changes;
        }
        break;
    case MapperEffect_None:
        break;
    }
    Mapper_FreeEffects(effects);
}

static void Mapper_StartEffects(MapperMap *map, MapperEffectKind kind, int64_t key, uint32_t dialog_id, const GenPopFields *request)
{
    Mapper_CommitEffects(map);
    MapperEffects *effects = &map->effects;
    effects->kind = kind;
    effects->key = key;
    effects->dialog_id = dialog_id;
    effects->start_ms = map->time_ms;
    effects->reply_ms = kind == MapperEffect_Talk ? -1 : map->time_ms;
    effects->request = request != NULL ? Mapper_FieldsJson(request) : NULL;
    effects->quests = Mapper_CopyQuests(map->cins.ctx.quests);
}

// Whether the server message `header` is the NPC `key` answering the player
// who talked to it: its dialog, what it says, its window or its signpost.
static bool Mapper_IsReply(MapperMap *map, int64_t key, int64_t header, const GenPopFields *v)
{
    switch (header) {
    case 128: case 267: case 195: case 205: // DIALOG_BODY, SIGNPOST_BODY, the windows
        return true;
    case 129: case 268: case 95: case 158: case 165: // the senders and the NPC text
        return GenPop_AgentKey(&map->pop, GenPop_Int(v, 0)) == key;
    }
    return false;
}

// A message of the server while the player's last action may still have an
// outcome. The player often clicks an NPC from far away and walks to it so
// the outcome of talking to an NPC starts when it answers. What came before
// is about the walk.
static void Mapper_EffectMsg(MapperMap *map, int64_t header, const GenPopFields *v)
{
    MapperEffects *effects = &map->effects;
    if (effects->kind == MapperEffect_None) {
        return;
    }
    bool timed = map->time_ms >= 0 && effects->start_ms >= 0;
    if (effects->reply_ms < 0 && Mapper_IsReply(map, effects->key, header, v)) {
        effects->reply_ms = map->time_ms;
        // What came just before the answer can belong to it (the marker
        // goes away before the dialog comes).
        size_t kept = 0;
        for (size_t idx = 0; idx < stbds_arrlenu(effects->msgs); ++idx) {
            MapperMsg *msg = &effects->msgs[idx];
            if (timed && effects->start_ms + msg->t_ms < map->time_ms - MAPPER_REPLY_LEAD_MS) {
                free(msg->fields);
            } else {
                effects->msgs[kept++] = *msg;
            }
        }
        stbds_arrsetlen(effects->msgs, kept);
    }
    if (timed && (effects->reply_ms >= 0
            ? map->time_ms - effects->reply_ms > MAPPER_EFFECT_MS
            : map->time_ms - effects->start_ms > MAPPER_WALK_MS)) {
        Mapper_CommitEffects(map);
        return;
    }
    if (stbds_arrlenu(effects->msgs) >= MAPPER_MAX_EFFECTS || !Mapper_IsEffect(header, v)) {
        return;
    }
    MapperMsg msg = {0};
    msg.t_ms = map->time_ms >= 0 && effects->start_ms >= 0 ? map->time_ms - effects->start_ms : 0;
    msg.header = (uint16_t)header;
    msg.fields = Mapper_FieldsJson(v);
    stbds_arrput(effects->msgs, msg);
}

static void Mapper_NewInstance(MapperMap *map)
{
    Mapper_FinishDialog(map);
    Mapper_CommitEffects(map);
    Mapper_FreeStock(&map->window);
    MapperMobs_NewInstance(&map->mobs);
    MapperWorld_NewInstance(&map->world);
    map->draft_npc = -1;
    map->talking_to = -1;
    map->window_owner = -1;
    map->open_npc = -1;
    map->last_pick = 0;
    map->live_pos = false;
    ++map->visits;
    Mapper_AddAction(map, false, "Entered map %u (visit %u)", (unsigned)map->map_id, map->visits);
}

static void Mapper_AddMarker(MapperMap *map, int64_t key, int64_t marker)
{
    MapperNpc *npc = Mapper_Npc(map, key);
    if (marker >= 0 && !npc->has_marker) {
        npc->has_marker = true;
        npc->marker = (uint32_t)marker;
        ++map->npc_changes;
    }
    size_t count = stbds_arrlenu(npc->markers);
    if ((count != 0 && npc->markers[count - 1].marker == marker) || count >= MAPPER_MAX_MARKERS) {
        return;
    }
    uint32_t after = map->talking_to == key ? map->last_pick : 0;
    MapperMarkerChange change = { marker, after, Mapper_CopyQuests(map->cins.ctx.quests) };
    stbds_arrput(npc->markers, change);
    ++map->npc_changes;
}

static void Mapper_AddSpeech(MapperMap *map, int64_t key, int64_t header, const GenPopFields *v)
{
    MapperNpc *npc = Mapper_Npc(map, key);
    char *fields = Mapper_FieldsJson(v);
    for (size_t idx = 0; idx < stbds_arrlenu(npc->speech); ++idx) {
        if (npc->speech[idx].header == header && strcmp(npc->speech[idx].fields, fields) == 0) {
            ++npc->speech[idx].seen;
            free(fields);
            return;
        }
    }
    if (stbds_arrlenu(npc->speech) >= MAPPER_MAX_SPEECH) {
        free(fields);
        return;
    }
    MapperSeenMsg speech = { (uint16_t)header, fields, 1 };
    stbds_arrput(npc->speech, speech);
    ++map->npc_changes;
}

// Whether a message the client sends is the player doing something (and not
// moving, the pings or loading).
static bool Mapper_IsAction(int64_t header)
{
    switch (header) {
    case 9: case 12: case 13:         // pings and the heartbeat
    case 40: case 61: case 62: case 64: case 71: // moving and turning
    // Not named in opcodes.h: (agent, agent) each time the agent under the
    // cursor or the target changes. The client sends it while the player
    // waits for a dialog so it would end every outcome.
    case 193:
        return false;
    }
    return true;
}

// What the client and the server say about the NPCs and gadgets. Runs before
// the collector reads the same message so the agent ids are those of the
// instance so far.
static void Mapper_FeedNpcs(MapperMap *map, bool from_client, int64_t header, GenPopFields *v)
{
    GenPopCollector *pop = &map->pop;
    if (from_client) {
        switch (header) {
        case 38: case 57: case 59: case 61: case 62: case 63: case 64: case 70: case 81: case 83:
            if (!pop->in_cinematic && !map->played) {
                map->played = true;
                ++map->npc_changes;
            }
            break;
        }
        if (header == 57) { // INTERACT_LIVING
            Mapper_FinishDialog(map);
            map->talking_to = GenPop_AgentKey(pop, GenPop_Int(v, 0));
            map->last_pick = 0;
            Mapper_StartEffects(map, MapperEffect_Talk, map->talking_to, 0, NULL);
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
                    char label[160];
                    Mapper_NpcKeyLabel(map, map->talking_to, label, sizeof(label));
                    Mapper_AddAction(map, needed, "Talked to %s%s", label, talked ? " again" : "");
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
            Mapper_StartEffects(map, MapperEffect_Dialog, map->talking_to, map->last_pick, NULL);
            if (map->talking_to >= 0) {
                MapperNpc *npc = Mapper_Npc(map, map->talking_to);
                bool needed = Mapper_IsUnpickedChoice(npc, map->last_pick);
                size_t before = stbds_arrlenu(npc->picked);
                Mapper_AddUnique(&npc->picked, map->last_pick);
                if (stbds_arrlenu(npc->picked) != before) {
                    ++map->npc_changes;
                }
                char label[160];
                Mapper_NpcKeyLabel(map, map->talking_to, label, sizeof(label));
                Mapper_AddAction(map, needed, "Picked dialog choice 0x%X of %s%s", map->last_pick,
                    label, stbds_arrlenu(npc->picked) != before ? "" : " again");
            }
        } else if (header == 81) { // INTERACT_GADGET
            Mapper_FinishDialog(map);
            map->talking_to = GenPop_AgentKey(pop, GenPop_Int(v, 0));
            map->last_pick = 0;
            Mapper_StartEffects(map, MapperEffect_Gadget, map->talking_to, 0, NULL);
            GenPopAgent *agent = map->talking_to >= 0 ? GenPop_FindAgent(pop, map->talking_to) : NULL;
            if (agent != NULL) {
                MapperNpc *npc = Mapper_Npc(map, map->talking_to);
                if (!npc->interacted) {
                    npc->interacted = true;
                    ++map->npc_changes;
                    Mapper_AddAction(map, false, "Used gadget %u", GEN_POP_KEY_ID(map->talking_to));
                }
                MapperWorld_OpenGadget(&map->world, map->talking_to, GenPop_AgentPos(agent).v2, map->time_ms);
            }
        } else if (header == 83) { // OPEN_CHEST
            int64_t key = map->world.chest_key >= 0 ? map->world.chest_key : map->talking_to;
            Mapper_StartEffects(map, MapperEffect_Gadget, key, 0, NULL);
            if (key >= 0) {
                ++Mapper_Npc(map, key)->opened;
                ++map->npc_changes;
                map->world.chest_ms = map->time_ms;
                Mapper_AddAction(map, false, "Opened chest %u", GEN_POP_KEY_ID(key));
            }
        } else if (header == 76) { // REQUEST_QUOTE
            Mapper_StartEffects(map, MapperEffect_Quote, map->open_npc, 0, v);
        } else if (header == 77) { // TRANSACT_ITEMS
            Mapper_StartEffects(map, MapperEffect_Trade, map->open_npc, 0, v);
        } else if ((header == 61 || header == 62) && !map->live_pos) { // the player moves
            map->player_pos = GenPop_Vec2(GenPop_Field(v, 0));
            map->has_player_pos = true;
        } else if (Mapper_IsAction(header)) {
            Mapper_CommitEffects(map);
        }
        return;
    }

    Mapper_EffectMsg(map, header, v);
    if (header == 380) { // INSTANCE_LOAD_HEAD
        Mapper_NewInstance(map);
    } else if (header == 406 && !map->live_pos) { // INSTANCE_LOAD_SPAWN_POINT
        map->player_pos = GenPop_Vec2(GenPop_Field(v, 1));
        map->has_player_pos = true;
    } else if (header == 128) { // DIALOG_BODY
        Mapper_StartDialog(map, false, GenPop_Field(v, 0));
    } else if (header == 267) { // SIGNPOST_BODY
        Mapper_StartDialog(map, true, GenPop_Field(v, 0));
    } else if (header == 129 || header == 268) { // DIALOG_SENDER, SIGNPOST_SENDER
        int64_t key = GenPop_AgentKey(pop, GenPop_Int(v, 0));
        if (map->has_draft) {
            map->draft_npc = key;
        }
        if (key >= 0) {
            map->talking_to = key;
        }
    } else if (header == 126 || header == 266) { // DIALOG_BUTTON, SIGNPOST_BUTTON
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
        bool apply = GenPop_FieldIs(v, 0, MAPPER_PROP_APPLY_MARKER);
        if (apply || GenPop_FieldIs(v, 0, AgentProperty_RemoveMarker)) {
            int64_t key = GenPop_AgentKey(pop, GenPop_Int(v, 1));
            if (key >= 0) {
                Mapper_AddMarker(map, key, apply ? (int64_t)GenPop_U32(v, 2) : -1);
            }
        }
    } else if (header == 95 || header == 165 || header == 158) {
        // CHAT_MESSAGE_NPC, AGENT_UPDATE_SPEECH_BUBBLE, AGENT_DISPLAY_DIALOG
        int64_t key = GenPop_AgentKey(pop, GenPop_Int(v, 0));
        if (key >= 0) {
            Mapper_AddSpeech(map, key, header, v);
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
    size_t first = MapperCin_GroupOf(&map->cins, (size_t)(cin - map->cins.done));
    if (cin->skipped && !MapperCin_Best(&map->cins, first)->skipped) {
        // Seen again (a replay from a dialog for example) and skipped. The
        // recording watched to the end is kept.
        Mapper_AddAction(map, false, "Skipped a cinematic that was already recorded to its end (%s)",
            cin->trigger.kind);
    } else if (cin->skipped) {
        Mapper_AddAction(map, false, "Recorded a cinematic that was skipped (%s). Watch it to the end to get all of it.",
            cin->trigger.kind);
    } else {
        Mapper_AddAction(map, is_new, "Recorded a%s cinematic (%s, %zu lines, %zu actors, %" PRId64 " s)",
            is_new ? " new" : "", cin->trigger.kind, stbds_arrlenu(cin->texts), stbds_arrlenu(cin->actors),
            cin->start_ms >= 0 ? (cin->end_ms - cin->start_ms) / 1000 : 0);
    }
}

// The mobs, the world and the quests. Runs before the collector reads the
// message like Mapper_FeedNpcs.
static void Mapper_FeedRecorders(MapperMap *map, bool from_client, int64_t header, GenPopFields *v)
{
    MapperSkills_Feed(&map->skills, from_client, header, v, map->pop.player_agent);
    if (from_client) {
        return;
    }
    GenPopCollector *pop = &map->pop;
    MapperMobContext ctx = {0};
    ctx.pop = pop;
    ctx.visit = map->visits;
    ctx.time_ms = map->time_ms;
    ctx.ms_after_load = pop->load_finish_ms >= 0 && map->time_ms >= 0 ? map->time_ms - pop->load_finish_ms : -1;
    ctx.has_player_pos = map->has_player_pos;
    ctx.player_pos = map->player_pos;
    if (pop->in_map) {
        MapperMobs_Feed(&map->mobs, &ctx, header, v);
        MapperWorld_Feed(&map->world, header, v);
        // An item on the ground: the drop of an NPC, what came out of a chest
        // or an item that lies there.
        if (header == 32 && GenPop_FieldIs(v, 2, GEN_POP_AGENT_TYPE_ITEM) && !pop->in_cinematic &&
            !MapperMobs_OnItemAgent(&map->mobs, &ctx, v)) {
            MapperWorld_OnItemAgent(&map->world, pop, map->time_ms, ctx.ms_after_load, v);
        }
    }
    MapperQuests_Feed(&map->quests, header, v);
}

// Where the player is according to a `player_pos` line.
static void Mapper_SetPlayerPos(MapperMap *map, float x, float y);

// A line with `"hook":"mapper"` or `"hook":"player_pos"`.
static void Mapper_FeedOwnLine(MapperMap *map, const JsonValue *msg)
{
    if (Json_StrEq(Json_Get(msg, "hook"), "player_pos")) {
        const JsonValue *x = Json_Get(msg, "x"), *y = Json_Get(msg, "y");
        if (GenPop_IsNumber(x) && GenPop_IsNumber(y)) {
            Mapper_SetPlayerPos(map, GenPop_ToFloat(x), GenPop_ToFloat(y));
        }
    } else if (Json_StrEq(Json_Get(msg, "name"), "map_exit")) {
        MapperWorld_FeedExit(&map->world, msg);
    }
}

// Reads one line of the trace into `map`. Returns false when the line isn't a
// valid message.
static bool Mapper_StartsWithNoCase(const char *text, const char *prefix)
{
    for (; *prefix != 0; ++text, ++prefix) {
        char left = 'A' <= *text && *text <= 'Z' ? (char)(*text - 'A' + 'a') : *text;
        char right = 'A' <= *prefix && *prefix <= 'Z' ? (char)(*prefix - 'A' + 'a') : *prefix;
        if (left != right) {
            return false;
        }
    }
    return true;
}

// `line` with the character's name replaced by MAPPER_PLAYER_NAME where it's a
// whole string or the text an encoded string holds as it is (between \u0107
// and \u0001) or NULL when it isn't there. The files the mapper writes are
// meant to be shared so they don't keep the name. The archive does.
static char* Mapper_HideName(const char *name, const char *line, size_t len, size_t *out_len)
{
    size_t name_len = strlen(name);
    char *out = NULL;
    size_t start = 0;
    for (size_t idx = 0; name_len != 0 && idx + name_len <= len; ++idx) {
        if (memcmp(line + idx, name, name_len) != 0) {
            continue;
        }
        size_t end = idx + name_len;
        bool before = (idx >= 1 && line[idx - 1] == '"') ||
            (idx >= 6 && Mapper_StartsWithNoCase(line + idx - 6, "\\u0107"));
        bool after = (end < len && line[end] == '"') ||
            (end + 6 <= len && Mapper_StartsWithNoCase(line + end, "\\u0001"));
        if (!before || !after) {
            continue;
        }
        Json_Appendf(&out, "%.*s%s", (int)(idx - start), line + start, MAPPER_PLAYER_NAME);
        start = end;
        idx = end - 1;
    }
    if (out == NULL) {
        return NULL;
    }
    Json_Appendf(&out, "%.*s", (int)(len - start), line + start);
    *out_len = stbds_arrlenu(out);
    char *result = Mapper_StrDup(out, *out_len);
    stbds_arrfree(out);
    return result;
}

static bool Mapper_FeedLineAsIs(MapperMap *map, const char *line, size_t len);

static bool Mapper_FeedLine(MapperMap *map, const char *line, size_t len)
{
    size_t hidden_len = 0;
    char *hidden = map->player_name != NULL ? Mapper_HideName(map->player_name, line, len, &hidden_len) : NULL;
    bool ok = hidden != NULL ? Mapper_FeedLineAsIs(map, hidden, hidden_len) : Mapper_FeedLineAsIs(map, line, len);
    free(hidden);
    return ok;
}

static bool Mapper_FeedLineAsIs(MapperMap *map, const char *line, size_t len)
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
    map->time_ms = GenPop_ParseTime(Json_Get(&msg, "time"), NULL, 0);

    jmp_buf jump;
    jmp_buf *saved = gen_pop.jump;
    gen_pop.jump = &jump;
    if (Json_StrEq(Json_Get(&msg, "hook"), "player_pos") || Json_StrEq(Json_Get(&msg, "hook"), "mapper")) {
        if (setjmp(jump) == 0) {
            Mapper_FeedOwnLine(map, &msg);
        } else {
            ++map->bad_lines;
        }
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
            gen_pop.jump = saved;
            JsonArena_Free(&arena);
            ++map->bad_lines;
            return false;
        }
        for (size_t idx = 0; idx < v.n; ++idx) {
            v.v[idx] = Json_Get(&fields->items[idx], "v");
        }
        int64_t id = header->is_int ? header->i : (int64_t)header->d;
        if (!from_client && id == 381 && v.n >= 1 && v.v[0] != NULL && v.v[0]->type == JsonType_String &&
            v.v[0]->len != 0) { // INSTANCE_LOAD_PLAYER_NAME
            char *name = NULL;
            Json_WriteString(&name, v.v[0]->str, v.v[0]->len);
            // Without the quotes. The message of a later instance of the same
            // character was already hidden by Mapper_FeedLine: the name it
            // holds is MAPPER_PLAYER_NAME and the one kept stays.
            size_t name_len = stbds_arrlenu(name) - 2;
            if (name_len != strlen(MAPPER_PLAYER_NAME) || memcmp(name + 1, MAPPER_PLAYER_NAME, name_len) != 0) {
                free(map->player_name);
                map->player_name = Mapper_StrDup(name + 1, name_len);
            }
            stbds_arrfree(name);
        }
        // Each one on its own so a message one of them can't read still
        // reaches the others.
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
        if (setjmp(jump) == 0) {
            Mapper_FeedRecorders(map, from_client, id, &v);
        } else {
            ++map->bad_lines;
        }
    }
    gen_pop.jump = saved;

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
    return map->pop.changes + map->npc_changes + map->cins.changes + map->quests.changes + map->skills.changes +
        map->mobs.changes + map->world.changes;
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
        // The story is written by hand (see GmStory.h).
        manifest.story_json = map->base->story_json;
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

static void Mapper_WriteDialog(char **out, const MapperDialog *dialog, bool first)
{
    Json_Appendf(out, "%s\n        {\"after\": \"0x%08X\", ", first ? "" : ",", dialog->after);
    if (dialog->signpost) {
        Json_Appendf(out, "\"signpost\": true, ");
    }
    Json_Appendf(out, "\"body\": ");
    GmManifest_WriteText(out, dialog->body, dialog->n_body);
    Json_Appendf(out, ", \"buttons\": [");
    for (size_t idx = 0; idx < stbds_arrlenu(dialog->buttons); ++idx) {
        const MapperButton *button = &dialog->buttons[idx];
        Json_Appendf(out, "%s{\"icon\": %u, \"dialog_id\": \"0x%08X\", \"skill_id\": \"0x%08X\", \"label\": ",
            idx ? ", " : "", button->icon, button->dialog_id, button->skill_id);
        GmManifest_WriteText(out, button->label, button->n_label);
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "],\n          \"quest_logs\": [");
    const MapperQuest *const *logs = (const MapperQuest *const *)dialog->logs;
    size_t n_logs = stbds_arrlenu(dialog->logs);
    // A dialog being received only has the log it's received with.
    if (n_logs == 0 && dialog->draft_log != NULL) {
        logs = (const MapperQuest *const *)&dialog->draft_log;
        n_logs = 1;
    }
    for (size_t idx = 0; idx < n_logs; ++idx) {
        Json_Appendf(out, "%s", idx ? ", " : "");
        Mapper_WriteQuests(out, logs[idx]);
    }
    Json_Appendf(out, "]}");
}

static int Mapper_CompareKeys(const void *left, const void *right)
{
    int64_t a = *(const int64_t *)left, b = *(const int64_t *)right;
    return (a > b) - (a < b);
}

// The keys of the NPCs (or the gadgets when `gadgets`) of `map->npcs` that have
// something to write, sorted.
static int64_t* Mapper_NpcKeys(MapperMap *map, bool gadgets)
{
    int64_t *keys = NULL;
    for (size_t idx = 0; idx < stbds_hmlenu(map->npcs); ++idx) {
        int64_t key = map->npcs[idx].key;
        GenPopAgent *agent = GenPop_FindAgent(&map->pop, key);
        if (agent == NULL) {
            continue;
        }
        uint32_t base = GenPop_U32(agent->create, 1) >> 28;
        bool npc = base == GEN_POP_NPC_BASE;
        // Players (their own speech for example) are neither.
        if (npc == gadgets || base == GEN_POP_PLAYER_BASE) {
            continue;
        }
        const MapperNpc *rec = &map->npcs[idx].value;
        bool draft = map->has_draft && map->draft_npc == key;
        if (stbds_arrlenu(rec->dialogs) != 0 || draft || rec->has_marker || rec->merchant || rec->weaponsmith ||
            stbds_arrlenu(rec->speech) != 0 || stbds_arrlenu(rec->talks) != 0 || stbds_arrlenu(rec->choices) != 0 ||
            stbds_arrlenu(rec->quotes) != 0 || stbds_arrlenu(rec->trades) != 0 || stbds_arrlenu(rec->markers) != 0 ||
            rec->opened != 0 || (gadgets && rec->interacted)) {
            stbds_arrput(keys, key);
        }
    }
    if (stbds_arrlenu(keys) > 1) {
        qsort(keys, stbds_arrlenu(keys), sizeof(*keys), Mapper_CompareKeys);
    }
    return keys;
}

// What an NPC or a gadget showed and what the player's actions with it
// caused: the members both files have.
static void Mapper_WriteInteractions(MapperMap *map, char **out, int64_t key, const MapperNpc *npc)
{
    bool draft = map->has_draft && map->draft_npc == key && !Mapper_HasDialog(npc, &map->draft);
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
    if (stbds_arrlenu(npc->talks) != 0) {
        Json_Appendf(out, ",\n      \"on_talk\": ");
        Mapper_WriteOutcomes(out, npc->talks, "      ");
    }
    if (stbds_arrlenu(npc->choices) != 0) {
        Json_Appendf(out, ",\n      \"choices\": [");
        for (size_t jdx = 0; jdx < stbds_arrlenu(npc->choices); ++jdx) {
            Json_Appendf(out, "%s\n        {\"dialog_id\": \"0x%08X\", \"outcomes\": ", jdx ? "," : "", npc->choices[jdx].dialog_id);
            Mapper_WriteOutcomes(out, npc->choices[jdx].outcomes, "        ");
            stbds_arrput(*out, '}');
        }
        Json_Appendf(out, "\n      ]");
    }
}

// `<map id>.npcs.json`: every NPC that showed a dialog, a quest marker, a
// merchant or weaponsmith window, said something or whose dialog choices did
// something. The strings are encoded like in the manifest. `after` is the
// dialog id the player picked to get the dialog (0 when talking to the NPC).
// `quest_logs` holds the quest logs the dialog was seen with. `picked` holds
// the dialog ids the player picked. `on_talk` and `choices` hold what the
// server sent back after talking to it and after each choice. Items are
// written with the keys of the manifest's items.
static void Mapper_WriteNpcs(MapperMap *map, char **out, void ***allocs)
{
    GenPopCollector *pop = &map->pop;
    int64_t *keys = Mapper_NpcKeys(map, false);

    Json_Appendf(out, "{\n  \"format\": 2,\n  \"map_id\": %u,\n  \"npcs\": [", (unsigned)map->map_id);
    size_t written = 0;
    for (size_t idx = 0; idx < stbds_arrlenu(keys); ++idx) {
        const MapperNpc *npc = Mapper_FindNpc(map, keys[idx]);
        GenPopAgent *agent = GenPop_FindAgent(pop, keys[idx]);
        uint32_t model_id = GenPop_U32(agent->create, 1);
        GmPos pos = GenPop_AgentPos(agent);
        Json_Appendf(out, "%s\n    {\"npc_id\": %u", written++ ? "," : "", model_id & 0x0FFFFFFF);
        char *name = Mapper_AgentName(&pop->trace, agent);
        if (name != NULL) {
            Json_Appendf(out, ", \"name_text\": ");
            MapperText_AppendJsonString(out, name);
            free(name);
        }
        Json_Appendf(out, ", \"model_id\": \"0x%08X\", \"position\": ", model_id);
        GmManifest_WritePos(out, pos);
        if (npc->has_marker) {
            Json_Appendf(out, ", \"quest_marker\": %u", npc->marker);
        }
        if (stbds_arrlenu(npc->markers) != 0) {
            Json_Appendf(out, ",\n      \"marker_changes\": [");
            for (size_t jdx = 0; jdx < stbds_arrlenu(npc->markers); ++jdx) {
                const MapperMarkerChange *change = &npc->markers[jdx];
                Json_Appendf(out, "%s{\"marker\": ", jdx ? ", " : "");
                if (change->marker >= 0) {
                    Json_Appendf(out, "%" PRId64, change->marker);
                } else {
                    Json_Appendf(out, "null");
                }
                Json_Appendf(out, ", \"after_dialog\": \"0x%08X\", \"quests\": ", change->after_dialog);
                Mapper_WriteQuests(out, change->quests);
                stbds_arrput(*out, '}');
            }
            stbds_arrput(*out, ']');
        }
        if (stbds_arrlenu(npc->speech) != 0) {
            Json_Appendf(out, ",\n      \"speech\": [");
            for (size_t jdx = 0; jdx < stbds_arrlenu(npc->speech); ++jdx) {
                const MapperSeenMsg *speech = &npc->speech[jdx];
                Json_Appendf(out, "%s\n        {\"name\": \"%s\", \"seen\": %u, \"fields\": %s}", jdx ? "," : "",
                    Mapper_MsgName(false, speech->header), speech->seen, speech->fields);
            }
            Json_Appendf(out, "\n      ]");
        }
        Mapper_WriteInteractions(map, out, keys[idx], npc);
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
        if (stbds_arrlenu(npc->quotes) != 0) {
            Json_Appendf(out, ",\n      \"quotes\": [");
            for (size_t jdx = 0; jdx < stbds_arrlenu(npc->quotes); ++jdx) {
                const MapperQuote *quote = &npc->quotes[jdx];
                Json_Appendf(out, "%s\n        {\"price\": %u, \"seen\": %u, \"request\": %s, \"item\": %s}", jdx ? "," : "",
                    quote->price, quote->seen, quote->request, quote->item != NULL ? quote->item : "null");
            }
            Json_Appendf(out, "\n      ]");
        }
        if (stbds_arrlenu(npc->trades) != 0) {
            Json_Appendf(out, ",\n      \"trades\": [");
            for (size_t jdx = 0; jdx < stbds_arrlenu(npc->trades); ++jdx) {
                Json_Appendf(out, "%s\n        {\"request\": %s, \"messages\": ", jdx ? "," : "", npc->trades[jdx].request);
                Mapper_WriteMsgs(out, npc->trades[jdx].msgs, "        ");
                stbds_arrput(*out, '}');
            }
            Json_Appendf(out, "\n      ]");
        }
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s]\n}\n", written ? "\n  " : "");
    stbds_arrfree(keys);
}

// `<map id>.world.json`. See the top of the file and MapperWorld.c.
static void Mapper_WriteWorld(MapperMap *map, char **out)
{
    GenPopTrace *trace = &map->pop.trace;
    Json_Appendf(out, "{\n  \"format\": 1,\n  \"map_id\": %u,\n  \"spawn_points\": [", (unsigned)map->map_id);
    for (size_t idx = 0; idx < stbds_arrlenu(trace->spawn_points); ++idx) {
        const GenPopSpawn *spawn = &trace->spawn_points[idx];
        GmPos pos = {0};
        pos.v2 = GenPop_Vec2(GenPop_Field(spawn->fields, 1));
        pos.plane = (uint16_t)GenPop_Int(spawn->fields, 2);
        Json_Appendf(out, "%s\n    {\"from_map_id\": %u, \"map_file_id\": %u, \"pos\": ", idx ? "," : "",
            spawn->from_map_id, GenPop_U32(spawn->fields, 0));
        GmManifest_WritePos(out, pos);
        Json_Appendf(out, ", \"heading\": %u", GenPop_U32(spawn->fields, 3));
        if (spawn->fields->n > 4 && GenPop_IsNumber(spawn->fields->v[4])) {
            Json_Appendf(out, ", \"cinematic_flag\": %u", GenPop_U32(spawn->fields, 4));
        }
        Json_Appendf(out, ", \"seen\": %u}", spawn->seen);
    }
    Json_Appendf(out, "%s]", stbds_arrlenu(trace->spawn_points) ? "\n  " : "");
    MapperWorld_Write(out, &map->world);

    Json_Appendf(out, ",\n  \"map_object_changes\": [");
    for (size_t idx = 0; idx < stbds_arrlenu(trace->object_changes); ++idx) {
        const GenPopObjectChange *change = &trace->object_changes[idx];
        char *fields = Mapper_FieldsJson(change->fields);
        Json_Appendf(out, "%s\n    {\"name\": \"%s\", \"header\": %u, \"visit\": %" PRId64 ", \"ms_after_load\": %" PRId64 ", \"fields\": %s}",
            idx ? "," : "", Mapper_MsgName(false, change->header), (unsigned)change->header, change->instance,
            change->ms_after_load, fields);
        free(fields);
    }
    Json_Appendf(out, "%s],\n  \"gadgets\": [", stbds_arrlenu(trace->object_changes) ? "\n  " : "");

    // The gadgets the player used and the chests with what came out of them.
    int64_t *keys = Mapper_NpcKeys(map, true);
    for (size_t idx = 0; idx < stbds_arrlenu(map->world.chests); ++idx) {
        bool found = false;
        for (size_t jdx = 0; jdx < stbds_arrlenu(keys) && !found; ++jdx) {
            found = keys[jdx] == map->world.chests[idx].key;
        }
        if (!found && GenPop_FindAgent(&map->pop, map->world.chests[idx].key) != NULL) {
            stbds_arrput(keys, map->world.chests[idx].key);
        }
    }
    for (size_t idx = 0; idx < stbds_arrlenu(keys); ++idx) {
        GenPopAgent *agent = GenPop_FindAgent(&map->pop, keys[idx]);
        const MapperNpc *npc = Mapper_FindNpc(map, keys[idx]);
        Json_Appendf(out, "%s\n    {\"model_id\": \"0x%08X\", \"agent_type\": %u, \"position\": ", idx ? "," : "",
            GenPop_U32(agent->create, 1), GenPop_U32(agent->create, 2));
        GmManifest_WritePos(out, GenPop_AgentPos(agent));
        if (npc != NULL) {
            Json_Appendf(out, ", \"used\": %s, \"opened\": %u", npc->interacted ? "true" : "false", npc->opened);
            Mapper_WriteInteractions(map, out, keys[idx], npc);
        }
        for (size_t jdx = 0; jdx < stbds_arrlenu(map->world.chests); ++jdx) {
            if (map->world.chests[jdx].key == keys[idx]) {
                Json_Appendf(out, ",\n      \"drops\": ");
                MapperWorld_WriteDrops(out, map->world.chests[jdx].drops, "      ");
            }
        }
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s]\n}\n", stbds_arrlenu(keys) ? "\n  " : "");
    stbds_arrfree(keys);
}

// Writes `<map id><suffix>`. Returns non-zero with the reason in `map->error`.
static int Mapper_SaveFile(MapperMap *map, const char *dir, const char *suffix, char **out)
{
    char path[1024];
    Mapper_MapPath(dir, map->map_id, suffix, path, sizeof(path));
    if (Mapper_WriteFile(path, *out, stbds_arrlenu(*out)) != 0) {
        stbsp_snprintf(map->error, sizeof(map->error), "Couldn't write '%s'", path);
        stbds_arrsetlen(*out, 0);
        return ERR_UNSUCCESSFUL;
    }
    stbds_arrsetlen(*out, 0);
    return 0;
}

// Writes the files of `map` (see the top of the file). Returns non-zero with
// the reason in `map->error`.
static int Mapper_SaveMap(MapperMap *map, const char *dir, uint64_t now_ms)
{
    map->error[0] = 0;
    if (MapperArchive_Flush(&map->archive) != 0) {
        stbsp_snprintf(map->error, sizeof(map->error), "Couldn't add the messages to '%s'", map->archive.path);
    }
    if (map->base_invalid) {
        return ERR_UNSUCCESSFUL;
    }

    void **allocs = NULL;
    char *out = NULL;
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

    if (map->error[0] == 0) {
        Mapper_WriteManifest(map, &out, &allocs);
    }
    if (map->error[0] == 0) {
        Mapper_SaveFile(map, dir, ".json", &out);
    }
    if (map->error[0] == 0) {
        Mapper_WriteNpcs(map, &out, &allocs);
        Mapper_SaveFile(map, dir, ".npcs.json", &out);
    }
    if (map->error[0] == 0) {
        Mapper_WriteWorld(map, &out);
        Mapper_SaveFile(map, dir, ".world.json", &out);
    }
    if (map->error[0] == 0) {
        MapperMobs_Write(&out, &map->mobs, &map->pop, map->map_id);
        Mapper_SaveFile(map, dir, ".mobs.json", &out);
    }
    if (map->error[0] == 0 && stbds_arrlenu(map->quests.list) != 0) {
        MapperQuests_Write(&out, &map->quests, map->map_id);
        Mapper_SaveFile(map, dir, ".quests.json", &out);
    }
    if (map->error[0] == 0 && stbds_arrlenu(map->skills.list) != 0) {
        MapperSkills_Write(&out, &map->skills, map->map_id);
        Mapper_SaveFile(map, dir, ".skills.json", &out);
    }
    if (map->error[0] == 0 && stbds_arrlenu(map->cins.done) != 0) {
        MapperCin_Write(&out, &map->cins, map->map_id);
        Mapper_SaveFile(map, dir, ".cinematics.json", &out);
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

static void Mapper_FeedArchivedLine(const char *line, size_t len, void *param)
{
    Mapper_FeedLine(param, line, len);
}

// Reads what the archive has of `map_id` and opens its file of this session
// (g_MapperSession) to add the new messages unless `read_only`.
static MapperMap* Mapper_LoadMap(uint32_t map_id, const char *dir, bool read_only)
{
    MapperMap *map = calloc(1, sizeof(*map));
    if (map == NULL) {
        return NULL;
    }
    map->map_id = map_id;
    GenPop_Init(&map->pop, map_id);
    MapperCin_Init(&map->cins);
    MapperWorld_Init(&map->world);
    map->draft_npc = -1;
    map->talking_to = -1;
    map->window_owner = -1;
    map->open_npc = -1;
    map->time_ms = -1;
    map->pos_kept_ms = -1;
    Mapper_LoadBase(map, dir);
    if (map->base != NULL && map->base->name[0] != 0) {
        Mapper_DisplayName(map->base->name, map->name, sizeof(map->name));
    } else {
        Mapper_MapName(map_id, map->name, sizeof(map->name));
    }

    // A replay writes its file again so what an earlier run wrote isn't read.
    // What this run wrote is.
    bool skip = g_MapperSessionTruncate && !MapperArchive_WrittenThisRun(map_id, g_MapperSession);
    MapperArchive_ReadMap(dir, map_id, skip ? g_MapperSession : NULL, Mapper_FeedArchivedLine, map);
    Mapper_FinishDialog(map);
    Mapper_CommitEffects(map);
    // Nothing new until a message comes.
    map->saved_changes = Mapper_Changes(map);
    if (!read_only && MapperArchive_OpenWriter(&map->archive, dir, map_id, g_MapperSession, g_MapperSessionTruncate) != 0) {
        stbsp_snprintf(map->error, sizeof(map->error), "Couldn't create the archive folder of map %u", (unsigned)map_id);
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
        // Nothing the player can do about them. `gen-map-population` prints them.
        if (warnings[idx].kind == GenPopWarning_Props || warnings[idx].kind == GenPopWarning_IdTaken) {
            continue;
        }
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
        info->quests = (uint32_t)stbds_arrlenu(map->quests.list);
        info->skills = (uint32_t)stbds_arrlenu(map->skills.list);
        info->spawn_points = (uint32_t)stbds_arrlenu(pop->trace.spawn_points);
        info->exits = (uint32_t)stbds_arrlenu(map->world.exits);
        info->object_changes = (uint32_t)stbds_arrlenu(pop->trace.object_changes);
        for (size_t idx = 0; idx < stbds_hmlenu(map->mobs.mobs); ++idx) {
            const MapperMob *mob = &map->mobs.mobs[idx].value;
            ++info->mobs;
            info->deaths += mob->deaths;
            for (size_t jdx = 0; jdx < stbds_arrlenu(mob->drops); ++jdx) {
                info->drops += mob->drops[jdx].count;
            }
            bool engaged = false;
            for (size_t jdx = 0; jdx < stbds_arrlenu(mob->visits); ++jdx) {
                engaged = engaged || mob->visits[jdx].engaged;
            }
            info->engaged += engaged ? 1 : 0;
        }
        for (size_t idx = 0; idx < stbds_hmlenu(pop->trace.agents); ++idx) {
            info->spawned += pop->trace.agents[idx].value.spawned ? 1 : 0;
        }
        for (size_t idx = 0; idx < stbds_hmlenu(map->npcs); ++idx) {
            GenPopAgent *agent = GenPop_FindAgent(pop, map->npcs[idx].key);
            bool gadget = agent != NULL && (GenPop_U32(agent->create, 1) >> 28) != GEN_POP_NPC_BASE;
            info->gadgets_used += gadget && map->npcs[idx].value.interacted ? 1 : 0;
        }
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
            // What the cinematic left can't be talked to: the player is sent on.
            if (!map->played && stbds_arrlenu(map->cins.done) != 0) {
                continue;
            }
            uint32_t npc_id = model_id & 0x0FFFFFFF;
            GmPos pos = GenPop_AgentPos(agent);
            const MapperNpc *npc = Mapper_FindNpc(map, key);
            bool talked = npc != NULL && Mapper_Talked(npc);
            // "Kormir (NPC 4916)" or "NPC 4916"
            char label[160];
            Mapper_NpcLabel(&pop->trace, agent, npc_id, label, sizeof(label));
            if (npc != NULL && npc->has_marker && stbds_arrlenu(npc->dialogs) == 0) {
                Mapper_AddNeed(&needs, map, MapperNeed_QuestGiver, &pos,
                    "Talk to %s. It has a quest marker and its dialog wasn't seen.", label);
            } else if (npc != NULL && npc->merchant && !npc->has_stock) {
                Mapper_AddNeed(&needs, map, MapperNeed_Merchant, &pos,
                    "Talk to merchant %s again. Its window opened without its stock.", label);
            } else if (!talked && GenPop_U32(agent->create, 11) == MAPPER_TEAM_NONCOMBATANT) {
                Mapper_AddNeed(&needs, map, MapperNeed_Npc, &pos,
                    "Talk to %s. It may be a merchant or have a dialog.", label);
            }
            if (npc != NULL) {
                uint32_t unpicked = Mapper_UnpickedChoices(npc);
                if (unpicked != 0) {
                    Mapper_AddNeed(&needs, map, MapperNeed_DialogChoice, &pos,
                        "%s has %u dialog choice%s that %s picked.", label, unpicked, unpicked == 1 ? "" : "s",
                        unpicked == 1 ? "wasn't" : "weren't");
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
