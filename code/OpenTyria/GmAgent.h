#pragma once

typedef enum AgentType {
    AgentType_None   = 0,
    AgentType_Living = 1,
    AgentType_Gadget = 2,
    AgentType_Item   = 4,
} AgentType;

typedef enum AgentMoveMode {
    AgentMoveMode_Moving        = 1,
    AgentMoveMode_KeyboardStop  = 9,
} AgentMoveMode;

#define CHAR_CLASS_BASE_MASK    0xF0000000
#define CHAR_CLASS_PLAYER_BASE  0x30000000
#define CHAR_CLASS_MONSTER_BASE 0x20000000

// The turn speed of AGENT_UPDATE_ROTATION in radians per second (2pi/3). The
// official servers send it when they turn an NPC to its heading.
#define GM_AGENT_TURN_SPEED 2.0943951f

// An effect of a skill (EFFECT_APPLIED). What it adds goes away with it.
#define GM_MAX_SKILL_EFFECTS 8
typedef struct GmSkillEffect {
    uint16_t skill_id;
    uint32_t effect_id;
    int64_t  end_ms;
    // Added to the max health and to the health regeneration in pips.
    uint32_t health_bonus;
    uint32_t regen_pips;
    // The health it gives when it ends (Vital Boon).
    uint32_t end_heal;
    bool     enchantment;
} GmSkillEffect;

typedef struct GmAgent {
    GmIdHeader    IdHeader;
    uint32_t      agent_id;
    GmPos         position;
    Vec2f         direction;
    GmPos         destination;
    float         rotation;
    uint32_t      model_id;
    uint32_t      load_time;
    uint32_t      health_max;
    uint32_t      energy_max;
    float         health_per_sec;
    float         energy_per_sec;
    float         health;
    float         energy;
    AgentType     agent_type;
    float         speed_base;
    float         speed;
    // AgentMoveMode_* of the last AGENT_UPDATE_SPEED (0 before the first).
    uint8_t       move_mode;
    // Set while the player moves with the keyboard (MOVE_IN_DIRECTION).
    bool          keyboard_moving;
    // The direction of the last AGENT_UPDATE_DIRECTION of a keyboard move.
    Vec2f         sent_direction;
    uint32_t      level;
    uint32_t      effects;
    uint32_t      player_team_token;
    size_t        waypoint_idx;
    WaypointArray waypoints;
    // Set for the agents the map starts with (see GmMapPopulation.h).
    const struct GmMapAgent *map_agent;
    uint32_t      leadhand_item_id;
    uint32_t      offhand_item_id;
    // An item on the ground (AgentType_Item, `model_id` is the item id): the
    // agent it's for (ITEM_UPDATE_OWNER, 0 for anyone) and the agent it came
    // from (ITEM_DROP_SOURCE, 0 for none). See GmLoot.c.
    uint32_t      item_owner_id;
    uint32_t      drop_source_id;
    // A gadget: the value of its last GAME_SMSG 277 and whether its chest
    // was opened.
    uint32_t      gadget_state;
    bool          chest_opened;
    // Combat (see GmCombat.c). `combat` is the recorded combat of a mob's NPC
    // type or NULL.
    const struct GmNpcCombat *combat;
    bool          is_dead;
    // The agent that killed it (0 for none).
    uint32_t      killer_id;
    // The frame times in ms of the death, the next swing, the hit of the
    // swing in progress (0 for none) and the next AGENT_UPDATE_DESTINATION of
    // a chase.
    int64_t       death_ms;
    int64_t       next_swing_ms;
    int64_t       hit_ms;
    int64_t       chase_ms;
    // The agent it attacks (0 for none) and the attack time of the last
    // message 53 (0 before the first).
    uint32_t      attack_target_id;
    uint32_t      sent_attack_ms;
    // A mob or an ally: where it goes back to after a fight and the speed
    // modifier a mob walks with there
    // (the h0023 of WORLD_CREATE_AGENT). `running` while it runs at 1.0.
    GmPos         home;
    float         walk_modifier;
    bool          running;
    // A mob or an ally without a target: the frame time it looks for one
    // again after what was in range was out of reach (see GmCombat_FindFoe).
    int64_t       next_aggro_ms;
    // The frame time of its last hit or damage and the pips of natural
    // regeneration it gets since (property 44).
    int64_t       last_combat_ms;
    uint32_t      regen_pips;
    // Skills (see GmSkills.c): the skill it casts (0 for none), its target,
    // the frame times in ms its activation and its aftercast end (0 once
    // they did) and the slot of the player's skill bar it came from.
    uint16_t      cast_skill_id;
    uint8_t       cast_slot;
    uint32_t      cast_target_id;
    int64_t       cast_end_ms;
    int64_t       aftercast_end_ms;
    // The attack skill of the next swing then of the swing in progress (0
    // for none) and their slots.
    uint16_t      attack_skill_id;
    uint8_t       attack_skill_slot;
    uint16_t      swing_skill_id;
    uint8_t       swing_skill_slot;
    // The effects of skills on it and the health regeneration in pips they
    // add to the natural one.
    GmSkillEffect skill_effects[GM_MAX_SKILL_EFFECTS];
    uint32_t      n_skill_effects;
    uint32_t      skill_regen_pips;
} GmAgent;
typedef GmIdTable(GmAgent) GmAgentArray;

GmAgent* GameSrv_CreateAgent(GameSrv *srv);
GmAgent* GameSrv_GetAgent(GameSrv *srv, uint32_t agent_id);
GmAgent* GameSrv_GetAgentOrAbort(GameSrv *srv, uint32_t agent_id);
GmAgent* GameSrv_FindAgentByModel(GameSrv *srv, uint32_t model_id);
void     GameSrv_RemoveAgentById(GameSrv *srv, uint32_t agent_id);
GmAgent* GameSrv_GetAgentByPlayerId(GameSrv *srv, uint32_t player_id);

void GameSrv_CancelAgentMovement(GmAgent *agent);

void GameSrv_SendAgentHealthEnergy(GameSrv *srv, GameConnection *conn, GmAgent *agent);
GameSrvMsg* GameSrv_BuildAgentLevelMsg(GameSrv *srv, GmAgent *agent, size_t *size);
void GameSrv_SendAgentLevel(GameSrv *srv, GameConnection *conn, GmAgent *agent);
void GameSrv_BroadcastAgentLevel(GameSrv *srv, GmAgent *agent);
void GameSrv_SendAgentLoadTime(GameSrv *srv, GameConnection *conn, GmAgent *agent);
GameSrvMsg* GameSrv_BuildCreateAgentMsg(GameSrv *srv, GmAgent *agent, size_t *size);
void GameSrv_SendCreateAgent(GameSrv *srv, GameConnection *conn, GmAgent *agent);
void GameSrv_BroadcastCreateAgent(GameSrv *srv, GmAgent *agent);
GameSrvMsg* GameSrv_BuildAgentInitialEffectsMsg(GameSrv *srv, GmAgent *agent, size_t *size);
void GameSrv_SendAgentInitialEffects(GameSrv *srv, GameConnection *conn, GmAgent *agent);
void GameSrv_BroadcastAgentInitialEffects(GameSrv *srv, GmAgent *agent);
void GameSrv_SendUpdateAgentVisualEquipment(GameSrv *srv, GameConnection *conn, GmAgent *agent, GmBagArray *bags);
void GameSrv_BroadcastUpdateAgentVisualEquipment(GameSrv *srv, GmAgent *agent, GmBagArray *bags);
void GameSrv_SendUpdateControlledAgent(GameSrv *srv, GameConnection *conn, GmAgent *agent);
void GameSrv_BroadcastAgentPosition(GameSrv *srv, GmAgent *agent);
void GameSrv_BroadcastWorldSimulationTick(GameSrv *srv, uint32_t delta_ms);
void GameSrv_BroadcastAgentStopMoving(GameSrv *srv, uint32_t agent_id);
GameSrvMsg* GameSrv_BuildAgentDisplayCapeMsg(GameSrv *srv, GmAgent *agent, size_t *size);
void GameSrv_SendAgentDisplayCape(GameSrv *srv, GameConnection *conn, GmAgent *agent);
void GameSrv_BroadcastAgentDisplayCape(GameSrv *srv, GmAgent *agent);
void GameSrv_SendWorldAgents(GameSrv *srv, GameConnection *conn, GmAgent *player_agent);
void GameSrv_WorldTick(GameSrv *srv);

int GameSrv_HandleMoveToCoord(GameSrv *srv, uint16_t player_id, GameSrv_MoveToCoord *msg);
int GameSrv_HandleMoveInDirection(GameSrv *srv, uint16_t player_id, GameSrv_MoveInDirection *msg);
int GameSrv_HandleCancelMovement(GameSrv *srv, uint16_t player_id);
int GameSrv_HandleLastPosOnMoveCanceled(GameSrv *srv, uint16_t player_id, GameSrv_LastPosBeforeMoveCanceled *msg);
