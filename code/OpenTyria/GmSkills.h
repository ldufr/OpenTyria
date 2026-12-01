#pragma once

// The skills of the client and their use by the players (see GmSkills.c).

// The skill types of the client's table. Each one is the type of GWCA plus 1.
typedef enum GmSkillType {
    GmSkillType_Enchantment = 6,
    GmSkillType_Signet      = 7,
    GmSkillType_Skill       = 10,
    GmSkillType_Attack      = 14,
    GmSkillType_Shout       = 15,
} GmSkillType;

// What a skill targets: nothing or the player itself, a foe or a dead ally.
typedef enum GmSkillTarget {
    GmSkillTarget_Self     = 0,
    GmSkillTarget_Foe      = 5,
    GmSkillTarget_DeadAlly = 6,
} GmSkillTarget;

// The skills the players of 490 get (see the story of data/maps/490.json).
#define GM_SKILL_HEALING_SIGNET      1
#define GM_SKILL_RESURRECTION_SIGNET 2
#define GM_SKILL_POWER_ATTACK        322
#define GM_SKILL_POWER_SHOT          394
#define GM_SKILL_TROLL_UNGUENT       446
#define GM_SKILL_PIOUS_ASSAULT       1490
#define GM_SKILL_VITAL_BOON          1506

// A skill of the client's table. The values at attribute rank 0 and 15 of
// its duration, its main value ("scale") and its second value ("bonus") go
// in a straight line between the two.
typedef struct GmSkill {
    uint16_t skill_id;
    uint8_t  type;
    uint8_t  profession;
    uint8_t  attribute;
    uint8_t  target;
    uint8_t  energy_cost;
    uint32_t adrenaline;
    float    activation;
    float    aftercast;
    uint32_t duration0;
    uint32_t duration15;
    uint32_t recharge;
    uint32_t scale0;
    uint32_t scale15;
    uint32_t bonus0;
    uint32_t bonus15;
    // Property 21 when the activation ends (0 for none).
    uint32_t caster_body_animation;
    // The string id of its name (see MapperSkills_Name).
    uint32_t name_id;
} GmSkill;

// Reads the skill table of Gw.exe in `game_dir`. Without it every skill use
// is refused.
bool GmSkills_LoadFromExe(const char *game_dir);
// Adds or replaces a skill of the table (the tests).
void GmSkills_Add(const GmSkill *skill);
// NULL for a skill that isn't in the table.
const GmSkill* GmSkills_Get(uint32_t skill_id);
uint32_t GmSkills_AtRank(uint32_t at0, uint32_t at15, uint32_t rank);

// USE_SKILL and USE_ATTACK_SKILL.
int  GameSrv_HandleUseSkill(GameSrv *srv, uint16_t player_id, GameSrv_UseSkill *msg);
// The ends of the activations, the aftercasts, the recharges and the effects.
// Runs every frame.
void GameSrv_UpdateSkills(GameSrv *srv);
// A move of the player during a cast or its aftercast waits for its end like
// on the official servers. Returns true when the move waits.
bool GameSrv_QueueMoveDuringCast(GameSrv *srv, GmPlayer *player, const GameCliMsg *msg);
// The agent died: its cast and its effects end.
void GameSrv_EndAgentSkills(GameSrv *srv, GmAgent *agent);
// What the effects add to the max health of the agent.
uint32_t GameSrv_SkillHealthBonus(const GmAgent *agent);

// The attack skill of a swing (see GmCombat_Swing and GmCombat_Hit): its
// start, the damage it adds and its end at the hit.
void     GameSrv_StartSwingSkill(GameSrv *srv, GmAgent *agent);
uint32_t GameSrv_SwingSkillDamage(GameSrv *srv, const GmAgent *agent);
void     GameSrv_EndSwingSkill(GameSrv *srv, GmAgent *agent, bool hit);
