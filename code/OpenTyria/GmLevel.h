#pragma once

// Experience, levels and attributes (see GmLevel.c).

#define GM_LEVEL_MAX          20
#define GM_ATTRIBUTE_RANK_MAX 12

// The experience a character needs for the level: 2000 for level 2, 600 more
// for each level after that (4600 for level 3) and 140600 for level 20.
uint32_t GmLevel_ExperienceFor(uint32_t level);
// The highest level the experience reaches (1 to GM_LEVEL_MAX).
uint32_t GmLevel_ForExperience(uint32_t experience);
// The attribute points of a level: 5 for each level from 2 to 10, 10 from 11
// to 15 and 15 from 16 to 20.
uint32_t GmLevel_AttributePoints(uint32_t level);
// The points an attribute at the rank costs in all: 1, 3, 6, 10, 15, 21, 28,
// 37, 48, 61, 77 and 97 for ranks 1 to 12.
uint32_t GmLevel_RankCost(uint32_t rank);
// The attributes of the profession by id (the primary attribute only when
// `primary`). Returns how many were written.
size_t GmLevel_ProfessionAttributes(uint32_t profession, bool primary, uint8_t *result, size_t max);

uint32_t GameSrv_PlayerLevel(const GmPlayer *player);
bool     GameSrv_PlayerHasAttribute(const GmPlayer *player, uint32_t attribute);
uint32_t GameSrv_PlayerUsedAttributePoints(const GmPlayer *player);
uint32_t GameSrv_PlayerFreeAttributePoints(const GmPlayer *player);

void GameSrv_LoadPlayerAttributes(GameSrv *srv, GmPlayer *player);

// The character gains the experience (CHARACTER_FACTION_UPDATE [0, xp]) and
// the levels it reaches. `reward` is for a quest reward that sends property
// 20 itself at its end.
void GameSrv_GiveExperience(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t xp, bool reward);
// The reward of a quest after its QUEST_REMOVE and "Quest Reward Accepted".
void GameSrv_GiveQuestReward(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t quest_id, uint32_t xp);

int GameSrv_HandleChangeAttribute(GameSrv *srv, uint16_t player_id, GameSrv_ChangeAttribute *msg);
