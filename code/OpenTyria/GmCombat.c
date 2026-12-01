#pragma once

// Mobs, attacks, deaths, drops and resurrection (see GmCombat.h). What the
// official servers sent on 490 in the recorded session:
//
//   ATTACK_AGENT [mob]   The player walks to the mob (AGENT_UPDATE_DESTINATION
//                        [player, mob, .., mob] every 500 ms). Then each
//                        swing: GAME_SMSG 53 [player, 1.5, 1.0] before the
//                        first one, AGENT_PROPERTY_UPDATE_INT_TARGET [4,
//                        player, mob, 0] and property 8 [player, 1]. The hit
//                        comes GM_COMBAT_HIT_FRACTION of the attack time
//                        later: property 1 [player, 0], property 42 [mob, max
//                        health] and AGENT_PROPERTY_UPDATE_FLOAT_TARGET [16
//                        (17 for a critical hit), mob, player, -damage / max
//                        health].
//   A mob dies           AGENT_UPDATE_EFFECTS [mob, 16], its drops with
//                        ITEM_DROP_SOURCE, CHARACTER_FACTION_UPDATE [0, xp],
//                        its other drops, AGENT_STOP_MOVING [mob] and 38 [mob,
//                        player]. Property 8 [player, 0] 0.6 s later. The body
//                        is removed 45 s after the death.
//   A mob aggroes        AGENT_UPDATE_SPEED [mob, 1.0, 1] (it walked at 0.35),
//                        AGENT_UPDATE_DESTINATION [mob, player, .., player],
//                        AGENT_STOP_MOVING then its swings like the player's.
//   The player dies      156 [player, morale], CHARACTER_FACTION_UPDATE [10,
//                        -15], properties 41, 43 and 42 with the death
//                        penalty, AGENT_UPDATE_EFFECTS [player, 16], property
//                        8 [player, 1], property 43 [player, 0],
//                        AGENT_PLAYER_DIE and 38 [player, 4]. 2 s later
//                        INSTANCE_COUNTDOWN [0x575, 5, 0, 10000]. At its end
//                        INSTANCE_COUNTDOWN_STOP, MISSION_STREAM_START,
//                        AGENT_UPDATE_DIRECTION, AGENT_UPDATE_POSITION at the
//                        resurrection point, AGENT_UPDATE_EFFECTS [player, 0],
//                        property 43, property 8 [player, 0], 52 [player,
//                        1.0], 54 [player, max energy], 55 [player, 1.0] and
//                        38 [player, 5]. The death penalty went 60 s after the
//                        death: 156 [player, 100], CHARACTER_FACTION_UPDATE
//                        [10, 15] then properties 41, 43 and 42.
//   Natural regeneration Property 44 [player, pips * 2 / max health] 5 s
//                        after the last hit or swing then one more pip every
//                        2 s. At full health property 32 [player, 0] ends it
//                        without a property 44 (03:23:35.742 and
//                        03:23:52.221, and 23:16:47.629 in the Warrior's
//                        trace). The next hit starts over from 0 pips.
//
// The max health and energy depend on the profession (GmProfessionStats). The
// mobs don't patrol or use skills.
//
// The allies of the player (team 'play' on 490: Kormir, Koss and the
// recruits) attack the closest mob in GM_COMBAT_ALLY_RANGE. They swing like
// the player and their kills count for the closest player (its XP, the drops
// and the story). The mobs aggro the closest player or ally and attack back
// whoever hits them. On 490 the Corsair Mages (5119) attacked the recruits
// and Kormir (03:23:22 and 03:23:37) and the allies joined the fights of the
// player. An ally has 80 + 20 health per level like a player without its
// profession's extra: the official hits on Kormir (level 20) were 2 / 480
// and on a recruit (level 2) 4 / 120. Allies never die here because the
// story needs them. They regenerate like the players and go back to where
// the story last sent them after a fight. Nobody aggroes what it can't walk
// to so a closed door stops a fight.

#define GM_COMBAT_MELEE_RANGE         120.f
// The mobs aggro the players closer than this. The mapper measured 250 to 991
// units on 490 when they were first in a combat message.
#define GM_COMBAT_AGGRO_RANGE         1000.f
// A mob further than this from where it spawned goes back.
#define GM_COMBAT_LEASH_RANGE         2500.f
// A shrine glows when a player comes closer than this. The official one on
// 490 lit up when the player was about 1100 to 1500 units from it.
#define GM_COMBAT_SHRINE_RANGE        1500.f
// An ally joins a fight closer than this.
#define GM_COMBAT_ALLY_RANGE          1000.f
// The lowest health of an ally (a fraction of its max).
#define GM_COMBAT_ALLY_MIN_HEALTH     0.05f
// How long a mob or an ally waits to look again when what was in its range
// was out of reach (each look runs the path finding).
#define GM_COMBAT_AGGRO_CHECK_MS      500
#define GM_COMBAT_BODY_MS             45000
// The hit comes 0.43 of the attack time after the swing (0.65 s of 1.5 s for
// the player and 0.55 s of 1.33 s for 5121 on 490).
#define GM_COMBAT_HIT_FRACTION        0.43f
#define GM_COMBAT_CHASE_MS            500
// Property 8 [player, 0] after the last swing.
#define GM_COMBAT_BUSY_MS             600
// The defaults for what the trace doesn't say. The player swung its scythe
// every 1.5 s and hit a mob of 70 health for 4 and the others for 5 and 6.
#define GM_COMBAT_PLAYER_ATTACK_MS    1500
#define GM_COMBAT_PLAYER_DAMAGE_MIN   4
#define GM_COMBAT_PLAYER_DAMAGE_MAX   6
#define GM_COMBAT_MOB_ATTACK_MS       1330
// A critical hit deals the max damage. The others deal less.
#define GM_COMBAT_CRIT_PERCENT        25
#define GM_COMBAT_COUNTDOWN_DELAY_MS  2000
#define GM_COMBAT_COUNTDOWN_MS        10000
static const uint16_t gm_combat_countdown_text[] = {0x0575};
#define GM_COMBAT_MORALE_STEP         15
#define GM_COMBAT_MORALE_MIN          40
#define GM_COMBAT_MORALE_RESTORE_MS   60000
#define GM_COMBAT_REGEN_DELAY_MS      5000
#define GM_COMBAT_REGEN_STEP_MS       2000
#define GM_COMBAT_REGEN_MAX_PIPS      7

#define GM_EFFECT_DEAD                0x10
#define GM_FACTION_EXPERIENCE         0
#define GM_FACTION_MORALE             10

// The teams of the mobs: 'mon1' and the others that start with 'mon'.
#define GM_TEAM_MON_MASK              0xFFFFFF00
#define GM_TEAM_MON                   0x6D6F6E00

bool GameSrv_IsHostile(const GmAgent *agent)
{
    return agent->agent_type == AgentType_Living && (agent->player_team_token & GM_TEAM_MON_MASK) == GM_TEAM_MON;
}

// What a player's profession adds at level 1 (properties 42, 41 and 43 of the
// official traces). A Warrior had 100 health, 20 energy and 2 pips of energy
// (0.033 of 20 per second), a Ranger 100, 25 and 3 pips (0.0396 of 25), a
// Monk 100, 30 and 4 pips (0.044 of 30) and a Dervish 125, 25 and 4 pips
// (0.0528 of 25). The death penalty took 15 health and 3 energy from the
// Warrior, the Monk and the Dervish so it's taken from 100 + 20 per level and
// 20 energy without the extra. The other professions weren't recorded and get
// the Dervish's.
typedef struct GmProfessionStats {
    uint32_t extra_health;
    uint32_t extra_energy;
    uint32_t energy_pips;
} GmProfessionStats;

static GmProfessionStats GmCombat_ProfessionStats(const GmPlayer *player)
{
    switch (player->character.primary_profession) {
    case Profession_Warrior:
        return (GmProfessionStats) {0, 0, 2};
    case Profession_Ranger:
        return (GmProfessionStats) {0, 5, 3};
    case Profession_Monk:
        return (GmProfessionStats) {0, 10, 4};
    default:
        return (GmProfessionStats) {25, 5, 4};
    }
}

uint32_t GameSrv_PlayerMaxHealth(const GmPlayer *player)
{
    uint32_t level = player->character.level != 0 ? player->character.level : 1;
    uint32_t base = 100 + 20 * (level - 1);
    int32_t penalty = player->morale < 100 ? 100 - player->morale : 0;
    return base + GmCombat_ProfessionStats(player).extra_health - (uint32_t)((int32_t)base * penalty / 100);
}

uint32_t GameSrv_PlayerMaxEnergy(const GmPlayer *player)
{
    int32_t penalty = player->morale < 100 ? 100 - player->morale : 0;
    return 20 + GmCombat_ProfessionStats(player).extra_energy - (uint32_t)(20 * penalty / 100);
}

float GameSrv_PlayerEnergyPerSec(const GmPlayer *player, uint32_t energy_max)
{
    float energy = (float)GmCombat_ProfessionStats(player).energy_pips * GM_COMBAT_ENERGY_PER_PIP;
    return energy / (float)(energy_max != 0 ? energy_max : 1);
}

void GameSrv_SetupMapAgentCombat(GameSrv *srv, const GmMapPopulation *population, GmAgent *agent)
{
    (void)srv;
    static const GmNpcCombat no_combat;
    if (agent->map_agent != NULL && agent->map_agent->is_ally && agent->agent_type == AgentType_Living) {
        uint32_t level = agent->level != 0 ? agent->level : 1;
        agent->health_max = 80 + 20 * level;
        agent->health = 1.f;
        agent->home = agent->position;
        return;
    }
    if (!GameSrv_IsHostile(agent) || agent->map_agent == NULL) {
        return;
    }
    uint32_t npc_id = agent->model_id & ~CHAR_CLASS_BASE_MASK;
    const GmNpcTemplate *npc = NULL;
    for (size_t idx = 0; idx < population->n_npcs; ++idx) {
        if (population->npcs[idx].npc_id == npc_id) {
            npc = &population->npcs[idx];
            break;
        }
    }
    agent->combat = npc != NULL && npc->has_combat ? &npc->combat : &no_combat;
    if (agent->level == 0 && npc != NULL) {
        agent->level = npc->level;
    }
    agent->health_max = agent->combat->health != 0 ? agent->combat->health : 100 + 20 * agent->level;
    agent->health = 1.f;
    agent->home = agent->position;
    agent->walk_modifier = 0.f < agent->map_agent->h0023 ? agent->map_agent->h0023 : 1.f;
}

static GmPlayer* GmCombat_PlayerOfAgent(GameSrv *srv, const GmAgent *agent)
{
    if (agent == NULL || (agent->model_id & CHAR_CLASS_BASE_MASK) != CHAR_CLASS_PLAYER_BASE) {
        return NULL;
    }
    for (size_t idx = 1; idx < srv->players.size; ++idx) {
        GmPlayer *player = &srv->players.buffer[idx];
        if (player->player_id == idx && player->agent_id == agent->agent_id) {
            return player;
        }
    }
    return NULL;
}

static bool GmCombat_IsAlly(const GmAgent *agent)
{
    return agent != NULL && agent->agent_type == AgentType_Living && agent->map_agent != NULL &&
        agent->map_agent->is_ally;
}

static float GmCombat_Distance(const GmAgent *a, const GmAgent *b);

// The player closest to `agent` that is in the game and alive.
static GmAgent* GmCombat_ClosestPlayerAgent(GameSrv *srv, const GmAgent *agent)
{
    GmAgent *closest = NULL;
    float best = INFINITY;
    for (size_t idx = 1; idx < srv->players.size; ++idx) {
        GmPlayer *player = &srv->players.buffer[idx];
        GmAgent *other;
        if (player->player_id != idx || !player->in_game ||
            (other = GameSrv_GetAgent(srv, player->agent_id)) == NULL)
        {
            continue;
        }
        float dist = GmCombat_Distance(agent, other);
        if (dist < best) {
            best = dist;
            closest = other;
        }
    }
    return closest;
}

static uint32_t GmCombat_Random(GameSrv *srv, uint32_t n)
{
    return n != 0 ? random_uint32(&srv->random) % n : 0;
}

static float GmCombat_Distance(const GmAgent *left, const GmAgent *right)
{
    return Vec2f_Dist2(left->position.v2, right->position.v2);
}

// The health regeneration (property 44): 2 health a second for each pip of
// natural regeneration and of the skills' effects.
static float GmCombat_RegenPerSec(const GmAgent *agent)
{
    uint32_t health_max = agent->health_max != 0 ? agent->health_max : 1;
    return (float)(2 * (agent->regen_pips + agent->skill_regen_pips)) / (float)health_max;
}

static void GmCombat_BroadcastIntProp(GameSrv *srv, uint32_t prop_id, uint32_t agent_id, uint32_t value)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_INT);
    GameSrv_UpdateAgentIntProperty *msg = &buffer->update_agent_int_property;
    msg->prop_id = prop_id;
    msg->agent_id = agent_id;
    msg->value = value;
    GameSrv_BroadcastAgentMessage(srv, agent_id, 0, buffer, sizeof(*msg));
}

static void GmCombat_BroadcastFloatProp(GameSrv *srv, uint32_t prop_id, uint32_t agent_id, float value)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_FLOAT);
    GameSrv_UpdateAgentFloatProperty *msg = &buffer->update_agent_float_property;
    msg->prop_id = prop_id;
    msg->agent_id = agent_id;
    msg->value = value;
    GameSrv_BroadcastAgentMessage(srv, agent_id, 0, buffer, sizeof(*msg));
}

static void GmCombat_BroadcastEffects(GameSrv *srv, GmAgent *agent, uint32_t effects)
{
    agent->effects = effects;
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_EFFECTS);
    GameSrv_AgentUpdateEffects *msg = &buffer->agent_update_effects;
    msg->agent_id = agent->agent_id;
    msg->effects = effects;
    GameSrv_BroadcastAgentMessage(srv, agent->agent_id, 0, buffer, sizeof(*msg));
}

static void GmCombat_Broadcast38(GameSrv *srv, uint32_t agent_id, uint8_t value)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 38);
    GameSrv_Unk38 *msg = &buffer->unk38;
    msg->agent_id = agent_id;
    msg->value = value;
    GameSrv_BroadcastAgentMessage(srv, agent_id, 0, buffer, sizeof(*msg));
}

static void GmCombat_SendFaction(GameSrv *srv, GameConnection *conn, uint32_t type, int32_t amount)
{
    if (conn == NULL) {
        return;
    }
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_CHARACTER_FACTION_UPDATE);
    GameSrv_CharacterFactionUpdate *msg = &buffer->character_faction_update;
    msg->type = type;
    msg->amount = (uint32_t)amount;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

static void GmCombat_BroadcastSpeed(GameSrv *srv, GmAgent *agent, float modifier)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_SPEED);
    GameSrv_UpdateAgentSpeed *msg = &buffer->update_agent_speed;
    msg->agent_id = agent->agent_id;
    msg->speed_modifier = modifier;
    msg->move_mode = AgentMoveMode_Moving;
    GameSrv_BroadcastAgentMessage(srv, agent->agent_id, 0, buffer, sizeof(*msg));
}

// Walks the agent to `dest`. At full speed it follows the map's paths like a
// MOVE_TO_COORD (the next waypoints go at full speed, see
// GameSrv_UpdateAgentMovement). Slower or without a path it walks straight.
static void GmCombat_MoveTo(GameSrv *srv, GmAgent *agent, GmPos dest, float modifier)
{
    array_clear(&agent->waypoints);
    agent->waypoint_idx = 0;
    if (modifier == 1.f) {
        PathFindTrapezoidAnyPlane(&srv->map_context.path, &agent->position);
        if (PathFinding(&srv->map_context.path, agent->position, dest, &agent->waypoints) && agent->waypoints.len != 0) {
            dest = agent->waypoints.ptr[agent->waypoint_idx++].pos;
        } else {
            array_clear(&agent->waypoints);
        }
    }
    float dx = dest.x - agent->position.x;
    float dy = dest.y - agent->position.y;
    float norm = sqrtf(dx * dx + dy * dy);
    if (norm < 1.f) {
        GameSrv_CancelAgentMovement(agent);
        return;
    }
    agent->destination = dest;
    agent->direction = (Vec2f) {dx / norm, dy / norm};
    agent->rotation = atan2f(dy, dx);
    agent->speed = agent->speed_base * modifier;
}

static uint32_t GmCombat_AttackMs(const GmAgent *agent)
{
    if (agent->combat != NULL && agent->combat->attack_ms != 0) {
        return agent->combat->attack_ms;
    }
    return agent->combat != NULL ? GM_COMBAT_MOB_ATTACK_MS : GM_COMBAT_PLAYER_ATTACK_MS;
}

static uint32_t GmCombat_RollDamage(GameSrv *srv, const GmAgent *agent, bool *critical)
{
    uint32_t low, high;
    if (agent->combat != NULL && agent->combat->damage_max != 0) {
        low = agent->combat->damage_min;
        high = agent->combat->damage_max;
    } else if (agent->combat != NULL) {
        low = 2 + agent->level;
        high = 4 + 2 * agent->level;
    } else {
        low = GM_COMBAT_PLAYER_DAMAGE_MIN;
        high = GM_COMBAT_PLAYER_DAMAGE_MAX;
    }
    if (high < low) {
        high = low;
    }
    *critical = GmCombat_Random(srv, 100) < GM_COMBAT_CRIT_PERCENT;
    if (*critical || high == low) {
        return high;
    }
    return low + GmCombat_Random(srv, high - low);
}

static void GmCombat_StartAttack(GmAgent *agent, GmAgent *target)
{
    agent->attack_target_id = target->agent_id;
    agent->hit_ms = 0;
    agent->chase_ms = 0;
}

static void GmCombat_GoHome(GameSrv *srv, GmAgent *mob)
{
    GameSrv_WorldTick(srv);
    mob->health = 1.f;
    if (mob->running) {
        mob->running = false;
        GmCombat_BroadcastSpeed(srv, mob, mob->walk_modifier);
    }
    if (Vec2f_Dist2(mob->position.v2, mob->home.v2) <= 10.f) {
        GameSrv_CancelAgentMovement(mob);
        return;
    }
    GmCombat_MoveTo(srv, mob, mob->home, mob->walk_modifier);
    GameSrv_BroadcastAgentMoveToPoint(srv, mob);
}

// The agent stops attacking. A mob goes back to where it spawned.
static void GmCombat_StopAttack(GameSrv *srv, GmAgent *agent)
{
    agent->attack_target_id = 0;
    agent->hit_ms = 0;
    agent->attack_skill_id = 0;
    if (agent->swing_skill_id != 0) {
        GameSrv_EndSwingSkill(srv, agent, false);
    }
    GmPlayer *player = GmCombat_PlayerOfAgent(srv, agent);
    if (player != NULL && player->pickup_end_ms == INT64_MAX) {
        player->pickup_end_ms = srv->current_frame_time + GM_COMBAT_BUSY_MS;
    }
    if (agent->combat != NULL && !agent->is_dead) {
        GmCombat_GoHome(srv, agent);
    } else if (GmCombat_IsAlly(agent) && 10.f < Vec2f_Dist2(agent->position.v2, agent->home.v2)) {
        GameSrv_WalkAgentTo(srv, agent, agent->home, true);
    }
}

void GameSrv_CancelPlayerAttack(GameSrv *srv, GmPlayer *player)
{
    GmAgent *agent = GameSrv_GetAgent(srv, player->agent_id);
    if (agent != NULL && agent->attack_target_id != 0) {
        GmCombat_StopAttack(srv, agent);
    }
}

static void GmCombat_Chase(GameSrv *srv, GmAgent *agent, GmAgent *target)
{
    GameSrv_WorldTick(srv);
    if (agent->combat != NULL && !agent->running) {
        agent->running = true;
        GmCombat_BroadcastSpeed(srv, agent, 1.f);
    }
    GmCombat_MoveTo(srv, agent, target->position, 1.f);
    agent->chase_ms = srv->current_frame_time + GM_COMBAT_CHASE_MS;

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_DESTINATION);
    GameSrv_AgentUpdateDestination *dest = &buffer->agent_update_destination;
    dest->agent_id = agent->agent_id;
    dest->pos = target->position.v2;
    dest->plane = target->position.plane;
    dest->h000E = agent->position.plane;
    dest->target = target->agent_id;
    GameSrv_BroadcastAgentMessage(srv, agent->agent_id, target->agent_id, buffer, sizeof(*dest));
}

static void GmCombat_Swing(GameSrv *srv, GmAgent *agent, GmAgent *target)
{
    uint32_t attack_ms = GmCombat_AttackMs(agent);
    GameSrvMsg *buffer;
    if (agent->sent_attack_ms != attack_ms) {
        agent->sent_attack_ms = attack_ms;
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 53);
        GameSrv_Unk53 *speed = &buffer->unk53;
        speed->agent_id = agent->agent_id;
        speed->attack_time = (float)attack_ms / 1000.f;
        speed->h0008 = 1.f;
        GameSrv_BroadcastAgentMessage(srv, agent->agent_id, 0, buffer, sizeof(*speed));
    }

    // An attack skill starts its swing with property 50 and the skill.
    if (agent->attack_skill_id != 0) {
        GameSrv_StartSwingSkill(srv, agent);
    }
    buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_INT_TARGET);
    GameSrv_UpdateAgentIntPropertyTarget *attack = &buffer->update_agent_int_property_target;
    attack->prop_id = agent->swing_skill_id != 0 ? AgentProperty_CastAttackSkill : AgentProperty_Attack;
    attack->agent_id = agent->agent_id;
    attack->target_id = target->agent_id;
    attack->value = agent->swing_skill_id;
    GameSrv_BroadcastAgentMessage(srv, agent->agent_id, target->agent_id, buffer, sizeof(*attack));

    GmPlayer *player = GmCombat_PlayerOfAgent(srv, agent);
    if (player != NULL) {
        if (player->pickup_end_ms == 0) {
            GmCombat_BroadcastIntProp(srv, AgentProperty_FreezePlayer, agent->agent_id, 1);
        }
        player->pickup_end_ms = INT64_MAX;
    }

    float dx = target->position.x - agent->position.x;
    float dy = target->position.y - agent->position.y;
    float norm = sqrtf(dx * dx + dy * dy);
    if (0.f < norm) {
        agent->direction = (Vec2f) {dx / norm, dy / norm};
        agent->rotation = atan2f(dy, dx);
    }
    agent->hit_ms = srv->current_frame_time + (int64_t)((float)attack_ms * GM_COMBAT_HIT_FRACTION);
    agent->next_swing_ms = srv->current_frame_time + attack_ms;
    agent->last_combat_ms = srv->current_frame_time;
}

static void GmCombat_Hit(GameSrv *srv, GmAgent *agent, GmAgent *target)
{
    agent->hit_ms = 0;
    bool skill_hit = agent->swing_skill_id != 0;
    GmCombat_BroadcastIntProp(srv, skill_hit ? AgentProperty_MeleeSkillAttack2 : AgentPropertyValue_1, agent->agent_id, 0);
    uint32_t health_max = target->health_max != 0 ? target->health_max : 1;
    if (agent->combat == NULL) {
        // The official servers send the max health of the mob before the
        // player's damage.
        GmCombat_BroadcastIntProp(srv, AgentProperty_Health, target->agent_id, health_max);
    }

    bool critical;
    uint32_t damage = GmCombat_RollDamage(srv, agent, &critical) + GameSrv_SwingSkillDamage(srv, agent);
    float fraction = (float)damage / (float)health_max;
    GameSrv_WorldTick(srv);
    target->health -= fraction;

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_FLOAT_TARGET);
    GameSrv_UpdateAgentFloatPropertyTarget *hit = &buffer->update_agent_float_property_target;
    hit->prop_id = critical ? AgentProperty_DamageModifier2 : AgentProperty_DamageModifier1;
    hit->target_id = target->agent_id;
    hit->source_id = agent->agent_id;
    hit->value = -fraction;
    GameSrv_BroadcastAgentMessage(srv, agent->agent_id, target->agent_id, buffer, sizeof(*hit));
    if (skill_hit) {
        GameSrv_EndSwingSkill(srv, agent, true);
    }

    agent->last_combat_ms = srv->current_frame_time;
    target->last_combat_ms = srv->current_frame_time;
    if (target->regen_pips != 0) {
        target->regen_pips = 0;
        target->health_per_sec = GmCombat_RegenPerSec(target);
        GmCombat_BroadcastFloatProp(srv, AgentProperty_HealthRegen, target->agent_id, target->health_per_sec);
    }
    // A mob without a target attacks back whoever hit it.
    if (target->combat != NULL && target->attack_target_id == 0 && !target->is_dead) {
        GmCombat_StartAttack(target, agent);
    }
    // An ally without a target fights back too.
    if (GmCombat_IsAlly(target) && target->attack_target_id == 0 && agent->combat != NULL) {
        GmCombat_StartAttack(target, agent);
    }
    if (GmCombat_IsAlly(target)) {
        // The story needs its allies so they don't die.
        target->health = fmaxf(target->health, GM_COMBAT_ALLY_MIN_HEALTH);
    } else if (target->health <= 0.f) {
        GameSrv_KillAgent(srv, target, agent);
    }
}

static void GmCombat_GiveXp(GameSrv *srv, GmPlayer *player, GameConnection *conn, uint32_t xp)
{
    GameSrv_GiveExperience(srv, conn, player, xp, false);
}

// The drops of a dead mob with or without ITEM_DROP_SOURCE. Each one drops as
// often as it did in the recorded deaths.
static void GmCombat_Drop(GameSrv *srv, GmAgent *mob, GmAgent *killer, bool with_source)
{
    const GmNpcCombat *combat = mob->combat;
    const GmMapPopulation *population = srv->map_static_config != NULL ? srv->map_static_config->population : NULL;
    if (combat == NULL || population == NULL) {
        return;
    }
    uint32_t deaths = combat->deaths != 0 ? combat->deaths : 1;
    for (uint32_t idx = 0; idx < combat->n_drops; ++idx) {
        const GmNpcDrop *drop = &combat->drops[idx];
        if (drop->source != with_source || drop->count <= GmCombat_Random(srv, deaths)) {
            continue;
        }
        uint32_t item_id = GameSrv_AllocateMapItem(srv, population, drop->item);
        if (item_id == 0) {
            continue;
        }
        GmPos pos = mob->position;
        pos.x += (float)GmCombat_Random(srv, 81) - 40.f;
        pos.y += (float)GmCombat_Random(srv, 81) - 40.f;
        uint32_t owner = drop->owner && killer != NULL ? killer->agent_id : 0;
        GameSrv_DropOnGround(srv, item_id, pos, owner, with_source ? mob->agent_id : 0);
    }
}

static void GmCombat_MobDies(GameSrv *srv, GmAgent *mob, GmAgent *killer)
{
    GmPlayer *player = GmCombat_PlayerOfAgent(srv, killer);
    GameConnection *conn = player != NULL ? GameSrv_GetConnection(srv, player->conn_token) : NULL;

    GmCombat_BroadcastEffects(srv, mob, GM_EFFECT_DEAD);
    GmCombat_Drop(srv, mob, killer, true);
    if (player != NULL && mob->combat != NULL) {
        GmCombat_GiveXp(srv, player, conn, mob->combat->xp);
    }
    GmCombat_Drop(srv, mob, killer, false);
    GameSrv_BroadcastAgentStopMoving(srv, mob->agent_id);
    GmCombat_Broadcast38(srv, mob->agent_id, killer != NULL ? (uint8_t)killer->agent_id : 0);

    if (player != NULL && conn != NULL) {
        GameSrv_RunStoryDeathEvent(srv, conn, player, GmStoryDeath_Death, mob);
    }
}

// 156, the morale change then the max energy, its regeneration and the max
// health with the new morale.
static void GmCombat_SendMorale(GameSrv *srv, GmPlayer *player, GmAgent *agent, int32_t change)
{
    GameConnection *conn = GameSrv_GetConnection(srv, player->conn_token);
    agent->health_max = GameSrv_PlayerMaxHealth(player) + GameSrv_SkillHealthBonus(agent);
    agent->energy_max = GameSrv_PlayerMaxEnergy(player);
    agent->energy_per_sec = GameSrv_PlayerEnergyPerSec(player, agent->energy_max);

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 156);
    GameSrv_Unk156 *morale = &buffer->unk156;
    morale->agent_id = agent->agent_id;
    morale->morale = (uint32_t)player->morale;
    GameSrv_BroadcastAgentMessage(srv, agent->agent_id, 0, buffer, sizeof(*morale));
    GmCombat_SendFaction(srv, conn, GM_FACTION_MORALE, change);
    GmCombat_BroadcastIntProp(srv, AgentProperty_Energy, agent->agent_id, agent->energy_max);
    GmCombat_BroadcastFloatProp(srv, AgentProperty_EnergyRegen, agent->agent_id, agent->energy_per_sec);
    GmCombat_BroadcastIntProp(srv, AgentProperty_Health, agent->agent_id, agent->health_max);
}

static void GmCombat_PlayerDies(GameSrv *srv, GmPlayer *player, GmAgent *agent)
{
    int32_t morale = player->morale - GM_COMBAT_MORALE_STEP;
    if (morale < GM_COMBAT_MORALE_MIN) {
        morale = GM_COMBAT_MORALE_MIN;
    }
    int32_t change = morale - player->morale;
    player->morale = morale;
    GmCombat_SendMorale(srv, player, agent, change);

    GmCombat_BroadcastEffects(srv, agent, GM_EFFECT_DEAD);
    GmCombat_BroadcastIntProp(srv, AgentProperty_FreezePlayer, agent->agent_id, 1);
    GmCombat_BroadcastFloatProp(srv, AgentProperty_EnergyRegen, agent->agent_id, 0.f);

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PLAYER_DIE);
    GameSrv_AgentPlayerDie *die = &buffer->agent_player_die;
    die->agent_id = agent->agent_id;
    GameSrv_BroadcastAgentMessage(srv, agent->agent_id, 0, buffer, sizeof(*die));
    GmCombat_Broadcast38(srv, agent->agent_id, 4);

    int64_t now = srv->current_frame_time;
    player->pickup_end_ms = 0;
    player->interact_agent_id = 0;
    GameSrv_CloseDialog(player);
    player->countdown_ms = now + GM_COMBAT_COUNTDOWN_DELAY_MS;
    player->resurrect_ms = player->countdown_ms + GM_COMBAT_COUNTDOWN_MS;
    if (player->morale < 100) {
        player->morale_restore_ms = now + GM_COMBAT_MORALE_RESTORE_MS;
    }
}

void GameSrv_KillAgent(GameSrv *srv, GmAgent *agent, GmAgent *killer)
{
    if (agent->is_dead) {
        return;
    }
    // The kill of an ally counts for the player it helps.
    if (GmCombat_IsAlly(killer)) {
        GmAgent *player_agent = GmCombat_ClosestPlayerAgent(srv, killer);
        killer = player_agent != NULL ? player_agent : killer;
    }
    GameSrv_WorldTick(srv);
    agent->is_dead = true;
    agent->death_ms = srv->current_frame_time;
    agent->killer_id = killer != NULL ? killer->agent_id : 0;
    agent->health = 0.f;
    agent->health_per_sec = 0.f;
    agent->attack_target_id = 0;
    agent->hit_ms = 0;
    agent->regen_pips = 0;
    GameSrv_CancelAgentMovement(agent);
    array_clear(&agent->waypoints);
    agent->waypoint_idx = 0;
    GameSrv_EndAgentSkills(srv, agent);

    GmPlayer *player = GmCombat_PlayerOfAgent(srv, agent);
    if (player != NULL) {
        GmCombat_PlayerDies(srv, player, agent);
    } else {
        GmCombat_MobDies(srv, agent, killer);
    }

    // Everyone that attacked it stops.
    for (size_t idx = 1; idx < srv->agents.size; ++idx) {
        GmAgent *other = &srv->agents.buffer[idx];
        if (other->agent_id == idx && other->attack_target_id == agent->agent_id) {
            GmCombat_StopAttack(srv, other);
        }
    }
}

static bool GmCombat_IsShrineActive(GameSrv *srv, uint16_t object_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(srv->active_shrines); ++idx) {
        if (srv->active_shrines[idx] == object_id) {
            return true;
        }
    }
    return false;
}

// A shrine lights up (MANIPULATE_MAP_OBJECT [id, 1, 0] like at 03:20:21.241)
// the first time a living player comes near it.
static void GmCombat_UpdateShrines(GameSrv *srv)
{
    const GmMapConfig *config = srv->map_static_config;
    if (config == NULL) {
        return;
    }
    for (uint32_t point = 0; point < config->n_resurrection_points; ++point) {
        const GmSpawnPoint *shrine = &config->resurrection_points[point];
        if (shrine->map_object == 0 || GmCombat_IsShrineActive(srv, shrine->map_object)) {
            continue;
        }
        for (size_t idx = 1; idx < srv->players.size; ++idx) {
            GmPlayer *player = &srv->players.buffer[idx];
            GmAgent *agent;
            if (player->player_id != idx || !player->in_game ||
                (agent = GameSrv_GetAgent(srv, player->agent_id)) == NULL || agent->is_dead ||
                GM_COMBAT_SHRINE_RANGE < Vec2f_Dist2(agent->position.v2, shrine->pos.v2))
            {
                continue;
            }
            stbds_arrput(srv->active_shrines, shrine->map_object);
            GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 270);
            GameSrv_ManipulateMapObject *msg = &buffer->manipulate_map_object;
            msg->object_id = shrine->map_object;
            msg->value1 = 1;
            msg->value2 = 0;
            GameSrv_BroadcastMessage(srv, buffer, sizeof(*msg));
            break;
        }
    }
}

// The resurrection point closest to where the player died, the spawn point
// without one. A point whose shrine is lit comes before the others.
static GmSpawnPoint GmCombat_ResurrectionPoint(GameSrv *srv, const GmAgent *agent)
{
    const GmMapConfig *config = srv->map_static_config;
    GmSpawnPoint result = {0};
    result.pos = agent->position;
    if (config == NULL) {
        return result;
    }
    const GmSpawnPoint *points = config->n_resurrection_points != 0 ? config->resurrection_points : config->spawnpoints;
    uint32_t count = config->n_resurrection_points != 0 ? config->n_resurrection_points : config->n_spawnpoints;
    float best = INFINITY;
    for (uint32_t idx = 0; idx < count; ++idx) {
        float dist = Vec2f_Dist2(points[idx].pos.v2, agent->position.v2);
        if (points[idx].map_object != 0 && !GmCombat_IsShrineActive(srv, points[idx].map_object)) {
            dist += 1e9f;
        }
        if (dist < best) {
            best = dist;
            result = points[idx];
        }
    }
    return result;
}

static void GmCombat_SendCountdown(GameSrv *srv, GmPlayer *player)
{
    GameConnection *conn = GameSrv_GetConnection(srv, player->conn_token);
    if (conn == NULL) {
        return;
    }
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_INSTANCE_COUNTDOWN);
    GameSrv_InstanceCountdown *msg = &buffer->instance_countdown;
    msg->n_text = ARRAY_SIZE(gm_combat_countdown_text);
    memcpy(msg->text, gm_combat_countdown_text, sizeof(gm_combat_countdown_text));
    msg->h1 = 5;
    msg->h2 = 0;
    msg->duration_ms = GM_COMBAT_COUNTDOWN_MS;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

static void GmCombat_Resurrect(GameSrv *srv, GmPlayer *player, GmAgent *agent)
{
    GameConnection *conn = GameSrv_GetConnection(srv, player->conn_token);
    if (conn != NULL) {
        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_INSTANCE_COUNTDOWN_STOP);
        GameConnection_SendMessage(conn, buffer, sizeof(buffer->instance_countdown_stop));
        if (srv->map_manifest != NULL && srv->map_manifest->has_story && srv->map_manifest->story.n_objectives != 0) {
            buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MISSION_STREAM_START);
            GameConnection_SendMessage(conn, buffer, sizeof(buffer->mission_stream_start));
        }
    }

    GameSrv_WorldTick(srv);
    GmSpawnPoint point = GmCombat_ResurrectionPoint(srv, agent);
    GameSrv_CancelAgentMovement(agent);
    agent->position = point.pos;
    agent->direction = GameSrv_DirectionFromHeading(point.heading);
    agent->rotation = atan2f(agent->direction.y, agent->direction.x);
    GameSrv_BroadcastAgentDirection(srv, agent, agent->direction);
    GameSrv_BroadcastAgentPosition(srv, agent);

    agent->is_dead = false;
    agent->health = 1.f;
    agent->energy = 1.f;
    agent->last_combat_ms = 0;
    agent->regen_pips = 0;
    agent->health_per_sec = 0.f;
    GmCombat_BroadcastEffects(srv, agent, 0);
    GmCombat_BroadcastFloatProp(srv, AgentProperty_EnergyRegen, agent->agent_id, agent->energy_per_sec);
    GmCombat_BroadcastIntProp(srv, AgentProperty_FreezePlayer, agent->agent_id, 0);
    GmCombat_BroadcastFloatProp(srv, AgentProperty_EnergyModifier2, agent->agent_id, 1.f);
    GmCombat_BroadcastIntProp(srv, AgentProperty_EnergyVisual, agent->agent_id, agent->energy_max);
    GmCombat_BroadcastFloatProp(srv, AgentProperty_HealthModifier2, agent->agent_id, 1.f);
    GmCombat_Broadcast38(srv, agent->agent_id, 5);
    player->countdown_ms = 0;
    player->resurrect_ms = 0;
}

// Natural regeneration of a player or an ally.
static void GmCombat_UpdateRegen(GameSrv *srv, GmAgent *agent)
{
    int64_t now = srv->current_frame_time;
    // Natural regeneration ends at full health with property 32 and no
    // property 44.
    if (agent->regen_pips != 0 && 1.f <= agent->health) {
        GameSrv_WorldTick(srv);
        agent->regen_pips = 0;
        agent->health_per_sec = GmCombat_RegenPerSec(agent);
        GmCombat_BroadcastIntProp(srv, AgentProperty_Value32, agent->agent_id, 0);
    }
    // Natural regeneration: a pip GM_COMBAT_REGEN_DELAY_MS after the last
    // hit then one more every GM_COMBAT_REGEN_STEP_MS.
    if (!agent->is_dead && agent->last_combat_ms != 0 && agent->health < 1.f &&
        agent->regen_pips < GM_COMBAT_REGEN_MAX_PIPS &&
        agent->last_combat_ms + GM_COMBAT_REGEN_DELAY_MS + (int64_t)agent->regen_pips * GM_COMBAT_REGEN_STEP_MS <= now)
    {
        GameSrv_WorldTick(srv);
        ++agent->regen_pips;
        agent->health_per_sec = GmCombat_RegenPerSec(agent);
        GmCombat_BroadcastFloatProp(srv, AgentProperty_HealthRegen, agent->agent_id, agent->health_per_sec);
    }
}

static void GmCombat_UpdatePlayer(GameSrv *srv, GmPlayer *player, GmAgent *agent)
{
    int64_t now = srv->current_frame_time;
    if (player->countdown_ms != 0 && player->countdown_ms <= now) {
        player->countdown_ms = 0;
        GmCombat_SendCountdown(srv, player);
    }
    if (player->resurrect_ms != 0 && player->resurrect_ms <= now && agent->is_dead) {
        GmCombat_Resurrect(srv, player, agent);
    }
    if (player->morale_restore_ms != 0 && player->morale_restore_ms <= now) {
        player->morale_restore_ms = 0;
        if (player->morale < 100) {
            int32_t morale = player->morale + GM_COMBAT_MORALE_STEP;
            if (100 < morale) {
                morale = 100;
            }
            int32_t change = morale - player->morale;
            player->morale = morale;
            GmCombat_SendMorale(srv, player, agent, change);
            if (player->morale < 100) {
                player->morale_restore_ms = now + GM_COMBAT_MORALE_RESTORE_MS;
            }
        }
    }

    GmCombat_UpdateRegen(srv, agent);
}

// Whether `agent` can walk to `target`: the path finding gets to it rather
// than to the closest point it can reach (a closed door or a cliff between
// them).
static bool GmCombat_CanReach(GameSrv *srv, GmAgent *agent, const GmAgent *target)
{
    GmPathContext *path = &srv->map_context.path;
    if (path->static_data.planes.len == 0) {
        return true;
    }
    WaypointArray waypoints = {0};
    GmPos from = agent->position;
    bool reached = PathFinding(path, from, target->position, &waypoints) && waypoints.len != 0 &&
        Vec2f_Dist2(waypoints.ptr[waypoints.len - 1].pos.v2, target->position.v2) <= GM_COMBAT_MELEE_RANGE;
    array_free(&waypoints);
    return reached;
}

// Whether `foe` can be attacked by a mob: a player in the game outside a
// cinematic or an ally, alive.
static bool GmCombat_IsMobFoe(GameSrv *srv, const GmAgent *foe)
{
    if (foe->is_dead || foe->agent_type != AgentType_Living) {
        return false;
    }
    if (GmCombat_IsAlly(foe)) {
        return true;
    }
    GmPlayer *player = GmCombat_PlayerOfAgent(srv, foe);
    return player != NULL && player->in_game && player->cinematic == NULL;
}

// The closest agent in `range` that `agent` can fight and walk to. A mob
// fights the players and the allies and an ally the mobs.
static GmAgent* GmCombat_FindFoe(GameSrv *srv, GmAgent *agent, float range)
{
    int64_t now = srv->current_frame_time;
    if (now < agent->next_aggro_ms) {
        return NULL;
    }

    bool is_mob = agent->combat != NULL;
    GmAgent *candidates[16];
    float dists[16];
    size_t n_candidates = 0;
    for (size_t idx = 1; idx < srv->agents.size; ++idx) {
        GmAgent *other = &srv->agents.buffer[idx];
        if (other->agent_id != idx || other == agent) {
            continue;
        }
        bool foe = is_mob ? GmCombat_IsMobFoe(srv, other) :
            other->combat != NULL && !other->is_dead && GameSrv_IsHostile(other);
        float dist;
        if (!foe || range < (dist = GmCombat_Distance(agent, other))) {
            continue;
        }
        // Keeps the closest ones sorted.
        size_t pos = n_candidates < ARRAY_SIZE(candidates) ? n_candidates++ : ARRAY_SIZE(candidates);
        if (pos == ARRAY_SIZE(candidates)) {
            if (dists[pos - 1] <= dist) {
                continue;
            }
            --pos;
        }
        while (0 < pos && dist < dists[pos - 1]) {
            candidates[pos] = candidates[pos - 1];
            dists[pos] = dists[pos - 1];
            --pos;
        }
        candidates[pos] = other;
        dists[pos] = dist;
    }
    for (size_t idx = 0; idx < n_candidates; ++idx) {
        if (GmCombat_CanReach(srv, agent, candidates[idx])) {
            return candidates[idx];
        }
    }
    // The path finding runs again a bit later for what's in range but out
    // of reach.
    if (n_candidates != 0) {
        agent->next_aggro_ms = now + GM_COMBAT_AGGRO_CHECK_MS;
    }
    return NULL;
}

// A mob without a target aggroes the closest player or ally in range. One
// whose target died or that went too far goes back.
static void GmCombat_UpdateMob(GameSrv *srv, GmAgent *mob)
{
    if (mob->attack_target_id != 0) {
        GmAgent *target = GameSrv_GetAgent(srv, mob->attack_target_id);
        if (target == NULL || target->is_dead || GM_COMBAT_LEASH_RANGE < Vec2f_Dist2(mob->position.v2, mob->home.v2)) {
            GmCombat_StopAttack(srv, mob);
        }
        return;
    }

    GmAgent *foe = GmCombat_FindFoe(srv, mob, GM_COMBAT_AGGRO_RANGE);
    if (foe != NULL) {
        GmCombat_StartAttack(mob, foe);
    }
}

// An ally without a target attacks the closest mob in range.
static void GmCombat_UpdateAlly(GameSrv *srv, GmAgent *ally)
{
    if (ally->attack_target_id != 0) {
        return;
    }
    GmAgent *foe = GmCombat_FindFoe(srv, ally, GM_COMBAT_ALLY_RANGE);
    if (foe != NULL) {
        GmCombat_StartAttack(ally, foe);
    }
}

static void GmCombat_UpdateAttack(GameSrv *srv, GmAgent *agent)
{
    GmAgent *target = GameSrv_GetAgent(srv, agent->attack_target_id);
    if (target == NULL || target->is_dead || agent->is_dead) {
        GmCombat_StopAttack(srv, agent);
        return;
    }
    int64_t now = srv->current_frame_time;
    if (agent->hit_ms != 0 && agent->hit_ms <= now) {
        GmCombat_Hit(srv, agent, target);
        if (agent->attack_target_id == 0) {
            return;
        }
    }
    // A cast holds the attack until its aftercast ends.
    if (agent->cast_skill_id != 0) {
        return;
    }

    // The agents only move at a world tick so the distance walked since is
    // taken off like GameSrv_UpdateInteractions.
    float walked = agent->speed * (float)(now - srv->last_world_tick) / 1000.f;
    float dist = GmCombat_Distance(agent, target) - walked;
    if (GM_COMBAT_MELEE_RANGE < dist) {
        if (agent->chase_ms <= now) {
            GmCombat_Chase(srv, agent, target);
        }
        return;
    }
    if (agent->speed != 0.f) {
        GameSrv_WorldTick(srv);
        GameSrv_CancelAgentMovement(agent);
        if (agent->combat != NULL) {
            GameSrv_BroadcastAgentStopMoving(srv, agent->agent_id);
        }
    }
    if (agent->hit_ms == 0 && agent->next_swing_ms <= now) {
        GmCombat_Swing(srv, agent, target);
    }
}

// Removes the body of a mob from every client then from the map. The
// official servers sent the story's messages (door 3 on 490) right after.
static void GmCombat_RemoveBody(GameSrv *srv, GmAgent *mob)
{
    GmAgent body = *mob;
    GmAgent *killer = GameSrv_GetAgent(srv, mob->killer_id);
    GmPlayer *player = GmCombat_PlayerOfAgent(srv, killer);
    GameConnection *conn = player != NULL ? GameSrv_GetConnection(srv, player->conn_token) : NULL;

    GameSrv_RemoveAgentById(srv, body.agent_id);

    if (player != NULL && conn != NULL) {
        GameSrv_RunStoryDeathEvent(srv, conn, player, GmStoryDeath_Removed, &body);
    }
}

void GameSrv_UpdateCombat(GameSrv *srv)
{
    int64_t now = srv->current_frame_time;
    GmCombat_UpdateShrines(srv);
    for (size_t idx = 1; idx < srv->players.size; ++idx) {
        GmPlayer *player = &srv->players.buffer[idx];
        GmAgent *agent;
        if (player->player_id == idx && player->in_game && (agent = GameSrv_GetAgent(srv, player->agent_id)) != NULL) {
            GmCombat_UpdatePlayer(srv, player, agent);
        }
    }

    for (size_t idx = 1; idx < srv->agents.size; ++idx) {
        GmAgent *agent = &srv->agents.buffer[idx];
        if (agent->agent_id != idx || agent->agent_type != AgentType_Living) {
            continue;
        }
        if (agent->is_dead) {
            if (agent->combat != NULL && agent->death_ms + GM_COMBAT_BODY_MS <= now) {
                GmCombat_RemoveBody(srv, agent);
            }
            continue;
        }
        if (agent->combat != NULL) {
            GmCombat_UpdateMob(srv, agent);
        } else if (GmCombat_IsAlly(agent)) {
            GmCombat_UpdateRegen(srv, agent);
            GmCombat_UpdateAlly(srv, agent);
        }
        if (agent->attack_target_id != 0) {
            GmCombat_UpdateAttack(srv, agent);
        }
    }
}

int GameSrv_HandleAttackAgent(GameSrv *srv, uint32_t player_id, GameSrv_AttackAgent *msg)
{
    GmPlayer *player;
    GameConnection *conn;
    GmAgent *player_agent;
    if (!GameSrv_StoryPlayer(srv, player_id, &player, &conn, &player_agent) || player_agent->is_dead) {
        return ERR_OK;
    }
    GmAgent *target;
    if ((target = GameSrv_GetAgent(srv, msg->agent_id)) == NULL || !GameSrv_FlagIsSet(player->visible_agents, msg->agent_id)) {
        log_warn("Player %" PRIu32 " attacks agent %" PRIu32 " it doesn't see", player_id, msg->agent_id);
        return ERR_OK;
    }
    if (target->combat == NULL || target->is_dead) {
        log_info("Player %" PRIu32 " attacks agent %" PRIu32 " which isn't a living mob", player_id, msg->agent_id);
        return ERR_OK;
    }
    GameSrv_CloseDialog(player);
    player->interact_agent_id = 0;
    GmCombat_StartAttack(player_agent, target);
    return ERR_OK;
}
