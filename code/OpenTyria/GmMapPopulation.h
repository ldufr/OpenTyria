#pragma once

// The agents a map starts with: NPCs, gadgets and the weapons the NPCs hold.
// It's read from the map's manifest (see GmMapManifest.h) which
// `Mapper gen-map-population` (code/mapper) writes from an official trace.

#define GM_NPC_MAX_MODEL_FILES 8
#define GM_MAP_AGENT_MAX_PROPS 4
#define GM_MAP_AGENT_MAX_DROPS 8

#define GM_NPC_MAX_DROPS 8

// An item a mob dropped when it died: the index in `GmMapPopulation.items` and
// the number of the recorded deaths it dropped in. `owner` when it was for
// the player (ITEM_UPDATE_OWNER) and `source` when ITEM_DROP_SOURCE named the
// mob.
typedef struct GmNpcDrop {
    int32_t  item;
    uint32_t count;
    bool     owner;
    bool     source;
} GmNpcDrop;

// How an NPC type fought in the trace (see GmCombat.c). A value that wasn't
// recorded is 0 and the server uses its default.
typedef struct GmNpcCombat {
    // The max health (AGENT_PROPERTY_UPDATE_INT 42).
    uint32_t  health;
    // The time between two attacks (GAME_SMSG 53).
    uint32_t  attack_ms;
    // The damage of a hit on an agent whose max health was known.
    uint32_t  damage_min;
    uint32_t  damage_max;
    // CHARACTER_FACTION_UPDATE [0, xp] when it died.
    uint32_t  xp;
    // The deaths recorded and what they dropped.
    uint32_t  deaths;
    uint32_t  n_drops;
    GmNpcDrop drops[GM_NPC_MAX_DROPS];
} GmNpcCombat;

// Sent in NPC_UPDATE_PROPERTIES and NPC_UPDATE_MODEL before the first agent
// that uses it. The agent's model id is CHAR_CLASS_MONSTER_BASE | npc_id.
typedef struct GmNpcTemplate {
    uint32_t        npc_id;
    uint32_t        file_id;
    uint32_t        h0008;
    uint32_t        scale;
    uint32_t        h0010;
    uint32_t        flags;
    uint8_t         profession;
    uint8_t         level;
    uint32_t        n_name;
    const uint16_t *name;
    // The official servers send no NPC_UPDATE_MODEL for some NPCs.
    bool            has_model;
    uint32_t        n_model_files;
    uint32_t        model_files[GM_NPC_MAX_MODEL_FILES];
    // `combat` of the manifest.
    bool            has_combat;
    GmNpcCombat     combat;
} GmNpcTemplate;

// A gadget model. It's sent in GAME_SMSG 263 when it has a name and in 264
// otherwise before the first gadget that uses it.
typedef struct GmGadgetTemplate {
    uint32_t        model_id;
    bool            has_info;
    uint32_t        h1;
    uint32_t        h2;
    uint8_t         h3;
    uint32_t        n_name;
    const uint16_t *name;
} GmGadgetTemplate;

// An item an NPC holds or a chest drops. It's sent in CREATE_NAMED_ITEM.
typedef struct GmMapItem {
    uint32_t        file_id;
    uint8_t         item_type;
    uint8_t         dye_tint;
    uint16_t        dye_colors;
    uint16_t        materials;
    uint8_t         unk1;
    uint32_t        flags;
    uint32_t        value;
    uint32_t        model_id;
    uint32_t        quantity;
    bool            has_profession;
    uint8_t         profession;
    uint32_t        n_name;
    const uint16_t *name;
    uint32_t        n_modifiers;
    const uint32_t *modifiers;
} GmMapItem;

typedef struct GmMapAgentProp {
    uint32_t prop_id;
    // The bits of the float for AGENT_PROPERTY_UPDATE_FLOAT.
    uint32_t value;
} GmMapAgentProp;

typedef struct GmMapAgent {
    // The fields of WORLD_CREATE_AGENT. See GameSrv_CreateAgentMsg.
    uint32_t        model_id;
    uint8_t         agent_type;
    uint8_t         h000B;
    GmPos           position;
    Vec2f           direction;
    uint8_t         h001E;
    float           speed_base;
    float           h0023;
    uint32_t        h0027;
    // Four characters: 'nonc' for most NPCs, 'play' for the player's allies
    // and 'char' for the Charr.
    uint32_t        team_token;
    uint32_t        h003F;
    // AGENT_INITIAL_EFFECTS
    bool            has_effects;
    uint32_t        effects;
    // AGENT_UPDATE_NPC_NAME. Without it the client shows the NPC type's name.
    uint32_t        n_name;
    const uint16_t *name;
    // AGENT_UPDATE_SCALE
    bool            has_scale;
    uint32_t        scale;
    // The allies of the player (team 'play') get AGENT_CREATE_NPC, their level
    // (property 36) and AGENT_UPDATE_PROFESSION before WORLD_CREATE_AGENT.
    bool            is_ally;
    bool            has_level;
    uint32_t        level;
    bool            has_profession;
    uint8_t         primary;
    uint8_t         secondary;
    // NPC_UPDATE_WEAPONS. The weapons are indexes in `GmMapPopulation.items`
    // or -1.
    bool            has_weapons;
    int32_t         leadhand;
    int32_t         offhand;
    // GAME_SMSG 277 sent after a gadget.
    bool            has_h277;
    uint32_t        h277;
    // A chest the player opens with INTERACT_GADGET: the 277 it sends when it
    // opens and the items it drops (indexes in `GmMapPopulation.items`). It
    // opens once per instance. A drop with a profession is only for a player
    // of that primary profession (0 for every one). See GameSrv_OpenGadget.
    bool            is_chest;
    uint32_t        chest_h277;
    uint32_t        n_chest_drops;
    int32_t         chest_drops[GM_MAP_AGENT_MAX_DROPS];
    uint8_t         chest_drop_professions[GM_MAP_AGENT_MAX_DROPS];
    uint32_t        n_int_props;
    GmMapAgentProp  int_props[GM_MAP_AGENT_MAX_PROPS];
    uint32_t        n_float_props;
    GmMapAgentProp  float_props[GM_MAP_AGENT_MAX_PROPS];
    // The heading in radians the official servers turned it to with
    // AGENT_UPDATE_ROTATION right after they created it facing (1, 0).
    bool            has_rotation;
    float           rotation;
} GmMapAgent;

// MANIPULATE_MAP_OBJECT (270) or MANIPULATE_MAP_OBJECT2 (273).
typedef struct GmMapObjectUpdate {
    uint16_t header;
    uint16_t object_id;
    uint32_t value1;
    uint32_t value2;
    // The index in `GmMapPopulation.agents` of the agent it's sent right after
    // or -1 when it's sent with the map.
    int32_t  agent;
} GmMapObjectUpdate;

typedef struct GmMapPopulation {
    const GmNpcTemplate     *npcs;
    size_t                   n_npcs;
    const GmGadgetTemplate  *gadgets;
    size_t                   n_gadgets;
    const GmMapItem         *items;
    size_t                   n_items;
    const GmMapAgent        *agents;
    size_t                   n_agents;
    const GmMapObjectUpdate *map_objects;
    size_t                   n_map_objects;
    // The number of agents the official servers created before the player:
    // the server creates them with the map and the others once the first
    // player is there so the agent ids match.
    size_t                   n_before_player;
    // INSTANCE_MANIFEST_DATA of phase 0 and 1 sent with the map.
    slice_uint8_t            manifest[2];
} GmMapPopulation;

// The flags of GmPlayer.visible_agents and the other arrays of flags of a
// player (stb_ds arrays grown on demand).
bool GameSrv_FlagIsSet(const uint8_t *flags, size_t idx);
void GameSrv_SetFlag(uint8_t **flags, size_t idx, bool value);

bool GameSrv_PlayerSeesAgent(GameSrv *srv, const GmPlayer *player, uint32_t agent_id);
void GameSrv_BroadcastAgentMessage(GameSrv *srv, uint32_t agent_id, uint32_t other_id, GameSrvMsg *msg, size_t size);

int  GameSrv_PopulateMap(GameSrv *srv);
void GameSrv_PopulateAfterPlayer(GameSrv *srv);
void GameSrv_SendMapObjects(GameSrv *srv, GameConnection *conn);
void GameSrv_SendMapAgent(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *agent);
void GameSrv_UpdateVisibleAgents(GameSrv *srv, GameConnection *conn, GmPlayer *player, bool before_player);
