#pragma once

static uint32_t GameSrv_AllocateMapItem(GameSrv *srv, const GmMapPopulation *population, int32_t idx)
{
    if (idx < 0 || population->n_items <= (size_t)idx) {
        return 0;
    }

    const GmMapItem *src = &population->items[idx];
    GmItem *item = GameSrv_AllocateItem(srv);
    item->file_id = src->file_id;
    item->item_type = src->item_type;
    item->dye_tint = src->dye_tint;
    item->dye_colors = src->dye_colors;
    item->materials = src->materials;
    item->unk1 = src->unk1;
    item->flags = src->flags;
    item->value = src->value;
    item->model_id = src->model_id;
    item->quantity = src->quantity;
    item->profession = src->has_profession ? (Profession) src->profession : Profession_None;
    assert(src->n_name <= ARRAY_SIZE(item->name.data));
    item->name.size = src->n_name;
    memcpy_u16(item->name.data, src->name, src->n_name);
    assert(src->n_modifiers <= ARRAY_SIZE(item->modifiers.data));
    item->modifiers.size = src->n_modifiers;
    memcpy_u32(item->modifiers.data, src->modifiers, src->n_modifiers);
    return item->item_id;
}

static void GameSrv_CreateMapAgent(GameSrv *srv, const GmMapPopulation *population, size_t idx)
{
    const GmMapAgent *src = &population->agents[idx];
    GmAgent *agent = GameSrv_CreateAgent(srv);
    agent->map_agent = src;
    agent->model_id = src->model_id;
    agent->agent_type = (AgentType) src->agent_type;
    agent->position = src->position;
    agent->direction = src->direction;
    agent->rotation = src->has_rotation ? src->rotation : atan2f(src->direction.y, src->direction.x);
    agent->speed_base = src->speed_base;
    agent->player_team_token = src->team_token;
    agent->effects = src->effects;
    if (src->has_level) {
        agent->level = src->level;
    }
    agent->gadget_state = src->h277;
    if (src->has_weapons) {
        agent->leadhand_item_id = GameSrv_AllocateMapItem(srv, population, src->leadhand);
        agent->offhand_item_id = GameSrv_AllocateMapItem(srv, population, src->offhand);
    }
    GameSrv_SetupMapAgentCombat(srv, population, agent);
}

// Creates the agents the official servers created before the player. It runs
// when the server loads the map so they get the lowest agent ids. The others
// wait for the first player (see GameSrv_PopulateAfterPlayer): on 490 the
// official servers create the map objects (1 to 7) then the player (8) then
// the chest and the NPCs.
int GameSrv_PopulateMap(GameSrv *srv)
{
    const GmMapPopulation *population = srv->map_static_config->population;
    srv->n_populated = 0;
    if (population == NULL) {
        return ERR_OK;
    }

    for (size_t idx = 0; idx < population->n_before_player; ++idx) {
        GameSrv_CreateMapAgent(srv, population, idx);
    }
    srv->n_populated = population->n_before_player;

    log_info(
        "Map %" PRIu32 " populated with %zu of %zu agents",
        (uint32_t) srv->district.map_id,
        population->n_before_player,
        population->n_agents);
    return ERR_OK;
}

// Creates the rest of the population once the first player's agent exists.
void GameSrv_PopulateAfterPlayer(GameSrv *srv)
{
    const GmMapPopulation *population = srv->map_static_config->population;
    if (population == NULL || population->n_agents <= srv->n_populated) {
        return;
    }

    for (size_t idx = srv->n_populated; idx < population->n_agents; ++idx) {
        GameSrv_CreateMapAgent(srv, population, idx);
    }
    srv->n_populated = population->n_agents;
}

static void GameSrv_SendItemProfession(GameSrv *srv, GameConnection *conn, GmItem *item)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_ITEM_SET_PROFESSION);
    GameSrv_ItemSetProfession *msg = &buffer->item_set_profession;
    msg->item_id = item->item_id;
    msg->profession = (uint8_t) item->profession;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

static void GameSrv_SendMapItem(GameSrv *srv, GameConnection *conn, uint32_t item_id)
{
    GmItem *item;
    if (item_id == 0 || (item = GameSrv_GetItemById(srv, item_id)) == NULL) {
        return;
    }

    GameSrv_SendCreateNamedItem(srv, conn, item);
    if (item->profession != Profession_None) {
        GameSrv_SendItemProfession(srv, conn, item);
    }
}

bool GameSrv_FlagIsSet(const uint8_t *flags, size_t idx)
{
    return idx < stbds_arrlenu(flags) && flags[idx] != 0;
}

void GameSrv_SetFlag(uint8_t **flags, size_t idx, bool value)
{
    size_t len = stbds_arrlenu(*flags);
    if (len <= idx) {
        stbds_arrsetlen(*flags, idx + 1);
        memset(*flags + len, 0, idx + 1 - len);
    }
    (*flags)[idx] = value ? 1 : 0;
}

// A door a quest stage opened is sent with the values the official servers
// open it with (GameSrv_OpenMapObject) in place of the manifest's.
static void GameSrv_SendMapObject(GameSrv *srv, GameConnection *conn, const GmMapObjectUpdate *update)
{
    bool open = GameSrv_IsMapObjectOpen(srv, update->object_id);
    // An active shrine keeps its glow when its agent comes back in range.
    bool shrine = false;
    for (size_t idx = 0; idx < stbds_arrlenu(srv->active_shrines); ++idx) {
        shrine |= srv->active_shrines[idx] == update->object_id;
    }
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | update->header);
    if (update->header == 270) {
        GameSrv_ManipulateMapObject *msg = &buffer->manipulate_map_object;
        msg->object_id = update->object_id;
        msg->value1 = open ? 16 : shrine ? 1 : (uint8_t) update->value1;
        msg->value2 = open ? 2 : shrine ? 0 : update->value2;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    } else {
        GameSrv_ManipulateMapObject2 *msg = &buffer->manipulate_map_object2;
        msg->object_id = update->object_id;
        msg->value1 = open ? 0 : update->value1;
        msg->value2 = open ? 1 : update->value2;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }
}

// The map objects that don't come with an agent. They're sent once when the
// player loads in.
void GameSrv_SendMapObjects(GameSrv *srv, GameConnection *conn)
{
    const GmMapPopulation *population = srv->map_static_config->population;
    if (population == NULL) {
        return;
    }

    for (size_t idx = 0; idx < population->n_map_objects; ++idx) {
        if (population->map_objects[idx].agent < 0) {
            GameSrv_SendMapObject(srv, conn, &population->map_objects[idx]);
        }
    }
}

// NPC_UPDATE_PROPERTIES and NPC_UPDATE_MODEL of the NPC type of an agent. The
// client keeps them for the whole instance so the official servers send each
// one once just before the first agent that needs it.
static void GameSrv_SendNpcTemplate(GameSrv *srv, GameConnection *conn, GmPlayer *player, const GmMapPopulation *population, uint32_t model_id)
{
    if ((model_id & CHAR_CLASS_BASE_MASK) != CHAR_CLASS_MONSTER_BASE) {
        return;
    }

    uint32_t npc_id = model_id & ~CHAR_CLASS_BASE_MASK;
    for (size_t idx = 0; idx < population->n_npcs; ++idx) {
        const GmNpcTemplate *npc = &population->npcs[idx];
        if (npc->npc_id != npc_id) {
            continue;
        }
        if (GameSrv_FlagIsSet(player->sent_npcs, idx)) {
            return;
        }
        GameSrv_SetFlag(&player->sent_npcs, idx, true);

        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_NPC_UPDATE_PROPERTIES);
        GameSrv_NpcUpdateProperties *props = &buffer->npc_update_properties;
        props->npc_id = npc->npc_id;
        props->file_id = npc->file_id;
        props->h0008 = npc->h0008;
        props->scale = npc->scale;
        props->h0010 = npc->h0010;
        props->flags = npc->flags;
        props->profession = npc->profession;
        props->level = npc->level;
        assert(npc->n_name <= ARRAY_SIZE(props->name));
        props->n_name = npc->n_name;
        memcpy_u16(props->name, npc->name, npc->n_name);
        GameConnection_SendMessage(conn, buffer, sizeof(*props));

        if (npc->has_model) {
            buffer = GameSrv_BuildMsg(srv, GAME_SMSG_NPC_UPDATE_MODEL);
            GameSrv_NpcUpdateModel *model = &buffer->npc_update_model;
            model->npc_id = npc->npc_id;
            assert(npc->n_model_files <= ARRAY_SIZE(model->files));
            model->n_files = npc->n_model_files;
            memcpy_u32(model->files, npc->model_files, npc->n_model_files);
            GameConnection_SendMessage(conn, buffer, sizeof(*model));
        }
        return;
    }
}

// GAME_SMSG 263 or 264 of the model of a gadget, once like the NPC types.
static void GameSrv_SendGadgetTemplate(GameSrv *srv, GameConnection *conn, GmPlayer *player, const GmMapPopulation *population, uint32_t model_id)
{
    for (size_t idx = 0; idx < population->n_gadgets; ++idx) {
        const GmGadgetTemplate *gadget = &population->gadgets[idx];
        if (gadget->model_id != model_id) {
            continue;
        }
        if (GameSrv_FlagIsSet(player->sent_gadgets, idx)) {
            return;
        }
        GameSrv_SetFlag(&player->sent_gadgets, idx, true);

        GameSrvMsg *buffer;
        if (gadget->has_info) {
            buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 263);
            GameSrv_GadgetInfo *msg = &buffer->gadget_info;
            msg->model_id = gadget->model_id;
            msg->h1 = gadget->h1;
            msg->h2 = gadget->h2;
            msg->h3 = gadget->h3;
            assert(gadget->n_name <= ARRAY_SIZE(msg->name));
            msg->n_name = gadget->n_name;
            memcpy_u16(msg->name, gadget->name, gadget->n_name);
            GameConnection_SendMessage(conn, buffer, sizeof(*msg));
        } else {
            buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 264);
            GameSrv_GadgetModel *msg = &buffer->gadget_model;
            msg->model_id = gadget->model_id;
            GameConnection_SendMessage(conn, buffer, sizeof(*msg));
        }
        return;
    }
}

// CREATE_NAMED_ITEM of a weapon the first time an agent holding it is sent.
static void GameSrv_SendMapItemOnce(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t item_id)
{
    if (item_id == 0 || GameSrv_FlagIsSet(player->sent_items, item_id)) {
        return;
    }
    GameSrv_SetFlag(&player->sent_items, item_id, true);
    GameSrv_SendMapItem(srv, conn, item_id);
}

// Sends one of the agents the map starts with in the order of the official
// servers. For an ally on 490:
//
//   NPC_UPDATE_PROPERTIES, NPC_UPDATE_MODEL, AGENT_UPDATE_NPC_NAME,
//   AGENT_CREATE_NPC, AGENT_PROPERTY_UPDATE_INT 36 (level),
//   AGENT_UPDATE_PROFESSION, AGENT_INITIAL_EFFECTS, WORLD_CREATE_AGENT,
//   CREATE_NAMED_ITEM of each weapon, NPC_UPDATE_WEAPONS then the properties.
//
// A gadget gets its model then WORLD_CREATE_AGENT and 277. The map objects of
// an agent of type 3 follow its WORLD_CREATE_AGENT. An agent sent again after
// it left the range gets the same messages but the definitions the client
// already has.
void GameSrv_SendMapAgent(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *agent)
{
    const GmMapPopulation *population = srv->map_static_config->population;
    const GmMapAgent *src = agent->map_agent;
    assert(src != NULL && population != NULL);

    if (agent->agent_type == AgentType_Gadget) {
        GameSrv_SendGadgetTemplate(srv, conn, player, population, agent->model_id);
    } else {
        GameSrv_SendNpcTemplate(srv, conn, player, population, agent->model_id);
    }

    GameSrvMsg *buffer;
    if (src->n_name != 0) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_NPC_NAME);
        GameSrv_AgentUpdateNpcName *msg = &buffer->agent_update_npc_name;
        msg->agent_id = agent->agent_id;
        assert(src->n_name <= ARRAY_SIZE(msg->name));
        msg->n_name = src->n_name;
        memcpy_u16(msg->name, src->name, src->n_name);
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }

    if (src->has_scale) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_SCALE);
        GameSrv_AgentUpdateScale *msg = &buffer->agent_update_scale;
        msg->agent_id = agent->agent_id;
        msg->scale = src->scale;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }

    if (src->is_ally) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_CREATE_NPC);
        GameSrv_AgentCreateNpc *msg = &buffer->agent_create_npc;
        msg->agent_id = agent->agent_id;
        msg->team_token = agent->player_team_token;
        msg->model_id = agent->model_id;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }

    if (src->has_level) {
        GameSrv_SendAgentLevel(srv, conn, agent);
    }

    if (src->has_profession) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_PROFESSION);
        GameSrv_AgentUpdateProfession *msg = &buffer->agent_update_profession;
        msg->agent_id = agent->agent_id;
        msg->primary_profession = src->primary;
        msg->secondary_profession = src->secondary;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }

    if (src->has_effects) {
        GameSrv_SendAgentInitialEffects(srv, conn, agent);
    }

    size_t size;
    buffer = GameSrv_BuildCreateAgentMsg(srv, agent, &size);
    GameSrv_CreateAgentMsg *create = &buffer->create_agent;
    create->h000B = src->h000B;
    create->h001E = src->h001E;
    create->h0023 = src->h0023;
    create->h0027 = src->h0027;
    create->h003F = src->h003F;
    GameConnection_SendMessage(conn, buffer, size);

    int32_t agent_idx = (int32_t)(src - population->agents);
    for (size_t idx = 0; idx < population->n_map_objects; ++idx) {
        if (population->map_objects[idx].agent == agent_idx) {
            GameSrv_SendMapObject(srv, conn, &population->map_objects[idx]);
        }
    }

    if (src->has_h277 || agent->chest_opened) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 277);
        GameSrv_Unk277 *msg = &buffer->unk277;
        msg->agent_id = agent->agent_id;
        msg->unk = agent->gadget_state;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }

    if (src->has_weapons) {
        GameSrv_SendMapItemOnce(srv, conn, player, agent->leadhand_item_id);
        GameSrv_SendMapItemOnce(srv, conn, player, agent->offhand_item_id);

        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_NPC_UPDATE_WEAPONS);
        GameSrv_NpcUpdateWeapons *msg = &buffer->npc_update_weapons;
        msg->agent_id = agent->agent_id;
        msg->leadhand_item_id = agent->leadhand_item_id;
        msg->offhand_item_id = agent->offhand_item_id;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }

    // The official servers send the float properties first (44 then 11 for
    // the ally 4916 on 490).
    for (uint32_t idx = 0; idx < src->n_float_props; ++idx) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_FLOAT);
        GameSrv_UpdateAgentFloatProperty *msg = &buffer->update_agent_float_property;
        msg->prop_id = src->float_props[idx].prop_id;
        msg->agent_id = agent->agent_id;
        uint32_t bits = src->float_props[idx].value;
        memcpy(&msg->value, &bits, sizeof(msg->value));
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }

    // The story sets the quest markers (properties 11 and 12) from the
    // character's quest log.
    bool story_marker = GameSrv_HasStoryMarker(srv, agent);
    for (uint32_t idx = 0; idx < src->n_int_props; ++idx) {
        if (story_marker && (src->int_props[idx].prop_id == 11 || src->int_props[idx].prop_id == 12)) {
            continue;
        }
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_INT);
        GameSrv_UpdateAgentIntProperty *msg = &buffer->update_agent_int_property;
        msg->prop_id = src->int_props[idx].prop_id;
        msg->agent_id = agent->agent_id;
        msg->value = src->int_props[idx].value;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }
    if (story_marker) {
        GameSrv_SendAgentStoryMarker(srv, conn, player, agent);
    }
}

// The official servers send an agent when it comes within the compass range
// of the player (5000 units) and remove it when it leaves it. The agents of
// type 3 (the map's objects such as the resurrection shrines) have twice the
// range. Measured on 490 where the agents came in at 4990 to 5030 units and
// the shrines at about 9990.
#define GM_VISIBLE_RANGE          5000.f
#define GM_VISIBLE_RANGE_OBJECTS 10000.f

static bool GameSrv_AgentInRange(const GmAgent *viewer, const GmAgent *agent)
{
    float range = agent->agent_type == 3 ? GM_VISIBLE_RANGE_OBJECTS : GM_VISIBLE_RANGE;
    float dx = agent->position.x - viewer->position.x;
    float dy = agent->position.y - viewer->position.y;
    return dx * dx + dy * dy <= range * range;
}

// Whether the client of the player has the agent. The agents of the map and
// the items on the ground only reach the players in range (see
// GameSrv_UpdateVisibleAgents) and the others such as the players' characters
// reach every player.
bool GameSrv_PlayerSeesAgent(GameSrv *srv, const GmPlayer *player, uint32_t agent_id)
{
    GmAgent *agent;
    if ((agent = GameSrv_GetAgent(srv, agent_id)) == NULL) {
        return false;
    }
    if (agent->map_agent == NULL && agent->agent_type != AgentType_Item) {
        return true;
    }
    return player != NULL && GameSrv_FlagIsSet(player->visible_agents, agent_id);
}

// Sends a message about `agent_id` (and `other_id` when it isn't 0) to the
// players whose client has the agents. The client crashes on a move of an
// agent it removed (the escort of 490 walking out of range of the player) and
// the official servers never send one.
void GameSrv_BroadcastAgentMessage(GameSrv *srv, uint32_t agent_id, uint32_t other_id, GameSrvMsg *msg, size_t size)
{
    size_t n_connections = stbds_hmlen(srv->connections);
    for (size_t idx = 0; idx < n_connections; ++idx) {
        GameConnection *conn = &srv->connections[idx].value;
        GmPlayer *player = GameSrv_GetPlayer(srv, conn->player_id);
        if (GameSrv_PlayerSeesAgent(srv, player, agent_id) &&
            (other_id == 0 || GameSrv_PlayerSeesAgent(srv, player, other_id)))
        {
            GameConnection_SendMessage(conn, msg, size);
        }
    }
}

// Sends the agents of the map that came in range of the player and removes the
// ones that left it. While the player loads in `before_player` limits it to the
// agents created before the player's which the official servers send before
// it. The others come after INSTANCE_LOAD_FINISH.
void GameSrv_UpdateVisibleAgents(GameSrv *srv, GameConnection *conn, GmPlayer *player, bool before_player)
{
    GmAgent *viewer;
    if ((viewer = GameSrv_GetAgent(srv, player->agent_id)) == NULL) {
        return;
    }

    // The agents sent by this call that turn to their heading once they're
    // all created.
    uint32_t turned[64];
    size_t n_turned = 0;
    for (size_t idx = 1; idx < srv->agents.size; ++idx) {
        GmAgent *agent = &srv->agents.buffer[idx];
        // The agents of the map and the items on the ground.
        bool on_ground = agent->agent_type == AgentType_Item && agent->map_agent == NULL;
        if (agent->agent_id != idx || (agent->map_agent == NULL && !on_ground)) {
            continue;
        }
        if (before_player && viewer->agent_id < agent->agent_id) {
            break;
        }

        bool visible = GameSrv_FlagIsSet(player->visible_agents, idx);
        bool in_range = GameSrv_AgentInRange(viewer, agent);
        if (in_range && !visible) {
            GameSrv_SetFlag(&player->visible_agents, idx, true);
            if (on_ground) {
                GameSrv_SendGroundItem(srv, conn, player, agent);
                continue;
            }
            GameSrv_SendMapAgent(srv, conn, player, agent);
            // An agent that walks into range (an escort) goes on to where it
            // was going.
            if (agent->speed != 0.f) {
                GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_MOVE_TO_POINT);
                GameSrv_MoveAgentToPoint *move = &buffer->move_agent_to_point;
                move->agent_id = agent->agent_id;
                move->dest.x = agent->destination.x;
                move->dest.y = agent->destination.y;
                move->plane = agent->destination.plane;
                move->current_plane = agent->position.plane;
                GameConnection_SendMessage(conn, buffer, sizeof(*move));
            } else if (agent->map_agent->has_rotation && n_turned < ARRAY_SIZE(turned)) {
                turned[n_turned++] = agent->agent_id;
            }
        } else if (!in_range && visible) {
            GameSrv_SetFlag(&player->visible_agents, idx, false);
            GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_WORLD_REMOVE_AGENT);
            GameSrv_AgentRemove *remove = &buffer->agent_remove;
            remove->agent_id = agent->agent_id;
            GameConnection_SendMessage(conn, buffer, sizeof(*remove));
        }
    }

    for (size_t idx = 0; idx < n_turned; ++idx) {
        GmAgent *agent = GameSrv_GetAgent(srv, turned[idx]);
        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_UPDATE_ROTATION);
        GameSrv_UpdateAgentRotation *msg = &buffer->update_agent_rotation;
        msg->agent_id = agent->agent_id;
        msg->rotation = agent->rotation;
        msg->turn_speed = GM_AGENT_TURN_SPEED;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }
}
