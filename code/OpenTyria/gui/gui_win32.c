#pragma once

// Win32 front end of the launcher. Part of the unity build on Windows.
//
// The window paints the background image itself and blends the panels and
// the progress bar on top of it. Buttons are owner drawn from the same image
// so they look see-through. The settings drawer is an opaque child window
// that slides in from the left. The Servers panel is an opaque child window
// over the whole window.

#include <shlobj.h>
#include <shellapi.h>
#include <commdlg.h>
#include <commctrl.h>
#include <wincodec.h>
#include <richedit.h>

#include "../win32/gui_resources.h"

#if defined(_MSC_VER)
# pragma comment(lib, "user32.lib")
# pragma comment(lib, "gdi32.lib")
# pragma comment(lib, "shell32.lib")
# pragma comment(lib, "ole32.lib")
# pragma comment(lib, "comctl32.lib")
# pragma comment(lib, "comdlg32.lib")
#endif

#define GUI_WM_LOG              (WM_APP + 1)
// Rebuilds the rows of the Servers panel. Posted so a row's button is never
// destroyed while it handles its own click.
#define GUI_WM_SERVERS_CHANGED  (WM_APP + 2)

#define GUI_ID_PLAY             100
#define GUI_ID_GEAR             101
#define GUI_ID_LOGS             102
#define GUI_ID_EXPORT           103
#define GUI_ID_RESET_DB         104
#define GUI_ID_FOLDER_EDIT      105
#define GUI_ID_BROWSE           106
#define GUI_ID_REGEN_KEYS       107
#define GUI_ID_COPY_KEYS        108
#define GUI_ID_SERVER           109
#define GUI_ID_SERVERS          110
#define GUI_ID_BACKUP           111
#define GUI_ID_RESTORE          112
#define GUI_ID_SERVERS_BACK     113
#define GUI_ID_ADD_SERVER       114
#define GUI_ID_LOCAL_NAME       115
#define GUI_ID_LOCAL_ADDRESS    116
#define GUI_ID_LOCAL_CONNECT    117
#define GUI_ID_ADD_CONFIRM      118
#define GUI_ID_CLEAR_LOGS       119
#define GUI_ID_LOGIN_MESSAGE    120
#define GUI_ID_ALWAYS_SHOW      121
#define GUI_ID_ALWAYS_SHOW_TEXT 122
#define GUI_ID_TRACE            123
#define GUI_ID_TRACE_TEXT       124
#define GUI_ID_OPEN_TRACES      125
// Plus the row of the other server.
#define GUI_ID_REMOTE_CONNECT   1000
#define GUI_ID_REMOTE_REMOVE    2000

#define GUI_TIMER_TASK          1
#define GUI_TIMER_PLAY          2
#define GUI_TIMER_HIDE_CHECKS   3
#define GUI_TIMER_DRAWER        4
#define GUI_TIMER_COPIED        5
#define GUI_TIMER_SERVERS       6

#define GUI_SPINNER_DOTS        8
// How long the checks stay on screen once they all passed.
#define GUI_HIDE_CHECKS_MS      1500
// How long the copy button shows a check mark.
#define GUI_COPIED_MS           1500
// How often the Servers panel rereads the player counts while open.
#define GUI_SERVERS_MS          1000
#define GUI_TITLE               L"OpenTyria"
#define GUI_TITLE_FONT_FACE     "Marcellus"

#define GUI_DRAWER_COLOR        RGB(0x18, 0x18, 0x18)
#define GUI_LOG_COLOR           RGB(0x1C, 0x1C, 0x1C)
#define GUI_LOG_TEXT_COLOR      RGB(0xE6, 0xE6, 0xE6)
#define GUI_LOG_ERROR_COLOR     RGB(0xFF, 0x70, 0x70)
#define GUI_LOG_WARN_COLOR      RGB(0xFF, 0xCC, 0x66)
#define GUI_ACCENT_COLOR        RGB(0xC9, 0x85, 0x1A)

typedef enum GuiButtonKind {
    GuiButtonKind_Overlay,      // see-through dark button on the background
    GuiButtonKind_Play,
    GuiButtonKind_Server,
    GuiButtonKind_Drawer,
    GuiButtonKind_Destructive,
} GuiButtonKind;

typedef enum GuiTextKind {
    GuiTextKind_Hint,
    GuiTextKind_Heading,
    GuiTextKind_Locked,
    GuiTextKind_Column,
    GuiTextKind_Label,
    GuiTextKind_Address,
    GuiTextKind_Online,
    GuiTextKind_Offline,
} GuiTextKind;

// Drawn on a button next to its label or alone if it has none.
typedef enum GuiIcon {
    GuiIcon_None,
    GuiIcon_Gear,
    GuiIcon_Network,
    GuiIcon_Back,
    GuiIcon_Refresh,
    GuiIcon_Copy,
    GuiIcon_Copied,
    GuiIcon_Remove,
} GuiIcon;

// The settings drawer, the Servers panel and the logs. Only one is open.
typedef enum GuiPanel {
    GuiPanel_None,
    GuiPanel_Settings,
    GuiPanel_Servers,
    GuiPanel_Logs,
} GuiPanel;

// The controls of another server's row in the Servers panel.
typedef enum GuiRemoteCol {
    GuiRemoteCol_Name,
    GuiRemoteCol_Address,
    GuiRemoteCol_Players,
    GuiRemoteCol_Remove,
    GuiRemoteCol_Connect,
    GuiRemoteCol_Count,
} GuiRemoteCol;

// 32 bits top-down DIB section selected in its own memory DC.
typedef struct GuiDib {
    HDC       dc;
    HBITMAP   bitmap;
    HGDIOBJ   old;
    uint32_t *bits;
    int       width;
    int       height;
} GuiDib;

typedef struct GuiWin32 {
    HWND                hwnd;
    float               scale;
    HFONT               font;
    HFONT               bold_font;
    HFONT               small_font;
    HFONT               big_font;
    HFONT               symbol_font;
    HFONT               gear_font;
    HFONT               mono_font;
    HBRUSH              drawer_brush;
    // The embedded Marcellus font, private to this process.
    HANDLE              title_font;

    GuiDib              image;      // decoded background image
    GuiDib              background; // image scaled to cover the window
    GuiDib              composed;   // background with the panels blended in
    int                 width;
    int                 height;

    HWND                server_button;
    bool                server_hovered;
    HWND                play_button;
    HWND                gear_button;
    HWND                servers_button;
    HWND                logs_button;
    HWND                export_button;
    HWND                log_edit;

    HWND                drawer;
    int                 drawer_x;
    bool                drawer_open;
    HWND                locked_label;
    HWND                folder_heading;
    HWND                folder_hint;
    HWND                folder_edit;
    HWND                browse_button;
    HWND                backup_heading;
    HWND                backup_hint;
    HWND                backup_button;
    HWND                restore_button;
    HWND                db_heading;
    HWND                db_hint;
    HWND                reset_button;
    HWND                clear_logs_button;
    HWND                trace_heading;
    HWND                trace_hint;
    // Like `always_show_check` the check box has no text. `trace_text` is its
    // label.
    HWND                trace_check;
    HWND                trace_text;
    HWND                traces_button;

    HWND                tooltip;

    // The Servers panel. `server_list` scrolls the rows: the column titles,
    // this computer's server, its login message, a rule and the other
    // servers.
    HWND                servers;
    HWND                servers_back;
    HWND                servers_add;
    HWND                server_list;
    int                 server_list_scroll;
    int                 server_list_content;
    int                 separator_y;
    HWND                column_labels[3];
    HWND                local_name_edit;
    HWND                local_address_edit;
    HWND                local_players;
    HWND                regen_button;
    HWND                copy_details_button;
    HWND                local_connect;
    HWND                login_message_label;
    HWND                login_message_edit;
    // The check box has no text because visual styles ignore its text color.
    // `always_show_text` is its label and toggles it when clicked.
    HWND                always_show_check;
    HWND                always_show_text;
    HWND                empty_label;
    HWND                remote_rows[LAUNCHER_SERVERS_MAX][GuiRemoteCol_Count];
    int64_t             remote_ids[LAUNCHER_SERVERS_MAX];
    size_t              remote_count;
    unsigned            servers_revision;
    bool                servers_built;
    bool                servers_rebuild_posted;
    WCHAR               address_cue[128];

    HWND                add_dialog;
    HWND                add_edit;

    GuiPanel            panel;

    RECT                checks_rect;
    RECT                logs_rect;
    RECT                progress_rect;
    // The OpenTyria version and the Guild Wars build above the progress bar.
    RECT                version_rect;

    LauncherCheckStatus checks[LauncherCheck_Count];
    bool                checks_visible;
    bool                hide_pending;
    bool                logs_open;
    unsigned            spinner_frame;
    // The "Play" step running next or -1.
    int                 play_step;
    // The step "Play" or "Start server" stops before.
    int                 play_end;
    bool                busy_cursor;
    char                progress_text[256];
    char                version_text[128];
    double              progress_fraction;
} GuiWin32;

static GuiWin32 g_GuiWin32;

static void Gui_Refresh(void);
static void Gui_RefreshServers(void);
static void Gui_LayoutServers(void);
static void Gui_ShowPanel(GuiPanel panel);

static int Gui_Min(int a, int b) { return a < b ? a : b; }
static int Gui_Max(int a, int b) { return a > b ? a : b; }
static float Gui_MaxF(float a, float b) { return a > b ? a : b; }

static int Gui_Px(int value)
{
    return (int)((float)value * g_GuiWin32.scale + 0.5f);
}

// --- Drawing helpers ---------------------------------------------------------

static bool Gui_DibCreate(GuiDib *dib, int width, int height)
{
    memset(dib, 0, sizeof(*dib));
    if (width <= 0 || height <= 0) {
        return false;
    }

    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void *bits = NULL;
    HBITMAP bitmap = CreateDIBSection(NULL, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    if (bitmap == NULL) {
        return false;
    }
    HDC dc = CreateCompatibleDC(NULL);
    if (dc == NULL) {
        DeleteObject(bitmap);
        return false;
    }

    dib->dc = dc;
    dib->bitmap = bitmap;
    dib->old = SelectObject(dc, bitmap);
    dib->bits = bits;
    dib->width = width;
    dib->height = height;
    return true;
}

static void Gui_DibFree(GuiDib *dib)
{
    if (dib->dc != NULL) {
        SelectObject(dib->dc, dib->old);
        DeleteDC(dib->dc);
    }
    if (dib->bitmap != NULL) {
        DeleteObject(dib->bitmap);
    }
    memset(dib, 0, sizeof(*dib));
}

// Blends `color` over `rc` with `alpha` (0 to 255), with rounded corners.
static void Gui_Blend(GuiDib *dib, RECT rc, COLORREF color, int alpha, int radius)
{
    if (dib->bits == NULL) {
        return;
    }
    GdiFlush();

    int left = Gui_Max(rc.left, 0);
    int right = Gui_Min(rc.right, dib->width);
    int top = Gui_Max(rc.top, 0);
    int bottom = Gui_Min(rc.bottom, dib->height);
    int cr = GetRValue(color) * alpha;
    int cg = GetGValue(color) * alpha;
    int cb = GetBValue(color) * alpha;
    int keep = 255 - alpha;
    radius = Gui_Min(radius, Gui_Min((rc.right - rc.left) / 2, (rc.bottom - rc.top) / 2));

    for (int y = top; y < bottom; ++y) {
        int inset = 0;
        float dy = 0.0f;
        if (y < rc.top + radius) {
            dy = (float)(rc.top + radius - y) - 0.5f;
        } else if (y >= rc.bottom - radius) {
            dy = (float)(y - (rc.bottom - radius)) + 0.5f;
        }
        if (dy > 0.0f) {
            inset = radius - (int)(sqrtf((float)(radius * radius) - dy * dy) + 0.5f);
        }

        uint32_t *row = dib->bits + (size_t)y * dib->width;
        for (int x = Gui_Max(left, rc.left + inset); x < Gui_Min(right, rc.right - inset); ++x) {
            uint32_t px = row[x];
            int r = (int)((px >> 16) & 0xFF);
            int g = (int)((px >> 8) & 0xFF);
            int b = (int)(px & 0xFF);
            r = (r * keep + cr) / 255;
            g = (g * keep + cg) / 255;
            b = (b * keep + cb) / 255;
            row[x] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
    }
}

static void Gui_FillSolid(HDC hdc, const RECT *rc, COLORREF color)
{
    SetBkColor(hdc, color);
    ExtTextOutA(hdc, 0, 0, ETO_OPAQUE, rc, NULL, 0, NULL);
}

// Draws text from the launcher. The ANSI code page is UTF-8 through the
// manifest (win32/OpenTyria.manifest).
static void Gui_DrawText(HDC hdc, const char *text, RECT *rc, UINT flags)
{
    WCHAR wide[2048];
    int len = MultiByteToWideChar(CP_ACP, 0, text, -1, wide, ARRAY_SIZE(wide));
    if (len <= 0) {
        return;
    }
    DrawTextW(hdc, wide, len - 1, rc, flags | DT_NOPREFIX);
}

static int Gui_TextWidth(HDC hdc, const char *text)
{
    RECT rc = {0, 0, 0, 0};
    Gui_DrawText(hdc, text, &rc, DT_CALCRECT | DT_SINGLELINE);
    return rc.right - rc.left;
}

// Server names and addresses are kept in UTF-8 so they read the same on
// every computer they're shared with.
static void Gui_SetTextUtf8(HWND hwnd, const char *text)
{
    WCHAR wide[1024];
    if (MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, ARRAY_SIZE(wide)) <= 0) {
        wide[0] = 0;
    }
    WCHAR current[1024];
    GetWindowTextW(hwnd, current, ARRAY_SIZE(current));
    if (wcscmp(current, wide) != 0) {
        SetWindowTextW(hwnd, wide);
    }
}

static void Gui_GetTextUtf8(HWND hwnd, char *result, size_t size)
{
    WCHAR wide[1024];
    GetWindowTextW(hwnd, wide, ARRAY_SIZE(wide));
    if (WideCharToMultiByte(CP_UTF8, 0, wide, -1, result, (int)size, NULL, NULL) <= 0) {
        result[0] = 0;
    }
}

// The login message is longer than what Gui_GetTextUtf8 handles. Lines end
// with "\n" in the launcher and with "\r\n" in the edit control.
static void Gui_GetLoginMessageText(HWND hwnd, char *result, size_t size)
{
    result[0] = 0;
    int len = GetWindowTextLengthW(hwnd);
    WCHAR *wide = malloc(((size_t)len + 1) * sizeof(WCHAR));
    if (wide == NULL) {
        return;
    }
    GetWindowTextW(hwnd, wide, len + 1);
    if (WideCharToMultiByte(CP_UTF8, 0, wide, -1, result, (int)size, NULL, NULL) <= 0) {
        result[0] = 0;
    }
    free(wide);

    size_t out = 0;
    for (size_t idx = 0; result[idx] != 0; ++idx) {
        if (result[idx] != '\r') {
            result[out++] = result[idx];
        }
    }
    result[out] = 0;
}

static void Gui_SetLoginMessageText(HWND hwnd, const char *text)
{
    size_t len = strlen(text);
    char *crlf = malloc(len * 2 + 1);
    WCHAR *wide = malloc((len * 2 + 1) * sizeof(WCHAR));
    if (crlf != NULL && wide != NULL) {
        size_t out = 0;
        for (size_t idx = 0; idx < len; ++idx) {
            if (text[idx] == '\n') {
                crlf[out++] = '\r';
            }
            crlf[out++] = text[idx];
        }
        crlf[out] = 0;
        if (MultiByteToWideChar(CP_UTF8, 0, crlf, -1, wide, (int)(len * 2 + 1)) <= 0) {
            wide[0] = 0;
        }
        SetWindowTextW(hwnd, wide);
    }
    free(crlf);
    free(wide);
}

static void Gui_AddTooltip(HWND control, const char *text)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->tooltip == NULL) {
        gui->tooltip = CreateWindowExA(
            WS_EX_TOPMOST, TOOLTIPS_CLASSA, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
            gui->hwnd, NULL, GetModuleHandleA(NULL), NULL);
        SendMessageA(gui->tooltip, TTM_SETMAXTIPWIDTH, 0, Gui_Px(360));
    }
    TOOLINFOA info = {0};
    info.cbSize = sizeof(info);
    info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    info.hwnd = GetParent(control);
    info.uId = (UINT_PTR)control;
    info.lpszText = (char *)text;
    SendMessageA(gui->tooltip, TTM_ADDTOOLA, 0, (LPARAM)&info);
}

// Must be called before `control` is destroyed.
static void Gui_RemoveTooltip(HWND control)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->tooltip == NULL) {
        return;
    }
    TOOLINFOA info = {0};
    info.cbSize = sizeof(info);
    info.hwnd = GetParent(control);
    info.uId = (UINT_PTR)control;
    SendMessageA(gui->tooltip, TTM_DELTOOLA, 0, (LPARAM)&info);
}

// --- Background image --------------------------------------------------------

// Declared here so this doesn't depend on the import libraries that define them.
static const GUID Gui_CLSID_WICImagingFactory = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
static const GUID Gui_IID_IWICImagingFactory = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
static const GUID Gui_GUID_WICPixelFormat32bppBGR = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0e}};

// Decodes the PNG embedded as a resource (win32/OpenTyria.rc) with WIC.
static bool Gui_LoadBackground(GuiDib *result)
{
    HRSRC res = FindResourceA(NULL, MAKEINTRESOURCEA(GUI_RES_BACKGROUND), MAKEINTRESOURCEA(10) /* RT_RCDATA */);
    HGLOBAL loaded = res ? LoadResource(NULL, res) : NULL;
    BYTE *data = loaded ? LockResource(loaded) : NULL;
    DWORD size = res ? SizeofResource(NULL, res) : 0;
    if (data == NULL || size == 0) {
        log_warn("The background image isn't in the executable");
        return false;
    }

    bool ok = false;
    IWICImagingFactory *factory = NULL;
    IWICStream *stream = NULL;
    IWICBitmapDecoder *decoder = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICFormatConverter *converter = NULL;
    UINT width = 0, height = 0;

    HRESULT hr = CoCreateInstance(&Gui_CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &Gui_IID_IWICImagingFactory, (void **)&factory);
    if (SUCCEEDED(hr)) hr = factory->lpVtbl->CreateStream(factory, &stream);
    if (SUCCEEDED(hr)) hr = stream->lpVtbl->InitializeFromMemory(stream, data, size);
    if (SUCCEEDED(hr)) hr = factory->lpVtbl->CreateDecoderFromStream(factory, (IStream *)stream, NULL, WICDecodeMetadataCacheOnDemand, &decoder);
    if (SUCCEEDED(hr)) hr = decoder->lpVtbl->GetFrame(decoder, 0, &frame);
    if (SUCCEEDED(hr)) hr = factory->lpVtbl->CreateFormatConverter(factory, &converter);
    if (SUCCEEDED(hr)) {
        hr = converter->lpVtbl->Initialize(
            converter, (IWICBitmapSource *)frame, &Gui_GUID_WICPixelFormat32bppBGR,
            WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom);
    }
    if (SUCCEEDED(hr)) hr = converter->lpVtbl->GetSize(converter, &width, &height);
    if (SUCCEEDED(hr) && Gui_DibCreate(result, (int)width, (int)height)) {
        hr = converter->lpVtbl->CopyPixels(converter, NULL, width * 4, width * 4 * height, (BYTE *)result->bits);
        ok = SUCCEEDED(hr);
        if (!ok) {
            Gui_DibFree(result);
        }
    }
    if (!ok) {
        log_warn("Couldn't decode the background image (hr: 0x%08lX)", (unsigned long)hr);
    }

    if (converter) converter->lpVtbl->Release(converter);
    if (frame) frame->lpVtbl->Release(frame);
    if (decoder) decoder->lpVtbl->Release(decoder);
    if (stream) stream->lpVtbl->Release(stream);
    if (factory) factory->lpVtbl->Release(factory);
    return ok;
}

// Adds the Marcellus font embedded as a resource (win32/OpenTyria.rc) for
// this process only.
static void Gui_LoadTitleFont(void)
{
    HRSRC res = FindResourceA(NULL, MAKEINTRESOURCEA(GUI_RES_TITLE_FONT), MAKEINTRESOURCEA(10) /* RT_RCDATA */);
    HGLOBAL loaded = res ? LoadResource(NULL, res) : NULL;
    void *data = loaded ? LockResource(loaded) : NULL;
    DWORD size = res ? SizeofResource(NULL, res) : 0;
    if (data == NULL || size == 0) {
        log_warn("The title font isn't in the executable");
        return;
    }

    DWORD count = 0;
    g_GuiWin32.title_font = AddFontMemResourceEx(data, size, NULL, &count);
    if (g_GuiWin32.title_font == NULL) {
        log_warn("Couldn't load the title font");
    }
}

// The title is part of the background so the panels and controls draw over it.
static void Gui_DrawTitle(GuiDib *dib)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->title_font == NULL) {
        return;
    }

    int size = Gui_Max(Gui_Px(44), Gui_Min(Gui_Px(110), dib->height * 31 / 100));
    HFONT font = CreateFontA(
        -size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, GUI_TITLE_FONT_FACE);
    if (font == NULL) {
        return;
    }

    HGDIOBJ old_font = SelectObject(dib->dc, font);
    SetBkMode(dib->dc, TRANSPARENT);
    // DT_TOP puts the top of the line box (internal leading included) at the
    // top of the rectangle. Pull it up so the letters start near the margin.
    TEXTMETRICA metrics;
    GetTextMetricsA(dib->dc, &metrics);
    int top = Gui_Px(16) - metrics.tmInternalLeading;
    RECT rc = {0, top, dib->width, dib->height};

    // A dark shadow keeps the light text readable on the bright leaves.
    int shadow = Gui_Max(1, size / 28);
    RECT shadow_rc = rc;
    OffsetRect(&shadow_rc, 0, shadow);
    SetTextColor(dib->dc, RGB(0x2A, 0x22, 0x18));
    DrawTextW(dib->dc, GUI_TITLE, -1, &shadow_rc, DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(dib->dc, RGB(0xFA, 0xF2, 0xE3));
    DrawTextW(dib->dc, GUI_TITLE, -1, &rc, DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(dib->dc, old_font);
    DeleteObject(font);
}

// Scales the image to cover the window, cropping what doesn't fit.
static void Gui_ScaleBackground(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    Gui_DibFree(&gui->background);
    Gui_DibFree(&gui->composed);
    if (!Gui_DibCreate(&gui->background, gui->width, gui->height) ||
        !Gui_DibCreate(&gui->composed, gui->width, gui->height))
    {
        return;
    }

    RECT all = {0, 0, gui->width, gui->height};
    if (gui->image.bits == NULL) {
        Gui_FillSolid(gui->background.dc, &all, RGB(0x20, 0x20, 0x20));
    } else {
        float scale = Gui_MaxF((float)gui->width / gui->image.width, (float)gui->height / gui->image.height);
        int src_width = (int)((float)gui->width / scale + 0.5f);
        int src_height = (int)((float)gui->height / scale + 0.5f);
        SetStretchBltMode(gui->background.dc, HALFTONE);
        SetBrushOrgEx(gui->background.dc, 0, 0, NULL);
        StretchBlt(
            gui->background.dc, 0, 0, gui->width, gui->height,
            gui->image.dc, (gui->image.width - src_width) / 2, (gui->image.height - src_height) / 2, src_width, src_height,
            SRCCOPY);
    }
    Gui_DrawTitle(&gui->background);
}

// --- Layout and composition --------------------------------------------------

// IsWindowVisible is false for every control while the drawer is closed.
static bool Gui_HasVisibleStyle(HWND hwnd)
{
    return (GetWindowLongPtrA(hwnd, GWL_STYLE) & WS_VISIBLE) != 0;
}


static int Gui_VisibleCheckCount(void)
{
    int count = 0;
    for (int check = 0; check < LauncherCheck_Count; ++check) {
        if (g_GuiWin32.checks[check].state != LauncherCheckState_Pending) {
            count += 1;
        }
    }
    return count;
}

static int Gui_CheckLineHeight(void)
{
    return Gui_Px(24);
}

static void Gui_LayoutMain(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    int width = gui->width;
    int height = gui->height;

    int margin = Gui_Px(16);
    int gap = Gui_Px(12);
    int top_button = Gui_Px(36);
    int bar_height = Gui_Px(40);

    // The Start server and Play buttons take the place of the progress bar
    // once they show.
    int bar_top = height - margin - bar_height;
    SetRect(&gui->progress_rect, margin, bar_top, width - margin, bar_top + bar_height);
    int button_width = (width - 2 * margin - gap) / 2;
    MoveWindow(gui->server_button, margin, bar_top, button_width, bar_height, TRUE);
    MoveWindow(gui->play_button, width - margin - button_width, bar_top, button_width, bar_height, TRUE);

    // Settings and Servers stack in the top left corner.
    int nav_width = Gui_Px(118);
    int nav_gap = Gui_Px(8);
    MoveWindow(gui->gear_button, margin, margin, nav_width, top_button, TRUE);
    MoveWindow(gui->servers_button, margin, margin + top_button + nav_gap, nav_width, top_button, TRUE);
    MoveWindow(gui->logs_button, width - margin - Gui_Px(72), margin, Gui_Px(72), top_button, TRUE);

    // Closer to the bar than `gap` so it reads as its label.
    int version_height = Gui_Px(18);
    int version_bottom = bar_top - Gui_Px(4);
    SetRect(&gui->version_rect, margin, version_bottom - version_height, width - margin, version_bottom);
    int panels_bottom = gui->version_rect.top - gap;

    int lines = Gui_Max(1, Gui_VisibleCheckCount());
    int checks_height = 2 * Gui_Px(12) + lines * Gui_CheckLineHeight();
    SetRect(&gui->checks_rect, margin, panels_bottom - checks_height, width - margin, panels_bottom);

    // From below the Servers button down to the version line.
    SetRect(&gui->logs_rect, margin, margin + 2 * top_button + nav_gap + gap, width - margin, panels_bottom);
    int pad = Gui_Px(12);
    int header = Gui_Px(32);
    MoveWindow(gui->export_button, gui->logs_rect.right - pad - Gui_Px(90), gui->logs_rect.top + pad, Gui_Px(90), header, TRUE);
    int log_top = gui->logs_rect.top + pad + header + Gui_Px(8);
    MoveWindow(
        gui->log_edit, gui->logs_rect.left + pad, log_top,
        Gui_Max(0, (int)(gui->logs_rect.right - gui->logs_rect.left) - 2 * pad),
        Gui_Max(0, (int)gui->logs_rect.bottom - pad - log_top), TRUE);
}

// Background plus the see-through panels. Owner drawn buttons copy from it.
static void Gui_Compose(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->composed.dc == NULL) {
        return;
    }

    BitBlt(gui->composed.dc, 0, 0, gui->width, gui->height, gui->background.dc, 0, 0, SRCCOPY);
    int radius = Gui_Px(10);
    if (gui->logs_open) {
        Gui_Blend(&gui->composed, gui->logs_rect, RGB(0, 0, 0), 153, radius);
        RECT log_frame;
        GetWindowRect(gui->log_edit, &log_frame);
        MapWindowPoints(NULL, gui->hwnd, (POINT *)&log_frame, 2);
        InflateRect(&log_frame, Gui_Px(4), Gui_Px(4));
        Gui_Blend(&gui->composed, log_frame, GUI_LOG_COLOR, 255, Gui_Px(4));
    } else if (gui->checks_visible) {
        Gui_Blend(&gui->composed, gui->checks_rect, RGB(0, 0, 0), 153, radius);
    }

    if (Gui_HasVisibleStyle(gui->play_button)) {
        return;
    }
    Gui_Blend(&gui->composed, gui->progress_rect, RGB(0, 0, 0), 153, Gui_Px(8));
    if (gui->progress_fraction > 0.0) {
        RECT fill = gui->progress_rect;
        fill.right = fill.left + (int)((fill.right - fill.left) * gui->progress_fraction + 0.5);
        Gui_Blend(&gui->composed, fill, GUI_ACCENT_COLOR, 230, Gui_Px(8));
    }
}

static void Gui_DrawSpinner(HDC hdc, int cx, int cy)
{
    int size = Gui_Px(14);
    float radius = (float)size * 0.45f;
    int dot = Gui_Px(1) + 1;
    HGDIOBJ old_pen = SelectObject(hdc, GetStockObject(NULL_PEN));
    for (unsigned idx = 0; idx < GUI_SPINNER_DOTS; ++idx) {
        // The "head" dot is brightest and the trail fades out.
        unsigned age = (g_GuiWin32.spinner_frame + GUI_SPINNER_DOTS - idx) % GUI_SPINNER_DOTS;
        int shade = 0xF0 - (int)age * (0xF0 - 0x50) / (GUI_SPINNER_DOTS - 1);
        HBRUSH brush = CreateSolidBrush(RGB(shade, shade, shade));
        HGDIOBJ old_brush = SelectObject(hdc, brush);

        float angle = (float)idx * 6.2831853f / GUI_SPINNER_DOTS;
        int x = cx + (int)(radius * sinf(angle));
        int y = cy - (int)(radius * cosf(angle));
        Ellipse(hdc, x - dot, y - dot, x + dot + 1, y + dot + 1);

        SelectObject(hdc, old_brush);
        DeleteObject(brush);
    }
    SelectObject(hdc, old_pen);
}

static void Gui_PaintChecks(HDC hdc)
{
    GuiWin32 *gui = &g_GuiWin32;
    int pad = Gui_Px(12);
    int line_height = Gui_CheckLineHeight();
    int mark_width = Gui_Px(24);
    int y = gui->checks_rect.top + pad;

    for (int check = 0; check < LauncherCheck_Count; ++check) {
        const LauncherCheckStatus *status = &gui->checks[check];
        if (status->state == LauncherCheckState_Pending) {
            continue;
        }

        int x = gui->checks_rect.left + Gui_Px(16);
        RECT mark_rc = {x, y, x + mark_width, y + line_height};
        if (status->state == LauncherCheckState_Running) {
            Gui_DrawSpinner(hdc, x + Gui_Px(8), y + line_height / 2);
        } else {
            bool passed = status->state == LauncherCheckState_Passed;
            SelectObject(hdc, gui->symbol_font);
            SetTextColor(hdc, passed ? RGB(0x5F, 0xD3, 0x5F) : RGB(0xFF, 0x4D, 0x4D));
            DrawTextW(hdc, passed ? L"\x2714" : L"\x274C", 1, &mark_rc, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
        }
        x += mark_width;

        SelectObject(hdc, gui->font);
        const char *title = Launcher_CheckTitle((LauncherCheck)check);
        RECT title_rc = {x, y, gui->checks_rect.right - pad, y + line_height};
        SetTextColor(hdc, RGB(0xF2, 0xF2, 0xF2));
        Gui_DrawText(hdc, title, &title_rc, DT_SINGLELINE | DT_VCENTER | DT_LEFT);

        x += Gui_TextWidth(hdc, title) + Gui_Px(6);
        RECT detail_rc = {x, y, gui->checks_rect.right - pad, y + line_height};
        bool failed = status->state == LauncherCheckState_Failed;
        SetTextColor(hdc, failed ? RGB(0xFF, 0x9A, 0x9A) : RGB(0xC8, 0xC8, 0xC8));
        Gui_DrawText(hdc, status->detail, &detail_rc, DT_SINGLELINE | DT_VCENTER | DT_LEFT | (failed ? DT_END_ELLIPSIS : DT_PATH_ELLIPSIS));

        y += line_height;
    }
}

static void Gui_Paint(HDC hdc)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->composed.dc == NULL) {
        return;
    }

    GuiDib frame;
    if (!Gui_DibCreate(&frame, gui->width, gui->height)) {
        return;
    }
    BitBlt(frame.dc, 0, 0, gui->width, gui->height, gui->composed.dc, 0, 0, SRCCOPY);
    SetBkMode(frame.dc, TRANSPARENT);
    HGDIOBJ old_font = SelectObject(frame.dc, gui->font);

    if (gui->logs_open) {
        RECT title = gui->logs_rect;
        title.left += Gui_Px(16);
        title.top += Gui_Px(12);
        title.bottom = title.top + Gui_Px(32);
        SelectObject(frame.dc, gui->bold_font);
        SetTextColor(frame.dc, RGB(0xF2, 0xF2, 0xF2));
        DrawTextA(frame.dc, "Logs", -1, &title, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    } else if (gui->checks_visible) {
        Gui_PaintChecks(frame.dc);
    }

    // The version line and the progress text have a shadow so they read over
    // the bar and the image.
    SelectObject(frame.dc, gui->small_font);
    RECT version = gui->version_rect;
    OffsetRect(&version, 1, 1);
    SetTextColor(frame.dc, RGB(0, 0, 0));
    Gui_DrawText(frame.dc, gui->version_text, &version, DT_SINGLELINE | DT_BOTTOM | DT_LEFT | DT_END_ELLIPSIS);
    OffsetRect(&version, -1, -1);
    SetTextColor(frame.dc, RGB(0xD8, 0xD8, 0xD8));
    Gui_DrawText(frame.dc, gui->version_text, &version, DT_SINGLELINE | DT_BOTTOM | DT_LEFT | DT_END_ELLIPSIS);

    SelectObject(frame.dc, gui->bold_font);
    RECT text = gui->progress_rect;
    InflateRect(&text, -Gui_Px(12), 0);
    OffsetRect(&text, 1, 1);
    SetTextColor(frame.dc, RGB(0, 0, 0));
    Gui_DrawText(frame.dc, gui->progress_text, &text, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_END_ELLIPSIS);
    OffsetRect(&text, -1, -1);
    SetTextColor(frame.dc, RGB(0xFF, 0xFF, 0xFF));
    Gui_DrawText(frame.dc, gui->progress_text, &text, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_END_ELLIPSIS);

    SelectObject(frame.dc, old_font);
    BitBlt(hdc, 0, 0, gui->width, gui->height, frame.dc, 0, 0, SRCCOPY);
    Gui_DibFree(&frame);
}

// Recomposes the window and everything drawn from it.
static void Gui_Redraw(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    Gui_LayoutMain();
    Gui_Compose();
    RedrawWindow(gui->hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

// --- Owner drawn buttons -----------------------------------------------------

static bool Gui_IsToggled(HWND button)
{
    GuiWin32 *gui = &g_GuiWin32;
    return (button == gui->gear_button && gui->panel == GuiPanel_Settings) ||
           (button == gui->servers_button && gui->panel == GuiPanel_Servers) ||
           (button == gui->logs_button && gui->panel == GuiPanel_Logs);
}

// GWLP_USERDATA of a button holds its GuiButtonKind in the low byte and its
// GuiIcon in the next one.
static GuiButtonKind Gui_ButtonKind(HWND button)
{
    return (GuiButtonKind)(GetWindowLongPtrA(button, GWLP_USERDATA) & 0xFF);
}

static GuiIcon Gui_ButtonIcon(HWND button)
{
    return (GuiIcon)((GetWindowLongPtrA(button, GWLP_USERDATA) >> 8) & 0xFF);
}

static void Gui_SetButtonIcon(HWND button, GuiIcon icon)
{
    LONG_PTR data = GetWindowLongPtrA(button, GWLP_USERDATA);
    SetWindowLongPtrA(button, GWLP_USERDATA, (data & 0xFF) | ((LONG_PTR)icon << 8));
    InvalidateRect(button, NULL, FALSE);
}

// Three computers: one on top linked to two below.
static void Gui_DrawNetworkIcon(HDC hdc, RECT rc, COLORREF color)
{
    int size = Gui_Px(18);
    int cx = (rc.left + rc.right) / 2;
    int cy = (rc.top + rc.bottom) / 2;
    int box_w = size * 5 / 12;
    int box_h = size / 3;
    int top = cy - size / 2;
    int bottom = cy + size / 2;
    int left = cx - size / 2;
    int right = cx + size / 2;

    HPEN pen = CreatePen(PS_SOLID, Gui_Max(1, Gui_Px(2) - 1), color);
    HGDIOBJ old_pen = SelectObject(hdc, pen);
    HGDIOBJ old_brush = SelectObject(hdc, GetStockObject(NULL_BRUSH));

    Rectangle(hdc, cx - box_w / 2, top, cx + box_w / 2 + 1, top + box_h);
    Rectangle(hdc, left, bottom - box_h, left + box_w, bottom);
    Rectangle(hdc, right - box_w, bottom - box_h, right, bottom);

    int left_mid = left + box_w / 2;
    int right_mid = right - box_w / 2;
    MoveToEx(hdc, cx, top + box_h, NULL);
    LineTo(hdc, cx, cy);
    MoveToEx(hdc, left_mid, cy, NULL);
    LineTo(hdc, right_mid + 1, cy);
    MoveToEx(hdc, left_mid, cy, NULL);
    LineTo(hdc, left_mid, bottom - box_h);
    MoveToEx(hdc, right_mid, cy, NULL);
    LineTo(hdc, right_mid, bottom - box_h);

    SelectObject(hdc, old_brush);
    SelectObject(hdc, old_pen);
    DeleteObject(pen);
}

static void Gui_DrawIcon(HDC hdc, GuiIcon icon, RECT rc, COLORREF color)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (icon == GuiIcon_Network) {
        Gui_DrawNetworkIcon(hdc, rc, color);
        return;
    }

    WCHAR glyph = 0;
    HFONT font = gui->symbol_font;
    switch (icon) {
    case GuiIcon_Gear:    glyph = 0x2699; font = gui->gear_font; break;
    case GuiIcon_Back:    glyph = 0x2190; font = gui->big_font; break;
    case GuiIcon_Refresh: glyph = 0x21BB; break;
    case GuiIcon_Copy:    glyph = 0x29C9; break;
    case GuiIcon_Copied:  glyph = 0x2714; break;
    case GuiIcon_Remove:  glyph = 0x2715; break;
    default:              return;
    }
    HGDIOBJ old = SelectObject(hdc, font);
    SetTextColor(hdc, color);
    DrawTextW(hdc, &glyph, 1, &rc, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
    SelectObject(hdc, old);
}

static void Gui_DrawButton(const DRAWITEMSTRUCT *item)
{
    GuiWin32 *gui = &g_GuiWin32;
    HWND button = item->hwndItem;
    int width = item->rcItem.right - item->rcItem.left;
    int height = item->rcItem.bottom - item->rcItem.top;

    GuiDib dib;
    if (!Gui_DibCreate(&dib, width, height)) {
        return;
    }

    RECT all = {0, 0, width, height};
    GuiButtonKind kind = Gui_ButtonKind(button);
    GuiIcon icon = Gui_ButtonIcon(button);
    if (GetParent(button) == gui->hwnd && gui->composed.dc != NULL) {
        RECT pos;
        GetWindowRect(button, &pos);
        MapWindowPoints(NULL, gui->hwnd, (POINT *)&pos, 2);
        BitBlt(dib.dc, 0, 0, width, height, gui->composed.dc, pos.left, pos.top, SRCCOPY);
    } else {
        Gui_FillSolid(dib.dc, &all, GUI_DRAWER_COLOR);
    }

    bool disabled = (item->itemState & ODS_DISABLED) != 0;
    bool pressed = (item->itemState & ODS_SELECTED) != 0;
    int radius = Gui_Px(8);
    COLORREF text_color = disabled ? RGB(0x9A, 0x9A, 0x9A) : RGB(0xFF, 0xFF, 0xFF);

    switch (kind) {
    case GuiButtonKind_Play:
        Gui_Blend(&dib, all, pressed ? RGB(0x24, 0x63, 0x28) : RGB(0x2E, 0x7D, 0x32), 255, radius);
        break;
    case GuiButtonKind_Server:
        if (Launcher_IsRunning() && gui->server_hovered) {
            // Offers to stop the server.
            Gui_Blend(&dib, all, pressed ? RGB(0x8E, 0x2F, 0x2F) : RGB(0xB2, 0x3B, 0x3B), 255, radius);
        } else {
            Gui_Blend(&dib, all, RGB(0, 0, 0), pressed || gui->server_hovered ? 191 : 153, radius);
            if (Launcher_IsRunning()) {
                text_color = RGB(0x8F, 0xE0, 0x8F);
            }
        }
        break;
    case GuiButtonKind_Drawer:
        Gui_Blend(&dib, all, disabled ? RGB(0x2A, 0x2A, 0x2A) : pressed ? RGB(0x50, 0x50, 0x50) : RGB(0x3C, 0x3C, 0x3C), 255, Gui_Px(5));
        break;
    case GuiButtonKind_Destructive:
        Gui_Blend(&dib, all, disabled ? RGB(0x2A, 0x2A, 0x2A) : pressed ? RGB(0x9E, 0x2B, 0x22) : RGB(0xC0, 0x39, 0x2B), 255, Gui_Px(5));
        break;
    default:
        Gui_Blend(&dib, all, RGB(0, 0, 0), pressed || Gui_IsToggled(button) ? 217 : 140, radius);
        break;
    }

    WCHAR label[128];
    int len = GetWindowTextW(button, label, ARRAY_SIZE(label));
    SetBkMode(dib.dc, TRANSPARENT);
    SetTextColor(dib.dc, text_color);
    HFONT font = gui->font;
    if (kind == GuiButtonKind_Play || kind == GuiButtonKind_Server) {
        font = gui->big_font;
    }
    HGDIOBJ old_font = SelectObject(dib.dc, font);
    if (icon != GuiIcon_None && len == 0) {
        Gui_DrawIcon(dib.dc, icon, all, text_color);
    } else if (icon != GuiIcon_None) {
        // The icon then the label, centered together.
        RECT measure = {0, 0, 0, 0};
        DrawTextW(dib.dc, label, len, &measure, DT_SINGLELINE | DT_CALCRECT | DT_NOPREFIX);
        int icon_width = Gui_Px(22);
        int gap = Gui_Px(6);
        int left = (width - (icon_width + gap + (measure.right - measure.left))) / 2;
        RECT icon_rc = {left, 0, left + icon_width, height};
        Gui_DrawIcon(dib.dc, icon, icon_rc, text_color);
        RECT text_rc = {left + icon_width + gap, 0, width, height};
        SetTextColor(dib.dc, text_color);
        DrawTextW(dib.dc, label, len, &text_rc, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX);
    } else {
        DrawTextW(dib.dc, label, len, &all, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
    }
    SelectObject(dib.dc, old_font);

    if ((item->itemState & ODS_FOCUS) && !(item->itemState & ODS_NOFOCUSRECT)) {
        RECT focus = all;
        InflateRect(&focus, -Gui_Px(3), -Gui_Px(3));
        DrawFocusRect(dib.dc, &focus);
    }

    BitBlt(item->hDC, item->rcItem.left, item->rcItem.top, width, height, dib.dc, 0, 0, SRCCOPY);
    Gui_DibFree(&dib);
}

static HWND Gui_CreateButton(HWND parent, const char *text, int id, GuiButtonKind kind)
{
    HWND hwnd = CreateWindowExA(
        0, "BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | BS_OWNERDRAW,
        0, 0, 0, 0, parent, (HMENU)(INT_PTR)id, GetModuleHandleA(NULL), NULL);
    SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)kind);
    return hwnd;
}

static HWND Gui_CreateText(HWND parent, const char *text, GuiTextKind kind)
{
    HWND hwnd = CreateWindowExA(
        0, "STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
        0, 0, 0, 0, parent, NULL, GetModuleHandleA(NULL), NULL);
    SendMessageA(hwnd, WM_SETFONT, (WPARAM)(kind == GuiTextKind_Heading ? g_GuiWin32.bold_font : g_GuiWin32.font), FALSE);
    SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)kind);
    return hwnd;
}

// A single line that's cut with "..." when it doesn't fit.
static HWND Gui_CreateLabel(HWND parent, const char *text, GuiTextKind kind)
{
    HWND hwnd = CreateWindowExA(
        0, "STATIC", "", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE | SS_ENDELLIPSIS,
        0, 0, 0, 0, parent, NULL, GetModuleHandleA(NULL), NULL);
    SendMessageA(hwnd, WM_SETFONT, (WPARAM)g_GuiWin32.font, FALSE);
    SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)kind);
    Gui_SetTextUtf8(hwnd, text);
    return hwnd;
}

static void Gui_SetTextKind(HWND hwnd, GuiTextKind kind)
{
    if ((GuiTextKind)GetWindowLongPtrA(hwnd, GWLP_USERDATA) != kind) {
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)kind);
        InvalidateRect(hwnd, NULL, TRUE);
    }
}

// Text colors on the drawer and the Servers panel.
static LRESULT Gui_PanelStaticColor(HDC hdc, HWND control)
{
    GuiWin32 *gui = &g_GuiWin32;
    COLORREF color = RGB(0xB8, 0xB8, 0xB8);
    if (control == gui->folder_edit) {
        // Disabled edits ask for static colors.
        color = RGB(0x8A, 0x8A, 0x8A);
    } else {
        switch ((GuiTextKind)GetWindowLongPtrA(control, GWLP_USERDATA)) {
        case GuiTextKind_Heading: color = RGB(0xEE, 0xEE, 0xEE); break;
        case GuiTextKind_Locked:  color = RGB(0xFF, 0xCC, 0x66); break;
        case GuiTextKind_Column:  color = RGB(0x9A, 0x9A, 0x9A); break;
        case GuiTextKind_Label:   color = RGB(0xEE, 0xEE, 0xEE); break;
        case GuiTextKind_Address: color = RGB(0xC8, 0xC8, 0xC8); break;
        case GuiTextKind_Online:  color = RGB(0x8F, 0xE0, 0x8F); break;
        case GuiTextKind_Offline: color = RGB(0x9A, 0x9A, 0x9A); break;
        default: break;
        }
    }
    SetTextColor(hdc, color);
    SetBkColor(hdc, GUI_DRAWER_COLOR);
    return (LRESULT)gui->drawer_brush;
}

// --- Logs --------------------------------------------------------------------

// Called from any thread: hand the line to the window's thread.
static void Gui_LogSink(unsigned level, const char *line, void *param)
{
    UNREFERENCED_PARAMETER(param);

    HWND hwnd = g_GuiWin32.hwnd;
    if (hwnd == NULL) {
        return;
    }

    size_t len = strlen(line);
    char *copy = malloc(len + 1);
    if (copy == NULL) {
        return;
    }
    memcpy(copy, line, len + 1);

    if (!PostMessageA(hwnd, GUI_WM_LOG, (WPARAM)level, (LPARAM)copy)) {
        free(copy);
    }
}

static LONG Gui_LogLength(HWND edit)
{
    GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    return (LONG)SendMessageW(edit, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
}

static void Gui_AppendLog(unsigned level, const char *line)
{
    HWND edit = g_GuiWin32.log_edit;

    // The line plus the paragraph break, as UTF-16 for the rich edit.
    int count = MultiByteToWideChar(CP_UTF8, 0, line, -1, NULL, 0);
    if (count <= 0) {
        return;
    }
    WCHAR *text = malloc(((size_t)count + 1) * sizeof(WCHAR));
    if (text == NULL) {
        return;
    }
    MultiByteToWideChar(CP_UTF8, 0, line, -1, text, count);
    text[count - 1] = L'\r';
    text[count] = 0;

    // Keep the log from growing without bound.
    LONG length = Gui_LogLength(edit);
    if (length > 512 * 1024) {
        CHARRANGE cut = { 0, length / 2 };
        SendMessageW(edit, EM_EXSETSEL, 0, (LPARAM)&cut);
        SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)L"");
        length = Gui_LogLength(edit);
    }

    CHARRANGE end = { length, length };
    SendMessageW(edit, EM_EXSETSEL, 0, (LPARAM)&end);

    // Text inserted at an empty selection takes the selection's format.
    CHARFORMAT2W format = {0};
    format.cbSize = sizeof(format);
    format.dwMask = CFM_COLOR;
    if (level == LOG_ERROR) {
        format.crTextColor = GUI_LOG_ERROR_COLOR;
    } else if (level == LOG_WARN) {
        format.crTextColor = GUI_LOG_WARN_COLOR;
    } else {
        format.crTextColor = GUI_LOG_TEXT_COLOR;
    }
    SendMessageW(edit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);

    SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)text);
    SendMessageW(edit, EM_SCROLLCARET, 0, 0);
    free(text);
}

// Errors don't open a message box: the line saying what failed is logged and
// the logs are opened. The reason is the error logged just before it.
static void Gui_ReportFailure(const char *what)
{
    Launcher_LogError(what);
    Gui_ShowPanel(GuiPanel_Logs);
}

static void Gui_ExportLogs(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    char path[MAX_PATH] = "OpenTyria.log";

    OPENFILENAMEA ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = gui->hwnd;
    ofn.lpstrFilter = "Log files (*.log)\0*.log\0Text files (*.txt)\0*.txt\0All files\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = sizeof(path);
    ofn.lpstrDefExt = "log";
    ofn.lpstrTitle = "Export the logs";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameA(&ofn)) {
        return;
    }

    // The rich edit separates lines with CR only. Ask for CRLF and UTF-8.
    GETTEXTLENGTHEX query = { GTL_USECRLF | GTL_PRECISE | GTL_NUMBYTES, CP_UTF8 };
    LONG size = (LONG)SendMessageW(gui->log_edit, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
    char *text = malloc((size_t)size + 1);
    if (text == NULL) {
        return;
    }
    GETTEXTEX get = {0};
    get.cb = (DWORD)size + 1;
    get.flags = GT_USECRLF;
    get.codepage = CP_UTF8;
    SendMessageW(gui->log_edit, EM_GETTEXTEX, (WPARAM)&get, (LPARAM)text);
    text[size] = 0;
    size_t length = strlen(text);

    FILE *file = fopen(path, "wb");
    bool ok = file != NULL && fwrite(text, 1, length, file) == length;
    if (file != NULL && fclose(file) != 0) {
        ok = false;
    }
    free(text);

    if (!ok) {
        char message[MAX_PATH + 64];
        stbsp_snprintf(message, sizeof(message), "Couldn't export the logs to '%s'", path);
        Gui_ReportFailure(message);
    }
}

static void Gui_SetLogsOpen(bool open)
{
    GuiWin32 *gui = &g_GuiWin32;
    gui->logs_open = open;
    ShowWindow(gui->log_edit, open ? SW_SHOW : SW_HIDE);
    ShowWindow(gui->export_button, open ? SW_SHOW : SW_HIDE);
    if (open) {
        SendMessageA(gui->log_edit, EM_SCROLLCARET, 0, 0);
    }
}

// --- Dialogs -----------------------------------------------------------------


static bool Gui_Confirm(const char *message)
{
    return MessageBoxA(g_GuiWin32.hwnd, message, "OpenTyria", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) == IDOK;
}

static int CALLBACK Gui_BrowseCallback(HWND hwnd, UINT msg, LPARAM lparam, LPARAM data)
{
    UNREFERENCED_PARAMETER(lparam);
    if (msg == BFFM_INITIALIZED && data != 0) {
        SendMessageA(hwnd, BFFM_SETSELECTIONA, TRUE, data);
    }
    return 0;
}

static bool Gui_PickFolder(char *result, size_t size)
{
    char display[MAX_PATH];
    const char *current = Launcher_GetDataFolder();

    BROWSEINFOA info = {0};
    info.hwndOwner = g_GuiWin32.hwnd;
    info.pszDisplayName = display;
    info.lpszTitle = "Select the folder with Gw.dat";
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    info.lpfn = Gui_BrowseCallback;
    info.lParam = (LPARAM)(current && current[0] ? current : NULL);

    LPITEMIDLIST item = SHBrowseForFolderA(&info);
    if (item == NULL) {
        return false;
    }

    char path[MAX_PATH];
    bool ok = SHGetPathFromIDListA(item, path) != FALSE;
    CoTaskMemFree(item);
    if (ok) {
        stbsp_snprintf(result, (int)size, "%s", path);
    }
    return ok;
}

static void Gui_SetBusyCursor(bool busy)
{
    g_GuiWin32.busy_cursor = busy;
    SetCursor(LoadCursor(NULL, busy ? IDC_WAIT : IDC_ARROW));
}

// --- State -------------------------------------------------------------------

static void Gui_UpdateChecks(bool *all_passed, bool *any_failed, int *finished, LauncherCheck *current)
{
    GuiWin32 *gui = &g_GuiWin32;
    *all_passed = true;
    *any_failed = false;
    *finished = 0;
    *current = LauncherCheck_Count;

    for (int check = 0; check < LauncherCheck_Count; ++check) {
        LauncherCheckStatus *status = &gui->checks[check];
        Launcher_GetCheckStatus((LauncherCheck)check, status);
        if (status->state != LauncherCheckState_Passed) {
            *all_passed = false;
        }
        if (status->state == LauncherCheckState_Passed || status->state == LauncherCheckState_Failed) {
            *finished += 1;
        }
        if (status->state == LauncherCheckState_Failed) {
            *any_failed = true;
        }
        if (status->state == LauncherCheckState_Running && *current == LauncherCheck_Count) {
            *current = (LauncherCheck)check;
        }
    }
}

static void Gui_LayoutDrawer(void);

// "Start server" until the server runs then "Server is running" which offers
// to stop it on hover. Play reads "Start server and play" until the server runs.
static void Gui_RefreshServerButton(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    const char *label = "Start server";
    if (Launcher_IsRunning()) {
        label = gui->server_hovered ? "Stop server" : "Server is running";
    }

    char current[64];
    GetWindowTextA(gui->server_button, current, sizeof(current));
    if (strcmp(current, label) != 0) {
        SetWindowTextA(gui->server_button, label);
    }
    InvalidateRect(gui->server_button, NULL, FALSE);

    const char *play_label = Launcher_IsRunning() ? "Play" : "Start server and play";
    GetWindowTextA(gui->play_button, current, sizeof(current));
    if (strcmp(current, play_label) != 0) {
        SetWindowTextA(gui->play_button, play_label);
        InvalidateRect(gui->play_button, NULL, FALSE);
    }
}

static void Gui_Refresh(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    bool busy = Launcher_IsBusy();
    bool running = Launcher_IsRunning();
    bool playing = gui->play_step >= 0;

    bool all_passed, any_failed;
    int finished;
    LauncherCheck current;
    Gui_UpdateChecks(&all_passed, &any_failed, &finished, &current);

    const char *text;
    if (playing) {
        gui->progress_fraction = (double)gui->play_step / gui->play_end;
        text = Launcher_PlayStepTitle((LauncherPlayStep)gui->play_step);
    } else if (busy) {
        gui->progress_fraction = (double)finished / LauncherCheck_Count;
        text = current != LauncherCheck_Count ? Launcher_CheckTitle(current) : "Checking...";
    } else if (running || all_passed) {
        // Hidden behind the buttons.
        gui->progress_fraction = 1.0;
        text = "";
    } else {
        gui->progress_fraction = (double)finished / LauncherCheck_Count;
        text = "A check failed. Fix it in the settings.";
    }
    stbsp_snprintf(gui->progress_text, sizeof(gui->progress_text), "%s", text);
    Launcher_GetVersionText(gui->version_text, sizeof(gui->version_text));

    // The bar turns into the buttons once every check passed. While the server
    // runs Play opens another Guild Wars.
    bool can_play = !playing && (running || Launcher_CanStart());
    if (Gui_HasVisibleStyle(gui->play_button) != can_play) {
        ShowWindow(gui->server_button, can_play ? SW_SHOW : SW_HIDE);
        ShowWindow(gui->play_button, can_play ? SW_SHOW : SW_HIDE);
    }
    Gui_RefreshServerButton();

    // The server uses the database, keys and data folder so they can't change
    // under it.
    bool can_edit = !busy && !running && !playing;
    EnableWindow(gui->reset_button, can_edit);
    EnableWindow(gui->restore_button, can_edit);
    // A backup only reads the database and the log isn't used by the server so
    // both also work while the server runs.
    EnableWindow(gui->backup_button, !busy);
    EnableWindow(gui->clear_logs_button, !busy);
    // The setting also applies to a running server.
    EnableWindow(gui->trace_check, !busy);
    EnableWindow(gui->trace_text, !busy);
    EnableWindow(gui->folder_edit, can_edit);
    EnableWindow(gui->browse_button, can_edit);
    EnableWindow(gui->regen_button, can_edit);
    // Copying only reads the keys so it also works while the server runs.
    EnableWindow(gui->copy_details_button, !busy && Launcher_GetClientKeys(NULL, 0));
    if (Gui_HasVisibleStyle(gui->locked_label) != running) {
        ShowWindow(gui->locked_label, running ? SW_SHOW : SW_HIDE);
        Gui_LayoutDrawer();
    }

    // Keep the checks on screen until they all pass, then hide them shortly
    // after.
    if (busy || !all_passed) {
        if (gui->hide_pending) {
            KillTimer(gui->hwnd, GUI_TIMER_HIDE_CHECKS);
            gui->hide_pending = false;
        }
        gui->checks_visible = true;
    } else if (gui->checks_visible && !gui->hide_pending) {
        gui->hide_pending = true;
        SetTimer(gui->hwnd, GUI_TIMER_HIDE_CHECKS, GUI_HIDE_CHECKS_MS, NULL);
    }

    Gui_RefreshServers();
    Gui_Redraw();
}

static void Gui_ShowDataFolder(void)
{
    SetWindowTextA(g_GuiWin32.folder_edit, Launcher_GetDataFolder());
}

// Shows the checks again after they reran. They hide shortly after if they
// all passed.
static void Gui_ShowChecks(void)
{
    g_GuiWin32.checks_visible = true;
}

static void Gui_WatchTask(int ret, const char *failure)
{
    Gui_ShowChecks();
    if (ret != 0) {
        Gui_ReportFailure(failure);
    } else {
        SetTimer(g_GuiWin32.hwnd, GUI_TIMER_TASK, 100, NULL);
    }
    Gui_Refresh();
}

static void Gui_OnTaskTimer(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    gui->spinner_frame = (gui->spinner_frame + 1) % GUI_SPINNER_DOTS;

    if (!Launcher_PollTask()) {
        KillTimer(gui->hwnd, GUI_TIMER_TASK);
        Gui_ShowDataFolder();
    }
    Gui_Refresh();
}

static void Gui_PlayDone(bool ok)
{
    GuiWin32 *gui = &g_GuiWin32;
    int step = gui->play_step;
    gui->play_step = -1;
    KillTimer(gui->hwnd, GUI_TIMER_PLAY);
    Gui_SetBusyCursor(false);

    if (!ok) {
        if (step >= LauncherPlayStep_Patch && Launcher_IsRunning()) {
            Gui_ReportFailure("Guild Wars couldn't be launched. The server is still running.");
        } else {
            Gui_ReportFailure("Couldn't start the server");
        }
    }
    Gui_Refresh();
}

// Runs one step of "Play" per tick so the progress bar updates in between.
static void Gui_OnPlayTimer(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->play_step < 0) {
        KillTimer(gui->hwnd, GUI_TIMER_PLAY);
        return;
    }

    Gui_SetBusyCursor(true);
    if (Launcher_RunPlayStep((LauncherPlayStep)gui->play_step) != 0) {
        Gui_PlayDone(false);
        return;
    }

    gui->play_step += 1;
    if (gui->play_step >= gui->play_end) {
        Gui_PlayDone(true);
        return;
    }
    Gui_Refresh();
}

// Runs the steps before `end`. Steps already done are skipped.
static void Gui_StartPlaySteps(LauncherPlayStep end)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->play_step >= 0) {
        return;
    }

    // Once the server runs the progress only covers the client steps.
    gui->play_step = Launcher_IsRunning() ? LauncherPlayStep_Patch : 0;
    gui->play_end = end;
    Gui_Refresh();
    SetTimer(gui->hwnd, GUI_TIMER_PLAY, 50, NULL);
}

static void Gui_OnPlay(void)
{
    Gui_StartPlaySteps(LauncherPlayStep_Count);
}

static void Gui_OnServer(void)
{
    if (g_GuiWin32.play_step >= 0) {
        return;
    }

    if (Launcher_IsRunning()) {
        Gui_SetBusyCursor(true);
        Launcher_StopServer();
        Gui_SetBusyCursor(false);
        Gui_Refresh();
    } else {
        Gui_StartPlaySteps(LauncherPlayStep_Patch);
    }
}

// Owner drawn buttons don't track hover so the server button does it here.
static LRESULT CALLBACK Gui_ServerButtonProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam, UINT_PTR id, DWORD_PTR data)
{
    UNREFERENCED_PARAMETER(id);
    UNREFERENCED_PARAMETER(data);
    GuiWin32 *gui = &g_GuiWin32;

    switch (msg) {
    case WM_MOUSEMOVE:
        if (!gui->server_hovered) {
            TRACKMOUSEEVENT track = {0};
            track.cbSize = sizeof(track);
            track.dwFlags = TME_LEAVE;
            track.hwndTrack = hwnd;
            TrackMouseEvent(&track);
            gui->server_hovered = true;
            Gui_RefreshServerButton();
        }
        break;
    case WM_MOUSELEAVE:
        gui->server_hovered = false;
        Gui_RefreshServerButton();
        break;
    }
    return DefSubclassProc(hwnd, msg, wparam, lparam);
}

// --- Settings drawer ---------------------------------------------------------

static int Gui_DrawerWidth(void)
{
    return Gui_Px(360);
}

static int Gui_TextHeight(HWND text, int width)
{
    char buffer[1024];
    GetWindowTextA(text, buffer, sizeof(buffer));
    HDC hdc = GetDC(text);
    HGDIOBJ old = SelectObject(hdc, (HFONT)SendMessageA(text, WM_GETFONT, 0, 0));
    RECT rc = {0, 0, width, 0};
    DrawTextA(hdc, buffer, -1, &rc, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(hdc, old);
    ReleaseDC(text, hdc);
    return rc.bottom - rc.top;
}

static void Gui_LayoutDrawer(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    int pad = Gui_Px(18);
    int width = Gui_DrawerWidth() - 2 * pad;
    int button_height = Gui_Px(30);
    // Below the Settings and Servers buttons.
    int y = Gui_Px(112);

    if (Gui_HasVisibleStyle(gui->locked_label)) {
        int h = Gui_TextHeight(gui->locked_label, width);
        MoveWindow(gui->locked_label, pad, y, width, h, TRUE);
        y += h + Gui_Px(14);
    }

    HWND sections[4][2] = {
        { gui->folder_heading, gui->folder_hint },
        { gui->backup_heading, gui->backup_hint },
        { gui->db_heading,     gui->db_hint },
        { gui->trace_heading,  gui->trace_hint },
    };
    for (int idx = 0; idx < 4; ++idx) {
        int h = Gui_TextHeight(sections[idx][0], width);
        MoveWindow(sections[idx][0], pad, y, width, h, TRUE);
        y += h + Gui_Px(6);
        h = Gui_TextHeight(sections[idx][1], width);
        MoveWindow(sections[idx][1], pad, y, width, h, TRUE);
        y += h + Gui_Px(8);

        switch (idx) {
        case 0: {
            int browse_width = Gui_Px(90);
            MoveWindow(gui->folder_edit, pad, y, width - browse_width - Gui_Px(6), button_height, TRUE);
            MoveWindow(gui->browse_button, pad + width - browse_width, y, browse_width, button_height, TRUE);
            break;
        }
        case 1:
            MoveWindow(gui->backup_button, pad, y, Gui_Px(150), button_height, TRUE);
            MoveWindow(gui->restore_button, pad + Gui_Px(156), y, Gui_Px(150), button_height, TRUE);
            break;
        case 2:
            MoveWindow(gui->reset_button, pad, y, Gui_Px(150), button_height, TRUE);
            MoveWindow(gui->clear_logs_button, pad + Gui_Px(156), y, Gui_Px(150), button_height, TRUE);
            break;
        case 3: {
            int check_w = Gui_Px(18);
            int button_w = Gui_Px(150);
            MoveWindow(gui->trace_check, pad, y, check_w, button_height, TRUE);
            MoveWindow(gui->trace_text, pad + check_w + Gui_Px(4), y,
                Gui_Max(0, width - check_w - button_w - Gui_Px(10)), button_height, TRUE);
            MoveWindow(gui->traces_button, pad + width - button_w, y, button_w, button_height, TRUE);
            break;
        }
        }
        y += button_height + Gui_Px(26);
    }
}

static void Gui_ApplyDataFolder(bool only_if_changed)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (Launcher_IsBusy() || Launcher_IsRunning() || gui->play_step >= 0) {
        return;
    }

    char path[MAX_PATH * 2];
    GetWindowTextA(gui->folder_edit, path, sizeof(path));
    // Trim the spaces around a pasted path.
    char *start = path;
    while (*start == ' ' || *start == '\t') {
        ++start;
    }
    size_t len = strlen(start);
    while (len != 0 && (start[len - 1] == ' ' || start[len - 1] == '\t')) {
        start[--len] = 0;
    }

    if (!only_if_changed || strcmp(start, Launcher_GetDataFolder()) != 0) {
        // Failures show in the checks.
        Launcher_SetDataFolder(start);
        Gui_ShowChecks();
        Gui_Refresh();
    }
}

static void Gui_OnBrowse(void)
{
    char folder[MAX_PATH];
    if (Gui_PickFolder(folder, sizeof(folder))) {
        SetWindowTextA(g_GuiWin32.folder_edit, folder);
        Gui_ApplyDataFolder(false);
    }
}

static void Gui_OnResetDatabase(void)
{
    bool confirmed = Gui_Confirm(
        "Reset the database?\n\n"
        "This completely erases any existing data: every account, character, item, and "
        "guild is deleted and the database is recreated empty. This can't be undone.");
    if (confirmed) {
        Gui_WatchTask(Launcher_StartResetDatabase(), "Couldn't reset the database");
    }
}

static void Gui_OnClearLogs(void)
{
    bool confirmed = Gui_Confirm(
        "Clear the log?\n\n"
        "Every log line saved in the database is erased. The lines shown in Logs stay.");
    if (confirmed && Launcher_ClearLogs() != 0) {
        Gui_ReportFailure("Couldn't clear the log");
    }
}

static void Gui_OnBackup(void)
{
    Gui_SetBusyCursor(true);
    char path[MAX_PATH * 2];
    int ret = Launcher_BackupDatabase(path, sizeof(path));
    Gui_SetBusyCursor(false);
    if (ret != 0) {
        Gui_ReportFailure("Couldn't back up the database");
        return;
    }
    char message[MAX_PATH * 2 + 64];
    stbsp_snprintf(message, sizeof(message), "The database was backed up to\n\n%s", path);
    MessageBoxA(g_GuiWin32.hwnd, message, "OpenTyria", MB_OK | MB_ICONINFORMATION);
}

static void Gui_OnRestore(void)
{
    bool confirmed = Gui_Confirm(
        "Restore a backup?\n\n"
        "The database is replaced with the backup you pick next. Every account, character, "
        "and item made since that backup is lost.");
    if (!confirmed) {
        return;
    }

    char backups[MAX_PATH];
    Launcher_GetBackupFolder(backups, sizeof(backups));
    char path[MAX_PATH] = "";
    OPENFILENAMEA ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_GuiWin32.hwnd;
    ofn.lpstrFilter = "Database backups (*.db.gz)\0*.db.gz\0All files\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = sizeof(path);
    ofn.lpstrInitialDir = backups;
    ofn.lpstrTitle = "Restore the database";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (GetOpenFileNameA(&ofn)) {
        Gui_WatchTask(Launcher_StartRestoreDatabase(path), "Couldn't restore the database");
    }
}

// Puts the UTF-8 `text` on the clipboard with Windows line endings so
// Notepad shows the lines.
static bool Gui_CopyText(const char *text)
{
    int wide_len = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
    if (wide_len <= 0) {
        return false;
    }
    WCHAR *wide = malloc((size_t)wide_len * sizeof(WCHAR));
    if (wide == NULL) {
        return false;
    }
    MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, wide_len);

    size_t len = 0;
    for (const WCHAR *c = wide; *c != 0; ++c) {
        len += *c == L'\n' ? 2 : 1;
    }

    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (len + 1) * sizeof(WCHAR));
    if (memory == NULL) {
        free(wide);
        return false;
    }
    WCHAR *dst = (WCHAR *)GlobalLock(memory);
    if (dst == NULL) {
        GlobalFree(memory);
        free(wide);
        return false;
    }
    for (const WCHAR *c = wide; *c != 0; ++c) {
        if (*c == L'\n') {
            *dst++ = L'\r';
        }
        *dst++ = *c;
    }
    *dst = 0;
    GlobalUnlock(memory);
    free(wide);

    if (!OpenClipboard(g_GuiWin32.hwnd)) {
        GlobalFree(memory);
        return false;
    }
    EmptyClipboard();
    // The clipboard owns the memory once this succeeds.
    bool ok = SetClipboardData(CF_UNICODETEXT, memory) != NULL;
    CloseClipboard();
    if (!ok) {
        GlobalFree(memory);
    }
    return ok;
}

static void Gui_SetDrawerOpen(bool open)
{
    GuiWin32 *gui = &g_GuiWin32;
    gui->drawer_open = open;
    if (open) {
        ShowWindow(gui->drawer, SW_SHOWNA);
    }
    SetTimer(gui->hwnd, GUI_TIMER_DRAWER, 15, NULL);
}

// Opens `panel` and closes the others (GuiPanel_None closes them all).
static void Gui_ShowPanel(GuiPanel panel)
{
    GuiWin32 *gui = &g_GuiWin32;
    gui->panel = panel;

    // A hidden window can't keep the focus.
    HWND focus = GetFocus();
    if (focus != NULL && focus != gui->hwnd && (IsChild(gui->drawer, focus) || IsChild(gui->servers, focus))) {
        SetFocus(gui->hwnd);
    }

    if ((panel == GuiPanel_Settings) != gui->drawer_open) {
        Gui_SetDrawerOpen(panel == GuiPanel_Settings);
    }
    if ((panel == GuiPanel_Logs) != gui->logs_open) {
        Gui_SetLogsOpen(panel == GuiPanel_Logs);
    }

    bool servers = panel == GuiPanel_Servers;
    if (servers) {
        Launcher_RefreshServers();
        Gui_RefreshServers();
        SetTimer(gui->hwnd, GUI_TIMER_SERVERS, GUI_SERVERS_MS, NULL);
        SetWindowPos(gui->servers, HWND_TOP, 0, 0, gui->width, gui->height, SWP_SHOWWINDOW);
    } else {
        KillTimer(gui->hwnd, GUI_TIMER_SERVERS);
        ShowWindow(gui->servers, SW_HIDE);
    }

    InvalidateRect(gui->gear_button, NULL, FALSE);
    InvalidateRect(gui->servers_button, NULL, FALSE);
    InvalidateRect(gui->logs_button, NULL, FALSE);
    Gui_Refresh();
}

// The toggle buttons open their panel or close it again.
static void Gui_TogglePanel(GuiPanel panel)
{
    Gui_ShowPanel(g_GuiWin32.panel == panel ? GuiPanel_None : panel);
}

static void Gui_OnDrawerTimer(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    int width = Gui_DrawerWidth();
    int target = gui->drawer_open ? 0 : -width;
    int step = Gui_Max(1, width / 8);

    if (gui->drawer_x < target) {
        gui->drawer_x = Gui_Min(target, gui->drawer_x + step);
    } else if (gui->drawer_x > target) {
        gui->drawer_x = Gui_Max(target, gui->drawer_x - step);
    }
    SetWindowPos(gui->drawer, NULL, gui->drawer_x, 0, width, gui->height, SWP_NOZORDER | SWP_NOACTIVATE);

    if (gui->drawer_x == target) {
        KillTimer(gui->hwnd, GUI_TIMER_DRAWER);
        if (!gui->drawer_open) {
            ShowWindow(gui->drawer, SW_HIDE);
        }
    }
}

static void Gui_SaveLocalServer(void);

// Enter in the data folder field checks the folder and in the server fields
// saves them instead of pressing a default button.
static LRESULT CALLBACK Gui_EnterEditProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam, UINT_PTR id, DWORD_PTR data)
{
    UNREFERENCED_PARAMETER(id);
    UNREFERENCED_PARAMETER(data);

    switch (msg) {
    case WM_GETDLGCODE:
        if (lparam != 0 && ((MSG *)lparam)->message == WM_KEYDOWN && ((MSG *)lparam)->wParam == VK_RETURN) {
            return DLGC_WANTALLKEYS | DefSubclassProc(hwnd, msg, wparam, lparam);
        }
        break;
    case WM_KEYDOWN:
        if (wparam == VK_RETURN) {
            if (GetDlgCtrlID(hwnd) == GUI_ID_FOLDER_EDIT) {
                Gui_ApplyDataFolder(false);
            } else {
                Gui_SaveLocalServer();
            }
            return 0;
        }
        break;
    case WM_CHAR:
        if (wparam == '\r') {
            return 0; // no beep
        }
        break;
    }
    return DefSubclassProc(hwnd, msg, wparam, lparam);
}

// `toggle` is true when the label was clicked rather than the check box.
static void Gui_OnTraceClicked(bool toggle)
{
    GuiWin32 *gui = &g_GuiWin32;
    bool checked = SendMessageA(gui->trace_check, BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (toggle) {
        checked = !checked;
        SendMessageA(gui->trace_check, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    if (Launcher_SetTraceMessages(checked) != 0) {
        Gui_ReportFailure("Couldn't change the setting");
        SendMessageA(gui->trace_check, BM_SETCHECK,
            Launcher_GetTraceMessages() ? BST_CHECKED : BST_UNCHECKED, 0);
    }
}

static void Gui_OnOpenTraces(void)
{
    char folder[1024];
    Launcher_GetTracesFolder(folder, sizeof(folder));
    if (folder[0] == 0) {
        Gui_ReportFailure("Couldn't create the traces folder");
        return;
    }
    // The path is UTF-8 (see sys_get_app_data_dir).
    WCHAR wide[1024];
    if (MultiByteToWideChar(CP_UTF8, 0, folder, -1, wide, ARRAY_SIZE(wide)) <= 0 ||
        (INT_PTR)ShellExecuteW(g_GuiWin32.hwnd, L"open", wide, NULL, NULL, SW_SHOWNORMAL) <= 32) {
        char message[1024 + 64];
        stbsp_snprintf(message, sizeof(message), "Couldn't open '%s'", folder);
        Gui_ReportFailure(message);
    }
}

static LRESULT CALLBACK Gui_DrawerProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    GuiWin32 *gui = &g_GuiWin32;

    switch (msg) {
    case WM_COMMAND:
        if (LOWORD(wparam) == GUI_ID_FOLDER_EDIT) {
            if (HIWORD(wparam) == EN_KILLFOCUS) {
                Gui_ApplyDataFolder(true);
            }
            return 0;
        }
        if (LOWORD(wparam) == GUI_ID_TRACE || LOWORD(wparam) == GUI_ID_TRACE_TEXT) {
            if (HIWORD(wparam) == BN_CLICKED) {
                // STN_CLICKED has the same value as BN_CLICKED.
                Gui_OnTraceClicked(LOWORD(wparam) == GUI_ID_TRACE_TEXT);
            }
            return 0;
        }
        // The buttons are handled by the main window.
        return SendMessageA(gui->hwnd, msg, wparam, lparam);
    case WM_DRAWITEM:
        Gui_DrawButton((const DRAWITEMSTRUCT *)lparam);
        return TRUE;
    case WM_CTLCOLORSTATIC:
        return Gui_PanelStaticColor((HDC)wparam, (HWND)lparam);
    }
    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

static void Gui_CreateDrawer(HWND parent)
{
    GuiWin32 *gui = &g_GuiWin32;
    HINSTANCE instance = GetModuleHandleA(NULL);

    WNDCLASSEXA wc = {0};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = Gui_DrawerProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = gui->drawer_brush;
    wc.lpszClassName = "OpenTyriaDrawer";
    RegisterClassExA(&wc);

    gui->drawer_x = -Gui_DrawerWidth();
    gui->drawer = CreateWindowExA(
        WS_EX_CONTROLPARENT, wc.lpszClassName, "", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
        gui->drawer_x, 0, Gui_DrawerWidth(), 100, parent, NULL, instance, NULL);
    HWND d = gui->drawer;

    gui->locked_label = Gui_CreateText(d, "The settings are locked while the server is running.", GuiTextKind_Locked);
    ShowWindow(gui->locked_label, SW_HIDE);

    gui->folder_heading = Gui_CreateText(d, "Guild Wars data folder", GuiTextKind_Heading);
    gui->folder_hint = Gui_CreateText(d,
        "The folder containing Gw.dat (and Gw.exe). It's checked again when you press "
        "Enter or leave the field.", GuiTextKind_Hint);
    gui->folder_edit = CreateWindowExA(
        WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 0, 0, d, (HMENU)(INT_PTR)GUI_ID_FOLDER_EDIT, instance, NULL);
    SendMessageA(gui->folder_edit, WM_SETFONT, (WPARAM)gui->font, FALSE);
    SendMessageA(gui->folder_edit, EM_SETCUEBANNER, TRUE, (LPARAM)L"Folder containing Gw.dat");
    SetWindowSubclass(gui->folder_edit, Gui_EnterEditProc, 1, 0);
    gui->browse_button = Gui_CreateButton(d, "Browse...", GUI_ID_BROWSE, GuiButtonKind_Drawer);

    gui->backup_heading = Gui_CreateText(d, "Backup and restore", GuiTextKind_Heading);
    gui->backup_hint = Gui_CreateText(d,
        "Back up the current database to the backups folder. Restore replaces the database with a backup.",
        GuiTextKind_Hint);
    gui->backup_button = Gui_CreateButton(d, "Back up", GUI_ID_BACKUP, GuiButtonKind_Drawer);
    gui->restore_button = Gui_CreateButton(d, "Restore", GUI_ID_RESTORE, GuiButtonKind_Drawer);

    gui->db_heading = Gui_CreateText(d, "Database", GuiTextKind_Heading);
    gui->db_hint = Gui_CreateText(d,
        "Reset database recreates the database from scratch. Every account, character, and item is "
        "erased. Clear log erases the log saved in the database.",
        GuiTextKind_Hint);
    gui->reset_button = Gui_CreateButton(d, "Reset database", GUI_ID_RESET_DB, GuiButtonKind_Destructive);
    gui->clear_logs_button = Gui_CreateButton(d, "Clear log", GUI_ID_CLEAR_LOGS, GuiButtonKind_Drawer);

    gui->trace_heading = Gui_CreateText(d, "Debugging", GuiTextKind_Heading);
    gui->trace_hint = Gui_CreateText(d,
        "Record messages saves every message the server exchanges with the clients with its fields "
        "decoded in the traces folder. A new file starts every time the server starts.",
        GuiTextKind_Hint);
    gui->trace_check = CreateWindowExA(
        0, "BUTTON", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
        0, 0, 0, 0, d, (HMENU)(INT_PTR)GUI_ID_TRACE, instance, NULL);
    SendMessageA(gui->trace_check, BM_SETCHECK, Launcher_GetTraceMessages() ? BST_CHECKED : BST_UNCHECKED, 0);
    gui->trace_text = CreateWindowExA(
        0, "STATIC", "", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE | SS_NOTIFY,
        0, 0, 0, 0, d, (HMENU)(INT_PTR)GUI_ID_TRACE_TEXT, instance, NULL);
    SendMessageA(gui->trace_text, WM_SETFONT, (WPARAM)gui->font, FALSE);
    SetWindowLongPtrA(gui->trace_text, GWLP_USERDATA, (LONG_PTR)GuiTextKind_Label);
    SetWindowTextA(gui->trace_text, "Record messages");
    gui->traces_button = Gui_CreateButton(d, "Open traces folder", GUI_ID_OPEN_TRACES, GuiButtonKind_Drawer);

    Gui_LayoutDrawer();
}

// --- Servers panel -----------------------------------------------------------

typedef struct GuiServerColumns {
    int name_x, name_w;
    int address_x, address_w;
    int players_x, players_w;
    int actions_x;
    int connect_x, connect_w;
} GuiServerColumns;

static int Gui_ServerRowHeight(void)
{
    return Gui_Px(30);
}

static GuiServerColumns Gui_ServerColumnsFor(int width)
{
    GuiServerColumns cols;
    int gap = Gui_Px(12);
    int players_w = Gui_Px(64);
    int actions_w = 2 * Gui_Px(32) + Gui_Px(6);
    cols.connect_w = Gui_Px(96);
    int flex = Gui_Max(Gui_Px(160), width - players_w - actions_w - cols.connect_w - 4 * gap);
    cols.name_x = 0;
    cols.name_w = flex / 2;
    cols.address_x = cols.name_x + cols.name_w + gap;
    cols.address_w = flex - cols.name_w;
    cols.players_x = cols.address_x + cols.address_w + gap;
    cols.players_w = players_w;
    cols.actions_x = cols.players_x + players_w + gap;
    cols.connect_x = cols.actions_x + actions_w + gap;
    return cols;
}

// Positions every row of the list for the current scroll position.
static void Gui_LayoutServerList(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->server_list == NULL) {
        return;
    }

    RECT client;
    GetClientRect(gui->server_list, &client);
    int width = client.right - client.left;
    int height = client.bottom - client.top;
    int row_h = Gui_ServerRowHeight();
    int row_gap = Gui_Px(8);
    int header_h = Gui_Px(20);
    int icon_w = Gui_Px(32);

    int message_h = Gui_Px(96);
    int check_w = Gui_Px(20);

    // Header, this computer's row, its login message, the rule and the other
    // rows.
    int rows = gui->remote_count != 0 ? (int)gui->remote_count : 1;
    int login_h = header_h + Gui_Px(6) + message_h + Gui_Px(6) + row_h + Gui_Px(10);
    int content = header_h + Gui_Px(6) + row_h + Gui_Px(10) + login_h + Gui_Px(11) + rows * (row_h + row_gap);
    gui->server_list_content = content;
    int max_scroll = Gui_Max(0, content - height);
    gui->server_list_scroll = Gui_Max(0, Gui_Min(gui->server_list_scroll, max_scroll));

    SCROLLINFO info = {0};
    info.cbSize = sizeof(info);
    info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    info.nMin = 0;
    info.nMax = content - 1;
    info.nPage = (UINT)Gui_Max(0, height);
    info.nPos = gui->server_list_scroll;
    SetScrollInfo(gui->server_list, SB_VERT, &info, TRUE);

    // The scroll bar may have changed the width.
    GetClientRect(gui->server_list, &client);
    width = client.right - client.left;
    GuiServerColumns cols = Gui_ServerColumnsFor(width);

    int y = -gui->server_list_scroll;
    MoveWindow(gui->column_labels[0], cols.name_x, y, cols.name_w, header_h, TRUE);
    MoveWindow(gui->column_labels[1], cols.address_x, y, cols.address_w, header_h, TRUE);
    MoveWindow(gui->column_labels[2], cols.players_x, y, cols.players_w, header_h, TRUE);
    y += header_h + Gui_Px(6);

    MoveWindow(gui->local_name_edit, cols.name_x, y, cols.name_w, row_h, TRUE);
    MoveWindow(gui->local_address_edit, cols.address_x, y, cols.address_w, row_h, TRUE);
    MoveWindow(gui->local_players, cols.players_x, y, cols.players_w, row_h, TRUE);
    MoveWindow(gui->regen_button, cols.actions_x, y, icon_w, row_h, TRUE);
    MoveWindow(gui->copy_details_button, cols.actions_x + icon_w + Gui_Px(6), y, icon_w, row_h, TRUE);
    MoveWindow(gui->local_connect, cols.connect_x, y, cols.connect_w, row_h, TRUE);
    y += row_h + Gui_Px(10);

    MoveWindow(gui->login_message_label, 0, y, width, header_h, TRUE);
    y += header_h + Gui_Px(6);
    MoveWindow(gui->login_message_edit, 0, y, width, message_h, TRUE);
    y += message_h + Gui_Px(6);
    MoveWindow(gui->always_show_check, 0, y, check_w, row_h, TRUE);
    MoveWindow(gui->always_show_text, check_w + Gui_Px(4), y, Gui_Max(0, width - check_w - Gui_Px(4)), row_h, TRUE);
    y += row_h + Gui_Px(10);

    gui->separator_y = y + gui->server_list_scroll;
    y += Gui_Px(11);

    if (gui->remote_count == 0) {
        MoveWindow(gui->empty_label, 0, y, width, row_h, TRUE);
    }
    for (size_t idx = 0; idx < gui->remote_count; ++idx) {
        HWND *row = gui->remote_rows[idx];
        MoveWindow(row[GuiRemoteCol_Name], cols.name_x, y, cols.name_w, row_h, TRUE);
        MoveWindow(row[GuiRemoteCol_Address], cols.address_x, y, cols.address_w, row_h, TRUE);
        MoveWindow(row[GuiRemoteCol_Players], cols.players_x, y, cols.players_w, row_h, TRUE);
        MoveWindow(row[GuiRemoteCol_Remove], cols.actions_x, y, icon_w, row_h, TRUE);
        MoveWindow(row[GuiRemoteCol_Connect], cols.connect_x, y, cols.connect_w, row_h, TRUE);
        y += row_h + row_gap;
    }
    InvalidateRect(gui->server_list, NULL, TRUE);
}

static void Gui_LayoutServers(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->servers == NULL) {
        return;
    }
    int margin = Gui_Px(16);
    int gap = Gui_Px(12);
    int top_button = Gui_Px(36);
    int add_width = Gui_Px(120);
    MoveWindow(gui->servers_back, margin, margin, top_button, top_button, TRUE);
    MoveWindow(gui->servers_add, gui->width - margin - add_width, margin, add_width, top_button, TRUE);
    int list_top = margin + top_button + gap;
    MoveWindow(gui->server_list, margin, list_top, Gui_Max(0, gui->width - 2 * margin), Gui_Max(0, gui->height - list_top - margin), TRUE);
    Gui_LayoutServerList();
}

static void Gui_ScrollServerList(int delta)
{
    GuiWin32 *gui = &g_GuiWin32;
    gui->server_list_scroll += delta;
    Gui_LayoutServerList();
}

static void Gui_SetPlayersText(HWND label, const LauncherServer *server, bool local)
{
    char text[32];
    if (server->online) {
        stbsp_snprintf(text, sizeof(text), "%d", server->players);
    } else {
        stbsp_snprintf(text, sizeof(text), "%s", local ? "Offline" : "\xE2\x80\x94");
    }
    Gui_SetTextUtf8(label, text);
    Gui_SetTextKind(label, server->online ? GuiTextKind_Online : GuiTextKind_Offline);
}

// Recreates the rows of the other servers.
static void Gui_BuildRemoteRows(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    for (size_t idx = 0; idx < gui->remote_count; ++idx) {
        for (int col = 0; col < GuiRemoteCol_Count; ++col) {
            Gui_RemoveTooltip(gui->remote_rows[idx][col]);
            DestroyWindow(gui->remote_rows[idx][col]);
        }
    }
    gui->remote_count = 0;

    static LauncherServer servers[LAUNCHER_SERVERS_MAX + 1];
    gui->servers_revision = Launcher_GetServersRevision();
    size_t count = Launcher_GetServers(servers, ARRAY_SIZE(servers));

    HWND list = gui->server_list;
    for (size_t idx = 1; idx < count; ++idx) {
        const LauncherServer *server = &servers[idx];
        size_t row_idx = gui->remote_count++;
        HWND *row = gui->remote_rows[row_idx];
        gui->remote_ids[row_idx] = server->id;

        row[GuiRemoteCol_Name] = Gui_CreateLabel(list, server->name, GuiTextKind_Label);
        row[GuiRemoteCol_Address] = Gui_CreateLabel(list, server->address, GuiTextKind_Address);
        row[GuiRemoteCol_Players] = Gui_CreateLabel(list, "", GuiTextKind_Offline);
        Gui_SetPlayersText(row[GuiRemoteCol_Players], server, false);
        row[GuiRemoteCol_Remove] = Gui_CreateButton(list, "", GUI_ID_REMOTE_REMOVE + (int)row_idx, GuiButtonKind_Drawer);
        Gui_SetButtonIcon(row[GuiRemoteCol_Remove], GuiIcon_Remove);
        Gui_AddTooltip(row[GuiRemoteCol_Remove], "Remove this server");
        row[GuiRemoteCol_Connect] = Gui_CreateButton(list, "Connect", GUI_ID_REMOTE_CONNECT + (int)row_idx, GuiButtonKind_Drawer);
        Gui_AddTooltip(row[GuiRemoteCol_Connect], "Patch a copy of Gw.exe with this server's keys and launch it");
    }

    ShowWindow(gui->empty_label, gui->remote_count == 0 ? SW_SHOW : SW_HIDE);
    gui->servers_built = true;
    Gui_LayoutServerList();
}

static bool Gui_DataFolderReady(void)
{
    LauncherCheckStatus status;
    Launcher_GetCheckStatus(LauncherCheck_DataFolder, &status);
    return status.state == LauncherCheckState_Passed;
}

// Updates the panel from the launcher. Called from Gui_Refresh and once a
// second while the panel is open.
static void Gui_RefreshServers(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->server_list == NULL) {
        return;
    }
    if (!gui->servers_built) {
        Gui_BuildRemoteRows();
    } else if (gui->servers_revision != Launcher_GetServersRevision()) {
        if (!gui->servers_rebuild_posted) {
            gui->servers_rebuild_posted = true;
            PostMessageA(gui->hwnd, GUI_WM_SERVERS_CHANGED, 0, 0);
        }
        return;
    }

    static LauncherServer servers[LAUNCHER_SERVERS_MAX + 1];
    size_t count = Launcher_GetServers(servers, ARRAY_SIZE(servers));
    if (count == 0) {
        return;
    }

    // Don't overwrite what's being typed.
    HWND focus = GetFocus();
    if (focus != gui->local_name_edit) {
        Gui_SetTextUtf8(gui->local_name_edit, servers[0].name);
    }
    if (focus != gui->local_address_edit) {
        Gui_SetTextUtf8(gui->local_address_edit, servers[0].address);
    }

    char public_address[64];
    char cue[128];
    if (Launcher_GetPublicAddress(public_address, sizeof(public_address))) {
        stbsp_snprintf(cue, sizeof(cue), "%s (detected)", public_address);
    } else {
        stbsp_snprintf(cue, sizeof(cue), "Detecting the public address...");
    }
    WCHAR wide_cue[128];
    MultiByteToWideChar(CP_UTF8, 0, cue, -1, wide_cue, ARRAY_SIZE(wide_cue));
    if (wcscmp(wide_cue, gui->address_cue) != 0) {
        wcscpy(gui->address_cue, wide_cue);
        SendMessageW(gui->local_address_edit, EM_SETCUEBANNER, TRUE, (LPARAM)gui->address_cue);
    }

    Gui_SetPlayersText(gui->local_players, &servers[0], true);

    UINT always = Launcher_GetAlwaysShowLoginMessage() ? BST_CHECKED : BST_UNCHECKED;
    if ((UINT)SendMessageA(gui->always_show_check, BM_GETCHECK, 0, 0) != always) {
        SendMessageA(gui->always_show_check, BM_SETCHECK, always, 0);
    }
    if (focus != gui->login_message_edit) {
        static char message[LAUNCHER_LOGIN_MESSAGE_MAX];
        static char shown[LAUNCHER_LOGIN_MESSAGE_MAX];
        Launcher_GetLoginMessage(message, sizeof(message));
        Gui_GetLoginMessageText(gui->login_message_edit, shown, sizeof(shown));
        if (strcmp(message, shown) != 0) {
            Gui_SetLoginMessageText(gui->login_message_edit, message);
        }
    }

    bool busy = Launcher_IsBusy();
    bool playing = gui->play_step >= 0;
    EnableWindow(gui->local_connect, !playing && (Launcher_IsRunning() || Launcher_CanStart()));

    bool can_connect = !busy && Gui_DataFolderReady();
    for (size_t idx = 0; idx < gui->remote_count && idx + 1 < count; ++idx) {
        Gui_SetPlayersText(gui->remote_rows[idx][GuiRemoteCol_Players], &servers[idx + 1], false);
        EnableWindow(gui->remote_rows[idx][GuiRemoteCol_Connect], can_connect);
    }
}

static void Gui_SaveLocalServer(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    LauncherServer local;
    if (Launcher_GetServers(&local, 1) == 0) {
        return;
    }

    char name[LAUNCHER_SERVER_NAME_MAX], address[LAUNCHER_SERVER_ADDRESS_MAX];
    Gui_GetTextUtf8(gui->local_name_edit, name, sizeof(name));
    Gui_GetTextUtf8(gui->local_address_edit, address, sizeof(address));
    if (strcmp(name, local.name) == 0 && strcmp(address, local.address) == 0) {
        return;
    }
    if (Launcher_SetLocalServer(name, address) != 0) {
        Gui_ReportFailure("Couldn't save the server");
        Gui_SetTextUtf8(gui->local_address_edit, local.address);
        return;
    }
    if (Launcher_GetServers(&local, 1) != 0) {
        Gui_SetTextUtf8(gui->local_name_edit, local.name);
    }
}

static void Gui_SaveLoginMessage(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    static char saved[LAUNCHER_LOGIN_MESSAGE_MAX];
    static char text[LAUNCHER_LOGIN_MESSAGE_MAX];
    Launcher_GetLoginMessage(saved, sizeof(saved));
    Gui_GetLoginMessageText(gui->login_message_edit, text, sizeof(text));
    if (strcmp(text, saved) == 0) {
        return;
    }
    if (Launcher_SetLoginMessage(text) != 0) {
        Gui_ReportFailure("Couldn't save the login message");
        return;
    }
    // Show the text as it was saved (trimmed).
    Launcher_GetLoginMessage(saved, sizeof(saved));
    if (strcmp(text, saved) != 0) {
        Gui_SetLoginMessageText(gui->login_message_edit, saved);
    }
}

// `toggle` is true when the label was clicked rather than the check box.
static void Gui_OnAlwaysShowClicked(bool toggle)
{
    GuiWin32 *gui = &g_GuiWin32;
    bool checked = SendMessageA(gui->always_show_check, BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (toggle) {
        checked = !checked;
        SendMessageA(gui->always_show_check, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    if (Launcher_SetAlwaysShowLoginMessage(checked) != 0) {
        Gui_ReportFailure("Couldn't save the setting");
        SendMessageA(gui->always_show_check, BM_SETCHECK,
            Launcher_GetAlwaysShowLoginMessage() ? BST_CHECKED : BST_UNCHECKED, 0);
    }
}

static void Gui_OnRegenerateKeys(void)
{
    bool confirmed = Gui_Confirm(
        "Regenerate the keys?\n\n"
        "The keys in the database are replaced with new ones. Players who added this server "
        "can't connect to it until they add it again with the new connection details.");
    if (confirmed) {
        Gui_WatchTask(Launcher_StartRegenerateKeys(), "Couldn't regenerate the keys");
    }
}

static void Gui_OnCopyDetails(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    char text[4096];
    if (!Launcher_GetClientKeys(NULL, 0)) {
        Gui_ReportFailure("Couldn't copy the connection details. Wait for the keys check to pass.");
        return;
    }
    if (!Launcher_GetConnectionDetails(text, sizeof(text))) {
        Gui_ReportFailure(
            "Couldn't copy the connection details. The public address of this computer isn't "
            "known yet. Enter the address other players reach this computer on or try again "
            "in a moment.");
        return;
    }
    if (!Gui_CopyText(text)) {
        Gui_ReportFailure("Couldn't copy the connection details to the clipboard");
        return;
    }

    Gui_SetButtonIcon(gui->copy_details_button, GuiIcon_Copied);
    SetTimer(gui->hwnd, GUI_TIMER_COPIED, GUI_COPIED_MS, NULL);
}

static void Gui_OnLocalConnect(void)
{
    // The progress shows on the main view.
    Gui_ShowPanel(GuiPanel_None);
    Gui_StartPlaySteps(LauncherPlayStep_Count);
}

static void Gui_OnRemoteConnect(size_t row)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->remote_count <= row) {
        return;
    }
    Gui_SetBusyCursor(true);
    int ret = Launcher_ConnectServer(gui->remote_ids[row]);
    Gui_SetBusyCursor(false);
    if (ret != 0) {
        Gui_ReportFailure("Couldn't connect to the server");
    }
}

static void Gui_OnRemoveServer(size_t row)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->remote_count <= row) {
        return;
    }
    bool confirmed = Gui_Confirm("Remove the server?\n\nIt can be added again with its connection details.");
    if (confirmed && Launcher_RemoveServer(gui->remote_ids[row]) != 0) {
        Gui_ReportFailure("Couldn't remove the server");
    }
    Gui_Refresh();
}

static LRESULT CALLBACK Gui_ServerListProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    GuiWin32 *gui = &g_GuiWin32;

    switch (msg) {
    case WM_COMMAND: {
        int id = LOWORD(wparam);
        if (id == GUI_ID_LOCAL_NAME || id == GUI_ID_LOCAL_ADDRESS) {
            if (HIWORD(wparam) == EN_KILLFOCUS) {
                Gui_SaveLocalServer();
            }
            return 0;
        }
        if (id == GUI_ID_LOGIN_MESSAGE) {
            if (HIWORD(wparam) == EN_KILLFOCUS) {
                Gui_SaveLoginMessage();
            }
            return 0;
        }
        if (id == GUI_ID_ALWAYS_SHOW || id == GUI_ID_ALWAYS_SHOW_TEXT) {
            if (HIWORD(wparam) == BN_CLICKED) {
                // STN_CLICKED has the same value as BN_CLICKED.
                Gui_OnAlwaysShowClicked(id == GUI_ID_ALWAYS_SHOW_TEXT);
            }
            return 0;
        }
        // The buttons are handled by the main window.
        return SendMessageA(gui->hwnd, msg, wparam, lparam);
    }
    case WM_DRAWITEM:
        Gui_DrawButton((const DRAWITEMSTRUCT *)lparam);
        return TRUE;
    case WM_CTLCOLORSTATIC:
        return Gui_PanelStaticColor((HDC)wparam, (HWND)lparam);
    case WM_SIZE:
        Gui_LayoutServerList();
        return 0;
    case WM_VSCROLL: {
        SCROLLINFO info = {0};
        info.cbSize = sizeof(info);
        info.fMask = SIF_ALL;
        GetScrollInfo(hwnd, SB_VERT, &info);
        int line = Gui_ServerRowHeight();
        switch (LOWORD(wparam)) {
        case SB_LINEUP:        gui->server_list_scroll -= line; break;
        case SB_LINEDOWN:      gui->server_list_scroll += line; break;
        case SB_PAGEUP:        gui->server_list_scroll -= (int)info.nPage; break;
        case SB_PAGEDOWN:      gui->server_list_scroll += (int)info.nPage; break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION: gui->server_list_scroll = info.nTrackPos; break;
        case SB_TOP:           gui->server_list_scroll = 0; break;
        case SB_BOTTOM:        gui->server_list_scroll = info.nMax; break;
        default: break;
        }
        Gui_LayoutServerList();
        return 0;
    }
    case WM_MOUSEWHEEL:
        Gui_ScrollServerList(-GET_WHEEL_DELTA_WPARAM(wparam) * Gui_ServerRowHeight() / WHEEL_DELTA);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        RECT rule = {0, gui->separator_y - gui->server_list_scroll, client.right, gui->separator_y - gui->server_list_scroll + Gui_Max(1, Gui_Px(1))};
        Gui_FillSolid(hdc, &rule, RGB(0x4A, 0x4A, 0x4A));
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

static LRESULT CALLBACK Gui_ServersProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    GuiWin32 *gui = &g_GuiWin32;

    switch (msg) {
    case WM_COMMAND:
        return SendMessageA(gui->hwnd, msg, wparam, lparam);
    case WM_DRAWITEM:
        Gui_DrawButton((const DRAWITEMSTRUCT *)lparam);
        return TRUE;
    case WM_CTLCOLORSTATIC:
        return Gui_PanelStaticColor((HDC)wparam, (HWND)lparam);
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        int margin = Gui_Px(16);
        int top_button = Gui_Px(36);
        RECT title = {margin + top_button + Gui_Px(12), margin, gui->width - margin, margin + top_button};
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(0xF2, 0xF2, 0xF2));
        HGDIOBJ old = SelectObject(hdc, gui->big_font);
        DrawTextA(hdc, "Servers", -1, &title, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX);
        SelectObject(hdc, old);
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

static HWND Gui_CreateServerEdit(HWND parent, int id, const WCHAR *cue)
{
    HWND edit = CreateWindowExA(
        WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 0, 0, parent, (HMENU)(INT_PTR)id, GetModuleHandleA(NULL), NULL);
    SendMessageA(edit, WM_SETFONT, (WPARAM)g_GuiWin32.font, FALSE);
    if (cue != NULL) {
        SendMessageW(edit, EM_SETCUEBANNER, TRUE, (LPARAM)cue);
    }
    SetWindowSubclass(edit, Gui_EnterEditProc, 1, 0);
    return edit;
}

static void Gui_CreateServers(HWND parent)
{
    GuiWin32 *gui = &g_GuiWin32;
    HINSTANCE instance = GetModuleHandleA(NULL);

    WNDCLASSEXA wc = {0};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = Gui_ServersProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = gui->drawer_brush;
    wc.lpszClassName = "OpenTyriaServers";
    RegisterClassExA(&wc);

    wc.lpfnWndProc = Gui_ServerListProc;
    wc.lpszClassName = "OpenTyriaServerList";
    RegisterClassExA(&wc);

    gui->servers = CreateWindowExA(
        WS_EX_CONTROLPARENT, "OpenTyriaServers", "", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
        0, 0, 100, 100, parent, NULL, instance, NULL);
    HWND s = gui->servers;

    gui->servers_back = Gui_CreateButton(s, "", GUI_ID_SERVERS_BACK, GuiButtonKind_Drawer);
    Gui_SetButtonIcon(gui->servers_back, GuiIcon_Back);
    gui->servers_add = Gui_CreateButton(s, "Add server", GUI_ID_ADD_SERVER, GuiButtonKind_Drawer);

    gui->server_list = CreateWindowExA(
        WS_EX_CONTROLPARENT, "OpenTyriaServerList", "", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN,
        0, 0, 100, 100, s, NULL, instance, NULL);
    HWND list = gui->server_list;

    const char *columns[] = { "Name", "Address", "Players" };
    for (size_t idx = 0; idx < ARRAY_SIZE(columns); ++idx) {
        gui->column_labels[idx] = Gui_CreateLabel(list, columns[idx], GuiTextKind_Column);
    }

    gui->local_name_edit = Gui_CreateServerEdit(list, GUI_ID_LOCAL_NAME, L"" LAUNCHER_DEFAULT_SERVER_NAME);
    SendMessageA(gui->local_name_edit, EM_SETLIMITTEXT, LAUNCHER_SERVER_NAME_MAX / 4, 0);
    gui->local_address_edit = Gui_CreateServerEdit(list, GUI_ID_LOCAL_ADDRESS, NULL);
    SendMessageA(gui->local_address_edit, EM_SETLIMITTEXT, LAUNCHER_SERVER_ADDRESS_MAX - 1, 0);
    gui->local_players = Gui_CreateLabel(list, "", GuiTextKind_Offline);
    gui->regen_button = Gui_CreateButton(list, "", GUI_ID_REGEN_KEYS, GuiButtonKind_Drawer);
    Gui_SetButtonIcon(gui->regen_button, GuiIcon_Refresh);
    gui->copy_details_button = Gui_CreateButton(list, "", GUI_ID_COPY_KEYS, GuiButtonKind_Drawer);
    Gui_SetButtonIcon(gui->copy_details_button, GuiIcon_Copy);
    gui->local_connect = Gui_CreateButton(list, "Connect", GUI_ID_LOCAL_CONNECT, GuiButtonKind_Play);

    gui->login_message_label = Gui_CreateLabel(list, "Login message", GuiTextKind_Column);
    // A Unicode window so EM_SETLIMITTEXT counts UTF-16 units. Each takes at
    // most 3 bytes in UTF-8.
    gui->login_message_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
        0, 0, 0, 0, list, (HMENU)(INT_PTR)GUI_ID_LOGIN_MESSAGE, instance, NULL);
    SendMessageW(gui->login_message_edit, WM_SETFONT, (WPARAM)gui->font, FALSE);
    SendMessageW(gui->login_message_edit, EM_SETLIMITTEXT, (LAUNCHER_LOGIN_MESSAGE_MAX - 1) / 3, 0);
    gui->always_show_check = CreateWindowExA(
        0, "BUTTON", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
        0, 0, 0, 0, list, (HMENU)(INT_PTR)GUI_ID_ALWAYS_SHOW, instance, NULL);
    gui->always_show_text = CreateWindowExA(
        0, "STATIC", "", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE | SS_NOTIFY,
        0, 0, 0, 0, list, (HMENU)(INT_PTR)GUI_ID_ALWAYS_SHOW_TEXT, instance, NULL);
    SendMessageA(gui->always_show_text, WM_SETFONT, (WPARAM)gui->font, FALSE);
    SetWindowLongPtrA(gui->always_show_text, GWLP_USERDATA, (LONG_PTR)GuiTextKind_Label);
    SetWindowTextA(gui->always_show_text, "Always show login message");

    gui->empty_label = Gui_CreateLabel(list,
        "No other servers yet.",
        GuiTextKind_Column);

    Gui_AddTooltip(gui->servers_back, "Back");
    Gui_AddTooltip(gui->servers_add, "Paste the connection details of another player's server");
    Gui_AddTooltip(gui->local_name_edit, "The name other players see for your server");
    Gui_AddTooltip(gui->local_address_edit,
        "The host name or IP address other players connect to. Leave it empty to use the "
        "detected public address. Forward TCP ports 6112 and 6601 to this computer. A change "
        "applies the next time the server starts.");
    Gui_AddTooltip(gui->regen_button, "Regenerate keys. Players who added this server must add it again.");
    Gui_AddTooltip(gui->copy_details_button,
        "Copy connection details: the name, address, and keys other players paste in Add "
        "server. The private key is never copied.");
    Gui_AddTooltip(gui->local_connect, "Start this server if needed and launch Guild Wars");
    Gui_AddTooltip(gui->login_message_edit,
        "Shown after login in place of the user agreement. Leave it empty to show the user "
        "agreement. Guild Wars asks for it when it starts so restart it to see a change.");
    static const char always_tip[] =
        "Show the login message on every login. Otherwise it only shows until the account "
        "accepts it. Applies from the next login.";
    Gui_AddTooltip(gui->always_show_check, always_tip);
    Gui_AddTooltip(gui->always_show_text, always_tip);
}

// --- Add server dialog -------------------------------------------------------

static void Gui_CloseAddServer(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    // Enable the owner first so the focus goes back to it and not to another
    // program.
    EnableWindow(gui->hwnd, TRUE);
    SetActiveWindow(gui->hwnd);
    if (gui->add_dialog != NULL) {
        DestroyWindow(gui->add_dialog);
    }
}

static void Gui_ConfirmAddServer(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    int length = GetWindowTextLengthW(gui->add_edit);
    WCHAR *wide = malloc(((size_t)length + 1) * sizeof(WCHAR));
    char *text = malloc((size_t)length * 4 + 1);
    int ret = ERR_OUT_OF_MEMORY;
    if (wide != NULL && text != NULL) {
        GetWindowTextW(gui->add_edit, wide, length + 1);
        if (WideCharToMultiByte(CP_UTF8, 0, wide, -1, text, length * 4 + 1, NULL, NULL) <= 0) {
            text[0] = 0;
        }
        ret = Launcher_AddServer(text);
    }
    free(wide);
    free(text);

    // The dialog closes either way so the logs saying why can be read.
    Gui_CloseAddServer();
    if (ret != 0) {
        Gui_ReportFailure("Couldn't add the server");
    }
    Gui_Refresh();
}

static LRESULT CALLBACK Gui_AddServerProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    GuiWin32 *gui = &g_GuiWin32;

    switch (msg) {
    case WM_SIZE: {
        int width = LOWORD(lparam);
        int height = HIWORD(lparam);
        int pad = Gui_Px(12);
        int button_w = Gui_Px(96);
        int button_h = Gui_Px(30);
        int hint_h = Gui_Px(36);
        HWND hint = GetDlgItem(hwnd, 1);
        MoveWindow(hint, pad, pad, width - 2 * pad, hint_h, TRUE);
        int edit_top = pad + hint_h + Gui_Px(4);
        int buttons_top = height - pad - button_h;
        MoveWindow(gui->add_edit, pad, edit_top, width - 2 * pad, Gui_Max(0, buttons_top - Gui_Px(10) - edit_top), TRUE);
        MoveWindow(GetDlgItem(hwnd, IDCANCEL), width - pad - button_w, buttons_top, button_w, button_h, TRUE);
        MoveWindow(GetDlgItem(hwnd, GUI_ID_ADD_CONFIRM), width - pad - 2 * button_w - Gui_Px(8), buttons_top, button_w, button_h, TRUE);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case GUI_ID_ADD_CONFIRM:
        case IDOK:
            Gui_ConfirmAddServer();
            return 0;
        case IDCANCEL:
            Gui_CloseAddServer();
            return 0;
        }
        break;
    case WM_DRAWITEM:
        Gui_DrawButton((const DRAWITEMSTRUCT *)lparam);
        return TRUE;
    case WM_CTLCOLORSTATIC:
        return Gui_PanelStaticColor((HDC)wparam, (HWND)lparam);
    case WM_CLOSE:
        Gui_CloseAddServer();
        return 0;
    case WM_DESTROY:
        gui->add_dialog = NULL;
        gui->add_edit = NULL;
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

// Opens the dialog the connection details are pasted in. It's modal: the main
// window is disabled until it closes.
static void Gui_OnAddServer(void)
{
    GuiWin32 *gui = &g_GuiWin32;
    if (gui->add_dialog != NULL) {
        SetActiveWindow(gui->add_dialog);
        return;
    }

    HINSTANCE instance = GetModuleHandleA(NULL);
    static bool registered;
    if (!registered) {
        WNDCLASSEXA wc = {0};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = Gui_AddServerProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = gui->drawer_brush;
        wc.lpszClassName = "OpenTyriaAddServer";
        registered = RegisterClassExA(&wc) != 0;
    }

    RECT owner;
    GetWindowRect(gui->hwnd, &owner);
    int width = Gui_Px(540);
    int height = Gui_Px(360);
    int x = owner.left + ((owner.right - owner.left) - width) / 2;
    int y = owner.top + ((owner.bottom - owner.top) - height) / 2;

    HWND dialog = CreateWindowExA(
        WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, "OpenTyriaAddServer", "Add server",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN,
        x, y, width, height, gui->hwnd, NULL, instance, NULL);
    if (dialog == NULL) {
        Gui_ReportFailure("Couldn't open the Add server window");
        return;
    }
    gui->add_dialog = dialog;

    HWND hint = CreateWindowExA(
        0, "STATIC", "Paste the connection details the server's owner copied from their Servers panel.",
        WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, 0, 0, 0, 0, dialog, (HMENU)(INT_PTR)1, instance, NULL);
    SendMessageA(hint, WM_SETFONT, (WPARAM)gui->font, FALSE);
    SetWindowLongPtrA(hint, GWLP_USERDATA, (LONG_PTR)GuiTextKind_Label);

    gui->add_edit = CreateWindowExA(
        WS_EX_CLIENTEDGE, "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
        0, 0, 0, 0, dialog, NULL, instance, NULL);
    SendMessageA(gui->add_edit, WM_SETFONT, (WPARAM)gui->mono_font, FALSE);
    SendMessageA(gui->add_edit, EM_SETLIMITTEXT, 16 * 1024, 0);
    Gui_CreateButton(dialog, "Add", GUI_ID_ADD_CONFIRM, GuiButtonKind_Drawer);
    Gui_CreateButton(dialog, "Cancel", IDCANCEL, GuiButtonKind_Drawer);

    RECT client;
    GetClientRect(dialog, &client);
    SendMessageA(dialog, WM_SIZE, SIZE_RESTORED, MAKELPARAM(client.right, client.bottom));

    EnableWindow(gui->hwnd, FALSE);
    ShowWindow(dialog, SW_SHOW);
    SetFocus(gui->add_edit);
}

// --- Main window -------------------------------------------------------------

static void Gui_CreateControls(HWND hwnd)
{
    GuiWin32 *gui = &g_GuiWin32;

    // A rich edit so error and warning lines can have their own color.
    LoadLibraryA("Msftedit.dll");
    gui->log_edit = CreateWindowExA(
        0, "RICHEDIT50W", "",
        WS_CHILD | WS_VSCROLL | WS_CLIPSIBLINGS | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
        0, 0, 0, 0, hwnd, NULL, GetModuleHandleA(NULL), NULL);
    SendMessageA(gui->log_edit, WM_SETFONT, (WPARAM)gui->mono_font, TRUE);
    SendMessageA(gui->log_edit, EM_SETBKGNDCOLOR, 0, GUI_LOG_COLOR);
    // Zero would mean the default of 64K characters. Gui_AppendLog keeps the
    // log under this.
    SendMessageA(gui->log_edit, EM_EXLIMITTEXT, 0, 1024 * 1024);
    gui->export_button = Gui_CreateButton(hwnd, "Export", GUI_ID_EXPORT, GuiButtonKind_Overlay);
    ShowWindow(gui->export_button, SW_HIDE);

    // Hidden until every check passed.
    gui->server_button = Gui_CreateButton(hwnd, "Start server", GUI_ID_SERVER, GuiButtonKind_Server);
    SetWindowSubclass(gui->server_button, Gui_ServerButtonProc, 1, 0);
    ShowWindow(gui->server_button, SW_HIDE);
    gui->play_button = Gui_CreateButton(hwnd, "Start server and play", GUI_ID_PLAY, GuiButtonKind_Play);
    ShowWindow(gui->play_button, SW_HIDE);
    gui->logs_button = Gui_CreateButton(hwnd, "Logs", GUI_ID_LOGS, GuiButtonKind_Overlay);

    Gui_CreateDrawer(hwnd);
    // Settings and Servers stay above the drawer so they can close it again.
    gui->gear_button = Gui_CreateButton(hwnd, "Settings", GUI_ID_GEAR, GuiButtonKind_Overlay);
    Gui_SetButtonIcon(gui->gear_button, GuiIcon_Gear);
    gui->servers_button = Gui_CreateButton(hwnd, "Servers", GUI_ID_SERVERS, GuiButtonKind_Overlay);
    Gui_SetButtonIcon(gui->servers_button, GuiIcon_Network);
    SetWindowPos(gui->drawer, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(gui->gear_button, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(gui->servers_button, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    // Above everything while open.
    Gui_CreateServers(hwnd);
    SetWindowPos(gui->servers, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static LRESULT CALLBACK Gui_WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    GuiWin32 *gui = &g_GuiWin32;

    switch (msg) {
    case WM_CREATE:
        gui->hwnd = hwnd;
        Gui_CreateControls(hwnd);
        return 0;
    case WM_SIZE:
        if (wparam != SIZE_MINIMIZED) {
            gui->width = LOWORD(lparam);
            gui->height = HIWORD(lparam);
            Gui_ScaleBackground();
            SetWindowPos(gui->drawer, NULL, gui->drawer_x, 0, Gui_DrawerWidth(), gui->height, SWP_NOZORDER | SWP_NOACTIVATE);
            SetWindowPos(gui->servers, NULL, 0, 0, gui->width, gui->height, SWP_NOZORDER | SWP_NOACTIVATE);
            Gui_LayoutServers();
            Gui_Redraw();
        }
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *info = (MINMAXINFO *)lparam;
        info->ptMinTrackSize.x = Gui_Px(640);
        info->ptMinTrackSize.y = Gui_Px(520);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        Gui_Paint(hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SETCURSOR:
        if (gui->busy_cursor) {
            SetCursor(LoadCursor(NULL, IDC_WAIT));
            return TRUE;
        }
        break;
    case WM_COMMAND:
        if (HIWORD(wparam) == BN_CLICKED) {
            switch (LOWORD(wparam)) {
            case GUI_ID_PLAY:       Gui_OnPlay(); return 0;
            case GUI_ID_SERVER:     Gui_OnServer(); return 0;
            case GUI_ID_GEAR:          Gui_TogglePanel(GuiPanel_Settings); return 0;
            case GUI_ID_SERVERS:       Gui_TogglePanel(GuiPanel_Servers); return 0;
            case GUI_ID_LOGS:          Gui_TogglePanel(GuiPanel_Logs); return 0;
            case GUI_ID_SERVERS_BACK:  Gui_ShowPanel(GuiPanel_None); return 0;
            case GUI_ID_EXPORT:        Gui_ExportLogs(); return 0;
            case GUI_ID_BROWSE:        Gui_OnBrowse(); return 0;
            case GUI_ID_REGEN_KEYS:    Gui_OnRegenerateKeys(); return 0;
            case GUI_ID_COPY_KEYS:     Gui_OnCopyDetails(); return 0;
            case GUI_ID_RESET_DB:      Gui_OnResetDatabase(); return 0;
            case GUI_ID_BACKUP:        Gui_OnBackup(); return 0;
            case GUI_ID_CLEAR_LOGS:    Gui_OnClearLogs(); return 0;
            case GUI_ID_OPEN_TRACES:   Gui_OnOpenTraces(); return 0;
            case GUI_ID_RESTORE:       Gui_OnRestore(); return 0;
            case GUI_ID_ADD_SERVER:    Gui_OnAddServer(); return 0;
            case GUI_ID_LOCAL_CONNECT: Gui_OnLocalConnect(); return 0;
            }
            int id = LOWORD(wparam);
            if (GUI_ID_REMOTE_CONNECT <= id && id < GUI_ID_REMOTE_CONNECT + LAUNCHER_SERVERS_MAX) {
                Gui_OnRemoteConnect((size_t)(id - GUI_ID_REMOTE_CONNECT));
                return 0;
            }
            if (GUI_ID_REMOTE_REMOVE <= id && id < GUI_ID_REMOTE_REMOVE + LAUNCHER_SERVERS_MAX) {
                Gui_OnRemoveServer((size_t)(id - GUI_ID_REMOTE_REMOVE));
                return 0;
            }
        }
        break;
    case WM_DRAWITEM:
        Gui_DrawButton((const DRAWITEMSTRUCT *)lparam);
        return TRUE;
    case WM_TIMER:
        switch (wparam) {
        case GUI_TIMER_TASK:
            Gui_OnTaskTimer();
            return 0;
        case GUI_TIMER_PLAY:
            Gui_OnPlayTimer();
            return 0;
        case GUI_TIMER_HIDE_CHECKS:
            KillTimer(hwnd, GUI_TIMER_HIDE_CHECKS);
            gui->hide_pending = false;
            gui->checks_visible = false;
            Gui_Redraw();
            return 0;
        case GUI_TIMER_DRAWER:
            Gui_OnDrawerTimer();
            return 0;
        case GUI_TIMER_COPIED:
            KillTimer(hwnd, GUI_TIMER_COPIED);
            Gui_SetButtonIcon(gui->copy_details_button, GuiIcon_Copy);
            return 0;
        case GUI_TIMER_SERVERS:
            Gui_RefreshServers();
            return 0;
        }
        break;
    case GUI_WM_LOG: {
        char *line = (char *)lparam;
        Gui_AppendLog((unsigned)wparam, line);
        free(line);
        return 0;
    }
    case GUI_WM_SERVERS_CHANGED:
        gui->servers_rebuild_posted = false;
        Gui_BuildRemoteRows();
        Gui_RefreshServers();
        return 0;
    case WM_DESTROY:
        Launcher_SetLogSink(NULL, NULL);
        gui->hwnd = NULL;
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

// MinGW can't embed the manifest that enables themed controls so borrow the
// one shell32.dll carries (resource 124) at runtime. MSVC gets it through the
// linker pragma above; doing it again there is harmless.
static void Gui_EnableVisualStyles(void)
{
    char system_dir[MAX_PATH];
    if (GetSystemDirectoryA(system_dir, sizeof(system_dir)) == 0) {
        return;
    }

    ACTCTXA ctx = {0};
    ctx.cbSize = sizeof(ctx);
    ctx.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_SET_PROCESS_DEFAULT | ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID;
    ctx.lpSource = "shell32.dll";
    ctx.lpAssemblyDirectory = system_dir;
    ctx.lpResourceName = MAKEINTRESOURCEA(124);

    HANDLE handle = CreateActCtxA(&ctx);
    if (handle != INVALID_HANDLE_VALUE) {
        ULONG_PTR cookie;
        ActivateActCtx(handle, &cookie);
    }
}

static HFONT Gui_CreateFont(const char *face, int points, int weight)
{
    return CreateFontA(
        -Gui_Px(points * 96 / 72), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

static void Gui_CreateFonts(void)
{
    GuiWin32 *gui = &g_GuiWin32;

    HDC hdc = GetDC(NULL);
    gui->scale = (float)GetDeviceCaps(hdc, LOGPIXELSY) / 96.0f;
    ReleaseDC(NULL, hdc);

    gui->font = Gui_CreateFont("Segoe UI", 10, FW_NORMAL);
    gui->bold_font = Gui_CreateFont("Segoe UI", 10, FW_BOLD);
    gui->small_font = Gui_CreateFont("Segoe UI", 9, FW_NORMAL);
    gui->big_font = Gui_CreateFont("Segoe UI", 14, FW_BOLD);
    gui->symbol_font = Gui_CreateFont("Segoe UI Symbol", 11, FW_NORMAL);
    gui->gear_font = Gui_CreateFont("Segoe UI Symbol", 15, FW_NORMAL);
    gui->mono_font = CreateFontA(
        -Gui_Px(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");

    gui->drawer_brush = CreateSolidBrush(GUI_DRAWER_COLOR);
}

int Gui_Run(int argc, char **argv)
{
    UNREFERENCED_PARAMETER(argc);
    UNREFERENCED_PARAMETER(argv);

    // OpenTyria.exe is a console program so the subcommands can print. When
    // the console only exists because the GUI was double-clicked, drop it.
    DWORD console_processes[2];
    if (GetConsoleProcessList(console_processes, ARRAY_SIZE(console_processes)) == 1) {
        FreeConsole();
    }

    GuiWin32 *gui = &g_GuiWin32;
    gui->play_step = -1;
    gui->checks_visible = true;

    SetProcessDPIAware();
    Gui_EnableVisualStyles();
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    Gui_CreateFonts();
    Gui_LoadTitleFont();
    Gui_LoadBackground(&gui->image);

    HINSTANCE instance = GetModuleHandleA(NULL);

    WNDCLASSEXA wc = {0};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = Gui_WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hbrBackground = NULL;
    wc.lpszClassName = "OpenTyriaLauncher";
    if (!RegisterClassExA(&wc)) {
        MessageBoxA(NULL, "Couldn't register the window class", "OpenTyria", MB_OK | MB_ICONERROR);
        return 1;
    }

    HWND hwnd = CreateWindowExA(
        0, wc.lpszClassName, "OpenTyria", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, Gui_Px(900), Gui_Px(600),
        NULL, NULL, instance, NULL);
    if (hwnd == NULL) {
        MessageBoxA(NULL, "Couldn't create the window", "OpenTyria", MB_OK | MB_ICONERROR);
        return 1;
    }

    Launcher_SetLogSink(Gui_LogSink, NULL);
    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    // Run the checks once the window is up so their progress shows.
    Gui_WatchTask(Launcher_StartChecks(), "Couldn't run the startup checks");

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        if (gui->add_dialog != NULL && IsDialogMessageA(gui->add_dialog, &msg)) {
            continue;
        }
        if (!IsDialogMessageA(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }

    Gui_DibFree(&gui->composed);
    Gui_DibFree(&gui->background);
    Gui_DibFree(&gui->image);
    if (gui->title_font != NULL) {
        RemoveFontMemResourceEx(gui->title_font);
    }
    CoUninitialize();
    return 0;
}
