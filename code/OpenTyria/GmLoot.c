#pragma once

// Chests, items on the ground, gold and equipment. What the official servers
// sent on 490 in the recorded session (see GmLoot.h):
//
//   INTERACT_GADGET [chest]    AGENT_UPDATE_DESTINATION [player, chest, ..,
//                              chest] when the player has to walk there. Once
//                              it's there: GAME_SMSG 277 [chest, 35] then for
//                              each item CREATE_NAMED_ITEM, ITEM_UPDATE_OWNER
//                              [item, player, 600.0], ITEM_SET_PROFESSION,
//                              ITEM_DROP_SOURCE [item agent, chest] and
//                              WORLD_CREATE_AGENT (type 4) where the chest is.
//   INTERACT_ITEM [item agent] The walk the same way. Then property 8 [player,
//                              1] (back to 0 1 s after the last pickup),
//                              property 39 [player, item agent], the chat line
//                              "you pick up", GAME_SMSG 345 [item, player],
//                              ITEM_MOVED_TO_LOCATION to the first free slot
//                              of the bags (or UPDATE_GOLD_CHARACTER [1,
//                              amount] for gold), AGENT_STOP_MOVING after a
//                              walk and WORLD_REMOVE_AGENT.
//   EQUIP_ITEM [item]          ITEM_CHANGE_LOCATION [1, item, equipped bag,
//                              slot] then for a weapon GAME_SMSG 111 [player,
//                              0, item].
//
// The gold a mob drops for the party comes with ITEM_DROP_SOURCE [item agent,
// mob]. Its pickup sends property 39 [player, 0] and another chat line after
// UPDATE_GOLD_CHARACTER. A gold item is defined with ITEM_UPDATE in place of
// CREATE_NAMED_ITEM when the client already had its item id (the official
// servers reuse the ids of the items picked up).

// The model and the texts of gold on the ground (ITEM_UPDATE on 490).
#define GM_GOLD_FILE_ID  97552
#define GM_GOLD_MODEL_ID 2511
#define GM_GOLD_FLAGS    0x20080001
static const uint16_t gm_gold_name[] = {0x2520, 0xA92A, 0xCDF4, 0x3A6A};

// "You pick up %item%." and "You receive %amount% Gold." (the gold a mob
// dropped for the party).
static const uint16_t gm_text_pick_up[] = {0x07FC, 0xC559, 0xA2E7, 0x05E3, 0x010A, 0x0108, 0x010A};
static const uint16_t gm_text_receive_gold[] = {0x07DF, 0xC868, 0xCA88, 0x54A4, 0x010A, 0x0AC2};
// "%number% %item%" for more than one item or gold.
static const uint16_t gm_text_count = 0x0A35;

// GmText.c comes after this file.
#define GM_LOOT_WORD_BASE  0x0100
#define GM_LOOT_WORD_MORE  0x8000
#define GM_LOOT_WORD_RANGE (GM_LOOT_WORD_MORE - GM_LOOT_WORD_BASE)
#define GM_LOOT_TERM       0x0001

// Appends a number of an encoded text: 0x101 then the value in words of
// GM_LOOT_WORD_RANGE with GM_LOOT_WORD_MORE on all but the last.
static size_t GmLoot_PutNumber(uint16_t *dst, size_t len, size_t max, uint32_t value)
{
    uint16_t words[4];
    size_t n_words = 0;
    do {
        words[n_words++] = (uint16_t)(GM_LOOT_WORD_BASE + value % GM_LOOT_WORD_RANGE);
        value /= GM_LOOT_WORD_RANGE;
    } while (value != 0 && n_words < ARRAY_SIZE(words));
    if (len < max) {
        dst[len++] = 0x0101;
    }
    for (size_t idx = n_words; idx-- > 0 && len < max;) {
        dst[len++] = idx != 0 ? (uint16_t)(words[idx] | GM_LOOT_WORD_MORE) : words[idx];
    }
    return len;
}

static size_t GmLoot_Put(uint16_t *dst, size_t len, size_t max, const uint16_t *src, size_t n_src)
{
    for (size_t idx = 0; idx < n_src && len < max; ++idx) {
        dst[len++] = src[idx];
    }
    return len;
}

static void GmLoot_SendChat(GameSrv *srv, GameConnection *conn, GmPlayer *player, const uint16_t *text, size_t len)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_CHAT_MESSAGE_CORE);
    GameSrv_ChatMessageCore *core = &buffer->chat_message_core;
    core->msg_len = (uint32_t)GmLoot_Put(core->msg_buf, 0, ARRAY_SIZE(core->msg_buf), text, len);
    GameConnection_SendMessage(conn, buffer, sizeof(*core));

    buffer = GameSrv_BuildMsg(srv, GAME_SMSG_CHAT_MESSAGE_SERVER);
    GameSrv_ChatMessageServer *server = &buffer->chat_message_server;
    server->some_id = player->player_id;
    server->channel = Channel_Global;
    GameConnection_SendMessage(conn, buffer, sizeof(*server));
}

static void GmLoot_SendPickUpChat(GameSrv *srv, GameConnection *conn, GmPlayer *player, const GmItem *item)
{
    uint16_t text[CHAT_MESSAGE_FRAGMENT_MAX_LENGTH];
    size_t max = ARRAY_SIZE(text);
    size_t len = GmLoot_Put(text, 0, max, gm_text_pick_up, ARRAY_SIZE(gm_text_pick_up));
    bool counted = item->item_type == ItemType_Coins || 1 < item->quantity;
    if (counted) {
        len = GmLoot_Put(text, len, max, &gm_text_count, 1);
        len = GmLoot_PutNumber(text, len, max, item->quantity);
        uint16_t segment = 0x010A;
        len = GmLoot_Put(text, len, max, &segment, 1);
    }
    len = GmLoot_Put(text, len, max, item->name.data, item->name.size);
    static const uint16_t end[] = {GM_LOOT_TERM, GM_LOOT_TERM, GM_LOOT_TERM};
    len = GmLoot_Put(text, len, max, end, counted ? 3 : 2);
    GmLoot_SendChat(srv, conn, player, text, len);
}

static void GmLoot_SendReceiveGoldChat(GameSrv *srv, GameConnection *conn, GmPlayer *player, uint32_t amount)
{
    uint16_t text[CHAT_MESSAGE_FRAGMENT_MAX_LENGTH];
    size_t max = ARRAY_SIZE(text);
    size_t len = GmLoot_Put(text, 0, max, gm_text_receive_gold, ARRAY_SIZE(gm_text_receive_gold));
    len = GmLoot_PutNumber(text, len, max, amount);
    uint16_t end = GM_LOOT_TERM;
    len = GmLoot_Put(text, len, max, &end, 1);
    GmLoot_SendChat(srv, conn, player, text, len);
}

static void GmLoot_SendIntProp(GameSrv *srv, GameConnection *conn, uint32_t prop_id, uint32_t agent_id, uint32_t value)
{
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_PROPERTY_UPDATE_INT);
    GameSrv_UpdateAgentIntProperty *msg = &buffer->update_agent_int_property;
    msg->prop_id = prop_id;
    msg->agent_id = agent_id;
    msg->value = value;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

// The connection of every player in game that sees the agent.
static size_t GmLoot_Viewers(GameSrv *srv, const GmAgent *agent, GmPlayer **result, size_t max)
{
    size_t count = 0;
    for (size_t idx = 1; idx < srv->players.size && count < max; ++idx) {
        GmPlayer *player = &srv->players.buffer[idx];
        if (player->player_id == idx && player->in_game && GameSrv_FlagIsSet(player->visible_agents, agent->agent_id)) {
            result[count++] = player;
        }
    }
    return count;
}

GmItem* GameSrv_CreateGoldItem(GameSrv *srv, uint32_t amount)
{
    GmItem *item = GameSrv_AllocateItem(srv);
    item->file_id = GM_GOLD_FILE_ID;
    item->item_type = ItemType_Coins;
    item->flags = GM_GOLD_FLAGS;
    item->value = amount;
    item->model_id = GM_GOLD_MODEL_ID;
    item->quantity = amount;
    item->name.size = ARRAY_SIZE(gm_gold_name);
    memcpy_u16(item->name.data, gm_gold_name, ARRAY_SIZE(gm_gold_name));
    return item;
}

void GameSrv_SendGroundItem(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *agent)
{
    GmItem *item;
    if ((item = GameSrv_GetItemById(srv, agent->model_id)) == NULL) {
        log_error("Item agent %" PRIu32 " has no item %" PRIu32, agent->agent_id, agent->model_id);
        return;
    }

    size_t size;
    GameSrvMsg *buffer = GameSrv_BuildCreateNamedItem(srv, item, &size);
    if (GameSrv_FlagIsSet(player->sent_items, item->item_id)) {
        buffer->header = GAME_SMSG_ITEM_UPDATE;
    }
    GameConnection_SendMessage(conn, buffer, size);
    GameSrv_SetFlag(&player->sent_items, item->item_id, true);

    if (agent->item_owner_id != 0) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_ITEM_UPDATE_OWNER);
        GameSrv_ItemUpdateOwner *owner = &buffer->item_update_owner;
        owner->item_id = item->item_id;
        owner->agent_id = (uint16_t)agent->item_owner_id;
        owner->time = GM_ITEM_OWNER_TIME;
        GameConnection_SendMessage(conn, buffer, sizeof(*owner));
    }

    if (item->profession != Profession_None) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_ITEM_SET_PROFESSION);
        GameSrv_ItemSetProfession *prof = &buffer->item_set_profession;
        prof->item_id = item->item_id;
        prof->profession = item->profession;
        GameConnection_SendMessage(conn, buffer, sizeof(*prof));
    }

    if (agent->drop_source_id != 0) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_ITEM_DROP_SOURCE);
        GameSrv_ItemDropSource *source = &buffer->item_drop_source;
        source->item_agent_id = (uint16_t)agent->agent_id;
        source->source_agent_id = (uint16_t)agent->drop_source_id;
        GameConnection_SendMessage(conn, buffer, sizeof(*source));
    }

    GameSrv_SendCreateAgent(srv, conn, agent);
}

GmAgent* GameSrv_DropOnGround(GameSrv *srv, uint32_t item_id, GmPos pos, uint32_t owner_id, uint32_t source_id)
{
    GmAgent *agent = GameSrv_CreateAgent(srv);
    agent->agent_type = AgentType_Item;
    agent->model_id = item_id;
    agent->position = pos;
    agent->direction = (Vec2f) {1.f, 0.f};
    agent->item_owner_id = owner_id;
    agent->drop_source_id = source_id;

    for (size_t idx = 1; idx < srv->players.size; ++idx) {
        GmPlayer *player = &srv->players.buffer[idx];
        GmAgent *viewer;
        GameConnection *conn;
        if (player->player_id != idx || !player->in_game ||
            (viewer = GameSrv_GetAgent(srv, player->agent_id)) == NULL ||
            (conn = GameSrv_GetConnection(srv, player->conn_token)) == NULL ||
            !GameSrv_AgentInRange(viewer, agent))
        {
            continue;
        }
        GameSrv_SetFlag(&player->visible_agents, agent->agent_id, true);
        GameSrv_SendGroundItem(srv, conn, player, agent);
    }
    return agent;
}

// Removes the item agent from the ground (the item stays).
static void GmLoot_RemoveFromGround(GameSrv *srv, GmAgent *agent)
{
    GmPlayer *viewers[64];
    size_t n_viewers = GmLoot_Viewers(srv, agent, viewers, ARRAY_SIZE(viewers));
    for (size_t idx = 0; idx < n_viewers; ++idx) {
        GameSrv_SetFlag(&viewers[idx]->visible_agents, agent->agent_id, false);
        GameConnection *conn = GameSrv_GetConnection(srv, viewers[idx]->conn_token);
        if (conn != NULL) {
            GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_WORLD_REMOVE_AGENT);
            GameSrv_AgentRemove *remove = &buffer->agent_remove;
            remove->agent_id = agent->agent_id;
            GameConnection_SendMessage(conn, buffer, sizeof(*remove));
        }
    }
    uint32_t agent_id = agent->agent_id;
    agent->agent_id = 0;
    array_reset(&agent->waypoints);
    GmIdFree(&srv->agents.base, agent_id, sizeof(srv->agents.buffer[0]));
}

void GameSrv_SaveBagSlot(GameSrv *srv, GmPlayer *player, const GmBag *bag, uint8_t slot)
{
    if (uuid_is_null(&player->char_id) || GmBag_IsVolatile(bag->bag_model_id)) {
        return;
    }
    int err;
    if ((err = Db_DeleteItem(&srv->database, player->account_id, player->char_id, (uint8_t)bag->bag_model_id, slot)) != 0) {
        log_error("Failed to delete the item at slot %u of bag %d", (unsigned)slot, (int)bag->bag_model_id);
        return;
    }
    GmItem *item;
    if (bag->items[slot] == 0 || (item = GameSrv_GetItemById(srv, bag->items[slot])) == NULL) {
        return;
    }
    DbItem dbitem;
    GameSrv_FillDbItem(player, bag, slot, item, &dbitem);
    if ((err = Db_CreateItem(&srv->database, &dbitem)) != 0) {
        log_error("Failed to save item %" PRIu32 " at slot %u of bag %d", item->item_id, (unsigned)slot, (int)bag->bag_model_id);
    }
}

void GameSrv_SendCharacterGold(GameSrv *srv, GameConnection *conn, GmPlayer *player)
{
    // The official servers leave it out when the character has none.
    if (player->character.gold == 0) {
        return;
    }
    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_UPDATE_GOLD_CHARACTER);
    GameSrv_UpdateGold *msg = &buffer->update_gold;
    msg->stream = 1;
    msg->gold = player->character.gold;
    GameConnection_SendMessage(conn, buffer, sizeof(*msg));
}

void GameSrv_OpenGadget(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *gadget)
{
    const GmMapAgent *src = gadget->map_agent;
    const GmMapPopulation *population = srv->map_static_config->population;
    if (src == NULL || population == NULL || !src->is_chest) {
        log_info("Player %u interacts with gadget %" PRIu32 " which isn't a chest", (unsigned)player->player_id, gadget->agent_id);
        return;
    }
    if (gadget->chest_opened) {
        return;
    }
    gadget->chest_opened = true;
    gadget->gadget_state = src->chest_h277;

    GmPlayer *viewers[64];
    size_t n_viewers = GmLoot_Viewers(srv, gadget, viewers, ARRAY_SIZE(viewers));
    for (size_t idx = 0; idx < n_viewers; ++idx) {
        GameConnection *viewer_conn = GameSrv_GetConnection(srv, viewers[idx]->conn_token);
        if (viewer_conn == NULL) {
            continue;
        }
        GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 277);
        GameSrv_Unk277 *msg = &buffer->unk277;
        msg->agent_id = gadget->agent_id;
        msg->unk = gadget->gadget_state;
        GameConnection_SendMessage(viewer_conn, buffer, sizeof(*msg));
    }

    // 490's chest gave a Dervish a scythe, a Warrior a sword and a Ranger a
    // bow. A profession that wasn't recorded gets the first one's.
    uint32_t primary = player->character.primary_profession;
    uint8_t profession = 0;
    for (uint32_t idx = 0; idx < src->n_chest_drops; ++idx) {
        uint8_t drop_profession = src->chest_drop_professions[idx];
        if (drop_profession == primary) {
            profession = drop_profession;
            break;
        }
        if (profession == 0) {
            profession = drop_profession;
        }
    }
    for (uint32_t idx = 0; idx < src->n_chest_drops; ++idx) {
        if (src->chest_drop_professions[idx] != 0 && src->chest_drop_professions[idx] != profession) {
            continue;
        }
        uint32_t item_id = GameSrv_AllocateMapItem(srv, population, src->chest_drops[idx]);
        if (item_id != 0) {
            GameSrv_DropOnGround(srv, item_id, gadget->position, player->agent_id, gadget->agent_id);
        }
    }

    GameSrv_RunStoryItemEvent(srv, conn, player, GmStoryItem_Open, 0, GameSrv_AgentPopulationIndex(srv, gadget));
}

// The first free slot of the backpack, the belt pouch and the bags.
static bool GmLoot_FindFreeSlot(GmBagArray *bags, GmBag **out_bag, uint8_t *out_slot)
{
    for (BagModelId bag_id = BagModelId_Backpack; bag_id <= BagModelId_Bag2; ++bag_id) {
        GmBag *bag = &bags->bags[bag_id];
        if (!IsValidBag(bag)) {
            continue;
        }
        for (uint8_t slot = 0; slot < bag->slot_count; ++slot) {
            if (bag->items[slot] == 0) {
                *out_bag = bag;
                *out_slot = slot;
                return true;
            }
        }
    }
    return false;
}

void GameSrv_PickUpItem(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *item_agent, bool walked)
{
    GmItem *item;
    if ((item = GameSrv_GetItemById(srv, item_agent->model_id)) == NULL) {
        log_error("Item agent %" PRIu32 " has no item %" PRIu32, item_agent->agent_id, item_agent->model_id);
        return;
    }
    if (item_agent->item_owner_id != 0 && item_agent->item_owner_id != player->agent_id) {
        log_info("Player %u can't pick up item %" PRIu32 " of agent %" PRIu32,
            (unsigned)player->player_id, item->item_id, item_agent->item_owner_id);
        return;
    }
    bool is_gold = item->item_type == ItemType_Coins;
    GmBag *bag = NULL;
    uint8_t slot = 0;
    if (!is_gold && !GmLoot_FindFreeSlot(&player->bags, &bag, &slot)) {
        log_info("Player %u has no room for item %" PRIu32, (unsigned)player->player_id, item->item_id);
        return;
    }

    if (player->pickup_end_ms == 0) {
        GmLoot_SendIntProp(srv, conn, AgentProperty_FreezePlayer, player->agent_id, 1);
    }
    player->pickup_end_ms = srv->current_frame_time + GM_PICKUP_BUSY_MS;

    // The gold a mob dropped for the party.
    bool shared_gold = is_gold && item_agent->drop_source_id != 0;
    GmLoot_SendIntProp(srv, conn, AgentProperty_PickUpItem, player->agent_id, shared_gold ? 0 : item_agent->agent_id);
    if (!shared_gold) {
        GmLoot_SendPickUpChat(srv, conn, player, item);
    }

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 345);
    GameSrv_Unk345 *picked = &buffer->unk345;
    picked->item_id = item->item_id;
    picked->agent_id = (uint16_t)player->agent_id;
    GameConnection_SendMessage(conn, buffer, sizeof(*picked));

    uint32_t model_id = item->model_id;
    if (is_gold) {
        uint32_t amount = item->quantity;
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_UPDATE_GOLD_CHARACTER);
        GameSrv_UpdateGold *gold = &buffer->update_gold;
        gold->stream = 1;
        gold->gold = amount;
        GameConnection_SendMessage(conn, buffer, sizeof(*gold));
        if (shared_gold) {
            GmLoot_SendReceiveGoldChat(srv, conn, player, amount);
        }

        player->character.gold += amount;
        if (!uuid_is_null(&player->char_id) &&
            Db_UpdateCharacterGold(&srv->database, player->account_id, player->char_id, player->character.gold) != 0)
        {
            log_error("Failed to save the gold of player %u", (unsigned)player->player_id);
        }
        GameSrv_FreeItemId(srv, item->item_id);
    } else {
        bag->items[slot] = item->item_id;
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_ITEM_MOVED_TO_LOCATION);
        GameSrv_ItemMoveToLocation *moved = &buffer->item_move_to_location;
        moved->stream_id = 1;
        moved->item_id = item->item_id;
        moved->bag_id = bag->bag_id;
        moved->slot = slot;
        GameConnection_SendMessage(conn, buffer, sizeof(*moved));
        GameSrv_SaveBagSlot(srv, player, bag, slot);
    }

    if (walked) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_AGENT_STOP_MOVING);
        GameSrv_AgentStopMoving *stop = &buffer->agent_stop_moving;
        stop->agent_id = player->agent_id;
        GameConnection_SendMessage(conn, buffer, sizeof(*stop));
    }
    GmLoot_RemoveFromGround(srv, item_agent);

    GameSrv_RunStoryItemEvent(srv, conn, player, GmStoryItem_Pickup, model_id, -1);
}

void GameSrv_UpdatePickups(GameSrv *srv)
{
    for (size_t idx = 1; idx < srv->players.size; ++idx) {
        GmPlayer *player = &srv->players.buffer[idx];
        if (player->player_id != idx || player->pickup_end_ms == 0 || srv->current_frame_time < player->pickup_end_ms) {
            continue;
        }
        player->pickup_end_ms = 0;
        GameConnection *conn = GameSrv_GetConnection(srv, player->conn_token);
        if (conn != NULL) {
            GmLoot_SendIntProp(srv, conn, AgentProperty_FreezePlayer, player->agent_id, 0);
        }
    }
}

// The agent the player interacts with when it sees it. Further than
// GM_INTERACT_RANGE the player walks there first.
static GmAgent* GmLoot_InteractTarget(GameSrv *srv, uint32_t player_id, uint32_t agent_id, AgentType type,
    GmPlayer **player, GameConnection **conn, GmAgent **player_agent)
{
    if (!GameSrv_StoryPlayer(srv, player_id, player, conn, player_agent)) {
        return NULL;
    }
    GmAgent *agent;
    if ((agent = GameSrv_GetAgent(srv, agent_id)) == NULL || agent->agent_type != type ||
        !GameSrv_FlagIsSet((*player)->visible_agents, agent_id))
    {
        log_warn("Player %" PRIu32 " interacts with agent %" PRIu32 " it doesn't see", player_id, agent_id);
        return NULL;
    }
    return agent;
}

int GameSrv_HandleInteractGadget(GameSrv *srv, uint32_t player_id, GameSrv_InteractAgent *msg)
{
    GmPlayer *player;
    GameConnection *conn;
    GmAgent *player_agent;
    GmAgent *gadget = GmLoot_InteractTarget(srv, player_id, msg->agent_id, AgentType_Gadget, &player, &conn, &player_agent);
    if (gadget == NULL) {
        return ERR_OK;
    }
    GameSrv_CloseDialog(player);
    if (GameSrv_AgentDistance(player_agent, gadget) <= GM_INTERACT_RANGE) {
        player->interact_agent_id = 0;
        GameSrv_OpenGadget(srv, conn, player, gadget);
    } else {
        GameSrv_WalkToInteract(srv, conn, player, player_agent, gadget, GmInteract_Gadget);
    }
    return ERR_OK;
}

int GameSrv_HandleInteractItem(GameSrv *srv, uint32_t player_id, GameSrv_InteractAgent *msg)
{
    GmPlayer *player;
    GameConnection *conn;
    GmAgent *player_agent;
    GmAgent *item_agent = GmLoot_InteractTarget(srv, player_id, msg->agent_id, AgentType_Item, &player, &conn, &player_agent);
    if (item_agent == NULL) {
        return ERR_OK;
    }
    GameSrv_CloseDialog(player);
    if (GameSrv_AgentDistance(player_agent, item_agent) <= GM_INTERACT_RANGE) {
        player->interact_agent_id = 0;
        GameSrv_PickUpItem(srv, conn, player, item_agent, false);
    } else {
        GameSrv_WalkToInteract(srv, conn, player, player_agent, item_agent, GmInteract_Item);
    }
    return ERR_OK;
}

int GameSrv_HandleEquipItem(GameSrv *srv, uint32_t player_id, GameSrv_EquipItem *msg)
{
    GmPlayer *player;
    GameConnection *conn;
    GmAgent *player_agent;
    if (!GameSrv_StoryPlayer(srv, player_id, &player, &conn, &player_agent)) {
        return ERR_OK;
    }

    GmBag *from;
    uint8_t from_slot;
    GmItem *item;
    if (msg->item_id == 0 || !GmBag_FindItem(&player->bags, msg->item_id, &from, &from_slot) ||
        (item = GameSrv_GetItemById(srv, msg->item_id)) == NULL)
    {
        log_warn("Player %" PRIu32 " equips item %" PRIu32 " it doesn't have in its bags", player_id, msg->item_id);
        return ERR_OK;
    }
    EquippedItemSlot slot;
    if (GetBagSlotForItemType(item->item_type, &slot) != 0) {
        log_warn("Player %" PRIu32 " equips item %" PRIu32 " of type %d that can't be equipped", player_id, msg->item_id, (int)item->item_type);
        return ERR_OK;
    }

    // The item that was equipped takes the place of the new one.
    GmBag *equipped = &player->bags.equipped_items;
    uint32_t previous = equipped->items[slot];
    equipped->items[slot] = item->item_id;
    from->items[from_slot] = previous;

    GameSrvMsg *buffer = GameSrv_BuildMsg(srv, GAME_SMSG_ITEM_CHANGE_LOCATION);
    GameSrv_ItemMoveToLocation *change = &buffer->item_move_to_location;
    change->stream_id = 1;
    change->item_id = item->item_id;
    change->bag_id = equipped->bag_id;
    change->slot = (uint8_t)slot;
    GameConnection_SendMessage(conn, buffer, sizeof(*change));
    if (previous != 0) {
        // Not recorded: the character of the session had no weapon.
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_ITEM_CHANGE_LOCATION);
        change = &buffer->item_move_to_location;
        change->stream_id = 1;
        change->item_id = previous;
        change->bag_id = from->bag_id;
        change->slot = from_slot;
        GameConnection_SendMessage(conn, buffer, sizeof(*change));
    }

    if (slot == EquippedItemSlot_Weapon) {
        buffer = GameSrv_BuildMsg(srv, GAME_SMSG_MASK | 111);
        GameSrv_Unk111 *weapon = &buffer->unk111;
        weapon->agent_id = player->agent_id;
        weapon->slot = 0;
        weapon->item_id = item->item_id;
        GameConnection_SendMessage(conn, buffer, sizeof(*weapon));
    }

    GameSrv_SaveBagSlot(srv, player, equipped, (uint8_t)slot);
    GameSrv_SaveBagSlot(srv, player, from, from_slot);

    GameSrv_RunStoryItemEvent(srv, conn, player, GmStoryItem_Equip, item->model_id, -1);
    return ERR_OK;
}
