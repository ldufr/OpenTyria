#pragma once

#pragma pack(push, 1)
typedef struct GameSrv_PingReply {
    uint16_t header;
    uint32_t ping;
} GameSrv_PingReply;

typedef struct GameSrv_InstanceHead {
    uint16_t header;
    uint8_t  pve_unlocked_flags;
    uint8_t  pvp_unlocked_flags;
    uint8_t  b3;
    uint8_t  b4;
} GameSrv_InstanceHead;

typedef struct GameSrv_InstancePlayerName {
    uint16_t header;
    uint32_t n_name;
    uint16_t name[20];
} GameSrv_InstancePlayerName;

typedef struct GameSrv_InstanceInfo {
    uint16_t header;
    // The player number (field 0 of PLAYER_CREATE) and not the agent id.
    uint32_t player_id;
    uint16_t map_id;
    uint8_t  is_explorable;
    uint32_t district;
    uint8_t  language;
    uint8_t  is_observer;
    uint8_t  unk;
} GameSrv_InstanceInfo;

typedef struct GameSrv_InstanceLoaded {
    uint16_t header;
    uint32_t player_team_token;
} GameSrv_InstanceLoaded;

typedef struct GameSrv_ReadyForMapSpawn {
    uint16_t header;
    uint32_t unk;
} GameSrv_ReadyForMapSpawn;

typedef struct GameSrv_ItemStreamCreate {
    uint16_t header;
    uint16_t stream_id;
    uint8_t  is_hero;
} GameSrv_ItemStreamCreate;

typedef struct GameSrv_UpdateGold {
    uint16_t header;
    uint16_t stream;
    uint32_t gold;
} GameSrv_UpdateGold;

typedef struct GameSrv_WeaponSet {
    uint16_t header;
    uint16_t stream_id;
    uint8_t  slot;
    uint32_t leadhand;
    uint32_t offhand;
} GameSrv_WeaponSet;

typedef struct GameSrv_LoadSpawnPoint {
    uint16_t header;
    uint32_t map_file;
    Vec2f    position;
    uint16_t plane;
    uint8_t  unk0;
    uint8_t  is_cinematic;
    uint8_t  unknow[8];
} GameSrv_LoadSpawnPoint;

typedef struct GameSrv_RequestPlayers {
    uint16_t header;
    uint8_t  data[16];
    uint8_t  h0003;
} GameSrv_RequestPlayers;

typedef struct GameSrv_RequestItems {
    uint16_t header;
    uint8_t  unk0;
    uint8_t  unk1;
} GameSrv_RequestItems;

typedef struct GameSrv_CharCreationChangeProf {
    uint16_t header;
    uint8_t  campaign;
    uint8_t  profession;
} GameSrv_CharCreationChangeProf;

typedef struct GameSrv_ChangeEquippedItemColor {
    uint16_t header;
    uint8_t  equipped_item_slot;
    uint8_t  dye_color;
} GameSrv_ChangeEquippedItemColor;

typedef struct GameSrv_CharCreationConfirm {
    uint16_t header;
    uint32_t n_name;
    uint16_t name[20];
    uint8_t  config[8];
    uint32_t flags; // See CharModeFlags
} GameSrv_CharCreationConfirm;

typedef struct GameSrv_ChatMessage {
    uint16_t header;
    uint32_t agent_id;
    uint32_t message_len;
    uint16_t message_buf[138];
} GameSrv_ChatMessage;

typedef struct GameSrv_UpdateProfession {
    uint16_t header;
    uint32_t agent_id;
    uint8_t  primary_profession;
    uint8_t  secondary_profession;
    uint8_t  is_pvp;
} GameSrv_UpdateProfession;

typedef struct GameSrv_UnlockedProf {
    uint16_t header;
    uint32_t agent_id;
    uint32_t unlocked;
} GameSrv_UnlockedProfession;

typedef struct GameSrv_UpdateActiveWeapon {
    uint16_t header;
    uint16_t stream;
    uint8_t  slot;
} GameSrv_UpdateActiveWeapon;

typedef struct GameSrv_InventoryCreateBag {
    uint16_t header;
    uint16_t stream_id;
    uint8_t  bag_type;
    uint8_t  bag_model_id;
    uint16_t bag_id;
    uint8_t  slot_count;
    uint32_t assoc_item_id;
} GameSrv_InventoryCreateBag;

typedef struct GameSrv_UpdatePvpUnlockedSkills {
    uint16_t header;
    uint32_t unlocked_skills_len;
    uint32_t unlocked_skills_buf[128];
} GameSrv_UpdatePvpUnlockedSkills;

typedef struct GameSrv_UpdatePveUnlockedSkills {
    uint16_t header;
    uint32_t unlocked_skills_len;
    uint32_t unlocked_skills_buf[128];
} GameSrv_UpdatePveUnlockedSkills;

typedef struct GameSrv_UnlockedPvpHeroes {
    uint16_t header;
    uint32_t n_bit_map;
    uint32_t bit_map[8];
} GameSrv_UnlockedPvpHeroes;

typedef struct GameSrv_PvpItemAddUnlock {
    uint16_t header;
    uint16_t item_id;
    uint32_t n_params;
    uint32_t params[64];
} GameSrv_PvpItemAddUnlock;

typedef struct GameSrv_AccountFeature {
    uint16_t header;
    uint16_t feature_id;
    uint16_t param1;
    uint16_t param2;
} GameSrv_AccountFeature;

typedef struct GameSrv_KurzickMax {
    uint16_t header;
    uint32_t max_faction;
} GameSrv_KurzickMax;

typedef struct GameSrv_LuxonMax {
    uint16_t header;
    uint32_t max_faction;
} GameSrv_LuxonMax;

typedef struct GameSrv_BalthazarMax {
    uint16_t header;
    uint32_t max_faction;
} GameSrv_BalthazarMax;

typedef struct GameSrv_ImperialMax {
    uint16_t header;
    uint32_t max_faction;
} GameSrv_ImperialMax;

typedef struct GameSrv_SkillbarUpdate {
    uint16_t header;
    uint32_t agent_id;
    uint32_t n_skills;
    uint32_t skills[8];
    uint32_t n_pvp_masks;
    uint32_t pvp_masks[8];
    uint8_t  unk1;
} GameSrv_SkillbarUpdate;

typedef struct GameSrv_UpdateAgentIntProperty {
    uint16_t header;
    uint32_t prop_id;
    uint32_t agent_id;
    uint32_t value;
} GameSrv_UpdateAgentIntProperty;

typedef struct GameSrv_UpdateAgentFloatProperty {
    uint16_t header;
    uint32_t prop_id;
    uint32_t agent_id;
    float    value;
} GameSrv_UpdateAgentFloatProperty;

typedef struct GameSrv_UpdatePlayerFactions {
    uint16_t header;
    uint32_t experience;
    uint32_t current_kurzick;
    uint32_t total_earned_kurzick;
    uint32_t current_luxon;
    uint32_t total_earned_luxon;
    uint32_t current_imperial;
    uint32_t total_earned_imperial;
    uint32_t unk_faction4;
    uint32_t unk_faction5;
    uint32_t level;
    uint32_t morale;
    uint32_t current_balth;
    uint32_t total_earned_balth;
    uint32_t current_skill_points;
    uint32_t total_earned_skill_points;
} GameSrv_UpdatePlayerFactions;

typedef struct GameSrv_CreateNamedItem {
    uint16_t header;
    uint32_t item_id;
    uint32_t file_id;
    uint8_t  item_type;
    uint8_t  dye_tint;
    uint16_t dye_colors;
    uint16_t materials;
    uint8_t  unk1;
    uint32_t flags; // interaction
    uint32_t value;
    uint32_t model_id;
    uint32_t quantity;
    uint32_t n_name;
    uint16_t name[64];
    uint32_t n_modifiers;
    uint32_t modifiers[64];
} GameSrv_CreateNamedItem;

typedef struct GameSrv_CreateUnamedItem {
    uint16_t header;
    uint32_t item_id;
    uint32_t file_id;
    uint8_t  item_type;
    uint8_t  dye_tint;
    uint16_t dye_colors;
    uint16_t materials;
    uint8_t  unk1;
    uint32_t flags; // interaction
    uint32_t value;
} GameSrv_CreateUnamedItem;

typedef struct GameSrv_ItemRemove {
    uint16_t header;
    uint16_t stream_id;
    uint32_t item_id;
} GameSrv_ItemRemove;

typedef struct GameSrv_ItemSetProfession {
    uint16_t header;
    uint32_t item_id;
    uint8_t  profession;
} GameSrv_ItemSetProfession;

typedef struct GameSrv_ItemMoveToLocation {
    uint16_t header;
    uint16_t stream_id;
    uint32_t item_id;
    uint16_t bag_id;
    uint8_t  slot;
} GameSrv_ItemMoveToLocation;

typedef struct GameSrv_CharCreationError {
    uint16_t header;
    uint32_t error_code;
} GameSrv_CharCreationError;

typedef struct GameSrv_CharCreationSuccess {
    uint16_t header;
    uint8_t  char_id[16];
    uint32_t n_name;
    uint16_t name[20];
    uint16_t map_id; // The outpost the client asks the login server for next.
    uint32_t n_settings;
    uint8_t  settings[1024];
} GameSrv_CharCreationSuccess;

typedef struct GameSrv_PlayerHeroNameAndInfo {
    uint16_t header;
    uint32_t n_charname;
    uint16_t charname[32];
    uint32_t h0008; // 76
    uint32_t h000C; // 76
    uint32_t h0010; // 1083
    uint32_t h0014; // 0
    uint32_t h0018; // 0
    uint32_t h001C; // 2
} GameSrv_PlayerHeroNameAndInfo;

typedef struct GameSrv_HardModeUnlocked {
    uint16_t header;
    uint8_t  hard_mode_unlocked;
} GameSrv_HardModeUnlocked;

typedef struct GameSrv_UpdateCurrentMap {
    uint16_t header;
    uint16_t map_id;
    uint8_t  unk;
} GameSrv_UpdateCurrentMap;

// The client asks the login server for an instance of `map_id` and leaves
// this one.
typedef struct GameSrv_InstanceRedirect {
    uint16_t header;
    uint16_t map_id;
} GameSrv_InstanceRedirect;

typedef struct GameSrv_InstanceManifestData {
    uint16_t header;
    uint32_t n_data;
    uint8_t  data[1024];
} GameSrv_InstanceManifestData;

typedef struct GameSrv_InstanceManifestDone {
    uint16_t header;
    uint8_t  download_phase;
    uint16_t map_id;
    uint32_t unk;
} GameSrv_InstanceManifestDone;

typedef struct GameSrv_InstanceManifestPhase {
    uint16_t header;
    uint8_t  download_phase;
} GameSrv_InstanceManifestPhase;

typedef struct GameSrv_SpawnPoint {
    uint16_t header;
    uint32_t map_file_id;
    Vec2f    position;
    uint16_t plane;
    uint8_t  heading;      // 1/256 of a turn counterclockwise from +x
    uint8_t  is_cinematic;
    uint8_t  filetime[8];  // When the message was sent
} GameSrv_SpawnPoint;

typedef struct GameSrv_UnlockedMaps {
    uint16_t header;
    uint32_t completed_missions_nm_len;
    uint32_t completed_missions_nm_buf[32];
    uint32_t completed_bonuses_nm_len;
    uint32_t completed_bonuses_nm_buf[32];
    uint32_t completed_missions_hm_len;
    uint32_t completed_missions_hm_buf[32];
    uint32_t completed_bonuses_hm_len;
    uint32_t completed_bonuses_hm_buf[32];
    uint32_t unlocked_maps_len;
    uint32_t unlocked_maps_buf[32];
} GameSrv_UnlockedMaps;

// AGENT_UPDATE_ATTRIBUTE_POINTS [agent, free points, points of the level]:
// [8, 0, 0] at level 1, [8, 5, 5] at level 2 and [8, 0, 5] once the 5 are
// spent.
typedef struct GameSrv_UpdateAgentAttributePoints {
    uint16_t header;
    uint32_t agent_id;
    uint8_t  free_points;
    uint8_t  max_points;
} GameSrv_UpdateAgentAttributePoints;

// AGENT_UPDATE_FREE_ATTRIBUTE_POINTS and AGENT_UPDATE_MAX_ATTRIBUTE_POINTS
// [agent, points]: after a level up and an attribute change (see GmLevel.c).
typedef struct GameSrv_AgentAttributePointsValue {
    uint16_t header;
    uint32_t agent_id;
    uint8_t  points;
} GameSrv_AgentAttributePointsValue;

// AGENT_UPDATE_ATTRIBUTE [agent, attribute, base rank, rank]
typedef struct GameSrv_AgentUpdateAttribute {
    uint16_t header;
    uint32_t agent_id;
    uint8_t  attribute;
    uint8_t  base_rank;
    uint8_t  rank;
} GameSrv_AgentUpdateAttribute;

// Message 54 [agent, 0]: the first answer to ATTRIBUTE_INCREASE.
typedef struct GameSrv_Unk54 {
    uint16_t header;
    uint32_t agent_id;
    uint32_t h0006;
} GameSrv_Unk54;

// AGENT_UPDATE_ATTRIBUTES [agent, [ids..., base ranks..., ranks...]]: the
// attributes with a rank. 556 sent [8, [41, 43, 44, 2, 1, 1, 2, 1, 1]] after
// a Dervish spent its points and nothing is sent without a rank.
typedef struct GameSrv_UpdateAgentAttributes {
    uint16_t header;
    uint32_t agent_id;
    uint32_t data_len;
    uint32_t data_buf[48];
} GameSrv_UpdateAgentAttributes;

typedef struct GameSrv_AgentLoadTime {
    uint16_t header;
    uint32_t load_time;
} GameSrv_AgentLoadTime;

typedef struct GameSrv_CreateAgentMsg {
    uint16_t header;
    uint32_t agent_id;
    uint32_t model_id;   // ho byte: 2=npc, 3=player
    uint8_t  agent_type; // 1=living, 2=gadget, 4=item
    uint8_t  h000B;
    Vec2f    position;
    uint16_t plane;
    Vec2f    direction;
    uint8_t  h001E;
    float    speed_base;
    float    h0023;
    uint32_t h0027;
    uint32_t player_team_token;
    uint32_t h002F;
    uint32_t h0033;
    uint32_t h0037;
    uint32_t h003B;
    uint32_t h003F;
    Vec2f    h0043;
    Vec2f    h004B;
    uint16_t h0053;
    uint32_t h0055;
    Vec2f    h0059;
    uint16_t h0061;
} GameSrv_CreateAgentMsg;

typedef struct GameSrv_PlayerCreate {
    uint16_t header;
    uint32_t player_id;
    uint32_t agent_id;
    uint32_t appearance;
    uint8_t  unk0;
    uint32_t unk1;
    uint32_t unk2;
    uint32_t name_len;
    uint16_t name_buf[32];
} GameSrv_PlayerCreate;

typedef struct GameSrv_PlayerDestroy {
    uint16_t header;
    uint32_t player_id;
} GameSrv_PlayerDestroy;

typedef struct GameSrv_InitialAgentEffects {
    uint16_t header;
    uint32_t agent_id;
    uint32_t effects;
} GameSrv_InitialAgentEffects;

typedef struct GameSrv_CinematicData {
    uint16_t header;
    uint32_t n_data;
    uint8_t  data[1024];
} GameSrv_CinematicData;

typedef struct GameSrv_CinematicStart {
    uint16_t header;
    uint8_t  unk; // The official servers send it twice: 0 then 1.
} GameSrv_CinematicStart;

typedef struct GameSrv_CinematicText {
    uint16_t header;
    uint32_t line;
    // The agent that says the line.
    uint16_t agent_id;
    uint32_t n_text;
    uint16_t text[80];
} GameSrv_CinematicText;

// Message 103 has no name yet. The official servers send it with both
// coordinates at infinity between CINEMATIC_DATA_END and CINEMATIC_START.
typedef struct GameSrv_Unk103 {
    uint16_t header;
    Vec2f    pos;
    uint16_t unk;
} GameSrv_Unk103;

typedef struct GameSrv_AgentUpdateProfession {
    uint16_t header;
    uint32_t agent_id;
    uint8_t  primary_profession;
    uint8_t  secondary_profession;
} GameSrv_AgentUpdateProfession;

// Sent before WORLD_CREATE_AGENT of an ally of the player (team 'play').
typedef struct GameSrv_AgentCreateNpc {
    uint16_t header;
    uint32_t agent_id;
    uint32_t team_token;
    uint32_t model_id;
} GameSrv_AgentCreateNpc;

typedef struct GameSrv_UpdateAgentSpeedBase {
    uint16_t header;
    uint32_t agent_id;
    float    speed_base;
} GameSrv_UpdateAgentSpeedBase;

typedef struct GameSrv_AgentRemove {
    uint16_t header;
    uint32_t agent_id;
} GameSrv_AgentRemove;

typedef struct GameSrv_UpdatePlayerAgent {
    uint16_t header;
    uint32_t agent_id;
    uint32_t unk0;
} GameSrv_UpdatePlayerAgent;

typedef struct GameSrv_NpcUpdateProperties {
    uint16_t header;
    uint32_t npc_id;
    uint32_t file_id;
    uint32_t h0008;
    uint32_t scale;
    uint32_t h0010;
    uint32_t flags;
    uint8_t  profession;
    uint8_t  level;
    uint32_t n_name;
    uint16_t name[8];
} GameSrv_NpcUpdateProperties;

typedef struct GameSrv_NpcUpdateModel {
    uint16_t header;
    uint32_t npc_id;
    uint32_t n_files;
    uint32_t files[8];
} GameSrv_NpcUpdateModel;

typedef struct GameSrv_NpcUpdateWeapons {
    uint16_t header;
    uint32_t agent_id;
    uint32_t leadhand_item_id;
    uint32_t offhand_item_id;
} GameSrv_NpcUpdateWeapons;

typedef struct GameSrv_AgentUpdateNpcName {
    uint16_t header;
    uint32_t agent_id;
    uint32_t n_name;
    uint16_t name[32];
} GameSrv_AgentUpdateNpcName;

typedef struct GameSrv_AgentUpdateScale {
    uint16_t header;
    uint32_t agent_id;
    uint32_t scale;
} GameSrv_AgentUpdateScale;

// Declares a gadget model with its name. Sent once before the first
// WORLD_CREATE_AGENT of a gadget with this model. The client crashes on a
// gadget whose model wasn't declared by this message or GameSrv_GadgetModel.
typedef struct GameSrv_GadgetInfo {
    uint16_t header;
    uint32_t model_id;
    uint32_t h1;
    uint32_t h2;
    uint8_t  h3;
    uint32_t n_name;
    uint16_t name[32];
} GameSrv_GadgetInfo;

// Message 264. Declares a gadget model without a name like GameSrv_GadgetInfo.
typedef struct GameSrv_GadgetModel {
    uint16_t header;
    uint32_t model_id;
} GameSrv_GadgetModel;

// Sent after WORLD_CREATE_AGENT of a gadget.
typedef struct GameSrv_Unk277 {
    uint16_t header;
    uint32_t agent_id;
    uint32_t unk;
} GameSrv_Unk277;

// Message 430 [player id, team token, flags, 0, 0, name]: the player's place
// in the instance's teams. The official servers send it before
// INSTANCE_LOADED in every explorable instance and never in an outpost. The
// party window lists the NPCs of the same team ('play') under "Allies" only
// after it. The flags are 64 after a transfer (490, 556, and the explorable
// 544) and 0 on the first map after the character select (514).
typedef struct GameSrv_Unk430 {
    uint16_t header;
    uint16_t player_id;
    uint32_t team_token;
    uint8_t  flags;
    uint8_t  unk1;
    uint8_t  unk2;
    uint32_t name_len;
    uint16_t name_buf[20];
} GameSrv_Unk430;

// Sent right after INSTANCE_LOAD_FINISH on every map. Always 0.
typedef struct GameSrv_Unk404 {
    uint16_t header;
    uint32_t unk;
} GameSrv_Unk404;

typedef struct GameSrv_ManipulateMapObject {
    uint16_t header;
    uint16_t object_id;
    uint8_t  value1;
    uint32_t value2;
} GameSrv_ManipulateMapObject;

typedef struct GameSrv_ManipulateMapObject2 {
    uint16_t header;
    uint16_t object_id;
    uint32_t value1;
    uint32_t value2;
} GameSrv_ManipulateMapObject2;

typedef struct GameSrv_CreatePartyMsg {
    uint16_t header;
    uint16_t party_id;
} GameSrv_CreatePartyMsg;

typedef struct GameSrv_AddPartyPlayer {
    uint16_t header;
    uint16_t party_id;
    uint16_t player_id;
    uint8_t  is_loaded;
} GameSrv_AddPartyPlayer;

typedef struct GameSrv_RemovePartyPlayer {
    uint16_t header;
    uint16_t party_id;
    uint16_t player_id;
} GameSrv_RemovePartyPlayer;

typedef struct GameSrv_AddPartyHero {
    uint16_t header;
    uint16_t party_id;
    uint16_t owner_player_id;
    uint16_t agent_id;
    uint8_t  hero_id;
    uint8_t  level;
} GameSrv_AddPartyHero;

typedef struct GameSrv_RemovePartyHero {
    uint16_t header;
    uint16_t party_id;
    uint16_t player_id;
    uint16_t agent_id;
} GameSrv_RemovePartyHero;

typedef struct GameSrv_PartyMemberStreamEnd {
    uint16_t header;
    uint16_t party_id;
} GameSrv_PartyMemberStreamEnd;

typedef struct GameSrv_UpdatePlayerParty {
    uint16_t header;
    uint16_t party_id;
    uint8_t  unknown;
} GameSrv_UpdatePlayerParty;

typedef struct GameSrv_CreateEquipmentItem {
    uint16_t header;
    uint32_t item_id;
    uint32_t model_id;
    uint8_t  item_type;
    uint8_t  dye_tint; // not sure
    uint16_t color;
    uint16_t unk1;
    uint8_t  campaign;
    uint32_t flags;
    uint32_t value;
} GameSrv_CreateEquipmentItem;

typedef struct GameSrv_UpdateAgentVisualEquipment {
    uint16_t header;
    uint32_t agent_id;
    uint32_t weapon_item_id;
    uint32_t offhand_item_id;
    uint32_t body_item_id;
    uint32_t boots_item_id;
    uint32_t legs_item_id;
    uint32_t gloves_item_id;
    uint32_t head_item_id;
    uint32_t costume_head_item_id;
    uint32_t costume_body_item_id;
} GameSrv_UpdateAgentVisualEquipment;

typedef struct GameSrv_UpdateWorldSimulationTick {
    uint16_t header;
    uint32_t delta_ms;
} GameSrv_UpdateWorldSimulationTick;

typedef struct GameSrv_UpdateAgentPostion {
    uint16_t header;
    uint32_t agent_id;
    Vec2f    position;
    uint16_t plane;
} GameSrv_UpdateAgentPostion;

typedef struct GameSrv_MoveToCoord {
    uint16_t header;
    Vec2f    pos;
    uint32_t plane;
} GameSrv_MoveToCoord;

// Sent about every 100 ms while the player moves with the keyboard. The
// official servers answer with AGENT_MOVE_TO_POINT to pos + dir.
typedef struct GameSrv_MoveInDirection {
    uint16_t header;
    Vec2f    pos;
    uint32_t plane;
    Vec2f    dir;
    uint32_t moving;
} GameSrv_MoveInDirection;

typedef struct GameSrv_UpdateAgentDirection {
    uint16_t header;
    uint32_t agent_id;
    Vec2f    direction;
    uint8_t  h000E;
} GameSrv_UpdateAgentDirection;

// The official servers create the NPCs facing (1, 0) and turn them to their
// heading right after the agents they create together. `turn_speed` has always
// been 2pi/3 for that.
typedef struct GameSrv_UpdateAgentRotation {
    uint16_t header;
    uint32_t agent_id;
    float    rotation;
    float    turn_speed;
} GameSrv_UpdateAgentRotation;

// `move_mode` is 9 after the player stopped moving with the keyboard and 1
// when it moves again. The official servers send the message only when the
// mode or the modifier changes.
typedef struct GameSrv_UpdateAgentSpeed {
    uint16_t header;
    uint32_t agent_id;
    float    speed_modifier;
    uint8_t  move_mode;
} GameSrv_UpdateAgentSpeed;

typedef struct GameSrv_MoveAgentToPoint {
    uint16_t header;
    uint32_t agent_id;
    Vec2f    dest;
    uint16_t plane;
    uint16_t current_plane;
} GameSrv_MoveAgentToPoint;

typedef struct GameSrv_AgentDisplayCape {
    uint16_t header;
    uint32_t agent_id;
    uint8_t  status;
} GameSrv_AgentDisplayCape;

typedef struct GameSrv_AgentStopMoving {
    uint16_t header;
    uint32_t agent_id;
} GameSrv_AgentStopMoving;

typedef struct GameSrv_LastPosBeforeMoveCanceled {
    uint16_t header;
    Vec2f    pos;
    uint32_t plane;
} GameSrv_LastPosBeforeMoveCanceled;

typedef struct GameSrv_UpdatePlayerPartySize {
    uint16_t header;
    uint16_t player_id;
    uint8_t  party_size;
} GameSrv_UpdatePlayerPartySize;

typedef struct GameSrv_AddPlayerToPlayerParty {
    uint16_t header;
    uint16_t player_id;
    uint16_t party_leader_player_id;
} GameSrv_AddPlayerToPlayerParty;

#define CHAT_MESSAGE_FRAGMENT_MAX_LENGTH 122
typedef struct GameSrv_ChatMessageCore {
    uint16_t header;
    uint32_t msg_len;
    uint16_t msg_buf[CHAT_MESSAGE_FRAGMENT_MAX_LENGTH];
} GameSrv_ChatMessageCore;

typedef struct GameSrv_ChatMessageLocal {
    uint16_t header;
    uint16_t player_id_of_sender;
    uint8_t  channel;
} GameSrv_ChatMessageLocal;

typedef struct GameSrv_ChatMessageGlobal {
    uint16_t header;
    uint8_t  channel;
    uint32_t sender_len;
    uint16_t sender_buf[32];
    uint32_t tag_len;
    uint16_t tag_buf[6];
} GameSrv_ChatMessageGlobal;

typedef struct GameSrv_ChatMessageWhisper {
    uint16_t header;
    uint32_t unk0;
    uint32_t sender_len;
    uint16_t sender_buf[20];
    uint32_t msg_len;
    uint16_t msg_buf[256];
} GameSrv_ChatMessageWhisper;

typedef struct GameSrv_ChatMessageServer {
    uint16_t header;
    uint16_t some_id;
    uint8_t  channel;
} GameSrv_ChatMessageServer;

typedef struct GameSrv_TransferGameServerInfo {
    uint16_t header;
    uint8_t  host[24];
    uint32_t map_token;
    int8_t   region;
    uint16_t map_id;
    uint8_t  is_explorable;
    uint32_t player_token;
    uint8_t  h00F;
} GameSrv_TransferGameServerInfo;

typedef struct GameSrv_DropItem {
    uint16_t header;
    uint32_t item_id;
    uint8_t  count;
} GameSrv_DropItem;

// ---------------------------------------------------------------------------
// Dialogs, quests and mission objectives (see GmStory.h).

// The client talks to an NPC (INTERACT_LIVING) or picks a dialog choice
// (SEND_DIALOG). It asks for the description of a quest of its log when it
// shows it (QUEST_REQUEST_INFOS).
typedef struct GameSrv_InteractLiving {
    uint16_t header;
    uint32_t agent_id;
    uint8_t  call_target;
} GameSrv_InteractLiving;

typedef struct GameSrv_SendDialog {
    uint16_t header;
    uint32_t dialog_id;
} GameSrv_SendDialog;

typedef struct GameSrv_QuestRequestInfos {
    uint16_t header;
    uint32_t quest_id;
} GameSrv_QuestRequestInfos;

// The official servers send it when the player has to walk to the NPC it
// talks to. `target` is the NPC's agent.
typedef struct GameSrv_AgentUpdateDestination {
    uint16_t header;
    uint32_t agent_id;
    Vec2f    pos;
    uint16_t plane;
    uint16_t h000E;
    uint32_t target;
} GameSrv_AgentUpdateDestination;

#define GM_DIALOG_TEXT_MAX 122
typedef struct GameSrv_DialogBody {
    uint16_t header;
    uint32_t n_body;
    uint16_t body[GM_DIALOG_TEXT_MAX];
} GameSrv_DialogBody;

typedef struct GameSrv_DialogSender {
    uint16_t header;
    uint32_t agent_id;
} GameSrv_DialogSender;

// `skill_id` is 0xFFFFFFFF for a button without a skill.
typedef struct GameSrv_DialogButton {
    uint16_t header;
    uint8_t  icon;
    uint32_t n_label;
    uint16_t label[128];
    uint32_t dialog_id;
    uint32_t skill_id;
} GameSrv_DialogButton;

// The line an NPC says above its head and in the chat. `type` is 1 when the
// text names the player on 490.
typedef struct GameSrv_AgentDisplayDialog {
    uint16_t header;
    uint32_t agent_id;
    uint32_t n_name;
    uint16_t name[32];
    uint8_t  type;
    uint32_t n_text;
    uint16_t text[122];
} GameSrv_AgentDisplayDialog;

// Follows CHAT_MESSAGE_CORE: the NPC that says it.
typedef struct GameSrv_ChatMessageNpc {
    uint16_t header;
    uint32_t agent_id;
    uint8_t  channel;
    uint32_t n_name;
    uint16_t name[8];
} GameSrv_ChatMessageNpc;

// Message 122. The tutorial hints of 490 come with it (not confirmed): an id,
// three texts and five numbers.
typedef struct GameSrv_Unk122 {
    uint16_t header;
    uint32_t hint_id;
    uint32_t n_text1;
    uint16_t text1[8];
    uint32_t n_text2;
    uint16_t text2[8];
    uint32_t n_text3;
    uint16_t text3[8];
    uint32_t values[5];
} GameSrv_Unk122;

// Message 146. 490 sends [4718696, 0xFFFF0000, 0] every 10 s while 4916
// waits for the player to take the chest's item.
// SKILL_WINDOW_COUNT [skill, count]: the first message of a new skill.
typedef struct GameSrv_SkillWindowCount {
    uint16_t header;
    uint16_t skill_id;
    uint32_t count;
} GameSrv_SkillWindowCount;

// SKILLBAR_UPDATE_SKILL [agent, slot, skill, 0]
typedef struct GameSrv_SkillbarUpdateSkill {
    uint16_t header;
    uint32_t agent_id;
    uint8_t  slot;
    uint16_t skill_id;
    uint32_t h000B;
} GameSrv_SkillbarUpdateSkill;

// Message 28 [skill, 0] after SKILLBAR_UPDATE_SKILL. The official servers
// sent it for each skill 490 gave.
typedef struct GameSrv_Unk28 {
    uint16_t header;
    uint16_t skill_id;
    uint8_t  h0004;
} GameSrv_Unk28;

typedef struct GameSrv_Unk146 {
    uint16_t header;
    uint32_t h0002;
    uint32_t h0006;
    uint16_t h000A;
} GameSrv_Unk146;

typedef struct GameSrv_AgentSpeechBubble {
    uint16_t header;
    uint32_t agent_id;
    uint32_t n_text;
    uint16_t text[122];
} GameSrv_AgentSpeechBubble;

// A marker is a position, its plane and its map. The position is (inf, inf)
// when the map isn't the one the client is on.
typedef struct GameSrv_QuestAdd {
    uint16_t header;
    uint32_t quest_id;
    Vec2f    marker;
    uint16_t marker_plane;
    uint16_t marker_map_id;
    uint32_t flags;
    uint32_t n_category;
    uint16_t category[8];
    uint32_t n_name;
    uint16_t name[8];
    uint32_t n_giver;
    uint16_t giver[8];
    uint16_t map_id;
} GameSrv_QuestAdd;

typedef struct GameSrv_QuestGeneralInfo {
    uint16_t header;
    uint32_t quest_id;
    uint32_t flags;
    uint32_t n_category;
    uint16_t category[8];
    uint32_t n_name;
    uint16_t name[8];
    uint32_t n_giver;
    uint16_t giver[8];
    uint16_t map_id;
} GameSrv_QuestGeneralInfo;

typedef struct GameSrv_QuestDescription {
    uint16_t header;
    uint32_t quest_id;
    uint32_t n_description;
    uint16_t description[128];
    uint32_t n_objectives;
    uint16_t objectives[128];
} GameSrv_QuestDescription;

// QUEST_UPDATE_MARKER, QUEST_ADD_MARKER and message 77 which the official
// servers send in place of QUEST_UPDATE_MARKER when the quest only waits for
// its reward (or for the player to travel on).
typedef struct GameSrv_QuestMarker {
    uint16_t header;
    uint32_t quest_id;
    Vec2f    marker;
    uint16_t marker_plane;
    uint16_t marker_map_id;
} GameSrv_QuestMarker;

typedef struct GameSrv_QuestUpdateName {
    uint16_t header;
    uint32_t quest_id;
    uint32_t n_name;
    uint16_t name[128];
} GameSrv_QuestUpdateName;

typedef struct GameSrv_QuestRemove {
    uint16_t header;
    uint32_t quest_id;
} GameSrv_QuestRemove;

typedef struct GameSrv_MissionStreamStart {
    uint16_t header;
} GameSrv_MissionStreamStart;

typedef struct GameSrv_MissionObjectiveAdd {
    uint16_t header;
    uint32_t objective_id;
    uint32_t type;
    uint32_t n_text;
    uint16_t text[128];
} GameSrv_MissionObjectiveAdd;

typedef struct GameSrv_MissionObjectiveComplete {
    uint16_t header;
    uint32_t objective_id;
} GameSrv_MissionObjectiveComplete;

typedef struct GameSrv_MissionInfoboxAdd {
    uint16_t header;
    uint32_t n_text;
    uint16_t text[128];
    uint32_t flags;
} GameSrv_MissionInfoboxAdd;

// Message 434 [map, 0, 0] which the official servers send after
// MAP_UPDATE_CURRENT when a dialog choice sends the player to another map.
typedef struct GameSrv_Unk434 {
    uint16_t header;
    uint16_t map_id;
    uint8_t  h0004;
    uint32_t h0005;
} GameSrv_Unk434;

// ---------------------------------------------------------------------------
// Chests, items on the ground and equipment (see GmLoot.c).

// The client opens a gadget (INTERACT_GADGET) or picks up an item on the
// ground (INTERACT_ITEM). `agent_id` is the gadget's or the item's agent.
typedef struct GameSrv_InteractAgent {
    uint16_t header;
    uint32_t agent_id;
    uint8_t  call_target;
} GameSrv_InteractAgent;

typedef struct GameSrv_EquipItem {
    uint16_t header;
    uint32_t item_id;
} GameSrv_EquipItem;

// The agent the item on the ground is for. The official servers send 600.0
// for an item a chest or a mob dropped for the player (the time in seconds
// only that agent may pick it up?).
typedef struct GameSrv_ItemUpdateOwner {
    uint16_t header;
    uint32_t item_id;
    uint16_t agent_id;
    float    time;
} GameSrv_ItemUpdateOwner;

// The agent (a chest or a dead mob) an item on the ground came from. It comes
// right before WORLD_CREATE_AGENT of the item.
typedef struct GameSrv_ItemDropSource {
    uint16_t header;
    uint16_t item_agent_id;
    uint16_t source_agent_id;
} GameSrv_ItemDropSource;

// Message 345 [item, agent]. The official servers send it when the agent
// picks the item up, before the item goes to its bag.
typedef struct GameSrv_Unk345 {
    uint16_t header;
    uint32_t item_id;
    uint16_t agent_id;
} GameSrv_Unk345;

// Message 111 [agent, slot, item]. The official servers send [player, 0,
// item] after ITEM_CHANGE_LOCATION when the player equips a weapon (slot 0
// is the lead hand?) and [mob, 1, 0] when a mob dies.
typedef struct GameSrv_Unk111 {
    uint16_t header;
    uint32_t agent_id;
    uint32_t slot;
    uint32_t item_id;
} GameSrv_Unk111;

// Combat (see GmCombat.c).

// The client attacks an agent (ATTACK_AGENT). Same fields as INTERACT_LIVING.
typedef struct GameSrv_AttackAgent {
    uint16_t header;
    uint32_t agent_id;
    uint8_t  call_target;
} GameSrv_AttackAgent;

// AGENT_PROPERTY_UPDATE_INT_TARGET [prop, agent, target, value]. Property 4
// [attacker, target, 0] starts an attack.
typedef struct GameSrv_UpdateAgentIntPropertyTarget {
    uint16_t header;
    uint32_t prop_id;
    uint32_t agent_id;
    uint32_t target_id;
    uint32_t value;
} GameSrv_UpdateAgentIntPropertyTarget;

// AGENT_PROPERTY_UPDATE_FLOAT_TARGET [prop, target, source, value]. Property
// 16 (17 for a critical hit) is a hit on `target`: `value` is minus the damage
// over the target's max health.
typedef struct GameSrv_UpdateAgentFloatPropertyTarget {
    uint16_t header;
    uint32_t prop_id;
    uint32_t target_id;
    uint32_t source_id;
    float    value;
} GameSrv_UpdateAgentFloatPropertyTarget;

// AGENT_UPDATE_EFFECTS [agent, effects]: 16 is dead.
typedef struct GameSrv_AgentUpdateEffects {
    uint16_t header;
    uint32_t agent_id;
    uint32_t effects;
} GameSrv_AgentUpdateEffects;

typedef struct GameSrv_AgentPlayerDie {
    uint16_t header;
    uint32_t agent_id;
} GameSrv_AgentPlayerDie;

// CHARACTER_FACTION_UPDATE [type, amount]: what the character gained (or lost,
// negative) of a faction type. 0 is the experience and 10 the morale.
typedef struct GameSrv_CharacterFactionUpdate {
    uint16_t header;
    uint32_t type;
    uint32_t amount;
} GameSrv_CharacterFactionUpdate;

// Message 74 [quest]: after the second QUEST_REMOVE of a quest's reward.
typedef struct GameSrv_Unk74 {
    uint16_t header;
    uint32_t quest_id;
} GameSrv_Unk74;

// ATTRIBUTE_INCREASE and ATTRIBUTE_DECREASE [agent, 0, attribute]
typedef struct GameSrv_ChangeAttribute {
    uint16_t header;
    uint32_t agent_id;
    uint32_t h0006;
    uint32_t attribute;
} GameSrv_ChangeAttribute;

// Message 53 [agent, seconds, 1.0]: the time between the attacks of the agent.
// The official servers send it before the first attack of an agent.
typedef struct GameSrv_Unk53 {
    uint16_t header;
    uint32_t agent_id;
    float    attack_time;
    float    h0008;
} GameSrv_Unk53;

// Message 38 [agent, n]: [mob, killer] after a death, [player, 4] when the
// player dies and [player, 5] when it's resurrected.
typedef struct GameSrv_Unk38 {
    uint16_t header;
    uint32_t agent_id;
    uint8_t  value;
} GameSrv_Unk38;

// Message 156 [agent, morale]: 100 without death penalty or morale boost.
typedef struct GameSrv_Unk156 {
    uint16_t header;
    uint32_t agent_id;
    uint32_t morale;
} GameSrv_Unk156;

// INSTANCE_COUNTDOWN [text, h1, h2, ms]: the resurrection countdown of a dead
// player is [0x575, 5, 0, 10000].
typedef struct GameSrv_InstanceCountdown {
    uint16_t header;
    uint32_t n_text;
    uint16_t text[122];
    uint8_t  h1;
    uint32_t h2;
    uint32_t duration_ms;
} GameSrv_InstanceCountdown;

typedef struct GameSrv_InstanceCountdownStop {
    uint16_t header;
} GameSrv_InstanceCountdownStop;

// Skills (see GmSkills.c).

// USE_SKILL and USE_ATTACK_SKILL [skill, 0, target, call target]. The target
// is 0 for a skill on the player itself without a target.
typedef struct GameSrv_UseSkill {
    uint16_t header;
    uint32_t skill_id;
    uint32_t h0006;
    uint32_t target_id;
    uint8_t  call_target;
} GameSrv_UseSkill;

// SKILL_ACTIVATE, SKILL_CANCEL, SKILL_INTERUPTED and SKILL_RECHARGED
// [agent, skill, 0] (see GmSkills.c for what each one is).
typedef struct GameSrv_SkillEvent {
    uint16_t header;
    uint32_t agent_id;
    uint16_t skill_id;
    uint32_t h0008;
} GameSrv_SkillEvent;

// SKILL_RECHARGE [agent, skill, 0, recharge in seconds]
typedef struct GameSrv_SkillRecharge {
    uint16_t header;
    uint32_t agent_id;
    uint16_t skill_id;
    uint32_t h0008;
    uint32_t recharge;
} GameSrv_SkillRecharge;

// EFFECT_APPLIED [agent, skill, attribute rank, effect id, duration in
// seconds]: an effect in the effect monitor of the player.
typedef struct GameSrv_EffectApplied {
    uint16_t header;
    uint32_t agent_id;
    uint16_t skill_id;
    uint32_t attribute_rank;
    uint32_t effect_id;
    float    duration;
} GameSrv_EffectApplied;

// EFFECT_REMOVED [agent, effect id]
typedef struct GameSrv_EffectRemoved {
    uint16_t header;
    uint32_t agent_id;
    uint32_t effect_id;
} GameSrv_EffectRemoved;

typedef union GameCliMsg {
    uint16_t                             header;
    uint8_t                              buffer[MSG_MAX_BUFFER_SIZE];
    GameSrv_LoadSpawnPoint               load_spawn_point;
    GameSrv_RequestPlayers               request_players;
    GameSrv_RequestItems                 request_items;
    GameSrv_CharCreationChangeProf       char_creation_change_prof;
    GameSrv_ChangeEquippedItemColor      change_equipped_item_color;
    GameSrv_CharCreationConfirm          char_creation_confirm;
    GameSrv_ChatMessage                  chat_message;
    GameSrv_MoveToCoord                  move_to_coord;
    GameSrv_MoveInDirection              move_in_direction;
    GameSrv_LastPosBeforeMoveCanceled    last_pos_before_move_canceled;
    GameSrv_DropItem                     drop_item;
    GameSrv_InteractLiving               interact_living;
    GameSrv_SendDialog                   send_dialog;
    GameSrv_InteractAgent                interact_agent;
    GameSrv_EquipItem                    equip_item;
    GameSrv_QuestRequestInfos            quest_request_infos;
    GameSrv_AttackAgent                  attack_agent;
    GameSrv_UseSkill                     use_skill;
    GameSrv_ChangeAttribute              change_attribute;
} GameCliMsg;

typedef union GameSrvMsg {
    uint16_t                             header;
    uint8_t                              buffer[MSG_MAX_BUFFER_SIZE];
    GameSrv_PingReply                    ping_reply;
    GameSrv_InstanceHead                 instance_head;
    GameSrv_InstancePlayerName           instance_player_name;
    GameSrv_InstanceInfo                 instance_info;
    GameSrv_ReadyForMapSpawn             ready_for_map_spawn;
    GameSrv_ItemStreamCreate             item_stream_create;
    GameSrv_UpdateGold                   update_gold;
    GameSrv_WeaponSet                    weapon_set;
    GameSrv_LoadSpawnPoint               load_spawn_point;
    GameSrv_UpdateProfession             update_profession;
    GameSrv_UnlockedProfession           unlocked_profession;
    GameSrv_UpdateActiveWeapon           update_active_weapon_set;
    GameSrv_InventoryCreateBag           inventory_create_bag;
    GameSrv_UpdatePvpUnlockedSkills      update_pvp_unlocked_skills;
    GameSrv_UpdatePveUnlockedSkills      update_pve_unlocked_skills;
    GameSrv_UnlockedPvpHeroes            unlocked_pvp_heroes;
    GameSrv_PvpItemAddUnlock             pvp_item_add_unlock;
    GameSrv_AccountFeature               account_feature;
    GameSrv_KurzickMax                   kurzick_max;
    GameSrv_LuxonMax                     luxon_max;
    GameSrv_BalthazarMax                 balthazar_max;
    GameSrv_ImperialMax                  imperial_max;
    GameSrv_SkillbarUpdate               skillbar_update;
    GameSrv_UpdateAgentIntProperty       update_agent_int_property;
    GameSrv_UpdateAgentFloatProperty     update_agent_float_property;
    GameSrv_UpdatePlayerFactions         update_player_factions;
    GameSrv_CreateNamedItem              create_named_item;
    GameSrv_CreateUnamedItem             create_unnamed_item;
    GameSrv_ItemRemove                   item_remove;
    GameSrv_ItemSetProfession            item_set_profession;
    GameSrv_ItemMoveToLocation           item_move_to_location;
    GameSrv_CharCreationError            char_creation_error;
    GameSrv_CharCreationSuccess          char_creation_success;
    GameSrv_PlayerHeroNameAndInfo        player_hero_name_and_info;
    GameSrv_HardModeUnlocked             hard_mode_unlocked;
    GameSrv_UpdateCurrentMap             update_current_map;
    GameSrv_InstanceRedirect             instance_redirect;
    GameSrv_InstanceManifestData         instance_manifest_data;
    GameSrv_InstanceManifestDone         instance_manifest_done;
    GameSrv_InstanceManifestPhase        instance_manifest_phase;
    GameSrv_SpawnPoint                   spawn_point;
    GameSrv_InstanceLoaded               instance_loaded;
    GameSrv_UnlockedMaps                 unlocked_maps;
    GameSrv_UpdateAgentAttributePoints   update_agent_attribute_points;
    GameSrv_UpdateAgentAttributes        update_agent_attributes;
    GameSrv_AgentLoadTime                agent_load_time;
    GameSrv_CreateAgentMsg               create_agent;
    GameSrv_PlayerCreate                 player_create;
    GameSrv_PlayerDestroy                player_destroy;
    GameSrv_InitialAgentEffects          initial_agent_effects;
    GameSrv_AgentRemove                  agent_remove;
    GameSrv_CinematicData                cinematic_data;
    GameSrv_CinematicStart               cinematic_start;
    GameSrv_CinematicText                cinematic_text;
    GameSrv_Unk103                       unk103;
    GameSrv_AgentUpdateProfession        agent_update_profession;
    GameSrv_AgentCreateNpc               agent_create_npc;
    GameSrv_UpdateAgentSpeedBase         update_agent_speed_base;
    GameSrv_UpdatePlayerAgent            update_player_agent;
    GameSrv_NpcUpdateProperties          npc_update_properties;
    GameSrv_NpcUpdateModel               npc_update_model;
    GameSrv_NpcUpdateWeapons             npc_update_weapons;
    GameSrv_AgentUpdateNpcName           agent_update_npc_name;
    GameSrv_AgentUpdateScale             agent_update_scale;
    GameSrv_GadgetInfo                   gadget_info;
    GameSrv_GadgetModel                  gadget_model;
    GameSrv_Unk277                       unk277;
    GameSrv_Unk404                       unk404;
    GameSrv_ManipulateMapObject          manipulate_map_object;
    GameSrv_ManipulateMapObject2         manipulate_map_object2;
    GameSrv_CreatePartyMsg               create_party;
    GameSrv_AddPartyPlayer               add_party_player;
    GameSrv_RemovePartyPlayer            remove_party_player;
    GameSrv_AddPartyHero                 add_party_hero;
    GameSrv_RemovePartyHero              remove_party_hero;
    GameSrv_PartyMemberStreamEnd         party_member_stream_end;
    GameSrv_UpdatePlayerParty            update_player_party;
    GameSrv_UpdateAgentVisualEquipment   update_agent_visual_equipment;
    GameSrv_CreateEquipmentItem          create_equipment_item;
    GameSrv_UpdateWorldSimulationTick    world_simulation_tick;
    GameSrv_UpdateAgentPostion           update_agent_position;
    GameSrv_MoveAgentToPoint             move_agent_to_point;
    GameSrv_UpdateAgentDirection         update_agent_direction;
    GameSrv_UpdateAgentSpeed             update_agent_speed;
    GameSrv_AgentStopMoving              agent_stop_moving;
    GameSrv_UpdateAgentRotation          update_agent_rotation;
    GameSrv_AgentDisplayCape             agent_display_cape;
    GameSrv_UpdatePlayerPartySize        update_player_party_size;
    GameSrv_AddPlayerToPlayerParty       add_player_to_player_party;
    GameSrv_ChatMessageCore              chat_message_core;
    GameSrv_ChatMessageLocal             chat_message_local;
    GameSrv_ChatMessageGlobal            chat_message_global;
    GameSrv_ChatMessageWhisper           chat_message_whisper;
    GameSrv_ChatMessageServer            chat_message_server;
    GameSrv_TransferGameServerInfo       transfer_game_server_info;
    GameSrv_AgentUpdateDestination       agent_update_destination;
    GameSrv_DialogBody                   dialog_body;
    GameSrv_DialogSender                 dialog_sender;
    GameSrv_DialogButton                 dialog_button;
    GameSrv_AgentSpeechBubble            agent_speech_bubble;
    GameSrv_AgentDisplayDialog           agent_display_dialog;
    GameSrv_ChatMessageNpc               chat_message_npc;
    GameSrv_Unk122                       unk122;
    GameSrv_Unk146                       unk146;
    GameSrv_SkillWindowCount             skill_window_count;
    GameSrv_SkillbarUpdateSkill          skillbar_update_skill;
    GameSrv_Unk28                        unk28;
    GameSrv_QuestAdd                     quest_add;
    GameSrv_QuestGeneralInfo             quest_general_info;
    GameSrv_QuestDescription             quest_description;
    GameSrv_QuestMarker                  quest_marker;
    GameSrv_QuestUpdateName              quest_update_name;
    GameSrv_QuestRemove                  quest_remove;
    GameSrv_MissionStreamStart           mission_stream_start;
    GameSrv_MissionObjectiveAdd          mission_objective_add;
    GameSrv_MissionObjectiveComplete     mission_objective_complete;
    GameSrv_MissionInfoboxAdd            mission_infobox_add;
    GameSrv_Unk434                       unk434;
    GameSrv_ItemUpdateOwner              item_update_owner;
    GameSrv_ItemDropSource               item_drop_source;
    GameSrv_Unk345                       unk345;
    GameSrv_Unk111                       unk111;
    GameSrv_UpdateAgentIntPropertyTarget update_agent_int_property_target;
    GameSrv_UpdateAgentFloatPropertyTarget update_agent_float_property_target;
    GameSrv_AgentUpdateEffects           agent_update_effects;
    GameSrv_AgentPlayerDie               agent_player_die;
    GameSrv_CharacterFactionUpdate       character_faction_update;
    GameSrv_AgentAttributePointsValue    attribute_points_value;
    GameSrv_AgentUpdateAttribute         agent_update_attribute;
    GameSrv_Unk54                        unk54;
    GameSrv_Unk74                        unk74;
    GameSrv_Unk53                        unk53;
    GameSrv_Unk38                        unk38;
    GameSrv_Unk156                       unk156;
    GameSrv_Unk430                       unk430;
    GameSrv_InstanceCountdown            instance_countdown;
    GameSrv_InstanceCountdownStop        instance_countdown_stop;
    GameSrv_SkillEvent                   skill_event;
    GameSrv_SkillRecharge                skill_recharge;
    GameSrv_EffectApplied                effect_applied;
    GameSrv_EffectRemoved                effect_removed;
} GameSrvMsg;
#pragma pack(pop)
