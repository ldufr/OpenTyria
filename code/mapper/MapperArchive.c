#pragma once

// The messages the mapper keeps: every message of every map in
// `archive/<map id>/<session>.jsonl.gz` in the output folder. A map's files are
// read again in name order when the map is entered so nothing is lost between
// sessions. `Mapper replay` and `Mapper index` read them too.
//
// Each line is a line of the trace as the tracer wrote it with less in it:
//
//   - WORLD_SIMULATION_TICK, the pings and the heartbeat are left out. They're
//     a third of the trace and say nothing about the map.
//   - `src`, `client`, `exact` and `size` are left out. They're the same on
//     every line of a mapper trace.
//   - `data` (the message as the client holds it in memory) is left out
//     unless the message has no name or its fields are truncated. `fields`
//     says the same for every other message.
//   - Movement is kept: the way the NPCs walk is their patrol and the way the
//     player walks is what aggro is measured against.
//   - `player_pos` lines are kept about once a second (MAPPER_POS_EVERY_MS)
//     or when the player moved MAPPER_POS_STEP since the last one.
//   - The mapper adds lines of its own with `"hook":"mapper"`: `map_enter`
//     (the map the player came from) and `map_exit` (where the player left
//     the map, how, and to which map). They let a map be read again on its
//     own.
//
// A file is a series of gzip members, one for every save. A crash only loses
// what wasn't saved yet. `gzip -dc` and Python's gzip module read them as one
// file.
//
// The `<map id>.jsonl` files the mapper wrote before are converted to
// `archive/<map id>/00000000-000000-legacy.jsonl.gz` the first time and moved
// to `legacy/`.

static char* Mapper_StrDupC(const char *text)
{
    size_t len = strlen(text);
    char *copy = malloc(len + 1);
    if (copy != NULL) {
        memcpy(copy, text, len + 1);
    }
    return copy;
}

#define MAPPER_POS_EVERY_MS 1000
#define MAPPER_POS_STEP     250.0f
#define MAPPER_ARCHIVE_DIR  "archive"
#define MAPPER_LEGACY_DIR   "legacy"
#define MAPPER_SEP          (PLATFORM_WINDOWS ? "\\" : "/")

// The name of the archive's files of this session and whether its first save
// empties them instead of adding to them (a replay, see
// MapperArchive_ReplayName).
static char g_MapperSession[96] = "session";
static bool g_MapperSessionTruncate;
// The files emptied by this run ("<map id>/<session>"). They hold what this
// run wrote so they're read again when their map is entered again.
static char **g_MapperWritten;

static void MapperArchive_FileKey(uint32_t map_id, const char *session, char *result, size_t size)
{
    stbsp_snprintf(result, (int)size, "%u/%s", (unsigned)map_id, session);
}

static bool MapperArchive_WrittenThisRun(uint32_t map_id, const char *session)
{
    char key[128];
    MapperArchive_FileKey(map_id, session, key, sizeof(key));
    for (size_t idx = 0; idx < stbds_arrlenu(g_MapperWritten); ++idx) {
        if (strcmp(g_MapperWritten[idx], key) == 0) {
            return true;
        }
    }
    return false;
}

// Whether a game message is left out of the archive.
static bool MapperArchive_IsNoise(bool from_server, int64_t header)
{
    if (from_server) {
        return header == 12 || header == 13 || header == 30; // PING_REQUEST, PING_REPLY, WORLD_SIMULATION_TICK
    }
    return header == 9 || header == 12 || header == 13; // PING_REPLY, HEARTBEAT, PING_REQUEST
}

static bool MapperArchive_IsSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// The end of the JSON string that starts at `start` (on its quote).
static size_t MapperArchive_StringEnd(const char *line, size_t len, size_t start)
{
    for (size_t idx = start + 1; idx < len; ++idx) {
        if (line[idx] == '\\') {
            ++idx;
        } else if (line[idx] == '"') {
            return idx + 1;
        }
    }
    return len;
}

// The end of the JSON value that starts at `start`.
static size_t MapperArchive_ValueEnd(const char *line, size_t len, size_t start)
{
    size_t idx = start;
    int depth = 0;
    while (idx < len) {
        char c = line[idx];
        if (c == '"') {
            idx = MapperArchive_StringEnd(line, len, idx);
            if (depth == 0) {
                return idx;
            }
            continue;
        }
        if (c == '{' || c == '[') {
            ++depth;
        } else if (c == '}' || c == ']') {
            if (depth == 0) {
                return idx;
            }
            if (--depth == 0) {
                return idx + 1;
            }
        } else if (c == ',' && depth == 0) {
            return idx;
        }
        ++idx;
    }
    return len;
}

// Removes the member `key` of the object of the line in `*buf` (an stb_ds
// array) with the comma that goes with it. Only the members of the object
// itself are looked at.
static void MapperArchive_RemoveKey(char **buf, const char *key)
{
    char *line = *buf;
    size_t len = stbds_arrlenu(*buf);
    size_t key_len = strlen(key);
    size_t idx = 0;
    while (idx < len && line[idx] != '{') {
        ++idx;
    }
    ++idx;
    while (idx < len) {
        while (idx < len && (MapperArchive_IsSpace(line[idx]) || line[idx] == ',')) {
            ++idx;
        }
        if (idx >= len || line[idx] != '"') {
            return;
        }
        size_t member = idx;
        size_t key_end = MapperArchive_StringEnd(line, len, idx);
        bool match = key_end - idx == key_len + 2 && memcmp(line + idx + 1, key, key_len) == 0;
        idx = key_end;
        while (idx < len && (MapperArchive_IsSpace(line[idx]) || line[idx] == ':')) {
            ++idx;
        }
        size_t value_end = MapperArchive_ValueEnd(line, len, idx);
        idx = value_end;
        if (!match) {
            continue;
        }
        size_t start = member, end = value_end;
        size_t after = end;
        while (after < len && MapperArchive_IsSpace(line[after])) {
            ++after;
        }
        if (after < len && line[after] == ',') {
            // Not the last member: its comma goes too.
            end = after + 1;
        } else {
            // The last member: the comma before it goes.
            size_t before = start;
            while (before > 0 && MapperArchive_IsSpace(line[before - 1])) {
                --before;
            }
            if (before > 0 && line[before - 1] == ',') {
                start = before - 1;
            }
        }
        memmove(line + start, line + end, len - end);
        stbds_arrsetlen(*buf, len - (end - start));
        return;
    }
}

static bool MapperArchive_LineHas(const char *line, size_t len, const char *text)
{
    size_t n = strlen(text);
    for (size_t idx = 0; idx + n <= len; ++idx) {
        if (line[idx] == text[0] && memcmp(line + idx, text, n) == 0) {
            return true;
        }
    }
    return false;
}

// The line as it's kept (see the top of the file) into `*out` (an stb_ds
// array that's emptied first).
static void MapperArchive_Slim(const char *line, size_t len, char **out)
{
    stbds_arrsetlen(*out, 0);
    while (len != 0 && (line[len - 1] == '\r' || line[len - 1] == '\n' || line[len - 1] == ' ')) {
        --len;
    }
    if (len != 0) {
        memcpy(stbds_arraddnptr(*out, len), line, len);
    }
    MapperArchive_RemoveKey(out, "src");
    MapperArchive_RemoveKey(out, "client");
    MapperArchive_RemoveKey(out, "exact");
    MapperArchive_RemoveKey(out, "size");
    size_t n = stbds_arrlenu(*out);
    bool keep_data = MapperArchive_LineHas(*out, n, "\"name\":\"unknown\"") || MapperArchive_LineHas(*out, n, "\"truncated\":true");
    if (!keep_data) {
        MapperArchive_RemoveKey(out, "data");
    }
}

// ---------------------------------------------------------------------------
// Gzip members

static void MapperArchive_PutLe32(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t)value;
    dst[1] = (uint8_t)(value >> 8);
    dst[2] = (uint8_t)(value >> 16);
    dst[3] = (uint8_t)(value >> 24);
}

// Appends `data` to `file` as one gzip member.
static int MapperArchive_WriteMember(FILE *file, const char *data, size_t len)
{
    size_t compressed_len = 0;
    int flags = (int)tdefl_create_comp_flags_from_zip_params(MZ_DEFAULT_LEVEL, -MZ_DEFAULT_WINDOW_BITS, MZ_DEFAULT_STRATEGY);
    void *compressed = tdefl_compress_mem_to_heap(data, len, &compressed_len, flags);
    if (compressed == NULL && len != 0) {
        return ERR_OUT_OF_MEMORY;
    }
    static const uint8_t header[10] = { 0x1F, 0x8B, 8, 0, 0, 0, 0, 0, 0, 0xFF };
    uint8_t trailer[8];
    MapperArchive_PutLe32(trailer, (uint32_t)mz_crc32(MZ_CRC32_INIT, (const uint8_t *)data, len));
    MapperArchive_PutLe32(trailer + 4, (uint32_t)len);
    bool ok = fwrite(header, 1, sizeof(header), file) == sizeof(header) &&
        fwrite(compressed, 1, compressed_len, file) == compressed_len &&
        fwrite(trailer, 1, sizeof(trailer), file) == sizeof(trailer) &&
        fflush(file) == 0;
    mz_free(compressed);
    return ok ? 0 : ERR_UNSUCCESSFUL;
}

// The lines of the map that weren't saved yet.
typedef struct MapperArchiveWriter {
    char  path[1024];
    // "<map id>/<session>" (see g_MapperWritten).
    char  key[128];
    // The file is emptied by the first save (a replay of a trace writes its
    // file again) instead of added to.
    bool  truncate;
    bool  opened;
    // An stb_ds array of lines ending with '\n'.
    char *pending;
} MapperArchiveWriter;

static void MapperArchive_Add(MapperArchiveWriter *writer, const char *line, size_t len)
{
    if (writer->path[0] == 0) {
        return;
    }
    memcpy(stbds_arraddnptr(writer->pending, len), line, len);
    stbds_arrput(writer->pending, '\n');
}

// Writes what's pending as a new member. Returns non-zero when it couldn't.
static int MapperArchive_Flush(MapperArchiveWriter *writer)
{
    if (writer->path[0] == 0 || stbds_arrlenu(writer->pending) == 0) {
        return 0;
    }
    FILE *file = fopen(writer->path, writer->truncate && !writer->opened ? "wb" : "ab");
    if (file == NULL) {
        return ERR_UNSUCCESSFUL;
    }
    if (!writer->opened && writer->truncate) {
        char *key = Mapper_StrDupC(writer->key);
        stbds_arrput(g_MapperWritten, key);
    }
    writer->opened = true;
    int err = MapperArchive_WriteMember(file, writer->pending, stbds_arrlenu(writer->pending));
    if (fclose(file) != 0 && err == 0) {
        err = ERR_UNSUCCESSFUL;
    }
    if (err == 0) {
        stbds_arrsetlen(writer->pending, 0);
    }
    return err;
}

static void MapperArchive_FreeWriter(MapperArchiveWriter *writer)
{
    stbds_arrfree(writer->pending);
    memset(writer, 0, sizeof(*writer));
}

// ---------------------------------------------------------------------------
// Reading

typedef void (*MapperLineFn)(const char *line, size_t len, void *param);

// Hands the complete lines of `*buf` (an stb_ds array) to `fn` and keeps the
// rest. Every line when `last`.
static void MapperArchive_EmitLines(char **buf, bool last, MapperLineFn fn, void *param)
{
    size_t len = stbds_arrlenu(*buf);
    size_t start = 0;
    for (size_t idx = 0; idx < len; ++idx) {
        if ((*buf)[idx] == '\n') {
            fn(*buf + start, idx - start, param);
            start = idx + 1;
        }
    }
    if (last && start < len) {
        fn(*buf + start, len - start, param);
        start = len;
    }
    memmove(*buf, *buf + start, len - start);
    stbds_arrsetlen(*buf, len - start);
}

static int MapperArchive_ReadAll(const char *path, uint8_t **data, size_t *size)
{
    *data = NULL;
    *size = 0;
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return ERR_UNSUCCESSFUL;
    }
    uint8_t chunk[64 * 1024];
    size_t count;
    while ((count = fread(chunk, 1, sizeof(chunk), file)) != 0) {
        memcpy(stbds_arraddnptr(*data, count), chunk, count);
    }
    fclose(file);
    *size = stbds_arrlenu(*data);
    return 0;
}

// Reads the gzip members of `data`. A damaged or cut member ends the reading:
// what came before it was read.
static void MapperArchive_ReadMembers(const uint8_t *data, size_t size, MapperLineFn fn, void *param)
{
    char *lines = NULL;
    uint8_t *out = malloc(256 * 1024);
    size_t pos = 0;
    while (out != NULL && pos + 18 <= size) {
        size_t header = Db_GzipHeaderSize(data + pos, size - pos);
        if (header == 0) {
            break;
        }
        mz_stream stream = {0};
        if (mz_inflateInit2(&stream, -MZ_DEFAULT_WINDOW_BITS) != MZ_OK) {
            break;
        }
        stream.next_in = data + pos + header;
        stream.avail_in = (unsigned int)(size - pos - header);
        int status;
        do {
            stream.next_out = out;
            stream.avail_out = 256 * 1024;
            status = mz_inflate(&stream, MZ_NO_FLUSH);
            size_t produced = 256 * 1024 - stream.avail_out;
            if (produced != 0) {
                memcpy(stbds_arraddnptr(lines, produced), out, produced);
                MapperArchive_EmitLines(&lines, false, fn, param);
            }
        } while (status == MZ_OK && (stream.avail_in != 0 || stream.avail_out == 0));
        size_t consumed = (size_t)stream.total_in;
        mz_inflateEnd(&stream);
        if (status != MZ_STREAM_END) {
            break;
        }
        pos += header + consumed + 8;
    }
    MapperArchive_EmitLines(&lines, true, fn, param);
    stbds_arrfree(lines);
    free(out);
}

static bool MapperArchive_EndsWith(const char *text, const char *suffix)
{
    size_t len = strlen(text), n = strlen(suffix);
    return len >= n && strcmp(text + len - n, suffix) == 0;
}

// Reads every line of a trace: plain or compressed with gzip.
static int MapperArchive_ReadFile(const char *path, MapperLineFn fn, void *param)
{
    uint8_t *data;
    size_t size;
    if (MapperArchive_ReadAll(path, &data, &size) != 0) {
        return ERR_UNSUCCESSFUL;
    }
    if (size >= 2 && data[0] == 0x1F && data[1] == 0x8B) {
        MapperArchive_ReadMembers(data, size, fn, param);
    } else {
        char *lines = NULL;
        if (size != 0) {
            memcpy(stbds_arraddnptr(lines, size), data, size);
        }
        MapperArchive_EmitLines(&lines, true, fn, param);
        stbds_arrfree(lines);
    }
    stbds_arrfree(data);
    return 0;
}

// ---------------------------------------------------------------------------
// The files of the archive

static void MapperArchive_MapDir(const char *out_dir, uint32_t map_id, char *result, size_t size)
{
    stbsp_snprintf(result, (int)size, "%s%s" MAPPER_ARCHIVE_DIR "%s%u", out_dir, MAPPER_SEP, MAPPER_SEP, (unsigned)map_id);
}

static int MapperArchive_CreateMapDir(const char *out_dir, uint32_t map_id, char *result, size_t size)
{
    char dir[1024];
    stbsp_snprintf(dir, sizeof(dir), "%s%s" MAPPER_ARCHIVE_DIR, out_dir, MAPPER_SEP);
    int err = sys_create_dir(dir);
    if (err != 0) {
        return err;
    }
    MapperArchive_MapDir(out_dir, map_id, result, size);
    return sys_create_dir(result);
}

static int MapperArchive_CompareNames(const void *left, const void *right)
{
    return strcmp(*(char *const *)left, *(char *const *)right);
}

// The entries of `dir` that end with `suffix` (every entry for NULL) sorted by
// name. Each one and the array are freed with MapperArchive_FreeNames.
static char** MapperArchive_ListDir(const char *dir, const char *suffix)
{
    char **names = NULL;
#if PLATFORM_WINDOWS
    char pattern[1100];
    stbsp_snprintf(pattern, sizeof(pattern), "%s\\*", dir);
    WIN32_FIND_DATAA data;
    HANDLE find = FindFirstFileA(pattern, &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            const char *name = data.cFileName;
#else
    DIR *handle = opendir(dir);
    struct dirent *entry;
    while (handle != NULL && (entry = readdir(handle)) != NULL) {
        {
            const char *name = entry->d_name;
#endif
            if (name[0] != '.' && (suffix == NULL || MapperArchive_EndsWith(name, suffix))) {
                size_t len = strlen(name);
                char *copy = malloc(len + 1);
                if (copy != NULL) {
                    memcpy(copy, name, len + 1);
                    stbds_arrput(names, copy);
                }
            }
#if PLATFORM_WINDOWS
        } while (FindNextFileA(find, &data));
        FindClose(find);
    }
#else
        }
    }
    if (handle != NULL) {
        closedir(handle);
    }
#endif
    if (stbds_arrlenu(names) > 1) {
        qsort(names, stbds_arrlenu(names), sizeof(*names), MapperArchive_CompareNames);
    }
    return names;
}

static void MapperArchive_FreeNames(char **names)
{
    for (size_t idx = 0; idx < stbds_arrlenu(names); ++idx) {
        free(names[idx]);
    }
    stbds_arrfree(names);
}

// A map id from a name that starts with one ("148.jsonl" or "148") or 0.
static uint32_t MapperArchive_MapIdOf(const char *name, const char *rest)
{
    char *end;
    unsigned long id = strtoul(name, &end, 10);
    if (end == name || strcmp(end, rest) != 0 || id == 0 || id > MAPPER_MAX_MAP_ID) {
        return 0;
    }
    return (uint32_t)id;
}

static int MapperArchive_CompareIds(const void *left, const void *right)
{
    uint32_t a = *(const uint32_t *)left, b = *(const uint32_t *)right;
    return (a > b) - (a < b);
}

// The maps that have something in the archive or a `<map id>.jsonl` of an
// older mapper, sorted.
static uint32_t* MapperArchive_ListMaps(const char *out_dir)
{
    uint32_t *ids = NULL;
    char dir[1024];
    stbsp_snprintf(dir, sizeof(dir), "%s%s" MAPPER_ARCHIVE_DIR, out_dir, MAPPER_SEP);
    char **names = MapperArchive_ListDir(dir, NULL);
    for (size_t idx = 0; idx < stbds_arrlenu(names); ++idx) {
        uint32_t id = MapperArchive_MapIdOf(names[idx], "");
        if (id != 0) {
            stbds_arrput(ids, id);
        }
    }
    MapperArchive_FreeNames(names);
    names = MapperArchive_ListDir(out_dir, ".jsonl");
    for (size_t idx = 0; idx < stbds_arrlenu(names); ++idx) {
        uint32_t id = MapperArchive_MapIdOf(names[idx], ".jsonl");
        bool found = false;
        for (size_t jdx = 0; jdx < stbds_arrlenu(ids) && !found; ++jdx) {
            found = ids[jdx] == id;
        }
        if (id != 0 && !found) {
            stbds_arrput(ids, id);
        }
    }
    MapperArchive_FreeNames(names);
    if (stbds_arrlenu(ids) > 1) {
        qsort(ids, stbds_arrlenu(ids), sizeof(*ids), MapperArchive_CompareIds);
    }
    return ids;
}

typedef struct MapperSlimWriter {
    MapperArchiveWriter *writer;
    char                *slim;
    int                  err;
} MapperSlimWriter;

static void MapperArchive_SlimLine(const char *line, size_t len, void *param)
{
    MapperSlimWriter *w = param;
    JsonArena arena = {0};
    JsonValue msg;
    if (len == 0 || !Json_Parse(line, len, &arena, &msg)) {
        JsonArena_Free(&arena);
        return;
    }
    bool skip = false;
    JsonValue *header = Json_Get(&msg, "header");
    if (Json_StrEq(Json_Get(&msg, "channel"), "game") && header != NULL && header->type == JsonType_Number) {
        bool from_server = Json_StrEq(Json_Get(&msg, "hook"), "recv");
        skip = MapperArchive_IsNoise(from_server, header->is_int ? header->i : (int64_t)header->d);
    }
    JsonArena_Free(&arena);
    if (skip) {
        return;
    }
    MapperArchive_Slim(line, len, &w->slim);
    MapperArchive_Add(w->writer, w->slim, stbds_arrlenu(w->slim));
    // Members of about a megabyte compress well and stay small in memory.
    if (stbds_arrlenu(w->writer->pending) > 1024 * 1024 && w->err == 0) {
        w->err = MapperArchive_Flush(w->writer);
    }
}

// Converts `<map id>.jsonl` of an older mapper into the archive and moves it to
// `legacy/`. Returns non-zero when it couldn't: the old file is then kept where
// it is and read as it is.
static int MapperArchive_MigrateLegacy(const char *out_dir, uint32_t map_id)
{
    char old_path[1024];
    stbsp_snprintf(old_path, sizeof(old_path), "%s%s%u.jsonl", out_dir, MAPPER_SEP, (unsigned)map_id);
    FILE *probe = fopen(old_path, "rb");
    if (probe == NULL) {
        return 0;
    }
    fclose(probe);

    char dir[1024];
    if (MapperArchive_CreateMapDir(out_dir, map_id, dir, sizeof(dir)) != 0) {
        return ERR_UNSUCCESSFUL;
    }
    MapperArchiveWriter writer = {0};
    stbsp_snprintf(writer.path, sizeof(writer.path), "%s%s00000000-000000-legacy.jsonl.gz", dir, MAPPER_SEP);
    writer.truncate = true;
    MapperSlimWriter slim = { &writer, NULL, 0 };
    int err = MapperArchive_ReadFile(old_path, MapperArchive_SlimLine, &slim);
    if (err == 0) {
        err = slim.err != 0 ? slim.err : MapperArchive_Flush(&writer);
    }
    stbds_arrfree(slim.slim);
    MapperArchive_FreeWriter(&writer);
    if (err != 0) {
        return err;
    }
    char legacy_dir[1024], new_path[1100];
    stbsp_snprintf(legacy_dir, sizeof(legacy_dir), "%s%s" MAPPER_LEGACY_DIR, out_dir, MAPPER_SEP);
    if (sys_create_dir(legacy_dir) != 0) {
        return ERR_UNSUCCESSFUL;
    }
    stbsp_snprintf(new_path, sizeof(new_path), "%s%s%u.jsonl", legacy_dir, MAPPER_SEP, (unsigned)map_id);
    remove(new_path);
    return rename(old_path, new_path) == 0 ? 0 : ERR_UNSUCCESSFUL;
}

// Reads every line kept for `map_id`: the archive in name order but the files
// of the session `skip` (NULL for none). An older `<map id>.jsonl` is
// converted first.
static void MapperArchive_ReadMap(const char *out_dir, uint32_t map_id, const char *skip, MapperLineFn fn, void *param)
{
    char old_path[1024];
    stbsp_snprintf(old_path, sizeof(old_path), "%s%s%u.jsonl", out_dir, MAPPER_SEP, (unsigned)map_id);
    if (MapperArchive_MigrateLegacy(out_dir, map_id) != 0) {
        // Read where it is. It's converted the next time.
        MapperArchive_ReadFile(old_path, fn, param);
    }
    char dir[1024];
    MapperArchive_MapDir(out_dir, map_id, dir, sizeof(dir));
    char **names = MapperArchive_ListDir(dir, ".jsonl.gz");
    char skip_name[128];
    stbsp_snprintf(skip_name, sizeof(skip_name), "%s.jsonl.gz", skip != NULL ? skip : "");
    for (size_t idx = 0; idx < stbds_arrlenu(names); ++idx) {
        if (skip != NULL && strcmp(names[idx], skip_name) == 0) {
            continue;
        }
        char path[1100];
        stbsp_snprintf(path, sizeof(path), "%s%s%s", dir, MAPPER_SEP, names[idx]);
        MapperArchive_ReadFile(path, fn, param);
    }
    MapperArchive_FreeNames(names);
}

// "20261128-191434": the session's files are named after it.
static void MapperArchive_SessionName(char *result, size_t size)
{
    UtcTime now;
    sys_get_utc_time(&now);
    stbsp_snprintf(result, (int)size, "%04d%02d%02d-%02d%02d%02d", now.year, now.month, now.day, now.hour, now.minute, now.second);
}

// The name `Mapper replay` gives the files of the trace at `path`: its name
// without the folder and the extension so replaying it again writes the same
// files.
static void MapperArchive_ReplayName(const char *path, char *result, size_t size)
{
    const char *name = path;
    for (const char *ch = path; *ch != 0; ++ch) {
        if (*ch == '/' || *ch == '\\') {
            name = ch + 1;
        }
    }
    stbsp_snprintf(result, (int)size, "replay-%s", name);
    char *dot = strstr(result, ".jsonl");
    if (dot != NULL) {
        *dot = 0;
    }
}

// The writer of `map_id` for the session `session`.
static int MapperArchive_OpenWriter(MapperArchiveWriter *writer, const char *out_dir, uint32_t map_id, const char *session, bool truncate)
{
    memset(writer, 0, sizeof(*writer));
    char dir[1024];
    int err = MapperArchive_CreateMapDir(out_dir, map_id, dir, sizeof(dir));
    if (err != 0) {
        return err;
    }
    stbsp_snprintf(writer->path, sizeof(writer->path), "%s%s%s.jsonl.gz", dir, MAPPER_SEP, session);
    MapperArchive_FileKey(map_id, session, writer->key, sizeof(writer->key));
    // A file this run wrote already is added to.
    writer->truncate = truncate && !MapperArchive_WrittenThisRun(map_id, session);
    return 0;
}

// Compresses a trace the tracer finished into `<path>.gz` and removes it.
// The trace is kept as it is when that fails.
static int MapperArchive_CompressTrace(const char *path)
{
    char gz_path[1100];
    stbsp_snprintf(gz_path, sizeof(gz_path), "%s.gz", path);
    if (Db_GzipFile(path, gz_path) != 0) {
        remove(gz_path);
        return ERR_UNSUCCESSFUL;
    }
    return remove(path) == 0 ? 0 : ERR_UNSUCCESSFUL;
}
