#pragma once

// Database backups: a consistent copy of the database (taken with SQLite's
// backup API so it works while the server runs) compressed with gzip.

#define DB_BACKUP_CHUNK (64 * 1024)
// Backups bigger than this when uncompressed aren't ones made here.
#define DB_BACKUP_MAX_SIZE ((uint64_t)4 * 1024 * 1024 * 1024)

static const uint8_t Db_SqliteMagic[16] = "SQLite format 3";

// `<backups>/OpenTyria-backup-YYYYMMDD-HHMMSS.db.gz` for the current local
// time (see Db_BackupFolder). Creates the backup folder.
void Db_DefaultBackupPath(char *result, size_t size)
{
    // A failure shows up as the backup failing to open its file.
    const char *dir = Db_BackupFolder();
    sys_create_dir(dir);

    time_t now = time(NULL);
    struct tm local;
#if PLATFORM_WINDOWS
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    stbsp_snprintf(
        result, (int)size, "%s%sOpenTyria-backup-%04d%02d%02d-%02d%02d%02d.db.gz",
        dir, PLATFORM_WINDOWS ? "\\" : "/",
        local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
}

static void Db_WriteLe32(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t)value;
    dst[1] = (uint8_t)(value >> 8);
    dst[2] = (uint8_t)(value >> 16);
    dst[3] = (uint8_t)(value >> 24);
}

static uint32_t Db_ReadLe32(const uint8_t *src)
{
    return (uint32_t)src[0] | ((uint32_t)src[1] << 8) | ((uint32_t)src[2] << 16) | ((uint32_t)src[3] << 24);
}

// Compresses `input_path` into the gzip file `output_path`.
int Db_GzipFile(const char *input_path, const char *output_path)
{
    FILE *input, *output;
    if ((input = fopen(input_path, "rb")) == NULL) {
        log_error("Couldn't open '%s'", input_path);
        return ERR_UNSUCCESSFUL;
    }
    if ((output = fopen(output_path, "wb")) == NULL) {
        log_error("Couldn't create '%s'", output_path);
        fclose(input);
        return ERR_UNSUCCESSFUL;
    }

    uint8_t *in_buf = malloc(DB_BACKUP_CHUNK);
    uint8_t *out_buf = malloc(DB_BACKUP_CHUNK);
    mz_stream stream = {0};
    int ret = 0;
    bool stream_ready = false;

    if (in_buf == NULL || out_buf == NULL) {
        ret = ERR_OUT_OF_MEMORY;
        goto cleanup;
    }

    // Raw deflate (negative window bits) wrapped in the gzip header and
    // trailer below.
    if (mz_deflateInit2(&stream, MZ_DEFAULT_LEVEL, MZ_DEFLATED, -MZ_DEFAULT_WINDOW_BITS, 9, MZ_DEFAULT_STRATEGY) != MZ_OK) {
        log_error("Couldn't start compressing '%s'", input_path);
        ret = ERR_UNSUCCESSFUL;
        goto cleanup;
    }
    stream_ready = true;

    // ID1 ID2 CM FLG MTIME(4) XFL OS. OS 255 is "unknown".
    static const uint8_t header[10] = { 0x1F, 0x8B, 8, 0, 0, 0, 0, 0, 0, 255 };
    if (fwrite(header, 1, sizeof(header), output) != sizeof(header)) {
        ret = ERR_UNSUCCESSFUL;
        goto write_error;
    }

    mz_ulong crc = MZ_CRC32_INIT;
    uint32_t total = 0;
    for (;;) {
        size_t count = fread(in_buf, 1, DB_BACKUP_CHUNK, input);
        if (ferror(input)) {
            log_error("Failed to read '%s'", input_path);
            ret = ERR_UNSUCCESSFUL;
            goto cleanup;
        }
        bool last = count < DB_BACKUP_CHUNK;
        crc = mz_crc32(crc, in_buf, count);
        total += (uint32_t)count;

        stream.next_in = in_buf;
        stream.avail_in = (unsigned int)count;
        int status;
        do {
            stream.next_out = out_buf;
            stream.avail_out = DB_BACKUP_CHUNK;
            status = mz_deflate(&stream, last ? MZ_FINISH : MZ_NO_FLUSH);
            if (status != MZ_OK && status != MZ_STREAM_END && status != MZ_BUF_ERROR) {
                log_error("Failed to compress '%s' (err: %d)", input_path, status);
                ret = ERR_UNSUCCESSFUL;
                goto cleanup;
            }
            size_t produced = DB_BACKUP_CHUNK - stream.avail_out;
            if (fwrite(out_buf, 1, produced, output) != produced) {
                ret = ERR_UNSUCCESSFUL;
                goto write_error;
            }
        } while (stream.avail_out == 0 || (last && status != MZ_STREAM_END));

        if (last) {
            break;
        }
    }

    uint8_t trailer[8];
    Db_WriteLe32(trailer, (uint32_t)crc);
    Db_WriteLe32(trailer + 4, total);
    if (fwrite(trailer, 1, sizeof(trailer), output) != sizeof(trailer)) {
        ret = ERR_UNSUCCESSFUL;
        goto write_error;
    }
    goto cleanup;

write_error:
    log_error("Failed to write '%s'", output_path);

cleanup:
    if (stream_ready) {
        mz_deflateEnd(&stream);
    }
    free(in_buf);
    free(out_buf);
    fclose(input);
    if (fclose(output) != 0 && ret == 0) {
        log_error("Failed to write '%s'", output_path);
        ret = ERR_UNSUCCESSFUL;
    }
    if (ret != 0) {
        remove(output_path);
    }
    return ret;
}

// Skips the gzip header at `data` and returns where the deflate data starts
// or 0 if it isn't a gzip file.
static size_t Db_GzipHeaderSize(const uint8_t *data, size_t size)
{
    enum { FHCRC = 2, FEXTRA = 4, FNAME = 8, FCOMMENT = 16 };
    if (size < 18 || data[0] != 0x1F || data[1] != 0x8B || data[2] != 8) {
        return 0;
    }
    uint8_t flags = data[3];
    size_t pos = 10;
    if (flags & FEXTRA) {
        if (size < pos + 2) {
            return 0;
        }
        pos += 2 + (size_t)(data[pos] | (data[pos + 1] << 8));
    }
    for (int field = 0; field < 2; ++field) {
        if (flags & (field == 0 ? FNAME : FCOMMENT)) {
            while (pos < size && data[pos] != 0) {
                ++pos;
            }
            ++pos;
        }
    }
    if (flags & FHCRC) {
        pos += 2;
    }
    return pos + 8 <= size ? pos : 0;
}

// Decompresses the gzip file `input_path` into `output_path` and checks its
// size and CRC.
int Db_GunzipFile(const char *input_path, const char *output_path)
{
    array_uint8_t content = {0};
    int ret;
    if ((ret = PatchGw_ReadFile(input_path, &content)) != 0) {
        return ret;
    }

    size_t start = Db_GzipHeaderSize(content.ptr, content.len);
    if (start == 0) {
        log_error("'%s' isn't a gzip file", input_path);
        array_free(&content);
        return ERR_UNSUCCESSFUL;
    }
    uint32_t expected_crc = Db_ReadLe32(content.ptr + content.len - 8);
    uint32_t expected_size = Db_ReadLe32(content.ptr + content.len - 4);

    FILE *output;
    if ((output = fopen(output_path, "wb")) == NULL) {
        log_error("Couldn't create '%s'", output_path);
        array_free(&content);
        return ERR_UNSUCCESSFUL;
    }

    uint8_t *out_buf = malloc(DB_BACKUP_CHUNK);
    mz_stream stream = {0};
    bool stream_ready = false;
    if (out_buf == NULL) {
        ret = ERR_OUT_OF_MEMORY;
        goto cleanup;
    }
    if (mz_inflateInit2(&stream, -MZ_DEFAULT_WINDOW_BITS) != MZ_OK) {
        log_error("Couldn't start decompressing '%s'", input_path);
        ret = ERR_UNSUCCESSFUL;
        goto cleanup;
    }
    stream_ready = true;

    stream.next_in = content.ptr + start;
    stream.avail_in = (unsigned int)(content.len - start - 8);

    mz_ulong crc = MZ_CRC32_INIT;
    uint64_t total = 0;
    int status;
    do {
        stream.next_out = out_buf;
        stream.avail_out = DB_BACKUP_CHUNK;
        status = mz_inflate(&stream, MZ_NO_FLUSH);
        if (status != MZ_OK && status != MZ_STREAM_END) {
            log_error("'%s' is damaged (err: %d)", input_path, status);
            ret = ERR_UNSUCCESSFUL;
            goto cleanup;
        }
        size_t produced = DB_BACKUP_CHUNK - stream.avail_out;
        crc = mz_crc32(crc, out_buf, produced);
        total += produced;
        if (DB_BACKUP_MAX_SIZE < total) {
            log_error("'%s' is too big to be a database backup", input_path);
            ret = ERR_UNSUCCESSFUL;
            goto cleanup;
        }
        if (fwrite(out_buf, 1, produced, output) != produced) {
            log_error("Failed to write '%s'", output_path);
            ret = ERR_UNSUCCESSFUL;
            goto cleanup;
        }
    } while (status != MZ_STREAM_END);

    if ((uint32_t)crc != expected_crc || (uint32_t)total != expected_size) {
        log_error("'%s' is damaged (its checksum doesn't match)", input_path);
        ret = ERR_UNSUCCESSFUL;
    }

cleanup:
    if (stream_ready) {
        mz_inflateEnd(&stream);
    }
    free(out_buf);
    array_free(&content);
    if (fclose(output) != 0 && ret == 0) {
        log_error("Failed to write '%s'", output_path);
        ret = ERR_UNSUCCESSFUL;
    }
    if (ret != 0) {
        remove(output_path);
    }
    return ret;
}

// Copies the database at `db_path` to `output_path` with SQLite's backup API.
static int Db_Snapshot(const char *db_path, const char *output_path)
{
    sqlite3 *src = NULL, *dst = NULL;
    int ret = 0;
    if (sqlite3_open_v2(db_path, &src, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        log_error("Couldn't open the database '%s'", db_path);
        ret = ERR_UNSUCCESSFUL;
    } else if (sqlite3_open(output_path, &dst) != SQLITE_OK) {
        log_error("Couldn't create '%s'", output_path);
        ret = ERR_UNSUCCESSFUL;
    } else {
        sqlite3_backup *backup = sqlite3_backup_init(dst, "main", src, "main");
        if (backup == NULL) {
            log_error("Couldn't copy the database: %s", sqlite3_errmsg(dst));
            ret = ERR_UNSUCCESSFUL;
        } else {
            int err;
            while ((err = sqlite3_backup_step(backup, 256)) == SQLITE_OK || err == SQLITE_BUSY || err == SQLITE_LOCKED) {
                if (err != SQLITE_OK) {
                    sqlite3_sleep(20);
                }
            }
            sqlite3_backup_finish(backup);
            if (err != SQLITE_DONE) {
                log_error("Couldn't copy the database: %s", sqlite3_errstr(err));
                ret = ERR_UNSUCCESSFUL;
            }
        }
    }
    sqlite3_close(dst);
    sqlite3_close(src);
    if (ret != 0) {
        remove(output_path);
    }
    return ret;
}

// Writes a gzip compressed copy of the database to `output_path`.
int Db_Backup(const char *db_path, const char *output_path)
{
    char snapshot[1024];
    stbsp_snprintf(snapshot, sizeof(snapshot), "%s.snapshot", db_path);
    remove(snapshot);

    int ret;
    if ((ret = Db_Snapshot(db_path, snapshot)) == 0) {
        ret = Db_GzipFile(snapshot, output_path);
    }
    remove(snapshot);
    if (ret == 0) {
        log_info("Backed up '%s' to '%s'", db_path, output_path);
    }
    return ret;
}

static bool Db_HasSqliteMagic(const char *path)
{
    FILE *file;
    if ((file = fopen(path, "rb")) == NULL) {
        return false;
    }
    uint8_t magic[sizeof(Db_SqliteMagic)];
    bool ok = fread(magic, 1, sizeof(magic), file) == sizeof(magic) && memcmp(magic, Db_SqliteMagic, sizeof(magic)) == 0;
    fclose(file);
    return ok;
}

static int Db_ReplaceFile(const char *from, const char *to)
{
#if PLATFORM_WINDOWS
    if (!MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING)) {
        log_error("Couldn't replace '%s' (err: %lu). Is the database still in use?", to, GetLastError());
        return ERR_UNSUCCESSFUL;
    }
#else
    if (rename(from, to) != 0) {
        log_error("Couldn't replace '%s' (errno: %d)", to, errno);
        return ERR_UNSUCCESSFUL;
    }
#endif
    return 0;
}

// Replaces the database at `db_path` with the backup `backup_path`. Nothing
// may have the database open. The current database is only replaced once the
// backup decompressed and looks like a database.
int Db_Restore(const char *backup_path, const char *db_path)
{
    char restored[1024];
    stbsp_snprintf(restored, sizeof(restored), "%s.restore", db_path);
    remove(restored);

    int ret;
    if ((ret = Db_GunzipFile(backup_path, restored)) != 0) {
        return ret;
    }
    if (!Db_HasSqliteMagic(restored)) {
        log_error("'%s' isn't a database backup", backup_path);
        remove(restored);
        return ERR_UNSUCCESSFUL;
    }

    if ((ret = Db_ReplaceFile(restored, db_path)) != 0) {
        remove(restored);
        return ret;
    }

    // A journal left by the old database would be applied to the new one.
    char journal[1024];
    stbsp_snprintf(journal, sizeof(journal), "%s-journal", db_path);
    remove(journal);
    log_info("Restored '%s' from '%s'", db_path, backup_path);
    return 0;
}
