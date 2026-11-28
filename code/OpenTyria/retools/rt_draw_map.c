#pragma once

// Draws the walkable trapezoids of the current map of a running client with
// the player position in a plain Win32/GDI window.
//
// - Left click selects the trapezoid under the cursor (drawn in black).
// - Dragging with any mouse button moves the camera.
// - The mouse wheel zooms.
//
// The x/y nodes, portals and adjacent trapezoids aren't drawn.

#ifdef _MSC_VER
# pragma comment(lib, "user32.lib")
# pragma comment(lib, "gdi32.lib")
#endif

#define RT_MAP_WIDTH  1280
#define RT_MAP_HEIGHT 720

typedef struct RtTrapezoid {
    uint32_t trap_id;
    float    xtl, xtr, yt, xbl, xbr, yb;
    float    area;
    int      plane_idx;
} RtTrapezoid;

typedef struct RtMapView {
    RtGw        *gw;
    RtTrapezoid *traps;      // stb_ds array, in plane order
    size_t       plane_count;
    int64_t      selected;   // Index in `traps`, -1 if none.

    float min_x, min_y, max_x, max_y;
    float offset_x, offset_y;
    float ratio_w, ratio_h;

    // Camera, in the same convention as arcade's `Camera`.
    float cam_x, cam_y, cam_scale;

    bool  use_camera; // Draw the camera position instead of the player's.

    bool  dragging;
    int   last_mouse_x, last_mouse_y;
} RtMapView;

static float Rt_TrapezoidArea(float xtl, float xtr, float yt, float xbl, float xbr, float yb)
{
    float base_bot = fabsf(xbl - xbr);
    float base_top = fabsf(xtl - xtr);
    float height = fabsf(yt - yb);
    return ((base_bot + base_top) * height) / 2;
}

static float Rt_TriangleAreaFromPoints(float ax, float ay, float bx, float by, float cx, float cy)
{
    float square_area = ax * (by - cy) + bx * (cy - ay) + cx * (ay - by);
    return fabsf(square_area) / 2;
}

static float Rt_TriangleAreaFromBaseHeight(float xl, float xr, float y1, float y2)
{
    return (fabsf(xl - xr) * fabsf(y1 - y2)) / 2;
}

static bool Rt_IsInTrapezoid(const RtTrapezoid *trap, float x, float y)
{
    float at = Rt_TriangleAreaFromBaseHeight(trap->xtl, trap->xtr, trap->yt, y);
    float ab = Rt_TriangleAreaFromBaseHeight(trap->xbl, trap->xbr, trap->yb, y);
    float al = Rt_TriangleAreaFromPoints(x, y, trap->xtl, trap->yt, trap->xbl, trap->yb);
    float ar = Rt_TriangleAreaFromPoints(x, y, trap->xtr, trap->yt, trap->xbr, trap->yb);
    // Small tolerance for float rounding; the Python compared exactly.
    return (at + ab + al + ar) <= trap->area * 1.0001f + 1e-3f;
}

// Python's `find_trapezoid_by_coord`: the last planes are checked first.
static int64_t RtMapView_FindTrapezoid(RtMapView *view, float x, float y)
{
    for (int64_t plane = (int64_t)view->plane_count - 1; plane >= 0; --plane) {
        for (size_t idx = 0; idx < (size_t)arrlen(view->traps); ++idx) {
            const RtTrapezoid *trap = &view->traps[idx];
            if (trap->plane_idx != plane)
                continue;
            if (y < trap->yb || trap->yt < y)
                continue;
            if (Rt_IsInTrapezoid(trap, x, y))
                return (int64_t)idx;
        }
    }
    return -1;
}

static void RtMapView_DetectBounds(RtMapView *view)
{
    view->min_x = view->min_y = INFINITY;
    view->max_x = view->max_y = -INFINITY;
    for (size_t idx = 0; idx < (size_t)arrlen(view->traps); ++idx) {
        const RtTrapezoid *trap = &view->traps[idx];
        view->min_x = fminf(view->min_x, fminf(trap->xtl, trap->xbl));
        view->max_x = fmaxf(view->max_x, fmaxf(trap->xtr, trap->xbr));
        view->min_y = fminf(view->min_y, trap->yb);
        view->max_y = fmaxf(view->max_y, trap->yt);
    }

    view->offset_x = -view->min_x;
    view->offset_y = -view->min_y;
    view->ratio_w = RT_MAP_WIDTH / (view->max_x - view->min_x);
    view->ratio_h = RT_MAP_HEIGHT / (view->max_y - view->min_y);
}

// World coordinates to "window" coordinates (before the camera), y up.
static void RtMapView_WorldToWindow(RtMapView *view, float x, float y, float *wx, float *wy)
{
    *wx = (x + view->offset_x) * view->ratio_w;
    *wy = (y + view->offset_y) * view->ratio_h;
}

static void RtMapView_WindowToWorld(RtMapView *view, float wx, float wy, float *x, float *y)
{
    *x = (wx / view->ratio_w) - view->offset_x;
    *y = (wy / view->ratio_h) - view->offset_y;
}

// Window coordinates to client pixels, applying the camera and flipping y.
static POINT RtMapView_WindowToScreen(RtMapView *view, float wx, float wy, int width, int height)
{
    float s = view->cam_scale;
    float sx = (wx - view->cam_x - (width / 2.0f) * (1 - s)) / s;
    float sy = (wy - view->cam_y - (height / 2.0f) * (1 - s)) / s;
    POINT pt = { (LONG)lroundf(sx), (LONG)lroundf(height - sy) };
    return pt;
}

static void RtMapView_ScreenToWindow(RtMapView *view, int px, int py, int width, int height, float *wx, float *wy)
{
    float s = view->cam_scale;
    float x = (float)px;
    float y = (float)(height - py);
    *wx = (width / 2.0f) * (1 - s) + (x * s) + view->cam_x;
    *wy = (height / 2.0f) * (1 - s) + (y * s) + view->cam_y;
}

static void RtMapView_DrawTrap(RtMapView *view, HDC dc, const RtTrapezoid *trap, int width, int height)
{
    float x[4], y[4];
    RtMapView_WorldToWindow(view, trap->xbl, trap->yb, &x[0], &y[0]);
    RtMapView_WorldToWindow(view, trap->xtl, trap->yt, &x[1], &y[1]);
    RtMapView_WorldToWindow(view, trap->xtr, trap->yt, &x[2], &y[2]);
    RtMapView_WorldToWindow(view, trap->xbr, trap->yb, &x[3], &y[3]);

    POINT pts[4];
    for (int idx = 0; idx < 4; ++idx)
        pts[idx] = RtMapView_WindowToScreen(view, x[idx], y[idx], width, height);
    Polygon(dc, pts, 4);
}

static void RtMapView_DrawCircle(RtMapView *view, HDC dc, float wx, float wy, float radius, int width, int height)
{
    POINT center = RtMapView_WindowToScreen(view, wx, wy, width, height);
    int r = (int)fmaxf(1.0f, radius / view->cam_scale);
    Ellipse(dc, center.x - r, center.y - r, center.x + r + 1, center.y + r + 1);
}

static void RtMapView_Paint(RtMapView *view, HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC window_dc = BeginPaint(hwnd, &ps);

    RECT rect;
    GetClientRect(hwnd, &rect);
    int width = rect.right - rect.left;
    int height = rect.bottom - rect.top;

    // Draw in a back buffer to avoid flickering.
    HDC dc = CreateCompatibleDC(window_dc);
    HBITMAP bitmap = CreateCompatibleBitmap(window_dc, width, height);
    HGDIOBJ old_bitmap = SelectObject(dc, bitmap);

    FillRect(dc, &rect, (HBRUSH)GetStockObject(WHITE_BRUSH));

    HBRUSH brushes[2] = {
        CreateSolidBrush(RGB(0x46, 0x99, 0x90)), // COLOR1, first plane
        CreateSolidBrush(RGB(0x91, 0x1e, 0xb4)), // COLOR2, the others
    };
    HBRUSH green = CreateSolidBrush(RGB(0x00, 0xFF, 0x00));
    HGDIOBJ old_pen = SelectObject(dc, GetStockObject(NULL_PEN));
    HGDIOBJ old_brush = SelectObject(dc, brushes[0]);

    for (size_t idx = 0; idx < (size_t)arrlen(view->traps); ++idx) {
        const RtTrapezoid *trap = &view->traps[idx];
        SelectObject(dc, brushes[trap->plane_idx == 0 ? 0 : 1]);
        RtMapView_DrawTrap(view, dc, trap, width, height);
    }

    if (view->selected >= 0) {
        SelectObject(dc, GetStockObject(BLACK_BRUSH));
        RtMapView_DrawTrap(view, dc, &view->traps[view->selected], width, height);
    }

    SelectObject(dc, green);
    RtMapView_DrawCircle(view, dc, 0, 0, 2, width, height);

    uint32_t agent_id;
    RtAgentPos pos;
    float camera[2];
    float wx, wy;
    if (view->use_camera) {
        if (RtGw_GetCameraPos(view->gw, camera)) {
            RtMapView_WorldToWindow(view, camera[0], camera[1], &wx, &wy);
            RtMapView_DrawCircle(view, dc, wx, wy, 8, width, height);
        }
    } else if (RtGw_GetAgentIdByPlayerId(view->gw, &agent_id) && RtGw_GetAgentPos(view->gw, agent_id, &pos)) {
        RtMapView_WorldToWindow(view, pos.x, pos.y, &wx, &wy);
        RtMapView_DrawCircle(view, dc, wx, wy, 8, width, height);
    }

    BitBlt(window_dc, 0, 0, width, height, dc, 0, 0, SRCCOPY);

    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    SelectObject(dc, old_bitmap);
    DeleteObject(brushes[0]);
    DeleteObject(brushes[1]);
    DeleteObject(green);
    DeleteObject(bitmap);
    DeleteDC(dc);
    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK RtMapView_WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    RtMapView *view = (RtMapView *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);

    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTA *cs = (CREATESTRUCTA *)lparam;
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        SetTimer(hwnd, 1, 33, NULL);
        return 0;
    }
    case WM_TIMER:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        if (view != NULL) {
            RtMapView_Paint(view, hwnd);
            return 0;
        }
        break;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN: {
        int px = (short)LOWORD(lparam);
        int py = (short)HIWORD(lparam);
        if (msg == WM_LBUTTONDOWN) {
            RECT rect;
            GetClientRect(hwnd, &rect);
            float wx, wy, x, y;
            RtMapView_ScreenToWindow(view, px, py, rect.right, rect.bottom, &wx, &wy);
            RtMapView_WindowToWorld(view, wx, wy, &x, &y);
            view->selected = RtMapView_FindTrapezoid(view, x, y);
            if (view->selected >= 0)
                printf("Selected trapezoid %" PRIu32 "\n", view->traps[view->selected].trap_id);
        }
        view->dragging = true;
        view->last_mouse_x = px;
        view->last_mouse_y = py;
        SetCapture(hwnd);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (view != NULL && view->dragging) {
            int px = (short)LOWORD(lparam);
            int py = (short)HIWORD(lparam);
            float dx = (float)(px - view->last_mouse_x);
            float dy = (float)(view->last_mouse_y - py); // y up
            view->cam_x -= dx * view->cam_scale;
            view->cam_y -= dy * view->cam_scale;
            view->last_mouse_x = px;
            view->last_mouse_y = py;
        }
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
        if (view != NULL)
            view->dragging = false;
        ReleaseCapture();
        return 0;
    case WM_MOUSEWHEEL: {
        const float SCROLL_SPEED = 0.2f;
        float scroll_y = (float)GET_WHEEL_DELTA_WPARAM(wparam) / WHEEL_DELTA;
        float scale = view->cam_scale - (scroll_y * SCROLL_SPEED);
        view->cam_scale = fmaxf(0.1f, fminf(10.0f, scale));
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

static bool RtMapView_LoadPlanes(RtMapView *view, RtProcess *proc)
{
    RtArray pathing_maps;
    if (!RtGw_GetPathingMaps(view->gw, &pathing_maps))
        return false;

    const uint32_t SIZE = 0x54;
    if (pathing_maps.len > 1024) {
        fprintf(stderr, "[ERROR] Unreasonable pathing map count %" PRIu32 "\n", pathing_maps.len);
        return false;
    }

    uint8_t *data = malloc((size_t)pathing_maps.len * SIZE + 1);
    if (data == NULL || !Rt_Read(proc, pathing_maps.buf, data, (size_t)pathing_maps.len * SIZE)) {
        free(data);
        return false;
    }

    bool ok = true;
    for (uint32_t idx = 0; idx < pathing_maps.len && ok; ++idx) {
        uint32_t trap_len, trap_ptr;
        memcpy(&trap_len, data + idx * SIZE + 0x14, 4);
        memcpy(&trap_ptr, data + idx * SIZE + 0x18, 4);
        if (trap_len > 0x100000) {
            fprintf(stderr, "[ERROR] Unreasonable trapezoid count %" PRIu32 "\n", trap_len);
            ok = false;
            break;
        }

        uint8_t *traps = malloc((size_t)trap_len * 48 + 1);
        if (traps == NULL || !Rt_Read(proc, trap_ptr, traps, (size_t)trap_len * 48)) {
            free(traps);
            ok = false;
            break;
        }

        for (uint32_t jdx = 0; jdx < trap_len; ++jdx) {
            const uint8_t *raw = traps + jdx * 48;
            RtTrapezoid trap;
            float coords[6];
            memcpy(&trap.trap_id, raw, 4);
            memcpy(coords, raw + 0x18, sizeof(coords));
            trap.xtl = coords[0];
            trap.xtr = coords[1];
            trap.yt  = coords[2];
            trap.xbl = coords[3];
            trap.xbr = coords[4];
            trap.yb  = coords[5];
            trap.area = Rt_TrapezoidArea(trap.xtl, trap.xtr, trap.yt, trap.xbl, trap.xbr, trap.yb);
            trap.plane_idx = (int)idx;
            arrput(view->traps, trap);
        }

        free(traps);
    }

    free(data);
    view->plane_count = pathing_maps.len;
    return ok;
}

static int RtDrawMap_Main(int argc, char **argv)
{
    RtProcArgs proc_args = { "Gw.exe", 0 };
    bool use_camera = false;
    for (int idx = 1; idx < argc; ++idx) {
        int ret = Rt_ParseProcArg(&proc_args, argc, argv, &idx);
        if (ret < 0)
            return 1;
        if (ret > 0)
            continue;
        if (strcmp(argv[idx], "--camera") == 0) {
            use_camera = true;
        } else {
            fprintf(stderr, "usage: OpenTyria draw-map [--proc Gw.exe] [--pid PID] [--camera]\n");
            return 1;
        }
    }

    RtProcess proc;
    if (!Rt_OpenProcess(&proc, proc_args.proc_name, proc_args.pid))
        return 1;

    RtGw gw;
    RtMapView view = {0};
    view.use_camera = use_camera;
    view.gw = &gw;
    view.selected = -1;
    view.cam_scale = 1.0f;

    if (!RtGw_Init(&gw, &proc) || !RtMapView_LoadPlanes(&view, &proc)) {
        arrfree(view.traps);
        Rt_CloseProcess(&proc);
        return 1;
    }

    if (arrlen(view.traps) == 0) {
        fprintf(stderr, "[ERROR] The current map has no trapezoid\n");
        Rt_CloseProcess(&proc);
        return 1;
    }

    printf("Loaded %zu trapezoids in %zu planes\n", (size_t)arrlen(view.traps), view.plane_count);
    RtMapView_DetectBounds(&view);

    HINSTANCE instance = GetModuleHandleA(NULL);
    WNDCLASSA wc = {0};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = RtMapView_WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "OpenTyriaDrawMap";
    RegisterClassA(&wc);

    DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rect = { 0, 0, RT_MAP_WIDTH, RT_MAP_HEIGHT };
    AdjustWindowRect(&rect, style, FALSE);

    HWND hwnd = CreateWindowA(
        wc.lpszClassName, "Walkable mesh", style,
        CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
        NULL, NULL, instance, &view);
    if (hwnd == NULL) {
        Rt_PrintWin32Error("CreateWindow");
        arrfree(view.traps);
        Rt_CloseProcess(&proc);
        return 1;
    }

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    // Keep the window up until someone closes it.
    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
        fflush(stdout);
    }

    arrfree(view.traps);
    Rt_CloseProcess(&proc);
    return 0;
}
