#pragma once

// Experience, levels and attributes. What the official servers sent in the
// recorded sessions (the Dervish on 490 at 03:24:02 and 03:25:00, the Warrior
// at 23:18:34 and on 544 at 23:27:33):
//
//   A quest's reward     After QUEST_REMOVE and "Quest Reward Accepted": 156
//                        [player, morale], CHARACTER_FACTION_UPDATE [10, 0]
//                        and [0, xp], the level up below, "You gain N
//                        experience.", QUEST_REMOVE again, 74 [quest] and
//                        property 20 [player, 7]. 709 on 544 (250 XP and no
//                        level up) had the same without the level up.
//   A level up           CHARACTER_FACTION_UPDATE [14, 1] and [13, 1] (the
//                        total and the free skill points) and [9, 1] (the
//                        level), AGENT_UPDATE_MAX_ATTRIBUTE_POINTS [player, 5],
//                        AGENT_UPDATE_FREE_ATTRIBUTE_POINTS [player, 5],
//                        property 37 [player, level], property 42 [player, max
//                        health] and "<name> is now level N!". The other
//                        players got property 37, the line and property 20
//                        [player, 7] (544 at 23:23:15 and 23:27:17).
//   ATTRIBUTE_INCREASE   [player, 0, attribute] gets 54 [player, 0],
//                        AGENT_UPDATE_FREE_ATTRIBUTE_POINTS [player, points
//                        left] and AGENT_UPDATE_ATTRIBUTE [player, attribute,
//                        rank, rank]. Rank 2 cost 2 more points.
//   The load             AGENT_UPDATE_ATTRIBUTE_POINTS [player, free, max]
//                        and AGENT_UPDATE_ATTRIBUTES with the ranks (none
//                        without a rank).
//
// Guesses (not recorded): a level up from a kill sends the same as the
// reward's with property 20 right after the line. ATTRIBUTE_DECREASE gets
// the answers of ATTRIBUTE_INCREASE and only works in an outpost like the
// refunds of the game. A refused change gets no answer. More than one level
// at once sends the counts and one line. The bonus attribute points of
// quests and the skill points past level 20 aren't done.

#define GM_LEVEL_EFFECT        7
#define GM_FACTION_LEVEL       9
#define GM_FACTION_SKILL_FREE  13
#define GM_FACTION_SKILL_TOTAL 14

// "%player% is now level %number%!" and "You gain %number% experience."
static const uint16_t gm_text_level_up = 0x0804;
static const uint16_t gm_text_gain_xp[] = {0x07CB, 0xA21C, 0x88B1, 0x6AC2};
// The player argument of a text: 0x10D then 0x100 + the player id.
#define GM_TEXT_PLAYER_ARG 0x010D

uint32_t GmLevel_ExperienceFor(uint32_t level)
{
    if (level <= 1) {
        return 0;
    }
    uint32_t n = level - 1;
    return 1400 * n + 300 * n * level;
}

uint32_t GmLevel_ForExperience(uint32_t experience)
{
    uint32_t level = 1;
    while (level < GM_LEVEL_MAX && GmLevel_ExperienceFor(level + 1) <= experience) {
        ++level;
    }
    return level;
}

uint32_t GmLevel_AttributePoints(uint32_t level)
{
    uint32_t points = 0;
    for (uint32_t idx = 2; idx <= level && idx <= GM_LEVEL_MAX; ++idx) {
        points += idx <= 10 ? 5 : idx <= 15 ? 10 : 15;
    }
    return points;
}

uint32_t GmLevel_RankCost(uint32_t rank)
{
    static const uint32_t costs[GM_ATTRIBUTE_RANK_MAX + 1] = {0, 1, 3, 6, 10, 15, 21, 28, 37, 48, 61, 77, 97};
    return costs[rank < GM_ATTRIBUTE_RANK_MAX ? rank : GM_ATTRIBUTE_RANK_MAX];
}

size_t GmLevel_ProfessionAttributes(uint32_t profession, bool primary, uint8_t *result, size_t max)
{
    // The primary attribute comes first.
    static const uint8_t attributes[Profession_Count][5] = {
        [Profession_Warrior]      = {Attribute_Strength, Attribute_AxeMastery, Attribute_HammerMastery, Attribute_Swordsmanship, Attribute_Tactics},
        [Profession_Ranger]       = {Attribute_Expertise, Attribute_BeastMastery, Attribute_WildernessSurvival, Attribute_Marksmanship},
        [Profession_Monk]         = {Attribute_DivineFavor, Attribute_HealingPrayers, Attribute_SmitingPrayers, Attribute_ProtectionPrayers},
        [Profession_Necromancer]  = {Attribute_SoulReaping, Attribute_BloodMagic, Attribute_DeathMagic, Attribute_Curses},
        [Profession_Mesmer]       = {Attribute_FastCasting, Attribute_IllusionMagic, Attribute_DominationMagic, Attribute_InspirationMagic},
        [Profession_Elementalist] = {Attribute_EnergyStorage, Attribute_AirMagic, Attribute_EarthMagic, Attribute_FireMagic, Attribute_WaterMagic},
        [Profession_Assassin]     = {Attribute_CriticalStrikes, Attribute_DaggerMastery, Attribute_DeadlyArts, Attribute_ShadowArts},
        [Profession_Ritualist]    = {Attribute_SpawningPower, Attribute_Communing, Attribute_RestorationMagic, Attribute_ChannelingMagic},
        [Profession_Paragon]      = {Attribute_Leadership, Attribute_SpearMastery, Attribute_Command, Attribute_Motivation},
        [Profession_Dervish]      = {Attribute_Mysticism, Attribute_ScytheMastery, Attribute_WindPrayers, Attribute_EarthPrayers},
    };
    size_t count = 0;
    if (profession == Profession_None || Profession_Count <= profession) {
        return 0;
    }
    size_t n_attributes = profession == Profession_Elementalist || profession == Profession_Warrior ? 5 : 4;
    for (size_t idx = primary ? 0 : 1; idx < n_attributes && count < max; ++idx) {
        result[count++] = attributes[profession][idx];
    }
    return count;
}

uint32_t GameSrv_PlayerLevel(const GmPlayer *player)
{
    return player->character.level != 0 ? player->character.level : 1;
}

bool GameSrv_PlayerHasAttribute(const GmPlayer *player, uint32_t attribute)
{
    uint8_t attributes[10];
    size_t count = GmLevel_ProfessionAttributes(player->character.primary_profession, true, attributes, ARRAY_SIZE(attributes));
    if (player->character.secondary_profession != player->character.primary_profession) {
        count += GmLevel_ProfessionAttributes(player->character.secondary_profession, false, attributes + count, ARRAY_SIZE(attributes) - count);
    }
    for (size_t idx = 0; idx < count; ++idx) {
        if (attributes[idx] == attribute) {
            return true;
        }
    }
    return false;
}

uint32_t GameSrv_PlayerUsedAttributePoints(const GmPlayer *player)
{
    uint32_t used = 0;
    for (size_t idx = 0; idx < ARRAY_SIZE(player->attributes); ++idx) {
        used += GmLevel_RankCost(player->attributes[idx]);
    }
    return used;
}

uint32_t GameSrv_PlayerFreeAttributePoints(const GmPlayer *player)
{
    uint32_t total = GmLevel_AttributePoints(GameSrv_PlayerLevel(player));
    uint32_t used = GameSrv_PlayerUsedAttributePoints(player);
    return used < total ? total - used : 0;
}

void GameSrv_LoadPlayerAttributes(GameSrv *srv, GmPlayer *player)
{
    memset(player->attributes, 0, sizeof(player->attributes));
    if (uuid_is_null(&player->char_id)) {
        return;
    }
    if (Db_GetCharacterAttributes(&srv->database, player->char_id, player->attributes, ARRAY_SIZE(player->attributes)) != 0) {
        log_error("Couldn't load the attributes of player %" PRIu16, player->player_id);
    }
}

static void GmLevel_SendPoints(GameSrv *srv, GameConnection *conn, uint16_t header, uint32_t agent_id, uint32_t points)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, header);
    GameSrv_AgentAttributePointsValue *msg = &buffer->attribute_points_value;
    msg->agent_id = agent_id;
    msg->points = (uint8_t)(points < UINT8_MAX ? points : UINT8_MAX);
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

static void GmLevel_SaveProgress(GameSrv *srv, GmPlayer *player)
{
    if (!uuid_is_null(&player->char_id) &&
        Db_UpdateCharacterProgress(&srv->database, player->account_id, player->char_id, &player->character) != 0)
    {
        log_error("Failed to save the experience of player %u", (unsigned)player->player_id);
    }
}

// "<name> is now level N!" to every player with the id of the one that
// leveled.
static void GmLevel_BroadcastLevelLine(GameSrv *srv, GmPlayer *player)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_CHAT_MESSAGE_CORE);
    GameSrv_ChatMessageCore *core = &buffer->chat_message_core;
    size_t max = ARRAY_SIZE(core->msg_buf);
    uint16_t head[] = {gm_text_level_up, GM_TEXT_PLAYER_ARG, (uint16_t)(GM_LOOT_WORD_BASE + player->player_id)};
    size_t len = GmLoot_Put(core->msg_buf, 0, max, head, ARRAY_SIZE(head));
    len = GmLoot_PutNumber(core->msg_buf, len, max, GameSrv_PlayerLevel(player));
    core->msg_len = (uint32_t)len;
    GameSrv_BroadcastMessage(srv, buffer, sizeof(*core));

    buffer = GameSrv_BuildMsg(srv, GAME_SMSG_CHAT_MESSAGE_SERVER);
    GameSrv_ChatMessageServer *server = &buffer->chat_message_server;
    server->some_id = player->player_id;
    server->channel = Channel_Global;
    GameSrv_BroadcastMessage(srv, buffer, sizeof(*server));
}

static void GmLevel_LevelUp(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t levels, bool reward)
{
    player->character.level = (uint8_t)(GameSrv_PlayerLevel(player) + levels);
    player->character.skill_points += levels;
    player->character.skill_points_total += levels;

    GmCombat_SendFaction(srv, conn, GM_FACTION_SKILL_TOTAL, (int32_t)levels);
    GmCombat_SendFaction(srv, conn, GM_FACTION_SKILL_FREE, (int32_t)levels);
    GmCombat_SendFaction(srv, conn, GM_FACTION_LEVEL, (int32_t)levels);
    if (conn != NULL) {
        GmLevel_SendPoints(srv, conn, GAME_SMSG_AGENT_UPDATE_MAX_ATTRIBUTE_POINTS, player->agent_id,
            GmLevel_AttributePoints(GameSrv_PlayerLevel(player)));
        GmLevel_SendPoints(srv, conn, GAME_SMSG_AGENT_UPDATE_FREE_ATTRIBUTE_POINTS, player->agent_id,
            GameSrv_PlayerFreeAttributePoints(player));
    }

    GmAgent *agent = GameSrv_GetAgent(srv, player->agent_id);
    if (agent != NULL) {
        GmCombat_BroadcastIntProp(srv, AgentProperty_LevelUp, agent->agent_id, GameSrv_PlayerLevel(player));
        // The health keeps its fraction like after a death penalty.
        agent->health_max = GameSrv_PlayerMaxHealth(player) + GameSrv_SkillHealthBonus(agent);
        if (conn != NULL) {
            GmLoot_SendIntProp(srv, conn, AgentProperty_Health, agent->agent_id, agent->health_max);
        }
    }
    GmLevel_BroadcastLevelLine(srv, player);
    if (!reward && agent != NULL) {
        GmCombat_BroadcastIntProp(srv, AgentProperty_ApplyEffect1, agent->agent_id, GM_LEVEL_EFFECT);
    }
}

void GameSrv_GiveExperience(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t xp, bool reward)
{
    if (xp == 0) {
        return;
    }
    GmCombat_SendFaction(srv, conn, GM_FACTION_EXPERIENCE, (int32_t)xp);
    uint32_t experience = player->character.experience;
    player->character.experience = UINT32_MAX - experience < xp ? UINT32_MAX : experience + xp;

    uint32_t level = GameSrv_PlayerLevel(player);
    uint32_t reached = GmLevel_ForExperience(player->character.experience);
    if (level < reached) {
        GmLevel_LevelUp(srv, conn, player, reached - level, reward);
    }
    GmLevel_SaveProgress(srv, player);
}

void GameSrv_GiveQuestReward(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t quest_id, uint32_t xp)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 156);
    GameSrv_Unk156 *morale = &buffer->unk156;
    morale->agent_id = player->agent_id;
    morale->morale = (uint32_t)player->morale;
    GameConnection_SendMessage(conn, buffer, sizeof(*morale));
    GmCombat_SendFaction(srv, conn, GM_FACTION_MORALE, 0);

    if (xp != 0) {
        GameSrv_GiveExperience(srv, conn, player, xp, true);

        uint16_t text[CHAT_MESSAGE_FRAGMENT_MAX_LENGTH];
        size_t max = ARRAY_SIZE(text);
        size_t len = GmLoot_Put(text, 0, max, gm_text_gain_xp, ARRAY_SIZE(gm_text_gain_xp));
        len = GmLoot_PutNumber(text, len, max, xp);
        GmLoot_SendChat(srv, conn, player, text, len);
    }

    buffer = GameSrv_BuildMsg(srv, GAME_SMSG_QUEST_REMOVE);
    buffer->quest_remove.quest_id = quest_id;
    GameConnection_SendMessage(conn, buffer, sizeof(buffer->quest_remove));

    buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 74);
    buffer->unk74.quest_id = quest_id;
    GameConnection_SendMessage(conn, buffer, sizeof(buffer->unk74));

    GmCombat_BroadcastIntProp(srv, AgentProperty_ApplyEffect1, player->agent_id, GM_LEVEL_EFFECT);
}

int GameSrv_HandleChangeAttribute(GameSrv *srv, uint16_t player_id, GameSrv_ChangeAttribute *msg)
{
    GmPlayer *player;
    GameConnection *conn;
    GmAgent *player_agent;
    if (!GameSrv_StoryPlayer(srv, player_id, &player, &conn, &player_agent)) {
        return ERR_OK;
    }

    bool increase = msg->header == GAME_CMSG_ATTRIBUTE_INCREASE;
    uint32_t attribute = msg->attribute;
    if (msg->agent_id != player->agent_id || ARRAY_SIZE(player->attributes) <= attribute ||
        !GameSrv_PlayerHasAttribute(player, attribute))
    {
        log_warn("Player %" PRIu16 " can't change attribute %" PRIu32 " of agent %" PRIu32,
            player_id, attribute, msg->agent_id);
        return ERR_OK;
    }

    uint32_t rank = player->attributes[attribute];
    if (increase) {
        uint32_t cost = GmLevel_RankCost(rank + 1) - GmLevel_RankCost(rank);
        if (GM_ATTRIBUTE_RANK_MAX <= rank || GameSrv_PlayerFreeAttributePoints(player) < cost) {
            log_info("Player %" PRIu16 " can't raise attribute %" PRIu32 " past rank %" PRIu32, player_id, attribute, rank);
            return ERR_OK;
        }
        rank += 1;
    } else {
        if (rank == 0 || srv->map_static_config == NULL || srv->map_static_config->is_explorable) {
            log_info("Player %" PRIu16 " can't lower attribute %" PRIu32 " here", player_id, attribute);
            return ERR_OK;
        }
        rank -= 1;
    }
    player->attributes[attribute] = (uint8_t)rank;
    if (!uuid_is_null(&player->char_id) &&
        Db_SetCharacterAttribute(&srv->database, player->char_id, attribute, rank) != 0)
    {
        log_error("Failed to save attribute %" PRIu32 " of player %" PRIu16, attribute, player_id);
    }

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 54);
    buffer->unk54.agent_id = player->agent_id;
    buffer->unk54.h0006 = 0;
    GameConnection_SendMessage(conn, buffer, sizeof(buffer->unk54));

    GmLevel_SendPoints(srv, conn, GAME_SMSG_AGENT_UPDATE_FREE_ATTRIBUTE_POINTS, player->agent_id,
        GameSrv_PlayerFreeAttributePoints(player));

    buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_ATTRIBUTE);
    GameSrv_AgentUpdateAttribute *update = &buffer->agent_update_attribute;
    update->agent_id = player->agent_id;
    update->attribute = (uint8_t)attribute;
    update->base_rank = (uint8_t)rank;
    update->rank = (uint8_t)rank;
    GameConnection_SendMessage(conn, buffer, sizeof(*update));
    return ERR_OK;
}
