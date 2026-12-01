#pragma once

// Mobs, attacks, deaths, drops and resurrection (see GmCombat.c).

// One pip of energy regeneration: a Dervish's 4 pips were 0.0528 of 25 energy
// per second, a Ranger's 3 pips 0.0396 of 25 and a Warrior's 2 pips 0.033 of
// 20.
#define GM_COMBAT_ENERGY_PER_PIP 0.33f

// A mob of a hostile team ('mon1' and the other 'mon' teams).
bool GameSrv_IsHostile(const GmAgent *agent);
// Gives a mob of the map its health and the recorded combat of its NPC type.
void GameSrv_SetupMapAgentCombat(GameSrv *srv, const GmMapPopulation *population, GmAgent *agent);

// The max health and energy of a player's agent at its profession, level and
// morale and its energy regeneration (property 43) for `energy_max`.
uint32_t GameSrv_PlayerMaxHealth(const GmPlayer *player);
uint32_t GameSrv_PlayerMaxEnergy(const GmPlayer *player);
float    GameSrv_PlayerEnergyPerSec(const GmPlayer *player, uint32_t energy_max);

int  GameSrv_HandleAttackAgent(GameSrv *srv, uint32_t player_id, GameSrv_AttackAgent *msg);
// A move of the player stops its attack.
void GameSrv_CancelPlayerAttack(GameSrv *srv, GmPlayer *player);
// The attacks, the mobs, the bodies, the resurrections and the natural
// regeneration. Runs every frame.
void GameSrv_UpdateCombat(GameSrv *srv);
// Kills the agent. `killer` may be NULL.
void GameSrv_KillAgent(GameSrv *srv, GmAgent *agent, GmAgent *killer);
