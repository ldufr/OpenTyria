#pragma once

// Walks the client's structures to find the game
// contexts, the agents and the pathing maps.

typedef struct RtArray {
    uint32_t buf;
    uint32_t cap;
    uint32_t len;
    uint32_t param;
} RtArray;

typedef struct RtGw {
    RtProcess *proc;
    uint32_t   ctx;
    uint32_t   agent_ptr;
    uint32_t   camera_ptr;
} RtGw;

static bool RtGw_Init(RtGw *gw, RtProcess *proc)
{
    memset(gw, 0, sizeof(*gw));
    gw->proc = proc;

    RtScanner scanner;
    if (!Rt_ScannerInit(&scanner, proc))
        return false;

    bool ok = true;
    uint32_t tmp;
    if (ok && (ok = Rt_ScannerFind(&scanner, "\x50\x6A\x0F\x6A\x00\xFF\x35", +7, &tmp)))
        ok = RT_READ(proc, tmp, &gw->ctx);
    if (ok && (ok = Rt_ScannerFind(&scanner, "\x8b\x0c\x90\x85\xc9\x74\x19", -0x4, &tmp)))
        ok = RT_READ(proc, tmp, &gw->agent_ptr);
    if (ok && (ok = Rt_ScannerFind(&scanner, "\xD9\x45\x08\xFF\x75\x10\xFF\x75\x0C\x51\xB9", +0xB, &tmp)))
        ok = RT_READ(proc, tmp, &gw->camera_ptr);

    Rt_ScannerFree(&scanner);
    return ok;
}

static bool RtGw_GetGameCtx(RtGw *gw, uint32_t *result)
{
    uint32_t tmp;
    return RT_READ(gw->proc, gw->ctx, &tmp) && RT_READ(gw->proc, tmp + 24, result);
}

static bool RtGw_GetGameCtxField(RtGw *gw, uint32_t offset, uint32_t *result)
{
    uint32_t game_ctx;
    return RtGw_GetGameCtx(gw, &game_ctx) && RT_READ(gw->proc, game_ctx + offset, result);
}

static bool RtGw_GetMapCtx(RtGw *gw, uint32_t *result)   { return RtGw_GetGameCtxField(gw, 0x14, result); }
static bool RtGw_GetCharCtx(RtGw *gw, uint32_t *result)  { return RtGw_GetGameCtxField(gw, 0x44, result); }
static bool RtGw_GetWorldCtx(RtGw *gw, uint32_t *result) { return RtGw_GetGameCtxField(gw, 0x2C, result); }

static bool RtGw_GetPlayerArray(RtGw *gw, RtArray *result)
{
    uint32_t world_ctx;
    return RtGw_GetWorldCtx(gw, &world_ctx) && RT_READ(gw->proc, world_ctx + 0x80C, result);
}

static bool RtGw_GetAgentArray(RtGw *gw, RtArray *result)
{
    return RT_READ(gw->proc, gw->agent_ptr, result);
}

static bool RtGw_GetPlayerId(RtGw *gw, uint32_t *result)
{
    uint32_t char_ctx;
    return RtGw_GetCharCtx(gw, &char_ctx) && RT_READ(gw->proc, char_ctx + 0x2A4, result);
}

static bool RtGw_GetPlayerById(RtGw *gw, uint32_t player_id, uint32_t *result)
{
    RtArray players;
    if (!RtGw_GetPlayerArray(gw, &players))
        return false;
    if (players.len <= player_id) {
        fprintf(stderr, "[ERROR] Invalid player id %" PRIu32 "\n", player_id);
        return false;
    }
    *result = players.buf + (player_id * 0x4C);
    return true;
}

static bool RtGw_GetAgentIdByPlayerId(RtGw *gw, uint32_t *result)
{
    uint32_t player_id, player;
    return RtGw_GetPlayerId(gw, &player_id)
        && RtGw_GetPlayerById(gw, player_id, &player)
        && RT_READ(gw->proc, player, result);
}

static bool RtGw_GetAgentById(RtGw *gw, uint32_t agent_id, uint32_t *result)
{
    RtArray agents;
    if (!RtGw_GetAgentArray(gw, &agents))
        return false;
    if (agents.len <= agent_id) {
        fprintf(stderr, "[ERROR] Invalid agent id %" PRIu32 "\n", agent_id);
        return false;
    }
    return RT_READ(gw->proc, agents.buf + (agent_id * 4), result);
}

typedef struct RtAgentPos {
    float    x;
    float    y;
    uint32_t plane;
} RtAgentPos;

static bool RtGw_GetAgentPos(RtGw *gw, uint32_t agent_id, RtAgentPos *result)
{
    uint32_t agent;
    return RtGw_GetAgentById(gw, agent_id, &agent) && RT_READ(gw->proc, agent + 0x74, result);
}

static bool RtGw_GetPathingMaps(RtGw *gw, RtArray *result)
{
    uint32_t tmp;
    return RtGw_GetMapCtx(gw, &tmp)
        && RT_READ(gw->proc, tmp + 0x74, &tmp)
        && RT_READ(gw->proc, tmp, &tmp)
        && RT_READ(gw->proc, tmp + 0x18, result);
}

static bool RtGw_GetCameraPos(RtGw *gw, float result[2])
{
    return Rt_Read(gw->proc, gw->camera_ptr + 0x78, result, sizeof(float) * 2);
}
