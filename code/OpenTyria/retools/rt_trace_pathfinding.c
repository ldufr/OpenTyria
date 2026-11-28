#pragma once

// Hooks the client's path finding functions and prints their inputs. The RVAs
// are for a specific client build.

typedef struct RtSeg {
    float    x;
    float    y;
    uint32_t plane;
} RtSeg;

typedef struct RtSegTrap {
    float    x;
    float    y;
    uint32_t plane;
    uint32_t trap;
} RtSegTrap;

typedef struct RtVec2 {
    float x;
    float y;
} RtVec2;

#define RT_ARGF(call, idx) Rt_F32((call)->args[idx])

// Reads `*(*(*path_node) + 0x24)`, the trapezoid id of a path node.
static bool RtPath_ReadCurrentTrapId(RtProcess *proc, uint32_t path_node, uint32_t *result)
{
    uint32_t tmp;
    return RT_READ(proc, path_node, &tmp)
        && RT_READ(proc, tmp + 0x24, &tmp)
        && RT_READ(proc, tmp, result);
}

static void RtPath_PathFindImpl(void *user, RtHookCall *call)
{
    // stdcall(path_context, src_pos, dst_pos, FLOAT max_cost, max_count, path_count, path_array)
    (void)user;
    RtSeg src, dst;
    if (!RT_READ(call->proc, call->args[1], &src) || !RT_READ(call->proc, call->args[2], &dst))
        return;
    printf("PathFindImpl (%g, %g, %" PRIu32 ") -> (%g, %g, %" PRIu32 "), max_cost: %.4f\n",
        src.x, src.y, src.plane, dst.x, dst.y, dst.plane, RT_ARGF(call, 3));
}

static void RtPath_PathFindCallerImpl(void *user, RtHookCall *call)
{
    (void)user;
    RtProcess *proc = call->proc;
    uint32_t vals[3]; // max_count, path_count_ptr, path_array_ptr
    uint32_t path_count;
    if (!Rt_Read(proc, call->ctx->Ebp + 0x18, vals, sizeof(vals)) || !RT_READ(proc, vals[1], &path_count))
        return;
    if (path_count > 4096) {
        fprintf(stderr, "[WARN] Unreasonable path count %" PRIu32 "\n", path_count);
        return;
    }

    RtSegTrap *segments = calloc(path_count ? path_count : 1, sizeof(*segments));
    if (segments == NULL)
        return;
    if (Rt_Read(proc, vals[2], segments, path_count * sizeof(*segments))) {
        for (uint32_t idx = 0; idx < path_count; ++idx) {
            printf("res: %" PRIu32 ", %.4f, %.4f, %" PRIu32 "\n", idx, segments[idx].x, segments[idx].y, segments[idx].plane);
        }
    }
    free(segments);
}

static void RtPath_AstartAddNode(void *user, RtHookCall *call)
{
    // stdcall(path_ctx, parent_path_map, neighbor_seg, FLOAT current_cost, FLOAT estimated_cost)
    (void)user;
    RtSegTrap seg;
    uint32_t trap_id;
    if (!RT_READ(call->proc, call->args[2], &seg) || !RT_READ(call->proc, seg.trap, &trap_id))
        return;
    printf("astart_add_node: (%.4f, %.4f, %" PRIu32 "), trap: %" PRIu32 ", cost: %.4f, estimated_cost: %.4f\n",
        seg.x, seg.y, seg.plane, trap_id, RT_ARGF(call, 3), RT_ARGF(call, 4));
}

static void RtPath_VisitTrapAbove(void *user, RtHookCall *call)
{
    (void)user; (void)call;
    printf("visit_trap_above\n");
}

static void RtPath_VisitTrapBellow(void *user, RtHookCall *call)
{
    (void)user; (void)call;
    printf("visit_trap_bellow\n");
}

static void RtPath_VisitPortalLeft(void *user, RtHookCall *call)
{
    // stdcall(path_ctx, current_path_map, current_pos, dst_pos, FLOAT max_cost, DWORD portal_id)
    (void)user;
    printf("visit_portal_left portal id: %" PRIu32 "\n", call->args[5]);
}

static void RtPath_VisitPortalRight(void *user, RtHookCall *call)
{
    (void)user;
    printf("visit_portal_right portal id: %" PRIu32 "\n", call->args[5]);
}

static void RtPath_VisitTrapezoid(void *user, RtHookCall *call)
{
    // stdcall(path_ctx, current_path_map, current_pos, dst_pos, visited_seg, visited_trap, FLOAT max_cost)
    (void)user;
    RtSeg seg;
    if (!RT_READ(call->proc, call->args[4], &seg))
        return;
    printf("visit_trapezoid: (%.4f, %.4f, %" PRIu32 ")\n", seg.x, seg.y, seg.plane);
}

static void RtPath_FindPointOnNextTrap(void *user, RtHookCall *call)
{
    // stdcall(FLOAT left_x, FLOAT right_x, FLOAT next_y, current_pos, dst_pos, visited_trap, out_path_seg)
    (void)user;
    RtVec2 cur, dst;
    if (!RT_READ(call->proc, call->args[3], &cur) || !RT_READ(call->proc, call->args[4], &dst))
        return;
    printf("find_point_on_next_trap: lx: %.4f, rx: %.4f, next_y: %.4f, current pos: (%.4f, %.4f), dst pos: (%.4f, %.4f)\n",
        RT_ARGF(call, 0), RT_ARGF(call, 1), RT_ARGF(call, 2), cur.x, cur.y, dst.x, dst.y);
}

static void RtPath_PathCreateWaypoint(void *user, RtHookCall *call)
{
    // thiscall(helper, context, src_segment, dst_segment, max_count, path_count, path_buffer)
    (void)user;
    RtProcess *proc = call->proc;
    uint32_t context = call->args[1];
    uint32_t src_segment = call->args[2];

    uint32_t src_trap, src_trap_id, curr_node;
    RtArray path_nodes;
    if (!RT_READ(proc, src_segment + 0xC, &src_trap)
        || !RT_READ(proc, src_trap, &src_trap_id)
        || !RT_READ(proc, context + 0x10, &path_nodes)
        || !RT_READ(proc, path_nodes.buf + (src_trap_id * 4), &curr_node)) {
        return;
    }

    // Guard against cycles, the Python loop would spin forever on one.
    for (int guard = 0; guard < 100000; ++guard) {
        struct { float x, y; uint32_t plane, trap, next; } node;
        if (!RT_READ(proc, curr_node + 0x18, &node))
            return;
        printf("Node %.4f, %.4f, %" PRIu32 "\n", node.x, node.y, node.plane);
        if ((curr_node = node.next) == 0)
            break;
    }
}

static void RtPath_PathBuildProcessNext(void *user, RtHookCall *call)
{
    // thiscall(helper, left, right, next_trap, path_node)
    (void)user;
    RtProcess *proc = call->proc;
    RtVec2 left, right;
    uint32_t next_trap_id, current_trap_id;
    if (!RT_READ(proc, call->args[1], &left)
        || !RT_READ(proc, call->args[2], &right)
        || !RT_READ(proc, call->args[3], &next_trap_id)
        || !RtPath_ReadCurrentTrapId(proc, call->args[4], &current_trap_id)) {
        return;
    }
    printf("path_build_process_next: left: %.4f, %.4f, right: %.4f, %.4f, current_trap_id: %" PRIu32 ", next_trap_id: %" PRIu32 "\n",
        left.x, left.y, right.x, right.y, current_trap_id, next_trap_id);
}

static void RtPath_PathBuildAddWaypoint(void *user, RtHookCall *call)
{
    // thiscall(helper, left, right, path_node)
    (void)user;
    RtProcess *proc = call->proc;
    RtVec2 left, right;
    uint32_t current_trap_id;
    if (!RT_READ(proc, call->args[1], &left)
        || !RT_READ(proc, call->args[2], &right)
        || !RtPath_ReadCurrentTrapId(proc, call->args[3], &current_trap_id)) {
        return;
    }
    printf("path_build_add_waypoint: left: %.4f, %.4f, right: %.4f, %.4f, current_trap_id: %" PRIu32 "\n",
        left.x, left.y, right.x, right.y, current_trap_id);
}

static void RtPath_PathAddLast(void *user, RtHookCall *call)
{
    // thiscall(helper, path_node, dst_segment)
    (void)user;
    RtProcess *proc = call->proc;
    uint32_t current_trap_id;
    RtSeg dst;
    if (!RtPath_ReadCurrentTrapId(proc, call->args[1], &current_trap_id) || !RT_READ(proc, call->args[2], &dst))
        return;
    printf("path_add_last: current_trap_id: %" PRIu32 ", dst: %.4f, %.4f, %" PRIu32 "\n",
        current_trap_id, dst.x, dst.y, dst.plane);
}

static void RtPath_PathBuildAddWaypointAndReduce(void *user, RtHookCall *call)
{
    // thiscall(helper, new_point, from_pos)
    (void)user;
    RtProcess *proc = call->proc;
    RtSegTrap new_point;
    RtVec2 from;
    uint32_t trap_id;
    if (!RT_READ(proc, call->args[1], &new_point)
        || !RT_READ(proc, new_point.trap, &trap_id)
        || !RT_READ(proc, call->args[2], &from)) {
        return;
    }
    printf("path_build_add_waypoint_and_reduce: new: %.4f, %.4f, %" PRIu32 ", trap: %" PRIu32 ", from: %.4f, %.4f\n",
        new_point.x, new_point.y, new_point.plane, trap_id, from.x, from.y);
}

typedef struct RtPathHookDef {
    uint32_t    rva;
    RtCallConv  conv;
    size_t      argc;
    RtHookFn    fn;
} RtPathHookDef;

static const RtPathHookDef rt_path_hooks[] = {
    { 0x3014E0, RtCallConv_Stdcall,  7, RtPath_PathFindImpl },
    { 0x2F8198, RtCallConv_Rawcall,  0, RtPath_PathFindCallerImpl },
    { 0x2FFC90, RtCallConv_Stdcall,  5, RtPath_AstartAddNode },
    { 0x3009E0, RtCallConv_Stdcall,  6, RtPath_VisitTrapAbove },
    { 0x300A90, RtCallConv_Stdcall,  6, RtPath_VisitTrapBellow },
    { 0x300B40, RtCallConv_Stdcall,  6, RtPath_VisitPortalLeft },
    { 0x300CE0, RtCallConv_Stdcall,  6, RtPath_VisitPortalRight },
    { 0x300E80, RtCallConv_Stdcall,  7, RtPath_VisitTrapezoid },
    { 0x300890, RtCallConv_Stdcall,  7, RtPath_FindPointOnNextTrap },
    { 0x2FF650, RtCallConv_Thiscall, 7, RtPath_PathCreateWaypoint },
    { 0x302220, RtCallConv_Thiscall, 3, RtPath_PathAddLast },
    { 0x302430, RtCallConv_Thiscall, 5, RtPath_PathBuildProcessNext },
    { 0x302070, RtCallConv_Thiscall, 4, RtPath_PathBuildAddWaypoint },
    { 0x301DD0, RtCallConv_Thiscall, 3, RtPath_PathBuildAddWaypointAndReduce },
};

static int RtTracePathfinding_Main(int argc, char **argv)
{
    RtProcArgs proc_args = { "Gw.exe", 0 };
    if (!Rt_ParseOnlyProcArgs(&proc_args, argc, argv, "[--proc Gw.exe] [--pid PID]"))
        return 1;

    RtProcess proc;
    if (!Rt_OpenProcess(&proc, proc_args.proc_name, proc_args.pid))
        return 1;

    // The Python script built a `pygw` here; it validates the client version
    // through its patterns even though the hooks don't use it.
    RtGw gw;
    if (!RtGw_Init(&gw, &proc)) {
        Rt_CloseProcess(&proc);
        return 1;
    }

    Rt_InstallCtrlHandler();

    RtDebugger dbg;
    if (!Rt_DebuggerAttach(&dbg, &proc)) {
        Rt_CloseProcess(&proc);
        return 1;
    }

    for (size_t idx = 0; idx < ARRAY_SIZE(rt_path_hooks); ++idx) {
        const RtPathHookDef *def = &rt_path_hooks[idx];
        Rt_DebuggerAddHook(&dbg, proc.base + def->rva, def->conv, def->argc, def->fn, NULL);
    }

    printf("Start debugging process %s, %lu\n", proc.name, (unsigned long)proc.pid);
    while (!rt_stop_requested && !dbg.process_exited) {
        Rt_DebuggerPoll(&dbg, 32);
    }

    Rt_DebuggerDetach(&dbg);
    Rt_CloseProcess(&proc);
    return 0;
}
