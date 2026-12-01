#pragma once

// The skills of the client and their use by the players (see GmSkills.h).
//
// The stats of the skills come from the skill table of Gw.exe (0xA4 bytes a
// skill with the layout of GWCA's GW::Skill). The official servers sent this
// for Vital Boon (1506, 5 energy, 1 s activation, 0.75 s aftercast, 8 s
// recharge, 20 s and +40 max health at rank 0) on 490 at 03:22:32 and
// 03:23:14:
//
//   USE_SKILL [1506, 0, 0, 0]
//   +0 ms     SKILL_ACTIVATE [player, skill, 0], property 62 [player, -energy
//             cost / max energy] (a float), property 60 [player, skill],
//             property 8 [player, 1] and AGENT_STOP_MOVING when the player
//             walked.
//   +1000 ms  The activation ends: SKILL_RECHARGE [player, skill, 0, recharge
//             in s], property 58 [player, 0], property 21 [player, the
//             skill's caster body animation], the effect (below), property
//             8 [player, 0] then [player, 1].
//   +1750 ms  The aftercast ends: SKILL_CANCEL [player, skill, 0] and property
//             8 [player, 0]. A MOVE_TO_COORD sent during the cast was done
//             only now.
//   +9000 ms  SKILL_RECHARGED [player, skill, 0]
//   The effect: EFFECT_APPLIED [player, skill, attribute rank, effect id,
//             duration in s] then for an enchantment properties 6 [player,
//             13] and [player, 36] and AGENT_UPDATE_EFFECTS [player, 0x80].
//             Vital Boon then sends property 42 with the new max health.
//   It ends:  property 42 [player, max health], EFFECT_REMOVED [player, effect
//             id], properties 7 [player, 13] and [player, 36],
//             AGENT_UPDATE_EFFECTS [player, 0] and property 42 with the max
//             health without it.
//
// The names of 226 to 230 in opcodes.h don't fit what they do: 227
// (SKILL_CANCEL) ends the aftercast and 226 (SKILL_INTERUPTED) refuses a
// skill. USE_ATTACK_SKILL [1490, 0, player, 0] (Pious Assault on the player
// itself) got "Invalid attack target." in the chat (CHAT_MESSAGE_SERVER
// [player, 7]) then SKILL_INTERUPTED [player, 1490, 0] at 03:22:38.
//
// The attack skills of the allies on 490 (Power Attack of agent 11 at
// 23:16:15 in the Warrior's trace) start their swing with
// AGENT_PROPERTY_UPDATE_INT_TARGET [50, agent, target, skill] in place of
// [4, agent, target, 0] and the hit sends property 46 [agent, 0] in place of
// property 1. A player's attack skill does the same between SKILL_ACTIVATE
// and property 62 at the swing and SKILL_RECHARGE and SKILL_CANCEL at the hit.
// No player used one in a recording so those four are guesses.
//
// The heals are AGENT_PROPERTY_UPDATE_FLOAT_TARGET [55, target, source, health
// / max health] like Kormir's Ballad of Restoration on himself.
//
// The ranks are the player's attributes (see GmLevel.c). Not done: the skills
// of the NPCs, adrenaline, Resurrection Signet (no player can be its target) and
// what the skills do but their damage, heal, max health and regeneration.

#define GM_SKILL_RECORD_SIZE      0xA4
#define GM_SKILL_NO_ANIMATION     2077
#define GM_EFFECT_ENCHANTED       0x80
// The skill bar's 8 slots.
#define GM_SKILL_SLOTS            8

// The auras of an enchantment (properties 6 and 7). Vital Boon had 13 and 36
// and "Incoming!" (a shout) none.
static const uint32_t gm_enchantment_auras[] = {13, 36};
// "Invalid attack target."
static const uint16_t gm_text_invalid_attack_target[] = {0x088E};

static GmSkill *gm_skills;
static size_t   gm_skills_len;

void GmSkills_Add(const GmSkill *skill)
{
    if (gm_skills_len <= skill->skill_id) {
        size_t len = (size_t)skill->skill_id + 1;
        GmSkill *skills = realloc(gm_skills, len * sizeof(*skills));
        if (skills == NULL) {
            return;
        }
        memset(skills + gm_skills_len, 0, (len - gm_skills_len) * sizeof(*skills));
        gm_skills = skills;
        gm_skills_len = len;
    }
    gm_skills[skill->skill_id] = *skill;
}

const GmSkill* GmSkills_Get(uint32_t skill_id)
{
    if (skill_id == 0 || gm_skills_len <= skill_id || gm_skills[skill_id].skill_id != skill_id) {
        return NULL;
    }
    return &gm_skills[skill_id];
}

uint32_t GmSkills_AtRank(uint32_t at0, uint32_t at15, uint32_t rank)
{
    int64_t value = (int64_t)at0 + ((int64_t)at15 - (int64_t)at0) * (int64_t)rank / 15;
    return value < 0 ? 0 : (uint32_t)value;
}

static uint32_t GmSkills_Dword(const uint8_t *data, size_t offset)
{
    return (uint32_t)data[offset] | ((uint32_t)data[offset + 1] << 8) |
        ((uint32_t)data[offset + 2] << 16) | ((uint32_t)data[offset + 3] << 24);
}

static float GmSkills_Float(const uint8_t *data, size_t offset)
{
    uint32_t bits = GmSkills_Dword(data, offset);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

// The table is the longest run of records whose first dword is their index
// from 0 on. Gw.exe of 2026 has 3499 skills.
static bool GmSkills_FindTable(const uint8_t *data, size_t len, size_t *offset, size_t *count)
{
    const size_t stride = GM_SKILL_RECORD_SIZE;
    *count = 0;
    for (size_t pos = 0; pos + 64 * stride <= len; pos += 4) {
        if (GmSkills_Dword(data, pos) != 0 || GmSkills_Dword(data, pos + stride) != 1) {
            continue;
        }
        size_t n = 0;
        while (pos + (n + 1) * stride <= len && GmSkills_Dword(data, pos + n * stride) == n) {
            ++n;
        }
        if (*count < n) {
            *count = n;
            *offset = pos;
        }
    }
    return 1000 <= *count;
}

static void GmSkills_ParseRecord(const uint8_t *rec, GmSkill *skill)
{
    memset(skill, 0, sizeof(*skill));
    skill->skill_id = (uint16_t)GmSkills_Dword(rec, 0x00);
    skill->type = (uint8_t)GmSkills_Dword(rec, 0x0C);
    skill->profession = rec[0x28];
    skill->attribute = rec[0x29];
    skill->target = rec[0x31];
    // GWCA: 11 stands for 15 energy and 12 for 25.
    uint8_t energy = rec[0x35];
    skill->energy_cost = energy == 11 ? 15 : energy == 12 ? 25 : energy;
    skill->adrenaline = GmSkills_Dword(rec, 0x38);
    skill->activation = GmSkills_Float(rec, 0x3C);
    skill->aftercast = GmSkills_Float(rec, 0x40);
    skill->duration0 = GmSkills_Dword(rec, 0x44);
    skill->duration15 = GmSkills_Dword(rec, 0x48);
    skill->recharge = GmSkills_Dword(rec, 0x4C);
    skill->scale0 = GmSkills_Dword(rec, 0x5C);
    skill->scale15 = GmSkills_Dword(rec, 0x60);
    skill->bonus0 = GmSkills_Dword(rec, 0x64);
    skill->bonus15 = GmSkills_Dword(rec, 0x68);
    uint32_t animation = GmSkills_Dword(rec, 0x78);
    skill->caster_body_animation = animation != GM_SKILL_NO_ANIMATION ? animation : 0;
    skill->name_id = GmSkills_Dword(rec, 0x98);
}

bool GmSkills_LoadFromExe(const char *game_dir)
{
    char path[1100];
    stbsp_snprintf(path, sizeof(path), "%s/Gw.exe", game_dir);
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        log_warn("Can't open '%s': the players can't use skills", path);
        return false;
    }
    array_uint8_t exe = {0};
    uint8_t chunk[65536];
    size_t got;
    while ((got = fread(chunk, 1, sizeof(chunk), fp)) != 0) {
        uint8_t *dst = array_push(&exe, got);
        if (dst == NULL) {
            break;
        }
        memcpy(dst, chunk, got);
    }
    fclose(fp);

    size_t offset = 0, count = 0;
    bool found = GmSkills_FindTable(exe.ptr, exe.len, &offset, &count);
    if (found) {
        for (size_t idx = count; 1 <= idx; --idx) {
            GmSkill skill;
            GmSkills_ParseRecord(exe.ptr + offset + (idx - 1) * GM_SKILL_RECORD_SIZE, &skill);
            if (skill.skill_id != 0) {
                GmSkills_Add(&skill);
            }
        }
        log_info("Read %zu skills from '%s'", count, path);
    } else {
        log_warn("No skill table in '%s': the players can't use skills", path);
    }
    array_free(&exe);
    return found;
}

// The rank of the player's attribute (0 for a skill without an attribute).
static uint32_t GmSkills_AttributeRank(const GmPlayer *player, uint32_t attribute)
{
    return attribute < ARRAY_SIZE(player->attributes) ? player->attributes[attribute] : 0;
}

static int GmSkills_SlotOf(const GmPlayer *player, uint32_t skill_id)
{
    const DbCharacter *ch = &player->character;
    const uint32_t bar[GM_SKILL_SLOTS] = {
        ch->skill1, ch->skill2, ch->skill3, ch->skill4, ch->skill5, ch->skill6, ch->skill7, ch->skill8,
    };
    for (int slot = 0; slot < GM_SKILL_SLOTS; ++slot) {
        if (bar[slot] == skill_id) {
            return slot;
        }
    }
    return -1;
}

static void GmSkills_SendEvent(GameSrv *srv, GameConnection *conn, uint16_t header, uint32_t agent_id, uint32_t skill_id)
{
    if (conn == NULL) {
        return;
    }
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, header);
    GameSrv_SkillEvent *msg = &buffer->skill_event;
    msg->agent_id = agent_id;
    msg->skill_id = (uint16_t)skill_id;
    msg->h0008 = 0;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

static void GmSkills_SendRecharge(GameSrv *srv, GameConnection *conn, uint32_t agent_id, const GmSkill *skill)
{
    if (conn == NULL) {
        return;
    }
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_SKILL_RECHARGE);
    GameSrv_SkillRecharge *msg = &buffer->skill_recharge;
    msg->agent_id = agent_id;
    msg->skill_id = skill->skill_id;
    msg->h0008 = 0;
    msg->recharge = skill->recharge;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

static GameConnection* GmSkills_ConnOf(GameSrv *srv, const GmPlayer *player)
{
    return player != NULL ? GameSrv_GetConnection(srv, player->conn_token) : NULL;
}

// The chat line then SKILL_INTERUPTED. `text` may be NULL for none.
static void GmSkills_Refuse(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t skill_id,
    const uint16_t *text, size_t text_len)
{
    if (text != NULL) {
        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_CHAT_MESSAGE_CORE);
        GameSrv_ChatMessageCore *core = &buffer->chat_message_core;
        core->msg_len = (uint32_t)GmLoot_Put(core->msg_buf, 0, ARRAY_SIZE(core->msg_buf), text, text_len);
        GameConnection_SendMessage(conn, buffer, sizeof(*core));
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_CHAT_MESSAGE_SERVER);
        GameSrv_ChatMessageServer *server = &buffer->chat_message_server;
        server->some_id = player->player_id;
        server->channel = Channel_Warning;
        GameConnection_SendMessage(conn, buffer, sizeof(*server));
    }
    GmSkills_SendEvent(srv, conn, GAME_SMSG_SKILL_INTERUPTED, player->agent_id, skill_id);
}

uint32_t GameSrv_SkillHealthBonus(const GmAgent *agent)
{
    uint32_t bonus = 0;
    for (uint32_t idx = 0; idx < agent->n_skill_effects; ++idx) {
        bonus += agent->skill_effects[idx].health_bonus;
    }
    return bonus;
}

// The max health changes: the health keeps its value in points.
static void GmSkills_SetMaxHealth(GmAgent *agent, uint32_t health_max)
{
    uint32_t before = agent->health_max != 0 ? agent->health_max : 1;
    float points = agent->health * (float)before;
    agent->health_max = health_max;
    agent->health = health_max != 0 ? points / (float)health_max : 0.f;
    if (1.f < agent->health) {
        agent->health = 1.f;
    }
}

static void GmSkills_BroadcastRegen(GameSrv *srv, GmAgent *agent)
{
    agent->health_per_sec = GmCombat_RegenPerSec(agent);
    GmCombat_BroadcastFloatProp(srv, AgentProperty_HealthRegen, agent->agent_id, agent->health_per_sec);
}

static void GmSkills_Heal(GameSrv *srv, GmAgent *target, const GmAgent *source, uint32_t amount)
{
    uint32_t health_max = target->health_max != 0 ? target->health_max : 1;
    float fraction = (float)amount / (float)health_max;
    target->health += fraction;
    if (1.f < target->health) {
        target->health = 1.f;
    }
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_FLOAT_TARGET);
    GameSrv_UpdateAgentFloatPropertyTarget *msg = &buffer->update_agent_float_property_target;
    msg->prop_id = AgentProperty_HealthModifier2;
    msg->target_id = target->agent_id;
    msg->source_id = source->agent_id;
    msg->value = fraction;
    GameSrv_BroadcastAgentMessage(srv, source->agent_id, target->agent_id, buffer, sizeof(*msg));
}

static bool GmSkills_HasEnchantment(const GmAgent *agent)
{
    for (uint32_t idx = 0; idx < agent->n_skill_effects; ++idx) {
        if (agent->skill_effects[idx].enchantment) {
            return true;
        }
    }
    return false;
}

// Removes effect `idx` of the agent. Its heal comes only when it ran out.
static void GmSkills_RemoveEffect(GameSrv *srv, GmAgent *agent, uint32_t idx, bool expired)
{
    GmSkillEffect effect = agent->skill_effects[idx];
    agent->skill_effects[idx] = agent->skill_effects[--agent->n_skill_effects];
    GmPlayer *player = GmCombat_PlayerOfAgent(srv, agent);
    GameConnection *conn = GmSkills_ConnOf(srv, player);

    GameSrv_WorldTick(srv);
    if (effect.health_bonus != 0) {
        GmCombat_BroadcastIntProp(srv, AgentProperty_Health, agent->agent_id, agent->health_max);
    }
    if (conn != NULL) {
        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_EFFECT_REMOVED);
        GameSrv_EffectRemoved *msg = &buffer->effect_removed;
        msg->agent_id = agent->agent_id;
        msg->effect_id = effect.effect_id;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }
    if (effect.enchantment) {
        for (size_t aura = 0; aura < ARRAY_SIZE(gm_enchantment_auras); ++aura) {
            GmCombat_BroadcastIntProp(srv, AgentProperty_RemoveAura, agent->agent_id, gm_enchantment_auras[aura]);
        }
        if (!GmSkills_HasEnchantment(agent)) {
            GmCombat_BroadcastEffects(srv, agent, agent->effects & ~(uint32_t)GM_EFFECT_ENCHANTED);
        }
    }
    if (effect.health_bonus != 0) {
        GmSkills_SetMaxHealth(agent, agent->health_max - effect.health_bonus);
        GmCombat_BroadcastIntProp(srv, AgentProperty_Health, agent->agent_id, agent->health_max);
    }
    if (effect.regen_pips != 0) {
        agent->skill_regen_pips -= effect.regen_pips;
        GmSkills_BroadcastRegen(srv, agent);
    }
    // The official servers sent nothing for the heal of Vital Boon. The
    // player was at full health or reached it then (property 32 [player, 0]
    // at 03:23:35.742 ended its natural regeneration).
    if (expired && effect.end_heal != 0 && !agent->is_dead) {
        float health_max = agent->health_max != 0 ? (float)agent->health_max : 1.f;
        agent->health += (float)effect.end_heal / health_max;
        if (1.f < agent->health) {
            agent->health = 1.f;
        }
    }
}

// A new effect of a skill. One of the same skill is replaced.
static void GmSkills_ApplyEffect(GameSrv *srv, GmAgent *agent, const GmSkill *skill, uint32_t rank, GmSkillEffect effect)
{
    for (uint32_t idx = 0; idx < agent->n_skill_effects; ++idx) {
        if (agent->skill_effects[idx].skill_id == skill->skill_id) {
            GmSkills_RemoveEffect(srv, agent, idx, false);
            break;
        }
    }
    if (GM_MAX_SKILL_EFFECTS <= agent->n_skill_effects) {
        GmSkills_RemoveEffect(srv, agent, 0, false);
    }
    uint32_t duration = GmSkills_AtRank(skill->duration0, skill->duration15, rank);
    effect.skill_id = skill->skill_id;
    effect.effect_id = ++srv->last_effect_id;
    effect.end_ms = srv->current_frame_time + (int64_t)duration * 1000;
    effect.enchantment = skill->type == GmSkillType_Enchantment;
    agent->skill_effects[agent->n_skill_effects++] = effect;

    GameConnection *conn = GmSkills_ConnOf(srv, GmCombat_PlayerOfAgent(srv, agent));
    if (conn != NULL) {
        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_EFFECT_APPLIED);
        GameSrv_EffectApplied *msg = &buffer->effect_applied;
        msg->agent_id = agent->agent_id;
        msg->skill_id = skill->skill_id;
        msg->attribute_rank = rank;
        msg->effect_id = effect.effect_id;
        msg->duration = (float)duration;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }
    if (effect.enchantment) {
        for (size_t aura = 0; aura < ARRAY_SIZE(gm_enchantment_auras); ++aura) {
            GmCombat_BroadcastIntProp(srv, AgentProperty_ApplyAura, agent->agent_id, gm_enchantment_auras[aura]);
        }
        GmCombat_BroadcastEffects(srv, agent, agent->effects | GM_EFFECT_ENCHANTED);
    }
    if (effect.health_bonus != 0) {
        GmSkills_SetMaxHealth(agent, agent->health_max + effect.health_bonus);
        GmCombat_BroadcastIntProp(srv, AgentProperty_Health, agent->agent_id, agent->health_max);
    }
    if (effect.regen_pips != 0) {
        agent->skill_regen_pips += effect.regen_pips;
        GmSkills_BroadcastRegen(srv, agent);
    }
}

// What the skill does when its activation ends.
static void GmSkills_Activate(GameSrv *srv, GmAgent *agent, const GmPlayer *player, const GmSkill *skill)
{
    uint32_t rank = GmSkills_AttributeRank(player, skill->attribute);
    GmSkillEffect effect = {0};
    switch (skill->skill_id) {
    case GM_SKILL_HEALING_SIGNET:
        GmSkills_Heal(srv, agent, agent, GmSkills_AtRank(skill->scale0, skill->scale15, rank));
        return;
    case GM_SKILL_VITAL_BOON:
        effect.health_bonus = GmSkills_AtRank(skill->bonus0, skill->bonus15, rank);
        effect.end_heal = GmSkills_AtRank(skill->scale0, skill->scale15, rank);
        break;
    case GM_SKILL_TROLL_UNGUENT:
        effect.regen_pips = GmSkills_AtRank(skill->scale0, skill->scale15, rank);
        break;
    default:
        break;
    }
    if (skill->duration0 != 0 || skill->duration15 != 0) {
        GmSkills_ApplyEffect(srv, agent, skill, rank, effect);
    }
}

static void GmSkills_StartRecharge(GameSrv *srv, GmPlayer *player, GameConnection *conn, uint32_t slot, const GmSkill *skill)
{
    GmSkills_SendRecharge(srv, conn, player->agent_id, skill);
    player->skill_recharge_ms[slot] = skill->recharge != 0 ? srv->current_frame_time + (int64_t)skill->recharge * 1000 : 0;
}

// The move the client asked for during the cast.
static void GmSkills_DoPendingMove(GameSrv *srv, GmPlayer *player)
{
    uint16_t header = player->pending_move_header;
    player->pending_move_header = 0;
    if (header == 0) {
        return;
    }
    GameSrv_CancelInteraction(player);
    GameSrv_CancelPlayerAttack(srv, player);
    if (header == GAME_CMSG_MOVE_TO_COORD) {
        GameSrv_HandleMoveToCoord(srv, player->player_id, &player->pending_click);
    } else if (header == GAME_CMSG_MOVE_IN_DIRECTION) {
        GameSrv_HandleMoveInDirection(srv, player->player_id, &player->pending_key);
    }
}

static void GmSkills_EndAftercast(GameSrv *srv, GmAgent *agent)
{
    GmPlayer *player = GmCombat_PlayerOfAgent(srv, agent);
    GameSrv_WorldTick(srv);
    GmSkills_SendEvent(srv, GmSkills_ConnOf(srv, player), GAME_SMSG_SKILL_CANCEL, agent->agent_id, agent->cast_skill_id);
    GmCombat_BroadcastIntProp(srv, AgentProperty_FreezePlayer, agent->agent_id, 0);
    agent->cast_skill_id = 0;
    agent->cast_target_id = 0;
    agent->aftercast_end_ms = 0;
    if (player != NULL) {
        GmSkills_DoPendingMove(srv, player);
    }
}

static void GmSkills_EndActivation(GameSrv *srv, GmAgent *agent)
{
    GmPlayer *player = GmCombat_PlayerOfAgent(srv, agent);
    GameConnection *conn = GmSkills_ConnOf(srv, player);
    const GmSkill *skill = GmSkills_Get(agent->cast_skill_id);
    agent->cast_end_ms = 0;
    if (skill == NULL) {
        agent->cast_skill_id = 0;
        return;
    }
    GameSrv_WorldTick(srv);
    if (player != NULL) {
        GmSkills_StartRecharge(srv, player, conn, agent->cast_slot, skill);
    }
    GmCombat_BroadcastIntProp(srv, AgentProperty_FightStance, agent->agent_id, 0);
    if (skill->caster_body_animation != 0) {
        GmCombat_BroadcastIntProp(srv, AgentProperty_ApplyEffect2, agent->agent_id, skill->caster_body_animation);
    }
    GmSkills_Activate(srv, agent, player, skill);
    if (0.f < skill->aftercast) {
        GmCombat_BroadcastIntProp(srv, AgentProperty_FreezePlayer, agent->agent_id, 0);
        GmCombat_BroadcastIntProp(srv, AgentProperty_FreezePlayer, agent->agent_id, 1);
        agent->aftercast_end_ms = srv->current_frame_time + (int64_t)(skill->aftercast * 1000.f + 0.5f);
    } else {
        GmSkills_EndAftercast(srv, agent);
    }
}

// SKILL_ACTIVATE and the energy (property 62) for the skill in `slot`.
static void GmSkills_Spend(GameSrv *srv, GameConnection *conn, GmAgent *agent, const GmSkill *skill)
{
    GmSkills_SendEvent(srv, conn, GAME_SMSG_SKILL_ACTIVATE, agent->agent_id, skill->skill_id);
    uint32_t energy_max = agent->energy_max != 0 ? agent->energy_max : 1;
    float cost = (float)skill->energy_cost / (float)energy_max;
    GameSrv_WorldTick(srv);
    agent->energy -= cost;
    if (agent->energy < 0.f) {
        agent->energy = 0.f;
    }
    GmCombat_BroadcastFloatProp(srv, AgentProperty_EnergyModifier4, agent->agent_id, -cost);
}

static bool GmSkills_HasEnergy(const GmAgent *agent, const GmSkill *skill)
{
    return (float)skill->energy_cost <= agent->energy * (float)agent->energy_max + 0.01f;
}

static int GmSkills_UseAttackSkill(GameSrv *srv, GmPlayer *player, GameConnection *conn, GmAgent *agent,
    const GmSkill *skill, uint32_t slot, uint32_t target_id)
{
    GmAgent *target = target_id != 0 ? GameSrv_GetAgent(srv, target_id) : NULL;
    if (target == NULL || !GameSrv_FlagIsSet(player->visible_agents, target_id) || target->combat == NULL ||
        target->is_dead || !GameSrv_IsHostile(target))
    {
        GmSkills_Refuse(srv, conn, player, skill->skill_id, gm_text_invalid_attack_target,
            ARRAY_SIZE(gm_text_invalid_attack_target));
        return ERR_OK;
    }
    GameSrv_CloseDialog(player);
    player->interact_agent_id = 0;
    if (agent->attack_target_id != target->agent_id) {
        GmCombat_StartAttack(agent, target);
    }
    agent->attack_skill_id = skill->skill_id;
    agent->attack_skill_slot = (uint8_t)slot;
    return ERR_OK;
}

int GameSrv_HandleUseSkill(GameSrv *srv, uint16_t player_id, GameSrv_UseSkill *msg)
{
    GmPlayer *player;
    GameConnection *conn;
    GmAgent *agent;
    if (!GameSrv_StoryPlayer(srv, player_id, &player, &conn, &agent) || agent->is_dead) {
        return ERR_OK;
    }
    int slot = GmSkills_SlotOf(player, msg->skill_id);
    if (slot < 0) {
        log_warn("Player %u uses skill %" PRIu32 " that isn't on its skill bar", (unsigned)player_id, msg->skill_id);
        return ERR_OK;
    }
    const GmSkill *skill = GmSkills_Get(msg->skill_id);
    if (skill == NULL || agent->cast_skill_id != 0 || player->skill_recharge_ms[slot] != 0 ||
        agent->swing_skill_id != 0 || !GmSkills_HasEnergy(agent, skill))
    {
        log_info("Player %u can't use skill %" PRIu32 " now", (unsigned)player_id, msg->skill_id);
        GmSkills_Refuse(srv, conn, player, msg->skill_id, NULL, 0);
        return ERR_OK;
    }
    if (skill->type == GmSkillType_Attack || msg->header == GAME_CMSG_USE_ATTACK_SKILL) {
        return GmSkills_UseAttackSkill(srv, player, conn, agent, skill, (uint32_t)slot, msg->target_id);
    }
    if (skill->target != GmSkillTarget_Self) {
        // Resurrection Signet has no dead ally to target.
        log_info("Player %u uses skill %" PRIu32 " on agent %" PRIu32 " which isn't done",
            (unsigned)player_id, msg->skill_id, msg->target_id);
        GmSkills_Refuse(srv, conn, player, msg->skill_id, NULL, 0);
        return ERR_OK;
    }

    GameSrv_CloseDialog(player);
    player->interact_agent_id = 0;
    GmSkills_Spend(srv, conn, agent, skill);
    GmCombat_BroadcastIntProp(srv, AgentProperty_CastSkill, agent->agent_id, skill->skill_id);
    GmCombat_BroadcastIntProp(srv, AgentProperty_FreezePlayer, agent->agent_id, 1);
    if (agent->speed != 0.f) {
        GameSrv_CancelAgentMovement(agent);
        agent->keyboard_moving = false;
        array_clear(&agent->waypoints);
        agent->waypoint_idx = 0;
        GameSrv_BroadcastAgentStopMoving(srv, agent->agent_id);
    }
    agent->cast_skill_id = skill->skill_id;
    agent->cast_slot = (uint8_t)slot;
    agent->cast_target_id = agent->agent_id;
    agent->cast_end_ms = srv->current_frame_time + (int64_t)(skill->activation * 1000.f + 0.5f);
    agent->aftercast_end_ms = 0;
    if (skill->activation <= 0.f) {
        GmSkills_EndActivation(srv, agent);
    }
    return ERR_OK;
}

bool GameSrv_QueueMoveDuringCast(GameSrv *srv, GmPlayer *player, const GameCliMsg *msg)
{
    GmAgent *agent = GameSrv_GetAgent(srv, player->agent_id);
    if (agent == NULL || agent->cast_skill_id == 0) {
        return false;
    }
    switch (msg->header) {
    case GAME_CMSG_MOVE_TO_COORD:
        player->pending_click = msg->move_to_coord;
        break;
    case GAME_CMSG_MOVE_IN_DIRECTION:
        player->pending_key = msg->move_in_direction;
        break;
    case GAME_CMSG_CANCEL_MOVEMENT:
        player->pending_move_header = 0;
        return true;
    default:
        return false;
    }
    player->pending_move_header = msg->header;
    return true;
}

void GameSrv_StartSwingSkill(GameSrv *srv, GmAgent *agent)
{
    uint16_t skill_id = agent->attack_skill_id;
    agent->attack_skill_id = 0;
    GmPlayer *player = GmCombat_PlayerOfAgent(srv, agent);
    const GmSkill *skill = GmSkills_Get(skill_id);
    if (skill == NULL || player == NULL) {
        return;
    }
    GameConnection *conn = GmSkills_ConnOf(srv, player);
    if (!GmSkills_HasEnergy(agent, skill) || player->skill_recharge_ms[agent->attack_skill_slot] != 0) {
        GmSkills_Refuse(srv, conn, player, skill_id, NULL, 0);
        return;
    }
    GmSkills_Spend(srv, conn, agent, skill);
    agent->swing_skill_id = skill_id;
    agent->swing_skill_slot = agent->attack_skill_slot;
}

uint32_t GameSrv_SwingSkillDamage(GameSrv *srv, const GmAgent *agent)
{
    const GmSkill *skill = GmSkills_Get(agent->swing_skill_id);
    if (skill == NULL) {
        return 0;
    }
    GmPlayer *player = GmCombat_PlayerOfAgent(srv, agent);
    return GmSkills_AtRank(skill->scale0, skill->scale15, GmSkills_AttributeRank(player, skill->attribute));
}

void GameSrv_EndSwingSkill(GameSrv *srv, GmAgent *agent, bool hit)
{
    uint16_t skill_id = agent->swing_skill_id;
    agent->swing_skill_id = 0;
    GmPlayer *player = GmCombat_PlayerOfAgent(srv, agent);
    const GmSkill *skill = GmSkills_Get(skill_id);
    if (skill == NULL || player == NULL) {
        return;
    }
    GameConnection *conn = GmSkills_ConnOf(srv, player);
    if (!hit) {
        GmSkills_SendEvent(srv, conn, GAME_SMSG_SKILL_INTERUPTED, agent->agent_id, skill_id);
        return;
    }
    GmSkills_StartRecharge(srv, player, conn, agent->swing_skill_slot, skill);
    GmSkills_SendEvent(srv, conn, GAME_SMSG_SKILL_CANCEL, agent->agent_id, skill_id);
}

void GameSrv_EndAgentSkills(GameSrv *srv, GmAgent *agent)
{
    GmPlayer *player = GmCombat_PlayerOfAgent(srv, agent);
    GameConnection *conn = GmSkills_ConnOf(srv, player);
    if (agent->cast_skill_id != 0) {
        GmSkills_SendEvent(srv, conn, GAME_SMSG_SKILL_INTERUPTED, agent->agent_id, agent->cast_skill_id);
        agent->cast_skill_id = 0;
        agent->cast_end_ms = 0;
        agent->aftercast_end_ms = 0;
    }
    if (agent->swing_skill_id != 0) {
        GameSrv_EndSwingSkill(srv, agent, false);
    }
    agent->attack_skill_id = 0;
    while (agent->n_skill_effects != 0) {
        GmSkills_RemoveEffect(srv, agent, agent->n_skill_effects - 1, false);
    }
    if (player != NULL) {
        player->pending_move_header = 0;
    }
}

void GameSrv_UpdateSkills(GameSrv *srv)
{
    int64_t now = srv->current_frame_time;
    for (size_t idx = 1; idx < srv->agents.size; ++idx) {
        GmAgent *agent = &srv->agents.buffer[idx];
        if (agent->agent_id != idx || agent->agent_type != AgentType_Living) {
            continue;
        }
        if (agent->cast_skill_id != 0 && agent->cast_end_ms != 0 && agent->cast_end_ms <= now) {
            GmSkills_EndActivation(srv, agent);
        }
        if (agent->cast_skill_id != 0 && agent->aftercast_end_ms != 0 && agent->aftercast_end_ms <= now) {
            GmSkills_EndAftercast(srv, agent);
        }
        for (uint32_t effect = 0; effect < agent->n_skill_effects;) {
            if (agent->skill_effects[effect].end_ms <= now) {
                GmSkills_RemoveEffect(srv, agent, effect, true);
            } else {
                ++effect;
            }
        }
    }

    for (size_t idx = 1; idx < srv->players.size; ++idx) {
        GmPlayer *player = &srv->players.buffer[idx];
        if (player->player_id != idx) {
            continue;
        }
        const DbCharacter *ch = &player->character;
        const uint32_t bar[GM_SKILL_SLOTS] = {
            ch->skill1, ch->skill2, ch->skill3, ch->skill4, ch->skill5, ch->skill6, ch->skill7, ch->skill8,
        };
        for (uint32_t slot = 0; slot < GM_SKILL_SLOTS; ++slot) {
            if (player->skill_recharge_ms[slot] != 0 && player->skill_recharge_ms[slot] <= now) {
                player->skill_recharge_ms[slot] = 0;
                GmSkills_SendEvent(srv, GmSkills_ConnOf(srv, player), GAME_SMSG_SKILL_RECHARGED, player->agent_id, bar[slot]);
            }
        }
    }
}
