#pragma once

typedef enum FactionType {
    FactionType_Experience = 0,
    FactionType_KurzickCurrent = 1,
    FactionType_KurzickTotal = 2,
    FactionType_LuxonCurrent = 3,
    FactionType_LuxonTotal = 4,
    FactionType_ImperialCurrent = 5,
    FactionType_ImperialTotal = 6,
    FactionType_Value7 = 7,
    FactionType_Value8 = 8,
    FactionType_Value9 = 9,
    FactionType_Value10 = 10,
    FactionType_BalthazarCurrent = 11,
    FactionType_BalthazarTotal = 12,
    FactionType_SkillpointCurrent = 11,
    FactionType_SkillpointTotal = 12,
} FactionType;

// What the player walks to before it acts on it: an NPC it talks to, a
// gadget it opens or an item it picks up.
typedef enum GmInteractKind {
    GmInteract_Living,
    GmInteract_Gadget,
    GmInteract_Item,
} GmInteractKind;

typedef struct GmPlayer {
    GmIdHeader        IdHeader;
    uint16_t          player_id;
    uint32_t          agent_id;
    uintptr_t         conn_token;
    GmUuid            account_id;
    GmUuid            char_id;
    DbCharacter       character;
    DbAccount         account;
    GmBagArray        bags;
    Campaign          char_creation_campaign;
    Profession        primary_profession;
    uint32_t          player_team_token;
    uint16_t          party_id;
    // The player came from another game server rather than from the
    // character select. See GameSrv_HandleInstanceLoadRequestPlayers.
    bool              transferred;
    // INSTANCE_LOAD_FINISH was sent. The agents of the map are then sent as
    // they come in range (GameSrv_UpdateVisibleAgents).
    bool              in_game;
    // What the client has of the map's population (stb_ds arrays of flags):
    // the agents by agent id, the NPC types and gadget models by index in the
    // population and the NPCs' weapons by item id.
    uint8_t          *visible_agents;
    uint8_t          *sent_npcs;
    uint8_t          *sent_gadgets;
    uint8_t          *sent_items;
    // Set while the player watches the intro of a map. It ends when the
    // client sends SKIP_CINEMATIC or at `cinematic_end_time`.
    const GmCinematic *cinematic;
    // The frame time in ms the intro ends at. 0 while it hasn't started or
    // when it only ends with a skip.
    int64_t            cinematic_end_time;
    // The frame time in ms the server sends a cinematic with a `start_ms` at.
    // 0 when it's sent or has none.
    int64_t            cinematic_start_time;
    // The quest log and the mission objectives of the map (stb_ds arrays,
    // see GmStory.h). Both are kept in the database.
    GmQuestEntry      *quests;
    GmObjectiveEntry  *objectives;
    // The quests that start over in this map (`restart_on_enter`). They're
    // sent with the quest log then removed while the map loads.
    GmQuestEntry      *restarted_quests;
    // The NPC whose dialog is open (0 for none) and the dialog ids of its
    // buttons. A choice that isn't one of them is ignored.
    uint32_t           dialog_agent_id;
    uint32_t           dialog_buttons[GM_STORY_MAX_BUTTONS];
    uint32_t           n_dialog_buttons;
    // The agent the player walks to before it acts on it (0 for none) and
    // what it does once it's there.
    uint32_t           interact_agent_id;
    GmInteractKind     interact_kind;
    // The frame time in ms property 8 of the player's agent goes back to 0
    // after a pickup or 0 when it isn't set by one (see GmLoot.c).
    int64_t            pickup_end_ms;
    // The map a dialog choice sends the player to once the dialog is closed.
    uint16_t           transfer_map_id;
    // The story flags of the map (bit n is `GmStory.flags[n]`) and the
    // scripts that run (an stb_ds array). Neither is kept in the database.
    uint64_t           story_flags;
    GmStoryRun        *story_runs;
    // The hints that wait for GM_STORY_HINT_SPACING_MS after the last one (an
    // stb_ds array) and the frame time of the last one.
    const GmStoryHint **hint_queue;
    bool               hint_sent;
    int64_t            last_hint_ms;
    // Combat (see GmCombat.c): the morale in percent (100 without a death
    // penalty, it isn't kept in the database), the frame times in ms of the
    // resurrection countdown, the resurrection and the next morale recovery
    // (0 for none).
    int32_t            morale;
    int64_t            countdown_ms;
    int64_t            resurrect_ms;
    int64_t            morale_restore_ms;
    // Skills (see GmSkills.c): the frame time in ms each slot of the skill
    // bar recharges at (0 when it's ready) and the last move the client
    // asked for during a cast (its header, 0 for none). It's done when the
    // aftercast ends.
    int64_t                 skill_recharge_ms[8];
    // The rank of each attribute by id (see GmLevel.c). It's kept in the
    // database.
    uint8_t                 attributes[Attribute_Count];
    uint16_t                pending_move_header;
    GameSrv_MoveToCoord     pending_click;
    GameSrv_MoveInDirection pending_key;
} GmPlayer;
typedef GmIdTable(GmPlayer) GmPlayerArray;

GmPlayer* GameSrv_CreatePlayer(
    GameSrv *srv,
    uintptr_t token,
    GmUuid account_id,
    GmUuid char_id);

void GameSrv_RemovePlayer(GameSrv *srv, uint32_t player_id);
GmPlayer* GameSrv_GetPlayer(GameSrv *srv, uint32_t player_id);

void GameSrv_SendHardModeUnlocked(GameSrv *srv, GameConnection *conn);
void GameSrv_SendPlayerMaxFactions(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendPlayerFactions(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendInstanceLoadPlayerName(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendAgentAttributePoints(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendPlayerProfession(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendUnlockedProfessions(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendSkillbarUpdate(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendSkillsAndAttributes(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendPlayerHealthEnergy(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendUnlockedMaps(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendUpdatePvpUnlockedSkills(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendUpdateUnlockedSkills(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendPlayerAttributes(GameSrv *srv, GameConnection *conn, GmPlayer *player);
GameSrvMsg* GameSrv_BuildUpdatePlayerInfo(GameSrv *srv, GmPlayer *player, size_t *size);
void GameSrv_SendPlayerCreate(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_BroadcastPlayerCreate(GameSrv *srv, GmPlayer *player);
void GameSrv_BroadcastPlayerDestroy(GameSrv *srv, uint32_t player_id);
GameSrvMsg* GameSrv_BuildUpdatePlayerPartySize(GameSrv *srv, GmPlayer *player, size_t *size);
void GameSrv_SendUpdatePlayerPartySize(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_BroadcastUpdatePlayerPartySize(GameSrv *srv, GmPlayer *player);
GameSrvMsg* GameSrv_BuildAddPlayerToPlayerParty(GameSrv *srv, GmPlayer *player, size_t *size);
void GameSrv_SendAddPlayerToPlayerParty(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_BroadcastAddPlayerToPlayerParty(GameSrv *srv, GmPlayer *player);
