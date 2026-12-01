#pragma once

// Win32 window of the mapper. Part of the mapper's unity build on Windows. It
// shows the same as the GTK window (gui_gtk.c). See Mapper.h.

#include <commctrl.h>
#include <shellapi.h>
#include <windowsx.h>

#define MAPPERWIN_TIMER          1
#define MAPPERWIN_REFRESH_MS     500
#define MAPPERWIN_ID_AUTO        200
#define MAPPERWIN_ID_DETACH      201
#define MAPPERWIN_ID_FOLLOW      202
#define MAPPERWIN_ID_SAVE        203
#define MAPPERWIN_ID_OPEN        204
#define MAPPERWIN_ID_MAPS        205
#define MAPPERWIN_ID_NEEDS       206
#define MAPPERWIN_ID_SEARCH      207
#define MAPPERWIN_ID_RECORDED    208
#define MAPPERWIN_ID_ACTIONS     209
#define MAPPERWIN_ID_MAP         210
#define MAPPERWIN_ID_TABS        211
#define MAPPERWIN_ID_SKILLS      212
#define MAPPERWIN_ID_SKILLS_FIND 213
#define MAPPERWIN_ID_SKILLS_MISS 214
#define MAPPERWIN_ID_SKILLS_ALL  215
#define MAPPERWIN_MAP_CLASS      "OpenTyriaMapperMap"
// How far from a dot a click on the map picks it, in pixels at 96 dpi.
#define MAPPERWIN_PICK_RADIUS    10

typedef struct MapperWin {
    HWND            hwnd;
    HWND            tracer;
    HWND            auto_attach;
    HWND            detach;
    HWND            map;
    HWND            follow;
    HWND            save;
    HWND            open;
    HWND            activity;
    HWND            stats;
    HWND            saved;
    HWND            error;
    HWND            search;
    HWND            only_recorded;
    // A virtual list (LVS_OWNERDATA): row i shows snapshot->maps[rows[i]].
    HWND            maps;
    uint32_t        n_rows;
    uint32_t        rows[MAPPER_MAX_MAPS];
    // The column the maps are sorted by and whether it's descending.
    int             sort_column;
    bool            sort_descending;
    // The tabs over the maps and the skills (see MapperSkills.c). The skills
    // are a virtual list too: row i shows skills_snapshot->skills[skill_rows[i]].
    HWND            tabs;
    HWND            skills_summary;
    HWND            skills_search;
    HWND            skills_missing;
    HWND            skills_all;
    HWND            skills;
    MapperSkillSnapshot *skills_snapshot;
    uint32_t        n_skill_rows;
    uint32_t        skill_rows[MAPPER_MAX_SKILLS];
    int             skill_sort_column;
    bool            skill_sort_descending;
    HWND            actions_title;
    HWND            actions;
    // Which rows of `actions` got something the map still needed.
    bool            action_needed[MAPPER_MAX_ACTIONS];
    uint64_t        actions_hash;
    HWND            needs_title;
    HWND            needs;
    HWND            hint;
    HFONT           font;
    HFONT           bold;
    HFONT           big;
    int             dpi;
    MapperSnapshot *snapshot;
    uint64_t        version;
    uint32_t        selected;
    uint64_t        needs_hash;
    bool            needs_updating;
    // The needs as the list shows them (row i is shown_needs[i]).
    uint32_t        n_shown_needs;
    MapperNeed      shown_needs[MAPPER_MAX_NEEDS];
    // The need picked in the list or on the map. It's found again by its text
    // and position since the list is filled again while the player walks.
    bool            has_picked;
    MapperNeed      picked;
    // The map: the view, whether the user moved it (otherwise it follows the
    // needs and the player) and the map it was set for.
    HWND            map_view;
    MapperView      view;
    bool            view_moved;
    uint32_t        view_map;
    bool            shape_pending;
    bool            dragging;
    bool            dragged;
    POINT           drag_from;
    bool            updating;
} MapperWin;

static MapperWin g_MapperWin;

static int MapperWin_Px(int value)
{
    return MulDiv(value, g_MapperWin.dpi, 96);
}

static uint64_t MapperWin_Hash(uint64_t hash, const void *data, size_t len)
{
    const unsigned char *bytes = data;
    for (size_t idx = 0; idx < len; ++idx) {
        hash = (hash ^ bytes[idx]) * 1099511628211ull;
    }
    return hash;
}

static void MapperWin_FormatAge(int64_t seconds, char *result, size_t size)
{
    if (seconds < 0) {
        stbsp_snprintf(result, (int)size, "never");
    } else if (seconds < 60) {
        stbsp_snprintf(result, (int)size, "%llds ago", (long long)seconds);
    } else if (seconds < 3600) {
        stbsp_snprintf(result, (int)size, "%lldm %llds ago", (long long)(seconds / 60), (long long)(seconds % 60));
    } else {
        stbsp_snprintf(result, (int)size, "%lldh %lldm ago", (long long)(seconds / 3600), (long long)(seconds / 60 % 60));
    }
}

static HWND MapperWin_Control(const char *cls, const char *text, DWORD style, int id)
{
    HWND hwnd = CreateWindowExA(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10,
        g_MapperWin.hwnd, (HMENU)(INT_PTR)id, GetModuleHandleA(NULL), NULL);
    SendMessageA(hwnd, WM_SETFONT, (WPARAM)g_MapperWin.font, TRUE);
    return hwnd;
}

static HWND MapperWin_Label(const char *text)
{
    return MapperWin_Control("STATIC", text, SS_LEFT | SS_NOPREFIX, 0);
}

static HWND MapperWin_List(int id, const char *const *columns, const int *widths, int count, DWORD style)
{
    HWND list = CreateWindowExA(WS_EX_CLIENTEDGE, WC_LISTVIEWA, "",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | style, 0, 0, 10, 10,
        g_MapperWin.hwnd, (HMENU)(INT_PTR)id, GetModuleHandleA(NULL), NULL);
    SendMessageA(list, WM_SETFONT, (WPARAM)g_MapperWin.font, TRUE);
    ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_DOUBLEBUFFER);
    for (int idx = 0; idx < count; ++idx) {
        LVCOLUMNA col = {0};
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = (char *)columns[idx];
        col.cx = MapperWin_Px(widths[idx]);
        SendMessageA(list, LVM_INSERTCOLUMNA, idx, (LPARAM)&col);
    }
    return list;
}

static void MapperWin_SetItem(HWND list, int row, int col, const char *text)
{
    LVITEMA item = {0};
    item.iSubItem = col;
    item.pszText = (char *)text;
    if (col == 0) {
        item.mask = LVIF_TEXT;
        item.iItem = row;
        SendMessageA(list, LVM_INSERTITEMA, 0, (LPARAM)&item);
    } else {
        SendMessageA(list, LVM_SETITEMTEXTA, row, (LPARAM)&item);
    }
}

static void MapperWin_Layout(void)
{
    MapperWin *win = &g_MapperWin;
    RECT rc;
    GetClientRect(win->hwnd, &rc);
    int pad = MapperWin_Px(12), gap = MapperWin_Px(6), row = MapperWin_Px(24);
    int width = rc.right - 2 * pad;
    int y = pad;

    int check_w = MapperWin_Px(220), button_w = MapperWin_Px(90);
    MoveWindow(win->tracer, pad, y, width - check_w - button_w - 2 * gap, row * 2, TRUE);
    MoveWindow(win->auto_attach, rc.right - pad - button_w - gap - check_w, y, check_w, row, TRUE);
    MoveWindow(win->detach, rc.right - pad - button_w, y, button_w, row, TRUE);
    y += row * 2 + gap;

    int follow_w = MapperWin_Px(150), save_w = MapperWin_Px(90), open_w = MapperWin_Px(100);
    int map_w = width - follow_w - save_w - open_w - 3 * gap;
    MoveWindow(win->map, pad, y, map_w, MapperWin_Px(28), TRUE);
    int x = pad + map_w + gap;
    MoveWindow(win->follow, x, y, follow_w, row, TRUE);
    x += follow_w + gap;
    MoveWindow(win->save, x, y, save_w, row, TRUE);
    x += save_w + gap;
    MoveWindow(win->open, x, y, open_w, row, TRUE);
    y += MapperWin_Px(30);

    MoveWindow(win->activity, pad, y, width, MapperWin_Px(18), TRUE);
    y += MapperWin_Px(20);
    MoveWindow(win->stats, pad, y, width, MapperWin_Px(72), TRUE);
    y += MapperWin_Px(74);
    MoveWindow(win->saved, pad, y, width, MapperWin_Px(36), TRUE);
    y += MapperWin_Px(38);
    MoveWindow(win->error, pad, y, width, MapperWin_Px(18), TRUE);
    y += MapperWin_Px(22);

    int hint_h = MapperWin_Px(34);
    int lists_h = rc.bottom - pad - hint_h - gap - y - MapperWin_Px(20);
    int left_w = MapperWin_Px(430);
    int right_x = pad + left_w + gap, right_w = width - left_w - gap;
    // The tabs above the maps or the skills.
    int tabs_h = MapperWin_Px(26);
    MoveWindow(win->tabs, pad, y - MapperWin_Px(4), left_w, tabs_h, TRUE);
    MoveWindow(win->actions_title, right_x, y, right_w, MapperWin_Px(18), TRUE);
    y += MapperWin_Px(20);
    int left_y = y - MapperWin_Px(20) + tabs_h + gap - MapperWin_Px(4);
    int left_h = y + lists_h - left_y;
    int recorded_w = MapperWin_Px(120);
    MoveWindow(win->search, pad, left_y, left_w - recorded_w - gap, row, TRUE);
    MoveWindow(win->only_recorded, pad + left_w - recorded_w, left_y, recorded_w, row, TRUE);
    MoveWindow(win->maps, pad, left_y + row + gap, left_w, left_h - row - gap, TRUE);
    int summary_h = MapperWin_Px(64);
    MoveWindow(win->skills_summary, pad, left_y, left_w, summary_h, TRUE);
    int missing_w = MapperWin_Px(170), all_w = MapperWin_Px(80);
    int skills_y = left_y + summary_h + gap;
    MoveWindow(win->skills_search, pad, skills_y, left_w - missing_w - all_w - 2 * gap, row, TRUE);
    MoveWindow(win->skills_missing, pad + left_w - missing_w - all_w - gap, skills_y, missing_w, row, TRUE);
    MoveWindow(win->skills_all, pad + left_w - all_w, skills_y, all_w, row, TRUE);
    MoveWindow(win->skills, pad, skills_y + row + gap, left_w, left_y + left_h - skills_y - row - gap, TRUE);
    // Room for every action without a scroll bar.
    int actions_h = MapperWin_Px(24 + MAPPER_MAX_ACTIONS * 19);
    MoveWindow(win->actions, right_x, y, right_w, actions_h, TRUE);
    int needs_y = y + actions_h + gap;
    MoveWindow(win->needs_title, right_x, needs_y, right_w, MapperWin_Px(18), TRUE);
    needs_y += MapperWin_Px(20);
    // The map next to the needs.
    int view_w = right_w * 45 / 100;
    view_w = view_w < MapperWin_Px(380) ? view_w : MapperWin_Px(380);
    int needs_h = y + lists_h - needs_y;
    MoveWindow(win->needs, right_x, needs_y, right_w - view_w - gap, needs_h, TRUE);
    MoveWindow(win->map_view, right_x + right_w - view_w, needs_y, view_w, needs_h, TRUE);
    y += lists_h + gap;
    MoveWindow(win->hint, pad, y, width, hint_h, TRUE);

    // The text column of the needs takes the room that's left.
    RECT list_rc;
    GetClientRect(win->needs, &list_rc);
    int other = MapperWin_Px(90 + 110 + 70 + 70) + GetSystemMetrics(SM_CXVSCROLL);
    int text_w = (list_rc.right - list_rc.left) - other;
    ListView_SetColumnWidth(win->needs, 1, text_w > MapperWin_Px(120) ? text_w : MapperWin_Px(120));
    GetClientRect(win->actions, &list_rc);
    text_w = (list_rc.right - list_rc.left) - MapperWin_Px(100);
    ListView_SetColumnWidth(win->actions, 0, text_w > MapperWin_Px(200) ? text_w : MapperWin_Px(200));
}

static const MapperMapInfo* MapperWin_SelectedInfo(const MapperSnapshot *snap)
{
    uint32_t map_id = g_MapperWin.selected != 0 ? g_MapperWin.selected : snap->current_map;
    for (uint32_t idx = 0; idx < snap->n_maps; ++idx) {
        if (snap->maps[idx].map_id == map_id) {
            return &snap->maps[idx];
        }
    }
    return NULL;
}

static const char* MapperWin_Status(const MapperMapInfo *info)
{
    return info->current ? "Here" : !info->known ? "Add to OpenTyria" : info->recorded ? "Recorded" : "";
}

static int MapperWin_CompareRows(const void *left, const void *right)
{
    const MapperWin *win = &g_MapperWin;
    const MapperMapInfo *a = &win->snapshot->maps[*(const uint32_t *)left];
    const MapperMapInfo *b = &win->snapshot->maps[*(const uint32_t *)right];
    int result = 0;
    if (win->sort_column == 1) {
        result = strcmp(MapperWin_Status(a), MapperWin_Status(b));
    } else if (win->sort_column == 2) {
        result = (a->agents > b->agents) - (a->agents < b->agents);
    } else if (win->sort_column == 3) {
        result = (a->n_needs > b->n_needs) - (a->n_needs < b->n_needs);
    }
    if (result == 0) {
        result = (a->map_id > b->map_id) - (a->map_id < b->map_id);
    }
    return win->sort_descending ? -result : result;
}

// Whether `haystack` holds `needle` ignoring the case of ASCII letters.
static bool MapperWin_Contains(const char *haystack, const char *needle)
{
    size_t len = strlen(needle);
    for (const char *ch = haystack; *ch != 0; ++ch) {
        if (_strnicmp(ch, needle, len) == 0) {
            return true;
        }
    }
    return len == 0;
}

// The rows: every map that passes the search and "Recorded only" sorted by the
// column picked.
static void MapperWin_FillMaps(const MapperSnapshot *snap)
{
    MapperWin *win = &g_MapperWin;
    char search[128];
    GetWindowTextA(win->search, search, sizeof(search));
    bool only_recorded = Button_GetCheck(win->only_recorded) == BST_CHECKED;
    win->n_rows = 0;
    for (uint32_t idx = 0; idx < snap->n_maps; ++idx) {
        const MapperMapInfo *info = &snap->maps[idx];
        if (only_recorded && !info->recorded && info->known && !info->current) {
            continue;
        }
        char name[160];
        stbsp_snprintf(name, sizeof(name), "%u %s", (unsigned)info->map_id, info->name);
        if (MapperWin_Contains(name, search)) {
            win->rows[win->n_rows++] = idx;
        }
    }
    qsort(win->rows, win->n_rows, sizeof(win->rows[0]), MapperWin_CompareRows);

    win->updating = true;
    ListView_SetItemCountEx(win->maps, win->n_rows, LVSICF_NOSCROLL | LVSICF_NOINVALIDATEALL);
    int selected = -1;
    for (uint32_t row = 0; row < win->n_rows; ++row) {
        if (snap->maps[win->rows[row]].map_id == win->selected) {
            selected = (int)row;
        }
    }
    ListView_SetItemState(win->maps, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    if (selected >= 0) {
        ListView_SetItemState(win->maps, selected, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }
    InvalidateRect(win->maps, NULL, FALSE);
    win->updating = false;
}

// The text of a cell of the virtual map list.
static void MapperWin_MapCell(NMLVDISPINFOA *disp)
{
    MapperWin *win = &g_MapperWin;
    LVITEMA *item = &disp->item;
    if (!(item->mask & LVIF_TEXT) || item->iItem < 0 || (uint32_t)item->iItem >= win->n_rows) {
        return;
    }
    const MapperMapInfo *info = &win->snapshot->maps[win->rows[item->iItem]];
    switch (item->iSubItem) {
    case 0:
        stbsp_snprintf(item->pszText, item->cchTextMax, "%u %s", (unsigned)info->map_id, info->name);
        break;
    case 1:
        stbsp_snprintf(item->pszText, item->cchTextMax, "%s", MapperWin_Status(info));
        break;
    case 2:
        stbsp_snprintf(item->pszText, item->cchTextMax, info->recorded ? "%u" : "", info->agents);
        break;
    case 3:
        stbsp_snprintf(item->pszText, item->cchTextMax, info->recorded ? "%u" : "", info->n_needs);
        break;
    }
}

// The maps or the skills under the tabs.
static void MapperWin_ShowPage(void)
{
    MapperWin *win = &g_MapperWin;
    bool skills = TabCtrl_GetCurSel(win->tabs) == 1;
    int maps_cmd = skills ? SW_HIDE : SW_SHOW, skills_cmd = skills ? SW_SHOW : SW_HIDE;
    ShowWindow(win->search, maps_cmd);
    ShowWindow(win->only_recorded, maps_cmd);
    ShowWindow(win->maps, maps_cmd);
    ShowWindow(win->skills_summary, skills_cmd);
    ShowWindow(win->skills_search, skills_cmd);
    ShowWindow(win->skills_missing, skills_cmd);
    ShowWindow(win->skills_all, skills_cmd);
    ShowWindow(win->skills, skills_cmd);
}

static int MapperWin_CompareSkills(const void *left, const void *right)
{
    const MapperWin *win = &g_MapperWin;
    const MapperSkillInfo *a = &win->skills_snapshot->skills[*(const uint32_t *)left];
    const MapperSkillInfo *b = &win->skills_snapshot->skills[*(const uint32_t *)right];
    int result = 0;
    switch (win->skill_sort_column) {
    case 1: result = strcmp(Mapper_ProfessionName(a->profession), Mapper_ProfessionName(b->profession)); break;
    case 2: result = strcmp(Mapper_SkillTypeName(a->type), Mapper_SkillTypeName(b->type)); break;
    case 3: result = (a->status > b->status) - (a->status < b->status); break;
    case 4: result = (a->player_uses > b->player_uses) - (a->player_uses < b->player_uses); break;
    case 5: result = (a->npc_uses > b->npc_uses) - (a->npc_uses < b->npc_uses); break;
    case 6: result = (a->effects > b->effects) - (a->effects < b->effects); break;
    case 7: result = (a->maps > b->maps) - (a->maps < b->maps); break;
    }
    if (result == 0) {
        result = (a->skill_id > b->skill_id) - (a->skill_id < b->skill_id);
    }
    return win->skill_sort_descending ? -result : result;
}

// The skills that pass the search and the check boxes sorted by the column
// picked, and the summary.
static void MapperWin_FillSkills(void)
{
    MapperWin *win = &g_MapperWin;
    const MapperSkillSnapshot *snap = win->skills_snapshot;
    char search[128];
    GetWindowTextA(win->skills_search, search, sizeof(search));
    bool missing = Button_GetCheck(win->skills_missing) == BST_CHECKED;
    bool all = Button_GetCheck(win->skills_all) == BST_CHECKED;
    uint32_t counts[MapperSkill_PlayerUsed + 1] = {0};
    uint32_t total = 0;
    win->n_skill_rows = 0;
    for (uint32_t idx = 0; idx < snap->n_skills; ++idx) {
        const MapperSkillInfo *info = &snap->skills[idx];
        bool player_skill = Mapper_IsPlayerSkill(info);
        if (player_skill) {
            ++total;
            ++counts[info->status];
        }
        if ((!all && !player_skill) || (missing && info->status == MapperSkill_PlayerUsed)) {
            continue;
        }
        char name[96];
        stbsp_snprintf(name, sizeof(name), "%u %s", (unsigned)info->skill_id, info->name);
        if (MapperWin_Contains(name, search)) {
            win->skill_rows[win->n_skill_rows++] = idx;
        }
    }
    qsort(win->skill_rows, win->n_skill_rows, sizeof(win->skill_rows[0]), MapperWin_CompareSkills);
    ListView_SetItemCountEx(win->skills, win->n_skill_rows, LVSICF_NOSCROLL | LVSICF_NOINVALIDATEALL);
    InvalidateRect(win->skills, NULL, FALSE);

    char text[512];
    if (snap->error[0] != 0) {
        stbsp_snprintf(text, sizeof(text), "%s", snap->error);
    } else if (snap->n_skills == 0) {
        stbsp_snprintf(text, sizeof(text), "Reading the skills of Gw.exe...");
    } else {
        stbsp_snprintf(text, sizeof(text),
            "%u of the %u skills of the professions were used by the player. %u were only used by an NPC, "
            "%u only had their effect on the player and %u were refused. A use by the player records the messages "
            "OpenTyria needs to send for it.",
            counts[MapperSkill_PlayerUsed], total, counts[MapperSkill_NpcUsed], counts[MapperSkill_EffectSeen],
            counts[MapperSkill_Refused]);
    }
    SetWindowTextA(win->skills_summary, text);
}

static void MapperWin_SkillCell(NMLVDISPINFOA *disp)
{
    MapperWin *win = &g_MapperWin;
    LVITEMA *item = &disp->item;
    if (!(item->mask & LVIF_TEXT) || item->iItem < 0 || (uint32_t)item->iItem >= win->n_skill_rows) {
        return;
    }
    const MapperSkillInfo *info = &win->skills_snapshot->skills[win->skill_rows[item->iItem]];
    switch (item->iSubItem) {
    case 0: stbsp_snprintf(item->pszText, item->cchTextMax, "%u %s", (unsigned)info->skill_id, info->name); break;
    case 1: stbsp_snprintf(item->pszText, item->cchTextMax, "%s", Mapper_ProfessionName(info->profession)); break;
    case 2: stbsp_snprintf(item->pszText, item->cchTextMax, "%s", Mapper_SkillTypeName(info->type)); break;
    case 3: stbsp_snprintf(item->pszText, item->cchTextMax, "%s", Mapper_SkillStatusName(info->status)); break;
    case 4: stbsp_snprintf(item->pszText, item->cchTextMax, "%u", info->player_uses); break;
    case 5: stbsp_snprintf(item->pszText, item->cchTextMax, "%u", info->npc_uses); break;
    case 6: stbsp_snprintf(item->pszText, item->cchTextMax, "%u", info->effects); break;
    case 7: stbsp_snprintf(item->pszText, item->cchTextMax, "%u", info->maps); break;
    }
}

static bool MapperWin_SameNeed(const MapperNeed *left, const MapperNeed *right)
{
    return left->kind == right->kind && left->has_pos == right->has_pos && left->x == right->x &&
        left->y == right->y && strcmp(left->text, right->text) == 0;
}

// Selects the row of the picked need. A need that went away isn't picked
// anymore.
static void MapperWin_SelectPicked(bool scroll)
{
    MapperWin *win = &g_MapperWin;
    int row = -1;
    for (uint32_t idx = 0; win->has_picked && idx < win->n_shown_needs && row < 0; ++idx) {
        if (MapperWin_SameNeed(&win->shown_needs[idx], &win->picked)) {
            row = (int)idx;
        }
    }
    win->needs_updating = true;
    ListView_SetItemState(win->needs, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    if (row >= 0) {
        ListView_SetItemState(win->needs, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        if (scroll) {
            ListView_EnsureVisible(win->needs, row, FALSE);
        }
    } else {
        win->has_picked = false;
    }
    win->needs_updating = false;
}

static void MapperWin_FillNeeds(const MapperSnapshot *snap, const MapperMapInfo *info)
{
    MapperWin *win = &g_MapperWin;
    uint32_t n_needs = info != NULL && snap->needs_map == info->map_id ? snap->n_needs : 0;
    uint64_t hash = 14695981039346656037ull;
    if (info != NULL) {
        hash = MapperWin_Hash(hash, &info->map_id, sizeof(info->map_id));
        hash = MapperWin_Hash(hash, &info->recorded, sizeof(info->recorded));
        hash = MapperWin_Hash(hash, &n_needs, sizeof(n_needs));
        for (uint32_t idx = 0; idx < n_needs; ++idx) {
            const MapperNeed *need = &snap->needs[idx];
            hash = MapperWin_Hash(hash, need->text, strlen(need->text));
            int distance = need->distance < 0 ? -1 : (int)(need->distance / 10.0f);
            hash = MapperWin_Hash(hash, &distance, sizeof(distance));
            hash = MapperWin_Hash(hash, need->direction, strlen(need->direction));
        }
    }
    if (hash == win->needs_hash) {
        return;
    }
    win->needs_hash = hash;

    char title[200];
    if (info == NULL) {
        stbsp_snprintf(title, sizeof(title), "Still needed");
    } else if (!info->recorded) {
        stbsp_snprintf(title, sizeof(title), "Still needed on map %u: everything. Nothing was recorded there yet.", (unsigned)info->map_id);
    } else if (n_needs == 0) {
        stbsp_snprintf(title, sizeof(title), "Still needed on map %u: nothing that the mapper knows of", (unsigned)info->map_id);
    } else {
        stbsp_snprintf(title, sizeof(title), "Still needed on map %u (%u%s)", (unsigned)info->map_id,
            (unsigned)n_needs, n_needs == MAPPER_MAX_NEEDS ? " or more" : "");
    }
    SetWindowTextA(win->needs_title, title);

    SendMessageA(win->needs, WM_SETREDRAW, FALSE, 0);
    win->needs_updating = true;
    int top = ListView_GetTopIndex(win->needs);
    ListView_DeleteAllItems(win->needs);
    win->n_shown_needs = n_needs;
    memcpy(win->shown_needs, snap->needs, n_needs * sizeof(snap->needs[0]));
    for (uint32_t idx = 0; idx < n_needs; ++idx) {
        const MapperNeed *need = &snap->needs[idx];
        char text[64];
        MapperWin_SetItem(win->needs, (int)idx, 0, Mapper_NeedKindName(need->kind));
        MapperWin_SetItem(win->needs, (int)idx, 1, need->text);
        text[0] = 0;
        if (need->has_pos) {
            stbsp_snprintf(text, sizeof(text), "%.0f, %.0f", (double)need->x, (double)need->y);
        }
        MapperWin_SetItem(win->needs, (int)idx, 2, text);
        text[0] = 0;
        if (need->distance >= 0) {
            stbsp_snprintf(text, sizeof(text), "%.0f", (double)need->distance);
        }
        MapperWin_SetItem(win->needs, (int)idx, 3, text);
        MapperWin_SetItem(win->needs, (int)idx, 4, need->direction);
    }
    // Keeps the list where it was scrolled to.
    if (top > 0 && (uint32_t)top < n_needs) {
        ListView_EnsureVisible(win->needs, (int)n_needs - 1, FALSE);
        ListView_EnsureVisible(win->needs, top, FALSE);
    }
    win->needs_updating = false;
    MapperWin_SelectPicked(false);
    SendMessageA(win->needs, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(win->needs, NULL, TRUE);
}

// The player's position and the last things it did. The ones that got
// something the map still needed are highlighted (see MapperWin_DrawAction).
static void MapperWin_FillActions(const MapperSnapshot *snap)
{
    MapperWin *win = &g_MapperWin;
    char text[256];
    if (snap->has_player_pos) {
        stbsp_snprintf(text, sizeof(text), "Recent actions      You're at %.0f, %.0f%s", (double)snap->player_x,
            (double)snap->player_y, snap->player_pos_live ? "" : " (where you last walked to)");
    } else {
        stbsp_snprintf(text, sizeof(text), "Recent actions");
    }
    SetWindowTextA(win->actions_title, text);

    char ages[MAPPER_MAX_ACTIONS][64];
    uint64_t hash = 14695981039346656037ull;
    hash = MapperWin_Hash(hash, &snap->n_actions, sizeof(snap->n_actions));
    for (uint32_t idx = 0; idx < snap->n_actions; ++idx) {
        const MapperAction *action = &snap->actions[idx];
        MapperWin_FormatAge(action->seconds_ago, ages[idx], sizeof(ages[idx]));
        hash = MapperWin_Hash(hash, action->text, strlen(action->text));
        hash = MapperWin_Hash(hash, &action->needed, sizeof(action->needed));
        hash = MapperWin_Hash(hash, ages[idx], strlen(ages[idx]));
    }
    if (hash == win->actions_hash) {
        return;
    }
    win->actions_hash = hash;

    SendMessageA(win->actions, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(win->actions);
    for (uint32_t idx = 0; idx < snap->n_actions; ++idx) {
        const MapperAction *action = &snap->actions[idx];
        win->action_needed[idx] = action->needed;
        stbsp_snprintf(text, sizeof(text), "%s%s", action->text, action->needed ? " (needed)" : "");
        MapperWin_SetItem(win->actions, (int)idx, 0, text);
        MapperWin_SetItem(win->actions, (int)idx, 1, ages[idx]);
    }
    SendMessageA(win->actions, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(win->actions, NULL, TRUE);
}

static LRESULT MapperWin_DrawAction(NMLVCUSTOMDRAW *draw)
{
    if (draw->nmcd.dwDrawStage == CDDS_PREPAINT) {
        return CDRF_NOTIFYITEMDRAW;
    }
    if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
        DWORD_PTR row = draw->nmcd.dwItemSpec;
        if (row < MAPPER_MAX_ACTIONS && g_MapperWin.action_needed[row]) {
            draw->clrTextBk = RGB(0xC8, 0xF2, 0xC2);
            draw->clrText = RGB(0x14, 0x50, 0x1A);
            SelectObject(draw->nmcd.hdc, g_MapperWin.bold);
            return CDRF_NEWFONT;
        }
    }
    return CDRF_DODEFAULT;
}

static void MapperWin_Refresh(bool force)
{
    MapperWin *win = &g_MapperWin;
    if (Mapper_GetSkills(win->skills_snapshot)) {
        MapperWin_FillSkills();
    }
    MapperSnapshot *snap = win->snapshot;
    Mapper_GetSnapshot(snap, win->selected);
    if (!force && snap->version == win->version) {
        return;
    }
    win->version = snap->version;

    char text[3072];
    stbsp_snprintf(text, sizeof(text), "%s: %s", Mapper_TracerStateName(snap->tracer), snap->tracer_text);
    SetWindowTextA(win->tracer, text);
    EnableWindow(win->detach, snap->tracer == MapperTracer_Attached || snap->tracer == MapperTracer_Starting);
    win->updating = true;
    Button_SetCheck(win->auto_attach, snap->auto_attach ? BST_CHECKED : BST_UNCHECKED);
    win->updating = false;
    SetWindowTextA(win->activity, snap->activity);

    MapperWin_FillMaps(snap);
    const MapperMapInfo *info = MapperWin_SelectedInfo(snap);
    if (info == NULL) {
        SetWindowTextA(win->map, snap->loading ? "Loading a map..." : "No map yet");
        SetWindowTextA(win->stats, "Enter a map with the mapper attached to record it.");
        SetWindowTextA(win->saved, "");
        SetWindowTextA(win->error, "");
    } else {
        stbsp_snprintf(text, sizeof(text), "%u %s%s%s", (unsigned)info->map_id, info->name,
            info->current ? "  (you're here)" : "", info->known ? "" : "  (not in GmMaps.h)");
        SetWindowTextA(win->map, text);
        stbsp_snprintf(text, sizeof(text),
            "NPC types %u   NPCs and gadgets %u   Gadget models %u   Items %u   Map objects %u\r\n"
            "Instance manifest %s   Spawn point %s   Visits %u\r\n"
            "Merchants %u (%u with stock)   Dialogs %u from %u NPC%s   Quest givers %u   Cinematics %u\r\n"
            "Quests %u   Skills used %u   NPCs that walked or fought %u (%u fought, %u deaths, %u drops)   Spawned %u   "
            "Spawn points %u   Exits %u   Map object changes %u   Gadgets used %u",
            info->npc_types, info->agents, info->gadget_models, info->items, info->map_objects,
            info->has_instance_manifest ? "found" : "missing", info->has_spawn_point ? "found" : "missing", info->visits,
            info->merchants, info->merchants_with_stock, info->dialogs, info->dialog_npcs,
            info->dialog_npcs == 1 ? "" : "s", info->quest_givers, info->cinematics,
            info->quests, info->skills, info->mobs, info->engaged, info->deaths, info->drops, info->spawned,
            info->spawn_points, info->exits, info->object_changes, info->gadgets_used);
        if (!info->recorded) {
            stbsp_snprintf(text, sizeof(text), "Nothing was recorded on this map yet. Travel there with the mapper attached.");
        }
        SetWindowTextA(win->stats, text);
        char saved[64], found[64];
        MapperWin_FormatAge(info->seconds_since_save, saved, sizeof(saved));
        MapperWin_FormatAge(info->seconds_since_new, found, sizeof(found));
        stbsp_snprintf(text, sizeof(text), "Saved %s   Something new found %s   Saved every %d s while there's something new\r\nFiles: %s%s%s",
            saved, found, MAPPER_SAVE_INTERVAL_MS / 1000, snap->output_dir,
            snap->trace_path[0] ? "   Trace: " : "", snap->trace_path);
        SetWindowTextA(win->saved, text);
        SetWindowTextA(win->error, info->error);
    }
    MapperWin_FillActions(snap);
    MapperWin_FillNeeds(snap, info);
    InvalidateRect(win->map_view, NULL, FALSE);
}

// ---------------------------------------------------------------------------
// The map

static COLORREF MapperWin_Rgb(uint32_t rgb)
{
    return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}

static void MapperWin_Dot(HDC dc, float x, float y, int radius, uint32_t fill, uint32_t outline, int width)
{
    HBRUSH brush = CreateSolidBrush(MapperWin_Rgb(fill));
    HPEN pen = CreatePen(PS_SOLID, width, MapperWin_Rgb(outline));
    HGDIOBJ old_brush = SelectObject(dc, brush);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    int cx = (int)lroundf(x), cy = (int)lroundf(y);
    Ellipse(dc, cx - radius, cy - radius, cx + radius + 1, cy + radius + 1);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(brush);
    DeleteObject(pen);
}

static void MapperWin_Ring(HDC dc, float x, float y, int radius, uint32_t color)
{
    HPEN pen = CreatePen(PS_SOLID, MapperWin_Px(2), MapperWin_Rgb(color));
    HGDIOBJ old_pen = SelectObject(dc, pen);
    HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    int cx = (int)lroundf(x), cy = (int)lroundf(y);
    Ellipse(dc, cx - radius, cy - radius, cx + radius + 1, cy + radius + 1);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

static void MapperWin_MapText(HDC dc, int x, int y, const char *text, uint32_t color)
{
    SetTextColor(dc, MapperWin_Rgb(color));
    TextOutA(dc, x, y, text, (int)strlen(text));
}

static void MapperWin_DrawMap(HDC dc, int width, int height)
{
    MapperWin *win = &g_MapperWin;
    const MapperSnapshot *snap = win->snapshot;
    const MapperMapInfo *info = MapperWin_SelectedInfo(snap);
    RECT rc = { 0, 0, width, height };
    HBRUSH background = CreateSolidBrush(MapperWin_Rgb(0x1E2227));
    FillRect(dc, &rc, background);
    DeleteObject(background);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ old_font = SelectObject(dc, win->font);
    int line = MapperWin_Px(16), pad = MapperWin_Px(8);
    if (info == NULL) {
        MapperWin_MapText(dc, pad, pad, "No map yet", 0xC8CDD3);
        SelectObject(dc, old_font);
        return;
    }

    const MapperShape *shape = Mapper_GetShape(info->map_file_id);
    win->shape_pending = info->map_file_id != 0 && shape == NULL;
    if (win->view_map != info->map_id) {
        win->view_map = info->map_id;
        win->view_moved = false;
    }
    if (!win->view_moved) {
        Mapper_FitView(snap, info, shape, (float)width, (float)height, &win->view);
    }
    const MapperView *view = &win->view;

    if (shape != NULL && shape->n_traps != 0) {
        POINT *points = malloc(shape->n_traps * 4 * sizeof(*points));
        INT *counts = malloc(shape->n_traps * sizeof(*counts));
        if (points != NULL && counts != NULL) {
            for (uint32_t idx = 0; idx < shape->n_traps; ++idx) {
                const MapperTrap *trap = &shape->traps[idx];
                float corners[4][2] = {
                    { trap->xtl, trap->yt }, { trap->xtr, trap->yt }, { trap->xbr, trap->yb }, { trap->xbl, trap->yb },
                };
                for (int jdx = 0; jdx < 4; ++jdx) {
                    float x, y;
                    MapperView_ToScreen(view, (float)width, (float)height, corners[jdx][0], corners[jdx][1], &x, &y);
                    // Far outside the view GDI's coordinates would overflow.
                    points[idx * 4 + jdx].x = (LONG)fmaxf(-30000.0f, fminf(30000.0f, x));
                    points[idx * 4 + jdx].y = (LONG)fmaxf(-30000.0f, fminf(30000.0f, y));
                }
                counts[idx] = 4;
            }
            // The outline in the same color covers the gaps between them.
            HBRUSH brush = CreateSolidBrush(MapperWin_Rgb(0x55606E));
            HPEN pen = CreatePen(PS_SOLID, 1, MapperWin_Rgb(0x55606E));
            HGDIOBJ old_brush = SelectObject(dc, brush);
            HGDIOBJ old_pen = SelectObject(dc, pen);
            PolyPolygon(dc, points, counts, (int)shape->n_traps);
            SelectObject(dc, old_brush);
            SelectObject(dc, old_pen);
            DeleteObject(brush);
            DeleteObject(pen);
        }
        free(points);
        free(counts);
    }

    // The needs with the picked one ringed.
    bool kinds[MAPPER_NEED_KINDS] = {0};
    uint32_t n_needs = snap->needs_map == info->map_id ? snap->n_needs : 0;
    int dot = MapperWin_Px(4);
    for (uint32_t idx = 0; idx < n_needs; ++idx) {
        const MapperNeed *need = &snap->needs[idx];
        if (!need->has_pos) {
            continue;
        }
        float x, y;
        MapperView_ToScreen(view, (float)width, (float)height, need->x, need->y, &x, &y);
        MapperWin_Dot(dc, x, y, dot, Mapper_NeedKindColor(need->kind), 0x101317, 1);
        kinds[need->kind] = true;
        if (win->has_picked && MapperWin_SameNeed(need, &win->picked)) {
            MapperWin_Ring(dc, x, y, MapperWin_Px(9), 0xFFFFFF);
        }
    }
    bool show_player = info->current && snap->has_player_pos;
    if (show_player) {
        float x, y;
        MapperView_ToScreen(view, (float)width, (float)height, snap->player_x, snap->player_y, &x, &y);
        MapperWin_Dot(dc, x, y, MapperWin_Px(6), 0xE53935, 0xFFFFFF, MapperWin_Px(2));
    }

    // North: an arrow with an N under it.
    int nx = width - MapperWin_Px(16);
    POINT arrow[3] = {
        { nx, MapperWin_Px(6) }, { nx + MapperWin_Px(5), MapperWin_Px(15) }, { nx - MapperWin_Px(5), MapperWin_Px(15) },
    };
    HBRUSH arrow_brush = CreateSolidBrush(MapperWin_Rgb(0xE6E9ED));
    HGDIOBJ old_brush = SelectObject(dc, arrow_brush);
    HGDIOBJ old_pen = SelectObject(dc, GetStockObject(NULL_PEN));
    Polygon(dc, arrow, 3);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(arrow_brush);
    MapperWin_MapText(dc, nx - MapperWin_Px(4), MapperWin_Px(16), "N", 0xE6E9ED);

    // The legend of the kinds shown and you on a dark box.
    int n_legend = show_player ? 1 : 0;
    for (int kind = 0; kind < MAPPER_NEED_KINDS; ++kind) {
        n_legend += kinds[kind] ? 1 : 0;
    }
    if (n_legend != 0) {
        RECT box = { MapperWin_Px(4), MapperWin_Px(4), MapperWin_Px(104), pad + n_legend * line + MapperWin_Px(2) };
        HBRUSH box_brush = CreateSolidBrush(MapperWin_Rgb(0x2A2F36));
        FillRect(dc, &box, box_brush);
        DeleteObject(box_brush);
    }
    int y = pad;
    if (show_player) {
        MapperWin_Dot(dc, (float)(pad + dot), (float)(y + line / 2), dot, 0xE53935, 0x101317, 1);
        MapperWin_MapText(dc, pad + MapperWin_Px(14), y, "You", 0xE6E9ED);
        y += line;
    }
    for (int kind = 0; kind < MAPPER_NEED_KINDS; ++kind) {
        if (kinds[kind]) {
            MapperWin_Dot(dc, (float)(pad + dot), (float)(y + line / 2), dot, Mapper_NeedKindColor((MapperNeedKind)kind), 0x101317, 1);
            MapperWin_MapText(dc, pad + MapperWin_Px(14), y, Mapper_NeedKindName((MapperNeedKind)kind), 0xE6E9ED);
            y += line;
        }
    }
    int bottom = height - pad - line;
    if (info->map_file_id == 0) {
        MapperWin_MapText(dc, pad, bottom, "The map file isn't known yet. Enter the map.", 0xC8CDD3);
    } else if (shape == NULL) {
        MapperWin_MapText(dc, pad, bottom, "Reading the map from Gw.dat...", 0xC8CDD3);
    } else if (shape->error[0] != 0) {
        MapperWin_MapText(dc, pad, bottom, shape->error, 0xF28B82);
    } else {
        MapperWin_MapText(dc, pad, bottom, win->view_moved ? "Double-click to fit" : "Wheel to zoom, drag to move", 0x8A929C);
    }
    SelectObject(dc, old_font);
}

static LRESULT CALLBACK MapperWin_MapProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    MapperWin *win = &g_MapperWin;
    RECT rc;
    GetClientRect(hwnd, &rc);
    float width = (float)rc.right, height = (float)rc.bottom;
    switch (msg) {
    case WM_PAINT: {
        // Drawn in a bitmap first so it doesn't flicker.
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bitmap = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HGDIOBJ old_bitmap = SelectObject(mem, bitmap);
        MapperWin_DrawMap(mem, rc.right, rc.bottom);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old_bitmap);
        DeleteObject(bitmap);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEWHEEL: {
        POINT pt = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        ScreenToClient(hwnd, &pt);
        float factor = powf(1.25f, (float)GET_WHEEL_DELTA_WPARAM(wparam) / WHEEL_DELTA);
        win->view_moved = true;
        MapperView_Zoom(&win->view, width, height, (float)pt.x, (float)pt.y, factor);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_LBUTTONDBLCLK:
        // Follows the needs and the player again.
        win->view_moved = false;
        win->dragging = false;
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        SetFocus(hwnd);
        SetCapture(hwnd);
        win->dragging = true;
        win->dragged = false;
        win->drag_from.x = GET_X_LPARAM(lparam);
        win->drag_from.y = GET_Y_LPARAM(lparam);
        return 0;
    case WM_MOUSEMOVE: {
        if (!win->dragging) {
            return 0;
        }
        int dx = GET_X_LPARAM(lparam) - win->drag_from.x, dy = GET_Y_LPARAM(lparam) - win->drag_from.y;
        if (!win->dragged && dx * dx + dy * dy < 9) {
            return 0;
        }
        float north = MAPPER_NORTH_IS_POSITIVE_Y ? 1.0f : -1.0f;
        win->dragged = true;
        win->view_moved = true;
        win->view.center_x -= (float)dx / win->view.scale;
        win->view.center_y += north * (float)dy / win->view.scale;
        win->drag_from.x = GET_X_LPARAM(lparam);
        win->drag_from.y = GET_Y_LPARAM(lparam);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_LBUTTONUP:
        if (!win->dragging) {
            return 0;
        }
        win->dragging = false;
        ReleaseCapture();
        if (!win->dragged) {
            // A click picks the dot under it in the list.
            const MapperSnapshot *snap = win->snapshot;
            int idx = Mapper_NeedAt(snap, &win->view, width, height, (float)GET_X_LPARAM(lparam),
                (float)GET_Y_LPARAM(lparam), (float)MapperWin_Px(MAPPERWIN_PICK_RADIUS));
            if (idx >= 0 && snap->needs_map == win->view_map) {
                win->has_picked = true;
                win->picked = snap->needs[idx];
                MapperWin_SelectPicked(true);
            }
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_CAPTURECHANGED:
        win->dragging = false;
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

static void MapperWin_Create(HWND hwnd)
{
    MapperWin *win = &g_MapperWin;
    win->hwnd = hwnd;
    win->tracer = MapperWin_Label("");
    win->auto_attach = MapperWin_Control("BUTTON", "Attach to Gw.exe automatically", BS_AUTOCHECKBOX, MAPPERWIN_ID_AUTO);
    win->detach = MapperWin_Control("BUTTON", "Detach", BS_PUSHBUTTON, MAPPERWIN_ID_DETACH);
    win->map = MapperWin_Label("");
    SendMessageA(win->map, WM_SETFONT, (WPARAM)win->big, TRUE);
    win->follow = MapperWin_Control("BUTTON", "Show the current map", BS_PUSHBUTTON, MAPPERWIN_ID_FOLLOW);
    win->save = MapperWin_Control("BUTTON", "Save now", BS_PUSHBUTTON, MAPPERWIN_ID_SAVE);
    win->open = MapperWin_Control("BUTTON", "Open folder", BS_PUSHBUTTON, MAPPERWIN_ID_OPEN);
    win->activity = MapperWin_Label("");
    win->stats = MapperWin_Label("");
    win->saved = MapperWin_Label("");
    win->error = MapperWin_Label("");
    win->tabs = CreateWindowExA(0, WC_TABCONTROLA, "", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP,
        0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)MAPPERWIN_ID_TABS, GetModuleHandleA(NULL), NULL);
    SendMessageA(win->tabs, WM_SETFONT, (WPARAM)win->font, TRUE);
    TCITEMA tab = {0};
    tab.mask = TCIF_TEXT;
    tab.pszText = "Maps";
    TabCtrl_InsertItem(win->tabs, 0, &tab);
    tab.pszText = "Skills";
    TabCtrl_InsertItem(win->tabs, 1, &tab);
    win->actions_title = MapperWin_Label("Recent actions");
    SendMessageA(win->actions_title, WM_SETFONT, (WPARAM)win->bold, TRUE);
    win->needs_title = MapperWin_Label("Still needed");
    SendMessageA(win->needs_title, WM_SETFONT, (WPARAM)win->bold, TRUE);

    win->search = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)MAPPERWIN_ID_SEARCH, GetModuleHandleA(NULL), NULL);
    SendMessageA(win->search, WM_SETFONT, (WPARAM)win->font, TRUE);
    SendMessageW(win->search, EM_SETCUEBANNER, TRUE, (LPARAM)L"Map id or name");
    win->only_recorded = MapperWin_Control("BUTTON", "Recorded only", BS_AUTOCHECKBOX, MAPPERWIN_ID_RECORDED);

    static const char *const map_columns[] = { "Map", "Status", "Agents", "Needed" };
    static const int map_widths[] = { 190, 110, 50, 50 };
    win->maps = MapperWin_List(MAPPERWIN_ID_MAPS, map_columns, map_widths, 4, LVS_OWNERDATA);
    static const char *const action_columns[] = { "What", "When" };
    static const int action_widths[] = { 400, 90 };
    win->actions = MapperWin_List(MAPPERWIN_ID_ACTIONS, action_columns, action_widths, 2, LVS_NOSORTHEADER);
    static const char *const need_columns[] = { "Kind", "What", "Position", "Distance", "Direction" };
    static const int need_widths[] = { 90, 400, 110, 70, 70 };
    win->needs = MapperWin_List(MAPPERWIN_ID_NEEDS, need_columns, need_widths, 5, 0);
    win->skills_summary = MapperWin_Label("Reading the skills of Gw.exe...");
    win->skills_search = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)MAPPERWIN_ID_SKILLS_FIND, GetModuleHandleA(NULL), NULL);
    SendMessageA(win->skills_search, WM_SETFONT, (WPARAM)win->font, TRUE);
    SendMessageW(win->skills_search, EM_SETCUEBANNER, TRUE, (LPARAM)L"Skill id or name");
    win->skills_missing = MapperWin_Control("BUTTON", "Not used by the player yet", BS_AUTOCHECKBOX, MAPPERWIN_ID_SKILLS_MISS);
    win->skills_all = MapperWin_Control("BUTTON", "All skills", BS_AUTOCHECKBOX, MAPPERWIN_ID_SKILLS_ALL);
    static const char *const skill_columns[] = { "Skill", "Profession", "Type", "Status", "Player", "NPCs", "Effects", "Maps" };
    static const int skill_widths[] = { 180, 80, 80, 120, 45, 45, 45, 40 };
    win->skills = MapperWin_List(MAPPERWIN_ID_SKILLS, skill_columns, skill_widths, 8, LVS_OWNERDATA);
    win->map_view = CreateWindowExA(WS_EX_CLIENTEDGE, MAPPERWIN_MAP_CLASS, "", WS_CHILD | WS_VISIBLE,
        0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)MAPPERWIN_ID_MAP, GetModuleHandleA(NULL), NULL);
    win->hint = MapperWin_Label(
        "Attach before entering a map: what the map starts with is only sent while it loads. "
        "Walk everywhere since only the agents near you are sent. The distance and the direction are from where you are "
        "with north at the top of the game's map.");
    MapperWin_Layout();
    MapperWin_ShowPage();
}

static LRESULT CALLBACK MapperWin_WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    MapperWin *win = &g_MapperWin;
    switch (msg) {
    case WM_CREATE:
        MapperWin_Create(hwnd);
        SetTimer(hwnd, MAPPERWIN_TIMER, MAPPERWIN_REFRESH_MS, NULL);
        MapperWin_Refresh(true);
        return 0;
    case WM_SIZE:
        MapperWin_Layout();
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *info = (MINMAXINFO *)lparam;
        info->ptMinTrackSize.x = MapperWin_Px(800);
        info->ptMinTrackSize.y = MapperWin_Px(500);
        return 0;
    }
    case WM_TIMER:
        MapperWin_Refresh(false);
        if (win->shape_pending) {
            InvalidateRect(win->map_view, NULL, FALSE);
        }
        return 0;
    case WM_CTLCOLORSTATIC:
        if ((HWND)lparam == win->error) {
            SetTextColor((HDC)wparam, RGB(0xB0, 0x00, 0x20));
            SetBkMode((HDC)wparam, TRANSPARENT);
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        break;
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case MAPPERWIN_ID_AUTO:
            if (!win->updating) {
                Mapper_SetAutoAttach(Button_GetCheck(win->auto_attach) == BST_CHECKED);
            }
            return 0;
        case MAPPERWIN_ID_DETACH:
            Mapper_SetAutoAttach(false);
            Mapper_Detach();
            return 0;
        case MAPPERWIN_ID_FOLLOW:
            win->selected = 0;
            MapperWin_Refresh(true);
            return 0;
        case MAPPERWIN_ID_SEARCH:
            if (HIWORD(wparam) == EN_CHANGE) {
                MapperWin_Refresh(true);
            }
            return 0;
        case MAPPERWIN_ID_RECORDED:
            MapperWin_Refresh(true);
            return 0;
        case MAPPERWIN_ID_SKILLS_FIND:
            if (HIWORD(wparam) == EN_CHANGE) {
                MapperWin_FillSkills();
            }
            return 0;
        case MAPPERWIN_ID_SKILLS_MISS:
        case MAPPERWIN_ID_SKILLS_ALL:
            MapperWin_FillSkills();
            return 0;
        case MAPPERWIN_ID_SAVE:
            Mapper_SaveNow();
            return 0;
        case MAPPERWIN_ID_OPEN:
            Mapper_OpenOutputDir();
            return 0;
        }
        break;
    case WM_NOTIFY: {
        NMHDR *hdr = (NMHDR *)lparam;
        if (hdr->idFrom == MAPPERWIN_ID_NEEDS && hdr->code == LVN_ITEMCHANGED && !win->needs_updating) {
            NMLISTVIEW *change = (NMLISTVIEW *)lparam;
            if ((change->uChanged & LVIF_STATE) && ((change->uNewState ^ change->uOldState) & LVIS_SELECTED)) {
                int row = ListView_GetNextItem(win->needs, -1, LVNI_SELECTED);
                win->has_picked = row >= 0 && (uint32_t)row < win->n_shown_needs;
                if (win->has_picked) {
                    win->picked = win->shown_needs[row];
                }
                InvalidateRect(win->map_view, NULL, FALSE);
            }
            return 0;
        }
        if (hdr->idFrom == MAPPERWIN_ID_ACTIONS && hdr->code == NM_CUSTOMDRAW) {
            return MapperWin_DrawAction((NMLVCUSTOMDRAW *)lparam);
        }
        if (hdr->idFrom == MAPPERWIN_ID_TABS && hdr->code == TCN_SELCHANGE) {
            MapperWin_ShowPage();
            return 0;
        }
        if (hdr->idFrom == MAPPERWIN_ID_SKILLS && hdr->code == LVN_GETDISPINFOA) {
            MapperWin_SkillCell((NMLVDISPINFOA *)lparam);
            return 0;
        }
        if (hdr->idFrom == MAPPERWIN_ID_SKILLS && hdr->code == LVN_COLUMNCLICK) {
            int column = ((NMLISTVIEW *)lparam)->iSubItem;
            win->skill_sort_descending = column == win->skill_sort_column ? !win->skill_sort_descending : column >= 3;
            win->skill_sort_column = column;
            MapperWin_FillSkills();
            return 0;
        }
        if (hdr->idFrom == MAPPERWIN_ID_MAPS && hdr->code == LVN_GETDISPINFOA) {
            MapperWin_MapCell((NMLVDISPINFOA *)lparam);
            return 0;
        }
        if (hdr->idFrom == MAPPERWIN_ID_MAPS && hdr->code == LVN_COLUMNCLICK) {
            int column = ((NMLISTVIEW *)lparam)->iSubItem;
            win->sort_descending = column == win->sort_column ? !win->sort_descending : column >= 2;
            win->sort_column = column;
            MapperWin_Refresh(true);
            return 0;
        }
        if (hdr->idFrom == MAPPERWIN_ID_MAPS && hdr->code == LVN_ITEMCHANGED && !win->updating) {
            NMLISTVIEW *change = (NMLISTVIEW *)lparam;
            if ((change->uNewState & LVIS_SELECTED) && change->iItem >= 0 && (uint32_t)change->iItem < win->n_rows) {
                uint32_t map_id = win->snapshot->maps[win->rows[change->iItem]].map_id;
                win->selected = map_id == win->snapshot->current_map ? 0 : map_id;
                MapperWin_Refresh(true);
            }
        }
        break;
    }
    case WM_DESTROY:
        KillTimer(hwnd, MAPPERWIN_TIMER);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

int Gui_MapperRun(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    // Mapper.exe is a console program so its commands can print. When the
    // console only exists because the window was double-clicked, drop it.
    DWORD console_processes[2];
    if (GetConsoleProcessList(console_processes, ARRAY_SIZE(console_processes)) == 1) {
        FreeConsole();
    }

    MapperWin *win = &g_MapperWin;
    win->snapshot = calloc(1, sizeof(*win->snapshot));
    win->skills_snapshot = calloc(1, sizeof(*win->skills_snapshot));
    if (win->snapshot == NULL || win->skills_snapshot == NULL || Mapper_Start(true) != 0) {
        MessageBoxA(NULL, "Couldn't start the mapper", "OpenTyria Mapper", MB_OK | MB_ICONERROR);
        return 1;
    }

    SetProcessDPIAware();
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_TAB_CLASSES };
    InitCommonControlsEx(&icc);
    HDC screen = GetDC(NULL);
    win->dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(NULL, screen);

    NONCLIENTMETRICSA metrics = { sizeof(metrics) };
    SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
    win->font = CreateFontIndirectA(&metrics.lfMessageFont);
    LOGFONTA bold = metrics.lfMessageFont;
    bold.lfWeight = FW_BOLD;
    win->bold = CreateFontIndirectA(&bold);
    LOGFONTA big = bold;
    big.lfHeight = -MapperWin_Px(18);
    win->big = CreateFontIndirectA(&big);

    HINSTANCE instance = GetModuleHandleA(NULL);
    WNDCLASSEXA wc = {0};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MapperWin_WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "OpenTyriaMapper";
    WNDCLASSEXA map_class = {0};
    map_class.cbSize = sizeof(map_class);
    map_class.style = CS_DBLCLKS;
    map_class.lpfnWndProc = MapperWin_MapProc;
    map_class.hInstance = instance;
    map_class.hCursor = LoadCursor(NULL, IDC_HAND);
    map_class.lpszClassName = MAPPERWIN_MAP_CLASS;
    if (!RegisterClassExA(&wc) || !RegisterClassExA(&map_class)) {
        MessageBoxA(NULL, "Couldn't register the window class", "OpenTyria Mapper", MB_OK | MB_ICONERROR);
        Mapper_Stop();
        return 1;
    }
    HWND hwnd = CreateWindowExA(0, wc.lpszClassName, "OpenTyria Mapper", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, MapperWin_Px(1400), MapperWin_Px(760), NULL, NULL, instance, NULL);
    if (hwnd == NULL) {
        MessageBoxA(NULL, "Couldn't create the window", "OpenTyria Mapper", MB_OK | MB_ICONERROR);
        Mapper_Stop();
        return 1;
    }
    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageA(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }

    // Saves every map and detaches from the client.
    Mapper_Stop();
    DeleteObject(win->font);
    DeleteObject(win->bold);
    DeleteObject(win->big);
    free(win->snapshot);
    free(win->skills_snapshot);
    return 0;
}
