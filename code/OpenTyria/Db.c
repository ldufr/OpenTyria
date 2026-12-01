#pragma once

int sqlite3_column_uuid(sqlite3_stmt *stmt, int iCol, GmUuid *result)
{
    const char *text_value = (const char *)sqlite3_column_text(stmt, iCol);
    if (text_value == NULL || !uuid_parse(result, text_value, strlen(text_value))) {
        return ERR_SERVER_ERROR;
    } else {
        return ERR_OK;
    }
}

int sqlite3_column_uuid_or(sqlite3_stmt *stmt, int iCol, GmUuid def, GmUuid *result)
{
    if (sqlite3_column_uuid(stmt, iCol, result) != 0) {
        *result = def;
    }
    return ERR_OK;
}

int sqlite3_column_bool(sqlite3_stmt *stmt, int iCol, bool *result)
{
    int value = sqlite3_column_int(stmt, iCol);
    if (value == 0) {
        *result = false;
    } else if (value == 1) {
        *result = true;
    } else {
        return ERR_SERVER_ERROR;
    }
    return ERR_OK;
}

int sqlite3_column_u16_array(sqlite3_stmt *stmt, int iCol, uint16_t *buffer, size_t size, size_t *ret)
{
    int err;

    if ((err = sqlite3_column_bytes(stmt, iCol)) < 0) {
        log_warn("sqlite3_column_bytes returned a value less than 0 (%d)", err);
        return ERR_UNSUCCESSFUL;
    }

    size_t length = (size_t)err / 2;
    if (size < length) {
        return ERR_BUFFER_TOO_SMALL;
    }

    const uint16_t *blob;
    if ((blob = sqlite3_column_blob(stmt, iCol)) == NULL) {
        *ret = 0;
        return ERR_OK;
    }

    *ret = length;
    memcpy_u16(buffer, blob, length);
    return ERR_OK;
}

// `size` is the number of uint32_t in the bitmap. A blob shorter than the
// bitmap leaves the rest cleared.
#define sqlite3_column_bitmap(stmt, iCol, bm) \
    sqlite3_column_bitmap_impl((stmt), (iCol), (bm)->bitmap, ARRAY_SIZE((bm)->bitmap))

int sqlite3_column_bitmap_impl(sqlite3_stmt *stmt, int iCol, uint32_t *buffer, size_t size)
{
    int err;

    if ((err = sqlite3_column_bytes(stmt, iCol)) < 0) {
        log_warn("sqlite3_column_bytes returned a value less than 0 (%d)", err);
        return ERR_UNSUCCESSFUL;
    }

    size_t length = (size_t)err / sizeof(uint32_t);
    if (size < length) {
        log_error("Bitmap blob in column %d has %d bytes but the bitmap holds %zu", iCol, err, size * sizeof(uint32_t));
        return ERR_BUFFER_TOO_SMALL;
    }

    memset(buffer, 0, size * sizeof(uint32_t));

    const uint32_t *blob;
    if ((blob = sqlite3_column_blob(stmt, iCol)) == NULL) {
        return ERR_OK;
    }

    memcpy_u32(buffer, blob, length);
    return ERR_OK;
}

int sqlite3_column_u32_array(sqlite3_stmt *stmt, int iCol, uint32_t *buffer, size_t size, size_t *ret)
{
    int err;

    if ((err = sqlite3_column_bytes(stmt, iCol)) < 0) {
        log_warn("sqlite3_column_bytes returned a value less than 0 (%d)", err);
        return ERR_UNSUCCESSFUL;
    }

    size_t length = (size_t)err / 4;
    if (size < length) {
        return ERR_BUFFER_TOO_SMALL;
    }

    const uint32_t *blob;
    if ((blob = sqlite3_column_blob(stmt, iCol)) == NULL) {
        *ret = 0;
        return ERR_OK;
    }

    *ret = length;
    memcpy_u32(buffer, blob, length);
    return ERR_OK;
}

int sqlite3_column_u8_array(sqlite3_stmt *stmt, int iCol, uint8_t *buffer, size_t size, size_t *ret)
{
    int err;

    if ((err = sqlite3_column_bytes(stmt, iCol)) < 0) {
        log_warn("sqlite3_column_bytes returned a value less than 0 (%d)", err);
        return ERR_UNSUCCESSFUL;
    }

    size_t length = (size_t)err;
    if (size < length) {
        return ERR_BUFFER_TOO_SMALL;
    }

    const uint8_t *blob;
    if ((blob = sqlite3_column_blob(stmt, iCol)) == NULL) {
        *ret = 0;
        return ERR_OK;
    }

    *ret = length;
    memcpy(buffer, blob, length);
    return ERR_OK;
}

int sqlite3_column_i64(sqlite3_stmt *stmt, int iCol, int64_t *result)
{
    *result = sqlite3_column_int64(stmt, iCol);
    return ERR_OK;
}

int sqlite3_column_u32(sqlite3_stmt *stmt, int iCol, uint32_t *result)
{
    int64_t value = sqlite3_column_int64(stmt, iCol);
    if (value < 0 || (int64_t)UINT32_MAX < value) {
        return ERR_SERVER_ERROR;
    }
    *result = (uint32_t)value;
    return ERR_OK;
}

int sqlite3_column_u16(sqlite3_stmt *stmt, int iCol, uint16_t *result)
{
    int value = sqlite3_column_int(stmt, iCol);
    if (value < 0 || UINT16_MAX < value) {
        return ERR_SERVER_ERROR;
    }
    *result = (uint16_t)value;
    return ERR_OK;
}

int sqlite3_column_u8(sqlite3_stmt *stmt, int iCol, uint8_t *result)
{
    int value = sqlite3_column_int(stmt, iCol);
    if (value < 0 || UINT8_MAX < value) {
        return ERR_SERVER_ERROR;
    }
    *result = (uint8_t)value;
    return ERR_OK;
}

int sqlite3_bind_uuid(sqlite3_stmt *stmt, int iCol, GmUuid uid)
{
    char buffer[UUID_STRING_LEN + 1];
    uuid_snprint(buffer, sizeof(buffer), &uid);
    return sqlite3_bind_text(stmt, iCol, buffer, UUID_STRING_LEN, SQLITE_TRANSIENT);
}

int sqlite3_bind_u8(sqlite3_stmt *stmt, int iCol, uint8_t val)
{
    return sqlite3_bind_int(stmt, iCol, (int)val);
}

int sqlite3_bind_u16(sqlite3_stmt *stmt, int iCol, uint16_t val)
{
    return sqlite3_bind_int(stmt, iCol, (int)val);
}

int sqlite3_bind_u32(sqlite3_stmt *stmt, int iCol, uint32_t val)
{
    return sqlite3_bind_int64(stmt, iCol, (int64_t)val);
}

int sqlite3_bind_u32_array(sqlite3_stmt *stmt, int iCol, size_t len, const uint32_t *ptr)
{
    return sqlite3_bind_blob64(stmt, iCol, ptr, len * 4, NULL);
}

// `len` is the number of uint32_t in the bitmap.
#define sqlite3_bind_bitmap(stmt, iCol, bm) \
    sqlite3_bind_bitmap_impl((stmt), (iCol), ARRAY_SIZE((bm)->bitmap), (bm)->bitmap)

int sqlite3_bind_bitmap_impl(sqlite3_stmt *stmt, int iCol, size_t len, const uint32_t *ptr)
{
    return sqlite3_bind_blob64(stmt, iCol, ptr, len * sizeof(*ptr), NULL);
}

int sqlite3_bind_u16_array(sqlite3_stmt *stmt, int iCol, size_t len, const uint16_t *ptr)
{
    return sqlite3_bind_blob64(stmt, iCol, ptr, len * 2, NULL);
}

int sqlite3_bind_u8_array(sqlite3_stmt *stmt, int iCol, size_t len, const uint8_t *ptr)
{
    return sqlite3_bind_blob64(stmt, iCol, ptr, len, NULL);
}

void append_fields(array_char_t *builder, const char *table, const char **fields, size_t count)
{
    for (size_t idx = 0; idx < count; ++idx) {
        if (idx == count - 1) {
            appendf(builder, "%s.%s ", table, fields[idx]);
        } else {
            appendf(builder, "%s.%s, ", table, fields[idx]);
        }
    }
}

void build_prepared_statement(array_char_t *builder, const char *table, const char **cols, size_t count)
{
    appendf(builder, "INSERT INTO %s (", table);
    for (size_t idx = 0; idx < count; ++idx) {
        if (idx == count - 1) {
            appendf(builder, "%s", cols[idx]);
        } else {
            appendf(builder, "%s, ", cols[idx]);
        }
    }
    appendf(builder, ") VALUES (");
    for (size_t idx = 0; idx < count; ++idx) {
        if (idx == count - 1) {
            appendf(builder, "?");
        } else {
            appendf(builder, "?, ");
        }
    }
    appendf(builder, ");");
}

#define return_close(ret, stmt) return close_stmt_and_ret(ret, stmt)
int close_stmt_and_ret(int ret, sqlite3_stmt *stmt)
{
    sqlite3_reset(stmt);
    return ret;
}

static char Db_AppDataFolderBuffer[1024];
static char Db_DefaultPathBuffer[1024];
static char Db_BackupFolderBuffer[1024];

int Db_InitPaths(void)
{
    char dir[1024];
    int ret;
    if ((ret = sys_get_app_data_dir(dir, sizeof(dir))) != 0) {
        return ret;
    }

    const char *sep = PLATFORM_WINDOWS ? "\\" : "/";
    stbsp_snprintf(Db_AppDataFolderBuffer, sizeof(Db_AppDataFolderBuffer), "%s", dir);
    stbsp_snprintf(Db_DefaultPathBuffer, sizeof(Db_DefaultPathBuffer), "%s%sdatabase.db", dir, sep);
    stbsp_snprintf(Db_BackupFolderBuffer, sizeof(Db_BackupFolderBuffer), "%s%sbackups", dir, sep);
    return 0;
}

const char* Db_AppDataFolder(void)
{
    assert(Db_AppDataFolderBuffer[0] != 0 && "Db_InitPaths wasn't called");
    return Db_AppDataFolderBuffer;
}

const char* Db_DefaultPath(void)
{
    assert(Db_DefaultPathBuffer[0] != 0 && "Db_InitPaths wasn't called");
    return Db_DefaultPathBuffer;
}

const char* Db_BackupFolder(void)
{
    assert(Db_BackupFolderBuffer[0] != 0 && "Db_InitPaths wasn't called");
    return Db_BackupFolderBuffer;
}

int Db_Open(Database *result, const char *path)
{
    int err;

    const int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_NOMUTEX;

    memset(result, 0, sizeof(*result));
    if ((err = sqlite3_open_v2(path, &result->conn, flags, NULL)) != SQLITE_OK) {
        log_error("Failed to open database '%s', err: %d (%s)", path, err, sqlite3_errstr(err));
        return ERR_UNSUCCESSFUL;
    }

    sqlite3 *conn = result->conn;
    sqlite3_busy_timeout(conn, DB_BUSY_TIMEOUT_MS);

    const char *SQL_GET_FRIENDS = "SELECT * FROM friendships WHERE account_id = ?;";
    if ((err = sqlite3_prepare_v2(conn, SQL_GET_FRIENDS, -1, &result->stmt_select_friendships, 0)) != SQLITE_OK) {
        log_error("Failed to create the 'SQL_GET_FRIENDS' prepared statement, err: %d (%s)", err, sqlite3_errstr(err));
        return ERR_UNSUCCESSFUL;
    }

    array_char_t builder = {0};
    appendf(&builder, "SELECT ");
    append_fields(&builder, "sessions", DbSessionColsName, ARRAY_SIZE(DbSessionColsName));
    appendf(&builder, " FROM sessions WHERE user_id = ? AND session_id = ?;");

    if ((err = sqlite3_prepare_v2(conn, builder.ptr, (int)builder.len, &result->stmt_select_session, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    array_clear(&builder);
    appendf(&builder, "SELECT ");
    append_fields(&builder, "accounts", DbAccountColsName, ARRAY_SIZE(DbAccountColsName));
    appendf(&builder, "FROM accounts WHERE account_id = ?;");

    if ((err = sqlite3_prepare_v2(conn, builder.ptr, (int)builder.len, &result->stmt_select_account, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    array_clear(&builder);
    appendf(&builder, "SELECT ");
    append_fields(&builder, "characters", DbCharacterColsName, ARRAY_SIZE(DbCharacterColsName));
    appendf(&builder, "FROM characters WHERE account_id = ?;");

    if ((err = sqlite3_prepare_v2(conn, builder.ptr, (int)builder.len, &result->stmt_select_account_characters, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    array_clear(&builder);
    appendf(&builder, "SELECT ");
    append_fields(&builder, "characters", DbCharacterColsName, ARRAY_SIZE(DbCharacterColsName));
    appendf(&builder, "FROM characters WHERE account_id = ? AND char_id = ?;");

    if ((err = sqlite3_prepare_v2(conn, builder.ptr, (int)builder.len, &result->stmt_select_character, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    array_clear(&builder);
    appendf(&builder, "SELECT ");
    append_fields(&builder, "characters", DbCharacterColsName, ARRAY_SIZE(DbCharacterColsName));
    appendf(&builder, ", ");
    append_fields(&builder, "accounts", DbAccountColsName, ARRAY_SIZE(DbAccountColsName));
    appendf(&builder, "FROM characters JOIN accounts ON accounts.account_id = characters.account_id WHERE characters.account_id = ? AND characters.char_id = ?;");

    if ((err = sqlite3_prepare_v2(conn, builder.ptr, (int)builder.len, &result->stmt_select_character_and_account, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    array_clear(&builder);
    appendf(&builder, "SELECT ");
    append_fields(&builder, "bags", DbBagColsName, ARRAY_SIZE(DbBagColsName));
    appendf(&builder, "FROM bags WHERE account_id = ? AND (char_id IS NULL OR char_id = ?);");

    if ((err = sqlite3_prepare_v2(conn, builder.ptr, (int)builder.len, &result->stmt_select_character_bags, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    array_clear(&builder);
    build_prepared_statement(&builder, "characters", DbCharacterColsName, ARRAY_SIZE(DbCharacterColsName));
    if ((err = sqlite3_prepare_v2(conn, builder.ptr, (int)builder.len, &result->stmt_insert_character, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    const char *sql = "DELETE FROM characters WHERE account_id = ? AND char_id = ?;";
    if ((err = sqlite3_prepare_v2(conn, sql, -1, &result->stmt_delete_character, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    sql = "INSERT INTO bags (account_id, char_id, bag_model_id, bag_type, slot_count) VALUES (?, ?, ?, ?, ?);";
    if ((err = sqlite3_prepare_v2(conn, sql, -1, &result->stmt_create_bag, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    sql = "INSERT INTO items (account_id, char_id, bag_model_id, slot, quantity, dye_tint, dye_colors, model_id, file_id, flags, item_type, profession, materials, value, unk1, name, modifiers) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    if ((err = sqlite3_prepare_v2(conn, sql, -1, &result->stmt_create_item, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    array_clear(&builder);
    appendf(&builder, "SELECT ");
    append_fields(&builder, "items", DbItemColsName, ARRAY_SIZE(DbItemColsName));
    appendf(&builder, "FROM items WHERE account_id = ? AND (char_id IS NULL OR char_id = ?);");

    if ((err = sqlite3_prepare_v2(conn, builder.ptr, (int)builder.len, &result->stmt_select_character_items, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    array_clear(&builder);
    appendf(&builder, "UPDATE %s SET %s = ? WHERE %s = ?;", "accounts", DbAccountColsName[DbAccountCols_current_char_id], DbAccountColsName[DbAccountCols_account_id]);
    if ((err = sqlite3_prepare_v2(conn, builder.ptr, (int)builder.len, &result->stmt_update_last_played_character, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    array_clear(&builder);
    appendf(&builder, "UPDATE %s SET %s = ? WHERE %s = ?;", "accounts", DbAccountColsName[DbAccountCols_eula_accepted], DbAccountColsName[DbAccountCols_account_id]);
    if ((err = sqlite3_prepare_v2(conn, builder.ptr, (int)builder.len, &result->stmt_update_eula_accepted, 0)) != SQLITE_OK) {
        goto exit_on_error;
    }

    return ERR_OK;
exit_on_error:
    log_error(
        "Failed to create a prepared statement '%.*s', err: %d (%s)",
        (int)builder.len,
        builder.ptr,
        err,
        sqlite3_errstr(err)
    );
    array_free(&builder);
    return ERR_UNSUCCESSFUL;
}

void Db_Close(Database *database)
{
    int err;

    if ((err = sqlite3_finalize(database->stmt_select_session)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_select_session', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_select_account)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_select_account', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_select_account_characters)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_select_account_characters', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_select_character)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_select_account_character', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_select_character_and_account)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_select_account_character_and_account', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_select_friendships)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_select_friendships', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_select_character_bags)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_select_character_bags', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_insert_character)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_insert_character', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_delete_character)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_delete_character', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_create_bag)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_create_bag', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_create_item)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_create_item', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_select_character_items)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_select_character_items', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_update_last_played_character)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_update_last_played_character', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_finalize(database->stmt_update_eula_accepted)) != SQLITE_OK) {
        log_error("Failed to finalize 'stmt_update_eula_accepted', err: %d (%s)", err, sqlite3_errstr(err));
    }

    if ((err = sqlite3_close_v2(database->conn)) != SQLITE_OK) {
        log_error("Failed to close database %d (%s)", err, sqlite3_errstr(err));
    }
}

int DbCharacter_from_stmt(sqlite3_stmt *stmt, int idx, DbCharacter *result)
{
    int err;
    if (((err = sqlite3_column_uuid(stmt, idx + DbCharacterCols_char_id, &result->char_id)) != 0) ||
        ((err = sqlite3_column_i64(stmt, idx + DbCharacterCols_created_at, &result->created_at)) != 0) ||
        ((err = sqlite3_column_i64(stmt, idx + DbCharacterCols_updated_at, &result->updated_at)) != 0) ||
        ((err = sqlite3_column_uuid(stmt, idx + DbCharacterCols_account_id, &result->account_id)) != 0) ||
        ((err = sqlite3_column_u16_array(stmt, idx + DbCharacterCols_charname, result->charname.buf, ARRAY_SIZE(result->charname.buf), &result->charname.len)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbCharacterCols_last_outpost, &result->last_outpost)) != 0) ||
        ((err = sqlite3_column_uuid(stmt, idx + DbCharacterCols_last_guild_hall_id, &result->last_guild_hall_id)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_sex, &result->sex)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_height, &result->height)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_skin_color, &result->skin_color)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_hair_color, &result->hair_color)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_face_style, &result->face_style)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_hair_style, &result->hair_style)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_race, &result->race)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_campaign, &result->campaign)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_level, &result->level)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_is_pvp, &result->is_pvp)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_helm_status, &result->helm_status)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_skill_points, &result->skill_points)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_skill_points_total, &result->skill_points_total)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_experience, &result->experience)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_gold, &result->gold)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_active_weapon_set, &result->active_weapon_set)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_primary_profession, &result->primary_profession)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_secondary_profession, &result->secondary_profession)) != 0) ||
        ((err = sqlite3_column_bitmap(stmt, idx + DbCharacterCols_unlocked_skills, &result->unlocked_skills)) != 0) ||
        ((err = sqlite3_column_bitmap(stmt, idx + DbCharacterCols_unlocked_maps, &result->unlocked_maps)) != 0) ||
        ((err = sqlite3_column_bitmap(stmt, idx + DbCharacterCols_completed_missions_nm, &result->completed_missions_nm)) != 0) ||
        ((err = sqlite3_column_bitmap(stmt, idx + DbCharacterCols_completed_bonuses_nm, &result->completed_bonuses_nm)) != 0) ||
        ((err = sqlite3_column_bitmap(stmt, idx + DbCharacterCols_completed_missions_hm, &result->completed_missions_hm)) != 0) ||
        ((err = sqlite3_column_bitmap(stmt, idx + DbCharacterCols_completed_bonuses_hm, &result->completed_bonuses_hm)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_unlocked_professions, &result->unlocked_professions)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_skill1, &result->skill1)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_skill2, &result->skill2)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_skill3, &result->skill3)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_skill4, &result->skill4)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_skill5, &result->skill5)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_skill6, &result->skill6)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_skill7, &result->skill7)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_skill8, &result->skill8)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbCharacterCols_file_id_body, &result->file_id_body)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbCharacterCols_file_id_legs, &result->file_id_legs)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbCharacterCols_file_id_head, &result->file_id_head)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbCharacterCols_file_id_boots, &result->file_id_boots)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbCharacterCols_file_id_gloves, &result->file_id_gloves)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbCharacterCols_colors_body, &result->colors_body)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbCharacterCols_colors_legs, &result->colors_legs)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbCharacterCols_colors_head, &result->colors_head)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbCharacterCols_colors_boots, &result->colors_boots)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbCharacterCols_colors_gloves, &result->colors_gloves)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbCharacterCols_mode_flags, &result->mode_flags)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbCharacterCols_entered_game, &result->entered_game)) != 0) ||
        ((err != 0))
    ) {
        return ERR_SERVER_ERROR;
    }
    return ERR_OK;
}

int DbAccount_from_stmt(sqlite3_stmt *stmt, int idx, DbAccount *result)
{
    int err;
    if (((err = sqlite3_column_uuid(stmt, idx + DbAccountCols_account_id, &result->account_id)) != 0) ||
        ((err = sqlite3_column_i64(stmt, idx + DbAccountCols_created_at, &result->created_at)) != 0) ||
        ((err = sqlite3_column_i64(stmt, idx + DbAccountCols_updated_at, &result->updated_at)) != 0) ||
        ((err = sqlite3_column_bool(stmt, idx + DbAccountCols_eula_accepted, &result->eula_accepted)) != 0) ||
        ((err = sqlite3_column_uuid_or(stmt, idx + DbAccountCols_current_char_id, null_uuid, &result->current_char_id)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbAccountCols_current_territory, &result->current_territory)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbAccountCols_storage_gold, &result->storage_gold)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbAccountCols_balthazar_points_max, &result->balthazar_points_max)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbAccountCols_balthazar_points_amount, &result->balthazar_points_amount)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbAccountCols_balthazar_points_total, &result->balthazar_points_total)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbAccountCols_kurzick_points_max, &result->kurzick_points_max)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbAccountCols_kurzick_points_amount, &result->kurzick_points_amount)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbAccountCols_kurzick_points_total, &result->kurzick_points_total)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbAccountCols_luxon_points_max, &result->luxon_points_max)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbAccountCols_luxon_points_amount, &result->luxon_points_amount)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbAccountCols_luxon_points_total, &result->luxon_points_total)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbAccountCols_imperial_points_max, &result->imperial_points_max)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbAccountCols_imperial_points_amount, &result->imperial_points_amount)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbAccountCols_imperial_points_total, &result->imperial_points_total)) != 0)
    ) {
        return ERR_SERVER_ERROR;
    }
    return ERR_OK;
}

int Db_GetSession(Database *database, GmUuid user_id, GmUuid session_id, DbSession *result)
{
    int err;

    sqlite3_stmt *stmt = database->stmt_select_session;
    if ((err = sqlite3_bind_uuid(stmt, 1, user_id)) != SQLITE_OK) {
        log_error("Failed to bind user_id to a statement, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_SERVER_ERROR, stmt);
    }

    if ((err = sqlite3_bind_uuid(stmt, 2, session_id)) != SQLITE_OK) {
        log_error("Failed to bind session_id to a statement, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_SERVER_ERROR, stmt);
    }

    if ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (((err = sqlite3_column_uuid(stmt, DbSessionCols_user_id, &result->user_id)) != 0) ||
            ((err = sqlite3_column_uuid(stmt, DbSessionCols_session_id, &result->session_id)) != 0) ||
            ((err = sqlite3_column_i64(stmt, DbSessionCols_created_at, &result->created_at)) != 0) ||
            ((err = sqlite3_column_i64(stmt, DbSessionCols_updated_at, &result->updated_at)) != 0) ||
            ((err = sqlite3_column_uuid(stmt, DbSessionCols_account_id, &result->account_id)) != 0))
        {
            return_close(ERR_UNSUCCESSFUL, stmt);
        }

        return_close(ERR_OK, stmt);
    } else if (err == SQLITE_DONE) {
        return_close(ERR_UNSUCCESSFUL, stmt);
    } else {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }
}

int Db_GetAccount(Database *database, GmUuid account_id, DbAccount *result)
{
    int err;

    sqlite3_stmt *stmt = database->stmt_select_account;
    if ((err = sqlite3_bind_uuid(stmt, 1, account_id)) != SQLITE_OK) {
        log_error(
            "Failed to bind account_id to a statement, err: %d (%s)",
            err,
            sqlite3_errstr(err)
        );
        return_close(ERR_SERVER_ERROR, stmt);
    }

    if ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (DbAccount_from_stmt(stmt, 0, result) != 0) {
            return_close(ERR_SERVER_ERROR, stmt);
        } else {
            return_close(ERR_OK, stmt);
        }
    } else if (err == SQLITE_DONE) {
        return_close(ERR_UNSUCCESSFUL, stmt);
    } else {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }
}

int Db_GetCharacter(Database *database, GmUuid account_id, GmUuid char_id, DbCharacter *result)
{
    int err;

    sqlite3_stmt *stmt = database->stmt_select_character;
    if ((err = sqlite3_bind_uuid(stmt, 1, account_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, char_id)) != SQLITE_OK)
    {
        log_error(
            "Failed to bind account_id or/and char_id to a statement, err: %d (%s)",
            err,
            sqlite3_errstr(err)
        );
        return_close(ERR_SERVER_ERROR, stmt);
    }

    if ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
        err = DbCharacter_from_stmt(stmt, 0, result);
        if (err != 0) {
            return_close(ERR_SERVER_ERROR, stmt);
        } else {
            return_close(ERR_OK, stmt);
        }
    } else if (err == SQLITE_DONE) {
        return_close(ERR_UNSUCCESSFUL, stmt);
    } else {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }
}

int Db_GetCharacterAndAccount(
    Database *database,
    GmUuid account_id,
    GmUuid char_id,
    DbAccount *account,
    DbCharacter *character)
{
    int err;

    sqlite3_stmt *stmt = database->stmt_select_character_and_account;
    if ((err = sqlite3_bind_uuid(stmt, 1, account_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, char_id)) != SQLITE_OK)
    {
        log_error(
            "Failed to bind account_id or/and char_id to a statement, err: %d (%s)",
            err,
            sqlite3_errstr(err)
        );
        return_close(ERR_SERVER_ERROR, stmt);
    }

    if ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
        if ((err = DbCharacter_from_stmt(stmt, 0, character)) != 0 ||
            (err = DbAccount_from_stmt(stmt, DbCharacterCols_Count, account)) != 0)
        {
            return_close(ERR_SERVER_ERROR, stmt);
        } else {
            return_close(ERR_OK, stmt);
        }
    } else if (err == SQLITE_DONE) {
        return_close(ERR_UNSUCCESSFUL, stmt);
    } else {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }
}

int Db_GetCharacters(Database *database, GmUuid account_id, DbCharacterArray *results)
{
    int err;

    sqlite3_stmt *stmt = database->stmt_select_account_characters;
    if ((err = sqlite3_bind_uuid(stmt, 1, account_id)) != SQLITE_OK) {
        log_error("Failed to bind account_id to a statement, err: %d (%s)",
            err,
            sqlite3_errstr(err)
        );
        return_close(ERR_SERVER_ERROR, stmt);
    }

    while ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
        DbCharacter *result = (DbCharacter *)array_push(results, 1);
        if (DbCharacter_from_stmt(stmt, 0, result) != 0) {
            array_pop(results);
            return_close(ERR_SERVER_ERROR, stmt);
        }
    }

    if (err != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }
    return_close(ERR_OK, stmt);
}

int Db_CharacterBags(Database *database, GmUuid account_id, GmUuid char_id, DbBag *results, size_t count, size_t *returned)
{
    int err;
    
    sqlite3_stmt *stmt = database->stmt_select_character_bags;
    if ((err = sqlite3_bind_uuid(stmt, 1, account_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, char_id)) != SQLITE_OK)
    {
        log_error(
            "Failed to bind account_id or/and char_id to a statement, err: %d (%s)",
            err,
            sqlite3_errstr(err)
        );
        return_close(ERR_SERVER_ERROR, stmt);
    }

    size_t idx = 0;
    while ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (count <= idx) {
            return_close(ERR_SERVER_ERROR, stmt);
        }

        DbBag *bag = &results[idx];
        if (((err = sqlite3_column_uuid(stmt, DbBagCols_account_id, &bag->account_id)) != 0) ||
            ((err = sqlite3_column_uuid_or(stmt, DbBagCols_char_id, null_uuid, &bag->char_id)) != 0) ||
            ((err = sqlite3_column_u8(stmt, DbBagCols_bag_model_id, &bag->bag_model_id)) != 0) ||
            ((err = sqlite3_column_u8(stmt, DbBagCols_bag_type, &bag->bag_type)) != 0) ||
            ((err = sqlite3_column_u8(stmt, DbBagCols_slot_count, &bag->slot_count)) != 0)
        ) {
            return_close(ERR_SERVER_ERROR, stmt);
        }

        ++idx;
    }
    
    if (err != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }
    
    *returned = idx;
    return_close(ERR_OK, stmt);
}

int Db_CreateCharacter(
    Database *database,
    DbCharacter *character,
    size_t n_name, const uint16_t *name)
{
    int err;

    sqlite3_stmt *stmt = database->stmt_insert_character;
    if ((err = sqlite3_bind_uuid(stmt, 1 + DbCharacterCols_char_id, character->char_id)) != SQLITE_OK ||
        (err = sqlite3_bind_int64(stmt, 1 + DbCharacterCols_created_at, character->created_at)) != SQLITE_OK ||
        (err = sqlite3_bind_int64(stmt, 1 + DbCharacterCols_updated_at, character->updated_at)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 1 + DbCharacterCols_account_id, character->account_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u16_array(stmt, 1 + DbCharacterCols_charname, n_name, name)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_last_outpost, character->last_outpost)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 1 + DbCharacterCols_last_guild_hall_id, character->last_guild_hall_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_sex, character->sex)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_height, character->height)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_skin_color, character->skin_color)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_hair_color, character->hair_color)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_face_style, character->face_style)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_hair_style, character->hair_style)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_race, character->race)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_campaign, character->campaign)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_level, character->level)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_is_pvp, character->is_pvp)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_helm_status, character->helm_status)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_skill_points, character->skill_points)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_skill_points_total, character->skill_points_total)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_experience, character->experience)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_gold, character->gold)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_active_weapon_set, character->active_weapon_set)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_primary_profession, character->primary_profession)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_secondary_profession, character->secondary_profession)) != SQLITE_OK ||
        (err = sqlite3_bind_bitmap(stmt, 1 + DbCharacterCols_unlocked_skills, &character->unlocked_skills)) != SQLITE_OK ||
        (err = sqlite3_bind_bitmap(stmt, 1 + DbCharacterCols_unlocked_maps, &character->unlocked_maps)) != SQLITE_OK ||
        (err = sqlite3_bind_bitmap(stmt, 1 + DbCharacterCols_completed_missions_nm, &character->completed_missions_nm)) != SQLITE_OK ||
        (err = sqlite3_bind_bitmap(stmt, 1 + DbCharacterCols_completed_bonuses_nm, &character->completed_bonuses_nm)) != SQLITE_OK ||
        (err = sqlite3_bind_bitmap(stmt, 1 + DbCharacterCols_completed_missions_hm, &character->completed_missions_hm)) != SQLITE_OK ||
        (err = sqlite3_bind_bitmap(stmt, 1 + DbCharacterCols_completed_bonuses_hm, &character->completed_bonuses_hm)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_unlocked_professions, character->unlocked_professions)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_skill1, character->skill1)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_skill2, character->skill2)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_skill3, character->skill3)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_skill4, character->skill4)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_skill5, character->skill5)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_skill6, character->skill6)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_skill7, character->skill7)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_skill8, character->skill8)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 1 + DbCharacterCols_file_id_body, character->file_id_body)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 1 + DbCharacterCols_file_id_legs, character->file_id_legs)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 1 + DbCharacterCols_file_id_head, character->file_id_head)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 1 + DbCharacterCols_file_id_boots, character->file_id_boots)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 1 + DbCharacterCols_file_id_gloves, character->file_id_gloves)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 1 + DbCharacterCols_colors_body, character->colors_body)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 1 + DbCharacterCols_colors_legs, character->colors_legs)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 1 + DbCharacterCols_colors_head, character->colors_head)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 1 + DbCharacterCols_colors_boots, character->colors_boots)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 1 + DbCharacterCols_colors_gloves, character->colors_gloves)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 1 + DbCharacterCols_mode_flags, character->mode_flags)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 1 + DbCharacterCols_entered_game, character->entered_game)) != SQLITE_OK ||
        (err != SQLITE_OK)
    ) {
        log_error(
            "Failed to bind values to a statement, err: %d (%s)",
            err,
            sqlite3_errstr(err)
        );
        return_close(ERR_SERVER_ERROR, stmt);
    }

    if ((err = sqlite3_step(stmt)) == SQLITE_DONE) {
        return_close(ERR_OK, stmt);
    } else {
        log_error("Failed to insert a row, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }
}

int Db_DeleteCharacter(Database *database, GmUuid account_id, GmUuid char_id)
{
    int err;

    sqlite3_stmt *stmt = database->stmt_delete_character;
    if ((err = sqlite3_bind_uuid(stmt, 1, account_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, char_id)) != SQLITE_OK)
    {
        log_error(
            "Failed to bind values to a statement, err: %d (%s)",
            err,
            sqlite3_errstr(err)
        );
        return_close(ERR_SERVER_ERROR, stmt);
    }

    if ((err = sqlite3_step(stmt)) == SQLITE_DONE) {
        return_close(ERR_OK, stmt);
    } else {
        log_error("Failed to delete a character, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }
}

int Db_CreateBag(Database *database, DbBag *bag)
{
    int err;

    sqlite3_stmt *stmt = database->stmt_create_bag;
    if ((err = sqlite3_bind_uuid(stmt, 1, bag->account_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, bag->char_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 3, bag->bag_model_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 4, bag->bag_type)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 5, bag->slot_count)) != SQLITE_OK)
    {
        log_error(
            "Failed to bind values to a statement, err: %d (%s)",
            err,
            sqlite3_errstr(err)
        );
        return_close(ERR_SERVER_ERROR, stmt);
    }

    if ((err = sqlite3_step(stmt)) == SQLITE_DONE) {
        return_close(ERR_OK, stmt);
    } else {
        log_error("Failed to create a bag, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }
}

int Db_CreateBags(Database *database, DbBag *bags, size_t count)
{
    int err;
    for (size_t idx = 0; idx < count; ++idx) {
        if ((err = Db_CreateBag(database, &bags[idx])) != 0) {
            return err;
        }
    }

    return ERR_OK;
}

int Db_CreateItem(Database *database, DbItem *item)
{
    int err;

    sqlite3_stmt *stmt = database->stmt_create_item;
    if ((err = sqlite3_bind_uuid(stmt, 1, item->account_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, item->char_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 3, item->bag_model_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 4, item->slot)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 5, item->quantity)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 6, item->dye_tint)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 7, item->dye_colors)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 8, item->model_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 9, item->file_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 10, item->flags)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 11, item->item_type)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 12, item->profession)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 13, item->materials)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 14, item->value)) != SQLITE_OK ||
        (err = sqlite3_bind_u8(stmt, 15, item->unk1)) != SQLITE_OK ||
        (err = sqlite3_bind_u16_array(stmt, 16, item->name.len, item->name.buf)) != SQLITE_OK ||
        (err = sqlite3_bind_u32_array(stmt, 17, item->modifiers.len, item->modifiers.buf)) != SQLITE_OK)
    {
        log_error(
            "Failed to bind values to a statement, err: %d (%s)",
            err,
            sqlite3_errstr(err)
        );
        return_close(ERR_SERVER_ERROR, stmt);
    }

    if ((err = sqlite3_step(stmt)) == SQLITE_DONE) {
        return_close(ERR_OK, stmt);
    } else {
        log_error("Failed to create an item, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }
}

int Db_CreateItems(Database *database, DbItem *items, size_t count)
{
    int err;
    for (size_t idx = 0; idx < count; ++idx) {
        if ((err = Db_CreateItem(database, &items[idx])) != 0) {
            return err;
        }
    }

    return ERR_OK;
}

int DbItem_from_stmt(sqlite3_stmt *stmt, int idx, DbItem *result)
{
    int err;
    if (((err = sqlite3_column_uuid(stmt, idx + DbItemCols_account_id, &result->account_id)) != 0) ||
        ((err = sqlite3_column_uuid(stmt, idx + DbItemCols_char_id, &result->char_id)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbItemCols_bag_model_id, &result->bag_model_id)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbItemCols_slot, &result->slot)) != 0) ||
        ((err = sqlite3_column_i64(stmt, idx + DbItemCols_created_at, &result->created_at)) != 0) ||
        ((err = sqlite3_column_i64(stmt, idx + DbItemCols_updated_at, &result->updated_at)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbItemCols_quantity, &result->quantity)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbItemCols_dye_tint, &result->dye_tint)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbItemCols_dye_colors, &result->dye_colors)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbItemCols_item_type, &result->item_type)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbItemCols_profession, &result->profession)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbItemCols_model_id, &result->model_id)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbItemCols_file_id, &result->file_id)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbItemCols_flags, &result->flags)) != 0) ||
        ((err = sqlite3_column_u16(stmt, idx + DbItemCols_materials, &result->materials)) != 0) ||
        ((err = sqlite3_column_u32(stmt, idx + DbItemCols_value, &result->value)) != 0) ||
        ((err = sqlite3_column_u8(stmt, idx + DbItemCols_unk1, &result->unk1)) != 0) ||
        ((err = sqlite3_column_u16_array(stmt, idx + DbItemCols_name, result->name.buf, ARRAY_SIZE(result->name.buf), &result->name.len)) != 0) ||
        ((err = sqlite3_column_u32_array(stmt, idx + DbItemCols_modifiers, result->modifiers.buf, ARRAY_SIZE(result->modifiers.buf), &result->modifiers.len)) != 0)
    ) {
        return ERR_SERVER_ERROR;
    }
    return ERR_OK;
}

int Db_GetItems(Database *database, GmUuid account_id, GmUuid char_id, DbItemArray *results)
{
    int err;

    sqlite3_stmt *stmt = database->stmt_select_character_items;
    if ((err = sqlite3_bind_uuid(stmt, 1, account_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, char_id)) != SQLITE_OK)
    {
        log_error(
            "Failed to bind account_id to a statement, err: %d (%s)",
            err,
            sqlite3_errstr(err)
        );
        return_close(ERR_SERVER_ERROR, stmt);
    }

    while ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
        DbItem *result;
        if ((result = array_push(results, 1)) == NULL) {
            return_close(ERR_UNSUCCESSFUL, stmt);
        }

        if (DbItem_from_stmt(stmt, 0, result) != 0) {
            return_close(ERR_SERVER_ERROR, stmt);
        }
    }

    if (err != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }

    return_close(ERR_OK, stmt);
}

int Db_UpdateLastPlayedCharacter(Database *database, GmUuid account_id, GmUuid char_id)
{
    int err;

    sqlite3_stmt *stmt = database->stmt_update_last_played_character;
    if ((err = sqlite3_bind_uuid(stmt, 1, char_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, account_id)) != SQLITE_OK)
    {
        log_error(
            "Failed to bind values to a statement, err: %d (%s)",
            err,
            sqlite3_errstr(err)
        );
        return_close(ERR_SERVER_ERROR, stmt);
    }

    if ((err = sqlite3_step(stmt)) != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }

    return_close(ERR_OK, stmt);
}

int Db_UpdateEulaAccepted(Database *database, GmUuid account_id, bool eula_accepted)
{
    int err;

    sqlite3_stmt *stmt = database->stmt_update_eula_accepted;
    if ((err = sqlite3_bind_int(stmt, 1, eula_accepted ? 1 : 0)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, account_id)) != SQLITE_OK)
    {
        log_error(
            "Failed to bind values to a statement, err: %d (%s)",
            err,
            sqlite3_errstr(err)
        );
        return_close(ERR_SERVER_ERROR, stmt);
    }

    if ((err = sqlite3_step(stmt)) != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        return_close(ERR_UNSUCCESSFUL, stmt);
    }

    return_close(ERR_OK, stmt);
}

int Db_SetCharacterEnteredGame(Database *database, GmUuid account_id, GmUuid char_id)
{
    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(
        database->conn,
        "UPDATE characters SET entered_game = 1 WHERE account_id = ? AND char_id = ?;",
        -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_error("Failed to prepare a statement, err: %d (%s)", err, sqlite3_errmsg(database->conn));
        return ERR_SERVER_ERROR;
    }

    int result = ERR_OK;
    if ((err = sqlite3_bind_uuid(stmt, 1, account_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, char_id)) != SQLITE_OK)
    {
        log_error("Failed to bind values to a statement, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_SERVER_ERROR;
    } else if ((err = sqlite3_step(stmt)) != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_UNSUCCESSFUL;
    }

    sqlite3_finalize(stmt);
    return result;
}

int Db_UpdateLastOutpost(Database *database, GmUuid account_id, GmUuid char_id, uint16_t map_id)
{
    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(
        database->conn,
        "UPDATE characters SET last_outpost = ? WHERE account_id = ? AND char_id = ?;",
        -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_error("Failed to prepare a statement, err: %d (%s)", err, sqlite3_errmsg(database->conn));
        return ERR_SERVER_ERROR;
    }

    int result = ERR_OK;
    if ((err = sqlite3_bind_u32(stmt, 1, map_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, account_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 3, char_id)) != SQLITE_OK)
    {
        log_error("Failed to bind values to a statement, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_SERVER_ERROR;
    } else if ((err = sqlite3_step(stmt)) != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_UNSUCCESSFUL;
    }

    sqlite3_finalize(stmt);
    return result;
}

// Runs `sql` whose parameters are the account, the character and then
// `values` (bound as integers).
static int Db_ExecCharacter(Database *database, const char *sql, GmUuid account_id, GmUuid char_id, const int64_t *values, size_t n_values)
{
    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(database->conn, sql, -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_error("Failed to prepare a statement, err: %d (%s)", err, sqlite3_errmsg(database->conn));
        return ERR_SERVER_ERROR;
    }

    int result = ERR_OK;
    if ((err = sqlite3_bind_uuid(stmt, 1, account_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, char_id)) != SQLITE_OK)
    {
        result = ERR_SERVER_ERROR;
    }
    for (size_t idx = 0; idx < n_values && result == ERR_OK; ++idx) {
        if ((err = sqlite3_bind_int64(stmt, (int)idx + 3, values[idx])) != SQLITE_OK) {
            result = ERR_SERVER_ERROR;
        }
    }
    if (result != ERR_OK) {
        log_error("Failed to bind values to a statement, err: %d (%s)", err, sqlite3_errstr(err));
    } else if ((err = sqlite3_step(stmt)) != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_UNSUCCESSFUL;
    }

    sqlite3_finalize(stmt);
    return result;
}

int Db_DeleteItem(Database *database, GmUuid account_id, GmUuid char_id, uint8_t bag_model_id, uint16_t slot)
{
    int64_t values[] = { bag_model_id, slot };
    return Db_ExecCharacter(
        database,
        "DELETE FROM items WHERE account_id = ? AND char_id = ? AND bag_model_id = ? AND slot = ?;",
        account_id, char_id, values, ARRAY_SIZE(values));
}

int Db_UpdateCharacterGold(Database *database, GmUuid account_id, GmUuid char_id, uint32_t gold)
{
    int64_t values[] = { gold };
    return Db_ExecCharacter(
        database,
        "UPDATE characters SET gold = ?3 WHERE account_id = ?1 AND char_id = ?2;",
        account_id, char_id, values, ARRAY_SIZE(values));
}

int Db_UpdateCharacterExperience(Database *database, GmUuid account_id, GmUuid char_id, uint32_t experience)
{
    int64_t values[] = { experience };
    return Db_ExecCharacter(
        database,
        "UPDATE characters SET experience = ?3 WHERE account_id = ?1 AND char_id = ?2;",
        account_id, char_id, values, ARRAY_SIZE(values));
}

// The level, the experience and the skill points of a character after a
// level up (see GmLevel.c).
int Db_UpdateCharacterProgress(Database *database, GmUuid account_id, GmUuid char_id, const DbCharacter *character)
{
    int64_t values[] = { character->level, character->experience, character->skill_points, character->skill_points_total };
    return Db_ExecCharacter(
        database,
        "UPDATE characters SET level = ?3, experience = ?4, skill_points = ?5, skill_points_total = ?6 "
        "WHERE account_id = ?1 AND char_id = ?2;",
        account_id, char_id, values, ARRAY_SIZE(values));
}

// The skill bar and the unlocked skills of a character.
int Db_UpdateCharacterSkills(Database *database, GmUuid account_id, GmUuid char_id, const DbCharacter *character)
{
    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(database->conn,
        "UPDATE characters SET skill1 = ?3, skill2 = ?4, skill3 = ?5, skill4 = ?6, skill5 = ?7, skill6 = ?8, "
        "skill7 = ?9, skill8 = ?10, unlocked_skills = ?11 WHERE account_id = ?1 AND char_id = ?2;", -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_error("Failed to prepare a statement, err: %d (%s)", err, sqlite3_errmsg(database->conn));
        return ERR_SERVER_ERROR;
    }
    const uint32_t skills[] = {character->skill1, character->skill2, character->skill3, character->skill4,
        character->skill5, character->skill6, character->skill7, character->skill8};
    int result = ERR_OK;
    if ((err = sqlite3_bind_uuid(stmt, 1, account_id)) != SQLITE_OK ||
        (err = sqlite3_bind_uuid(stmt, 2, char_id)) != SQLITE_OK ||
        (err = sqlite3_bind_bitmap(stmt, 11, &character->unlocked_skills)) != SQLITE_OK)
    {
        result = ERR_SERVER_ERROR;
    }
    for (size_t idx = 0; idx < ARRAY_SIZE(skills) && result == ERR_OK; ++idx) {
        if ((err = sqlite3_bind_int64(stmt, (int)idx + 3, skills[idx])) != SQLITE_OK) {
            result = ERR_SERVER_ERROR;
        }
    }
    if (result != ERR_OK) {
        log_error("Failed to bind values to a statement, err: %d (%s)", err, sqlite3_errstr(err));
    } else if ((err = sqlite3_step(stmt)) != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_UNSUCCESSFUL;
    }
    sqlite3_finalize(stmt);
    return result;
}

bool Db_AlwaysShowLoginMessage(Database *database)
{
    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(database->conn, "SELECT value FROM settings WHERE key = ?;", -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_warn("Failed to read the setting '%s', err: %d (%s)", DB_SETTING_ALWAYS_SHOW_LOGIN_MESSAGE, err, sqlite3_errmsg(database->conn));
        return false;
    }

    bool result = false;
    sqlite3_bind_text(stmt, 1, DB_SETTING_ALWAYS_SHOW_LOGIN_MESSAGE, -1, SQLITE_STATIC);
    if ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
        const char *value = (const char *)sqlite3_column_text(stmt, 0);
        result = value != NULL && strcmp(value, "1") == 0;
    } else if (err != SQLITE_DONE) {
        log_warn("Failed to read the setting '%s', err: %d (%s)", DB_SETTING_ALWAYS_SHOW_LOGIN_MESSAGE, err, sqlite3_errstr(err));
    }

    sqlite3_finalize(stmt);
    return result;
}

// The quest log and the mission objectives (see GmStory.h).

int Db_GetCharacterQuests(Database *database, GmUuid char_id, GmQuestEntry **result)
{
    stbds_arrsetlen(*result, 0);

    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(
        database->conn,
        "SELECT quest_id, map_id, stage, completed FROM character_quests WHERE char_id = ? ORDER BY rowid;",
        -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_error("Failed to prepare a statement, err: %d (%s)", err, sqlite3_errmsg(database->conn));
        return ERR_SERVER_ERROR;
    }

    int result_err = ERR_OK;
    if ((err = sqlite3_bind_uuid(stmt, 1, char_id)) != SQLITE_OK) {
        log_error("Failed to bind values to a statement, err: %d (%s)", err, sqlite3_errstr(err));
        result_err = ERR_SERVER_ERROR;
    } else {
        while ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
            GmQuestEntry entry = {0};
            entry.quest_id = (uint32_t)sqlite3_column_int64(stmt, 0);
            entry.map_id = (uint16_t)sqlite3_column_int(stmt, 1);
            entry.stage = (uint32_t)sqlite3_column_int64(stmt, 2);
            entry.completed = sqlite3_column_int(stmt, 3) != 0;
            stbds_arrput(*result, entry);
        }
        if (err != SQLITE_DONE) {
            log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
            result_err = ERR_UNSUCCESSFUL;
        }
    }

    sqlite3_finalize(stmt);
    return result_err;
}

int Db_SetCharacterQuest(Database *database, GmUuid char_id, const GmQuestEntry *entry)
{
    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(
        database->conn,
        "INSERT INTO character_quests (char_id, quest_id, map_id, stage, completed) VALUES (?, ?, ?, ?, ?) "
        "ON CONFLICT (char_id, quest_id) DO UPDATE SET map_id = excluded.map_id, stage = excluded.stage, completed = excluded.completed;",
        -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_error("Failed to prepare a statement, err: %d (%s)", err, sqlite3_errmsg(database->conn));
        return ERR_SERVER_ERROR;
    }

    int result = ERR_OK;
    if ((err = sqlite3_bind_uuid(stmt, 1, char_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 2, entry->quest_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 3, entry->map_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 4, entry->stage)) != SQLITE_OK ||
        (err = sqlite3_bind_int(stmt, 5, entry->completed ? 1 : 0)) != SQLITE_OK)
    {
        log_error("Failed to bind values to a statement, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_SERVER_ERROR;
    } else if ((err = sqlite3_step(stmt)) != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_UNSUCCESSFUL;
    }

    sqlite3_finalize(stmt);
    return result;
}

// The ranks of the character's attributes by attribute id. The others are 0.
int Db_GetCharacterAttributes(Database *database, GmUuid char_id, uint8_t *ranks, size_t count)
{
    memset(ranks, 0, count);

    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(
        database->conn,
        "SELECT attribute, rank FROM character_attributes WHERE char_id = ?;",
        -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_error("Failed to prepare a statement, err: %d (%s)", err, sqlite3_errmsg(database->conn));
        return ERR_SERVER_ERROR;
    }

    int result = ERR_OK;
    if ((err = sqlite3_bind_uuid(stmt, 1, char_id)) != SQLITE_OK) {
        log_error("Failed to bind values to a statement, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_SERVER_ERROR;
    } else {
        while ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
            int64_t attribute = sqlite3_column_int64(stmt, 0);
            int64_t rank = sqlite3_column_int64(stmt, 1);
            if (0 <= attribute && (size_t)attribute < count && 0 <= rank && rank <= UINT8_MAX) {
                ranks[attribute] = (uint8_t)rank;
            } else {
                log_warn("Ignored attribute %lld at rank %lld", (long long)attribute, (long long)rank);
            }
        }
        if (err != SQLITE_DONE) {
            log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
            result = ERR_UNSUCCESSFUL;
        }
    }

    sqlite3_finalize(stmt);
    return result;
}

int Db_SetCharacterAttribute(Database *database, GmUuid char_id, uint32_t attribute, uint32_t rank)
{
    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(
        database->conn,
        "INSERT INTO character_attributes (char_id, attribute, rank) VALUES (?, ?, ?) "
        "ON CONFLICT (char_id, attribute) DO UPDATE SET rank = excluded.rank;",
        -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_error("Failed to prepare a statement, err: %d (%s)", err, sqlite3_errmsg(database->conn));
        return ERR_SERVER_ERROR;
    }

    int result = ERR_OK;
    if ((err = sqlite3_bind_uuid(stmt, 1, char_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 2, attribute)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 3, rank)) != SQLITE_OK)
    {
        log_error("Failed to bind values to a statement, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_SERVER_ERROR;
    } else if ((err = sqlite3_step(stmt)) != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_UNSUCCESSFUL;
    }

    sqlite3_finalize(stmt);
    return result;
}

// The quest leaves the quest log as if it was never added.
int Db_DeleteCharacterQuest(Database *database, GmUuid char_id, uint32_t quest_id)
{
    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(
        database->conn,
        "DELETE FROM character_quests WHERE char_id = ? AND quest_id = ?;",
        -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_error("Failed to prepare a statement, err: %d (%s)", err, sqlite3_errmsg(database->conn));
        return ERR_SERVER_ERROR;
    }

    int result = ERR_OK;
    if ((err = sqlite3_bind_uuid(stmt, 1, char_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 2, quest_id)) != SQLITE_OK)
    {
        log_error("Failed to bind values to a statement, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_SERVER_ERROR;
    } else if ((err = sqlite3_step(stmt)) != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_UNSUCCESSFUL;
    }

    sqlite3_finalize(stmt);
    return result;
}

int Db_GetCharacterObjectives(Database *database, GmUuid char_id, uint16_t map_id, GmObjectiveEntry **result)
{
    stbds_arrsetlen(*result, 0);

    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(
        database->conn,
        "SELECT objective_id, completed FROM character_objectives WHERE char_id = ? AND map_id = ? ORDER BY rowid;",
        -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_error("Failed to prepare a statement, err: %d (%s)", err, sqlite3_errmsg(database->conn));
        return ERR_SERVER_ERROR;
    }

    int result_err = ERR_OK;
    if ((err = sqlite3_bind_uuid(stmt, 1, char_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 2, map_id)) != SQLITE_OK)
    {
        log_error("Failed to bind values to a statement, err: %d (%s)", err, sqlite3_errstr(err));
        result_err = ERR_SERVER_ERROR;
    } else {
        while ((err = sqlite3_step(stmt)) == SQLITE_ROW) {
            GmObjectiveEntry entry = {0};
            entry.objective_id = (uint32_t)sqlite3_column_int64(stmt, 0);
            entry.completed = sqlite3_column_int(stmt, 1) != 0;
            stbds_arrput(*result, entry);
        }
        if (err != SQLITE_DONE) {
            log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
            result_err = ERR_UNSUCCESSFUL;
        }
    }

    sqlite3_finalize(stmt);
    return result_err;
}

int Db_SetCharacterObjective(Database *database, GmUuid char_id, uint16_t map_id, const GmObjectiveEntry *entry)
{
    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(
        database->conn,
        "INSERT INTO character_objectives (char_id, map_id, objective_id, completed) VALUES (?, ?, ?, ?) "
        "ON CONFLICT (char_id, map_id, objective_id) DO UPDATE SET completed = excluded.completed;",
        -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_error("Failed to prepare a statement, err: %d (%s)", err, sqlite3_errmsg(database->conn));
        return ERR_SERVER_ERROR;
    }

    int result = ERR_OK;
    if ((err = sqlite3_bind_uuid(stmt, 1, char_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 2, map_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u32(stmt, 3, entry->objective_id)) != SQLITE_OK ||
        (err = sqlite3_bind_int(stmt, 4, entry->completed ? 1 : 0)) != SQLITE_OK)
    {
        log_error("Failed to bind values to a statement, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_SERVER_ERROR;
    } else if ((err = sqlite3_step(stmt)) != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_UNSUCCESSFUL;
    }

    sqlite3_finalize(stmt);
    return result;
}

// Every mission objective of the map so the map's story starts over.
int Db_DeleteCharacterObjectives(Database *database, GmUuid char_id, uint16_t map_id)
{
    sqlite3_stmt *stmt;
    int err = sqlite3_prepare_v2(
        database->conn,
        "DELETE FROM character_objectives WHERE char_id = ? AND map_id = ?;",
        -1, &stmt, NULL);
    if (err != SQLITE_OK) {
        log_error("Failed to prepare a statement, err: %d (%s)", err, sqlite3_errmsg(database->conn));
        return ERR_SERVER_ERROR;
    }

    int result = ERR_OK;
    if ((err = sqlite3_bind_uuid(stmt, 1, char_id)) != SQLITE_OK ||
        (err = sqlite3_bind_u16(stmt, 2, map_id)) != SQLITE_OK)
    {
        log_error("Failed to bind values to a statement, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_SERVER_ERROR;
    } else if ((err = sqlite3_step(stmt)) != SQLITE_DONE) {
        log_warn("Query failed, err: %d (%s)", err, sqlite3_errstr(err));
        result = ERR_UNSUCCESSFUL;
    }

    sqlite3_finalize(stmt);
    return result;
}
