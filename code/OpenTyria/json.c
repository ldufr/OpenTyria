#pragma once

// The data of a block starts after its header aligned like malloc aligns.
#define JSON_BLOCK_HEADER (((sizeof(JsonBlock) + 15) / 16) * 16)

// NULL when out of memory.
static void* JsonArena_Alloc(JsonArena *arena, size_t size)
{
    size = (size + 15) & ~(size_t)15;
    JsonBlock *block = arena->blocks;
    if (block == NULL || block->size - block->used < size) {
        size_t block_size = max_size_t(size, 64 * 1024);
        if ((block = malloc(JSON_BLOCK_HEADER + block_size)) == NULL) {
            return NULL;
        }
        block->next = arena->blocks;
        block->used = 0;
        block->size = block_size;
        arena->blocks = block;
    }
    void *ptr = (uint8_t *)block + JSON_BLOCK_HEADER + block->used;
    block->used += size;
    return ptr;
}

void JsonArena_Free(JsonArena *arena)
{
    JsonBlock *block = arena->blocks;
    while (block != NULL) {
        JsonBlock *next = block->next;
        free(block);
        block = next;
    }
    arena->blocks = NULL;
}

typedef struct JsonParser {
    const char *ptr;
    const char *end;
    JsonArena  *arena;
} JsonParser;

static void Json_SkipSpaces(JsonParser *p)
{
    while (p->ptr < p->end && (*p->ptr == ' ' || *p->ptr == '\t' || *p->ptr == '\r' || *p->ptr == '\n')) {
        ++p->ptr;
    }
}

static bool Json_Accept(JsonParser *p, char c)
{
    Json_SkipSpaces(p);
    if (p->ptr < p->end && *p->ptr == c) {
        ++p->ptr;
        return true;
    }
    return false;
}

static bool Json_AcceptWord(JsonParser *p, const char *word)
{
    size_t len = strlen(word);
    if ((size_t)(p->end - p->ptr) >= len && memcmp(p->ptr, word, len) == 0) {
        p->ptr += len;
        return true;
    }
    return false;
}

int Json_HexDigit(char c)
{
    if ('0' <= c && c <= '9')
        return c - '0';
    if ('a' <= (c | 0x20) && (c | 0x20) <= 'f')
        return (c | 0x20) - 'a' + 10;
    return -1;
}

// Called after the opening quote.
static bool Json_ParseString(JsonParser *p, uint16_t **str, size_t *len)
{
    // The text has at least as many bytes as the string has code units.
    const char *start = p->ptr;
    while (p->ptr < p->end && *p->ptr != '"') {
        p->ptr += *p->ptr == '\\' ? 2 : 1;
    }
    if (p->ptr >= p->end) {
        return false;
    }
    const char *stop = p->ptr++;

    uint16_t *out = JsonArena_Alloc(p->arena, (size_t)(stop - start) * sizeof(*out) + 1);
    if (out == NULL) {
        return false;
    }
    size_t count = 0;
    for (const char *src = start; src < stop;) {
        uint8_t c = (uint8_t)*src++;
        if (c == '\\') {
            char esc = *src++;
            switch (esc) {
            case '"':  out[count++] = '"'; break;
            case '\\': out[count++] = '\\'; break;
            case '/':  out[count++] = '/'; break;
            case 'b':  out[count++] = '\b'; break;
            case 'f':  out[count++] = '\f'; break;
            case 'n':  out[count++] = '\n'; break;
            case 'r':  out[count++] = '\r'; break;
            case 't':  out[count++] = '\t'; break;
            case 'u': {
                if (stop - src < 4)
                    return false;
                uint16_t unit = 0;
                for (int idx = 0; idx < 4; ++idx) {
                    int digit = Json_HexDigit(src[idx]);
                    if (digit < 0)
                        return false;
                    unit = (uint16_t)(unit * 16 + digit);
                }
                src += 4;
                out[count++] = unit;
                break;
            }
            default:
                return false;
            }
        } else if (c < 0x80) {
            out[count++] = c;
        } else {
            // UTF-8. A bad sequence becomes U+FFFD.
            uint32_t cp = 0xFFFD;
            int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : -1;
            if (extra > 0 && stop - src >= extra) {
                cp = c & (0x3F >> extra);
                for (int idx = 0; idx < extra; ++idx) {
                    cp = (cp << 6) | ((uint8_t)*src++ & 0x3F);
                }
            }
            if (cp >= 0x10000) {
                cp -= 0x10000;
                out[count++] = (uint16_t)(0xD800 | (cp >> 10));
                out[count++] = (uint16_t)(0xDC00 | (cp & 0x3FF));
            } else {
                out[count++] = (uint16_t)cp;
            }
        }
    }
    *str = out;
    *len = count;
    return true;
}

static bool Json_ParseValue(JsonParser *p, JsonValue *value, int depth);

static bool Json_ParseArray(JsonParser *p, JsonValue *value, int depth)
{
    JsonValue *items = NULL;
    bool ok = true;
    if (!Json_Accept(p, ']')) {
        do {
            JsonValue item;
            if (!(ok = Json_ParseValue(p, &item, depth + 1)))
                break;
            stbds_arrput(items, item);
        } while (Json_Accept(p, ','));
        ok = ok && Json_Accept(p, ']');
    }
    value->type = JsonType_Array;
    value->count = stbds_arrlenu(items);
    value->items = JsonArena_Alloc(p->arena, value->count * sizeof(*items) + 1);
    if (value->items == NULL) {
        value->count = 0;
        ok = false;
    } else if (value->count != 0) {
        memcpy(value->items, items, value->count * sizeof(*items));
    }
    stbds_arrfree(items);
    return ok;
}

static bool Json_ParseObject(JsonParser *p, JsonValue *value, int depth)
{
    JsonMember *members = NULL;
    bool ok = true;
    if (!Json_Accept(p, '}')) {
        do {
            JsonMember member;
            if (!(ok = Json_Accept(p, '"') && Json_ParseString(p, &member.key, &member.key_len) &&
                       Json_Accept(p, ':') && Json_ParseValue(p, &member.value, depth + 1)))
                break;
            stbds_arrput(members, member);
        } while (Json_Accept(p, ','));
        ok = ok && Json_Accept(p, '}');
    }
    value->type = JsonType_Object;
    value->count = stbds_arrlenu(members);
    value->members = JsonArena_Alloc(p->arena, value->count * sizeof(*members) + 1);
    if (value->members == NULL) {
        value->count = 0;
        ok = false;
    } else if (value->count != 0) {
        memcpy(value->members, members, value->count * sizeof(*members));
    }
    stbds_arrfree(members);
    return ok;
}

static bool Json_ParseNumber(JsonParser *p, JsonValue *value)
{
    const char *start = p->ptr;
    bool is_int = true;
    if (p->ptr < p->end && *p->ptr == '-')
        ++p->ptr;
    while (p->ptr < p->end) {
        char c = *p->ptr;
        if (c == '.' || c == 'e' || c == 'E' || c == '+' || (c == '-' && p->ptr != start)) {
            is_int = false;
        } else if (c < '0' || '9' < c) {
            break;
        }
        ++p->ptr;
    }
    char text[64];
    size_t len = (size_t)(p->ptr - start);
    if (len == 0 || len >= sizeof(text)) {
        return false;
    }
    memcpy(text, start, len);
    text[len] = '\0';

    char *end;
    value->type = JsonType_Number;
    value->d = strtod(text, &end);
    if (end != text + len) {
        return false;
    }
    value->is_int = is_int;
    if (is_int) {
        value->i = strtoll(text, NULL, 10);
    }
    return true;
}

static bool Json_ParseValue(JsonParser *p, JsonValue *value, int depth)
{
    memset(value, 0, sizeof(*value));
    if (depth > JSON_MAX_DEPTH) {
        return false;
    }
    Json_SkipSpaces(p);
    if (p->ptr >= p->end) {
        return false;
    }
    char c = *p->ptr;
    if (c == '{') {
        ++p->ptr;
        return Json_ParseObject(p, value, depth);
    } else if (c == '[') {
        ++p->ptr;
        return Json_ParseArray(p, value, depth);
    } else if (c == '"') {
        ++p->ptr;
        value->type = JsonType_String;
        return Json_ParseString(p, &value->str, &value->len);
    } else if (c == '-' || ('0' <= c && c <= '9')) {
        return Json_ParseNumber(p, value);
    } else if (Json_AcceptWord(p, "true")) {
        value->type = JsonType_Bool;
        value->boolean = true;
        return true;
    } else if (Json_AcceptWord(p, "false")) {
        value->type = JsonType_Bool;
        return true;
    } else if (Json_AcceptWord(p, "null")) {
        value->type = JsonType_Null;
        return true;
    }
    return false;
}

bool Json_Parse(const char *text, size_t len, JsonArena *arena, JsonValue *result)
{
    JsonParser parser = { text, text + len, arena };
    if (!Json_ParseValue(&parser, result, 0)) {
        return false;
    }
    Json_SkipSpaces(&parser);
    return parser.ptr == parser.end;
}

bool Json_StrEq(const JsonValue *value, const char *text)
{
    if (value == NULL || value->type != JsonType_String || value->len != strlen(text)) {
        return false;
    }
    for (size_t idx = 0; idx < value->len; ++idx) {
        if (value->str[idx] != (uint8_t)text[idx]) {
            return false;
        }
    }
    return true;
}

JsonValue* Json_Get(const JsonValue *object, const char *key)
{
    if (object == NULL || object->type != JsonType_Object) {
        return NULL;
    }
    size_t key_len = strlen(key);
    for (size_t idx = 0; idx < object->count; ++idx) {
        JsonMember *member = &object->members[idx];
        if (member->key_len != key_len) {
            continue;
        }
        size_t pos = 0;
        while (pos < key_len && member->key[pos] == (uint8_t)key[pos]) {
            ++pos;
        }
        if (pos == key_len) {
            return &member->value;
        }
    }
    return NULL;
}

bool Json_Equal(const JsonValue *left, const JsonValue *right)
{
    if (left->type != right->type) {
        return false;
    }
    switch (left->type) {
    case JsonType_Null:
        return true;
    case JsonType_Bool:
        return left->boolean == right->boolean;
    case JsonType_Number:
        if (left->is_int && right->is_int)
            return left->i == right->i;
        return left->d == right->d;
    case JsonType_String:
        return left->len == right->len && memcmp(left->str, right->str, left->len * sizeof(*left->str)) == 0;
    case JsonType_Array:
        if (left->count != right->count)
            return false;
        for (size_t idx = 0; idx < left->count; ++idx) {
            if (!Json_Equal(&left->items[idx], &right->items[idx]))
                return false;
        }
        return true;
    case JsonType_Object:
        if (left->count != right->count)
            return false;
        for (size_t idx = 0; idx < left->count; ++idx) {
            const JsonMember *member = &left->members[idx];
            const JsonMember *other = NULL;
            for (size_t jdx = 0; jdx < right->count; ++jdx) {
                if (right->members[jdx].key_len == member->key_len &&
                    memcmp(right->members[jdx].key, member->key, member->key_len * sizeof(*member->key)) == 0) {
                    other = &right->members[jdx];
                    break;
                }
            }
            if (other == NULL || !Json_Equal(&member->value, &other->value))
                return false;
        }
        return true;
    }
    return false;
}

void Json_Appendf(char **out, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int len = vsnprintf(NULL, 0, fmt, args);
    va_end(args);
    if (len < 0) {
        return;
    }
    size_t at = stbds_arrlenu(*out);
    stbds_arrsetlen(*out, at + (size_t)len + 1);
    va_start(args, fmt);
    vsnprintf(*out + at, (size_t)len + 1, fmt, args);
    va_end(args);
    // Drops the null character.
    stbds_arrsetlen(*out, at + (size_t)len);
}

void Json_WriteString(char **out, const uint16_t *str, size_t len)
{
    stbds_arrput(*out, '"');
    for (size_t idx = 0; idx < len; ++idx) {
        uint16_t ch = str[idx];
        if (ch == '"' || ch == '\\') {
            stbds_arrput(*out, '\\');
            stbds_arrput(*out, (char)ch);
        } else if (0x20 <= ch && ch < 0x7F) {
            stbds_arrput(*out, (char)ch);
        } else {
            Json_Appendf(out, "\\u%04X", ch);
        }
    }
    stbds_arrput(*out, '"');
}

void Json_Write(char **out, const JsonValue *value)
{
    switch (value->type) {
    case JsonType_Null:
        Json_Appendf(out, "null");
        break;
    case JsonType_Bool:
        Json_Appendf(out, value->boolean ? "true" : "false");
        break;
    case JsonType_Number:
        if (value->is_int) {
            Json_Appendf(out, "%" PRId64, value->i);
        } else {
            Json_Appendf(out, "%.17g", value->d);
        }
        break;
    case JsonType_String:
        Json_WriteString(out, value->str, value->len);
        break;
    case JsonType_Array:
        stbds_arrput(*out, '[');
        for (size_t idx = 0; idx < value->count; ++idx) {
            if (idx != 0) {
                stbds_arrput(*out, ',');
            }
            Json_Write(out, &value->items[idx]);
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
            Json_Write(out, &value->members[idx].value);
        }
        stbds_arrput(*out, '}');
        break;
    }
}
