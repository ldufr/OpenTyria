#pragma once

// ---------------------------------------------------------------------------
// The manifests built into the executable.

#if !PLATFORM_WINDOWS
// Each file followed by a 0 between two labels so its size is known.
# define GM_MAP_MANIFEST_INCBIN(map_id)                              \
    ".balign 16\n"                                                   \
    "GmMapManifest" #map_id ":\n"                                    \
    ".incbin \"" GM_MAP_MANIFESTS_SRC_DIR "/" #map_id ".json\"\n"    \
    "GmMapManifest" #map_id "_End:\n"                                \
    ".byte 0\n"
__asm__(
    ".pushsection .rodata\n"
    GM_MAP_MANIFESTS(GM_MAP_MANIFEST_INCBIN)
    ".popsection\n");
# define GM_MAP_MANIFEST_EXTERN(map_id)                                                   \
    extern const char GmMapManifest##map_id[] __attribute__((visibility("hidden")));     \
    extern const char GmMapManifest##map_id##_End[] __attribute__((visibility("hidden")));
GM_MAP_MANIFESTS(GM_MAP_MANIFEST_EXTERN)
# define GM_MAP_MANIFEST_ENTRY(map_id) { map_id, GmMapManifest##map_id, GmMapManifest##map_id##_End },
#else
# define GM_MAP_MANIFEST_ENTRY(map_id) { map_id },
#endif

typedef struct GmEmbeddedMapManifest {
    uint32_t    map_id;
#if !PLATFORM_WINDOWS
    const char *start;
    const char *end;
#endif
} GmEmbeddedMapManifest;

static const GmEmbeddedMapManifest GmMapManifest_Embedded[] = {
    GM_MAP_MANIFESTS(GM_MAP_MANIFEST_ENTRY)
};

bool GmMapManifest_GetEmbedded(uint32_t map_id, slice_uint8_t *result)
{
    for (size_t idx = 0; idx < ARRAY_SIZE(GmMapManifest_Embedded); ++idx) {
        if (GmMapManifest_Embedded[idx].map_id != map_id) {
            continue;
        }
#if PLATFORM_WINDOWS
        HRSRC res = FindResourceA(NULL, MAKEINTRESOURCEA(GM_MAP_MANIFEST_RES_BASE + map_id), MAKEINTRESOURCEA(10) /* RT_RCDATA */);
        HGLOBAL loaded = res ? LoadResource(NULL, res) : NULL;
        const uint8_t *data = loaded ? (const uint8_t *)LockResource(loaded) : NULL;
        if (data == NULL) {
            return false;
        }
        result->ptr = (uint8_t *)data;
        result->len = SizeofResource(NULL, res);
#else
        result->ptr = (uint8_t *)GmMapManifest_Embedded[idx].start;
        result->len = (size_t)(GmMapManifest_Embedded[idx].end - GmMapManifest_Embedded[idx].start);
#endif
        return true;
    }
    return false;
}

size_t GmMapManifest_ListEmbedded(uint32_t *result, size_t max)
{
    size_t count = 0;
    for (size_t idx = 0; idx < ARRAY_SIZE(GmMapManifest_Embedded) && count < max; ++idx) {
        result[count++] = GmMapManifest_Embedded[idx].map_id;
    }
    return count;
}

// ---------------------------------------------------------------------------
// Reading.

typedef struct GmManifestReader {
    GmMapManifest *manifest;
    char          *error;
    size_t         error_size;
    bool           failed;
} GmManifestReader;

static void GmManifest_Fail(GmManifestReader *r, const char *ctx, const char *key, const char *what)
{
    if (!r->failed) {
        if (ctx[0] == 0 && key[0] == 0) {
            stbsp_snprintf(r->error, (int)r->error_size, "%s", what);
        } else {
            stbsp_snprintf(r->error, (int)r->error_size, "%s%s%s: %s", ctx, ctx[0] && key[0] ? "." : "", key, what);
        }
        r->failed = true;
    }
}

static void* GmManifest_Alloc(GmManifestReader *r, size_t size)
{
    void *ptr = calloc(1, size != 0 ? size : 1);
    if (ptr == NULL) {
        GmManifest_Fail(r, "", "", "out of memory");
        return NULL;
    }
    stbds_arrput(r->manifest->allocs, ptr);
    return ptr;
}

// A number or a "0x..." string in [min, max].
static bool GmManifest_ToInt(const JsonValue *value, int64_t min, int64_t max, int64_t *result)
{
    int64_t number;
    if (value->type == JsonType_Number) {
        if (!value->is_int) {
            return false;
        }
        number = value->i;
    } else if (value->type == JsonType_String) {
        if (value->len < 3 || value->len > 18 || value->str[0] != '0' || (value->str[1] | 0x20) != 'x') {
            return false;
        }
        uint64_t bits = 0;
        for (size_t idx = 2; idx < value->len; ++idx) {
            int digit = value->str[idx] < 0x80 ? Json_HexDigit((char)value->str[idx]) : -1;
            if (digit < 0) {
                return false;
            }
            bits = (bits << 4) | (uint64_t)digit;
        }
        if (bits > (uint64_t)INT64_MAX) {
            return false;
        }
        number = (int64_t)bits;
    } else {
        return false;
    }
    if (number < min || max < number) {
        return false;
    }
    *result = number;
    return true;
}

// The value of `key` or `def` when it's left out. Negative numbers are kept as
// their two's complement for 32 bits fields.
static uint32_t GmManifest_Uint(GmManifestReader *r, const JsonValue *obj, const char *ctx, const char *key, uint32_t max, uint32_t def)
{
    const JsonValue *value = Json_Get(obj, key);
    if (value == NULL) {
        return def;
    }
    int64_t min = max == UINT32_MAX ? INT32_MIN : 0;
    int64_t number;
    if (!GmManifest_ToInt(value, min, max, &number)) {
        GmManifest_Fail(r, ctx, key, "expected an integer in range");
        return def;
    }
    return (uint32_t)number;
}

static float GmManifest_ToFloat(GmManifestReader *r, const JsonValue *value, const char *ctx, const char *key)
{
    if (value == NULL || value->type != JsonType_Number) {
        GmManifest_Fail(r, ctx, key, "expected a number");
        return 0.f;
    }
    return value->is_int ? (float)value->i : (float)value->d;
}

static float GmManifest_Float(GmManifestReader *r, const JsonValue *obj, const char *ctx, const char *key, float def)
{
    const JsonValue *value = Json_Get(obj, key);
    return value == NULL ? def : GmManifest_ToFloat(r, value, ctx, key);
}

static bool GmManifest_Bool(GmManifestReader *r, const JsonValue *obj, const char *ctx, const char *key)
{
    const JsonValue *value = Json_Get(obj, key);
    if (value == NULL) {
        return false;
    }
    if (value->type != JsonType_Bool) {
        GmManifest_Fail(r, ctx, key, "expected true or false");
        return false;
    }
    return value->boolean;
}

// An array that may be left out. NULL when it's left out or isn't an array.
static const JsonValue* GmManifest_Array(GmManifestReader *r, const JsonValue *obj, const char *ctx, const char *key, size_t max)
{
    const JsonValue *value = Json_Get(obj, key);
    if (value == NULL) {
        return NULL;
    }
    if (value->type != JsonType_Array) {
        GmManifest_Fail(r, ctx, key, "expected an array");
        return NULL;
    }
    if (value->count > max) {
        GmManifest_Fail(r, ctx, key, "has too many elements");
        return NULL;
    }
    return value;
}

// An encoded string: the array of its code units.
static const uint16_t* GmManifest_Text(GmManifestReader *r, const JsonValue *obj, const char *ctx, const char *key, size_t max, uint32_t *count)
{
    *count = 0;
    const JsonValue *array = GmManifest_Array(r, obj, ctx, key, max);
    if (array == NULL) {
        return NULL;
    }
    uint16_t *text = GmManifest_Alloc(r, array->count * sizeof(*text));
    if (text == NULL) {
        return NULL;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        int64_t unit;
        if (!GmManifest_ToInt(&array->items[idx], 0, UINT16_MAX, &unit)) {
            GmManifest_Fail(r, ctx, key, "expected UTF-16 code units");
            return NULL;
        }
        text[idx] = (uint16_t)unit;
    }
    *count = (uint32_t)array->count;
    return text;
}

static const uint8_t* GmManifest_Hex(GmManifestReader *r, const JsonValue *value, const char *ctx, const char *key, size_t *len)
{
    *len = 0;
    if (value == NULL || value->type != JsonType_String || value->len % 2 != 0) {
        GmManifest_Fail(r, ctx, key, "expected a hex string");
        return NULL;
    }
    uint8_t *data = GmManifest_Alloc(r, value->len / 2);
    if (data == NULL) {
        return NULL;
    }
    for (size_t idx = 0; idx < value->len; idx += 2) {
        int hi = value->str[idx] < 0x80 ? Json_HexDigit((char)value->str[idx]) : -1;
        int lo = value->str[idx + 1] < 0x80 ? Json_HexDigit((char)value->str[idx + 1]) : -1;
        if (hi < 0 || lo < 0) {
            GmManifest_Fail(r, ctx, key, "expected a hex string");
            return NULL;
        }
        data[idx / 2] = (uint8_t)(hi * 16 + lo);
    }
    *len = value->len / 2;
    return data;
}

// [x, y] or [x, y, plane]
static GmPos GmManifest_Pos(GmManifestReader *r, const JsonValue *obj, const char *ctx, const char *key)
{
    GmPos pos = {0};
    const JsonValue *value = Json_Get(obj, key);
    if (value == NULL || value->type != JsonType_Array || value->count < 2 || value->count > 3) {
        GmManifest_Fail(r, ctx, key, "expected [x, y] or [x, y, plane]");
        return pos;
    }
    pos.x = GmManifest_ToFloat(r, &value->items[0], ctx, key);
    pos.y = GmManifest_ToFloat(r, &value->items[1], ctx, key);
    int64_t plane = 0;
    if (value->count == 3 && !GmManifest_ToInt(&value->items[2], 0, UINT16_MAX, &plane)) {
        GmManifest_Fail(r, ctx, key, "expected the plane as an integer");
    }
    pos.plane = (uint16_t)plane;
    return pos;
}

static Vec2f GmManifest_Vec2(GmManifestReader *r, const JsonValue *obj, const char *ctx, const char *key)
{
    Vec2f vec = {0};
    const JsonValue *value = Json_Get(obj, key);
    if (value == NULL) {
        return vec;
    }
    if (value->type != JsonType_Array || value->count != 2) {
        GmManifest_Fail(r, ctx, key, "expected [x, y]");
        return vec;
    }
    vec.x = GmManifest_ToFloat(r, &value->items[0], ctx, key);
    vec.y = GmManifest_ToFloat(r, &value->items[1], ctx, key);
    return vec;
}

static uint32_t GmManifest_SpawnPoints(GmManifestReader *r, const JsonValue *obj, const char *key, GmSpawnPoint *result)
{
    const JsonValue *array = GmManifest_Array(r, obj, "", key, GM_MAP_CONFIG_MAX_SPAWNPOINTS);
    if (array == NULL) {
        return 0;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[64];
        stbsp_snprintf(ctx, sizeof(ctx), "%s[%zu]", key, idx);
        result[idx].pos = GmManifest_Pos(r, &array->items[idx], ctx, "pos");
        result[idx].heading = (uint8_t)GmManifest_Uint(r, &array->items[idx], ctx, "heading", UINT8_MAX, 0);
    }
    return (uint32_t)array->count;
}

static void GmManifest_ReadCinematic(GmManifestReader *r, const JsonValue *obj, GmCinematic *cinematic)
{
    const char *ctx = "first_entry_cinematic";
    cinematic->script = GmManifest_Hex(r, Json_Get(obj, "script"), ctx, "script", &cinematic->script_size);
    cinematic->duration_ms = GmManifest_Uint(r, obj, ctx, "duration_ms", UINT32_MAX, 0);
    if (Json_Get(obj, "end_position") != NULL) {
        cinematic->has_end_position = true;
        cinematic->end_position = GmManifest_Pos(r, obj, ctx, "end_position");
        cinematic->end_direction = GmManifest_Vec2(r, obj, ctx, "end_direction");
    }

    const JsonValue *texts = GmManifest_Array(r, obj, ctx, "texts", 64);
    if (texts == NULL) {
        return;
    }
    GmCinematicText *lines = GmManifest_Alloc(r, texts->count * sizeof(*lines));
    if (lines == NULL) {
        return;
    }
    for (size_t idx = 0; idx < texts->count; ++idx) {
        char item_ctx[64];
        stbsp_snprintf(item_ctx, sizeof(item_ctx), "%s.texts[%zu]", ctx, idx);
        const JsonValue *text = &texts->items[idx];
        lines[idx].line = GmManifest_Uint(r, text, item_ctx, "line", UINT32_MAX, 0);
        lines[idx].speaker_model_id = GmManifest_Uint(r, text, item_ctx, "speaker_model_id", UINT32_MAX, 0);
        lines[idx].text = GmManifest_Text(r, text, item_ctx, "text", ARRAY_SIZE(((GameSrv_CinematicText *)0)->text), &lines[idx].n_text);
    }
    cinematic->texts = lines;
    cinematic->n_texts = texts->count;
}

static void GmManifest_ReadNpcs(GmManifestReader *r, const JsonValue *obj, GmMapPopulation *population)
{
    const JsonValue *array = GmManifest_Array(r, obj, "population", "npcs", 65536);
    if (array == NULL) {
        return;
    }
    GmNpcTemplate *npcs = GmManifest_Alloc(r, array->count * sizeof(*npcs));
    if (npcs == NULL) {
        return;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[64];
        stbsp_snprintf(ctx, sizeof(ctx), "population.npcs[%zu]", idx);
        const JsonValue *src = &array->items[idx];
        GmNpcTemplate *npc = &npcs[idx];
        npc->npc_id = GmManifest_Uint(r, src, ctx, "npc_id", 0x0FFFFFFF, 0);
        npc->file_id = GmManifest_Uint(r, src, ctx, "file_id", UINT32_MAX, 0);
        npc->h0008 = GmManifest_Uint(r, src, ctx, "h0008", UINT32_MAX, 0);
        npc->scale = GmManifest_Uint(r, src, ctx, "scale", UINT32_MAX, 0);
        npc->h0010 = GmManifest_Uint(r, src, ctx, "h0010", UINT32_MAX, 0);
        npc->flags = GmManifest_Uint(r, src, ctx, "flags", UINT32_MAX, 0);
        npc->profession = (uint8_t)GmManifest_Uint(r, src, ctx, "profession", UINT8_MAX, 0);
        npc->level = (uint8_t)GmManifest_Uint(r, src, ctx, "level", UINT8_MAX, 0);
        npc->name = GmManifest_Text(r, src, ctx, "name", ARRAY_SIZE(((GameSrv_NpcUpdateProperties *)0)->name), &npc->n_name);
        size_t max_files = min_size_t(GM_NPC_MAX_MODEL_FILES, ARRAY_SIZE(((GameSrv_NpcUpdateModel *)0)->files));
        const JsonValue *files = GmManifest_Array(r, src, ctx, "model_files", max_files);
        if (files != NULL) {
            npc->has_model = true;
            npc->n_model_files = (uint32_t)files->count;
            for (size_t jdx = 0; jdx < files->count; ++jdx) {
                int64_t file_id;
                if (!GmManifest_ToInt(&files->items[jdx], 0, UINT32_MAX, &file_id)) {
                    GmManifest_Fail(r, ctx, "model_files", "expected file ids");
                }
                npc->model_files[jdx] = (uint32_t)file_id;
            }
        }
    }
    population->npcs = npcs;
    population->n_npcs = array->count;
}

static void GmManifest_ReadGadgets(GmManifestReader *r, const JsonValue *obj, GmMapPopulation *population)
{
    const JsonValue *array = GmManifest_Array(r, obj, "population", "gadgets", 65536);
    if (array == NULL) {
        return;
    }
    GmGadgetTemplate *gadgets = GmManifest_Alloc(r, array->count * sizeof(*gadgets));
    if (gadgets == NULL) {
        return;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[64];
        stbsp_snprintf(ctx, sizeof(ctx), "population.gadgets[%zu]", idx);
        const JsonValue *src = &array->items[idx];
        GmGadgetTemplate *gadget = &gadgets[idx];
        gadget->model_id = GmManifest_Uint(r, src, ctx, "model_id", UINT32_MAX, 0);
        const JsonValue *info = Json_Get(src, "info");
        if (info != NULL) {
            stbsp_snprintf(ctx, sizeof(ctx), "population.gadgets[%zu].info", idx);
            gadget->has_info = true;
            gadget->h1 = GmManifest_Uint(r, info, ctx, "h1", UINT32_MAX, 0);
            gadget->h2 = GmManifest_Uint(r, info, ctx, "h2", UINT32_MAX, 0);
            gadget->h3 = (uint8_t)GmManifest_Uint(r, info, ctx, "h3", UINT8_MAX, 0);
            gadget->name = GmManifest_Text(r, info, ctx, "name", ARRAY_SIZE(((GameSrv_GadgetInfo *)0)->name), &gadget->n_name);
        }
    }
    population->gadgets = gadgets;
    population->n_gadgets = array->count;
}

static void GmManifest_ReadItems(GmManifestReader *r, const JsonValue *obj, GmMapPopulation *population)
{
    const JsonValue *array = GmManifest_Array(r, obj, "population", "items", 65536);
    if (array == NULL) {
        return;
    }
    GmMapItem *items = GmManifest_Alloc(r, array->count * sizeof(*items));
    if (items == NULL) {
        return;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[64];
        stbsp_snprintf(ctx, sizeof(ctx), "population.items[%zu]", idx);
        const JsonValue *src = &array->items[idx];
        GmMapItem *item = &items[idx];
        if (Json_Get(src, "id") == NULL || Json_Get(src, "id")->type != JsonType_String) {
            GmManifest_Fail(r, ctx, "id", "expected a string");
        }
        item->file_id = GmManifest_Uint(r, src, ctx, "file_id", UINT32_MAX, 0);
        item->item_type = (uint8_t)GmManifest_Uint(r, src, ctx, "item_type", UINT8_MAX, 0);
        item->dye_tint = (uint8_t)GmManifest_Uint(r, src, ctx, "dye_tint", UINT8_MAX, 0);
        item->dye_colors = (uint16_t)GmManifest_Uint(r, src, ctx, "dye_colors", UINT16_MAX, 0);
        item->materials = (uint16_t)GmManifest_Uint(r, src, ctx, "materials", UINT16_MAX, 0);
        item->unk1 = (uint8_t)GmManifest_Uint(r, src, ctx, "unk1", UINT8_MAX, 0);
        item->flags = GmManifest_Uint(r, src, ctx, "flags", UINT32_MAX, 0);
        item->value = GmManifest_Uint(r, src, ctx, "value", UINT32_MAX, 0);
        item->model_id = GmManifest_Uint(r, src, ctx, "model_id", UINT32_MAX, 0);
        item->quantity = GmManifest_Uint(r, src, ctx, "quantity", UINT32_MAX, 0);
        if (Json_Get(src, "profession") != NULL) {
            item->has_profession = true;
            item->profession = (uint8_t)GmManifest_Uint(r, src, ctx, "profession", UINT8_MAX, 0);
        }
        item->name = GmManifest_Text(r, src, ctx, "name", ARRAY_SIZE(((GmItem *)0)->name.data), &item->n_name);
        const JsonValue *mods = GmManifest_Array(r, src, ctx, "modifiers", ARRAY_SIZE(((GmItem *)0)->modifiers.data));
        if (mods != NULL) {
            uint32_t *values = GmManifest_Alloc(r, mods->count * sizeof(*values));
            if (values == NULL) {
                return;
            }
            for (size_t jdx = 0; jdx < mods->count; ++jdx) {
                int64_t mod;
                if (!GmManifest_ToInt(&mods->items[jdx], INT32_MIN, UINT32_MAX, &mod)) {
                    GmManifest_Fail(r, ctx, "modifiers", "expected integers");
                }
                values[jdx] = (uint32_t)mod;
            }
            item->modifiers = values;
            item->n_modifiers = (uint32_t)mods->count;
        }
    }
    population->items = items;
    population->n_items = array->count;
}

// The index of the item `key` names or -1 for null or when it's left out.
static int32_t GmManifest_ItemRef(GmManifestReader *r, const JsonValue *weapons, const JsonValue *items, const char *ctx, const char *key)
{
    const JsonValue *ref = Json_Get(weapons, key);
    if (ref == NULL || ref->type == JsonType_Null) {
        return -1;
    }
    for (size_t idx = 0; items != NULL && idx < items->count; ++idx) {
        const JsonValue *id = Json_Get(&items->items[idx], "id");
        if (id != NULL && Json_Equal(id, ref)) {
            return (int32_t)idx;
        }
    }
    GmManifest_Fail(r, ctx, key, "names no item of population.items");
    return -1;
}

static uint32_t GmManifest_Props(GmManifestReader *r, const JsonValue *src, const char *ctx, const char *key, GmMapAgentProp *props)
{
    const JsonValue *array = GmManifest_Array(r, src, ctx, key, GM_MAP_AGENT_MAX_PROPS);
    if (array == NULL) {
        return 0;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        const JsonValue *pair = &array->items[idx];
        int64_t id, value;
        if (pair->type != JsonType_Array || pair->count != 2 ||
            !GmManifest_ToInt(&pair->items[0], 0, UINT32_MAX, &id) ||
            !GmManifest_ToInt(&pair->items[1], INT32_MIN, UINT32_MAX, &value)) {
            GmManifest_Fail(r, ctx, key, "expected [id, value] pairs");
            return 0;
        }
        props[idx].prop_id = (uint32_t)id;
        props[idx].value = (uint32_t)value;
    }
    return (uint32_t)array->count;
}

static void GmManifest_ReadAgents(GmManifestReader *r, const JsonValue *obj, GmMapPopulation *population)
{
    const JsonValue *array = GmManifest_Array(r, obj, "population", "agents", 65536);
    if (array == NULL) {
        return;
    }
    const JsonValue *items = Json_Get(obj, "items");
    GmMapAgent *agents = GmManifest_Alloc(r, array->count * sizeof(*agents));
    if (agents == NULL) {
        return;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[64];
        stbsp_snprintf(ctx, sizeof(ctx), "population.agents[%zu]", idx);
        const JsonValue *src = &array->items[idx];
        GmMapAgent *agent = &agents[idx];
        agent->model_id = GmManifest_Uint(r, src, ctx, "model_id", UINT32_MAX, 0);
        agent->agent_type = (uint8_t)GmManifest_Uint(r, src, ctx, "agent_type", UINT8_MAX, 0);
        agent->h000B = (uint8_t)GmManifest_Uint(r, src, ctx, "h000B", UINT8_MAX, 0);
        agent->position = GmManifest_Pos(r, src, ctx, "position");
        agent->direction = GmManifest_Vec2(r, src, ctx, "direction");
        agent->h001E = (uint8_t)GmManifest_Uint(r, src, ctx, "h001E", UINT8_MAX, 0);
        agent->speed_base = GmManifest_Float(r, src, ctx, "speed_base", 0.f);
        agent->h0023 = GmManifest_Float(r, src, ctx, "h0023", 0.f);
        agent->h0027 = GmManifest_Uint(r, src, ctx, "h0027", UINT32_MAX, 0);
        agent->team_token = GmManifest_Uint(r, src, ctx, "team_token", UINT32_MAX, 0);
        agent->h003F = GmManifest_Uint(r, src, ctx, "h003F", UINT32_MAX, 0);
        if (Json_Get(src, "effects") != NULL) {
            agent->has_effects = true;
            agent->effects = GmManifest_Uint(r, src, ctx, "effects", UINT32_MAX, 0);
        }
        agent->name = GmManifest_Text(r, src, ctx, "name", ARRAY_SIZE(((GameSrv_AgentUpdateNpcName *)0)->name), &agent->n_name);
        if (Json_Get(src, "scale") != NULL) {
            agent->has_scale = true;
            agent->scale = GmManifest_Uint(r, src, ctx, "scale", UINT32_MAX, 0);
        }
        agent->leadhand = -1;
        agent->offhand = -1;
        const JsonValue *weapons = Json_Get(src, "weapons");
        if (weapons != NULL) {
            if (weapons->type != JsonType_Object) {
                GmManifest_Fail(r, ctx, "weapons", "expected an object");
            }
            agent->has_weapons = true;
            agent->leadhand = GmManifest_ItemRef(r, weapons, items, ctx, "lead");
            agent->offhand = GmManifest_ItemRef(r, weapons, items, ctx, "off");
        }
        if (Json_Get(src, "h277") != NULL) {
            agent->has_h277 = true;
            agent->h277 = GmManifest_Uint(r, src, ctx, "h277", UINT32_MAX, 0);
        }
        agent->n_int_props = GmManifest_Props(r, src, ctx, "int_props", agent->int_props);
        agent->n_float_props = GmManifest_Props(r, src, ctx, "float_props", agent->float_props);

        // The client crashes on a gadget whose model wasn't declared.
        if (agent->agent_type == AgentType_Gadget) {
            bool declared = false;
            for (size_t jdx = 0; jdx < population->n_gadgets; ++jdx) {
                declared |= population->gadgets[jdx].model_id == agent->model_id;
            }
            if (!declared) {
                GmManifest_Fail(r, ctx, "model_id", "is a gadget model missing from population.gadgets");
            }
        }
    }
    population->agents = agents;
    population->n_agents = array->count;
}

static void GmManifest_ReadMapObjects(GmManifestReader *r, const JsonValue *obj, GmMapPopulation *population)
{
    const JsonValue *array = GmManifest_Array(r, obj, "population", "map_objects", 65536);
    if (array == NULL) {
        return;
    }
    GmMapObjectUpdate *objects = GmManifest_Alloc(r, array->count * sizeof(*objects));
    if (objects == NULL) {
        return;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[64];
        stbsp_snprintf(ctx, sizeof(ctx), "population.map_objects[%zu]", idx);
        const JsonValue *src = &array->items[idx];
        GmMapObjectUpdate *object = &objects[idx];
        object->header = (uint16_t)GmManifest_Uint(r, src, ctx, "header", UINT16_MAX, 0);
        if (object->header != 270 && object->header != 273) {
            GmManifest_Fail(r, ctx, "header", "must be 270 or 273");
        }
        object->object_id = (uint16_t)GmManifest_Uint(r, src, ctx, "object_id", UINT16_MAX, 0);
        object->value1 = GmManifest_Uint(r, src, ctx, "value1", UINT32_MAX, 0);
        object->value2 = GmManifest_Uint(r, src, ctx, "value2", UINT32_MAX, 0);
    }
    population->map_objects = objects;
    population->n_map_objects = array->count;
}

static void GmManifest_ReadPopulation(GmManifestReader *r, const JsonValue *obj, GmMapPopulation *population)
{
    if (obj->type != JsonType_Object) {
        GmManifest_Fail(r, "", "population", "expected an object");
        return;
    }
    GmManifest_ReadNpcs(r, obj, population);
    GmManifest_ReadGadgets(r, obj, population);
    GmManifest_ReadItems(r, obj, population);
    // After the gadgets and items they refer to.
    GmManifest_ReadAgents(r, obj, population);
    GmManifest_ReadMapObjects(r, obj, population);

    const JsonValue *manifest = GmManifest_Array(r, obj, "population", "instance_manifest", 2);
    if (manifest != NULL) {
        for (size_t phase = 0; phase < manifest->count; ++phase) {
            size_t len;
            const uint8_t *data = GmManifest_Hex(r, &manifest->items[phase], "population", "instance_manifest", &len);
            population->manifest[phase].ptr = (uint8_t *)data;
            population->manifest[phase].len = len;
        }
    }
}

void GmMapManifest_Free(GmMapManifest *manifest)
{
    if (manifest == NULL) {
        return;
    }
    for (size_t idx = 0; idx < stbds_arrlenu(manifest->allocs); ++idx) {
        free(manifest->allocs[idx]);
    }
    stbds_arrfree(manifest->allocs);
    free(manifest);
}

int GmMapManifest_Parse(const char *json, size_t len, GmMapManifest **result, char *error, size_t error_size)
{
    error[0] = 0;
    if (len > GM_MAP_MANIFEST_MAX_SIZE) {
        stbsp_snprintf(error, (int)error_size, "the file is larger than %d bytes", GM_MAP_MANIFEST_MAX_SIZE);
        return ERR_UNSUCCESSFUL;
    }

    GmMapManifest *manifest;
    if ((manifest = calloc(1, sizeof(*manifest))) == NULL) {
        stbsp_snprintf(error, (int)error_size, "out of memory");
        return ERR_OUT_OF_MEMORY;
    }

    JsonArena arena = {0};
    JsonValue doc;
    GmManifestReader r = { manifest, error, error_size, false };
    if (!Json_Parse(json, len, &arena, &doc) || doc.type != JsonType_Object) {
        GmManifest_Fail(&r, "", "", "invalid JSON");
    }

    if (!r.failed && GmManifest_Uint(&r, &doc, "", "format", UINT32_MAX, 0) != GM_MAP_MANIFEST_FORMAT) {
        GmManifest_Fail(&r, "", "format", "unsupported format");
    }

    GmMapConfig *config = &manifest->config;
    if (!r.failed) {
        uint32_t map_id = GmManifest_Uint(&r, &doc, "", "map_id", UINT32_MAX, 0);
        if (!r.failed && MapId_FromInt((int)map_id, &config->map_id) != 0) {
            GmManifest_Fail(&r, "", "map_id", "isn't a known map");
        }
        const JsonValue *name = Json_Get(&doc, "name");
        if (name != NULL && name->type == JsonType_String) {
            size_t count = min_size_t(name->len, sizeof(manifest->name) - 1);
            for (size_t idx = 0; idx < count; ++idx) {
                manifest->name[idx] = name->str[idx] < 0x80 ? (char)name->str[idx] : '?';
            }
        }
        config->map_file_id = GmManifest_Uint(&r, &doc, "", "map_file_id", UINT32_MAX, 0);
        config->is_explorable = GmManifest_Bool(&r, &doc, "", "is_explorable");
        config->n_spawnpoints = GmManifest_SpawnPoints(&r, &doc, "spawnpoints", config->spawnpoints);
        config->n_first_entry_spawnpoints = GmManifest_SpawnPoints(&r, &doc, "first_entry_spawnpoints", config->first_entry_spawnpoints);

        const JsonValue *cinematic = Json_Get(&doc, "first_entry_cinematic");
        if (cinematic != NULL && cinematic->type != JsonType_Null) {
            if (cinematic->type != JsonType_Object) {
                GmManifest_Fail(&r, "", "first_entry_cinematic", "expected an object");
            } else {
                GmManifest_ReadCinematic(&r, cinematic, &manifest->cinematic);
                config->first_entry_cinematic = &manifest->cinematic;
            }
        }

        const JsonValue *population = Json_Get(&doc, "population");
        if (population != NULL && population->type != JsonType_Null) {
            GmManifest_ReadPopulation(&r, population, &manifest->population);
            config->population = &manifest->population;
        }
    }

    JsonArena_Free(&arena);
    if (r.failed) {
        GmMapManifest_Free(manifest);
        return ERR_UNSUCCESSFUL;
    }
    *result = manifest;
    return 0;
}

// ---------------------------------------------------------------------------
// Writing. One line per spawn point, NPC, gadget, item and agent so a diff
// shows what changed.

static void GmManifest_WriteText(char **out, const uint16_t *text, size_t count)
{
    stbds_arrput(*out, '[');
    for (size_t idx = 0; idx < count; ++idx) {
        Json_Appendf(out, "%s%u", idx ? "," : "", (unsigned)text[idx]);
    }
    stbds_arrput(*out, ']');
}

static void GmManifest_WriteHex(char **out, const uint8_t *data, size_t len)
{
    stbds_arrput(*out, '"');
    for (size_t idx = 0; idx < len; ++idx) {
        Json_Appendf(out, "%02X", data[idx]);
    }
    stbds_arrput(*out, '"');
}

// A float32 with as many digits as it takes to read it back exactly.
static void GmManifest_WriteFloat(char **out, float value)
{
    Json_Appendf(out, "%.9g", (double)value);
}

static void GmManifest_WritePos(char **out, GmPos pos)
{
    stbds_arrput(*out, '[');
    GmManifest_WriteFloat(out, pos.x);
    stbds_arrput(*out, ',');
    GmManifest_WriteFloat(out, pos.y);
    Json_Appendf(out, ",%u]", (unsigned)pos.plane);
}

static void GmManifest_WriteVec2(char **out, Vec2f vec)
{
    stbds_arrput(*out, '[');
    GmManifest_WriteFloat(out, vec.x);
    stbds_arrput(*out, ',');
    GmManifest_WriteFloat(out, vec.y);
    stbds_arrput(*out, ']');
}

static void GmManifest_WriteSpawnPoints(char **out, const char *key, const GmSpawnPoint *spawns, uint32_t count)
{
    Json_Appendf(out, ",\n  \"%s\": [", key);
    for (uint32_t idx = 0; idx < count; ++idx) {
        Json_Appendf(out, "%s\n    {\"pos\": ", idx ? "," : "");
        GmManifest_WritePos(out, spawns[idx].pos);
        Json_Appendf(out, ", \"heading\": %u}", (unsigned)spawns[idx].heading);
    }
    Json_Appendf(out, "%s]", count ? "\n  " : "");
}

static void GmManifest_WriteProps(char **out, const char *key, const GmMapAgentProp *props, uint32_t count, bool hex)
{
    if (count == 0) {
        return;
    }
    Json_Appendf(out, ", \"%s\": [", key);
    for (uint32_t idx = 0; idx < count; ++idx) {
        if (hex) {
            Json_Appendf(out, "%s[%u, \"0x%08X\"]", idx ? ", " : "", props[idx].prop_id, props[idx].value);
        } else {
            Json_Appendf(out, "%s[%u, %d]", idx ? ", " : "", props[idx].prop_id, (int32_t)props[idx].value);
        }
    }
    stbds_arrput(*out, ']');
}

static void GmManifest_WritePopulation(char **out, const GmMapPopulation *population)
{
    Json_Appendf(out, ",\n  \"population\": {\n    \"npcs\": [");
    for (size_t idx = 0; idx < population->n_npcs; ++idx) {
        const GmNpcTemplate *npc = &population->npcs[idx];
        Json_Appendf(out, "%s\n      {\"npc_id\": %u, \"file_id\": %u, \"h0008\": %u, \"scale\": \"0x%08X\", \"h0010\": %u, "
            "\"flags\": \"0x%X\", \"profession\": %u, \"level\": %u, \"name\": ",
            idx ? "," : "", npc->npc_id, npc->file_id, npc->h0008, npc->scale, npc->h0010, npc->flags,
            (unsigned)npc->profession, (unsigned)npc->level);
        GmManifest_WriteText(out, npc->name, npc->n_name);
        if (npc->has_model) {
            Json_Appendf(out, ", \"model_files\": [");
            for (uint32_t jdx = 0; jdx < npc->n_model_files; ++jdx) {
                Json_Appendf(out, "%s%u", jdx ? ", " : "", npc->model_files[jdx]);
            }
            stbds_arrput(*out, ']');
        }
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s],\n    \"gadgets\": [", population->n_npcs ? "\n    " : "");
    for (size_t idx = 0; idx < population->n_gadgets; ++idx) {
        const GmGadgetTemplate *gadget = &population->gadgets[idx];
        Json_Appendf(out, "%s\n      {\"model_id\": %u", idx ? "," : "", gadget->model_id);
        if (gadget->has_info) {
            Json_Appendf(out, ", \"info\": {\"h1\": %u, \"h2\": %u, \"h3\": %u, \"name\": ", gadget->h1, gadget->h2, (unsigned)gadget->h3);
            GmManifest_WriteText(out, gadget->name, gadget->n_name);
            stbds_arrput(*out, '}');
        }
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s],\n    \"items\": [", population->n_gadgets ? "\n    " : "");
    for (size_t idx = 0; idx < population->n_items; ++idx) {
        const GmMapItem *item = &population->items[idx];
        Json_Appendf(out, "%s\n      {\"id\": \"i%zu\", \"file_id\": %u, \"item_type\": %u, \"dye_tint\": %u, \"dye_colors\": %u, "
            "\"materials\": %u, \"unk1\": %u, \"flags\": \"0x%08X\", \"value\": %u, \"model_id\": %u, \"quantity\": %u",
            idx ? "," : "", idx, item->file_id, (unsigned)item->item_type, (unsigned)item->dye_tint, (unsigned)item->dye_colors,
            (unsigned)item->materials, (unsigned)item->unk1, item->flags, item->value, item->model_id, item->quantity);
        if (item->has_profession) {
            Json_Appendf(out, ", \"profession\": %u", (unsigned)item->profession);
        }
        Json_Appendf(out, ", \"name\": ");
        GmManifest_WriteText(out, item->name, item->n_name);
        if (item->n_modifiers != 0) {
            Json_Appendf(out, ", \"modifiers\": [");
            for (uint32_t jdx = 0; jdx < item->n_modifiers; ++jdx) {
                Json_Appendf(out, "%s\"0x%08X\"", jdx ? ", " : "", item->modifiers[jdx]);
            }
            stbds_arrput(*out, ']');
        }
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s],\n    \"agents\": [", population->n_items ? "\n    " : "");
    for (size_t idx = 0; idx < population->n_agents; ++idx) {
        const GmMapAgent *agent = &population->agents[idx];
        Json_Appendf(out, "%s\n      {\"model_id\": \"0x%08X\", \"agent_type\": %u, \"h000B\": %u, \"position\": ",
            idx ? "," : "", agent->model_id, (unsigned)agent->agent_type, (unsigned)agent->h000B);
        GmManifest_WritePos(out, agent->position);
        Json_Appendf(out, ", \"direction\": ");
        GmManifest_WriteVec2(out, agent->direction);
        Json_Appendf(out, ", \"h001E\": %u, \"speed_base\": ", (unsigned)agent->h001E);
        GmManifest_WriteFloat(out, agent->speed_base);
        Json_Appendf(out, ", \"h0023\": ");
        GmManifest_WriteFloat(out, agent->h0023);
        Json_Appendf(out, ", \"h0027\": \"0x%08X\", \"team_token\": \"0x%08X\", \"h003F\": %u",
            agent->h0027, agent->team_token, agent->h003F);
        if (agent->has_effects) {
            Json_Appendf(out, ", \"effects\": \"0x%X\"", agent->effects);
        }
        if (agent->n_name != 0) {
            Json_Appendf(out, ", \"name\": ");
            GmManifest_WriteText(out, agent->name, agent->n_name);
        }
        if (agent->has_scale) {
            Json_Appendf(out, ", \"scale\": \"0x%08X\"", agent->scale);
        }
        if (agent->has_weapons) {
            Json_Appendf(out, ", \"weapons\": {\"lead\": ");
            if (agent->leadhand >= 0) {
                Json_Appendf(out, "\"i%d\"", agent->leadhand);
            } else {
                Json_Appendf(out, "null");
            }
            Json_Appendf(out, ", \"off\": ");
            if (agent->offhand >= 0) {
                Json_Appendf(out, "\"i%d\"", agent->offhand);
            } else {
                Json_Appendf(out, "null");
            }
            stbds_arrput(*out, '}');
        }
        if (agent->has_h277) {
            Json_Appendf(out, ", \"h277\": %u", agent->h277);
        }
        GmManifest_WriteProps(out, "int_props", agent->int_props, agent->n_int_props, false);
        GmManifest_WriteProps(out, "float_props", agent->float_props, agent->n_float_props, true);
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s],\n    \"map_objects\": [", population->n_agents ? "\n    " : "");
    for (size_t idx = 0; idx < population->n_map_objects; ++idx) {
        const GmMapObjectUpdate *object = &population->map_objects[idx];
        Json_Appendf(out, "%s\n      {\"header\": %u, \"object_id\": %u, \"value1\": %u, \"value2\": %u}",
            idx ? "," : "", (unsigned)object->header, (unsigned)object->object_id, object->value1, object->value2);
    }
    Json_Appendf(out, "%s]", population->n_map_objects ? "\n    " : "");
    if (population->manifest[0].len != 0 || population->manifest[1].len != 0) {
        Json_Appendf(out, ",\n    \"instance_manifest\": [\n      ");
        GmManifest_WriteHex(out, population->manifest[0].ptr, population->manifest[0].len);
        Json_Appendf(out, ",\n      ");
        GmManifest_WriteHex(out, population->manifest[1].ptr, population->manifest[1].len);
        Json_Appendf(out, "\n    ]");
    }
    Json_Appendf(out, "\n  }");
}

void GmMapManifest_Write(char **out, const GmMapManifest *manifest)
{
    const GmMapConfig *config = &manifest->config;
    Json_Appendf(out, "{\n  \"format\": %d,\n  \"map_id\": %u", GM_MAP_MANIFEST_FORMAT, (unsigned)config->map_id);
    if (manifest->name[0] != 0) {
        uint16_t name[ARRAY_SIZE(manifest->name)];
        size_t len = strlen(manifest->name);
        for (size_t idx = 0; idx < len; ++idx) {
            name[idx] = (uint8_t)manifest->name[idx];
        }
        Json_Appendf(out, ",\n  \"name\": ");
        Json_WriteString(out, name, len);
    }
    Json_Appendf(out, ",\n  \"map_file_id\": %u,\n  \"is_explorable\": %s", config->map_file_id, config->is_explorable ? "true" : "false");
    GmManifest_WriteSpawnPoints(out, "spawnpoints", config->spawnpoints, config->n_spawnpoints);
    if (config->n_first_entry_spawnpoints != 0) {
        GmManifest_WriteSpawnPoints(out, "first_entry_spawnpoints", config->first_entry_spawnpoints, config->n_first_entry_spawnpoints);
    }

    const GmCinematic *cinematic = config->first_entry_cinematic;
    if (cinematic != NULL) {
        Json_Appendf(out, ",\n  \"first_entry_cinematic\": {\n    \"duration_ms\": %u", cinematic->duration_ms);
        if (cinematic->has_end_position) {
            Json_Appendf(out, ",\n    \"end_position\": ");
            GmManifest_WritePos(out, cinematic->end_position);
            Json_Appendf(out, ",\n    \"end_direction\": ");
            GmManifest_WriteVec2(out, cinematic->end_direction);
        }
        Json_Appendf(out, ",\n    \"texts\": [");
        for (size_t idx = 0; idx < cinematic->n_texts; ++idx) {
            const GmCinematicText *text = &cinematic->texts[idx];
            Json_Appendf(out, "%s\n      {\"line\": %u, \"speaker_model_id\": \"0x%08X\", \"text\": ",
                idx ? "," : "", text->line, text->speaker_model_id);
            GmManifest_WriteText(out, text->text, text->n_text);
            stbds_arrput(*out, '}');
        }
        Json_Appendf(out, "%s],\n    \"script\": ", cinematic->n_texts ? "\n    " : "");
        GmManifest_WriteHex(out, cinematic->script, cinematic->script_size);
        Json_Appendf(out, "\n  }");
    }

    if (config->population != NULL) {
        GmManifest_WritePopulation(out, config->population);
    }
    Json_Appendf(out, "\n}\n");
}

// ---------------------------------------------------------------------------
// Loading for a server.

void GmMapManifest_HostedPath(uint32_t map_id, char *result, size_t size)
{
    const char *sep = PLATFORM_WINDOWS ? "\\" : "/";
    stbsp_snprintf(result, (int)size, "%s%shosted%s%u.json", Db_AppDataFolder(), sep, sep, (unsigned)map_id);
}

// ERR_UNSUCCESSFUL when the file doesn't exist. `*exists` tells it apart from
// a file that couldn't be read.
static int GmMapManifest_ReadFile(const char *path, array_uint8_t *result, bool *exists)
{
    FILE *file;
    *exists = false;
    if ((file = fopen(path, "rb")) == NULL) {
        return ERR_UNSUCCESSFUL;
    }
    *exists = true;

    int ret = 0;
    uint8_t buffer[64 * 1024];
    size_t count;
    while ((count = fread(buffer, 1, sizeof(buffer), file)) != 0) {
        if (result->len + count > GM_MAP_MANIFEST_MAX_SIZE) {
            ret = ERR_UNSUCCESSFUL;
            break;
        }
        uint8_t *dst;
        if ((dst = array_push(result, count)) == NULL) {
            ret = ERR_OUT_OF_MEMORY;
            break;
        }
        memcpy(dst, buffer, count);
    }
    if (ferror(file)) {
        ret = ERR_UNSUCCESSFUL;
    }
    fclose(file);
    return ret;
}

int GmMapManifest_Load(uint32_t map_id, GmMapManifest **result)
{
    char error[256];
    char path[1024];
    GmMapManifest_HostedPath(map_id, path, sizeof(path));

    bool exists;
    array_uint8_t content = {0};
    int err = GmMapManifest_ReadFile(path, &content, &exists);
    if (exists) {
        if (err != 0) {
            log_error("Couldn't read the hosted map '%s', using the built-in one", path);
        } else if ((err = GmMapManifest_Parse((const char *)content.ptr, content.len, result, error, sizeof(error))) != 0) {
            log_error("The hosted map '%s' is invalid (%s), using the built-in one", path, error);
        } else if ((uint32_t)(*result)->config.map_id != map_id) {
            log_error("The hosted map '%s' is for map %u, using the built-in one", path, (unsigned)(*result)->config.map_id);
            GmMapManifest_Free(*result);
            *result = NULL;
        } else {
            log_info("Map %u uses the hosted map '%s'", (unsigned)map_id, path);
            array_free(&content);
            return 0;
        }
    }
    array_free(&content);

    slice_uint8_t embedded;
    if (!GmMapManifest_GetEmbedded(map_id, &embedded)) {
        return ERR_UNSUCCESSFUL;
    }
    if ((err = GmMapManifest_Parse((const char *)embedded.ptr, embedded.len, result, error, sizeof(error))) != 0) {
        log_error("The built-in map %u is invalid: %s", (unsigned)map_id, error);
        return err;
    }
    return 0;
}
