#pragma once

const char* MsgNames_Get(MsgChannel channel, bool from_client, uint32_t header)
{
    const char *const *table;
    size_t count;
    if (channel == MsgChannel_Auth) {
        table = from_client ? MsgNames_AuthCmsg : MsgNames_AuthSmsg;
        count = from_client ? ARRAY_SIZE(MsgNames_AuthCmsg) : ARRAY_SIZE(MsgNames_AuthSmsg);
    } else {
        table = from_client ? MsgNames_GameCmsg : MsgNames_GameSmsg;
        count = from_client ? ARRAY_SIZE(MsgNames_GameCmsg) : ARRAY_SIZE(MsgNames_GameSmsg);
    }
    return header < count ? table[header] : NULL;
}

const MsgFormat* MsgFormats_Get(MsgChannel channel, bool from_client, uint32_t header)
{
    MsgFormat *table;
    size_t count;
    if (channel == MsgChannel_Auth) {
        table = from_client ? AUTH_CMSG_FORMATS : AUTH_SMSG_FORMATS;
        count = from_client ? ARRAY_SIZE(AUTH_CMSG_FORMATS) : ARRAY_SIZE(AUTH_SMSG_FORMATS);
    } else {
        table = from_client ? GAME_CMSG_FORMATS : GAME_SMSG_FORMATS;
        count = from_client ? ARRAY_SIZE(GAME_CMSG_FORMATS) : ARRAY_SIZE(GAME_SMSG_FORMATS);
    }
    return header < count ? &table[header] : NULL;
}

void MsgDump_Hex(array_char_t *out, const uint8_t *data, size_t size)
{
    static const char digits[] = "0123456789ABCDEF";
    char *dst = array_push(out, size * 2);
    if (dst == NULL) {
        return;
    }
    for (size_t idx = 0; idx < size; ++idx) {
        dst[idx * 2 + 0] = digits[data[idx] >> 4];
        dst[idx * 2 + 1] = digits[data[idx] & 0xF];
    }
}

static void MsgDump_JsonChar(array_char_t *out, uint32_t ch)
{
    if (ch == '"' || ch == '\\') {
        appendf(out, "\\%c", (char)ch);
    } else if (0x20 <= ch && ch < 0x7F) {
        array_add(out, (char)ch);
    } else {
        // Everything else is escaped so the line stays ASCII and the exact
        // code units can be read back. The game's encoded strings are mostly
        // made of these.
        appendf(out, "\\u%04X", ch);
    }
}

void MsgDump_JsonString(array_char_t *out, const char *str)
{
    array_add(out, '"');
    for (const char *it = str; *it != 0; ++it) {
        MsgDump_JsonChar(out, (uint8_t)*it);
    }
    array_add(out, '"');
}

// UTF-16 code units up to the first null character.
static void MsgDump_Utf16(array_char_t *out, const uint8_t *data, size_t count)
{
    array_add(out, '"');
    for (size_t idx = 0; idx < count; ++idx) {
        uint16_t ch = le16dec(&data[idx * 2]);
        if (ch == 0) {
            break;
        }
        MsgDump_JsonChar(out, ch);
    }
    array_add(out, '"');
}

static void MsgDump_Float(array_char_t *out, float value)
{
    if (isnan(value)) {
        appendf(out, "\"nan\"");
    } else if (isinf(value)) {
        appendf(out, value < 0 ? "\"-inf\"" : "\"inf\"");
    } else {
        appendf(out, "%.9g", (double)value);
    }
}

typedef struct MsgDumpReader {
    const uint8_t *data;
    size_t         size;
    size_t         pos;
    MsgLayout      layout;
    bool           ok;
} MsgDumpReader;

// The alignment of a field in MsgLayout_Client. Every number takes 4 bytes
// there so only blobs and strings can end off a 4 bytes boundary.
static size_t MsgDump_FieldAlign(FieldType type)
{
    switch (type) {
    case TYPE_BLOB:
        return 1;
    case TYPE_STRING_16:
        return 2;
    default:
        return 4;
    }
}

// The size of a byte or a word: the client keeps them in 4 bytes.
static size_t MsgDump_SmallSize(const MsgDumpReader *r, size_t size)
{
    return r->layout == MsgLayout_Client ? 4 : size;
}

static void MsgDump_Align(MsgDumpReader *r, size_t align)
{
    if (r->layout == MsgLayout_Client && 1 < align) {
        r->pos = (r->pos + align - 1) & ~(align - 1);
    }
}

// The next `size` bytes after aligning to `align` or NULL once the data ends.
static const uint8_t* MsgDump_Take(MsgDumpReader *r, size_t align, size_t size)
{
    if (!r->ok) {
        return NULL;
    }
    MsgDump_Align(r, align);
    if (r->size < r->pos || r->size - r->pos < size) {
        r->ok = false;
        return NULL;
    }
    const uint8_t *ptr = &r->data[r->pos];
    r->pos += size;
    return ptr;
}

static const char* MsgDump_TypeName(FieldType type)
{
    switch (type) {
    case TYPE_AGENT_ID:      return "agent";
    case TYPE_FLOAT:         return "float";
    case TYPE_VECT2:         return "vec2";
    case TYPE_VECT3:         return "vec3";
    case TYPE_BYTE:          return "byte";
    case TYPE_WORD:          return "word";
    case TYPE_DWORD:         return "dword";
    case TYPE_BLOB:          return "blob";
    case TYPE_STRING_16:     return "string";
    case TYPE_ARRAY_8:       return "array8";
    case TYPE_ARRAY_16:      return "array16";
    case TYPE_ARRAY_32:      return "array32";
    case TYPE_NESTED_STRUCT: return "nested";
    default:                 return "?";
    }
}

static void MsgDump_Walk(array_char_t *out, const MsgField *fields, size_t count, MsgDumpReader *r);

// Writes one field without the separator. Returns false if the data ended
// before it and nothing was written.
static bool MsgDump_Field(array_char_t *out, const MsgField *fields, size_t count, size_t idx, MsgDumpReader *r)
{
    MsgField field = fields[idx];
    const uint8_t *ptr;
    uint32_t n;
    float f[3];

    switch (field.type) {
    case TYPE_BYTE:
        if ((ptr = MsgDump_Take(r, 1, MsgDump_SmallSize(r, 1))) == NULL) {
            return false;
        }
        appendf(out, "{\"t\":\"byte\",\"v\":%u}", ptr[0]);
        return true;
    case TYPE_WORD:
        if ((ptr = MsgDump_Take(r, 2, MsgDump_SmallSize(r, 2))) == NULL) {
            return false;
        }
        appendf(out, "{\"t\":\"word\",\"v\":%u}", le16dec(ptr));
        return true;
    case TYPE_DWORD:
    case TYPE_AGENT_ID:
        if ((ptr = MsgDump_Take(r, 4, 4)) == NULL) {
            return false;
        }
        appendf(out, "{\"t\":\"%s\",\"v\":%" PRIu32 "}", MsgDump_TypeName(field.type), le32dec(ptr));
        return true;
    case TYPE_FLOAT:
    case TYPE_VECT2:
    case TYPE_VECT3: {
        size_t n_floats = field.type == TYPE_FLOAT ? 1 : field.type == TYPE_VECT2 ? 2 : 3;
        if ((ptr = MsgDump_Take(r, 4, n_floats * 4)) == NULL) {
            return false;
        }
        memcpy(f, ptr, n_floats * 4);
        appendf(out, "{\"t\":\"%s\",\"v\":", MsgDump_TypeName(field.type));
        if (n_floats == 1) {
            MsgDump_Float(out, f[0]);
        } else {
            array_add(out, '[');
            for (size_t jdx = 0; jdx < n_floats; ++jdx) {
                if (jdx != 0) {
                    array_add(out, ',');
                }
                MsgDump_Float(out, f[jdx]);
            }
            array_add(out, ']');
        }
        array_add(out, '}');
        return true;
    }
    case TYPE_BLOB:
        if ((ptr = MsgDump_Take(r, 1, field.length)) == NULL) {
            return false;
        }
        appendf(out, "{\"t\":\"blob\",\"v\":\"");
        MsgDump_Hex(out, ptr, field.length);
        appendf(out, "\"}");
        return true;
    case TYPE_STRING_16:
        if (r->layout == MsgLayout_Client) {
            if ((ptr = MsgDump_Take(r, 2, field.length * 2)) == NULL) {
                return false;
            }
            n = (uint32_t)field.length;
        } else {
            const uint8_t *count_ptr = MsgDump_Take(r, 4, 4);
            if (count_ptr == NULL || (ptr = MsgDump_Take(r, 2, field.length * 2)) == NULL) {
                return false;
            }
            n = min_u32(le32dec(count_ptr), (uint32_t)field.length);
        }
        appendf(out, "{\"t\":\"string\",\"v\":");
        MsgDump_Utf16(out, ptr, n);
        array_add(out, '}');
        return true;
    case TYPE_ARRAY_8:
    case TYPE_ARRAY_16:
    case TYPE_ARRAY_32: {
        size_t elem = field.type == TYPE_ARRAY_8 ? 1 : field.type == TYPE_ARRAY_16 ? 2 : 4;
        const uint8_t *count_ptr = MsgDump_Take(r, 4, 4);
        if (count_ptr == NULL || (ptr = MsgDump_Take(r, elem, field.length * elem)) == NULL) {
            return false;
        }
        // A count past the capacity is written as is so it can be seen but
        // only the elements that fit are.
        uint32_t raw = le32dec(count_ptr);
        n = min_u32(raw, (uint32_t)field.length);
        appendf(out, "{\"t\":\"%s\",\"n\":%" PRIu32 ",\"v\":", MsgDump_TypeName(field.type), raw);
        if (elem == 1) {
            array_add(out, '"');
            MsgDump_Hex(out, ptr, n);
            array_add(out, '"');
        } else {
            array_add(out, '[');
            for (uint32_t jdx = 0; jdx < n; ++jdx) {
                if (jdx != 0) {
                    array_add(out, ',');
                }
                if (elem == 2) {
                    appendf(out, "%u", le16dec(&ptr[jdx * 2]));
                } else {
                    appendf(out, "%" PRIu32, le32dec(&ptr[jdx * 4]));
                }
            }
            array_add(out, ']');
        }
        array_add(out, '}');
        return true;
    }
    case TYPE_NESTED_STRUCT: {
        // The fields after this one are the struct and it repeats `n` times.
        const uint8_t *count_ptr = MsgDump_Take(r, 4, 4);
        if (count_ptr == NULL) {
            return false;
        }
        uint32_t raw = le32dec(count_ptr);
        n = min_u32(raw, (uint32_t)field.length);

        const MsgField *sub = &fields[idx + 1];
        size_t n_sub = count - (idx + 1);
        size_t align = 1;
        for (size_t jdx = 0; jdx < n_sub; ++jdx) {
            align = max_size_t(align, MsgDump_FieldAlign(sub[jdx].type));
        }

        appendf(out, "{\"t\":\"nested\",\"n\":%" PRIu32 ",\"v\":[", raw);
        for (uint32_t jdx = 0; jdx < n && r->ok; ++jdx) {
            if (jdx != 0) {
                array_add(out, ',');
            }
            MsgDump_Align(r, align);
            MsgDump_Walk(out, sub, n_sub, r);
        }
        appendf(out, "]}");
        return true;
    }
    default:
        appendf(out, "{\"t\":\"?\",\"type\":%d}", (int)field.type);
        r->ok = false;
        return true;
    }
}

static void MsgDump_Walk(array_char_t *out, const MsgField *fields, size_t count, MsgDumpReader *r)
{
    array_add(out, '[');
    bool first = true;
    for (size_t idx = 0; idx < count && r->ok; ++idx) {
        if (fields[idx].type == TYPE_MSG_HEADER) {
            MsgDump_Take(r, 4, r->layout == MsgLayout_Client ? 4 : 2);
            continue;
        }

        size_t before = array_size(out);
        if (!first) {
            array_add(out, ',');
        }
        if (!MsgDump_Field(out, fields, count, idx, r)) {
            array_shrink(out, before);
            break;
        }
        first = false;

        // The nested struct takes every field after it.
        if (fields[idx].type == TYPE_NESTED_STRUCT) {
            break;
        }
    }
    array_add(out, ']');
}

static size_t MsgDump_AlignUp(size_t pos, size_t align)
{
    return (pos + align - 1) & ~(align - 1);
}

// The size of `fields` in MsgLayout_Client with every array full.
static size_t MsgDump_ClientFieldsSize(const MsgField *fields, size_t count, size_t *out_align)
{
    size_t pos = 0;
    size_t max_align = 1;
    for (size_t idx = 0; idx < count; ++idx) {
        MsgField field = fields[idx];
        size_t align = MsgDump_FieldAlign(field.type);
        max_align = max_size_t(max_align, align);
        pos = MsgDump_AlignUp(pos, align);
        switch (field.type) {
        case TYPE_VECT2:     pos += 8; break;
        case TYPE_VECT3:     pos += 12; break;
        case TYPE_BLOB:      pos += field.length; break;
        case TYPE_STRING_16: pos += field.length * 2; break;
        case TYPE_ARRAY_8:   pos += 4 + field.length; break;
        case TYPE_ARRAY_16:  pos += 4 + field.length * 2; break;
        case TYPE_ARRAY_32:  pos += 4 + field.length * 4; break;
        case TYPE_NESTED_STRUCT: {
            size_t sub_align;
            size_t sub = MsgDump_ClientFieldsSize(&fields[idx + 1], count - (idx + 1), &sub_align);
            pos += 4 + field.length * MsgDump_AlignUp(sub, sub_align);
            idx = count;
            break;
        }
        default:             pos += 4; break;
        }
    }
    *out_align = max_align;
    return pos;
}

size_t MsgDump_ClientSize(const MsgFormat *format)
{
    size_t align;
    return MsgDump_AlignUp(MsgDump_ClientFieldsSize(format->fields, format->count, &align), 4);
}

bool MsgDump_Fields(array_char_t *out, const MsgFormat *format, const uint8_t *data, size_t size, MsgLayout layout)
{
    MsgDumpReader r = { data, size, 0, layout, true };
    MsgDump_Walk(out, format->fields, format->count, &r);
    return r.ok;
}
