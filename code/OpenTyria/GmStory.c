#pragma once

// ---------------------------------------------------------------------------
// Looking up the story (see GmStory.h).

const GmQuestDef* GmStory_FindQuest(const GmStory *story, uint32_t quest_id)
{
    for (uint32_t idx = 0; story != NULL && idx < story->n_quests; ++idx) {
        if (story->quests[idx].quest_id == quest_id) {
            return &story->quests[idx];
        }
    }
    return NULL;
}

const GmObjectiveDef* GmStory_FindObjective(const GmStory *story, uint32_t objective_id)
{
    for (uint32_t idx = 0; story != NULL && idx < story->n_objectives; ++idx) {
        if (story->objectives[idx].id == objective_id) {
            return &story->objectives[idx];
        }
    }
    return NULL;
}

const GmStoryNpc* GmStory_FindNpc(const GmStory *story, uint32_t npc_id)
{
    return GmStory_FindAgentNpc(story, npc_id, -1);
}

const GmStoryNpc* GmStory_FindAgentNpc(const GmStory *story, uint32_t npc_id, int32_t agent_idx)
{
    const GmStoryNpc *found = NULL;
    for (uint32_t idx = 0; story != NULL && idx < story->n_npcs; ++idx) {
        const GmStoryNpc *npc = &story->npcs[idx];
        if (npc->npc_id != npc_id) {
            continue;
        }
        if (agent_idx >= 0 && npc->agent == agent_idx) {
            return npc;
        }
        if (npc->agent < 0 && found == NULL) {
            found = npc;
        }
    }
    return found;
}

GmQuestState GmStory_QuestState(const GmQuestEntry *log, uint32_t quest_id, const GmQuestEntry **entry)
{
    for (size_t idx = 0; idx < stbds_arrlenu(log); ++idx) {
        if (log[idx].quest_id == quest_id) {
            if (entry != NULL) {
                *entry = &log[idx];
            }
            return log[idx].completed ? GmQuestState_Completed : GmQuestState_Active;
        }
    }
    if (entry != NULL) {
        *entry = NULL;
    }
    return GmQuestState_Absent;
}

bool GmStory_CondsHold(const GmStoryCond *when, uint32_t n_when, const GmQuestEntry *log, uint64_t flags)
{
    for (uint32_t idx = 0; idx < n_when; ++idx) {
        const GmStoryCond *cond = &when[idx];
        if (cond->flag >= 0) {
            if (((flags >> cond->flag) & 1) != (cond->flag_set ? 1u : 0u)) {
                return false;
            }
            continue;
        }
        const GmQuestEntry *entry;
        if (GmStory_QuestState(log, cond->quest_id, &entry) != cond->state) {
            return false;
        }
        if (cond->state == GmQuestState_Active) {
            if (cond->stage >= 0 && entry->stage != (uint32_t)cond->stage) {
                return false;
            }
            if (entry->stage < (uint32_t)cond->min_stage) {
                return false;
            }
        }
    }
    return true;
}

uint32_t GmStory_NpcMarker(const GmStoryNpc *npc, const GmQuestEntry *log, uint64_t flags)
{
    for (uint32_t idx = 0; idx < npc->n_markers; ++idx) {
        if (GmStory_CondsHold(npc->markers[idx].when, npc->markers[idx].n_when, log, flags)) {
            return npc->markers[idx].marker;
        }
    }
    return 0;
}

const GmStoryDialog* GmStory_FindDialog(const GmStoryNpc *npc, uint32_t dialog_id, const GmQuestEntry *log, uint64_t flags)
{
    for (uint32_t idx = 0; npc != NULL && idx < npc->n_dialogs; ++idx) {
        const GmStoryDialog *dialog = &npc->dialogs[idx];
        if (dialog->dialog_id == dialog_id && GmStory_CondsHold(dialog->when, dialog->n_when, log, flags)) {
            return dialog;
        }
    }
    return NULL;
}

void GmStory_QuestAtStage(const GmQuestDef *quest, uint32_t stage, GmQuestMarker *marker, GmStoryText *description, GmStoryText *objectives)
{
    *marker = quest->marker;
    *description = quest->description;
    *objectives = quest->objectives;
    // `stages[0]` is stage 1. Stage 0 is the quest as it's added.
    for (uint32_t idx = 0; idx < quest->n_stages && idx < stage; ++idx) {
        const GmQuestStage *def = &quest->stages[idx];
        if (def->has_marker) {
            *marker = def->marker;
        }
        if (def->description.len != 0) {
            *description = def->description;
        }
        if (def->objectives.len != 0) {
            *objectives = def->objectives;
        }
    }
}

// ---------------------------------------------------------------------------
// The server side.

// The official servers open the dialog once the player is about this close to
// the NPC. Measured on 490 from the time between AGENT_UPDATE_DESTINATION and
// DIALOG_BODY (75 to 85 units).
#define GM_INTERACT_RANGE 100.f

// The id of the NPC (as in NPC_UPDATE_PROPERTIES) of an agent of the map or 0.
static uint32_t GameSrv_AgentNpcId(const GmAgent *agent)
{
    if (agent->map_agent == NULL || (agent->model_id & CHAR_CLASS_MONSTER_BASE) == 0) {
        return 0;
    }
    return agent->model_id & ~CHAR_CLASS_MONSTER_BASE;
}

static const GmStory* GameSrv_Story(GameSrv *srv)
{
    if (srv->map_manifest == NULL || !srv->map_manifest->has_story) {
        return NULL;
    }
    return &srv->map_manifest->story;
}

// The index in population.agents of an agent of the map or -1.
static int32_t GameSrv_AgentPopulationIndex(GameSrv *srv, const GmAgent *agent)
{
    const GmMapPopulation *population = srv->map_static_config != NULL ? srv->map_static_config->population : NULL;
    if (population == NULL || agent->map_agent == NULL ||
        agent->map_agent < population->agents || population->agents + population->n_agents <= agent->map_agent)
    {
        return -1;
    }
    return (int32_t)(agent->map_agent - population->agents);
}

// The agent created from `population.agents[agent_idx]` or NULL.
static GmAgent* GameSrv_PopulationAgent(GameSrv *srv, int32_t agent_idx)
{
    const GmMapPopulation *population = srv->map_static_config != NULL ? srv->map_static_config->population : NULL;
    if (population == NULL || agent_idx < 0 || population->n_agents <= (size_t)agent_idx) {
        return NULL;
    }
    for (size_t idx = 1; idx < srv->agents.size; ++idx) {
        GmAgent *agent = &srv->agents.buffer[idx];
        if (agent->agent_id == idx && agent->map_agent == &population->agents[agent_idx]) {
            return agent;
        }
    }
    return NULL;
}

static const GmStoryNpc* GameSrv_AgentStoryNpc(GameSrv *srv, const GmAgent *agent)
{
    uint32_t npc_id = GameSrv_AgentNpcId(agent);
    return npc_id != 0 ? GmStory_FindAgentNpc(GameSrv_Story(srv), npc_id, GameSrv_AgentPopulationIndex(srv, agent)) : NULL;
}

// The quest from the manifest of `map_id`. The manifests of the other maps are
// loaded once and kept for the server's life.
static const GmQuestDef* GameSrv_GetQuestDef(GameSrv *srv, uint16_t map_id, uint32_t quest_id)
{
    if (srv->map_manifest != NULL && (uint16_t)srv->map_manifest->config.map_id == map_id) {
        return GmStory_FindQuest(GameSrv_Story(srv), quest_id);
    }
    for (size_t idx = 0; idx < stbds_arrlenu(srv->quest_manifests); ++idx) {
        GmMapManifest *manifest = srv->quest_manifests[idx];
        if ((uint16_t)manifest->config.map_id == map_id) {
            return manifest->has_story ? GmStory_FindQuest(&manifest->story, quest_id) : NULL;
        }
    }
    GmMapManifest *manifest;
    if (GmMapManifest_Load(map_id, &manifest) != 0) {
        log_warn("No manifest for map %" PRIu16 " which has quest %" PRIu32, map_id, quest_id);
        return NULL;
    }
    stbds_arrput(srv->quest_manifests, manifest);
    return manifest->has_story ? GmStory_FindQuest(&manifest->story, quest_id) : NULL;
}

static uint32_t GameSrv_PutStoryText(uint16_t *dst, size_t max, GmStoryText text, const GmPlayer *player)
{
    return (uint32_t)GameSrv_PutPlayerName(dst, max, text.text, text.len, player);
}

// A marker's position is only sent to the clients on its map. The others get
// (inf, inf) and the map id.
static Vec2f GameSrv_MarkerPos(GameSrv *srv, const GmQuestMarker *marker)
{
    if (marker->map_id != srv->district.map_id) {
        return (Vec2f) {INFINITY, INFINITY};
    }
    // Where the agent was at the last world tick (the `stop` before the
    // stage of 490 ticks).
    GmAgent *agent;
    if (marker->has_agent && (agent = GameSrv_PopulationAgent(srv, (int32_t)marker->agent)) != NULL) {
        return agent->position.v2;
    }
    return marker->pos;
}

static void GameSrv_SendQuestMarkerMsg(GameSrv *srv, GameConnection *conn, uint16_t header, uint32_t quest_id, const GmQuestMarker *marker)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, header);
    GameSrv_QuestMarker *msg = &buffer->quest_marker;
    msg->quest_id = quest_id;
    msg->marker = GameSrv_MarkerPos(srv, marker);
    msg->marker_plane = marker->plane;
    msg->marker_map_id = marker->map_id;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

static void GameSrv_SendQuestDescription(GameSrv *srv, GameConnection *conn, GmPlayer *player, const GmQuestDef *quest, uint32_t stage)
{
    GmQuestMarker marker;
    GmStoryText description, objectives;
    GmStory_QuestAtStage(quest, stage, &marker, &description, &objectives);

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_QUEST_DESCRIPTION);
    GameSrv_QuestDescription *msg = &buffer->quest_description;
    msg->quest_id = quest->quest_id;
    msg->n_description = GameSrv_PutStoryText(msg->description, ARRAY_SIZE(msg->description), description, player);
    msg->n_objectives = GameSrv_PutStoryText(msg->objectives, ARRAY_SIZE(msg->objectives), objectives, player);
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

static void GameSrv_SaveQuest(GameSrv *srv, GmPlayer *player, const GmQuestEntry *entry)
{
    if (Db_SetCharacterQuest(&srv->database, player->char_id, entry) != 0) {
        log_error("Couldn't save quest %" PRIu32 " of player %" PRIu16, entry->quest_id, player->player_id);
    }
}

static GmObjectiveEntry* GameSrv_FindObjectiveEntry(GmPlayer *player, uint32_t objective_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(player->objectives); ++idx) {
        if (player->objectives[idx].objective_id == objective_id) {
            return &player->objectives[idx];
        }
    }
    return NULL;
}

static void GameSrv_SaveObjective(GameSrv *srv, GmPlayer *player, const GmObjectiveEntry *entry)
{
    if (Db_SetCharacterObjective(&srv->database, player->char_id, cast_u16(srv->district.map_id), entry) != 0) {
        log_error("Couldn't save objective %" PRIu32 " of player %" PRIu16, entry->objective_id, player->player_id);
    }
}

bool GameSrv_IsMapObjectOpen(GameSrv *srv, uint16_t object_id)
{
    for (size_t idx = 0; idx < stbds_arrlenu(srv->open_map_objects); ++idx) {
        if (srv->open_map_objects[idx] == object_id) {
            return true;
        }
    }
    return false;
}

// Opens the doors of the stages up to `stage` of a quest of this map. On 490
// the official servers send MANIPULATE_MAP_OBJECT [id, 16, 2] then
// MANIPULATE_MAP_OBJECT2 [id, 0, 1] one second later to everyone in the
// instance. They're sent together here. `send` is false when a player enters
// the map: the doors are then sent open with the map objects.
static void GameSrv_OpenMapObject(GameSrv *srv, uint16_t object_id, bool send)
{
    if (GameSrv_IsMapObjectOpen(srv, object_id)) {
        return;
    }
    stbds_arrput(srv->open_map_objects, object_id);
    const GmMapConfig *config = srv->map_static_config;
    for (uint32_t idx = 0; config != NULL && idx < config->n_doors; ++idx) {
        if (config->doors[idx].map_object == object_id) {
            PathSetPlaneBlocked(&srv->map_context.path, config->doors[idx].plane, false);
        }
    }
    if (!send) {
        return;
    }
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 270);
    GameSrv_ManipulateMapObject *msg = &buffer->manipulate_map_object;
    msg->object_id = object_id;
    msg->value1 = 16;
    msg->value2 = 2;
    GameSrv_BroadcastMessage(srv, buffer, sizeof(*msg));

    buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 273);
    GameSrv_ManipulateMapObject2 *msg2 = &buffer->manipulate_map_object2;
    msg2->object_id = object_id;
    msg2->value1 = 0;
    msg2->value2 = 1;
    GameSrv_BroadcastMessage(srv, buffer, sizeof(*msg2));
}

static void GameSrv_OpenQuestMapObjects(GameSrv *srv, const GmQuestDef *quest, uint32_t stage, bool send)
{
    // `stages[0]` is stage 1.
    for (uint32_t idx = 0; idx < quest->n_stages && idx < stage; ++idx) {
        const GmQuestStage *def = &quest->stages[idx];
        for (uint32_t open_idx = 0; open_idx < def->n_open; ++open_idx) {
            GameSrv_OpenMapObject(srv, def->open[open_idx], send);
        }
    }
}

// Only the quests of this map's story open its doors.
static bool GameSrv_IsQuestOfMap(GameSrv *srv, const GmQuestEntry *entry)
{
    return srv->map_manifest != NULL && (uint16_t)srv->map_manifest->config.map_id == entry->map_id;
}

// The active quests of this map with `restart_on_enter` leave the quest log
// and the map's objectives start over. Their doors stay closed and their
// giver gives them again. They're kept in `restarted_quests` until they're
// sent with the quest log and removed (GameSrv_SendRestartedQuests).
static void GameSrv_RestartQuests(GameSrv *srv, GmPlayer *player)
{
    stbds_arrsetlen(player->restarted_quests, 0);
    for (size_t idx = 0; idx < stbds_arrlenu(player->quests);) {
        const GmQuestEntry *entry = &player->quests[idx];
        const GmQuestDef *quest;
        if (entry->completed || !GameSrv_IsQuestOfMap(srv, entry) ||
            (quest = GameSrv_GetQuestDef(srv, entry->map_id, entry->quest_id)) == NULL || !quest->restart_on_enter)
        {
            ++idx;
            continue;
        }
        log_info("Quest %" PRIu32 " of player %" PRIu16 " starts over", entry->quest_id, player->player_id);
        if (Db_DeleteCharacterQuest(&srv->database, player->char_id, entry->quest_id) != 0) {
            log_error("Couldn't remove quest %" PRIu32 " of player %" PRIu16, entry->quest_id, player->player_id);
        }
        stbds_arrput(player->restarted_quests, *entry);
        stbds_arrdel(player->quests, idx);
    }
    if (stbds_arrlenu(player->restarted_quests) == 0) {
        return;
    }
    if (Db_DeleteCharacterObjectives(&srv->database, player->char_id, cast_u16(srv->district.map_id)) != 0) {
        log_error("Couldn't remove the objectives of player %" PRIu16, player->player_id);
    }
    stbds_arrsetlen(player->objectives, 0);
}

void GameSrv_LoadPlayerStory(GameSrv *srv, GmPlayer *player)
{
    if (uuid_is_null(&player->char_id)) {
        return;
    }
    if (Db_GetCharacterQuests(&srv->database, player->char_id, &player->quests) != 0) {
        log_error("Couldn't load the quests of player %" PRIu16, player->player_id);
    }
    if (Db_GetCharacterObjectives(&srv->database, player->char_id, cast_u16(srv->district.map_id), &player->objectives) != 0) {
        log_error("Couldn't load the objectives of player %" PRIu16, player->player_id);
    }
    GameSrv_RestartQuests(srv, player);

    // The doors of the stages the player is past are open when the map
    // objects are sent.
    for (size_t idx = 0; idx < stbds_arrlenu(player->quests); ++idx) {
        const GmQuestEntry *entry = &player->quests[idx];
        const GmQuestDef *quest;
        if (GameSrv_IsQuestOfMap(srv, entry) &&
            (quest = GameSrv_GetQuestDef(srv, entry->map_id, entry->quest_id)) != NULL)
        {
            GameSrv_OpenQuestMapObjects(srv, quest, entry->completed ? quest->n_stages : entry->stage, false);
        }
    }
}

// QUEST_GENERAL_INFO of every active quest. The official servers send it
// after the items when a map loads.
static void GameSrv_SendQuestGeneralInfosOf(GameSrv *srv, GameConnection *conn, GmPlayer *player, const GmQuestEntry *entries)
{
    for (size_t idx = 0; idx < stbds_arrlenu(entries); ++idx) {
        const GmQuestEntry *entry = &entries[idx];
        const GmQuestDef *quest;
        if (entry->completed || (quest = GameSrv_GetQuestDef(srv, entry->map_id, entry->quest_id)) == NULL) {
            continue;
        }
        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_QUEST_GENERAL_INFO);
        GameSrv_QuestGeneralInfo *msg = &buffer->quest_general_info;
        msg->quest_id = quest->quest_id;
        msg->flags = quest->log_flags;
        msg->n_category = GameSrv_PutStoryText(msg->category, ARRAY_SIZE(msg->category), quest->category, player);
        msg->n_name = GameSrv_PutStoryText(msg->name, ARRAY_SIZE(msg->name), quest->name, player);
        msg->n_giver = GameSrv_PutStoryText(msg->giver, ARRAY_SIZE(msg->giver), quest->giver, player);
        msg->map_id = quest->map_id;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }
}

// The quests that start over are in the quest log the client gets too.
void GameSrv_SendQuestGeneralInfos(GameSrv *srv, GameConnection *conn, GmPlayer *player)
{
    GameSrv_SendQuestGeneralInfosOf(srv, conn, player, player->quests);
    GameSrv_SendQuestGeneralInfosOf(srv, conn, player, player->restarted_quests);
}

// QUEST_ADD_MARKER of every active quest. The official servers send it after
// WORLD_UPDATE_LOAD_TIME and the client then asks for the descriptions.
static void GameSrv_SendQuestMarkersOf(GameSrv *srv, GameConnection *conn, const GmQuestEntry *entries)
{
    for (size_t idx = 0; idx < stbds_arrlenu(entries); ++idx) {
        const GmQuestEntry *entry = &entries[idx];
        const GmQuestDef *quest;
        if (entry->completed || (quest = GameSrv_GetQuestDef(srv, entry->map_id, entry->quest_id)) == NULL) {
            continue;
        }
        GmQuestMarker marker;
        GmStoryText description, objectives;
        GmStory_QuestAtStage(quest, entry->stage, &marker, &description, &objectives);
        GameSrv_SendQuestMarkerMsg(srv, conn, GAME_SMSG_QUEST_ADD_MARKER, quest->quest_id, &marker);
    }
}

void GameSrv_SendQuestMarkers(GameSrv *srv, GameConnection *conn, GmPlayer *player)
{
    GameSrv_SendQuestMarkersOf(srv, conn, player->quests);
    GameSrv_SendQuestMarkersOf(srv, conn, player->restarted_quests);
}

// On 490 the official servers sent QUEST_REMOVE after the player's
// WORLD_UPDATE_CONTROLLED_AGENT and before the party at 05:53:45.687.
void GameSrv_SendRestartedQuests(GameSrv *srv, GameConnection *conn, GmPlayer *player)
{
    for (size_t idx = 0; idx < stbds_arrlenu(player->restarted_quests); ++idx) {
        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_QUEST_REMOVE);
        GameSrv_QuestRemove *msg = &buffer->quest_remove;
        msg->quest_id = player->restarted_quests[idx].quest_id;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }
    stbds_arrsetlen(player->restarted_quests, 0);
}

static void GameSrv_SendObjectiveAdd(GameSrv *srv, GameConnection *conn, GmPlayer *player, const GmObjectiveDef *objective, bool infobox)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MISSION_OBJECTIVE_ADD);
    GameSrv_MissionObjectiveAdd *msg = &buffer->mission_objective_add;
    msg->objective_id = objective->id;
    msg->type = objective->type;
    msg->n_text = GameSrv_PutStoryText(msg->text, ARRAY_SIZE(msg->text), objective->text, player);
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));

    if (infobox) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MISSION_INFOBOX_ADD);
        GameSrv_MissionInfoboxAdd *box = &buffer->mission_infobox_add;
        box->n_text = GameSrv_PutStoryText(box->text, ARRAY_SIZE(box->text), objective->text, player);
        box->flags = objective->infobox;
        GameConnection_SendMessage(conn, buffer, sizeof(*box));
    }
}

static void GameSrv_SendObjectiveComplete(GameSrv *srv, GameConnection *conn, uint32_t objective_id)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MISSION_OBJECTIVE_COMPLETE);
    GameSrv_MissionObjectiveComplete *msg = &buffer->mission_objective_complete;
    msg->objective_id = objective_id;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

static void GameSrv_SendMissionStreamStart(GameSrv *srv, GameConnection *conn)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MISSION_STREAM_START);
    GameConnection_SendMessage(conn, buffer, sizeof(buffer->mission_stream_start));
}

static void GameSrv_RunStoryActions(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *self, const GmStoryAction *actions, uint32_t count);

// MISSION_STREAM_START and the objectives of an explorable map before
// INSTANCE_LOAD_FINISH (the official servers send it on 490, 514 and 556 and
// not on the outpost 544). The first entry runs the story's `on_enter`. The
// next ones send the objectives again as the character left them. The
// official servers weren't recorded for that.
void GameSrv_SendMissionObjectives(GameSrv *srv, GameConnection *conn, GmPlayer *player)
{
    if (!srv->map_static_config->is_explorable) {
        return;
    }
    GameSrv_SendMissionStreamStart(srv, conn);

    const GmStory *story = GameSrv_Story(srv);
    if (story == NULL) {
        return;
    }
    if (stbds_arrlenu(player->objectives) == 0) {
        GameSrv_RunStoryActions(srv, conn, player, NULL, story->on_enter, story->n_on_enter);
        return;
    }
    for (size_t idx = 0; idx < stbds_arrlenu(player->objectives); ++idx) {
        const GmObjectiveEntry *entry = &player->objectives[idx];
        const GmObjectiveDef *objective = GmStory_FindObjective(story, entry->objective_id);
        if (objective == NULL) {
            continue;
        }
        GameSrv_SendObjectiveAdd(srv, conn, player, objective, false);
        if (entry->completed) {
            GameSrv_SendObjectiveComplete(srv, conn, objective->id);
        }
    }
}

// A server line of the chat: CHAT_MESSAGE_CORE then CHAT_MESSAGE_SERVER
// [player number, 10] like the official servers.
static void GameSrv_SendStoryChat(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmStoryText text)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_CHAT_MESSAGE_CORE);
    GameSrv_ChatMessageCore *core = &buffer->chat_message_core;
    core->msg_len = GameSrv_PutStoryText(core->msg_buf, ARRAY_SIZE(core->msg_buf), text, player);
    GameConnection_SendMessage(conn, buffer, sizeof(*core));

    buffer = GameSrv_BuildMsg(srv, GAME_SMSG_CHAT_MESSAGE_SERVER);
    GameSrv_ChatMessageServer *server = &buffer->chat_message_server;
    server->some_id = player->player_id;
    server->channel = Channel_Global;
    GameConnection_SendMessage(conn, buffer, sizeof(*server));
}

static void GameSrv_ActionQuestAdd(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t quest_id)
{
    const GmQuestDef *quest = GmStory_FindQuest(GameSrv_Story(srv), quest_id);
    if (quest == NULL || GmStory_QuestState(player->quests, quest_id, NULL) != GmQuestState_Absent) {
        return;
    }
    GmQuestEntry entry = {0};
    entry.quest_id = quest_id;
    entry.map_id = cast_u16(srv->district.map_id);
    stbds_arrput(player->quests, entry);
    GameSrv_SaveQuest(srv, player, &entry);

    GmQuestMarker marker;
    GmStoryText description, objectives;
    GmStory_QuestAtStage(quest, 0, &marker, &description, &objectives);

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_QUEST_ADD);
    GameSrv_QuestAdd *msg = &buffer->quest_add;
    msg->quest_id = quest_id;
    msg->marker = GameSrv_MarkerPos(srv, &marker);
    msg->marker_plane = marker.plane;
    msg->marker_map_id = marker.map_id;
    msg->flags = quest->flags;
    msg->n_category = GameSrv_PutStoryText(msg->category, ARRAY_SIZE(msg->category), quest->category, player);
    msg->n_name = GameSrv_PutStoryText(msg->name, ARRAY_SIZE(msg->name), quest->name, player);
    msg->n_giver = GameSrv_PutStoryText(msg->giver, ARRAY_SIZE(msg->giver), quest->giver, player);
    msg->map_id = quest->map_id;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

// The quest may be one of another map (676 of 490 seen on 544).
static GmQuestEntry* GameSrv_ActiveQuest(GameSrv *srv, GmPlayer *player, uint32_t quest_id, const GmQuestDef **quest)
{
    const GmQuestEntry *found;
    if (GmStory_QuestState(player->quests, quest_id, &found) != GmQuestState_Active) {
        return NULL;
    }
    GmQuestEntry *entry = &player->quests[found - player->quests];
    if ((*quest = GameSrv_GetQuestDef(srv, entry->map_id, quest_id)) == NULL) {
        return NULL;
    }
    return entry;
}

static void GameSrv_ActionQuestStage(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t quest_id, uint32_t stage)
{
    const GmQuestDef *quest;
    GmQuestEntry *entry = GameSrv_ActiveQuest(srv, player, quest_id, &quest);
    if (entry == NULL || stage == 0 || quest->n_stages < stage) {
        log_warn("Player %" PRIu16 " can't go to stage %" PRIu32 " of quest %" PRIu32, player->player_id, stage, quest_id);
        return;
    }
    entry->stage = stage;
    GameSrv_SaveQuest(srv, player, entry);
    // `/quest` can skip stages so the doors of every stage up to it open.
    if (GameSrv_IsQuestOfMap(srv, entry)) {
        GameSrv_OpenQuestMapObjects(srv, quest, stage, true);
    }

    // `stages[0]` is stage 1. Stage 0 is the quest as it's added.
    const GmQuestStage *def = &quest->stages[stage - 1];
    GmQuestMarker marker;
    GmStoryText description, objectives;
    GmStory_QuestAtStage(quest, stage, &marker, &description, &objectives);

    if (def->chat.len != 0) {
        GameSrv_SendStoryChat(srv, conn, player, def->chat);
    }
    if (def->complete) {
        GameSrv_SendQuestMarkerMsg(srv, conn, GAME_SMSG_MASK | 77, quest_id, &marker);
        GameSrv_SendQuestDescription(srv, conn, player, quest, stage);
        return;
    }
    if (def->name.len != 0) {
        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_QUEST_UPDATE_NAME);
        GameSrv_QuestUpdateName *msg = &buffer->quest_update_name;
        msg->quest_id = quest_id;
        msg->n_name = GameSrv_PutStoryText(msg->name, ARRAY_SIZE(msg->name), def->name, player);
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }
    if (def->has_marker) {
        GameSrv_SendQuestMarkerMsg(srv, conn, GAME_SMSG_QUEST_UPDATE_MARKER, quest_id, &marker);
    }
}

static void GameSrv_ActionQuestComplete(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t quest_id)
{
    const GmQuestDef *quest;
    GmQuestEntry *entry = GameSrv_ActiveQuest(srv, player, quest_id, &quest);
    if (entry == NULL) {
        log_warn("Player %" PRIu16 " can't complete quest %" PRIu32 " it doesn't have", player->player_id, quest_id);
        return;
    }
    entry->completed = true;
    GameSrv_SaveQuest(srv, player, entry);
    if (GameSrv_IsQuestOfMap(srv, entry)) {
        GameSrv_OpenQuestMapObjects(srv, quest, quest->n_stages, true);
    }

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_QUEST_REMOVE);
    GameSrv_QuestRemove *msg = &buffer->quest_remove;
    msg->quest_id = quest_id;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

static void GameSrv_ActionObjectiveAdd(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t objective_id)
{
    const GmObjectiveDef *objective = GmStory_FindObjective(GameSrv_Story(srv), objective_id);
    if (objective == NULL || GameSrv_FindObjectiveEntry(player, objective_id) != NULL) {
        return;
    }
    GmObjectiveEntry entry = {objective_id, false};
    stbds_arrput(player->objectives, entry);
    GameSrv_SaveObjective(srv, player, &entry);
    GameSrv_SendObjectiveAdd(srv, conn, player, objective, true);
}

static void GameSrv_ActionObjectiveComplete(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t objective_id)
{
    GmObjectiveEntry *entry = GameSrv_FindObjectiveEntry(player, objective_id);
    if (entry == NULL || entry->completed) {
        return;
    }
    entry->completed = true;
    GameSrv_SaveObjective(srv, player, entry);
    GameSrv_SendObjectiveComplete(srv, conn, objective_id);
}

static void GameSrv_ActionShowMap(GameSrv *srv, GameConnection *conn, uint32_t map_id)
{
    GameSrv_SendMapUpdateCurrent(srv, conn, map_id);

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 434);
    GameSrv_Unk434 *msg = &buffer->unk434;
    msg->map_id = cast_u16(map_id);
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

static void GameSrv_RunAgentAction(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *self, const GmStoryAction *action);
static void GameSrv_ActionFlag(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *self, uint32_t flag, bool set);
static void GameSrv_StartStoryScript(GameSrv *srv, GmPlayer *player, uint32_t script_idx);
static void GameSrv_QueueHint(GameSrv *srv, GameConnection *conn, GmPlayer *player, const GmStoryHint *hint);
static void GameSrv_QuestStageMarkers(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *self, uint32_t quest_id, uint32_t stage);

// `self` is the NPC of the dialog or NULL.
static void GameSrv_RunStoryActions(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *self, const GmStoryAction *actions, uint32_t count)
{
    for (uint32_t idx = 0; idx < count; ++idx) {
        const GmStoryAction *action = &actions[idx];
        switch (action->type) {
        case GmStoryAction_MissionStreamStart:
            GameSrv_SendMissionStreamStart(srv, conn);
            break;
        case GmStoryAction_ObjectiveAdd:
            GameSrv_ActionObjectiveAdd(srv, conn, player, action->id);
            break;
        case GmStoryAction_ObjectiveComplete:
            GameSrv_ActionObjectiveComplete(srv, conn, player, action->id);
            break;
        case GmStoryAction_QuestAdd:
            GameSrv_ActionQuestAdd(srv, conn, player, action->id);
            break;
        case GmStoryAction_QuestStage:
            GameSrv_QuestStageMarkers(srv, conn, player, self, action->id, action->stage);
            break;
        case GmStoryAction_QuestComplete:
            GameSrv_ActionQuestComplete(srv, conn, player, action->id);
            break;
        case GmStoryAction_QuestReward:
            GameSrv_GiveQuestReward(srv, conn, player, action->id, action->value);
            break;
        case GmStoryAction_Chat:
            GameSrv_SendStoryChat(srv, conn, player, action->text);
            break;
        case GmStoryAction_ShowMap:
            GameSrv_ActionShowMap(srv, conn, action->id);
            break;
        case GmStoryAction_Transfer:
            player->transfer_map_id = cast_u16(action->id);
            break;
        case GmStoryAction_Open:
            GameSrv_OpenMapObject(srv, cast_u16(action->id), true);
            break;
        case GmStoryAction_Script:
            GameSrv_StartStoryScript(srv, player, action->id);
            break;
        case GmStoryAction_FlagSet:
        case GmStoryAction_FlagClear:
            GameSrv_ActionFlag(srv, conn, player, self, action->id, action->type == GmStoryAction_FlagSet);
            break;
        case GmStoryAction_Hint:
            GameSrv_QueueHint(srv, conn, player, action->hint);
            break;
        case GmStoryAction_KillPlayer: {
            GmAgent *player_agent = GameSrv_GetAgent(srv, player->agent_id);
            if (player_agent != NULL && !player_agent->is_dead) {
                GameSrv_KillAgent(srv, player_agent, NULL);
            }
            break;
        }
        case GmStoryAction_Skill:
            GameSrv_LearnSkill(srv, conn, player, action->id, action->stage, action->profession);
            break;
        case GmStoryAction_Unk146: {
            GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 146);
            GameSrv_Unk146 *msg = &buffer->unk146;
            msg->h0002 = action->id;
            msg->h0006 = action->value;
            msg->h000A = (uint16_t)action->stage;
            GameConnection_SendMessage(conn, buffer, sizeof(*msg));
            break;
        }
        default:
            GameSrv_RunAgentAction(srv, conn, player, self, action);
            break;
        }
    }
}

// The action `skill`: like Kormir's lesson on 490 (03:22:11.084) each skill
// gets SKILL_WINDOW_COUNT [skill, 1], SKILLBAR_UPDATE_SKILL [player, slot,
// skill, 0] and message 28 [skill, 0].
void GameSrv_LearnSkill(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t skill_id, uint32_t slot, uint32_t profession)
{
    DbCharacter *ch = &player->character;
    uint32_t primary = ch->primary_profession != 0 ? ch->primary_profession : (uint32_t)player->primary_profession;
    if ((profession != 0 && profession != primary) || 8 <= slot || 4096 <= skill_id) {
        return;
    }
    uint32_t *bar[] = {&ch->skill1, &ch->skill2, &ch->skill3, &ch->skill4, &ch->skill5, &ch->skill6, &ch->skill7, &ch->skill8};
    *bar[slot] = skill_id;
    bitmap_set_bit(ch->unlocked_skills, (int)skill_id);

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_SKILL_WINDOW_COUNT);
    buffer->skill_window_count.skill_id = (uint16_t)skill_id;
    buffer->skill_window_count.count = 1;
    GameConnection_SendMessage(conn, buffer, sizeof(buffer->skill_window_count));
    buffer = GameSrv_BuildMsg(srv, GAME_SMSG_SKILLBAR_UPDATE_SKILL);
    buffer->skillbar_update_skill.agent_id = player->agent_id;
    buffer->skillbar_update_skill.slot = (uint8_t)slot;
    buffer->skillbar_update_skill.skill_id = (uint16_t)skill_id;
    GameConnection_SendMessage(conn, buffer, sizeof(buffer->skillbar_update_skill));
    buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 28);
    buffer->unk28.skill_id = (uint16_t)skill_id;
    GameConnection_SendMessage(conn, buffer, sizeof(buffer->unk28));

    if (!uuid_is_null(&player->char_id) && Db_UpdateCharacterSkills(&srv->database, player->account_id, player->char_id, ch) != 0) {
        log_error("Failed to save the skills of player %u", (unsigned)player->player_id);
    }
}

// Property 11 with the marker or property 12 with 0 when the NPC has none.
static void GameSrv_SendMarkerProp(GameSrv *srv, GameConnection *conn, uint32_t agent_id, uint32_t marker)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_INT);
    GameSrv_UpdateAgentIntProperty *msg = &buffer->update_agent_int_property;
    msg->prop_id = marker != 0 ? 11 : 12;
    msg->agent_id = agent_id;
    msg->value = marker;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

bool GameSrv_HasStoryMarker(GameSrv *srv, const GmAgent *agent)
{
    const GmStoryNpc *npc = GameSrv_AgentStoryNpc(srv, agent);
    return npc != NULL && npc->n_markers != 0;
}

// The marker of an agent the client is sent (see GameSrv_SendMapAgent). The
// official servers send only a marker that's set.
void GameSrv_SendAgentStoryMarker(GameSrv *srv, GameConnection *conn, GmPlayer *player, const GmAgent *agent)
{
    const GmStoryNpc *npc = GameSrv_AgentStoryNpc(srv, agent);
    uint32_t marker = npc != NULL ? GmStory_NpcMarker(npc, player->quests, player->story_flags) : 0;
    if (marker != 0) {
        GameSrv_SendMarkerProp(srv, conn, agent->agent_id, marker);
    }
}

typedef struct GmMarkerSnapshot {
    uint32_t agent_id;
    uint32_t marker;
} GmMarkerSnapshot;

// The markers of the NPCs the client has but `skip`.
static size_t GameSrv_SnapshotMarkers(GameSrv *srv, GmPlayer *player, uint32_t skip, GmMarkerSnapshot *result, size_t max)
{
    size_t count = 0;
    for (size_t idx = 1; idx < srv->agents.size && count < max; ++idx) {
        GmAgent *agent = &srv->agents.buffer[idx];
        if (agent->agent_id != idx || agent->agent_id == skip ||
            idx >= stbds_arrlenu(player->visible_agents) || !player->visible_agents[idx])
        {
            continue;
        }
        const GmStoryNpc *npc = GameSrv_AgentStoryNpc(srv, agent);
        if (npc != NULL && npc->n_markers != 0) {
            result[count].agent_id = agent->agent_id;
            result[count].marker = GmStory_NpcMarker(npc, player->quests, player->story_flags);
            ++count;
        }
    }
    return count;
}

// The markers of `before` that changed.
static void GameSrv_SendChangedMarkers(GameSrv *srv, GameConnection *conn, GmPlayer *player, const GmMarkerSnapshot *before, size_t n_before)
{
    for (size_t idx = 0; idx < n_before; ++idx) {
        GmAgent *agent = GameSrv_GetAgent(srv, before[idx].agent_id);
        const GmStoryNpc *npc = agent != NULL ? GameSrv_AgentStoryNpc(srv, agent) : NULL;
        uint32_t marker = npc != NULL ? GmStory_NpcMarker(npc, player->quests, player->story_flags) : 0;
        if (npc != NULL && marker != before[idx].marker) {
            GameSrv_SendMarkerProp(srv, conn, agent->agent_id, marker);
        }
    }
}

// A flag changes the markers of the NPCs that follow it. In a dialog only
// the NPC's own marker is sent here (the official servers send it first when
// the talk clears marker 3) and GameSrv_RunDialog sends the others.
static void GameSrv_ActionFlag(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *self, uint32_t flag, bool set)
{
    uint64_t bit = (uint64_t)1 << flag;
    if (self != NULL) {
        const GmStoryNpc *npc = GameSrv_AgentStoryNpc(srv, self);
        uint32_t before = npc != NULL ? GmStory_NpcMarker(npc, player->quests, player->story_flags) : 0;
        player->story_flags = set ? (player->story_flags | bit) : (player->story_flags & ~bit);
        uint32_t after = npc != NULL ? GmStory_NpcMarker(npc, player->quests, player->story_flags) : 0;
        if (npc != NULL && npc->n_markers != 0 && before != after) {
            GameSrv_SendMarkerProp(srv, conn, self->agent_id, after);
        }
        return;
    }

    GmMarkerSnapshot before[64];
    size_t n_before = GameSrv_SnapshotMarkers(srv, player, 0, before, ARRAY_SIZE(before));
    player->story_flags = set ? (player->story_flags | bit) : (player->story_flags & ~bit);
    GameSrv_SendChangedMarkers(srv, conn, player, before, n_before);
}

// A stage of a script or of `on_enter` sends the markers of the NPCs it
// changes after its messages like the official servers (Kormir's 4 after
// message 77 and QUEST_DESCRIPTION when quest 675 reaches stage 4 on 490). A
// dialog sends them itself (GameSrv_RunDialog).
static void GameSrv_QuestStageMarkers(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *self, uint32_t quest_id, uint32_t stage)
{
    if (self != NULL) {
        GameSrv_ActionQuestStage(srv, conn, player, quest_id, stage);
        return;
    }
    GmMarkerSnapshot before[64];
    size_t n_before = GameSrv_SnapshotMarkers(srv, player, 0, before, ARRAY_SIZE(before));
    GameSrv_ActionQuestStage(srv, conn, player, quest_id, stage);
    GameSrv_SendChangedMarkers(srv, conn, player, before, n_before);
}

static void GameSrv_SendHint(GameSrv *srv, GameConnection *conn, const GmStoryHint *hint)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 122);
    GameSrv_Unk122 *msg = &buffer->unk122;
    msg->hint_id = hint->id;
    uint16_t *texts[3] = {msg->text1, msg->text2, msg->text3};
    uint32_t *lens[3] = {&msg->n_text1, &msg->n_text2, &msg->n_text3};
    for (size_t idx = 0; idx < 3; ++idx) {
        uint32_t len = (uint32_t)min_size_t(hint->texts[idx].len, ARRAY_SIZE(msg->text1));
        memcpy(texts[idx], hint->texts[idx].text, len * sizeof(uint16_t));
        *lens[idx] = len;
    }
    memcpy(msg->values, hint->values, sizeof(msg->values));
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

// A hint is sent right away when the last one is GM_STORY_HINT_SPACING_MS
// old and none waits. Otherwise it waits (see GameSrv_UpdateStoryScripts).
static void GameSrv_QueueHint(GameSrv *srv, GameConnection *conn, GmPlayer *player, const GmStoryHint *hint)
{
    if (stbds_arrlenu(player->hint_queue) == 0 &&
        (!player->hint_sent || player->last_hint_ms + GM_STORY_HINT_SPACING_MS <= srv->current_frame_time))
    {
        if (GmStory_CondsHold(hint->when, hint->n_when, player->quests, player->story_flags)) {
            GameSrv_SendHint(srv, conn, hint);
            player->hint_sent = true;
            player->last_hint_ms = srv->current_frame_time;
        }
        return;
    }
    stbds_arrput(player->hint_queue, hint);
}

// The actions of an agent (see GmStory.h).
static void GameSrv_RunAgentAction(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *self, const GmStoryAction *action)
{
    GmAgent *agent = action->agent >= 0 ? GameSrv_PopulationAgent(srv, action->agent) : self;
    if (agent == NULL) {
        log_warn("No agent %" PRId32 " for a story action of player %" PRIu16, action->agent, player->player_id);
        return;
    }
    const GmMapAgent *src = agent->map_agent;
    // The official servers never send these messages for an agent the client
    // doesn't have (out of range of the player) and the client crashes on
    // some of them. The names and the properties come before an agent anyway.
    bool seen = GameSrv_PlayerSeesAgent(srv, player, agent->agent_id);

    GameSrvMsg *buffer;
    switch (action->type) {
    case GmStoryAction_Prop: {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_INT);
        GameSrv_UpdateAgentIntProperty *msg = &buffer->update_agent_int_property;
        msg->prop_id = action->id;
        msg->agent_id = agent->agent_id;
        msg->value = action->value;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
        break;
    }
    case GmStoryAction_Line: {
        if (!seen) {
            break;
        }
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_DISPLAY_DIALOG);
        GameSrv_AgentDisplayDialog *msg = &buffer->agent_display_dialog;
        msg->agent_id = agent->agent_id;
        msg->n_name = src != NULL ? (uint32_t)min_size_t(src->n_name, ARRAY_SIZE(msg->name)) : 0;
        if (msg->n_name != 0) {
            memcpy(msg->name, src->name, msg->n_name * sizeof(uint16_t));
        }
        msg->type = (uint8_t)action->value;
        msg->n_text = GameSrv_PutStoryText(msg->text, ARRAY_SIZE(msg->text), action->text, player);
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
        break;
    }
    case GmStoryAction_Speech: {
        if (!seen) {
            break;
        }
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_SPEECH_BUBBLE);
        GameSrv_AgentSpeechBubble *msg = &buffer->agent_speech_bubble;
        msg->agent_id = agent->agent_id;
        msg->n_text = GameSrv_PutStoryText(msg->text, ARRAY_SIZE(msg->text), action->text, player);
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
        break;
    }
    case GmStoryAction_NpcChat: {
        if (!seen) {
            break;
        }
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_CHAT_MESSAGE_CORE);
        GameSrv_ChatMessageCore *core = &buffer->chat_message_core;
        core->msg_len = GameSrv_PutStoryText(core->msg_buf, ARRAY_SIZE(core->msg_buf), action->text, player);
        GameConnection_SendMessage(conn, buffer, sizeof(*core));

        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_CHAT_MESSAGE_NPC);
        GameSrv_ChatMessageNpc *msg = &buffer->chat_message_npc;
        msg->agent_id = agent->agent_id;
        msg->channel = Channel_Group;
        msg->n_name = src != NULL ? (uint32_t)min_size_t(src->n_name, ARRAY_SIZE(msg->name)) : 0;
        if (msg->n_name != 0) {
            memcpy(msg->name, src->name, msg->n_name * sizeof(uint16_t));
        }
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
        break;
    }
    case GmStoryAction_NpcName: {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_NPC_NAME);
        GameSrv_AgentUpdateNpcName *msg = &buffer->agent_update_npc_name;
        msg->agent_id = agent->agent_id;
        msg->n_name = (uint32_t)min_size_t(action->text.len, ARRAY_SIZE(msg->name));
        memcpy(msg->name, action->text.text, msg->n_name * sizeof(uint16_t));
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
        break;
    }
    case GmStoryAction_Move: {
        GmPos dest = agent->position;
        dest.v2 = action->pos;
        if (0 <= action->plane) {
            dest.plane = (uint16_t)action->plane;
        }
        GameSrv_WalkAgentTo(srv, agent, dest, 0 <= action->plane);
        // An ally comes back here after a fight (see GmCombat.c).
        agent->home = dest;
        break;
    }
    case GmStoryAction_Stop:
        // Like Kormir when the last mob of quest 675 died on 490
        // (03:23:43.052): she stays there until the player talks to her.
        GameSrv_WorldTick(srv);
        GameSrv_CancelAgentMovement(agent);
        agent->home = agent->position;
        if (seen) {
            buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_STOP_MOVING);
            buffer->agent_stop_moving.agent_id = agent->agent_id;
            GameConnection_SendMessage(conn, buffer, sizeof(buffer->agent_stop_moving));
        }
        break;
    case GmStoryAction_Rotate: {
        agent->rotation = action->rotation;
        agent->direction = (Vec2f) {cosf(agent->rotation), sinf(agent->rotation)};
        if (!seen) {
            break;
        }
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_ROTATION);
        GameSrv_UpdateAgentRotation *msg = &buffer->update_agent_rotation;
        msg->agent_id = agent->agent_id;
        msg->rotation = agent->rotation;
        msg->turn_speed = GM_AGENT_TURN_SPEED;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
        break;
    }
    default:
        break;
    }
}

// Starting a script that runs starts it again.
static void GameSrv_StartStoryScript(GameSrv *srv, GmPlayer *player, uint32_t script_idx)
{
    const GmStory *story = GameSrv_Story(srv);
    if (story == NULL || story->n_scripts <= script_idx) {
        return;
    }
    for (size_t idx = 0; idx < stbds_arrlenu(player->story_runs); ++idx) {
        if (player->story_runs[idx].script == script_idx) {
            stbds_arrdel(player->story_runs, idx);
            break;
        }
    }
    const GmStoryScript *script = &story->scripts[script_idx];
    if (script->n_steps != 0) {
        GmStoryRun run = {script_idx, 0, srv->current_frame_time + script->steps[0].after_ms};
        stbds_arrput(player->story_runs, run);
    }
}

// The steps and the hints that are due in the order of their time. A step
// counts its `after_ms` from the time the step before it was due and a hint
// that waited from the time the one before it was sent so the delays don't
// add up the frame times.
void GameSrv_UpdateStoryScripts(GameSrv *srv)
{
    const GmStory *story = GameSrv_Story(srv);
    if (story == NULL) {
        return;
    }
    for (size_t idx = 1; idx < srv->players.size; ++idx) {
        GmPlayer *player = &srv->players.buffer[idx];
        if (player->player_id != idx ||
            (stbds_arrlenu(player->story_runs) == 0 && stbds_arrlenu(player->hint_queue) == 0))
        {
            continue;
        }
        GameConnection *conn = GameSrv_GetConnection(srv, player->conn_token);
        if (conn == NULL) {
            continue;
        }

        for (size_t guard = 0; guard < 1024; ++guard) {
            size_t next = SIZE_MAX;
            for (size_t run_idx = 0; run_idx < stbds_arrlenu(player->story_runs); ++run_idx) {
                const GmStoryRun *run = &player->story_runs[run_idx];
                if (run->due_ms <= srv->current_frame_time &&
                    (next == SIZE_MAX || run->due_ms < player->story_runs[next].due_ms))
                {
                    next = run_idx;
                }
            }
            int64_t hint_due = player->last_hint_ms + GM_STORY_HINT_SPACING_MS;
            bool hint_ready = stbds_arrlenu(player->hint_queue) != 0 && hint_due <= srv->current_frame_time;
            if (hint_ready && (next == SIZE_MAX || hint_due <= player->story_runs[next].due_ms)) {
                const GmStoryHint *hint = player->hint_queue[0];
                stbds_arrdel(player->hint_queue, 0);
                if (GmStory_CondsHold(hint->when, hint->n_when, player->quests, player->story_flags)) {
                    GameSrv_SendHint(srv, conn, hint);
                    player->last_hint_ms = hint_due;
                }
                continue;
            }
            if (next == SIZE_MAX) {
                break;
            }

            // The run moves on before the actions which can start scripts.
            GmStoryRun *run = &player->story_runs[next];
            const GmStoryScript *script = &story->scripts[run->script];
            const GmStoryStep *step = &script->steps[run->step];
            if (!GmStory_CondsHold(step->when, step->n_when, player->quests, player->story_flags)) {
                if (step->retry_ms == 0) {
                    stbds_arrdel(player->story_runs, next);
                } else {
                    run->due_ms += step->retry_ms;
                    GameSrv_RunStoryActions(srv, conn, player, NULL, step->else_actions, step->n_else);
                }
                continue;
            }
            if (run->step + 1 < script->n_steps || script->repeat_from >= 0) {
                run->step = run->step + 1 < script->n_steps ? run->step + 1 : (uint32_t)script->repeat_from;
                run->due_ms += script->steps[run->step].after_ms;
            } else {
                stbds_arrdel(player->story_runs, next);
            }
            GameSrv_RunStoryActions(srv, conn, player, NULL, step->actions, step->n_actions);
        }
    }
}

static void GameSrv_CloseDialog(GmPlayer *player)
{
    player->dialog_agent_id = 0;
    player->n_dialog_buttons = 0;
}

static void GameSrv_SendDialogSender(GameSrv *srv, GameConnection *conn, uint32_t agent_id)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_DIALOG_SENDER);
    GameSrv_DialogSender *msg = &buffer->dialog_sender;
    msg->agent_id = agent_id;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

static void GameSrv_TurnToPlayer(GameSrv *srv, GameConnection *conn, GmAgent *agent, const GmAgent *player_agent)
{
    float dx = player_agent->position.x - agent->position.x;
    float dy = player_agent->position.y - agent->position.y;
    if (dx == 0.f && dy == 0.f) {
        return;
    }
    agent->rotation = atan2f(dy, dx);
    agent->direction = (Vec2f) {cosf(agent->rotation), sinf(agent->rotation)};

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_ROTATION);
    GameSrv_UpdateAgentRotation *msg = &buffer->update_agent_rotation;
    msg->agent_id = agent->agent_id;
    msg->rotation = agent->rotation;
    msg->turn_speed = GM_AGENT_TURN_SPEED;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

// Answers a talk (`dialog_id` 0) or a choice like the official servers on
// 490: the actions, the markers of the other NPCs that changed, then the
// dialog (DIALOG_BODY, DIALOG_SENDER and the buttons) or the speech bubble
// and the NPC's marker. A choice without a dialog only sends DIALOG_SENDER
// which closes the window. The NPC turns to the player when it's talked to.
static void GameSrv_RunDialog(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *agent, uint32_t dialog_id)
{
    const GmStory *story = GameSrv_Story(srv);
    if (dialog_id == 0 && story != NULL) {
        GameSrv_RunStoryActions(srv, conn, player, agent, story->on_talk, story->n_on_talk);
    }
    const GmStoryNpc *npc = GameSrv_AgentStoryNpc(srv, agent);
    const GmStoryDialog *dialog = GmStory_FindDialog(npc, dialog_id, player->quests, player->story_flags);
    if (dialog == NULL && dialog_id != 0) {
        log_info("NPC %" PRIu32 " has no answer to dialog 0x%08" PRIX32 " of player %" PRIu16,
            GameSrv_AgentNpcId(agent), dialog_id, player->player_id);
    }

    GmMarkerSnapshot before[64];
    size_t n_before = GameSrv_SnapshotMarkers(srv, player, agent->agent_id, before, ARRAY_SIZE(before));

    if (dialog != NULL) {
        GameSrv_RunStoryActions(srv, conn, player, agent, dialog->actions, dialog->n_actions);
    }

    for (size_t idx = 0; idx < n_before; ++idx) {
        GmAgent *other = GameSrv_GetAgent(srv, before[idx].agent_id);
        const GmStoryNpc *other_npc = other != NULL ? GameSrv_AgentStoryNpc(srv, other) : NULL;
        uint32_t marker = other_npc != NULL ? GmStory_NpcMarker(other_npc, player->quests, player->story_flags) : 0;
        if (other_npc != NULL && marker != before[idx].marker) {
            GameSrv_SendMarkerProp(srv, conn, other->agent_id, marker);
        }
    }

    GameSrv_CloseDialog(player);
    if (dialog != NULL && dialog->body.len != 0) {
        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_DIALOG_BODY);
        GameSrv_DialogBody *body = &buffer->dialog_body;
        body->n_body = GameSrv_PutStoryText(body->body, ARRAY_SIZE(body->body), dialog->body, player);
        GameConnection_SendMessage(conn, buffer, sizeof(*body));
        GameSrv_SendDialogSender(srv, conn, agent->agent_id);

        for (uint32_t idx = 0; idx < dialog->n_buttons; ++idx) {
            const GmDialogButton *def = &dialog->buttons[idx];
            buffer = GameSrv_BuildMsg(srv, GAME_SMSG_DIALOG_BUTTON);
            GameSrv_DialogButton *button = &buffer->dialog_button;
            button->icon = def->icon;
            button->n_label = GameSrv_PutStoryText(button->label, ARRAY_SIZE(button->label), def->label, player);
            button->dialog_id = def->dialog_id;
            button->skill_id = def->skill_id;
            GameConnection_SendMessage(conn, buffer, sizeof(*button));
            player->dialog_buttons[idx] = def->dialog_id;
        }
        player->dialog_agent_id = agent->agent_id;
        player->n_dialog_buttons = dialog->n_buttons;
    } else if (dialog != NULL && dialog->speech.len != 0) {
        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_SPEECH_BUBBLE);
        GameSrv_AgentSpeechBubble *speech = &buffer->agent_speech_bubble;
        speech->agent_id = agent->agent_id;
        speech->n_text = GameSrv_PutStoryText(speech->text, ARRAY_SIZE(speech->text), dialog->speech, player);
        GameConnection_SendMessage(conn, buffer, sizeof(*speech));
    } else if (dialog_id != 0) {
        GameSrv_SendDialogSender(srv, conn, agent->agent_id);
    }

    uint32_t marker = npc != NULL ? GmStory_NpcMarker(npc, player->quests, player->story_flags) : 0;
    GameSrv_SendMarkerProp(srv, conn, agent->agent_id, marker);

    if (dialog != NULL) {
        GameSrv_RunStoryActions(srv, conn, player, agent, dialog->after, dialog->n_after);
    }

    GmAgent *player_agent;
    if (dialog_id == 0 && (player_agent = GameSrv_GetAgent(srv, player->agent_id)) != NULL) {
        GameSrv_TurnToPlayer(srv, conn, agent, player_agent);
    }
    if (dialog != NULL) {
        GameSrv_RunStoryActions(srv, conn, player, agent, dialog->after_turn, dialog->n_after_turn);
    }

    if (player->transfer_map_id != 0) {
        uint16_t map_id = player->transfer_map_id;
        player->transfer_map_id = 0;
        GameSrv_CloseDialog(player);

        bool is_explorable = false;
        GmMapManifest *manifest;
        if (GmMapManifest_Load(map_id, &manifest) == 0) {
            is_explorable = manifest->config.is_explorable;
            GmMapManifest_Free(manifest);
        } else {
            log_warn("No manifest for map %" PRIu16 " a dialog sends the player to", map_id);
        }
        GameSrvCtrl_StartPlayerTransfer(srv, player, map_id, is_explorable ? MapType_MainExplorable : MapType_MainTown);
    }
}

static bool GameSrv_StoryPlayer(GameSrv *srv, uint32_t player_id, GmPlayer **player, GameConnection **conn, GmAgent **agent)
{
    if ((*player = GameSrv_GetPlayer(srv, player_id)) == NULL) {
        log_error("Unknown player %" PRIu32, player_id);
        return false;
    }
    if ((*conn = GameSrv_GetConnection(srv, (*player)->conn_token)) == NULL) {
        log_error("Failed to get the connection of player %" PRIu32, player_id);
        return false;
    }
    if ((*agent = GameSrv_GetAgent(srv, (*player)->agent_id)) == NULL || !(*player)->in_game) {
        return false;
    }
    return true;
}

static float GameSrv_AgentDistance(const GmAgent *left, const GmAgent *right)
{
    float dx = left->position.x - right->position.x;
    float dy = left->position.y - right->position.y;
    return sqrtf(dx * dx + dy * dy);
}

void GameSrv_CancelInteraction(GmPlayer *player)
{
    player->interact_agent_id = 0;
}

// The player talks to an NPC. Further than GM_INTERACT_RANGE the official
// servers send AGENT_UPDATE_DESTINATION, the player walks to the NPC and the
// dialog opens when it's there (see GameSrv_UpdateInteractions).
int GameSrv_HandleInteractLiving(GameSrv *srv, uint32_t player_id, GameSrv_InteractLiving *msg)
{
    GmPlayer *player;
    GameConnection *conn;
    GmAgent *player_agent;
    if (!GameSrv_StoryPlayer(srv, player_id, &player, &conn, &player_agent)) {
        return ERR_OK;
    }

    GmAgent *agent;
    if ((agent = GameSrv_GetAgent(srv, msg->agent_id)) == NULL || agent->map_agent == NULL ||
        msg->agent_id >= stbds_arrlenu(player->visible_agents) || !player->visible_agents[msg->agent_id])
    {
        log_warn("Player %" PRIu32 " talks to agent %" PRIu32 " it doesn't see", player_id, msg->agent_id);
        return ERR_OK;
    }

    GameSrv_CloseDialog(player);
    if (GameSrv_AgentDistance(player_agent, agent) <= GM_INTERACT_RANGE) {
        player->interact_agent_id = 0;
        GameSrv_RunDialog(srv, conn, player, agent, 0);
        return ERR_OK;
    }
    GameSrv_WalkToInteract(srv, conn, player, player_agent, agent, GmInteract_Living);
    return ERR_OK;
}

// The player walks to `agent` (AGENT_UPDATE_DESTINATION with the agent as its
// target) and GameSrv_UpdateInteractions acts once it's there.
void GameSrv_WalkToInteract(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *player_agent, GmAgent *agent, GmInteractKind kind)
{
    GameSrv_WorldTick(srv);
    GameSrv_CancelAgentMovement(player_agent);
    array_clear(&player_agent->waypoints);
    player_agent->waypoint_idx = 0;
    player->interact_agent_id = agent->agent_id;
    player->interact_kind = kind;
    player_agent->destination = agent->position;
    float dx = agent->position.x - player_agent->position.x;
    float dy = agent->position.y - player_agent->position.y;
    float norm = sqrtf(dx * dx + dy * dy);
    player_agent->direction = (Vec2f) {dx / norm, dy / norm};
    player_agent->rotation = atan2f(dy, dx);
    player_agent->speed = player_agent->speed_base;

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_DESTINATION);
    GameSrv_AgentUpdateDestination *dest = &buffer->agent_update_destination;
    dest->agent_id = player_agent->agent_id;
    dest->pos = agent->position.v2;
    dest->plane = agent->position.plane;
    dest->target = agent->agent_id;
    GameConnection_SendMessage(conn, buffer, sizeof(*dest));
}

// Opens the dialogs of the players that walked to their NPC, the chests of
// those that walked to them and picks up the items they walked to.
void GameSrv_UpdateInteractions(GameSrv *srv)
{
    for (size_t idx = 1; idx < srv->players.size; ++idx) {
        GmPlayer *player = &srv->players.buffer[idx];
        if (player->player_id != idx || player->interact_agent_id == 0) {
            continue;
        }
        GameConnection *conn = GameSrv_GetConnection(srv, player->conn_token);
        GmAgent *player_agent = GameSrv_GetAgent(srv, player->agent_id);
        GmAgent *agent = GameSrv_GetAgent(srv, player->interact_agent_id);
        // An item someone else picked up first.
        bool gone = agent == NULL || (player->interact_kind == GmInteract_Item && agent->agent_type != AgentType_Item);
        if (conn == NULL || player_agent == NULL || gone) {
            player->interact_agent_id = 0;
            continue;
        }
        // The agents only move at a world tick (every 500 ms at most). One
        // is run when the player gets in range so the dialog doesn't wait.
        float walked = player_agent->speed * (float)(srv->current_frame_time - srv->last_world_tick) / 1000.f;
        if (GameSrv_AgentDistance(player_agent, agent) - walked > GM_INTERACT_RANGE) {
            if (player_agent->speed == 0.f) {
                // It stopped short.
                player->interact_agent_id = 0;
            }
            continue;
        }
        GameSrv_WorldTick(srv);
        GameSrv_CancelAgentMovement(player_agent);
        player->interact_agent_id = 0;
        switch (player->interact_kind) {
        case GmInteract_Living:
            GameSrv_RunDialog(srv, conn, player, agent, 0);
            break;
        case GmInteract_Gadget:
            GameSrv_OpenGadget(srv, conn, player, agent);
            break;
        case GmInteract_Item:
            GameSrv_PickUpItem(srv, conn, player, agent, true);
            break;
        }
    }
}

int GameSrv_HandleSendDialog(GameSrv *srv, uint32_t player_id, GameSrv_SendDialog *msg)
{
    GmPlayer *player;
    GameConnection *conn;
    GmAgent *player_agent;
    if (!GameSrv_StoryPlayer(srv, player_id, &player, &conn, &player_agent)) {
        return ERR_OK;
    }

    bool offered = false;
    for (uint32_t idx = 0; idx < player->n_dialog_buttons; ++idx) {
        offered |= player->dialog_buttons[idx] == msg->dialog_id;
    }
    GmAgent *agent;
    if (!offered || (agent = GameSrv_GetAgent(srv, player->dialog_agent_id)) == NULL) {
        log_warn("Player %" PRIu32 " picked dialog 0x%08" PRIX32 " it wasn't offered", player_id, msg->dialog_id);
        return ERR_OK;
    }
    GameSrv_RunDialog(srv, conn, player, agent, msg->dialog_id);
    return ERR_OK;
}

int GameSrv_HandleQuestRequestInfos(GameSrv *srv, uint32_t player_id, GameSrv_QuestRequestInfos *msg)
{
    GmPlayer *player;
    GameConnection *conn;
    if ((player = GameSrv_GetPlayer(srv, player_id)) == NULL ||
        (conn = GameSrv_GetConnection(srv, player->conn_token)) == NULL)
    {
        return ERR_OK;
    }

    const GmQuestDef *quest;
    GmQuestEntry *entry = GameSrv_ActiveQuest(srv, player, msg->quest_id, &quest);
    if (entry == NULL) {
        log_warn("Player %" PRIu32 " asked for quest %" PRIu32 " it doesn't have", player_id, msg->quest_id);
        return ERR_OK;
    }
    GameSrv_SendQuestDescription(srv, conn, player, quest, entry->stage);
    return ERR_OK;
}

// `/quest <id> <stage>` puts a quest of the map at a stage with its messages
// and `/quest <id> done` completes it. The events that move a quest on (a
// place reached, mobs killed) aren't there yet.
void GameSrv_RunStoryItemEvent(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmStoryItemEvent event, uint32_t model_id, int32_t agent_idx)
{
    const GmStory *story = GameSrv_Story(srv);
    if (story == NULL) {
        return;
    }
    for (uint32_t idx = 0; idx < story->n_on_item; ++idx) {
        const GmStoryItemHook *hook = &story->on_item[idx];
        if (hook->event != event || (hook->agent >= 0 && hook->agent != agent_idx) ||
            (hook->has_model_id && hook->model_id != model_id))
        {
            continue;
        }
        GameSrv_RunStoryActions(srv, conn, player, NULL, hook->actions, hook->n_actions);
    }
}

void GameSrv_RunStoryDeathEvent(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmStoryDeathEvent event, const GmAgent *mob)
{
    const GmStory *story = GameSrv_Story(srv);
    if (story == NULL) {
        return;
    }
    int32_t agent_idx = GameSrv_AgentPopulationIndex(srv, mob);
    uint32_t npc_id = GameSrv_AgentNpcId(mob);
    for (uint32_t idx = 0; idx < story->n_on_death; ++idx) {
        const GmStoryDeathHook *hook = &story->on_death[idx];
        if (hook->event != event || (hook->agent >= 0 && hook->agent != agent_idx) ||
            (hook->npc_id != 0 && hook->npc_id != npc_id))
        {
            continue;
        }
        GameSrv_RunStoryActions(srv, conn, player, NULL, hook->actions, hook->n_actions);
    }
}

bool GameSrv_HandleQuestCommand(GameSrv *srv, uint16_t player_id, slice_uint16_t args)
{
    GmPlayer *player;
    GameConnection *conn;
    if ((player = GameSrv_GetPlayer(srv, player_id)) == NULL ||
        (conn = GameSrv_GetConnection(srv, player->conn_token)) == NULL)
    {
        return false;
    }

    char text[64];
    size_t len = 0;
    for (size_t idx = 0; idx < args.len && len + 1 < sizeof(text); ++idx) {
        text[len++] = args.ptr[idx] < 0x80 ? (char)args.ptr[idx] : '?';
    }
    text[len] = 0;

    unsigned quest_id, stage;
    char word[16];
    GmStoryAction action = {0};
    if (sscanf(text, "%u %u", &quest_id, &stage) == 2) {
        action.type = GmStoryAction_QuestStage;
        action.id = quest_id;
        action.stage = stage;
    } else if (sscanf(text, "%u %15s", &quest_id, word) == 2 && strcmp(word, "done") == 0) {
        action.type = GmStoryAction_QuestComplete;
        action.id = quest_id;
    } else {
        return false;
    }

    // A stage sends the markers it changes itself (GameSrv_QuestStageMarkers).
    GmMarkerSnapshot before[64];
    size_t n_before = action.type == GmStoryAction_QuestComplete ? GameSrv_SnapshotMarkers(srv, player, 0, before, ARRAY_SIZE(before)) : 0;
    GameSrv_RunStoryActions(srv, conn, player, NULL, &action, 1);
    GameSrv_SendChangedMarkers(srv, conn, player, before, n_before);
    return true;
}
