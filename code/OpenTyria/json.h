#pragma once

// A small JSON reader and writer. It reads the trace lines and the map
// manifests (see GmMapManifest.h). Strings are kept as UTF-16 code units since
// that's what the game uses.

typedef enum JsonType {
    JsonType_Null,
    JsonType_Bool,
    JsonType_Number,
    JsonType_String,
    JsonType_Array,
    JsonType_Object,
} JsonType;

typedef struct JsonValue JsonValue;
typedef struct JsonMember JsonMember;

struct JsonValue {
    JsonType type;
    bool     boolean;
    // A number without a fraction or an exponent is an integer like in Python.
    bool     is_int;
    int64_t  i;
    double   d;
    uint16_t *str;
    size_t    len;
    // The elements of an array or the members of an object.
    JsonValue  *items;
    JsonMember *members;
    size_t      count;
};

struct JsonMember {
    uint16_t *key;
    size_t    key_len;
    JsonValue value;
};

typedef struct JsonBlock {
    struct JsonBlock *next;
    size_t            used;
    size_t            size;
} JsonBlock;

// Every value of a document lives in its arena. JsonArena_Free frees them all.
typedef struct JsonArena {
    JsonBlock *blocks;
} JsonArena;

// The deepest nesting Json_Parse accepts.
#define JSON_MAX_DEPTH 64

void  JsonArena_Free(JsonArena *arena);

// Parses a whole document. Only spaces may follow the value. Returns false on
// invalid JSON, nesting deeper than JSON_MAX_DEPTH or when out of memory. The
// values are allocated in `arena` even when it fails.
bool  Json_Parse(const char *text, size_t len, JsonArena *arena, JsonValue *result);

// The member `key` of an object or NULL.
JsonValue* Json_Get(const JsonValue *object, const char *key);
bool  Json_StrEq(const JsonValue *value, const char *text);
bool  Json_Equal(const JsonValue *left, const JsonValue *right);
int   Json_HexDigit(char c);

// Appends `value` to the stb_ds array `*out` without a null character.
// Strings escape everything outside printable ASCII as \uXXXX.
void  Json_Write(char **out, const JsonValue *value);
// Appends a string of UTF-16 code units the way Json_Write does.
void  Json_WriteString(char **out, const uint16_t *str, size_t len);
// Appends printf-style text to the stb_ds array `*out`.
void  Json_Appendf(char **out, const char *fmt, ...);
