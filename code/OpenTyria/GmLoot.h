#pragma once

// Chests, items on the ground, gold and equipment (see GmLoot.c).

// How long the player stays frozen (property 8) after a pickup.
#define GM_PICKUP_BUSY_MS 1000
// ITEM_UPDATE_OWNER of an item a chest or a mob drops for a player.
#define GM_ITEM_OWNER_TIME 600.f

// Puts the item on the ground at `pos` and sends it to the players that see
// the place. `owner_id` is the agent it's for and `source_id` the agent it
// came from (0 for none).
GmAgent* GameSrv_DropOnGround(GameSrv *srv, uint32_t item_id, GmPos pos, uint32_t owner_id, uint32_t source_id);
// The gold a mob drops: `amount` coins on the ground.
GmItem*  GameSrv_CreateGoldItem(GameSrv *srv, uint32_t amount);
void     GameSrv_SendGroundItem(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *agent);

// The player opens the chest it's next to.
void GameSrv_OpenGadget(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *gadget);
// The player picks up the item it's next to. `walked` when it walked there.
void GameSrv_PickUpItem(GameSrv *srv, GameConnection *conn, GmPlayer *player, GmAgent *item_agent, bool walked);

// UPDATE_GOLD_CHARACTER with the character's gold while the map loads.
void GameSrv_SendCharacterGold(GameSrv *srv, GameConnection *conn, GmPlayer *player);
// Writes the item at the slot (or its absence) to the database.
void GameSrv_SaveBagSlot(GameSrv *srv, GmPlayer *player, const GmBag *bag, uint8_t slot);
// Sets property 8 of the players back to 0 once their pickups are over.
void GameSrv_UpdatePickups(GameSrv *srv);

int GameSrv_HandleInteractGadget(GameSrv *srv, uint32_t player_id, GameSrv_InteractAgent *msg);
int GameSrv_HandleInteractItem(GameSrv *srv, uint32_t player_id, GameSrv_InteractAgent *msg);
int GameSrv_HandleEquipItem(GameSrv *srv, uint32_t player_id, GameSrv_EquipItem *msg);
