#pragma once

// How long a connection waits for another one to finish writing (the log
// writer in launcher/DbLogs.c for example) before it fails with SQLITE_BUSY.
#define DB_BUSY_TIMEOUT_MS 2000

typedef struct Database {
    sqlite3      *conn;
    sqlite3_stmt *stmt_select_session;
    sqlite3_stmt *stmt_select_account;
    sqlite3_stmt *stmt_select_character_and_account;
    sqlite3_stmt *stmt_select_account_characters;
    sqlite3_stmt *stmt_select_character;
    sqlite3_stmt *stmt_select_friendships;
    sqlite3_stmt *stmt_select_character_bags;
    sqlite3_stmt *stmt_insert_character;
    sqlite3_stmt *stmt_delete_character;
    sqlite3_stmt *stmt_create_bag;
    sqlite3_stmt *stmt_create_item;
    sqlite3_stmt *stmt_select_character_items;
    sqlite3_stmt *stmt_update_last_played_character;
    sqlite3_stmt *stmt_update_eula_accepted;
} Database;

// Finds the app data folder (see sys_get_app_data_dir) once at startup. Call
// it before Db_AppDataFolder, Db_DefaultPath or Db_BackupFolder.
int         Db_InitPaths(void);
// The app data folder. Every file OpenTyria writes for itself goes here.
const char* Db_AppDataFolder(void);
// `database.db` in the app data folder. Used by the servers, the launcher and
// every command run without `--db PATH`.
const char* Db_DefaultPath(void);
// `backups` in the app data folder. It's created when a backup is written.
const char* Db_BackupFolder(void);

int Db_Open(Database *result, const char *path);
void Db_Close(Database *database);

int Db_GetSession(Database *database, GmUuid user_id, GmUuid session_id, DbSession *result);
int Db_GetAccount(Database *database, GmUuid account_id, DbAccount *result);
int Db_GetCharacter(Database *database, GmUuid account_id, GmUuid char_id, DbCharacter *result);
int Db_GetCharacters(Database *database, GmUuid account_id, DbCharacterArray *results);
int Db_CharacterBags(Database *database, GmUuid account_id, GmUuid char_id, DbBag *results, size_t count, size_t *returned);

int Db_CreateCharacter(
    Database *database,
    DbCharacter *character,
    size_t n_name, const uint16_t *name);

int Db_DeleteCharacter(Database *database, GmUuid account_id, GmUuid char_id);
int Db_CreateBag(Database *database, DbBag *bag);
int Db_CreateBags(Database *database, DbBag *bags, size_t count);
int Db_CreateItem(Database *database, DbItem *item);
int Db_CreateItems(Database *database, DbItem *items, size_t count);
// An item is kept by its bag and slot: a move deletes the old slot and
// creates the item in the new one.
int Db_DeleteItem(Database *database, GmUuid account_id, GmUuid char_id, uint8_t bag_model_id, uint16_t slot);
int Db_UpdateCharacterGold(Database *database, GmUuid account_id, GmUuid char_id, uint32_t gold);
int Db_UpdateCharacterExperience(Database *database, GmUuid account_id, GmUuid char_id, uint32_t experience);
int Db_UpdateCharacterSkills(Database *database, GmUuid account_id, GmUuid char_id, const DbCharacter *character);
int Db_UpdateCharacterProgress(Database *database, GmUuid account_id, GmUuid char_id, const DbCharacter *character);
int Db_UpdateLastPlayedCharacter(Database *database, GmUuid account_id, GmUuid char_id);
int Db_UpdateEulaAccepted(Database *database, GmUuid account_id, bool eula_accepted);
int Db_SetCharacterEnteredGame(Database *database, GmUuid account_id, GmUuid char_id);
// The outpost the character starts in at the next login.
int Db_UpdateLastOutpost(Database *database, GmUuid account_id, GmUuid char_id, uint16_t map_id);

// The quest log of a character and its mission objectives on a map (see
// GmStory.h). The results are stb_ds arrays in the order the entries were
// added. A Set adds the entry or updates it.
int Db_GetCharacterQuests(Database *database, GmUuid char_id, GmQuestEntry **result);
int Db_SetCharacterQuest(Database *database, GmUuid char_id, const GmQuestEntry *entry);
int Db_DeleteCharacterQuest(Database *database, GmUuid char_id, uint32_t quest_id);
int Db_GetCharacterAttributes(Database *database, GmUuid char_id, uint8_t *ranks, size_t count);
int Db_SetCharacterAttribute(Database *database, GmUuid char_id, uint32_t attribute, uint32_t rank);
int Db_GetCharacterObjectives(Database *database, GmUuid char_id, uint16_t map_id, GmObjectiveEntry **result);
int Db_SetCharacterObjective(Database *database, GmUuid char_id, uint16_t map_id, const GmObjectiveEntry *entry);
int Db_DeleteCharacterObjectives(Database *database, GmUuid char_id, uint16_t map_id);

// Settings in the `settings` table (see launcher/DbSettings.c) that the
// servers read as well as the launcher.
//
// The text patched clients show on the EULA screen in place of the user
// agreement (see launcher/LoginMessageHook.S). The webgate serves it.
#define DB_SETTING_LOGIN_MESSAGE             "login_message"
// "1" shows the login message on every login even to accounts that accepted
// it already (`eula_accepted` in the `accounts` table).
#define DB_SETTING_ALWAYS_SHOW_LOGIN_MESSAGE "always_show_login_message"

// Whether DB_SETTING_ALWAYS_SHOW_LOGIN_MESSAGE is on. It's read on every login
// so a change applies from the next one.
bool Db_AlwaysShowLoginMessage(Database *database);
