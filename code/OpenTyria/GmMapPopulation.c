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

// Creates the agents the map starts with. It runs when the server loads the
// map so they get the lowest agent ids like on the official servers.
int GameSrv_PopulateMap(GameSrv *srv)
{
    const GmMapPopulation *population = srv->map_static_config->population;
    if (population == NULL) {
        return ERR_OK;
    }

    for (size_t idx = 0; idx < population->n_agents; ++idx) {
        const GmMapAgent *src = &population->agents[idx];
        GmAgent *agent = GameSrv_CreateAgent(srv);
        agent->map_agent = src;
        agent->model_id = src->model_id;
        agent->agent_type = (AgentType) src->agent_type;
        agent->position = src->position;
        agent->direction = src->direction;
        agent->rotation = atan2f(src->direction.y, src->direction.x);
        agent->speed_base = src->speed_base;
        agent->player_team_token = src->team_token;
        agent->effects = src->effects;
        if (src->has_weapons) {
            agent->leadhand_item_id = GameSrv_AllocateMapItem(srv, population, src->leadhand);
            agent->offhand_item_id = GameSrv_AllocateMapItem(srv, population, src->offhand);
        }
    }

    log_info(
        "Map %" PRIu32 " populated with %zu agents",
        (uint32_t) srv->district.map_id,
        population->n_agents);
    return ERR_OK;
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

// The NPC types, the gadget models, the NPCs' weapons and the map objects. The client keeps them
// for the whole instance so they're sent once when the player loads in. The
// official servers send each one just before the first agent that needs it.
void GameSrv_SendMapDefinitions(GameSrv *srv, GameConnection *conn)
{
    const GmMapPopulation *population = srv->map_static_config->population;
    if (population == NULL) {
        return;
    }

    for (size_t idx = 0; idx < population->n_npcs; ++idx) {
        const GmNpcTemplate *npc = &population->npcs[idx];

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
    }

    for (size_t idx = 0; idx < population->n_gadgets; ++idx) {
        const GmGadgetTemplate *gadget = &population->gadgets[idx];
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
    }

    for (size_t idx = 1; idx < srv->agents.size; ++idx) {
        GmAgent *agent = &srv->agents.buffer[idx];
        if (agent->agent_id != idx || agent->map_agent == NULL) {
            continue;
        }
        GameSrv_SendMapItem(srv, conn, agent->leadhand_item_id);
        GameSrv_SendMapItem(srv, conn, agent->offhand_item_id);
    }

    for (size_t idx = 0; idx < population->n_map_objects; ++idx) {
        const GmMapObjectUpdate *update = &population->map_objects[idx];
        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | update->header);
        if (update->header == 270) {
            GameSrv_ManipulateMapObject *msg = &buffer->manipulate_map_object;
            msg->object_id = update->object_id;
            msg->value1 = (uint8_t) update->value1;
            msg->value2 = update->value2;
            GameConnection_SendMessage(conn, buffer, sizeof(*msg));
        } else {
            GameSrv_ManipulateMapObject2 *msg = &buffer->manipulate_map_object2;
            msg->object_id = update->object_id;
            msg->value1 = update->value1;
            msg->value2 = update->value2;
            GameConnection_SendMessage(conn, buffer, sizeof(*msg));
        }
    }
}

// Sends one of the agents the map starts with in the order of the official
// servers.
void GameSrv_SendMapAgent(GameSrv *srv, GameConnection *conn, GmAgent *agent)
{
    const GmMapAgent *src = agent->map_agent;
    assert(src != NULL);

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

    if (src->has_h277) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 277);
        GameSrv_Unk277 *msg = &buffer->unk277;
        msg->agent_id = agent->agent_id;
        msg->unk = src->h277;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }

    if (src->has_weapons) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_NPC_UPDATE_WEAPONS);
        GameSrv_NpcUpdateWeapons *msg = &buffer->npc_update_weapons;
        msg->agent_id = agent->agent_id;
        msg->leadhand_item_id = agent->leadhand_item_id;
        msg->offhand_item_id = agent->offhand_item_id;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }

    for (uint32_t idx = 0; idx < src->n_int_props; ++idx) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_INT);
        GameSrv_UpdateAgentIntProperty *msg = &buffer->update_agent_int_property;
        msg->prop_id = src->int_props[idx].prop_id;
        msg->agent_id = agent->agent_id;
        msg->value = src->int_props[idx].value;
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }

    for (uint32_t idx = 0; idx < src->n_float_props; ++idx) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_FLOAT);
        GameSrv_UpdateAgentFloatProperty *msg = &buffer->update_agent_float_property;
        msg->prop_id = src->float_props[idx].prop_id;
        msg->agent_id = agent->agent_id;
        uint32_t bits = src->float_props[idx].value;
        memcpy(&msg->value, &bits, sizeof(msg->value));
        GameConnection_SendMessage(conn, buffer, sizeof(*msg));
    }
}
