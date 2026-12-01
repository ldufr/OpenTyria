#pragma once

// This is way too nice, but we are not implemented a real server anyway...
#define MAXIMUM_ALLOWED_CORRECTION 100.f
// A correction up to this far is taken when the client's position is
// walkable (see GameSrv_AcceptClientPosition).
#define MAXIMUM_WALKABLE_CORRECTION 400.f

bool GameSrv_AgentBaseClassIsPlayer(GmAgent *agent)
{
    return (agent->model_id & CHAR_CLASS_BASE_MASK) == CHAR_CLASS_PLAYER_BASE;
}

GmAgent* GameSrv_CreateAgent(GameSrv *srv)
{
    uint32_t agent_id = GmIdAllocate(&srv->agents.base, sizeof(srv->agents.buffer[0]));
    GmAgent *agent = &srv->agents.buffer[agent_id];
    memset(agent, 0, sizeof(*agent));
    agent->agent_id = agent_id;
    return agent;
}

GmAgent* GameSrv_GetAgent(GameSrv *srv, uint32_t agent_id)
{
    if (srv->agents.size <= agent_id) {
        return NULL;
    }
    GmAgent *agent = &srv->agents.buffer[agent_id];
    if (agent->agent_id != agent_id) {
        return NULL;
    }
    return agent;
}

// The first agent with this model or NULL.
GmAgent* GameSrv_FindAgentByModel(GameSrv *srv, uint32_t model_id)
{
    for (size_t idx = 1; idx < srv->agents.size; ++idx) {
        GmAgent *agent = &srv->agents.buffer[idx];
        if (agent->agent_id == idx && agent->model_id == model_id) {
            return agent;
        }
    }
    return NULL;
}

GmAgent* GameSrv_GetAgentOrAbort(GameSrv *srv, uint32_t agent_id)
{
    GmAgent *agent;
    if ((agent = GameSrv_GetAgent(srv, agent_id)) == NULL) {
        abort();
    }
    return agent;
}

void GameSrv_RemoveAgentById(GameSrv *srv, uint32_t agent_id)
{
    GmAgent *agent;
    if ((agent = GameSrv_GetAgent(srv, agent_id)) == NULL) {
        return;
    }

    // Only the players whose client has the agent get the removal. The
    // client crashes on the removal of an agent it doesn't have (a body that
    // went out of range of the player before it's removed). The message goes
    // out before the agent is freed so the visibility can still be checked.
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_WORLD_REMOVE_AGENT);
    GameSrv_AgentRemove *msg = &buffer->agent_remove;
    msg->agent_id = agent_id;
    GameSrv_BroadcastAgentMessage(srv, agent_id, 0, buffer, sizeof(*msg));

    // The id can be given to a new agent so no player sees it anymore.
    for (size_t idx = 1; idx < srv->players.size; ++idx) {
        GmPlayer *player = &srv->players.buffer[idx];
        if (player->player_id == idx && GameSrv_FlagIsSet(player->visible_agents, agent_id)) {
            GameSrv_SetFlag(&player->visible_agents, agent_id, false);
        }
    }

    agent->agent_id = 0;
    array_reset(&agent->waypoints);
    GmIdFree(&srv->agents.base, agent_id, sizeof(srv->agents.buffer[0]));
}

GmAgent* GameSrv_GetAgentByPlayerId(GameSrv *srv, uint32_t player_id)
{
    GmPlayer *player;
    if ((player = GameSrv_GetPlayer(srv, player_id)) == NULL) {
        return NULL;
    }

    GmAgent *agent;
    if ((agent = GameSrv_GetAgent(srv, player->agent_id)) == NULL) {
        return NULL;
    }

    return agent;
}

void GameSrv_CancelAgentMovement(GmAgent *agent)
{
    agent->destination = agent->position;
    agent->speed = 0.f;
}

// The official servers send the energy, its regeneration then the health.
void GameSrv_SendAgentHealthEnergy(GameSrv *srv, GameConnection *conn, GmAgent *agent)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_INT);
    GameSrv_UpdateAgentIntProperty *energy = &buffer->update_agent_int_property;
    energy->agent_id = agent->agent_id;
    energy->prop_id = AgentProperty_Energy;
    energy->value = agent->energy_max;
    GameConnection_SendMessage(conn, buffer, sizeof(*energy));

    buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_FLOAT);
    GameSrv_UpdateAgentFloatProperty *regen = &buffer->update_agent_float_property;
    regen->agent_id = agent->agent_id;
    regen->prop_id = AgentProperty_EnergyRegen;
    regen->value = agent->energy_per_sec;
    GameConnection_SendMessage(conn, buffer, sizeof(*regen));

    buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_INT);
    GameSrv_UpdateAgentIntProperty *health = &buffer->update_agent_int_property;
    health->agent_id = agent->agent_id;
    health->prop_id = AgentProperty_Health;
    health->value = agent->health_max;
    GameConnection_SendMessage(conn, buffer, sizeof(*health));
}

GameSrvMsg* GameSrv_BuildAgentLevelMsg(GameSrv *srv, GmAgent *agent, size_t *size)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_INT);
    GameSrv_UpdateAgentIntProperty *msg = &buffer->update_agent_int_property;
    msg->agent_id = agent->agent_id;
    msg->prop_id = AgentProperty_PublicLevel;
    msg->value = agent->level;
    *size = sizeof(*msg);
    return buffer;
}

void GameSrv_SendAgentLevel(GameSrv *srv, GameConnection *conn, GmAgent *agent)
{
    size_t size;
    GameSrvMsg *buffer = GameSrv_BuildAgentLevelMsg(srv, agent, &size);
    GameConnection_SendMessage(conn, buffer, size);
}

void GameSrv_BroadcastAgentLevel(GameSrv *srv, GmAgent *agent)
{
    size_t size;
    GameSrvMsg *buffer = GameSrv_BuildAgentLevelMsg(srv, agent, &size);
    GameSrv_BroadcastMessage(srv, buffer, size);
}

void GameSrv_SendAgentLoadTime(GameSrv *srv, GameConnection *conn, GmAgent *agent)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_WORLD_UPDATE_LOAD_TIME);
    GameSrv_AgentLoadTime *msg = &buffer->agent_load_time;
    msg->load_time = agent->load_time;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

GameSrvMsg* GameSrv_BuildCreateAgentMsg(GameSrv *srv, GmAgent *agent, size_t *size)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_WORLD_CREATE_AGENT);
    GameSrv_CreateAgentMsg *msg = &buffer->create_agent;
    msg->agent_id = agent->agent_id;
    msg->model_id = agent->model_id;
    msg->agent_type = agent->agent_type;
    msg->h000B = 5;
    msg->position = agent->position.v2;
    msg->plane = agent->position.plane;
    msg->direction = agent->direction;
    msg->h001E = 1;
    msg->speed_base = agent->speed_base;
    msg->h0023 = 1.f;
    msg->h0027 = 0x41400000;
    msg->player_team_token = agent->player_team_token;
    if (agent->agent_type == AgentType_Item) {
        // What the official servers send for an item on the ground.
        msg->h000B = 0;
        msg->h0027 = 0x34000000;
    }
    msg->h003B = 0;
    msg->h004B.x = HUGE_VALF;
    msg->h004B.y = HUGE_VALF;
    msg->h0059.x = HUGE_VALF;
    msg->h0059.y = HUGE_VALF;
    *size = sizeof(*msg);
    return buffer;
}

void GameSrv_SendCreateAgent(GameSrv *srv, GameConnection *conn, GmAgent *agent)
{
    size_t size;
    GameSrvMsg *buffer = GameSrv_BuildCreateAgentMsg(srv, agent, &size);
    GameConnection_SendMessage(conn, buffer, size);
}

void GameSrv_BroadcastCreateAgent(GameSrv *srv, GmAgent *agent)
{
    size_t size;
    GameSrvMsg *buffer = GameSrv_BuildCreateAgentMsg(srv, agent, &size);
    GameSrv_BroadcastMessage(srv, buffer, size);
}

GameSrvMsg* GameSrv_BuildAgentInitialEffectsMsg(GameSrv *srv, GmAgent *agent, size_t *size)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_INITIAL_EFFECTS);
    GameSrv_InitialAgentEffects *msg = &buffer->initial_agent_effects;
    msg->agent_id = agent->agent_id;
    msg->effects = agent->effects;
    *size = sizeof(*msg);
    return buffer;
}

void GameSrv_SendAgentInitialEffects(GameSrv *srv, GameConnection *conn, GmAgent *agent)
{
    size_t size;
    GameSrvMsg *buffer = GameSrv_BuildAgentInitialEffectsMsg(srv, agent, &size);
    GameConnection_SendMessage(conn, buffer, size);
}

void GameSrv_BroadcastAgentInitialEffects(GameSrv *srv, GmAgent *agent)
{
    size_t size;
    GameSrvMsg *buffer = GameSrv_BuildAgentInitialEffectsMsg(srv, agent, &size);
    GameSrv_BroadcastMessage(srv, buffer, size);
}

GameSrvMsg* GameSrv_BuildUpdateAgentVisualEquipment(GameSrv *srv, GmAgent *agent, GmBagArray *bags, size_t *size)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_UPDATE_AGENT_VISUAL_EQUIPMENT);
    GameSrv_UpdateAgentVisualEquipment *msg = &buffer->update_agent_visual_equipment;

    msg->agent_id = agent->agent_id;
    if (bags->equipped_items.slot_count <= EquippedItemSlot_Count) {
        uint32_t *items = bags->equipped_items.items;

        // @Cleanup: We really only want to show the weapon in an explorable zone.
        msg->weapon_item_id = items[EquippedItemSlot_Weapon];
        msg->offhand_item_id = items[EquippedItemSlot_OffHand];
        msg->body_item_id = items[EquippedItemSlot_Body];
        msg->boots_item_id = items[EquippedItemSlot_Legs];
        msg->legs_item_id = items[EquippedItemSlot_Head];
        msg->gloves_item_id = items[EquippedItemSlot_Boots];
        msg->head_item_id = items[EquippedItemSlot_Gloves];
        msg->costume_head_item_id = items[EquippedItemSlot_CostumeBody];
        msg->costume_body_item_id = items[EquippedItemSlot_CostumeHead];
    } else {
        log_error("Expected %u item in equipped item bag, but found %u", EquippedItemSlot_Count, bags->equipped_items.slot_count);
    }

    *size = sizeof(*msg);
    return buffer;
}

void GameSrv_SendUpdateAgentVisualEquipment(GameSrv *srv, GameConnection *conn, GmAgent *agent, GmBagArray *bags)
{
    size_t size;
    GameSrvMsg *buffer = GameSrv_BuildUpdateAgentVisualEquipment(srv, agent, bags, &size);
    GameConnection_SendMessage(conn, buffer, size);
}

void GameSrv_BroadcastUpdateAgentVisualEquipment(GameSrv *srv, GmAgent *agent, GmBagArray *bags)
{
    size_t size;
    GameSrvMsg *buffer = GameSrv_BuildUpdateAgentVisualEquipment(srv, agent, bags, &size);
    GameSrv_BroadcastMessage(srv, buffer, size);
}

void GameSrv_SendUpdateControlledAgent(GameSrv *srv, GameConnection *conn, GmAgent *agent)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_WORLD_UPDATE_CONTROLLED_AGENT);
    GameSrv_UpdatePlayerAgent *msg = &buffer->update_player_agent;
    msg->agent_id = agent->agent_id;
    msg->unk0 = 3;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

void GameSrv_BroadcastAgentPosition(GameSrv *srv, GmAgent *agent)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_POSITION);
    GameSrv_UpdateAgentPostion *msg = &buffer->update_agent_position;
    msg->agent_id = agent->agent_id;
    msg->position = agent->position.v2;
    msg->plane = agent->position.plane;

    GameSrv_BroadcastAgentMessage(srv, agent->agent_id, 0, buffer, sizeof(*msg));
}

void GameSrv_BroadcastWorldSimulationTick(GameSrv *srv, uint32_t delta_ms)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_WORLD_SIMULATION_TICK);
    GameSrv_UpdateWorldSimulationTick *msg = &buffer->world_simulation_tick;
    assert(0 < delta_ms);
    msg->delta_ms = delta_ms;
    GameSrv_BroadcastMessage(srv, buffer, sizeof(*msg));
}

void GameSrv_BroadcastAgentStopMoving(GameSrv *srv, uint32_t agent_id)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_STOP_MOVING);
    GameSrv_AgentStopMoving *msg = &buffer->agent_stop_moving;
    msg->agent_id = agent_id;
    GameSrv_BroadcastAgentMessage(srv, agent_id, 0, buffer, sizeof(*msg));
}

GameSrvMsg* GameSrv_BuildAgentDisplayCapeMsg(GameSrv *srv, GmAgent *agent, size_t *size)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_DISPLAY_CAPE);
    GameSrv_AgentDisplayCape *msg = &buffer->agent_display_cape;
    msg->agent_id = agent->agent_id;
    msg->status = 1; // @TODO: find this enum
    *size = sizeof(*msg);
    return buffer;
}

void GameSrv_SendAgentDisplayCape(GameSrv *srv, GameConnection *conn, GmAgent *agent)
{
    size_t size;
    GameSrvMsg *buffer = GameSrv_BuildAgentDisplayCapeMsg(srv, agent, &size);
    GameConnection_SendMessage(conn, buffer, size);
}

void GameSrv_BroadcastAgentDisplayCape(GameSrv *srv, GmAgent *agent)
{
    size_t size;
    GameSrvMsg *buffer = GameSrv_BuildAgentDisplayCapeMsg(srv, agent, &size);
    GameSrv_BroadcastMessage(srv, buffer, size);
}

void GameSrv_SendWorldAgents(GameSrv *srv, GameConnection *conn, GmAgent *player_agent)
{
    for (size_t idx = 1; idx < srv->agents.size; ++idx) {
        GmAgent *agent = &srv->agents.buffer[idx];
        if (agent->agent_id == 0 || agent->agent_id == player_agent->agent_id) {
            continue;
        }

        // The agents of the map and the items on the ground are sent as they
        // come in range (see GameSrv_UpdateVisibleAgents).
        if (agent->map_agent != NULL || agent->agent_type == AgentType_Item) {
            continue;
        }

        GmPlayer *player = NULL;
        if (GameSrv_AgentBaseClassIsPlayer(agent)) {
            if ((player = GameSrv_GetPlayer(srv, agent->model_id & ~CHAR_CLASS_BASE_MASK)) != NULL) {
                GameSrv_SendPlayerCreate(srv, conn, player);
                GameSrv_SendUpdatePlayerPartySize(srv, conn, player);
                GameSrv_BroadcastAddPlayerToPlayerParty(srv, player);
            } else {
                log_error("Couldn't find player %u for agent %u");
            }
        }


        GameSrv_SendCreateAgent(srv, conn, agent);
        GameSrv_SendAgentLevel(srv, conn, agent);
        GameSrv_SendAgentInitialEffects(srv, conn, agent);
        if (player != NULL) {
            GameSrv_SendItemsInBag(srv, conn, &player->bags.equipped_items);
            GameSrv_SendUpdateAgentVisualEquipment(srv, conn, agent, &player->bags);
        }
        GameSrv_SendAgentDisplayCape(srv, conn, agent);
    }
}

void GameSrv_BroadcastAgentMoveToPoint(GameSrv *srv, GmAgent *agent)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_MOVE_TO_POINT);
    GameSrv_MoveAgentToPoint *msg = &buffer->move_agent_to_point;
    msg->agent_id = agent->agent_id;
    msg->dest.x = agent->destination.x;
    msg->dest.y = agent->destination.y;
    msg->plane = agent->destination.plane;
    msg->current_plane = agent->position.plane;

    GameSrv_BroadcastAgentMessage(srv, agent->agent_id, 0, buffer, sizeof(*msg));
}

// Sends AGENT_UPDATE_SPEED when the move mode changes like the official
// servers.
static void GameSrv_SetAgentMoveMode(GameSrv *srv, GmAgent *agent, AgentMoveMode mode)
{
    AgentMoveMode current = agent->move_mode != 0 ? (AgentMoveMode) agent->move_mode : AgentMoveMode_Moving;
    agent->move_mode = (uint8_t) mode;
    if (current == mode) {
        return;
    }

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_SPEED);
    GameSrv_UpdateAgentSpeed *msg = &buffer->update_agent_speed;
    msg->agent_id = agent->agent_id;
    msg->speed_modifier = 1.f;
    msg->move_mode = (uint8_t) mode;
    GameSrv_BroadcastAgentMessage(srv, agent->agent_id, 0, buffer, sizeof(*msg));
}

static void GameSrv_BroadcastAgentDirection(GameSrv *srv, GmAgent *agent, Vec2f direction)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_DIRECTION);
    GameSrv_UpdateAgentDirection *msg = &buffer->update_agent_direction;
    msg->agent_id = agent->agent_id;
    msg->direction = direction;
    msg->h000E = 1;
    GameSrv_BroadcastAgentMessage(srv, agent->agent_id, 0, buffer, sizeof(*msg));
}

static void GameSrv_EndKeyboardMove(GmAgent *agent)
{
    agent->keyboard_moving = false;
    agent->sent_direction = (Vec2f) {0};
}

void GameSrv_UpdateAgentDestination(GameSrv *srv, GmAgent *agent, GmPos destination)
{
    GameSrv_WorldTick(srv);

    agent->speed = agent->speed_base;
    agent->destination = destination;
    float dx = destination.x - agent->position.x;
    float dy = destination.y - agent->position.y;
    float norm = sqrtf(dx * dx + dy * dy);
    // A waypoint where the agent stands (the first one of a path that
    // starts on it) keeps the direction rather than dividing by 0.
    if (0.f < norm) {
        agent->direction.x = dx / norm;
        agent->direction.y = dy / norm;
        agent->rotation = atan2f(agent->direction.y, agent->direction.x);
    }

    GameSrv_BroadcastAgentMoveToPoint(srv, agent);
    // GameSrv_BroadcastAgentRotation(srv, agent);
}

// Walks an NPC to `dest` on the map's paths so it stays on the bridges and
// goes around the walls. Without `exact_plane` the plane of `dest` is the
// first one the point is on. Without a path it walks straight.
void GameSrv_WalkAgentTo(GameSrv *srv, GmAgent *agent, GmPos dest, bool exact_plane)
{
    GameSrv_WorldTick(srv);
    GmPathContext *path = &srv->map_context.path;
    if (!exact_plane) {
        PathFindTrapezoidAnyPlane(path, &dest);
    }
    array_clear(&agent->waypoints);
    agent->waypoint_idx = 0;
    PathFindTrapezoidAnyPlane(path, &agent->position);
    if (PathFinding(path, agent->position, dest, &agent->waypoints) && agent->waypoints.len != 0) {
        dest = agent->waypoints.ptr[agent->waypoint_idx++].pos;
    } else {
        array_clear(&agent->waypoints);
    }
    GameSrv_UpdateAgentDestination(srv, agent, dest);
}

int GameSrv_HandleMoveToCoord(GameSrv *srv, uint16_t player_id, GameSrv_MoveToCoord *msg)
{
    GmAgent *agent;
    if ((agent = GameSrv_GetAgentByPlayerId(srv, player_id)) == NULL) {
        log_error("Unknow player with player id %u", player_id);
        return ERR_SERVER_ERROR;
    }

    GameSrv_WorldTick(srv);
    GameSrv_SetAgentMoveMode(srv, agent, AgentMoveMode_Moving);
    GameSrv_EndKeyboardMove(agent);

    GmPos dest = {0};
    dest.v2 = msg->pos;
    dest.plane = (uint16_t) msg->plane;

    array_clear(&agent->waypoints);
    agent->waypoint_idx = 0;
    // The plane of the simulated position can be the one before a crossing
    // (see PathFindTrapezoidAnyPlane). It's corrected so the path starts from
    // the right plane and the position sent back names it.
    PathFindTrapezoidAnyPlane(&srv->map_context.path, &agent->position);
    if (PathFinding(&srv->map_context.path, agent->position, dest, &agent->waypoints)) {
        if (0 < agent->waypoints.len) {
            dest = agent->waypoints.ptr[agent->waypoint_idx++].pos;
            GameSrv_UpdateAgentDestination(srv, agent, dest);
        }
    } else {
        // PathFinding only fails on a map without paths: a click off the
        // paths or behind a closed door goes to the closest point it can
        // reach and a position off the paths starts from the closest point on
        // them. Walking straight to such clicks took the player through walls
        // and closed doors.
        log_debug("No path from (%f, %f, %u) to (%f, %f, %u), walking straight",
            agent->position.x, agent->position.y, agent->position.plane, dest.x, dest.y, dest.plane);
        GameSrv_UpdateAgentDestination(srv, agent, dest);
    }

    return ERR_OK;
}

// A keyboard move only goes where it's walkable. Against a wall it slides
// along it like the client does: the step along x or y alone is tried when
// the whole step isn't walkable. Without it the server walked the player
// through the walls and the closed doors while the client stopped at them
// and the positions the client sent from then on were too far to be taken.
static void GameSrv_KeyboardStep(GameSrv *srv, GmAgent *agent, float dist)
{
    GmPathContext *path = &srv->map_context.path;
    Vec2f step = { agent->direction.x * dist, agent->direction.y * dist };
    if (path->static_data.planes.len == 0) {
        agent->position.x += step.x;
        agent->position.y += step.y;
        return;
    }
    Vec2f tries[] = { step, { step.x, 0.f }, { 0.f, step.y } };
    for (size_t idx = 0; idx < ARRAY_SIZE(tries); ++idx) {
        GmPos next = agent->position;
        next.x += tries[idx].x;
        next.y += tries[idx].y;
        if (PathFindWalkableTrapezoid(path, &next) != NULL) {
            agent->position = next;
            return;
        }
    }
}

// Whether the client may move the player to `pos`: a position close to the
// server's or one a bit further that is walkable (the client slides along
// the walls in ways the server doesn't follow exactly).
static bool GameSrv_AcceptClientPosition(GameSrv *srv, GmAgent *agent, GmPos *pos)
{
    float dist = Vec2f_Dist2(agent->position.v2, pos->v2);
    if (dist <= MAXIMUM_ALLOWED_CORRECTION) {
        return true;
    }
    return dist <= MAXIMUM_WALKABLE_CORRECTION &&
        PathFindWalkableTrapezoid(&srv->map_context.path, pos) != NULL;
}

void GameSrv_UpdateAgentMovement(GameSrv *srv, GmAgent *agent, float delta)
{
    if (agent->speed == 0.f) {
        return;
    }

    if (agent->keyboard_moving) {
        float dist_to_dest = Vec2f_Dist2(agent->position.v2, agent->destination.v2);
        GameSrv_KeyboardStep(srv, agent, fminf(delta * agent->speed, dist_to_dest));
        if (Vec2fEqual(agent->position.v2, agent->destination.v2)) {
            agent->destination = (GmPos) {0};
            agent->speed = 0.f;
        }
        return;
    }

    // The distance of the tick goes through every waypoint it reaches. The
    // world ticks are 20 to 500 ms apart. Taking only one waypoint per tick
    // walked an agent past the next one (the waypoints of a bridge are 20 to
    // 70 units apart) and from then on away from it without an end.
    float dist = delta * agent->speed;
    while (0.f < dist) {
        float dist_to_dest = Vec2f_Dist2(agent->position.v2, agent->destination.v2);
        if (dist < dist_to_dest) {
            agent->position.x += agent->direction.x * dist;
            agent->position.y += agent->direction.y * dist;
            break;
        }
        dist -= dist_to_dest;
        agent->position = agent->destination;
        if (agent->waypoint_idx >= agent->waypoints.len) {
            break;
        }
        GmPos next_pos = agent->waypoints.ptr[agent->waypoint_idx++].pos;
        GameSrv_UpdateAgentDestination(srv, agent, next_pos);
    }

    if ((agent->position.plane == agent->destination.plane) &&
        Vec2fEqual(agent->position.v2, agent->destination.v2))
    {
        agent->destination = (GmPos) {0};
        agent->speed = 0.f;
        agent->waypoint_idx = 0;
        array_clear(&agent->waypoints);
    }
}

void GameSrv_WorldTick(GameSrv *srv)
{
    assert(srv->last_world_tick <= srv->current_frame_time);
    if (srv->current_frame_time <= srv->last_world_tick) {
        return;
    }

    int64_t delta_time = srv->current_frame_time - srv->last_world_tick;
    float delta = (float)delta_time / 1000.f;

    GameSrv_BroadcastWorldSimulationTick(srv, (uint32_t) delta_time);
    srv->last_world_tick = srv->current_frame_time;

    GmAgentArray agents = srv->agents;
    for (size_t idx = 0; idx < agents.size; ++idx) {
        GmAgent *agent = &agents.buffer[idx];
        if (agent->agent_id != idx) {
            continue;
        }

        GameSrv_UpdateAgentMovement(srv, agent, delta);

        float health_diff = delta * agent->health_per_sec;
        agent->health = clampf(agent->health + health_diff, 0.f, 1.f);
        // @TODO: Check if the agent is dead!!!

        float energy_diff = delta * agent->energy_per_sec;
        agent->energy = clampf(agent->energy + energy_diff, 0.f, 1.f);
    }
}

// The step the point of a keyboard move goes forward by to find a wall.
#define KEYBOARD_WALL_STEP 10.f
// How far off the walkable area the client can put a player that slides
// along a wall. Such a position starts the search from the closest walkable
// point.
#define KEYBOARD_MAX_OFF_MESH 50.f

// Where the player goes with the keyboard: `dir` (the speed for a second)
// from its position cut at the first point nobody can walk on (a wall, a
// cliff or a closed door). The client walks to the point of
// AGENT_MOVE_TO_POINT when it stops sending its own so a point past a wall
// took it through the wall (Chahbek Village (544) from (4750, -4795) to
// (4179, -4273)). The official servers cut it too: they sent
// (8921.99, 4803.76) on 490 again and again while the player walked into a
// wall.
//
// The client slides along a wall a few units outside the walkable area. Such
// a position starts from the closest walkable point. Going on from it until
// the line got back on the walkable area took the player through the wall
// (Chahbek Village (544) from (4146.30, -5236.11) to (3559.60, -4742.73)
// with the walkable area starting again at (3704, -4864) past the wall). A
// player further off the walkable area (not on it yet) still goes on until
// it is.
static GmPos GameSrv_KeyboardMovePoint(GameSrv *srv, GmAgent *agent, Vec2f dir)
{
    GmPos result = agent->position;
    GmPathContext *path = &srv->map_context.path;
    float length = sqrtf(dir.x * dir.x + dir.y * dir.y);
    if (path->static_data.planes.len == 0 || length == 0.f) {
        result.x += dir.x;
        result.y += dir.y;
        return result;
    }

    GmPos start = agent->position;
    bool on_mesh = false;
    if (PathFindWalkableTrapezoid(path, &start) == NULL) {
        GmPos snapped = start;
        if (PathSnapToMesh(path, &snapped) != NULL &&
            Vec2f_Dist2(snapped.v2, start.v2) <= KEYBOARD_MAX_OFF_MESH)
        {
            start = snapped;
            result = snapped;
            on_mesh = true;
        }
    }

    size_t n_steps = (size_t)ceilf(length / KEYBOARD_WALL_STEP);
    GmPos step = start;
    for (size_t idx = on_mesh ? 1 : 0; idx <= n_steps; ++idx) {
        float t = idx < n_steps ? (float)idx / (float)n_steps : 1.f;
        step.x = start.x + dir.x * t;
        step.y = start.y + dir.y * t;
        if (PathFindWalkableTrapezoid(path, &step) != NULL) {
            on_mesh = true;
            result = step;
        } else if (on_mesh) {
            break;
        }
    }
    return result;
}

// The direction is sent again when it turned by more than about a degree
// (the official servers skip the smaller turns).
#define KEYBOARD_DIRECTION_MIN_COS 0.99985f

int GameSrv_HandleMoveInDirection(GameSrv *srv, uint16_t player_id, GameSrv_MoveInDirection *msg)
{
    GmAgent *agent;
    if ((agent = GameSrv_GetAgentByPlayerId(srv, player_id)) == NULL) {
        log_error("Unknow player with player id %u", player_id);
        return ERR_SERVER_ERROR;
    }

    GameSrv_WorldTick(srv);
    GameSrv_SetAgentMoveMode(srv, agent, AgentMoveMode_Moving);

    // The client gives its own position. A position too far from the one the
    // server simulated is ignored and the move starts from the server's.
    // The plane changes while the player walks so only the distance is
    // checked.
    GmPos client_pos = { .x = msg->pos.x, .y = msg->pos.y, .plane = (uint16_t) msg->plane };
    if (GameSrv_AcceptClientPosition(srv, agent, &client_pos)) {
        agent->position = client_pos;
    } else {
        log_warn(
            "Player %u moved from (%f, %f, %u) but the server has it at (%f, %f, %u)",
            player_id, msg->pos.x, msg->pos.y, msg->plane,
            agent->position.x, agent->position.y, agent->position.plane);
    }

    array_clear(&agent->waypoints);
    agent->waypoint_idx = 0;

    float norm = sqrtf(msg->dir.x * msg->dir.x + msg->dir.y * msg->dir.y);
    if (norm == 0.f) {
        GameSrv_CancelAgentMovement(agent);
        GameSrv_EndKeyboardMove(agent);
        GameSrv_BroadcastAgentPosition(srv, agent);
        return ERR_OK;
    }

    Vec2f direction = { msg->dir.x / norm, msg->dir.y / norm };
    Vec2f sent = agent->sent_direction;
    float cos = direction.x * sent.x + direction.y * sent.y;
    if (!agent->keyboard_moving || cos < KEYBOARD_DIRECTION_MIN_COS) {
        GameSrv_BroadcastAgentDirection(srv, agent, direction);
        agent->sent_direction = direction;
    }
    agent->keyboard_moving = true;

    agent->speed = agent->speed_base;
    agent->destination = GameSrv_KeyboardMovePoint(srv, agent, msg->dir);
    agent->direction = direction;
    agent->rotation = atan2f(direction.y, direction.x);
    GameSrv_BroadcastAgentMoveToPoint(srv, agent);
    return ERR_OK;
}

int GameSrv_HandleCancelMovement(GameSrv *srv, uint16_t player_id)
{
    GmAgent *agent;
    if ((agent = GameSrv_GetAgentByPlayerId(srv, player_id)) == NULL) {
        log_error("Unknow player with player id %u", player_id);
        return ERR_SERVER_ERROR;
    }

    GameSrv_WorldTick(srv);
    GameSrv_CancelAgentMovement(agent);
    GameSrv_EndKeyboardMove(agent);
    GameSrv_BroadcastAgentStopMoving(srv, agent->agent_id);
    return ERR_OK;
}

int GameSrv_HandleLastPosOnMoveCanceled(GameSrv *srv, uint16_t player_id, GameSrv_LastPosBeforeMoveCanceled *msg)
{
    GmAgent *agent;
    if ((agent = GameSrv_GetAgentByPlayerId(srv, player_id)) == NULL) {
        log_error("Unknow player with player id %u", player_id);
        return ERR_SERVER_ERROR;
    }

    bool keyboard_moving = agent->keyboard_moving;
    if (keyboard_moving) {
        GameSrv_WorldTick(srv);
        GameSrv_EndKeyboardMove(agent);
    }

    // The plane changes while the player walks so only the distance is
    // checked.
    GmPos client_pos = { .x = msg->pos.x, .y = msg->pos.y, .plane = (uint16_t) msg->plane };
    if (!GameSrv_AcceptClientPosition(srv, agent, &client_pos)) {
        log_warn("Player %u tried to correct the position by more than allowed", player_id);
    } else {
        agent->position = client_pos;
    }

    // After a keyboard move the official servers set the move mode to 9 and
    // send the agent to where the client stopped. After CANCEL_MOVEMENT they
    // only send AGENT_STOP_MOVING.
    if (keyboard_moving) {
        GameSrv_CancelAgentMovement(agent);
        GameSrv_SetAgentMoveMode(srv, agent, AgentMoveMode_KeyboardStop);
        GameSrv_BroadcastAgentMoveToPoint(srv, agent);
    }
    return ERR_OK;
}
