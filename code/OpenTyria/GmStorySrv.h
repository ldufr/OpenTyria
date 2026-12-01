#pragma once

// What the game server does with the story of its map (see GmStory.h and
// GmStory.c).

// Reads the quest log and the objectives of the map from the database.
void GameSrv_LoadPlayerStory(GameSrv *srv, GmPlayer *player);
// The messages of the quests and objectives a map sends while it loads.
void GameSrv_SendQuestGeneralInfos(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendQuestMarkers(GameSrv *srv, GameConnection *conn, GmPlayer *player);
void GameSrv_SendMissionObjectives(GameSrv *srv, GameConnection *conn, GmPlayer *player);
// QUEST_REMOVE of the quests that start over in this map (`restart_on_enter`).
void GameSrv_SendRestartedQuests(GameSrv *srv, GameConnection *conn, GmPlayer *player);

// True when the story sets the marker of the agent's NPC. Its properties 11
// and 12 of the manifest are then replaced by GameSrv_SendAgentStoryMarker.
bool GameSrv_HasStoryMarker(GameSrv *srv, const GmAgent *agent);
void GameSrv_SendAgentStoryMarker(GameSrv *srv, GameConnection *conn, GmPlayer *player, const GmAgent *agent);

int  GameSrv_HandleInteractLiving(GameSrv *srv, uint32_t player_id, GameSrv_InteractLiving *msg);
int  GameSrv_HandleSendDialog(GameSrv *srv, uint32_t player_id, GameSrv_SendDialog *msg);
int  GameSrv_HandleQuestRequestInfos(GameSrv *srv, uint32_t player_id, GameSrv_QuestRequestInfos *msg);
// A move of the player stops its walk to the NPC it talked to.
void GameSrv_CancelInteraction(GmPlayer *player);
void GameSrv_UpdateInteractions(GameSrv *srv);
// The player walks to the agent and acts on it once it's there.
void GameSrv_WalkToInteract(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *player_agent, GmAgent *agent, GmInteractKind kind);
// Runs the story's `on_item` hooks of the event. `agent_idx` is the chest's
// index in population.agents (-1 for the other events).
void GameSrv_RunStoryItemEvent(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmStoryItemEvent event, uint32_t model_id, int32_t agent_idx);
// Runs the story's `on_death` hooks of the event for the mob the player's
// party killed.
void GameSrv_RunStoryDeathEvent(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmStoryDeathEvent event, const GmAgent *mob);
// Runs the steps of the players' scripts that are due.
void GameSrv_UpdateStoryScripts(GameSrv *srv);
// True when a quest stage opened the map object in this instance.
bool GameSrv_IsMapObjectOpen(GameSrv *srv, uint16_t object_id);
// The `/quest` chat command. False when the arguments aren't understood.
bool GameSrv_HandleQuestCommand(GameSrv *srv, uint16_t player_id, slice_uint16_t args);
void GameSrv_LearnSkill(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t skill_id, uint32_t slot, uint32_t profession);
void GameSrv_WalkAgentTo(GameSrv *srv, GmAgent *agent, GmPos dest, bool exact_plane);
