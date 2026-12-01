#pragma once

// The English text of the game's encoded strings: the names of NPCs, items, and
// quests and what NPCs say. The server only sends encoded strings and the
// client turns them into text with its data files.
//
// An encoded string is a list of 16-bit words (GmText.h has their ranges):
//
//   segment  = number [key] param*
//   param    = 0x101..0x106 number       numeric (%num1% to %num6%)
//            | 0x107..0x109 chars 0x0001 literal text (%str1% to %str3%)
//            | 0x10A..0x10C string 0x0001
//                                        another encoded string (%str1% to %str3%)
//   string   = segment (0x0002 segment)* [0x0000]
//
// A number is one or more words: every word but the last has bit 0x8000 set
// and each carries `(word & 0x7FFF) - 0x100` in base 0x7F00, the most
// significant first. The first number of a segment is the string id. The key
// follows when the next word has bit 0x8000 set. It decrypts the text: names
// of NPCs and items mostly have one.
//
// The texts are in Gw.dat (or Gw.snapshot): files of 1024 records, one file
// per block of 1024 string ids and language. Gw.exe holds the list of their
// file ids: an array of 12 languages of N blocks where each entry is the file
// name (two words above 0xFF that make the file id) and two zero words.
// English is language 0. A record is:
//
//   u16 size      the bytes of the record with this header
//   u16 base      the character code 0x20 maps to (0 for UTF-16 text)
//   u8  bits      the bits per character (16 for UTF-16 text)
//   u8  unused
//   u8  data[size - 6]
//
// With a key, `data` is RC4 encrypted with a 20-byte key derived from the
// 64-bit key (MapperText_DeriveKey, transcribed from the client). Then it's
// read as little-endian `bits`-bit codes: 0 ends the text, 1 to 31 are
// MAPPER_TEXT_PUNCT and the others are `base - 0x20 + code`.
//
// A text can hold markup: %str1% and %num1% for the params, [s] and [pl:"..."]
// for plurals, [f:"..."] for the feminine form, [lbracket] and [rbracket] for
// brackets, [an] and tags like <p> and <c=@...>. MapperText_Decode writes the
// singular and masculine forms, turns <br> and <p> into new lines and drops
// the rest.

#define MAPPER_TEXT_LANGUAGES     12
#define MAPPER_TEXT_ENGLISH       0
#define MAPPER_TEXT_PER_FILE      1024
#define MAPPER_TEXT_MAX_DEPTH     8
#define MAPPER_TEXT_MAX_PARAMS    6

static const char MAPPER_TEXT_PUNCT[] = "0123456strnum()[]<>%#/:-'\" ,.!\n";

typedef struct MapperTextFile {
    bool          loaded;
    bool          missing;
    array_uint8_t data;
    // The offset of each record in `data`.
    uint32_t      offsets[MAPPER_TEXT_PER_FILE];
} MapperTextFile;

typedef struct MapperText {
    Mutex           mutex;
    bool            mutex_ready;
    bool            opened;
    bool            open_failed;
    char            error[256];
    // The Guild Wars folder or empty to find it like MapperShape does.
    char            game_dir[LAUNCHER_PATH_MAX];
    FileArchiveSet  archives;
    // The file ids of the English blocks.
    uint32_t       *file_ids;
    size_t          n_blocks;
    MapperTextFile *files;
} MapperText;

static MapperText g_MapperText;

static void MapperText_Init(void)
{
    if (!g_MapperText.mutex_ready) {
        sys_mutex_init(&g_MapperText.mutex);
        g_MapperText.mutex_ready = true;
    }
}

// The Guild Wars folder: the one picked in the launcher or the first usual
// install folder. Empty when there's none.
static void Mapper_FindGameDir(char *dir, size_t size)
{
    dir[0] = 0;
    bool found = false;
    if (Db_GetSetting(Db_DefaultPath(), DB_SETTING_DATA_DIR, dir, size, &found) != 0 || !found) {
        dir[0] = 0;
    }
    if (dir[0] == 0) {
        Launcher_FindDataFolder(dir, size);
    }
}

// The run of file names in Gw.exe (see the top of the file). It's the longest
// run of 8-byte entries {w0 > 0xFF, w1 > 0xFF, 0, 0} with a multiple of
// MAPPER_TEXT_LANGUAGES entries.
static bool MapperText_FindTable(const uint8_t *exe, size_t len, size_t *offset, size_t *count)
{
    size_t best = 0, best_offset = 0;
    for (size_t off = 0; off + 8 <= len; off += 4) {
        size_t run = 0;
        while (off + (run + 1) * 8 <= len) {
            const uint8_t *entry = exe + off + run * 8;
            uint16_t w0 = le16dec(entry), w1 = le16dec(entry + 2);
            if (w0 <= 0xFF || w1 <= 0xFF || le32dec(entry + 4) != 0) {
                break;
            }
            ++run;
        }
        if (run > best && run % MAPPER_TEXT_LANGUAGES == 0) {
            best = run;
            best_offset = off;
        }
        if (run != 0) {
            off += run * 8 - 4;
        }
    }
    *offset = best_offset;
    *count = best;
    // Gw.exe of 2026 has 101 blocks per language.
    return best >= MAPPER_TEXT_LANGUAGES * 32;
}

static bool MapperText_OpenLocked(void)
{
    MapperText *text = &g_MapperText;
    if (text->opened || text->open_failed) {
        return text->opened;
    }
    text->open_failed = true;

    char dir[LAUNCHER_PATH_MAX];
    if (text->game_dir[0] != 0) {
        stbsp_snprintf(dir, sizeof(dir), "%s", text->game_dir);
    } else {
        Mapper_FindGameDir(dir, sizeof(dir));
    }
    if (dir[0] == 0) {
        stbsp_snprintf(text->error, sizeof(text->error), "The Guild Wars folder isn't known. Pick it in the OpenTyria launcher.");
        return false;
    }

    char exe_path[LAUNCHER_PATH_MAX];
    Launcher_JoinPath(exe_path, sizeof(exe_path), dir, "Gw.exe");
    FILE *fp = fopen(exe_path, "rb");
    if (fp == NULL) {
        stbsp_snprintf(text->error, sizeof(text->error), "Couldn't open '%s'", exe_path);
        return false;
    }
    array_uint8_t exe = {0};
    uint8_t chunk[65536];
    size_t got;
    while ((got = fread(chunk, 1, sizeof(chunk), fp)) != 0) {
        uint8_t *dst = array_push(&exe, got);
        if (dst == NULL) {
            break;
        }
        memcpy(dst, chunk, got);
    }
    fclose(fp);

    size_t offset, count;
    bool found = MapperText_FindTable(exe.ptr, exe.len, &offset, &count);
    if (found) {
        text->n_blocks = count / MAPPER_TEXT_LANGUAGES;
        text->file_ids = calloc(text->n_blocks, sizeof(*text->file_ids));
        text->files = calloc(text->n_blocks, sizeof(*text->files));
        size_t first = offset + (size_t)MAPPER_TEXT_ENGLISH * text->n_blocks * 8;
        for (size_t idx = 0; text->file_ids != NULL && idx < text->n_blocks; ++idx) {
            const uint8_t *entry = exe.ptr + first + idx * 8;
            // The file id of a file name like FileHashToFileId in the client.
            text->file_ids[idx] = (uint32_t)le16dec(entry) + (uint32_t)le16dec(entry + 2) * 0xFF00u - 0xFF00FFu;
        }
    }
    array_free(&exe);
    if (!found || text->file_ids == NULL || text->files == NULL) {
        stbsp_snprintf(text->error, sizeof(text->error), "Couldn't find the list of text files in '%s'", exe_path);
        return false;
    }

    char dat[LAUNCHER_PATH_MAX], snapshot[LAUNCHER_PATH_MAX];
    Launcher_JoinPath(dat, sizeof(dat), dir, "Gw.dat");
    Launcher_JoinPath(snapshot, sizeof(snapshot), dir, "Gw.snapshot");
    // Gw.dat first so its files override the snapshot like in GameSrv.c.
    const char *paths[] = { dat, snapshot };
    if (FaSetOpen(&text->archives, paths, ARRAY_SIZE(paths)) != 0) {
        stbsp_snprintf(text->error, sizeof(text->error), "Couldn't read Gw.dat or Gw.snapshot in '%s'", dir);
        return false;
    }
    text->open_failed = false;
    text->opened = true;
    return true;
}

static MapperTextFile* MapperText_File(size_t block)
{
    MapperText *text = &g_MapperText;
    if (block >= text->n_blocks) {
        return NULL;
    }
    MapperTextFile *file = &text->files[block];
    if (!file->loaded) {
        file->loaded = true;
        file->missing = true;
        if (FaSetGetFile(&text->archives, text->file_ids[block], &file->data) == 0) {
            size_t pos = 0, idx = 0;
            for (; idx < MAPPER_TEXT_PER_FILE && pos + 4 <= file->data.len; ++idx) {
                uint16_t size = le16dec(file->data.ptr + pos);
                if (size < 4 || pos + size > file->data.len) {
                    break;
                }
                file->offsets[idx] = (uint32_t)pos;
                pos += size;
            }
            file->missing = idx != MAPPER_TEXT_PER_FILE;
        }
        if (file->missing) {
            array_free(&file->data);
        }
    }
    return file->missing ? NULL : file;
}

static uint32_t MapperText_Rol(uint32_t value, int bits)
{
    return (value << bits) | (value >> (32 - bits));
}

// The RC4 key of a 64-bit key: the key repeated to 20 bytes and mixed like
// the client does (a few rounds that look like SHA-1).
static void MapperText_DeriveKey(uint64_t key, uint8_t result[20])
{
    uint8_t key8[8];
    for (size_t idx = 0; idx < 8; ++idx) {
        key8[idx] = (uint8_t)(key >> (8 * idx));
    }
    uint8_t buf[20];
    for (size_t idx = 0; idx < 20; ++idx) {
        buf[idx] = key8[idx % 8];
    }
    uint32_t d[5];
    for (size_t idx = 0; idx < 5; ++idx) {
        d[idx] = le32dec(buf + idx * 4);
    }
    uint32_t a = d[0] + 0x9FB498B3u;
    uint32_t b = d[1] + 0x66B0CD0Du + MapperText_Rol(a, 5);
    uint32_t f = (~(a & 0x22222222u) & 0x7BF36AE2u) + 0xF33D5697u;
    uint32_t c = MapperText_Rol(b, 5) + d[2] + f;
    uint32_t a30 = MapperText_Rol(a, 30);
    uint32_t g = (((a30 ^ 0x59D148C0u) & b) ^ 0x59D148C0u) + 0xD675E47Bu;
    uint32_t b30 = MapperText_Rol(b, 30);
    uint32_t e = d[3] + MapperText_Rol(c, 5) + g;
    uint32_t h = MapperText_Rol(e, 5) + 0xB453C259u + d[0];
    uint32_t out[5];
    out[0] = (((a30 ^ b30) & c) ^ a30) + d[4] + h;
    out[1] = d[1] + e;
    out[2] = d[2] + MapperText_Rol(c, 30);
    out[3] = b30 + d[3];
    out[4] = a30 + d[4];
    for (size_t idx = 0; idx < 5; ++idx) {
        le32enc(result + idx * 4, out[idx]);
    }
}

// The text of the string `id` as UTF-16 into `out` (an stb_ds array).
static bool MapperText_Record(uint32_t id, bool has_key, uint64_t key, uint16_t **out)
{
    MapperTextFile *file = MapperText_File(id / MAPPER_TEXT_PER_FILE);
    if (file == NULL) {
        return false;
    }
    const uint8_t *rec = file->data.ptr + file->offsets[id % MAPPER_TEXT_PER_FILE];
    uint16_t size = le16dec(rec);
    if (size < 6) {
        return true;
    }
    uint16_t base = le16dec(rec + 2);
    unsigned bits = rec[4];
    if (bits == 0 || bits > 16) {
        return false;
    }
    size_t len = size - 6u;
    uint8_t *data = malloc(len + 1);
    if (data == NULL) {
        return false;
    }
    memcpy(data, rec + 6, len);
    if (has_key && key != 0) {
        uint8_t rc4_key[20];
        MapperText_DeriveKey(key, rc4_key);
        arc4_context ctx;
        arc4_setup(&ctx, rc4_key, sizeof(rc4_key));
        arc4_crypt_inplace(&ctx, data, len);
    }
    if (base == 0 && bits == 16) {
        for (size_t idx = 0; idx + 1 < len + 1 && idx + 2 <= len; idx += 2) {
            uint16_t ch = le16dec(data + idx);
            if (ch == 0) {
                break;
            }
            stbds_arrput(*out, ch);
        }
    } else {
        uint32_t acc = 0;
        unsigned n_acc = 0;
        size_t pos = 0;
        size_t n = len * 8 / bits;
        uint32_t mask = (1u << bits) - 1;
        for (size_t idx = 0; idx < n; ++idx) {
            while (n_acc <= 24) {
                if (pos < len) {
                    acc |= (uint32_t)data[pos++] << n_acc;
                }
                n_acc += 8;
            }
            uint32_t code = acc & mask;
            acc >>= bits;
            n_acc -= bits;
            if (code == 0) {
                break;
            }
            uint16_t ch = code < 0x20 ? (uint16_t)MAPPER_TEXT_PUNCT[code - 1] : (uint16_t)(base - 0x20 + code);
            stbds_arrput(*out, ch);
        }
    }
    free(data);
    return true;
}

typedef struct MapperTextParser {
    const uint16_t *ptr;
    const uint16_t *end;
    int             depth;
} MapperTextParser;

static bool MapperText_ReadNumber(MapperTextParser *p, uint64_t *result)
{
    uint64_t value = 0;
    for (;;) {
        if (p->ptr >= p->end) {
            return false;
        }
        uint16_t word = *p->ptr++;
        uint16_t digit = word & 0x7FFF;
        if (digit < 0x100) {
            return false;
        }
        value = value * 0x7F00u + (digit - 0x100u);
        if ((word & 0x8000) == 0) {
            break;
        }
    }
    *result = value;
    return true;
}

typedef struct MapperTextParams {
    uint16_t *str[3];
    bool      has_str[3];
    uint64_t  num[MAPPER_TEXT_MAX_PARAMS];
    bool      has_num[MAPPER_TEXT_MAX_PARAMS];
} MapperTextParams;

static void MapperText_FreeParams(MapperTextParams *params)
{
    for (size_t idx = 0; idx < ARRAY_SIZE(params->str); ++idx) {
        stbds_arrfree(params->str[idx]);
    }
}

static bool MapperText_String(MapperTextParser *p, bool nested, uint16_t **out);

static void MapperText_PutAscii(uint16_t **out, const char *text)
{
    for (; *text != 0; ++text) {
        stbds_arrput(*out, (uint16_t)(uint8_t)*text);
    }
}

static bool MapperText_IsWordChar(uint16_t ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch >= 0x80 || ch == '\'';
}

// Marks where [an] goes. MapperText_FixArticles turns it into "a" or "an".
#define MAPPER_TEXT_ARTICLE 0x0001

// `template` with its params and its markup, appended to `out`.
static void MapperText_Expand(const uint16_t *tmpl, size_t len, const MapperTextParams *params, uint16_t **out)
{
    bool plural = false;
    for (size_t idx = 0; idx < MAPPER_TEXT_MAX_PARAMS; ++idx) {
        if (params->has_num[idx] && params->num[idx] != 1) {
            plural = true;
            break;
        }
    }
    size_t idx = 0;
    while (idx < len) {
        uint16_t ch = tmpl[idx];
        if (ch == '%') {
            // %str1% or %num1%
            size_t end = idx + 1;
            while (end < len && end - idx < 8 && tmpl[end] != '%') {
                ++end;
            }
            if (end < len && tmpl[end] == '%' && end - idx == 5) {
                bool is_str = tmpl[idx + 1] == 's' && tmpl[idx + 2] == 't' && tmpl[idx + 3] == 'r';
                bool is_num = tmpl[idx + 1] == 'n' && tmpl[idx + 2] == 'u' && tmpl[idx + 3] == 'm';
                unsigned n = tmpl[idx + 4] - '1';
                if (is_str && n < 3 && params->has_str[n]) {
                    for (size_t k = 0; k < stbds_arrlenu(params->str[n]); ++k) {
                        stbds_arrput(*out, params->str[n][k]);
                    }
                    idx = end + 1;
                    continue;
                }
                if (is_num && n < MAPPER_TEXT_MAX_PARAMS && params->has_num[n]) {
                    char number[32];
                    stbsp_snprintf(number, sizeof(number), "%" PRIu64, params->num[n]);
                    MapperText_PutAscii(out, number);
                    idx = end + 1;
                    continue;
                }
            }
            stbds_arrput(*out, ch);
            ++idx;
        } else if (ch == '[') {
            size_t end = idx + 1;
            while (end < len && tmpl[end] != ']') {
                ++end;
            }
            if (end >= len) {
                stbds_arrput(*out, ch);
                ++idx;
                continue;
            }
            char tag[64] = {0};
            size_t n_tag = 0;
            for (size_t k = idx + 1; k < end && n_tag + 1 < sizeof(tag); ++k) {
                tag[n_tag++] = tmpl[k] < 0x80 ? (char)tmpl[k] : '?';
            }
            if (strcmp(tag, "lbracket") == 0) {
                stbds_arrput(*out, '[');
            } else if (strcmp(tag, "rbracket") == 0) {
                stbds_arrput(*out, ']');
            } else if (strcmp(tag, "an") == 0) {
                stbds_arrput(*out, MAPPER_TEXT_ARTICLE);
            } else if (strcmp(tag, "the") == 0) {
                MapperText_PutAscii(out, "the");
            } else if (plural && (strcmp(tag, "s") == 0 || strcmp(tag, "es") == 0)) {
                MapperText_PutAscii(out, tag);
            } else if (plural && strncmp(tag, "pl:\"", 4) == 0 && n_tag > 5) {
                // Replaces the word before it.
                while (stbds_arrlenu(*out) != 0 && MapperText_IsWordChar(stbds_arrlast(*out))) {
                    stbds_arrpop(*out);
                }
                for (size_t k = idx + 5; k + 1 < end; ++k) {
                    stbds_arrput(*out, tmpl[k]);
                }
            }
            // The rest ([s], [null], [proper], [f:"..."] and so on) is dropped.
            idx = end + 1;
        } else if (ch == '<') {
            size_t end = idx + 1;
            while (end < len && end - idx < 40 && tmpl[end] != '>' && tmpl[end] != '<') {
                ++end;
            }
            bool is_tag = end < len && tmpl[end] == '>' && idx + 1 < end &&
                ((tmpl[idx + 1] >= 'a' && tmpl[idx + 1] <= 'z') || tmpl[idx + 1] == '/');
            if (!is_tag) {
                stbds_arrput(*out, ch);
                ++idx;
                continue;
            }
            size_t name_len = 0;
            while (idx + 1 + name_len < end && tmpl[idx + 1 + name_len] >= 'a' && tmpl[idx + 1 + name_len] <= 'z') {
                ++name_len;
            }
            bool newline = (name_len == 1 && tmpl[idx + 1] == 'p') ||
                (name_len == 2 && tmpl[idx + 1] == 'p' && tmpl[idx + 2] == 'g') ||
                (name_len >= 2 && tmpl[idx + 1] == 'b' && tmpl[idx + 2] == 'r');
            if (newline && stbds_arrlenu(*out) != 0 && stbds_arrlast(*out) != '\n') {
                stbds_arrput(*out, '\n');
            }
            idx = end + 1;
        } else {
            stbds_arrput(*out, ch);
            ++idx;
        }
    }
}

static bool MapperText_Segment(MapperTextParser *p, uint16_t **out)
{
    uint64_t id;
    if (!MapperText_ReadNumber(p, &id) || id > UINT32_MAX) {
        return false;
    }
    uint64_t key = 0;
    bool has_key = p->ptr < p->end && (*p->ptr & 0x8000) != 0;
    if (has_key && !MapperText_ReadNumber(p, &key)) {
        return false;
    }

    MapperTextParams params = {0};
    bool ok = true;
    while (ok && p->ptr < p->end && GmText_IsParam(*p->ptr)) {
        uint16_t code = *p->ptr++;
        if (GmText_IsParamSegment(code)) {
            unsigned n = code - 0x10A;
            stbds_arrfree(params.str[n]);
            params.has_str[n] = true;
            if (++p->depth > MAPPER_TEXT_MAX_DEPTH) {
                ok = false;
            } else {
                ok = MapperText_String(p, true, &params.str[n]);
            }
            --p->depth;
            if (ok && p->ptr < p->end && *p->ptr == TERM_INTERMEDIATE) {
                ++p->ptr;
            }
        } else if (GmText_IsParamLiteral(code)) {
            unsigned n = code - 0x107;
            stbds_arrfree(params.str[n]);
            params.has_str[n] = true;
            while (p->ptr < p->end && *p->ptr != TERM_INTERMEDIATE && *p->ptr != TERM_FINAL) {
                stbds_arrput(params.str[n], *p->ptr);
                ++p->ptr;
            }
            if (p->ptr < p->end && *p->ptr == TERM_INTERMEDIATE) {
                ++p->ptr;
            }
        } else {
            unsigned n = code <= 0x106 ? code - 0x101u : code - 0x10Du;
            uint64_t value;
            ok = MapperText_ReadNumber(p, &value);
            if (ok && !params.has_num[n]) {
                params.num[n] = value;
                params.has_num[n] = true;
            }
        }
    }

    uint16_t *tmpl = NULL;
    if (ok) {
        ok = MapperText_Record((uint32_t)id, has_key, key, &tmpl);
    }
    if (ok) {
        MapperText_Expand(tmpl, stbds_arrlenu(tmpl), &params, out);
    }
    stbds_arrfree(tmpl);
    MapperText_FreeParams(&params);
    return ok;
}

// A string up to TERM_FINAL, the end, or TERM_INTERMEDIATE when it's `nested`
// (left for the caller).
static bool MapperText_String(MapperTextParser *p, bool nested, uint16_t **out)
{
    for (;;) {
        if (!MapperText_Segment(p, out)) {
            return false;
        }
        if (p->ptr >= p->end) {
            return true;
        }
        uint16_t word = *p->ptr;
        if (word == TERM_FINAL) {
            ++p->ptr;
            return true;
        } else if (word == TERM_INTERMEDIATE) {
            if (nested) {
                return true;
            }
            // Some messages end their string with it.
            ++p->ptr;
            if (p->ptr >= p->end || *p->ptr == TERM_FINAL) {
                return true;
            }
            if (*p->ptr != CONCAT_CODED) {
                return false;
            }
        } else if (word == CONCAT_LITERAL) {
            ++p->ptr;
            while (p->ptr < p->end && *p->ptr != TERM_INTERMEDIATE && *p->ptr != TERM_FINAL) {
                stbds_arrput(*out, *p->ptr);
                ++p->ptr;
            }
            if (p->ptr < p->end && *p->ptr == TERM_INTERMEDIATE && !nested) {
                ++p->ptr;
            }
            if (p->ptr >= p->end || *p->ptr != CONCAT_CODED) {
                return true;
            }
        } else if (word != CONCAT_CODED) {
            return false;
        }
        ++p->ptr; // CONCAT_CODED
    }
}

// "a" or "an" in place of MAPPER_TEXT_ARTICLE depending on the next word.
static void MapperText_FixArticles(uint16_t **text)
{
    uint16_t *src = *text;
    uint16_t *result = NULL;
    for (size_t idx = 0; idx < stbds_arrlenu(src); ++idx) {
        if (src[idx] != MAPPER_TEXT_ARTICLE) {
            stbds_arrput(result, src[idx]);
            continue;
        }
        size_t next = idx + 1;
        while (next < stbds_arrlenu(src) && src[next] == ' ') {
            ++next;
        }
        uint16_t ch = next < stbds_arrlenu(src) ? src[next] : 'x';
        bool vowel = strchr("aeiouAEIOU", ch < 0x80 ? (char)ch : 'x') != NULL && ch != 0;
        MapperText_PutAscii(&result, vowel ? "an" : "a");
    }
    stbds_arrfree(*text);
    *text = result;
}

// UTF-16 to UTF-8 (a lone surrogate becomes U+FFFD) into a new string.
static char* MapperText_ToUtf8(const uint16_t *text, size_t len)
{
    char *out = NULL;
    for (size_t idx = 0; idx < len; ++idx) {
        uint32_t cp = text[idx];
        if (cp >= 0xD800 && cp <= 0xDBFF && idx + 1 < len && text[idx + 1] >= 0xDC00 && text[idx + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (text[idx + 1] - 0xDC00);
            ++idx;
        } else if (cp >= 0xD800 && cp <= 0xDFFF) {
            cp = 0xFFFD;
        }
        if (cp < 0x80) {
            stbds_arrput(out, (char)cp);
        } else if (cp < 0x800) {
            stbds_arrput(out, (char)(0xC0 | (cp >> 6)));
            stbds_arrput(out, (char)(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            stbds_arrput(out, (char)(0xE0 | (cp >> 12)));
            stbds_arrput(out, (char)(0x80 | ((cp >> 6) & 0x3F)));
            stbds_arrput(out, (char)(0x80 | (cp & 0x3F)));
        } else {
            stbds_arrput(out, (char)(0xF0 | (cp >> 18)));
            stbds_arrput(out, (char)(0x80 | ((cp >> 12) & 0x3F)));
            stbds_arrput(out, (char)(0x80 | ((cp >> 6) & 0x3F)));
            stbds_arrput(out, (char)(0x80 | (cp & 0x3F)));
        }
    }
    char *result = malloc(stbds_arrlenu(out) + 1);
    if (result != NULL) {
        if (stbds_arrlenu(out) != 0) {
            memcpy(result, out, stbds_arrlenu(out));
        }
        result[stbds_arrlenu(out)] = 0;
    }
    stbds_arrfree(out);
    return result;
}

// Whether the game's data files could be opened. `error` says why not.
static bool MapperText_Available(char *error, size_t size)
{
    MapperText_Init();
    sys_mutex_lock(&g_MapperText.mutex);
    bool opened = MapperText_OpenLocked();
    if (!opened && error != NULL) {
        stbsp_snprintf(error, (int)size, "%s", g_MapperText.error);
    }
    sys_mutex_unlock(&g_MapperText.mutex);
    return opened;
}

// The English text of the encoded string `enc` in UTF-8 (to free) or NULL
// when it isn't an encoded string, a text is missing, or the game's data files
// can't be read. Leading and trailing spaces are dropped.
static char* MapperText_Decode(const uint16_t *enc, size_t len)
{
    while (len != 0 && enc[len - 1] == TERM_FINAL) {
        --len;
    }
    if (len == 0 || (enc[0] & 0x7FFF) < WORD_VALUE_BASE) {
        return NULL;
    }
    MapperText_Init();
    sys_mutex_lock(&g_MapperText.mutex);
    char *result = NULL;
    if (MapperText_OpenLocked()) {
        MapperTextParser p = { enc, enc + len, 0 };
        uint16_t *text = NULL;
        if (MapperText_String(&p, false, &text) && p.ptr == p.end) {
            MapperText_FixArticles(&text);
            size_t start = 0, end = stbds_arrlenu(text);
            while (start < end && (text[start] == ' ' || text[start] == '\n')) {
                ++start;
            }
            while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\n')) {
                --end;
            }
            result = MapperText_ToUtf8(text + start, end - start);
        }
        stbds_arrfree(text);
    }
    sys_mutex_unlock(&g_MapperText.mutex);
    return result;
}

// MapperText_Decode of a JSON string (the fields of a trace and the mapper's
// files hold encoded strings like that) or of an array of numbers (the way the
// manifest writes them).
static char* MapperText_DecodeJson(const JsonValue *value)
{
    if (value == NULL) {
        return NULL;
    }
    if (value->type == JsonType_String) {
        return MapperText_Decode(value->str, value->len);
    }
    if (value->type != JsonType_Array || value->count == 0 || value->count > 4096) {
        return NULL;
    }
    uint16_t *words = malloc(value->count * sizeof(*words));
    if (words == NULL) {
        return NULL;
    }
    for (size_t idx = 0; idx < value->count; ++idx) {
        const JsonValue *item = &value->items[idx];
        if (item->type != JsonType_Number || !item->is_int || item->i < 0 || item->i > 0xFFFF) {
            free(words);
            return NULL;
        }
        words[idx] = (uint16_t)item->i;
    }
    char *result = MapperText_Decode(words, value->count);
    free(words);
    return result;
}

// `text` (UTF-8) as a JSON string. Only quotes, backslashes and control
// characters are escaped so the text stays readable.
static void MapperText_AppendJsonString(char **out, const char *text)
{
    stbds_arrput(*out, '"');
    for (const unsigned char *ch = (const unsigned char *)text; *ch != 0; ++ch) {
        if (*ch == '"' || *ch == '\\') {
            stbds_arrput(*out, '\\');
            stbds_arrput(*out, (char)*ch);
        } else if (*ch == '\n') {
            Json_Appendf(out, "\\n");
        } else if (*ch < 0x20) {
            Json_Appendf(out, "\\u%04X", *ch);
        } else {
            stbds_arrput(*out, (char)*ch);
        }
    }
    stbds_arrput(*out, '"');
}

// Appends `, "<field>": "<text>"` for the encoded string `value` or nothing
// when it can't be decoded.
static void MapperText_AppendField(char **out, const char *field, const JsonValue *value)
{
    char *text = MapperText_DecodeJson(value);
    if (text == NULL) {
        return;
    }
    Json_Appendf(out, ", \"%s\": ", field);
    MapperText_AppendJsonString(out, text);
    free(text);
}

// ---------------------------------------------------------------------------
// `Mapper text`

typedef struct MapperTextFound {
    char  path[64];
    char *text;
} MapperTextFound;

// Every string field of `fields` (the `fields` of a trace line) that decodes.
// `path` is the index of the field and the indices inside nested fields
// joined by dots.
static void MapperText_FindFields(const JsonValue *value, const char *path, MapperTextFound **found)
{
    if (value->type == JsonType_Array) {
        for (size_t idx = 0; idx < value->count; ++idx) {
            char sub[64];
            if (path[0] != 0) {
                stbsp_snprintf(sub, sizeof(sub), "%s.%zu", path, idx);
            } else {
                stbsp_snprintf(sub, sizeof(sub), "%zu", idx);
            }
            MapperText_FindFields(&value->items[idx], sub, found);
        }
        return;
    }
    if (value->type != JsonType_Object) {
        return;
    }
    const JsonValue *v = Json_Get(value, "v");
    if (v == NULL) {
        return;
    }
    if (Json_StrEq(Json_Get(value, "t"), "string") && v->type == JsonType_String) {
        char *text = MapperText_Decode(v->str, v->len);
        if (text != NULL) {
            MapperTextFound entry = {0};
            stbsp_snprintf(entry.path, sizeof(entry.path), "%s", path);
            entry.text = text;
            stbds_arrput(*found, entry);
        }
    } else if (v->type == JsonType_Array) {
        MapperText_FindFields(v, path, found);
    }
}

// The text of the field `index` of `fields` (the values of the fields of a
// message like the mapper's files keep them) or NULL.
static char* MapperText_FieldInFields(const char *fields, size_t index)
{
    if (fields == NULL) {
        return NULL;
    }
    JsonArena arena = {0};
    JsonValue value;
    char *result = NULL;
    if (Json_Parse(fields, strlen(fields), &arena, &value) && value.type == JsonType_Array && index < value.count) {
        result = MapperText_DecodeJson(&value.items[index]);
    }
    JsonArena_Free(&arena);
    return result;
}

// Appends `,<sep>"<key>": "<text>"` when `text` isn't NULL and frees it.
static void MapperText_AppendOwned(char **out, const char *sep, const char *key, char *text)
{
    if (text != NULL) {
        Json_Appendf(out, ",%s\"%s\": ", sep, key);
        MapperText_AppendJsonString(out, text);
        free(text);
    }
}

// Copies the trace `in` to `out` with `"texts": {"<field>": "<text>", ...}`
// added to every line that has an encoded string that decodes.
static int MapperText_AnnotateTrace(const char *in_path, const char *out_path)
{
    FILE *in = fopen(in_path, "rb");
    if (in == NULL) {
        fprintf(stderr, "Couldn't open '%s'\n", in_path);
        return 1;
    }
    FILE *out = out_path != NULL ? fopen(out_path, "wb") : stdout;
    if (out == NULL) {
        fprintf(stderr, "Couldn't create '%s'\n", out_path);
        fclose(in);
        return 1;
    }
    size_t lines = 0, annotated = 0;
    char *line = NULL;
    char *extra = NULL;
    int ch;
    bool more = true;
    while (more) {
        stbds_arrsetlen(line, 0);
        while ((ch = fgetc(in)) != EOF && ch != '\n') {
            stbds_arrput(line, (char)ch);
        }
        more = ch != EOF;
        size_t len = stbds_arrlenu(line);
        while (len != 0 && (line[len - 1] == '\r' || line[len - 1] == ' ')) {
            --len;
        }
        if (len == 0) {
            if (more) {
                fputc('\n', out);
            }
            continue;
        }
        ++lines;
        JsonArena arena = {0};
        JsonValue msg;
        MapperTextFound *found = NULL;
        const JsonValue *fields;
        if (Json_Parse(line, len, &arena, &msg) && msg.type == JsonType_Object &&
            (fields = Json_Get(&msg, "fields")) != NULL && line[len - 1] == '}') {
            MapperText_FindFields(fields, "", &found);
        }
        JsonArena_Free(&arena);
        if (stbds_arrlenu(found) == 0) {
            fwrite(line, 1, len, out);
        } else {
            ++annotated;
            stbds_arrsetlen(extra, 0);
            Json_Appendf(&extra, ",\"texts\":{");
            for (size_t idx = 0; idx < stbds_arrlenu(found); ++idx) {
                Json_Appendf(&extra, "%s\"%s\":", idx ? "," : "", found[idx].path);
                MapperText_AppendJsonString(&extra, found[idx].text);
                free(found[idx].text);
            }
            Json_Appendf(&extra, "}}");
            fwrite(line, 1, len - 1, out);
            fwrite(extra, 1, stbds_arrlenu(extra), out);
        }
        stbds_arrfree(found);
        fputc('\n', out);
    }
    stbds_arrfree(line);
    stbds_arrfree(extra);
    fclose(in);
    if (out != stdout) {
        fclose(out);
        printf("%zu of %zu lines got texts in '%s'.\n", annotated, lines, out_path);
    }
    return 0;
}

// The words of an encoded string from the command line: numbers (decimal or
// 0x hex) separated by spaces or commas, with or without brackets, or a JSON
// string like the traces write them.
static bool MapperText_ParseWords(int argc, char **argv, uint16_t **words)
{
    for (int arg = 0; arg < argc; ++arg) {
        const char *text = argv[arg];
        if (text[0] == '"') {
            JsonArena arena = {0};
            JsonValue value;
            bool ok = Json_Parse(text, strlen(text), &arena, &value) && value.type == JsonType_String;
            for (size_t idx = 0; ok && idx < value.len; ++idx) {
                stbds_arrput(*words, value.str[idx]);
            }
            JsonArena_Free(&arena);
            if (!ok) {
                return false;
            }
            continue;
        }
        const char *ptr = text;
        while (*ptr != 0) {
            if (*ptr == ',' || *ptr == ' ' || *ptr == '[' || *ptr == ']') {
                ++ptr;
                continue;
            }
            char *end;
            unsigned long value = strtoul(ptr, &end, 0);
            if (end == ptr || value > 0xFFFF) {
                return false;
            }
            stbds_arrput(*words, (uint16_t)value);
            ptr = end;
        }
    }
    return stbds_arrlenu(*words) != 0;
}

static void MapperText_PrintUsage(FILE *out)
{
    fprintf(out,
        "Usage: Mapper text [--gw-dir DIR] WORD...\n"
        "       Mapper text [--gw-dir DIR] --trace TRACE [-o OUT]\n"
        "\n"
        "Prints the English text of an encoded string: its 16-bit words in decimal or\n"
        "0x hex separated by spaces or commas (like the \"name\" arrays of the manifests)\n"
        "or a JSON string like the traces write them. For example:\n"
        "\n"
        "  Mapper text 33025,18089,59806,36616,8252\n"
        "\n"
        "With --trace it copies the trace to OUT (or the standard output) and adds\n"
        "\"texts\": {\"<field>\": \"<text>\"} to every line with a string that decodes.\n"
        "<field> is the index in \"fields\" (and in nested fields, joined by dots).\n"
        "\n"
        "The texts come from Gw.exe and Gw.dat (or Gw.snapshot) in DIR, by default the\n"
        "Guild Wars folder picked in the launcher.\n");
}

static int Mapper_TextMain(int argc, char **argv)
{
    const char *trace = NULL;
    const char *out = NULL;
    int first_word = -1;
    for (int idx = 1; idx < argc; ++idx) {
        if (strcmp(argv[idx], "--gw-dir") == 0 && idx + 1 < argc) {
            stbsp_snprintf(g_MapperText.game_dir, sizeof(g_MapperText.game_dir), "%s", argv[++idx]);
        } else if (strcmp(argv[idx], "--trace") == 0 && idx + 1 < argc) {
            trace = argv[++idx];
        } else if (strcmp(argv[idx], "-o") == 0 && idx + 1 < argc) {
            out = argv[++idx];
        } else if (strcmp(argv[idx], "--help") == 0 || strcmp(argv[idx], "-h") == 0) {
            MapperText_PrintUsage(stdout);
            return 0;
        } else {
            first_word = idx;
            break;
        }
    }
    char error[256];
    if (!MapperText_Available(error, sizeof(error))) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    if (trace != NULL) {
        return MapperText_AnnotateTrace(trace, out);
    }
    if (first_word < 0) {
        MapperText_PrintUsage(stderr);
        return 2;
    }
    uint16_t *words = NULL;
    if (!MapperText_ParseWords(argc - first_word, argv + first_word, &words)) {
        fprintf(stderr, "Expected 16-bit numbers or a JSON string\n");
        stbds_arrfree(words);
        return 2;
    }
    char *text = MapperText_Decode(words, stbds_arrlenu(words));
    stbds_arrfree(words);
    if (text == NULL) {
        fprintf(stderr, "It isn't an encoded string or a text it names isn't in the game's files\n");
        return 1;
    }
    printf("%s\n", text);
    free(text);
    return 0;
}
