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
        result[idx].map_object = (uint16_t)GmManifest_Uint(r, &array->items[idx], ctx, "map_object", UINT16_MAX, 0);
    }
    return (uint32_t)array->count;
}

static uint32_t GmManifest_Doors(GmManifestReader *r, const JsonValue *obj, GmDoor *result)
{
    const JsonValue *array = GmManifest_Array(r, obj, "", "doors", GM_MAP_CONFIG_MAX_DOORS);
    if (array == NULL) {
        return 0;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[64];
        stbsp_snprintf(ctx, sizeof(ctx), "doors[%zu]", idx);
        result[idx].map_object = (uint16_t)GmManifest_Uint(r, &array->items[idx], ctx, "map_object", UINT16_MAX, 0);
        result[idx].plane = (uint16_t)GmManifest_Uint(r, &array->items[idx], ctx, "plane", UINT16_MAX, 0);
    }
    return (uint32_t)array->count;
}

static void GmManifest_ReadCinematic(GmManifestReader *r, const JsonValue *obj, const char *ctx, GmCinematic *cinematic)
{
    cinematic->script = GmManifest_Hex(r, Json_Get(obj, "script"), ctx, "script", &cinematic->script_size);
    cinematic->duration_ms = GmManifest_Uint(r, obj, ctx, "duration_ms", UINT32_MAX, 0);
    cinematic->shown_map_id = GmManifest_Uint(r, obj, ctx, "shown_map_id", UINT16_MAX, 0);
    cinematic->start_ms = GmManifest_Uint(r, obj, ctx, "start_ms", UINT32_MAX, 0);
    cinematic->then_transfer_to = GmManifest_Uint(r, obj, ctx, "then_transfer_to", UINT16_MAX, 0);
    cinematic->camera_agent_id = GmManifest_Uint(r, obj, ctx, "camera_agent_id", UINT32_MAX, 0);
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

// The index of the item `ref` names or -1 for null or NULL.
static int32_t GmManifest_ItemIndex(GmManifestReader *r, const JsonValue *ref, const JsonValue *items, const char *ctx, const char *key)
{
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

// The index of the item `key` names or -1 for null or when it's left out.
static int32_t GmManifest_ItemRef(GmManifestReader *r, const JsonValue *weapons, const JsonValue *items, const char *ctx, const char *key)
{
    return GmManifest_ItemIndex(r, Json_Get(weapons, key), items, ctx, key);
}

// `chest`: {h277, drops: [item id or {item, profession}]}
static void GmManifest_ReadChest(GmManifestReader *r, const JsonValue *src, const JsonValue *items, const char *ctx, GmMapAgent *agent)
{
    const JsonValue *chest = Json_Get(src, "chest");
    if (chest == NULL) {
        return;
    }
    if (chest->type != JsonType_Object) {
        GmManifest_Fail(r, ctx, "chest", "expected an object");
        return;
    }
    char chest_ctx[96];
    stbsp_snprintf(chest_ctx, sizeof(chest_ctx), "%s.chest", ctx);
    agent->is_chest = true;
    agent->chest_h277 = GmManifest_Uint(r, chest, chest_ctx, "h277", UINT32_MAX, 0);
    const JsonValue *drops = GmManifest_Array(r, chest, chest_ctx, "drops", GM_MAP_AGENT_MAX_DROPS);
    for (size_t idx = 0; drops != NULL && idx < drops->count; ++idx) {
        const JsonValue *drop = &drops->items[idx];
        const JsonValue *ref = drop;
        uint32_t profession = 0;
        if (drop->type == JsonType_Object) {
            ref = Json_Get(drop, "item");
            profession = GmManifest_Uint(r, drop, chest_ctx, "profession", 15, 0);
        }
        int32_t item = GmManifest_ItemIndex(r, ref, items, chest_ctx, "drops");
        if (item >= 0) {
            agent->chest_drop_professions[agent->n_chest_drops] = (uint8_t)profession;
            agent->chest_drops[agent->n_chest_drops++] = item;
        }
    }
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
        agent->is_ally = GmManifest_Bool(r, src, ctx, "ally");
        if (Json_Get(src, "level") != NULL) {
            agent->has_level = true;
            agent->level = GmManifest_Uint(r, src, ctx, "level", UINT32_MAX, 0);
        }
        const JsonValue *profession = Json_Get(src, "profession");
        if (profession != NULL) {
            int64_t primary, secondary;
            if (profession->type != JsonType_Array || profession->count != 2 ||
                !GmManifest_ToInt(&profession->items[0], 0, UINT8_MAX, &primary) ||
                !GmManifest_ToInt(&profession->items[1], 0, UINT8_MAX, &secondary)) {
                GmManifest_Fail(r, ctx, "profession", "expected [primary, secondary]");
            } else {
                agent->has_profession = true;
                agent->primary = (uint8_t)primary;
                agent->secondary = (uint8_t)secondary;
            }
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
        GmManifest_ReadChest(r, src, items, ctx, agent);
        agent->n_int_props = GmManifest_Props(r, src, ctx, "int_props", agent->int_props);
        agent->n_float_props = GmManifest_Props(r, src, ctx, "float_props", agent->float_props);
        if (Json_Get(src, "rotation") != NULL) {
            agent->has_rotation = true;
            agent->rotation = GmManifest_Float(r, src, ctx, "rotation", 0.f);
        }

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
        object->agent = -1;
        if (Json_Get(src, "agent") != NULL) {
            uint32_t agent = GmManifest_Uint(r, src, ctx, "agent", UINT32_MAX, 0);
            if (population->n_agents <= agent) {
                GmManifest_Fail(r, ctx, "agent", "names no agent of population.agents");
            }
            object->agent = (int32_t)agent;
        }
    }
    population->map_objects = objects;
    population->n_map_objects = array->count;
}

// The `combat` of the NPC types: {health, attack_ms, damage: [min, max], xp,
// deaths, drops: [{item, count, owner, source}]}. It's read after the items
// its drops name.
static void GmManifest_ReadNpcCombat(GmManifestReader *r, const JsonValue *obj, GmMapPopulation *population)
{
    const JsonValue *array = Json_Get(obj, "npcs");
    const JsonValue *items = Json_Get(obj, "items");
    if (array == NULL || array->type != JsonType_Array || population->n_npcs != array->count) {
        return;
    }
    GmNpcTemplate *npcs = (GmNpcTemplate *)population->npcs;
    for (size_t idx = 0; idx < array->count; ++idx) {
        const JsonValue *combat = Json_Get(&array->items[idx], "combat");
        if (combat == NULL) {
            continue;
        }
        char ctx[80];
        stbsp_snprintf(ctx, sizeof(ctx), "population.npcs[%zu].combat", idx);
        if (combat->type != JsonType_Object) {
            GmManifest_Fail(r, ctx, "combat", "expected an object");
            continue;
        }
        GmNpcCombat *dst = &npcs[idx].combat;
        npcs[idx].has_combat = true;
        dst->health = GmManifest_Uint(r, combat, ctx, "health", UINT32_MAX, 0);
        dst->attack_ms = GmManifest_Uint(r, combat, ctx, "attack_ms", UINT32_MAX, 0);
        dst->xp = GmManifest_Uint(r, combat, ctx, "xp", UINT32_MAX, 0);
        dst->deaths = GmManifest_Uint(r, combat, ctx, "deaths", UINT32_MAX, 0);
        const JsonValue *damage = GmManifest_Array(r, combat, ctx, "damage", 2);
        if (damage != NULL && damage->count == 2) {
            int64_t low, high;
            if (!GmManifest_ToInt(&damage->items[0], 0, UINT32_MAX, &low) ||
                !GmManifest_ToInt(&damage->items[1], low, UINT32_MAX, &high))
            {
                GmManifest_Fail(r, ctx, "damage", "expected [min, max]");
            } else {
                dst->damage_min = (uint32_t)low;
                dst->damage_max = (uint32_t)high;
            }
        } else if (damage != NULL) {
            GmManifest_Fail(r, ctx, "damage", "expected [min, max]");
        }
        const JsonValue *drops = GmManifest_Array(r, combat, ctx, "drops", GM_NPC_MAX_DROPS);
        for (size_t jdx = 0; drops != NULL && jdx < drops->count; ++jdx) {
            const JsonValue *src = &drops->items[jdx];
            char drop_ctx[96];
            stbsp_snprintf(drop_ctx, sizeof(drop_ctx), "%s.drops[%zu]", ctx, jdx);
            int32_t item = GmManifest_ItemIndex(r, Json_Get(src, "item"), items, drop_ctx, "item");
            if (item < 0) {
                GmManifest_Fail(r, drop_ctx, "item", "expected an item");
                continue;
            }
            GmNpcDrop *drop = &dst->drops[dst->n_drops++];
            drop->item = item;
            drop->count = GmManifest_Uint(r, src, drop_ctx, "count", UINT32_MAX, 1);
            drop->owner = GmManifest_Bool(r, src, drop_ctx, "owner");
            drop->source = GmManifest_Bool(r, src, drop_ctx, "source");
        }
    }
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
    GmManifest_ReadNpcCombat(r, obj, population);
    // After the gadgets and items they refer to.
    GmManifest_ReadAgents(r, obj, population);
    GmManifest_ReadMapObjects(r, obj, population);
    population->n_before_player = population->n_agents;
    if (Json_Get(obj, "before_player") != NULL) {
        population->n_before_player = GmManifest_Uint(r, obj, "population", "before_player", (uint32_t)population->n_agents, 0);
    }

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

// ---------------------------------------------------------------------------
// The story (see GmStory.h).

static GmStoryText GmManifest_StoryText(GmManifestReader *r, const JsonValue *obj, const char *ctx, const char *key, size_t max)
{
    GmStoryText text = {0};
    text.text = GmManifest_Text(r, obj, ctx, key, max, &text.len);
    return text;
}

// A coordinate of a marker: a number or "inf".
static float GmManifest_MarkerCoord(GmManifestReader *r, const JsonValue *value, const char *ctx, const char *key)
{
    if (value->type == JsonType_String) {
        if (Json_StrEq(value, "inf")) {
            return INFINITY;
        }
        if (Json_StrEq(value, "-inf")) {
            return -INFINITY;
        }
    }
    return GmManifest_ToFloat(r, value, ctx, key);
}

static bool GmManifest_StoryMarker(GmManifestReader *r, const JsonValue *obj, const char *ctx, GmQuestMarker *marker)
{
    const JsonValue *value = Json_Get(obj, "marker");
    if (value == NULL) {
        return false;
    }
    char marker_ctx[96];
    stbsp_snprintf(marker_ctx, sizeof(marker_ctx), "%s.marker", ctx);
    const JsonValue *pos = Json_Get(value, "pos");
    if (value->type != JsonType_Object || pos == NULL || pos->type != JsonType_Array || pos->count != 2) {
        GmManifest_Fail(r, marker_ctx, "pos", "expected [x, y]");
        return false;
    }
    marker->pos.x = GmManifest_MarkerCoord(r, &pos->items[0], marker_ctx, "pos");
    marker->pos.y = GmManifest_MarkerCoord(r, &pos->items[1], marker_ctx, "pos");
    marker->plane = (uint16_t)GmManifest_Uint(r, value, marker_ctx, "plane", UINT16_MAX, 0);
    marker->map_id = (uint16_t)GmManifest_Uint(r, value, marker_ctx, "map_id", UINT16_MAX, 0);
    marker->has_agent = Json_Get(value, "agent") != NULL;
    marker->agent = marker->has_agent ? GmManifest_Uint(r, value, marker_ctx, "agent", INT32_MAX, 0) : 0;
    return true;
}

// A name of `flags` or `scripts`: ASCII letters, digits and underscores.
static char* GmManifest_StoryName(GmManifestReader *r, const JsonValue *value, const char *ctx, const char *key)
{
    if (value == NULL || value->type != JsonType_String || value->len == 0 || value->len > 64) {
        GmManifest_Fail(r, ctx, key, "expected a name");
        return NULL;
    }
    char *name = GmManifest_Alloc(r, value->len + 1);
    if (name == NULL) {
        return NULL;
    }
    for (size_t idx = 0; idx < value->len; ++idx) {
        uint16_t c = value->str[idx];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) {
            GmManifest_Fail(r, ctx, key, "expected a name");
            return NULL;
        }
        name[idx] = (char)c;
    }
    return name;
}

// The index of a flag of the story's `flags`.
static int32_t GmManifest_StoryFlag(GmManifestReader *r, const JsonValue *value, const char *ctx, const char *key)
{
    const GmStory *story = &r->manifest->story;
    for (uint32_t idx = 0; value != NULL && idx < story->n_flags; ++idx) {
        if (Json_StrEq(value, story->flags[idx])) {
            return (int32_t)idx;
        }
    }
    GmManifest_Fail(r, ctx, key, "names a flag the story doesn't have");
    return 0;
}

static uint32_t GmManifest_StoryScript(GmManifestReader *r, const JsonValue *value, const char *ctx, const char *key)
{
    const GmStory *story = &r->manifest->story;
    for (uint32_t idx = 0; value != NULL && idx < story->n_scripts; ++idx) {
        if (Json_StrEq(value, story->scripts[idx].name)) {
            return idx;
        }
    }
    GmManifest_Fail(r, ctx, key, "names a script the story doesn't have");
    return 0;
}

static const GmStoryCond* GmManifest_StoryConds(GmManifestReader *r, const JsonValue *obj, const char *ctx, uint32_t *count)
{
    *count = 0;
    const JsonValue *array = GmManifest_Array(r, obj, ctx, "when", 16);
    if (array == NULL) {
        return NULL;
    }
    GmStoryCond *conds = GmManifest_Alloc(r, array->count * sizeof(*conds));
    if (conds == NULL) {
        return NULL;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char cond_ctx[96];
        stbsp_snprintf(cond_ctx, sizeof(cond_ctx), "%s.when[%zu]", ctx, idx);
        const JsonValue *item = &array->items[idx];
        GmStoryCond *cond = &conds[idx];
        cond->flag = -1;
        const JsonValue *flag = Json_Get(item, "flag");
        if (flag != NULL) {
            cond->flag = GmManifest_StoryFlag(r, flag, cond_ctx, "flag");
            const JsonValue *set = Json_Get(item, "set");
            cond->flag_set = set == NULL || GmManifest_Bool(r, item, cond_ctx, "set");
            continue;
        }
        cond->quest_id = GmManifest_Uint(r, item, cond_ctx, "quest", UINT32_MAX, 0);
        const JsonValue *state = Json_Get(item, "state");
        if (state != NULL && Json_StrEq(state, "absent")) {
            cond->state = GmQuestState_Absent;
        } else if (state != NULL && Json_StrEq(state, "active")) {
            cond->state = GmQuestState_Active;
        } else if (state != NULL && Json_StrEq(state, "completed")) {
            cond->state = GmQuestState_Completed;
        } else {
            GmManifest_Fail(r, cond_ctx, "state", "expected \"absent\", \"active\" or \"completed\"");
        }
        cond->stage = Json_Get(item, "stage") != NULL ? (int32_t)GmManifest_Uint(r, item, cond_ctx, "stage", INT32_MAX, 0) : -1;
        cond->min_stage = (int32_t)GmManifest_Uint(r, item, cond_ctx, "min_stage", INT32_MAX, 0);
    }
    *count = (uint32_t)array->count;
    return conds;
}

static const GmStoryAction* GmManifest_StoryActions(GmManifestReader *r, const JsonValue *obj, const char *ctx, const char *key, uint32_t *count)
{
    *count = 0;
    const JsonValue *array = GmManifest_Array(r, obj, ctx, key, 64);
    if (array == NULL) {
        return NULL;
    }
    GmStoryAction *actions = GmManifest_Alloc(r, array->count * sizeof(*actions));
    if (actions == NULL) {
        return NULL;
    }

    static const struct {
        const char       *key;
        GmStoryActionType type;
    } kinds[] = {
        {"mission_stream_start", GmStoryAction_MissionStreamStart},
        {"objective_add", GmStoryAction_ObjectiveAdd},
        {"objective_complete", GmStoryAction_ObjectiveComplete},
        {"quest_add", GmStoryAction_QuestAdd},
        {"quest_stage", GmStoryAction_QuestStage},
        {"quest_complete", GmStoryAction_QuestComplete},
        {"chat", GmStoryAction_Chat},
        {"show_map", GmStoryAction_ShowMap},
        {"transfer", GmStoryAction_Transfer},
        {"script", GmStoryAction_Script},
        {"flag_set", GmStoryAction_FlagSet},
        {"flag_clear", GmStoryAction_FlagClear},
        {"prop", GmStoryAction_Prop},
        {"line", GmStoryAction_Line},
        {"speech", GmStoryAction_Speech},
        {"npc_chat", GmStoryAction_NpcChat},
        {"npc_name", GmStoryAction_NpcName},
        {"move", GmStoryAction_Move},
        {"rotate", GmStoryAction_Rotate},
        {"hint", GmStoryAction_Hint},
        {"unk146", GmStoryAction_Unk146},
        {"open", GmStoryAction_Open},
        {"skill", GmStoryAction_Skill},
        {"kill_player", GmStoryAction_KillPlayer},
        {"stop", GmStoryAction_Stop},
        {"quest_reward", GmStoryAction_QuestReward},
    };

    for (size_t idx = 0; idx < array->count; ++idx) {
        char action_ctx[96];
        stbsp_snprintf(action_ctx, sizeof(action_ctx), "%s.%s[%zu]", ctx, key, idx);
        const JsonValue *item = &array->items[idx];
        GmStoryAction *action = &actions[idx];
        // One action and the keys it may have with it.
        size_t kind = ARRAY_SIZE(kinds);
        size_t n_extra = 0;
        if (item->type == JsonType_Object) {
            n_extra = (Json_Get(item, "agent") != NULL) + (Json_Get(item, "type") != NULL);
            if (Json_Get(item, "skill") != NULL) {
                n_extra += (Json_Get(item, "slot") != NULL) + (Json_Get(item, "profession") != NULL);
            }
            if (Json_Get(item, "quest_reward") != NULL) {
                n_extra += Json_Get(item, "xp") != NULL;
            }
            for (kind = 0; item->count == n_extra + 1 && kind < ARRAY_SIZE(kinds); ++kind) {
                if (Json_Get(item, kinds[kind].key) != NULL) {
                    break;
                }
            }
            if (item->count != n_extra + 1) {
                kind = ARRAY_SIZE(kinds);
            }
        }
        if (kind == ARRAY_SIZE(kinds)) {
            GmManifest_Fail(r, action_ctx, "", "expected an object with one known action");
            continue;
        }

        const char *name = kinds[kind].key;
        action->type = kinds[kind].type;
        action->agent = Json_Get(item, "agent") != NULL ? (int32_t)GmManifest_Uint(r, item, action_ctx, "agent", INT32_MAX, 0) : -1;
        action->value = GmManifest_Uint(r, item, action_ctx, "type", UINT8_MAX, 0);
        const JsonValue *value = Json_Get(item, name);
        switch (action->type) {
        case GmStoryAction_MissionStreamStart:
        case GmStoryAction_KillPlayer:
        case GmStoryAction_Stop:
            break;
        case GmStoryAction_Chat:
        case GmStoryAction_NpcChat:
            action->text = GmManifest_StoryText(r, item, action_ctx, name, CHAT_MESSAGE_FRAGMENT_MAX_LENGTH);
            break;
        case GmStoryAction_Line:
        case GmStoryAction_Speech:
            action->text = GmManifest_StoryText(r, item, action_ctx, name, 122);
            break;
        case GmStoryAction_NpcName:
            action->text = GmManifest_StoryText(r, item, action_ctx, name, 32);
            break;
        case GmStoryAction_Script:
            action->id = GmManifest_StoryScript(r, value, action_ctx, name);
            break;
        case GmStoryAction_FlagSet:
        case GmStoryAction_FlagClear:
            action->id = (uint32_t)GmManifest_StoryFlag(r, value, action_ctx, name);
            break;
        case GmStoryAction_Prop: {
            int64_t prop, number;
            if (value->type != JsonType_Array || value->count != 2 ||
                !GmManifest_ToInt(&value->items[0], 0, UINT32_MAX, &prop) ||
                !GmManifest_ToInt(&value->items[1], 0, UINT32_MAX, &number))
            {
                GmManifest_Fail(r, action_ctx, name, "expected [property, value]");
                break;
            }
            action->id = (uint32_t)prop;
            action->value = (uint32_t)number;
            break;
        }
        case GmStoryAction_Unk146: {
            int64_t numbers[3];
            if (value->type != JsonType_Array || value->count != 3 ||
                !GmManifest_ToInt(&value->items[0], 0, UINT32_MAX, &numbers[0]) ||
                !GmManifest_ToInt(&value->items[1], 0, UINT32_MAX, &numbers[1]) ||
                !GmManifest_ToInt(&value->items[2], 0, UINT16_MAX, &numbers[2]))
            {
                GmManifest_Fail(r, action_ctx, name, "expected [dword, dword, word]");
                break;
            }
            action->id = (uint32_t)numbers[0];
            action->value = (uint32_t)numbers[1];
            action->stage = (uint32_t)numbers[2];
            break;
        }
        case GmStoryAction_Move:
            if (value->type != JsonType_Array || (value->count != 2 && value->count != 3)) {
                GmManifest_Fail(r, action_ctx, name, "expected [x, y] or [x, y, plane]");
                break;
            }
            action->pos.x = GmManifest_ToFloat(r, &value->items[0], action_ctx, name);
            action->pos.y = GmManifest_ToFloat(r, &value->items[1], action_ctx, name);
            action->plane = -1;
            if (value->count == 3) {
                int64_t plane;
                if (!GmManifest_ToInt(&value->items[2], 0, UINT16_MAX, &plane)) {
                    GmManifest_Fail(r, action_ctx, name, "expected [x, y, plane]");
                    break;
                }
                action->plane = (int32_t)plane;
            }
            break;
        case GmStoryAction_Rotate:
            action->rotation = GmManifest_ToFloat(r, value, action_ctx, name);
            break;
        case GmStoryAction_Skill:
            action->id = GmManifest_Uint(r, item, action_ctx, name, 4095, 0);
            action->stage = GmManifest_Uint(r, item, action_ctx, "slot", 7, 0);
            action->profession = GmManifest_Uint(r, item, action_ctx, "profession", 255, 0);
            break;
        case GmStoryAction_Hint: {
            GmStoryHint *hint = GmManifest_Alloc(r, sizeof(*hint));
            const JsonValue *texts = Json_Get(value, "texts");
            const JsonValue *values = Json_Get(value, "values");
            if (hint == NULL) {
                break;
            }
            if (value->type != JsonType_Object || texts == NULL || texts->type != JsonType_Array || texts->count != 3 ||
                values == NULL || values->type != JsonType_Array || values->count != 5)
            {
                GmManifest_Fail(r, action_ctx, name, "expected {id, texts: [3 texts], values: [5 numbers]}");
                break;
            }
            hint->id = GmManifest_Uint(r, value, action_ctx, "id", UINT32_MAX, 0);
            hint->when = GmManifest_StoryConds(r, value, action_ctx, &hint->n_when);
            for (size_t text_idx = 0; text_idx < 3; ++text_idx) {
                const JsonValue *text = &texts->items[text_idx];
                if (text->type != JsonType_Array || text->count > 8) {
                    GmManifest_Fail(r, action_ctx, "texts", "expected texts of at most 8 numbers");
                    break;
                }
                uint16_t *units = GmManifest_Alloc(r, text->count * sizeof(*units));
                for (size_t unit_idx = 0; units != NULL && unit_idx < text->count; ++unit_idx) {
                    int64_t unit;
                    if (!GmManifest_ToInt(&text->items[unit_idx], 0, UINT16_MAX, &unit)) {
                        GmManifest_Fail(r, action_ctx, "texts", "expected texts of at most 8 numbers");
                        break;
                    }
                    units[unit_idx] = (uint16_t)unit;
                }
                hint->texts[text_idx].text = units;
                hint->texts[text_idx].len = (uint32_t)text->count;
            }
            for (size_t number_idx = 0; number_idx < 5; ++number_idx) {
                int64_t number;
                if (!GmManifest_ToInt(&values->items[number_idx], 0, UINT32_MAX, &number)) {
                    GmManifest_Fail(r, action_ctx, "values", "expected 5 numbers");
                    break;
                }
                hint->values[number_idx] = (uint32_t)number;
            }
            action->hint = hint;
            break;
        }
        case GmStoryAction_QuestReward:
            action->id = GmManifest_Uint(r, item, action_ctx, name, UINT32_MAX, 0);
            action->value = GmManifest_Uint(r, item, action_ctx, "xp", UINT32_MAX, 0);
            break;
        case GmStoryAction_QuestStage: {
            int64_t quest_id, stage;
            if (value->type != JsonType_Array || value->count != 2 ||
                !GmManifest_ToInt(&value->items[0], 0, UINT32_MAX, &quest_id) ||
                !GmManifest_ToInt(&value->items[1], 0, INT32_MAX, &stage))
            {
                GmManifest_Fail(r, action_ctx, name, "expected [quest id, stage]");
                break;
            }
            action->id = (uint32_t)quest_id;
            action->stage = (uint32_t)stage;
            break;
        }
        default:
            action->id = GmManifest_Uint(r, item, action_ctx, name, UINT32_MAX, 0);
            break;
        }
    }
    *count = (uint32_t)array->count;
    return actions;
}

// The `open` of a stage: map object ids. They're checked against the
// population in GmManifest_ReadStory.
static const uint16_t* GmManifest_StoryOpen(GmManifestReader *r, const JsonValue *obj, const char *ctx, uint32_t *count)
{
    *count = 0;
    const JsonValue *array = GmManifest_Array(r, obj, ctx, "open", 64);
    if (array == NULL) {
        return NULL;
    }
    uint16_t *ids = GmManifest_Alloc(r, array->count * sizeof(*ids));
    if (ids == NULL) {
        return NULL;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        int64_t number;
        if (!GmManifest_ToInt(&array->items[idx], 0, UINT16_MAX, &number)) {
            GmManifest_Fail(r, ctx, "open", "expected map object ids");
            return NULL;
        }
        ids[idx] = (uint16_t)number;
    }
    *count = (uint32_t)array->count;
    return ids;
}

static void GmManifest_ReadStoryQuests(GmManifestReader *r, const JsonValue *story, GmStory *result)
{
    const JsonValue *array = GmManifest_Array(r, story, "story", "quests", 1024);
    if (array == NULL) {
        return;
    }
    GmQuestDef *quests = GmManifest_Alloc(r, array->count * sizeof(*quests));
    if (quests == NULL) {
        return;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[96];
        stbsp_snprintf(ctx, sizeof(ctx), "story.quests[%zu]", idx);
        const JsonValue *item = &array->items[idx];
        GmQuestDef *quest = &quests[idx];
        quest->quest_id = GmManifest_Uint(r, item, ctx, "quest_id", UINT32_MAX, 0);
        quest->flags = GmManifest_Uint(r, item, ctx, "flags", UINT32_MAX, 0);
        quest->log_flags = GmManifest_Uint(r, item, ctx, "log_flags", UINT32_MAX, quest->flags);
        quest->category = GmManifest_StoryText(r, item, ctx, "category", 8);
        quest->name = GmManifest_StoryText(r, item, ctx, "name", 8);
        quest->giver = GmManifest_StoryText(r, item, ctx, "giver", 8);
        quest->map_id = (uint16_t)GmManifest_Uint(r, item, ctx, "map_id", UINT16_MAX, 0);
        quest->description = GmManifest_StoryText(r, item, ctx, "description", 128);
        quest->objectives = GmManifest_StoryText(r, item, ctx, "objectives", 128);
        quest->restart_on_enter = GmManifest_Bool(r, item, ctx, "restart_on_enter");
        quest->marker.pos = (Vec2f) {INFINITY, INFINITY};
        GmManifest_StoryMarker(r, item, ctx, &quest->marker);

        const JsonValue *stages = GmManifest_Array(r, item, ctx, "stages", 64);
        if (stages == NULL) {
            continue;
        }
        GmQuestStage *list = GmManifest_Alloc(r, stages->count * sizeof(*list));
        if (list == NULL) {
            return;
        }
        for (size_t stage_idx = 0; stage_idx < stages->count; ++stage_idx) {
            char stage_ctx[96];
            stbsp_snprintf(stage_ctx, sizeof(stage_ctx), "%s.stages[%zu]", ctx, stage_idx);
            const JsonValue *value = &stages->items[stage_idx];
            GmQuestStage *stage = &list[stage_idx];
            stage->chat = GmManifest_StoryText(r, value, stage_ctx, "chat", CHAT_MESSAGE_FRAGMENT_MAX_LENGTH);
            stage->name = GmManifest_StoryText(r, value, stage_ctx, "name", 128);
            stage->has_marker = GmManifest_StoryMarker(r, value, stage_ctx, &stage->marker);
            stage->description = GmManifest_StoryText(r, value, stage_ctx, "description", 128);
            stage->objectives = GmManifest_StoryText(r, value, stage_ctx, "objectives", 128);
            stage->complete = GmManifest_Bool(r, value, stage_ctx, "complete");
            stage->open = GmManifest_StoryOpen(r, value, stage_ctx, &stage->n_open);
        }
        quest->stages = list;
        quest->n_stages = (uint32_t)stages->count;
    }
    result->quests = quests;
    result->n_quests = (uint32_t)array->count;
}

static void GmManifest_ReadStoryObjectives(GmManifestReader *r, const JsonValue *story, GmStory *result)
{
    const JsonValue *array = GmManifest_Array(r, story, "story", "objectives", 1024);
    if (array == NULL) {
        return;
    }
    GmObjectiveDef *objectives = GmManifest_Alloc(r, array->count * sizeof(*objectives));
    if (objectives == NULL) {
        return;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[96];
        stbsp_snprintf(ctx, sizeof(ctx), "story.objectives[%zu]", idx);
        const JsonValue *item = &array->items[idx];
        objectives[idx].id = GmManifest_Uint(r, item, ctx, "id", UINT32_MAX, 0);
        objectives[idx].type = GmManifest_Uint(r, item, ctx, "type", UINT32_MAX, 0);
        objectives[idx].text = GmManifest_StoryText(r, item, ctx, "text", 128);
        objectives[idx].infobox = GmManifest_Uint(r, item, ctx, "infobox", UINT32_MAX, 0);
    }
    result->objectives = objectives;
    result->n_objectives = (uint32_t)array->count;
}

static void GmManifest_ReadStoryDialog(GmManifestReader *r, const JsonValue *item, const char *ctx, GmStoryDialog *dialog)
{
    dialog->dialog_id = GmManifest_Uint(r, item, ctx, "dialog_id", UINT32_MAX, 0);
    dialog->when = GmManifest_StoryConds(r, item, ctx, &dialog->n_when);
    dialog->actions = GmManifest_StoryActions(r, item, ctx, "do", &dialog->n_actions);
    dialog->after = GmManifest_StoryActions(r, item, ctx, "after", &dialog->n_after);
    dialog->after_turn = GmManifest_StoryActions(r, item, ctx, "after_turn", &dialog->n_after_turn);
    dialog->body = GmManifest_StoryText(r, item, ctx, "body", GM_DIALOG_TEXT_MAX);
    dialog->speech = GmManifest_StoryText(r, item, ctx, "speech", 122);

    const JsonValue *buttons = GmManifest_Array(r, item, ctx, "buttons", GM_STORY_MAX_BUTTONS);
    if (buttons == NULL) {
        return;
    }
    for (size_t idx = 0; idx < buttons->count; ++idx) {
        char button_ctx[96];
        stbsp_snprintf(button_ctx, sizeof(button_ctx), "%s.buttons[%zu]", ctx, idx);
        const JsonValue *value = &buttons->items[idx];
        GmDialogButton *button = &dialog->buttons[idx];
        button->icon = (uint8_t)GmManifest_Uint(r, value, button_ctx, "icon", UINT8_MAX, 0);
        button->dialog_id = GmManifest_Uint(r, value, button_ctx, "dialog_id", UINT32_MAX, 0);
        button->skill_id = GmManifest_Uint(r, value, button_ctx, "skill_id", UINT32_MAX, UINT32_MAX);
        button->label = GmManifest_StoryText(r, value, button_ctx, "label", 128);
    }
    dialog->n_buttons = (uint32_t)buttons->count;
}

static void GmManifest_ReadStoryNpcs(GmManifestReader *r, const JsonValue *story, GmStory *result)
{
    const JsonValue *array = GmManifest_Array(r, story, "story", "npcs", 1024);
    if (array == NULL) {
        return;
    }
    GmStoryNpc *npcs = GmManifest_Alloc(r, array->count * sizeof(*npcs));
    if (npcs == NULL) {
        return;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[96];
        stbsp_snprintf(ctx, sizeof(ctx), "story.npcs[%zu]", idx);
        const JsonValue *item = &array->items[idx];
        GmStoryNpc *npc = &npcs[idx];
        npc->npc_id = GmManifest_Uint(r, item, ctx, "npc_id", UINT32_MAX, 0);
        npc->agent = Json_Get(item, "agent") != NULL ? (int32_t)GmManifest_Uint(r, item, ctx, "agent", INT32_MAX, 0) : -1;

        const JsonValue *markers = GmManifest_Array(r, item, ctx, "markers", 64);
        if (markers != NULL) {
            GmStoryMarker *list = GmManifest_Alloc(r, markers->count * sizeof(*list));
            if (list == NULL) {
                return;
            }
            for (size_t marker_idx = 0; marker_idx < markers->count; ++marker_idx) {
                char marker_ctx[96];
                stbsp_snprintf(marker_ctx, sizeof(marker_ctx), "%s.markers[%zu]", ctx, marker_idx);
                const JsonValue *value = &markers->items[marker_idx];
                list[marker_idx].when = GmManifest_StoryConds(r, value, marker_ctx, &list[marker_idx].n_when);
                list[marker_idx].marker = GmManifest_Uint(r, value, marker_ctx, "marker", UINT32_MAX, 0);
            }
            npc->markers = list;
            npc->n_markers = (uint32_t)markers->count;
        }

        const JsonValue *dialogs = GmManifest_Array(r, item, ctx, "dialogs", 256);
        if (dialogs != NULL) {
            GmStoryDialog *list = GmManifest_Alloc(r, dialogs->count * sizeof(*list));
            if (list == NULL) {
                return;
            }
            for (size_t dialog_idx = 0; dialog_idx < dialogs->count; ++dialog_idx) {
                char dialog_ctx[96];
                stbsp_snprintf(dialog_ctx, sizeof(dialog_ctx), "%s.dialogs[%zu]", ctx, dialog_idx);
                GmManifest_ReadStoryDialog(r, &dialogs->items[dialog_idx], dialog_ctx, &list[dialog_idx]);
            }
            npc->dialogs = list;
            npc->n_dialogs = (uint32_t)dialogs->count;
        }
    }
    result->npcs = npcs;
    result->n_npcs = (uint32_t)array->count;
}

// Every action that names a quest or an objective names one of the story's
// quests and objectives so a typo fails the tests and not the game.
static bool GmManifest_IsAgentAction(GmStoryActionType type)
{
    switch (type) {
    case GmStoryAction_Prop:
    case GmStoryAction_Line:
    case GmStoryAction_Speech:
    case GmStoryAction_NpcChat:
    case GmStoryAction_NpcName:
    case GmStoryAction_Move:
    case GmStoryAction_Rotate:
    case GmStoryAction_Stop:
        return true;
    default:
        return false;
    }
}

// The actions of an agent name an agent of the population. Without a dialog
// (`on_enter` and the scripts) they must name one.
static void GmManifest_CheckStoryActions(GmManifestReader *r, const GmStory *story, const GmStoryAction *actions, uint32_t count, const char *ctx, bool in_dialog)
{
    const GmMapPopulation *population = &r->manifest->population;
    for (uint32_t idx = 0; idx < count; ++idx) {
        const GmStoryAction *action = &actions[idx];
        if (GmManifest_IsAgentAction(action->type)) {
            if (action->agent < 0 && !in_dialog) {
                GmManifest_Fail(r, ctx, "agent", "is needed outside of a dialog");
            } else if (action->agent >= 0 && population->n_agents <= (size_t)action->agent) {
                GmManifest_Fail(r, ctx, "agent", "names no agent of population.agents");
            }
        }
        switch (action->type) {
        case GmStoryAction_ObjectiveAdd:
        case GmStoryAction_ObjectiveComplete:
            if (GmStory_FindObjective(story, action->id) == NULL) {
                GmManifest_Fail(r, ctx, "", "names an objective the story doesn't have");
            }
            break;
        case GmStoryAction_QuestAdd:
        case GmStoryAction_QuestComplete:
        case GmStoryAction_QuestReward:
            if (GmStory_FindQuest(story, action->id) == NULL) {
                GmManifest_Fail(r, ctx, "", "names a quest the story doesn't have");
            }
            break;
        case GmStoryAction_QuestStage: {
            const GmQuestDef *quest = GmStory_FindQuest(story, action->id);
            if (quest == NULL || action->stage == 0 || quest->n_stages < action->stage) {
                GmManifest_Fail(r, ctx, "", "names a quest stage the story doesn't have");
            }
            break;
        }
        default:
            break;
        }
    }
}

static void GmManifest_ReadStoryFlags(GmManifestReader *r, const JsonValue *story, GmStory *result)
{
    const JsonValue *array = GmManifest_Array(r, story, "story", "flags", GM_STORY_MAX_FLAGS);
    if (array == NULL) {
        return;
    }
    const char **flags = GmManifest_Alloc(r, array->count * sizeof(*flags));
    if (flags == NULL) {
        return;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[96];
        stbsp_snprintf(ctx, sizeof(ctx), "story.flags[%zu]", idx);
        flags[idx] = GmManifest_StoryName(r, &array->items[idx], ctx, "");
    }
    result->flags = flags;
    result->n_flags = (uint32_t)array->count;
}

// The names first so that a step can start any script.
static void GmManifest_ReadStoryScripts(GmManifestReader *r, const JsonValue *story, GmStory *result)
{
    const JsonValue *array = GmManifest_Array(r, story, "story", "scripts", 256);
    if (array == NULL) {
        return;
    }
    GmStoryScript *scripts = GmManifest_Alloc(r, array->count * sizeof(*scripts));
    if (scripts == NULL) {
        return;
    }
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[96];
        stbsp_snprintf(ctx, sizeof(ctx), "story.scripts[%zu]", idx);
        scripts[idx].name = GmManifest_StoryName(r, Json_Get(&array->items[idx], "name"), ctx, "name");
    }
    result->scripts = scripts;
    result->n_scripts = (uint32_t)array->count;

    for (size_t idx = 0; idx < array->count && !r->failed; ++idx) {
        char ctx[96];
        stbsp_snprintf(ctx, sizeof(ctx), "story.scripts[%zu]", idx);
        const JsonValue *steps = GmManifest_Array(r, &array->items[idx], ctx, "steps", 256);
        if (steps == NULL) {
            continue;
        }
        GmStoryStep *list = GmManifest_Alloc(r, steps->count * sizeof(*list));
        if (list == NULL) {
            return;
        }
        for (size_t step_idx = 0; step_idx < steps->count; ++step_idx) {
            char step_ctx[96];
            stbsp_snprintf(step_ctx, sizeof(step_ctx), "%s.steps[%zu]", ctx, step_idx);
            const JsonValue *step = &steps->items[step_idx];
            list[step_idx].after_ms = GmManifest_Uint(r, step, step_ctx, "after_ms", INT32_MAX, 0);
            list[step_idx].when = GmManifest_StoryConds(r, step, step_ctx, &list[step_idx].n_when);
            list[step_idx].actions = GmManifest_StoryActions(r, step, step_ctx, "do", &list[step_idx].n_actions);
            list[step_idx].retry_ms = GmManifest_Uint(r, step, step_ctx, "retry_ms", INT32_MAX, 0);
            list[step_idx].else_actions = GmManifest_StoryActions(r, step, step_ctx, "else", &list[step_idx].n_else);
            if (list[step_idx].n_else != 0 && list[step_idx].retry_ms == 0) {
                GmManifest_Fail(r, step_ctx, "else", "needs retry_ms");
            }
        }
        scripts[idx].steps = list;
        scripts[idx].n_steps = (uint32_t)steps->count;
        scripts[idx].repeat_from = -1;
        if (Json_Get(&array->items[idx], "repeat_from") != NULL) {
            scripts[idx].repeat_from = (int32_t)GmManifest_Uint(r, &array->items[idx], ctx, "repeat_from", INT32_MAX, 0);
            if ((uint32_t)scripts[idx].repeat_from >= scripts[idx].n_steps) {
                GmManifest_Fail(r, ctx, "repeat_from", "names no step of the script");
            }
        }
    }
}

static void GmManifest_ReadStoryItemHooks(GmManifestReader *r, const JsonValue *story, GmStory *result)
{
    const JsonValue *array = GmManifest_Array(r, story, "story", "on_item", 256);
    if (array == NULL) {
        return;
    }
    GmStoryItemHook *hooks = GmManifest_Alloc(r, array->count * sizeof(*hooks));
    if (hooks == NULL) {
        return;
    }
    const GmMapPopulation *population = &r->manifest->population;
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[96];
        stbsp_snprintf(ctx, sizeof(ctx), "story.on_item[%zu]", idx);
        const JsonValue *src = &array->items[idx];
        GmStoryItemHook *hook = &hooks[idx];
        const JsonValue *on = Json_Get(src, "on");
        if (Json_StrEq(on, "open")) {
            hook->event = GmStoryItem_Open;
        } else if (Json_StrEq(on, "pickup")) {
            hook->event = GmStoryItem_Pickup;
        } else if (Json_StrEq(on, "equip")) {
            hook->event = GmStoryItem_Equip;
        } else {
            GmManifest_Fail(r, ctx, "on", "must be \"open\", \"pickup\" or \"equip\"");
        }
        hook->agent = -1;
        if (Json_Get(src, "agent") != NULL) {
            uint32_t agent = GmManifest_Uint(r, src, ctx, "agent", UINT32_MAX, 0);
            if (population->n_agents <= agent || !population->agents[agent].is_chest) {
                GmManifest_Fail(r, ctx, "agent", "names no chest of population.agents");
            }
            hook->agent = (int32_t)agent;
        }
        if (Json_Get(src, "model_id") != NULL) {
            hook->has_model_id = true;
            hook->model_id = GmManifest_Uint(r, src, ctx, "model_id", UINT32_MAX, 0);
        }
        hook->actions = GmManifest_StoryActions(r, src, ctx, "do", &hook->n_actions);
    }
    result->on_item = hooks;
    result->n_on_item = (uint32_t)array->count;
}

static void GmManifest_ReadStoryDeathHooks(GmManifestReader *r, const JsonValue *story, GmStory *result)
{
    const JsonValue *array = GmManifest_Array(r, story, "story", "on_death", 256);
    if (array == NULL) {
        return;
    }
    GmStoryDeathHook *hooks = GmManifest_Alloc(r, array->count * sizeof(*hooks));
    if (hooks == NULL) {
        return;
    }
    const GmMapPopulation *population = &r->manifest->population;
    for (size_t idx = 0; idx < array->count; ++idx) {
        char ctx[96];
        stbsp_snprintf(ctx, sizeof(ctx), "story.on_death[%zu]", idx);
        const JsonValue *src = &array->items[idx];
        GmStoryDeathHook *hook = &hooks[idx];
        const JsonValue *on = Json_Get(src, "on");
        if (Json_StrEq(on, "death")) {
            hook->event = GmStoryDeath_Death;
        } else if (Json_StrEq(on, "removed")) {
            hook->event = GmStoryDeath_Removed;
        } else {
            GmManifest_Fail(r, ctx, "on", "must be \"death\" or \"removed\"");
        }
        hook->agent = -1;
        if (Json_Get(src, "agent") != NULL) {
            uint32_t agent = GmManifest_Uint(r, src, ctx, "agent", UINT32_MAX, 0);
            if (population->n_agents <= agent) {
                GmManifest_Fail(r, ctx, "agent", "names no agent of population.agents");
            }
            hook->agent = (int32_t)agent;
        }
        hook->npc_id = GmManifest_Uint(r, src, ctx, "npc_id", 0x0FFFFFFF, 0);
        hook->actions = GmManifest_StoryActions(r, src, ctx, "do", &hook->n_actions);
    }
    result->on_death = hooks;
    result->n_on_death = (uint32_t)array->count;
}

static void GmManifest_ReadStory(GmManifestReader *r, const JsonValue *value, GmStory *story)
{
    if (value->type != JsonType_Object) {
        GmManifest_Fail(r, "", "story", "expected an object");
        return;
    }
    GmManifest_ReadStoryFlags(r, value, story);
    GmManifest_ReadStoryScripts(r, value, story);
    GmManifest_ReadStoryQuests(r, value, story);
    GmManifest_ReadStoryObjectives(r, value, story);
    story->on_enter = GmManifest_StoryActions(r, value, "story", "on_enter", &story->n_on_enter);
    story->on_talk = GmManifest_StoryActions(r, value, "story", "on_talk", &story->n_on_talk);
    GmManifest_ReadStoryItemHooks(r, value, story);
    GmManifest_ReadStoryDeathHooks(r, value, story);
    GmManifest_ReadStoryNpcs(r, value, story);
    if (r->failed) {
        return;
    }

    GmManifest_CheckStoryActions(r, story, story->on_enter, story->n_on_enter, "story.on_enter", false);
    GmManifest_CheckStoryActions(r, story, story->on_talk, story->n_on_talk, "story.on_talk", true);
    for (uint32_t idx = 0; idx < story->n_on_item; ++idx) {
        char ctx[96];
        stbsp_snprintf(ctx, sizeof(ctx), "story.on_item[%u].do", idx);
        GmManifest_CheckStoryActions(r, story, story->on_item[idx].actions, story->on_item[idx].n_actions, ctx, false);
    }
    for (uint32_t idx = 0; idx < story->n_on_death; ++idx) {
        char ctx[96];
        stbsp_snprintf(ctx, sizeof(ctx), "story.on_death[%u].do", idx);
        GmManifest_CheckStoryActions(r, story, story->on_death[idx].actions, story->on_death[idx].n_actions, ctx, false);
    }
    for (uint32_t idx = 0; idx < story->n_scripts; ++idx) {
        const GmStoryScript *script = &story->scripts[idx];
        for (uint32_t step_idx = 0; step_idx < script->n_steps; ++step_idx) {
            char ctx[96];
            stbsp_snprintf(ctx, sizeof(ctx), "story.scripts[%u].steps[%u].do", idx, step_idx);
            GmManifest_CheckStoryActions(r, story, script->steps[step_idx].actions, script->steps[step_idx].n_actions, ctx, false);
            stbsp_snprintf(ctx, sizeof(ctx), "story.scripts[%u].steps[%u].else", idx, step_idx);
            GmManifest_CheckStoryActions(r, story, script->steps[step_idx].else_actions, script->steps[step_idx].n_else, ctx, false);
        }
    }
    const GmMapPopulation *population = &r->manifest->population;
    for (uint32_t idx = 0; idx < story->n_quests; ++idx) {
        const GmQuestDef *quest = &story->quests[idx];
        for (uint32_t stage_idx = 0; stage_idx < quest->n_stages; ++stage_idx) {
            const GmQuestStage *stage = &quest->stages[stage_idx];
            for (uint32_t open_idx = 0; open_idx < stage->n_open; ++open_idx) {
                bool found = false;
                for (size_t obj_idx = 0; obj_idx < population->n_map_objects && !found; ++obj_idx) {
                    found = population->map_objects[obj_idx].object_id == stage->open[open_idx];
                }
                if (!found) {
                    char ctx[96];
                    stbsp_snprintf(ctx, sizeof(ctx), "story.quests[%u].stages[%u]", idx, stage_idx);
                    GmManifest_Fail(r, ctx, "open", "names a map object the population doesn't have");
                    return;
                }
            }
        }
    }
    for (uint32_t idx = 0; idx < story->n_npcs; ++idx) {
        const GmStoryNpc *npc = &story->npcs[idx];
        for (uint32_t dialog_idx = 0; dialog_idx < npc->n_dialogs; ++dialog_idx) {
            char ctx[96];
            stbsp_snprintf(ctx, sizeof(ctx), "story.npcs[%u].dialogs[%u].do", idx, dialog_idx);
            GmManifest_CheckStoryActions(r, story, npc->dialogs[dialog_idx].actions, npc->dialogs[dialog_idx].n_actions, ctx, true);
            stbsp_snprintf(ctx, sizeof(ctx), "story.npcs[%u].dialogs[%u].after", idx, dialog_idx);
            GmManifest_CheckStoryActions(r, story, npc->dialogs[dialog_idx].after, npc->dialogs[dialog_idx].n_after, ctx, true);
            stbsp_snprintf(ctx, sizeof(ctx), "story.npcs[%u].dialogs[%u].after_turn", idx, dialog_idx);
            GmManifest_CheckStoryActions(r, story, npc->dialogs[dialog_idx].after_turn, npc->dialogs[dialog_idx].n_after_turn, ctx, true);
        }
    }

    // Kept as it's written for GmMapManifest_Write.
    char *json = NULL;
    Json_Write(&json, value);
    char *copy = GmManifest_Alloc(r, stbds_arrlenu(json) + 1);
    if (copy != NULL) {
        memcpy(copy, json, stbds_arrlenu(json));
        copy[stbds_arrlenu(json)] = 0;
        r->manifest->story_json = copy;
    }
    stbds_arrfree(json);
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
        config->n_resurrection_points = GmManifest_SpawnPoints(&r, &doc, "resurrection_points", config->resurrection_points);
        config->n_doors = GmManifest_Doors(&r, &doc, config->doors);

        static const char *const cinematic_keys[] = { "first_entry_cinematic", "entry_cinematic" };
        for (size_t idx = 0; idx < ARRAY_SIZE(cinematic_keys); ++idx) {
            const char *key = cinematic_keys[idx];
            const JsonValue *cinematic = Json_Get(&doc, key);
            if (cinematic == NULL || cinematic->type == JsonType_Null) {
                continue;
            }
            if (cinematic->type != JsonType_Object) {
                GmManifest_Fail(&r, "", key, "expected an object");
            } else if (config->first_entry_cinematic != NULL) {
                GmManifest_Fail(&r, "", key, "a manifest has only one of first_entry_cinematic and entry_cinematic");
            } else {
                GmManifest_ReadCinematic(&r, cinematic, key, &manifest->cinematic);
                if (idx == 0) {
                    config->first_entry_cinematic = &manifest->cinematic;
                } else {
                    config->entry_cinematic = &manifest->cinematic;
                }
            }
        }

        const JsonValue *population = Json_Get(&doc, "population");
        if (population != NULL && population->type != JsonType_Null) {
            GmManifest_ReadPopulation(&r, population, &manifest->population);
            config->population = &manifest->population;
        }

        const JsonValue *story = Json_Get(&doc, "story");
        if (!r.failed && story != NULL && story->type != JsonType_Null) {
            GmManifest_ReadStory(&r, story, &manifest->story);
            manifest->has_story = true;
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
        Json_Appendf(out, ", \"heading\": %u", (unsigned)spawns[idx].heading);
        if (spawns[idx].map_object != 0) {
            Json_Appendf(out, ", \"map_object\": %u", (unsigned)spawns[idx].map_object);
        }
        stbds_arrput(*out, '}');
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
        if (npc->has_combat) {
            const GmNpcCombat *combat = &npc->combat;
            Json_Appendf(out, ",\n       \"combat\": {\"health\": %u, \"attack_ms\": %u, \"damage\": [%u, %u], \"xp\": %u, \"deaths\": %u, \"drops\": [",
                combat->health, combat->attack_ms, combat->damage_min, combat->damage_max, combat->xp, combat->deaths);
            for (uint32_t jdx = 0; jdx < combat->n_drops; ++jdx) {
                const GmNpcDrop *drop = &combat->drops[jdx];
                Json_Appendf(out, "%s{\"item\": \"i%d\", \"count\": %u, \"owner\": %s, \"source\": %s}", jdx ? ", " : "",
                    drop->item, drop->count, drop->owner ? "true" : "false", drop->source ? "true" : "false");
            }
            Json_Appendf(out, "]}");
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
        if (agent->is_ally) {
            Json_Appendf(out, ", \"ally\": true");
        }
        if (agent->has_level) {
            Json_Appendf(out, ", \"level\": %u", agent->level);
        }
        if (agent->has_profession) {
            Json_Appendf(out, ", \"profession\": [%u, %u]", (unsigned)agent->primary, (unsigned)agent->secondary);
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
        if (agent->is_chest) {
            Json_Appendf(out, ", \"chest\": {\"h277\": %u, \"drops\": [", agent->chest_h277);
            for (uint32_t jdx = 0; jdx < agent->n_chest_drops; ++jdx) {
                if (agent->chest_drop_professions[jdx] != 0) {
                    Json_Appendf(out, "%s{\"item\": \"i%d\", \"profession\": %u}", jdx ? ", " : "",
                        agent->chest_drops[jdx], (unsigned)agent->chest_drop_professions[jdx]);
                } else {
                    Json_Appendf(out, "%s\"i%d\"", jdx ? ", " : "", agent->chest_drops[jdx]);
                }
            }
            Json_Appendf(out, "]}");
        }
        GmManifest_WriteProps(out, "int_props", agent->int_props, agent->n_int_props, false);
        GmManifest_WriteProps(out, "float_props", agent->float_props, agent->n_float_props, true);
        if (agent->has_rotation) {
            Json_Appendf(out, ", \"rotation\": ");
            GmManifest_WriteFloat(out, agent->rotation);
        }
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s],\n    \"map_objects\": [", population->n_agents ? "\n    " : "");
    for (size_t idx = 0; idx < population->n_map_objects; ++idx) {
        const GmMapObjectUpdate *object = &population->map_objects[idx];
        Json_Appendf(out, "%s\n      {\"header\": %u, \"object_id\": %u, \"value1\": %u, \"value2\": %u",
            idx ? "," : "", (unsigned)object->header, (unsigned)object->object_id, object->value1, object->value2);
        if (object->agent >= 0) {
            Json_Appendf(out, ", \"agent\": %d", object->agent);
        }
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s]", population->n_map_objects ? "\n    " : "");
    if (population->n_before_player != population->n_agents) {
        Json_Appendf(out, ",\n    \"before_player\": %zu", population->n_before_player);
    }
    if (population->manifest[0].len != 0 || population->manifest[1].len != 0) {
        Json_Appendf(out, ",\n    \"instance_manifest\": [\n      ");
        GmManifest_WriteHex(out, population->manifest[0].ptr, population->manifest[0].len);
        Json_Appendf(out, ",\n      ");
        GmManifest_WriteHex(out, population->manifest[1].ptr, population->manifest[1].len);
        Json_Appendf(out, "\n    ]");
    }
    Json_Appendf(out, "\n  }");
}

// A value on one line with a space after the separators. A float has as
// many digits as a float32 needs.
static void GmManifest_WriteJsonInline(char **out, const JsonValue *value)
{
    switch (value->type) {
    case JsonType_Number:
        if (value->is_int) {
            Json_Appendf(out, "%" PRId64, value->i);
        } else {
            GmManifest_WriteFloat(out, (float)value->d);
        }
        break;
    case JsonType_Array:
        stbds_arrput(*out, '[');
        for (size_t idx = 0; idx < value->count; ++idx) {
            Json_Appendf(out, idx ? ", " : "");
            GmManifest_WriteJsonInline(out, &value->items[idx]);
        }
        stbds_arrput(*out, ']');
        break;
    case JsonType_Object:
        stbds_arrput(*out, '{');
        for (size_t idx = 0; idx < value->count; ++idx) {
            Json_Appendf(out, idx ? ", " : "");
            Json_WriteString(out, value->members[idx].key, value->members[idx].key_len);
            Json_Appendf(out, ": ");
            GmManifest_WriteJsonInline(out, &value->members[idx].value);
        }
        stbds_arrput(*out, '}');
        break;
    default:
        Json_Write(out, value);
        break;
    }
}

// A value on one line when it's short or a text (an array of numbers) and
// one member or element per line otherwise.
static void GmManifest_WriteJsonPretty(char **out, const JsonValue *value, int indent)
{
    bool is_text = value->type == JsonType_Array;
    for (size_t idx = 0; is_text && idx < value->count; ++idx) {
        is_text = value->items[idx].type == JsonType_Number;
    }
    bool compound = value->type == JsonType_Array || value->type == JsonType_Object;
    size_t start = stbds_arrlenu(*out);
    GmManifest_WriteJsonInline(out, value);
    if (!compound || value->count == 0 || is_text || stbds_arrlenu(*out) - start <= 100) {
        return;
    }
    stbds_arrsetlen(*out, start);

    bool is_object = value->type == JsonType_Object;
    stbds_arrput(*out, is_object ? '{' : '[');
    for (size_t idx = 0; idx < value->count; ++idx) {
        Json_Appendf(out, "%s\n%*s", idx ? "," : "", indent + 2, "");
        if (is_object) {
            Json_WriteString(out, value->members[idx].key, value->members[idx].key_len);
            Json_Appendf(out, ": ");
            GmManifest_WriteJsonPretty(out, &value->members[idx].value, indent + 2);
        } else {
            GmManifest_WriteJsonPretty(out, &value->items[idx], indent + 2);
        }
    }
    Json_Appendf(out, "\n%*s%c", indent, "", is_object ? '}' : ']');
}

static void GmManifest_WriteStory(char **out, const char *json)
{
    JsonArena arena = {0};
    JsonValue value;
    if (Json_Parse(json, strlen(json), &arena, &value)) {
        Json_Appendf(out, ",\n  \"story\": ");
        GmManifest_WriteJsonPretty(out, &value, 2);
    }
    JsonArena_Free(&arena);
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
    if (config->n_resurrection_points != 0) {
        GmManifest_WriteSpawnPoints(out, "resurrection_points", config->resurrection_points, config->n_resurrection_points);
    }
    if (config->n_doors != 0) {
        Json_Appendf(out, ",\n  \"doors\": [");
        for (uint32_t idx = 0; idx < config->n_doors; ++idx) {
            Json_Appendf(out, "%s\n    {\"map_object\": %u, \"plane\": %u}", idx ? "," : "",
                (unsigned)config->doors[idx].map_object, (unsigned)config->doors[idx].plane);
        }
        Json_Appendf(out, "\n  ]");
    }

    const GmCinematic *cinematic = config->first_entry_cinematic != NULL ? config->first_entry_cinematic : config->entry_cinematic;
    if (cinematic != NULL) {
        Json_Appendf(out, ",\n  \"%s\": {\n    \"duration_ms\": %u",
            config->first_entry_cinematic != NULL ? "first_entry_cinematic" : "entry_cinematic", cinematic->duration_ms);
        if (cinematic->shown_map_id != 0) {
            Json_Appendf(out, ",\n    \"shown_map_id\": %u", cinematic->shown_map_id);
        }
        if (cinematic->start_ms != 0) {
            Json_Appendf(out, ",\n    \"start_ms\": %u", cinematic->start_ms);
        }
        if (cinematic->then_transfer_to != 0) {
            Json_Appendf(out, ",\n    \"then_transfer_to\": %u", cinematic->then_transfer_to);
        }
        if (cinematic->camera_agent_id != 0) {
            Json_Appendf(out, ",\n    \"camera_agent_id\": %u", cinematic->camera_agent_id);
        }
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
    if (manifest->story_json != NULL) {
        GmManifest_WriteStory(out, manifest->story_json);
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
