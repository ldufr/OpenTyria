// GTK 3 window of the mapper, for Linux. Built as its own translation unit (not
// part of the unity build) because the unity build uses `-fshort-wchar` which
// GTK and glib must not be compiled with. See Mapper.h.

#include <gtk/gtk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "Mapper.h"

#define GUI_REFRESH_MS 500
// How far from a dot a click on the map picks it, in pixels.
#define GUI_PICK_RADIUS 10.0
#define GUI_CHECK      "\xE2\x9C\x94" // U+2714 heavy check mark
#define GUI_CROSS      "\xE2\x9C\x98" // U+2718 heavy ballot X

// The text columns are shown and the numbers sort them.
enum {
    MAPS_COL_ID, MAPS_COL_MAP, MAPS_COL_STATUS, MAPS_COL_AGENTS, MAPS_COL_NEEDED,
    MAPS_COL_AGENTS_SORT, MAPS_COL_NEEDED_SORT, MAPS_COL_RECORDED, MAPS_COL_WEIGHT, MAPS_COL_COUNT
};
enum { NEEDS_COL_KIND, NEEDS_COL_TEXT, NEEDS_COL_POS, NEEDS_COL_DISTANCE, NEEDS_COL_DIRECTION, NEEDS_COL_COUNT };
enum {
    SKILLS_COL_ID, SKILLS_COL_NAME, SKILLS_COL_PROFESSION, SKILLS_COL_TYPE, SKILLS_COL_STATUS, SKILLS_COL_STATUS_SORT,
    SKILLS_COL_PLAYER, SKILLS_COL_NPCS, SKILLS_COL_EFFECTS, SKILLS_COL_MAPS, SKILLS_COL_PLAYER_SKILL, SKILLS_COL_COUNT
};

typedef struct MapperGui {
    GtkWidget      *window;
    GtkWidget      *tracer_label;
    GtkWidget      *auto_attach;
    GtkWidget      *detach;
    GtkWidget      *map_label;
    GtkWidget      *activity_label;
    GtkWidget      *stats_label;
    GtkWidget      *saved_label;
    GtkWidget      *error_label;
    GtkListStore   *maps;
    GtkTreeModel   *maps_filter;
    GtkTreeModel   *maps_sort;
    GtkWidget      *maps_view;
    GtkWidget      *search;
    GtkWidget      *only_recorded;
    // The map id of each row of `maps` and what it showed last.
    uint32_t        n_rows;
    uint32_t        row_ids[MAPPER_MAX_MAPS];
    uint64_t        row_hash[MAPPER_MAX_MAPS];
    // The skills (see MapperSkills.c).
    MapperSkillSnapshot *skills_snapshot;
    GtkListStore   *skills;
    GtkTreeModel   *skills_filter;
    GtkWidget      *skills_view;
    GtkWidget      *skills_search;
    GtkWidget      *skills_missing;
    GtkWidget      *skills_all;
    GtkWidget      *skills_summary;
    GtkWidget      *actions_title;
    GtkWidget      *actions_label;
    GtkListStore   *needs;
    GtkWidget      *needs_title;
    GtkWidget      *needs_view;
    // The needs as the list shows them (row i is shown_needs[i]).
    uint32_t        n_shown_needs;
    MapperNeed      shown_needs[MAPPER_MAX_NEEDS];
    // The need picked in the list or on the map. It's found again by its text
    // and position since the list is filled again while the player walks.
    bool            has_picked;
    MapperNeed      picked;
    // The map: the view, whether the user moved it (otherwise it follows the
    // needs and the player) and the map it was set for.
    GtkWidget      *map_area;
    MapperView      view;
    bool            view_moved;
    uint32_t        view_map;
    bool            shape_pending;
    bool            dragging;
    bool            dragged;
    double          drag_x;
    double          drag_y;
    MapperSnapshot *snapshot;
    uint64_t        version;
    // The map picked in the list or 0 to follow the current map.
    uint32_t        selected;
    // So the needs are only filled again when they change.
    uint64_t        needs_hash;
    bool            updating;
    guint           timer;
} MapperGui;

static MapperGui g_Gui;

static uint64_t Gui_Hash(uint64_t hash, const void *data, size_t len)
{
    const unsigned char *bytes = data;
    for (size_t idx = 0; idx < len; ++idx) {
        hash = (hash ^ bytes[idx]) * 1099511628211ull;
    }
    return hash;
}

static const char* Gui_Mark(bool ok)
{
    return ok ? GUI_CHECK : GUI_CROSS;
}

static void Gui_FormatAge(int64_t seconds, char *result, size_t size)
{
    if (seconds < 0) {
        snprintf(result, size, "never");
    } else if (seconds < 60) {
        snprintf(result, size, "%llds ago", (long long)seconds);
    } else if (seconds < 3600) {
        snprintf(result, size, "%lldm %llds ago", (long long)(seconds / 60), (long long)(seconds % 60));
    } else {
        snprintf(result, size, "%lldh %lldm ago", (long long)(seconds / 3600), (long long)(seconds / 60 % 60));
    }
}

static const MapperMapInfo* Gui_SelectedInfo(const MapperSnapshot *snap)
{
    uint32_t map_id = g_Gui.selected != 0 ? g_Gui.selected : snap->current_map;
    for (uint32_t idx = 0; idx < snap->n_maps; ++idx) {
        if (snap->maps[idx].map_id == map_id) {
            return &snap->maps[idx];
        }
    }
    return NULL;
}

// Selects the row of `map_id` or nothing for 0.
static void Gui_SelectRow(uint32_t map_id)
{
    GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(g_Gui.maps_view));
    GtkTreeIter iter;
    bool valid = gtk_tree_model_get_iter_first(g_Gui.maps_sort, &iter);
    while (map_id != 0 && valid) {
        guint id;
        gtk_tree_model_get(g_Gui.maps_sort, &iter, MAPS_COL_ID, &id, -1);
        if (id == map_id) {
            gtk_tree_selection_select_iter(selection, &iter);
            return;
        }
        valid = gtk_tree_model_iter_next(g_Gui.maps_sort, &iter);
    }
    gtk_tree_selection_unselect_all(selection);
}

static void Gui_SetRow(GtkTreeIter *iter, const MapperMapInfo *info)
{
    char name[160], agents[16] = "", needed[16] = "";
    snprintf(name, sizeof(name), "%u %s", (unsigned)info->map_id, info->name);
    const char *status = info->current ? "Here" : !info->known ? "Add to OpenTyria" : info->recorded ? "Recorded" : "";
    if (info->recorded) {
        snprintf(agents, sizeof(agents), "%u", info->agents);
        snprintf(needed, sizeof(needed), "%u", info->n_needs);
    }
    gtk_list_store_set(g_Gui.maps, iter,
        MAPS_COL_ID, (guint)info->map_id, MAPS_COL_MAP, name, MAPS_COL_STATUS, status,
        MAPS_COL_AGENTS, agents, MAPS_COL_NEEDED, needed,
        MAPS_COL_AGENTS_SORT, (guint)info->agents, MAPS_COL_NEEDED_SORT, (guint)info->n_needs,
        MAPS_COL_RECORDED, (gboolean)(info->recorded || !info->known),
        MAPS_COL_WEIGHT, info->current ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL, -1);
}

// Every known map. The rows are only rebuilt when a map is added (one that
// isn't in GmMaps.h). Otherwise the rows that changed are updated.
static void Gui_FillMaps(const MapperSnapshot *snap)
{
    bool same = snap->n_maps == g_Gui.n_rows;
    for (uint32_t idx = 0; same && idx < snap->n_maps; ++idx) {
        same = g_Gui.row_ids[idx] == snap->maps[idx].map_id;
    }
    g_Gui.updating = true;
    if (!same) {
        gtk_list_store_clear(g_Gui.maps);
        for (uint32_t idx = 0; idx < snap->n_maps; ++idx) {
            GtkTreeIter iter;
            gtk_list_store_append(g_Gui.maps, &iter);
            Gui_SetRow(&iter, &snap->maps[idx]);
            g_Gui.row_ids[idx] = snap->maps[idx].map_id;
            g_Gui.row_hash[idx] = 0;
        }
        g_Gui.n_rows = snap->n_maps;
        Gui_SelectRow(g_Gui.selected);
    }
    for (uint32_t idx = 0; idx < snap->n_maps; ++idx) {
        const MapperMapInfo *info = &snap->maps[idx];
        uint64_t hash = 14695981039346656037ull;
        hash = Gui_Hash(hash, &info->current, sizeof(info->current));
        hash = Gui_Hash(hash, &info->recorded, sizeof(info->recorded));
        hash = Gui_Hash(hash, &info->agents, sizeof(info->agents));
        hash = Gui_Hash(hash, &info->n_needs, sizeof(info->n_needs));
        hash = Gui_Hash(hash, info->name, strlen(info->name));
        if (hash == g_Gui.row_hash[idx]) {
            continue;
        }
        g_Gui.row_hash[idx] = hash;
        GtkTreeIter iter;
        if (gtk_tree_model_iter_nth_child(GTK_TREE_MODEL(g_Gui.maps), &iter, NULL, (gint)idx)) {
            Gui_SetRow(&iter, info);
        }
    }
    g_Gui.updating = false;
}

static bool Gui_SameNeed(const MapperNeed *left, const MapperNeed *right)
{
    return left->kind == right->kind && left->has_pos == right->has_pos && left->x == right->x &&
        left->y == right->y && strcmp(left->text, right->text) == 0;
}

// Selects the row of the picked need. A need that went away isn't picked
// anymore.
static void Gui_SelectPicked(bool scroll)
{
    GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(g_Gui.needs_view));
    g_Gui.updating = true;
    int row = -1;
    for (uint32_t idx = 0; g_Gui.has_picked && idx < g_Gui.n_shown_needs && row < 0; ++idx) {
        if (Gui_SameNeed(&g_Gui.shown_needs[idx], &g_Gui.picked)) {
            row = (int)idx;
        }
    }
    if (row >= 0) {
        GtkTreePath *path = gtk_tree_path_new_from_indices(row, -1);
        gtk_tree_selection_select_path(selection, path);
        if (scroll) {
            gtk_tree_view_scroll_to_cell(GTK_TREE_VIEW(g_Gui.needs_view), path, NULL, TRUE, 0.5f, 0.0f);
        }
        gtk_tree_path_free(path);
    } else {
        g_Gui.has_picked = false;
        gtk_tree_selection_unselect_all(selection);
    }
    g_Gui.updating = false;
}

static void Gui_FillNeeds(const MapperSnapshot *snap, const MapperMapInfo *info)
{
    uint32_t n_needs = info != NULL && snap->needs_map == info->map_id ? snap->n_needs : 0;
    uint64_t hash = 14695981039346656037ull;
    if (info != NULL) {
        hash = Gui_Hash(hash, &info->map_id, sizeof(info->map_id));
        hash = Gui_Hash(hash, &info->recorded, sizeof(info->recorded));
        hash = Gui_Hash(hash, &n_needs, sizeof(n_needs));
        for (uint32_t idx = 0; idx < n_needs; ++idx) {
            const MapperNeed *need = &snap->needs[idx];
            hash = Gui_Hash(hash, need->text, strlen(need->text));
            // Distances change while the player walks. Ten units are enough.
            int distance = need->distance < 0 ? -1 : (int)(need->distance / 10.0f);
            hash = Gui_Hash(hash, &distance, sizeof(distance));
            hash = Gui_Hash(hash, need->direction, strlen(need->direction));
        }
    }
    if (hash == g_Gui.needs_hash) {
        return;
    }
    g_Gui.needs_hash = hash;

    g_Gui.updating = true;
    gtk_list_store_clear(g_Gui.needs);
    g_Gui.n_shown_needs = n_needs;
    memcpy(g_Gui.shown_needs, snap->needs, n_needs * sizeof(snap->needs[0]));
    char title[200];
    if (info == NULL) {
        snprintf(title, sizeof(title), "<b>Still needed</b>");
    } else if (!info->recorded) {
        snprintf(title, sizeof(title), "<b>Still needed on map %u</b>: everything. Nothing was recorded there yet.", (unsigned)info->map_id);
    } else if (n_needs == 0) {
        snprintf(title, sizeof(title), "<b>Still needed on map %u</b>: nothing that the mapper knows of", (unsigned)info->map_id);
    } else {
        snprintf(title, sizeof(title), "<b>Still needed on map %u</b> (%u%s)", (unsigned)info->map_id,
            (unsigned)n_needs, n_needs == MAPPER_MAX_NEEDS ? " or more" : "");
    }
    gtk_label_set_markup(GTK_LABEL(g_Gui.needs_title), title);
    for (uint32_t idx = 0; idx < n_needs; ++idx) {
        const MapperNeed *need = &snap->needs[idx];
        char pos[64] = "", distance[32] = "";
        if (need->has_pos) {
            snprintf(pos, sizeof(pos), "%.0f, %.0f", (double)need->x, (double)need->y);
        }
        if (need->distance >= 0) {
            snprintf(distance, sizeof(distance), "%.0f", (double)need->distance);
        }
        GtkTreeIter iter;
        gtk_list_store_append(g_Gui.needs, &iter);
        gtk_list_store_set(g_Gui.needs, &iter,
            NEEDS_COL_KIND, Mapper_NeedKindName(need->kind), NEEDS_COL_TEXT, need->text,
            NEEDS_COL_POS, pos, NEEDS_COL_DISTANCE, distance, NEEDS_COL_DIRECTION, need->direction, -1);
    }
    g_Gui.updating = false;
    Gui_SelectPicked(false);
}

// The player's position and the last things it did. The ones that got
// something the map still needed are highlighted.
static void Gui_FillActions(const MapperSnapshot *snap)
{
    char title[256];
    if (snap->has_player_pos) {
        snprintf(title, sizeof(title), "<b>Recent actions</b>      You're at %.0f, %.0f%s", (double)snap->player_x,
            (double)snap->player_y, snap->player_pos_live ? "" : " (where you last walked to)");
    } else {
        snprintf(title, sizeof(title), "<b>Recent actions</b>");
    }
    gtk_label_set_markup(GTK_LABEL(g_Gui.actions_title), title);

    char text[MAPPER_MAX_ACTIONS * 512] = "";
    size_t len = 0;
    if (snap->n_actions == 0) {
        len += snprintf(text, sizeof(text), "<i>Nothing yet. Talk to NPCs and pick dialog choices.</i>");
    }
    for (uint32_t idx = 0; idx < snap->n_actions && len < sizeof(text); ++idx) {
        const MapperAction *action = &snap->actions[idx];
        char age[64];
        Gui_FormatAge(action->seconds_ago, age, sizeof(age));
        gchar *escaped = g_markup_escape_text(action->text, -1);
        if (action->needed) {
            len += snprintf(text + len, sizeof(text) - len,
                "%s<span background=\"#C8F2C2\" foreground=\"#14501A\"><b> " GUI_CHECK " %s (needed) </b></span>  <small>%s</small>",
                idx ? "\n" : "", escaped, age);
        } else {
            len += snprintf(text + len, sizeof(text) - len, "%s    %s  <small>%s</small>", idx ? "\n" : "", escaped, age);
        }
        g_free(escaped);
    }
    gtk_label_set_markup(GTK_LABEL(g_Gui.actions_label), text);
}

// Every skill with what was recorded of it. The list is only filled again
// when it changed.
static void Gui_FillSkills(void)
{
    MapperSkillSnapshot *snap = g_Gui.skills_snapshot;
    if (!Mapper_GetSkills(snap)) {
        return;
    }
    if (snap->error[0] != 0) {
        gtk_label_set_text(GTK_LABEL(g_Gui.skills_summary), snap->error);
    }
    uint32_t counts[MapperSkill_PlayerUsed + 1] = {0};
    uint32_t total = 0;
    g_Gui.updating = true;
    gtk_list_store_clear(g_Gui.skills);
    for (uint32_t idx = 0; idx < snap->n_skills; ++idx) {
        const MapperSkillInfo *info = &snap->skills[idx];
        bool player_skill = Mapper_IsPlayerSkill(info);
        if (player_skill) {
            ++total;
            ++counts[info->status];
        }
        char name[96];
        snprintf(name, sizeof(name), "%u %s", (unsigned)info->skill_id, info->name);
        GtkTreeIter iter;
        gtk_list_store_append(g_Gui.skills, &iter);
        gtk_list_store_set(g_Gui.skills, &iter,
            SKILLS_COL_ID, (guint)info->skill_id, SKILLS_COL_NAME, name,
            SKILLS_COL_PROFESSION, Mapper_ProfessionName(info->profession),
            SKILLS_COL_TYPE, Mapper_SkillTypeName(info->type),
            SKILLS_COL_STATUS, Mapper_SkillStatusName(info->status), SKILLS_COL_STATUS_SORT, (guint)info->status,
            SKILLS_COL_PLAYER, (guint)info->player_uses, SKILLS_COL_NPCS, (guint)info->npc_uses,
            SKILLS_COL_EFFECTS, (guint)info->effects, SKILLS_COL_MAPS, (guint)info->maps,
            SKILLS_COL_PLAYER_SKILL, (gboolean)player_skill, -1);
    }
    g_Gui.updating = false;
    if (snap->error[0] == 0) {
        char text[512];
        snprintf(text, sizeof(text),
            "%u of the %u skills of the professions were used by the player. %u were only used by an NPC, "
            "%u only had their effect on the player and %u were refused. A use by the player records the messages "
            "OpenTyria needs to send for it.",
            counts[MapperSkill_PlayerUsed], total, counts[MapperSkill_NpcUsed], counts[MapperSkill_EffectSeen],
            counts[MapperSkill_Refused]);
        gtk_label_set_text(GTK_LABEL(g_Gui.skills_summary), text);
    }
}

static void Gui_Refresh(bool force)
{
    Gui_FillSkills();
    MapperSnapshot *snap = g_Gui.snapshot;
    Mapper_GetSnapshot(snap, g_Gui.selected);
    if (!force && snap->version == g_Gui.version) {
        return;
    }
    g_Gui.version = snap->version;

    char text[3072];
    char *escaped = g_markup_escape_text(snap->tracer_text, -1);
    snprintf(text, sizeof(text), "<b>%s</b>  %s", Mapper_TracerStateName(snap->tracer), escaped);
    g_free(escaped);
    gtk_label_set_markup(GTK_LABEL(g_Gui.tracer_label), text);
    gtk_widget_set_sensitive(g_Gui.detach, snap->tracer == MapperTracer_Attached || snap->tracer == MapperTracer_Starting);
    if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(g_Gui.auto_attach)) != snap->auto_attach) {
        g_Gui.updating = true;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g_Gui.auto_attach), snap->auto_attach);
        g_Gui.updating = false;
    }
    gtk_label_set_text(GTK_LABEL(g_Gui.activity_label), snap->activity);

    Gui_FillMaps(snap);
    const MapperMapInfo *info = Gui_SelectedInfo(snap);
    if (info == NULL) {
        gtk_label_set_markup(GTK_LABEL(g_Gui.map_label), snap->loading ? "<big><b>Loading a map...</b></big>" : "<big><b>No map yet</b></big>");
        gtk_label_set_text(GTK_LABEL(g_Gui.stats_label), "Enter a map with the mapper attached to record it.");
        gtk_label_set_text(GTK_LABEL(g_Gui.saved_label), "");
        gtk_label_set_text(GTK_LABEL(g_Gui.error_label), "");
        gtk_widget_hide(g_Gui.error_label);
    } else {
        escaped = g_markup_escape_text(info->name, -1);
        snprintf(text, sizeof(text), "<big><b>%u %s</b></big>%s%s", (unsigned)info->map_id, escaped,
            info->current ? "  (you're here)" : "", info->known ? "" : "  (not in GmMaps.h)");
        g_free(escaped);
        gtk_label_set_markup(GTK_LABEL(g_Gui.map_label), text);

        snprintf(text, sizeof(text),
            "NPC types %u   NPCs and gadgets %u   Gadget models %u   Items %u   Map objects %u\n"
            "Instance manifest %s   Spawn point %s   Visits %u\n"
            "Merchants %u (%u with stock)   Dialogs %u from %u NPC%s   Quest givers %u   Cinematics %u\n"
            "Quests %u   Skills used %u   NPCs that walked or fought %u (%u fought, %u deaths, %u drops)   Spawned %u   "
            "Spawn points %u   Exits %u   Map object changes %u   Gadgets used %u",
            info->npc_types, info->agents, info->gadget_models, info->items, info->map_objects,
            Gui_Mark(info->has_instance_manifest), Gui_Mark(info->has_spawn_point), info->visits,
            info->merchants, info->merchants_with_stock, info->dialogs, info->dialog_npcs,
            info->dialog_npcs == 1 ? "" : "s", info->quest_givers, info->cinematics,
            info->quests, info->skills, info->mobs, info->engaged, info->deaths, info->drops, info->spawned,
            info->spawn_points, info->exits, info->object_changes, info->gadgets_used);
        if (!info->recorded) {
            snprintf(text, sizeof(text), "Nothing was recorded on this map yet. Travel there with the mapper attached.");
        }
        gtk_label_set_text(GTK_LABEL(g_Gui.stats_label), text);

        char saved[64], found[64];
        Gui_FormatAge(info->seconds_since_save, saved, sizeof(saved));
        Gui_FormatAge(info->seconds_since_new, found, sizeof(found));
        snprintf(text, sizeof(text), "Saved %s   Something new found %s   Saved every %d s while there's something new\nFiles: %s%s%s",
            saved, found, MAPPER_SAVE_INTERVAL_MS / 1000, snap->output_dir,
            snap->trace_path[0] ? "   Trace: " : "", snap->trace_path);
        gtk_label_set_text(GTK_LABEL(g_Gui.saved_label), text);
        gtk_label_set_text(GTK_LABEL(g_Gui.error_label), info->error);
        gtk_widget_set_visible(g_Gui.error_label, info->error[0] != 0);
    }
    Gui_FillActions(snap);
    Gui_FillNeeds(snap, info);
    gtk_widget_queue_draw(g_Gui.map_area);
}

// ---------------------------------------------------------------------------
// The map

static void Gui_SetColor(cairo_t *cr, uint32_t rgb, double alpha)
{
    cairo_set_source_rgba(cr, ((rgb >> 16) & 0xFF) / 255.0, ((rgb >> 8) & 0xFF) / 255.0, (rgb & 0xFF) / 255.0, alpha);
}

static void Gui_MapText(cairo_t *cr, double x, double y, const char *text, uint32_t rgb)
{
    Gui_SetColor(cr, rgb, 1.0);
    cairo_move_to(cr, x, y);
    cairo_show_text(cr, text);
}

static void Gui_DrawDot(cairo_t *cr, double x, double y, double radius, uint32_t rgb)
{
    cairo_arc(cr, x, y, radius, 0, 2 * G_PI);
    Gui_SetColor(cr, rgb, 1.0);
    cairo_fill_preserve(cr);
    Gui_SetColor(cr, 0x101317, 1.0);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
}

static gboolean Gui_OnMapDraw(GtkWidget *widget, cairo_t *cr, gpointer data)
{
    (void)data;
    const MapperSnapshot *snap = g_Gui.snapshot;
    const MapperMapInfo *info = Gui_SelectedInfo(snap);
    float width = (float)gtk_widget_get_allocated_width(widget);
    float height = (float)gtk_widget_get_allocated_height(widget);
    Gui_SetColor(cr, 0x1E2227, 1.0);
    cairo_paint(cr);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 11.0);
    if (info == NULL) {
        Gui_MapText(cr, 10, 20, "No map yet", 0xC8CDD3);
        return FALSE;
    }

    const MapperShape *shape = Mapper_GetShape(info->map_file_id);
    g_Gui.shape_pending = info->map_file_id != 0 && shape == NULL;
    if (g_Gui.view_map != info->map_id) {
        g_Gui.view_map = info->map_id;
        g_Gui.view_moved = false;
    }
    if (!g_Gui.view_moved) {
        Mapper_FitView(snap, info, shape, width, height, &g_Gui.view);
    }
    const MapperView *view = &g_Gui.view;

    // One path for every trapezoid so their shared edges don't show.
    if (shape != NULL) {
        for (uint32_t idx = 0; idx < shape->n_traps; ++idx) {
            const MapperTrap *trap = &shape->traps[idx];
            float x, y;
            MapperView_ToScreen(view, width, height, trap->xtl, trap->yt, &x, &y);
            cairo_move_to(cr, x, y);
            MapperView_ToScreen(view, width, height, trap->xtr, trap->yt, &x, &y);
            cairo_line_to(cr, x, y);
            MapperView_ToScreen(view, width, height, trap->xbr, trap->yb, &x, &y);
            cairo_line_to(cr, x, y);
            MapperView_ToScreen(view, width, height, trap->xbl, trap->yb, &x, &y);
            cairo_line_to(cr, x, y);
            cairo_close_path(cr);
        }
        cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
        Gui_SetColor(cr, 0x55606E, 1.0);
        cairo_fill(cr);
    }

    // The needs with the picked one ringed.
    bool kinds[MAPPER_NEED_KINDS] = {0};
    uint32_t n_needs = snap->needs_map == info->map_id ? snap->n_needs : 0;
    for (uint32_t idx = 0; idx < n_needs; ++idx) {
        const MapperNeed *need = &snap->needs[idx];
        if (!need->has_pos) {
            continue;
        }
        float x, y;
        MapperView_ToScreen(view, width, height, need->x, need->y, &x, &y);
        Gui_DrawDot(cr, x, y, 4.0, Mapper_NeedKindColor(need->kind));
        kinds[need->kind] = true;
        if (g_Gui.has_picked && Gui_SameNeed(need, &g_Gui.picked)) {
            cairo_arc(cr, x, y, 9.0, 0, 2 * G_PI);
            Gui_SetColor(cr, 0xFFFFFF, 1.0);
            cairo_set_line_width(cr, 2.0);
            cairo_stroke(cr);
        }
    }
    if (info->current && snap->has_player_pos) {
        float x, y;
        MapperView_ToScreen(view, width, height, snap->player_x, snap->player_y, &x, &y);
        cairo_arc(cr, x, y, 6.0, 0, 2 * G_PI);
        Gui_SetColor(cr, 0xE53935, 1.0);
        cairo_fill_preserve(cr);
        Gui_SetColor(cr, 0xFFFFFF, 1.0);
        cairo_set_line_width(cr, 2.0);
        cairo_stroke(cr);
    }

    // North: an arrow with an N under it.
    double nx = width - 16;
    cairo_move_to(cr, nx, 6);
    cairo_line_to(cr, nx + 5, 15);
    cairo_line_to(cr, nx - 5, 15);
    cairo_close_path(cr);
    Gui_SetColor(cr, 0xE6E9ED, 1.0);
    cairo_fill(cr);
    Gui_MapText(cr, nx - 4, 28, "N", 0xE6E9ED);

    // The legend of the kinds shown and you on a dark box.
    int n_legend = info->current && snap->has_player_pos ? 1 : 0;
    for (int kind = 0; kind < MAPPER_NEED_KINDS; ++kind) {
        n_legend += kinds[kind] ? 1 : 0;
    }
    if (n_legend != 0) {
        cairo_rectangle(cr, 4, 4, 100, n_legend * 16 + 6);
        Gui_SetColor(cr, 0x1E2227, 0.8);
        cairo_fill(cr);
    }
    double y = 16;
    if (info->current && snap->has_player_pos) {
        Gui_DrawDot(cr, 14, y - 4, 4.0, 0xE53935);
        Gui_MapText(cr, 24, y, "You", 0xE6E9ED);
        y += 16;
    }
    for (int kind = 0; kind < MAPPER_NEED_KINDS; ++kind) {
        if (kinds[kind]) {
            Gui_DrawDot(cr, 14, y - 4, 4.0, Mapper_NeedKindColor((MapperNeedKind)kind));
            Gui_MapText(cr, 24, y, Mapper_NeedKindName((MapperNeedKind)kind), 0xE6E9ED);
            y += 16;
        }
    }
    if (info->map_file_id == 0) {
        Gui_MapText(cr, 10, height - 10, "The map file isn't known yet. Enter the map.", 0xC8CDD3);
    } else if (shape == NULL) {
        Gui_MapText(cr, 10, height - 10, "Reading the map from Gw.dat...", 0xC8CDD3);
    } else if (shape->error[0] != 0) {
        Gui_MapText(cr, 10, height - 10, shape->error, 0xF28B82);
    } else {
        Gui_MapText(cr, 10, height - 10, g_Gui.view_moved ? "Double-click to fit" : "Wheel to zoom, drag to move", 0x8A929C);
    }
    return FALSE;
}

static gboolean Gui_OnMapScroll(GtkWidget *widget, GdkEventScroll *event, gpointer data)
{
    (void)data;
    double factor = 1.0;
    if (event->direction == GDK_SCROLL_UP) {
        factor = 1.25;
    } else if (event->direction == GDK_SCROLL_DOWN) {
        factor = 0.8;
    } else if (event->direction == GDK_SCROLL_SMOOTH) {
        factor = pow(1.25, -event->delta_y);
    }
    if (factor != 1.0) {
        g_Gui.view_moved = true;
        MapperView_Zoom(&g_Gui.view, (float)gtk_widget_get_allocated_width(widget),
            (float)gtk_widget_get_allocated_height(widget), (float)event->x, (float)event->y, (float)factor);
        gtk_widget_queue_draw(widget);
    }
    return TRUE;
}

static gboolean Gui_OnMapPress(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
    (void)data;
    if (event->button != 1) {
        return FALSE;
    }
    if (event->type == GDK_2BUTTON_PRESS) {
        // Follows the needs and the player again.
        g_Gui.view_moved = false;
        g_Gui.dragging = false;
        gtk_widget_queue_draw(widget);
        return TRUE;
    }
    g_Gui.dragging = true;
    g_Gui.dragged = false;
    g_Gui.drag_x = event->x;
    g_Gui.drag_y = event->y;
    return TRUE;
}

static gboolean Gui_OnMapMotion(GtkWidget *widget, GdkEventMotion *event, gpointer data)
{
    (void)data;
    if (!g_Gui.dragging) {
        return FALSE;
    }
    double dx = event->x - g_Gui.drag_x, dy = event->y - g_Gui.drag_y;
    if (!g_Gui.dragged && dx * dx + dy * dy < 9.0) {
        return TRUE;
    }
    float north = MAPPER_NORTH_IS_POSITIVE_Y ? 1.0f : -1.0f;
    g_Gui.dragged = true;
    g_Gui.view_moved = true;
    g_Gui.view.center_x -= (float)dx / g_Gui.view.scale;
    g_Gui.view.center_y += north * (float)dy / g_Gui.view.scale;
    g_Gui.drag_x = event->x;
    g_Gui.drag_y = event->y;
    gtk_widget_queue_draw(widget);
    return TRUE;
}

static gboolean Gui_OnMapRelease(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
    (void)data;
    if (event->button != 1 || !g_Gui.dragging) {
        return FALSE;
    }
    g_Gui.dragging = false;
    if (!g_Gui.dragged) {
        // A click picks the dot under it in the list.
        const MapperSnapshot *snap = g_Gui.snapshot;
        int idx = Mapper_NeedAt(snap, &g_Gui.view, (float)gtk_widget_get_allocated_width(widget),
            (float)gtk_widget_get_allocated_height(widget), (float)event->x, (float)event->y, GUI_PICK_RADIUS);
        if (idx >= 0 && snap->needs_map == g_Gui.view_map) {
            g_Gui.has_picked = true;
            g_Gui.picked = snap->needs[idx];
            Gui_SelectPicked(true);
        }
        gtk_widget_queue_draw(widget);
    }
    return TRUE;
}

static void Gui_OnNeedSelected(GtkTreeSelection *selection, gpointer data)
{
    (void)data;
    if (g_Gui.updating) {
        return;
    }
    GtkTreeModel *model;
    GtkTreeIter iter;
    g_Gui.has_picked = false;
    if (gtk_tree_selection_get_selected(selection, &model, &iter)) {
        GtkTreePath *path = gtk_tree_model_get_path(model, &iter);
        int row = gtk_tree_path_get_indices(path)[0];
        gtk_tree_path_free(path);
        if (row >= 0 && (uint32_t)row < g_Gui.n_shown_needs) {
            g_Gui.has_picked = true;
            g_Gui.picked = g_Gui.shown_needs[row];
        }
    }
    gtk_widget_queue_draw(g_Gui.map_area);
}

static gboolean Gui_OnTimer(gpointer data)
{
    (void)data;
    Gui_Refresh(false);
    if (g_Gui.shape_pending) {
        gtk_widget_queue_draw(g_Gui.map_area);
    }
    return G_SOURCE_CONTINUE;
}

static void Gui_OnAutoAttach(GtkToggleButton *button, gpointer data)
{
    (void)data;
    if (!g_Gui.updating) {
        Mapper_SetAutoAttach(gtk_toggle_button_get_active(button));
    }
}

static void Gui_OnDetach(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    // Detaching for good turns attaching off, otherwise it attaches again.
    Mapper_SetAutoAttach(false);
    Mapper_Detach();
}

static void Gui_OnSave(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    Mapper_SaveNow();
}

static void Gui_OnOpenFolder(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    char uri[2100];
    snprintf(uri, sizeof(uri), "file://%s", g_Gui.snapshot->output_dir);
    GError *error = NULL;
    if (!gtk_show_uri_on_window(GTK_WINDOW(g_Gui.window), uri, GDK_CURRENT_TIME, &error)) {
        g_clear_error(&error);
        Mapper_OpenOutputDir();
    }
}

static void Gui_OnFollow(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    g_Gui.selected = 0;
    g_Gui.updating = true;
    Gui_SelectRow(g_Gui.snapshot->current_map);
    g_Gui.updating = false;
    Gui_Refresh(true);
}

static void Gui_OnMapSelected(GtkTreeSelection *selection, gpointer data)
{
    (void)data;
    if (g_Gui.updating) {
        return;
    }
    GtkTreeModel *model;
    GtkTreeIter iter;
    if (gtk_tree_selection_get_selected(selection, &model, &iter)) {
        guint map_id;
        gtk_tree_model_get(model, &iter, MAPS_COL_ID, &map_id, -1);
        g_Gui.selected = map_id == g_Gui.snapshot->current_map ? 0 : map_id;
    }
    Gui_Refresh(true);
}

static gboolean Gui_MapVisible(GtkTreeModel *model, GtkTreeIter *iter, gpointer data)
{
    (void)data;
    gboolean recorded;
    guint map_id;
    gchar *name;
    gtk_tree_model_get(model, iter, MAPS_COL_ID, &map_id, MAPS_COL_MAP, &name, MAPS_COL_RECORDED, &recorded, -1);
    bool visible = name != NULL;
    if (visible && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(g_Gui.only_recorded))) {
        visible = recorded || map_id == g_Gui.snapshot->current_map;
    }
    const char *search = gtk_entry_get_text(GTK_ENTRY(g_Gui.search));
    if (visible && search[0] != 0) {
        gchar *haystack = g_utf8_casefold(name, -1);
        gchar *needle = g_utf8_casefold(search, -1);
        visible = strstr(haystack, needle) != NULL;
        g_free(haystack);
        g_free(needle);
    }
    g_free(name);
    return visible;
}

static void Gui_OnFilterChanged(GtkWidget *widget, gpointer data)
{
    (void)widget;
    (void)data;
    g_Gui.updating = true;
    gtk_tree_model_filter_refilter(GTK_TREE_MODEL_FILTER(g_Gui.maps_filter));
    Gui_SelectRow(g_Gui.selected);
    g_Gui.updating = false;
}

static gboolean Gui_SkillVisible(GtkTreeModel *model, GtkTreeIter *iter, gpointer data)
{
    (void)data;
    gchar *name;
    guint status;
    gboolean player_skill;
    gtk_tree_model_get(model, iter, SKILLS_COL_NAME, &name, SKILLS_COL_STATUS_SORT, &status,
        SKILLS_COL_PLAYER_SKILL, &player_skill, -1);
    bool visible = name != NULL;
    if (visible && !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(g_Gui.skills_all))) {
        visible = player_skill;
    }
    if (visible && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(g_Gui.skills_missing))) {
        visible = status != MapperSkill_PlayerUsed;
    }
    const char *search = gtk_entry_get_text(GTK_ENTRY(g_Gui.skills_search));
    if (visible && search[0] != 0) {
        gchar *haystack = g_utf8_casefold(name, -1);
        gchar *needle = g_utf8_casefold(search, -1);
        visible = strstr(haystack, needle) != NULL;
        g_free(haystack);
        g_free(needle);
    }
    g_free(name);
    return visible;
}

static void Gui_OnSkillFilterChanged(GtkWidget *widget, gpointer data)
{
    (void)widget;
    (void)data;
    gtk_tree_model_filter_refilter(GTK_TREE_MODEL_FILTER(g_Gui.skills_filter));
}

static GtkWidget* Gui_Label(const char *text, bool wrap)
{
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
    gtk_label_set_selectable(GTK_LABEL(label), TRUE);
    if (wrap) {
        gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    }
    return label;
}

static GtkTreeViewColumn* Gui_Column(GtkWidget *view, const char *title, int column, bool expand)
{
    GtkCellRenderer *renderer = gtk_cell_renderer_text_new();
    GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(title, renderer, "text", column, NULL);
    if (view == g_Gui.maps_view) {
        gtk_tree_view_column_add_attribute(col, renderer, "weight", MAPS_COL_WEIGHT);
    }
    gtk_tree_view_column_set_resizable(col, TRUE);
    gtk_tree_view_column_set_expand(col, expand);
    if (expand) {
        g_object_set(renderer, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
    }
    gtk_tree_view_append_column(GTK_TREE_VIEW(view), col);
    return col;
}

static GtkWidget* Gui_Scrolled(GtkWidget *child)
{
    GtkWidget *scrolled = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scrolled), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(scrolled), child);
    return scrolled;
}

static GtkWidget* Gui_Build(void)
{
    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(content), 12);

    // Tracer
    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    g_Gui.tracer_label = Gui_Label("", true);
    gtk_widget_set_hexpand(g_Gui.tracer_label, TRUE);
    gtk_box_pack_start(GTK_BOX(top), g_Gui.tracer_label, TRUE, TRUE, 0);
    g_Gui.auto_attach = gtk_check_button_new_with_label("Attach to Gw.exe automatically");
    g_signal_connect(g_Gui.auto_attach, "toggled", G_CALLBACK(Gui_OnAutoAttach), NULL);
    gtk_box_pack_start(GTK_BOX(top), g_Gui.auto_attach, FALSE, FALSE, 0);
    g_Gui.detach = gtk_button_new_with_label("Detach");
    gtk_widget_set_tooltip_text(g_Gui.detach, "Stop recording and leave the client alone. Attaching automatically is turned off.");
    g_signal_connect(g_Gui.detach, "clicked", G_CALLBACK(Gui_OnDetach), NULL);
    gtk_box_pack_start(GTK_BOX(top), g_Gui.detach, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(content), top, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(content), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);

    // The map and its progress
    GtkWidget *map_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    g_Gui.map_label = Gui_Label("", false);
    gtk_box_pack_start(GTK_BOX(map_row), g_Gui.map_label, TRUE, TRUE, 0);
    GtkWidget *follow = gtk_button_new_with_label("Show the current map");
    g_signal_connect(follow, "clicked", G_CALLBACK(Gui_OnFollow), NULL);
    gtk_box_pack_start(GTK_BOX(map_row), follow, FALSE, FALSE, 0);
    GtkWidget *save = gtk_button_new_with_label("Save now");
    g_signal_connect(save, "clicked", G_CALLBACK(Gui_OnSave), NULL);
    gtk_box_pack_start(GTK_BOX(map_row), save, FALSE, FALSE, 0);
    GtkWidget *open = gtk_button_new_with_label("Open folder");
    gtk_widget_set_tooltip_text(open, "The manifests, the NPC files and the traces of every map");
    g_signal_connect(open, "clicked", G_CALLBACK(Gui_OnOpenFolder), NULL);
    gtk_box_pack_start(GTK_BOX(map_row), open, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(content), map_row, FALSE, FALSE, 0);

    g_Gui.activity_label = Gui_Label("", false);
    gtk_box_pack_start(GTK_BOX(content), g_Gui.activity_label, FALSE, FALSE, 0);
    g_Gui.stats_label = Gui_Label("", false);
    gtk_box_pack_start(GTK_BOX(content), g_Gui.stats_label, FALSE, FALSE, 0);
    g_Gui.saved_label = Gui_Label("", false);
    gtk_box_pack_start(GTK_BOX(content), g_Gui.saved_label, FALSE, FALSE, 0);
    g_Gui.error_label = Gui_Label("", true);
    gtk_box_pack_start(GTK_BOX(content), g_Gui.error_label, FALSE, FALSE, 0);

    // The maps and what's still needed
    GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_vexpand(paned, TRUE);

    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_set_border_width(GTK_CONTAINER(left), 4);
    GtkWidget *filter_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    g_Gui.search = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(g_Gui.search), "Map id or name");
    g_signal_connect(g_Gui.search, "search-changed", G_CALLBACK(Gui_OnFilterChanged), NULL);
    gtk_box_pack_start(GTK_BOX(filter_row), g_Gui.search, TRUE, TRUE, 0);
    g_Gui.only_recorded = gtk_check_button_new_with_label("Recorded only");
    g_signal_connect(g_Gui.only_recorded, "toggled", G_CALLBACK(Gui_OnFilterChanged), NULL);
    gtk_box_pack_start(GTK_BOX(filter_row), g_Gui.only_recorded, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(left), filter_row, FALSE, FALSE, 0);

    g_Gui.maps = gtk_list_store_new(MAPS_COL_COUNT, G_TYPE_UINT, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING,
        G_TYPE_STRING, G_TYPE_UINT, G_TYPE_UINT, G_TYPE_BOOLEAN, G_TYPE_INT);
    g_Gui.maps_filter = gtk_tree_model_filter_new(GTK_TREE_MODEL(g_Gui.maps), NULL);
    gtk_tree_model_filter_set_visible_func(GTK_TREE_MODEL_FILTER(g_Gui.maps_filter), Gui_MapVisible, NULL, NULL);
    g_Gui.maps_sort = gtk_tree_model_sort_new_with_model(g_Gui.maps_filter);
    g_Gui.maps_view = gtk_tree_view_new_with_model(g_Gui.maps_sort);
    gtk_tree_view_column_set_sort_column_id(Gui_Column(g_Gui.maps_view, "Map", MAPS_COL_MAP, true), MAPS_COL_ID);
    gtk_tree_view_column_set_sort_column_id(Gui_Column(g_Gui.maps_view, "Status", MAPS_COL_STATUS, false), MAPS_COL_STATUS);
    gtk_tree_view_column_set_sort_column_id(Gui_Column(g_Gui.maps_view, "Agents", MAPS_COL_AGENTS, false), MAPS_COL_AGENTS_SORT);
    gtk_tree_view_column_set_sort_column_id(Gui_Column(g_Gui.maps_view, "Needed", MAPS_COL_NEEDED, false), MAPS_COL_NEEDED_SORT);
    gtk_tree_view_set_search_column(GTK_TREE_VIEW(g_Gui.maps_view), MAPS_COL_MAP);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(g_Gui.maps_view)), "changed", G_CALLBACK(Gui_OnMapSelected), NULL);
    gtk_box_pack_start(GTK_BOX(left), Gui_Scrolled(g_Gui.maps_view), TRUE, TRUE, 0);

    // The skills
    GtkWidget *skills_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_set_border_width(GTK_CONTAINER(skills_page), 4);
    g_Gui.skills_summary = Gui_Label("Reading the skills of Gw.exe...", true);
    gtk_box_pack_start(GTK_BOX(skills_page), g_Gui.skills_summary, FALSE, FALSE, 0);
    GtkWidget *skills_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    g_Gui.skills_search = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(g_Gui.skills_search), "Skill id or name");
    g_signal_connect(g_Gui.skills_search, "search-changed", G_CALLBACK(Gui_OnSkillFilterChanged), NULL);
    gtk_box_pack_start(GTK_BOX(skills_row), g_Gui.skills_search, TRUE, TRUE, 0);
    g_Gui.skills_missing = gtk_check_button_new_with_label("Not used by the player yet");
    g_signal_connect(g_Gui.skills_missing, "toggled", G_CALLBACK(Gui_OnSkillFilterChanged), NULL);
    gtk_box_pack_start(GTK_BOX(skills_row), g_Gui.skills_missing, FALSE, FALSE, 0);
    g_Gui.skills_all = gtk_check_button_new_with_label("All skills");
    gtk_widget_set_tooltip_text(g_Gui.skills_all, "Also the skills without a profession (monsters, environment) and the PvP copies");
    g_signal_connect(g_Gui.skills_all, "toggled", G_CALLBACK(Gui_OnSkillFilterChanged), NULL);
    gtk_box_pack_start(GTK_BOX(skills_row), g_Gui.skills_all, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(skills_page), skills_row, FALSE, FALSE, 0);
    g_Gui.skills = gtk_list_store_new(SKILLS_COL_COUNT, G_TYPE_UINT, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING,
        G_TYPE_STRING, G_TYPE_UINT, G_TYPE_UINT, G_TYPE_UINT, G_TYPE_UINT, G_TYPE_UINT, G_TYPE_BOOLEAN);
    g_Gui.skills_filter = gtk_tree_model_filter_new(GTK_TREE_MODEL(g_Gui.skills), NULL);
    gtk_tree_model_filter_set_visible_func(GTK_TREE_MODEL_FILTER(g_Gui.skills_filter), Gui_SkillVisible, NULL, NULL);
    GtkTreeModel *skills_sort = gtk_tree_model_sort_new_with_model(g_Gui.skills_filter);
    g_Gui.skills_view = gtk_tree_view_new_with_model(skills_sort);
    GtkWidget *sv = g_Gui.skills_view;
    gtk_tree_view_column_set_sort_column_id(Gui_Column(sv, "Skill", SKILLS_COL_NAME, true), SKILLS_COL_ID);
    gtk_tree_view_column_set_sort_column_id(Gui_Column(sv, "Profession", SKILLS_COL_PROFESSION, false), SKILLS_COL_PROFESSION);
    gtk_tree_view_column_set_sort_column_id(Gui_Column(sv, "Type", SKILLS_COL_TYPE, false), SKILLS_COL_TYPE);
    gtk_tree_view_column_set_sort_column_id(Gui_Column(sv, "Status", SKILLS_COL_STATUS, false), SKILLS_COL_STATUS_SORT);
    gtk_tree_view_column_set_sort_column_id(Gui_Column(sv, "Player", SKILLS_COL_PLAYER, false), SKILLS_COL_PLAYER);
    gtk_tree_view_column_set_sort_column_id(Gui_Column(sv, "NPCs", SKILLS_COL_NPCS, false), SKILLS_COL_NPCS);
    gtk_tree_view_column_set_sort_column_id(Gui_Column(sv, "Effects", SKILLS_COL_EFFECTS, false), SKILLS_COL_EFFECTS);
    gtk_tree_view_column_set_sort_column_id(Gui_Column(sv, "Maps", SKILLS_COL_MAPS, false), SKILLS_COL_MAPS);
    gtk_tree_view_set_search_column(GTK_TREE_VIEW(sv), SKILLS_COL_NAME);
    gtk_box_pack_start(GTK_BOX(skills_page), Gui_Scrolled(sv), TRUE, TRUE, 0);

    GtkWidget *notebook = gtk_notebook_new();
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), left, gtk_label_new("Maps"));
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), skills_page, gtk_label_new("Skills"));
    gtk_widget_set_size_request(notebook, 420, -1);
    gtk_paned_pack1(GTK_PANED(paned), notebook, FALSE, FALSE);

    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    g_Gui.actions_title = Gui_Label("", false);
    gtk_box_pack_start(GTK_BOX(right), g_Gui.actions_title, FALSE, FALSE, 0);
    g_Gui.actions_label = Gui_Label("", false);
    gtk_label_set_ellipsize(GTK_LABEL(g_Gui.actions_label), PANGO_ELLIPSIZE_END);
    gtk_label_set_lines(GTK_LABEL(g_Gui.actions_label), MAPPER_MAX_ACTIONS);
    gtk_widget_set_margin_bottom(g_Gui.actions_label, 8);
    gtk_box_pack_start(GTK_BOX(right), g_Gui.actions_label, FALSE, FALSE, 0);
    g_Gui.needs_title = Gui_Label("", false);
    gtk_box_pack_start(GTK_BOX(right), g_Gui.needs_title, FALSE, FALSE, 0);
    g_Gui.needs = gtk_list_store_new(NEEDS_COL_COUNT, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    GtkWidget *needs_view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(g_Gui.needs));
    g_Gui.needs_view = needs_view;
    Gui_Column(needs_view, "Kind", NEEDS_COL_KIND, false);
    Gui_Column(needs_view, "What", NEEDS_COL_TEXT, true);
    Gui_Column(needs_view, "Position", NEEDS_COL_POS, false);
    Gui_Column(needs_view, "Distance", NEEDS_COL_DISTANCE, false);
    Gui_Column(needs_view, "Direction", NEEDS_COL_DIRECTION, false);
    gtk_tree_view_set_tooltip_column(GTK_TREE_VIEW(needs_view), NEEDS_COL_TEXT);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(needs_view)), "changed", G_CALLBACK(Gui_OnNeedSelected), NULL);

    // The needs next to the map.
    GtkWidget *needs_paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_pack1(GTK_PANED(needs_paned), Gui_Scrolled(needs_view), TRUE, FALSE);
    g_Gui.map_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(g_Gui.map_area, 340, 240);
    gtk_widget_add_events(g_Gui.map_area, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
        GDK_POINTER_MOTION_MASK | GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    gtk_widget_set_tooltip_text(g_Gui.map_area, "Click a dot to find it in the list");
    g_signal_connect(g_Gui.map_area, "draw", G_CALLBACK(Gui_OnMapDraw), NULL);
    g_signal_connect(g_Gui.map_area, "scroll-event", G_CALLBACK(Gui_OnMapScroll), NULL);
    g_signal_connect(g_Gui.map_area, "button-press-event", G_CALLBACK(Gui_OnMapPress), NULL);
    g_signal_connect(g_Gui.map_area, "motion-notify-event", G_CALLBACK(Gui_OnMapMotion), NULL);
    g_signal_connect(g_Gui.map_area, "button-release-event", G_CALLBACK(Gui_OnMapRelease), NULL);
    GtkWidget *map_frame = gtk_frame_new(NULL);
    gtk_container_add(GTK_CONTAINER(map_frame), g_Gui.map_area);
    gtk_paned_pack2(GTK_PANED(needs_paned), map_frame, FALSE, FALSE);
    gtk_box_pack_start(GTK_BOX(right), needs_paned, TRUE, TRUE, 0);
    gtk_paned_pack2(GTK_PANED(paned), right, TRUE, FALSE);
    gtk_box_pack_start(GTK_BOX(content), paned, TRUE, TRUE, 0);

    GtkWidget *hint = Gui_Label(
        "Attach before entering a map: what the map starts with is only sent while it loads. "
        "Walk everywhere since only the agents near you are sent. The distance and the direction are from where you are "
        "with north at the top of the game's map.", true);
    gtk_style_context_add_class(gtk_widget_get_style_context(hint), "dim-label");
    gtk_box_pack_start(GTK_BOX(content), hint, FALSE, FALSE, 0);
    return content;
}

static void Gui_OnDestroy(GtkWidget *widget, gpointer data)
{
    (void)widget;
    (void)data;
    gtk_main_quit();
}

int Gui_MapperRun(int argc, char **argv)
{
    if (!gtk_init_check(&argc, &argv)) {
        fprintf(stderr, "Couldn't open a window (no display?). Use `Mapper replay` instead, see `Mapper help`.\n");
        return 1;
    }
    g_Gui.snapshot = calloc(1, sizeof(*g_Gui.snapshot));
    g_Gui.skills_snapshot = calloc(1, sizeof(*g_Gui.skills_snapshot));
    if (g_Gui.snapshot == NULL || g_Gui.skills_snapshot == NULL || Mapper_Start(true) != 0) {
        fprintf(stderr, "Couldn't start the mapper\n");
        return 1;
    }

    g_Gui.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(g_Gui.window), "OpenTyria Mapper");
    gtk_window_set_default_size(GTK_WINDOW(g_Gui.window), 1400, 760);
    g_signal_connect(g_Gui.window, "destroy", G_CALLBACK(Gui_OnDestroy), NULL);
    gtk_container_add(GTK_CONTAINER(g_Gui.window), Gui_Build());
    gtk_widget_show_all(g_Gui.window);
    gtk_widget_hide(g_Gui.error_label);

    Gui_Refresh(true);
    g_Gui.timer = g_timeout_add(GUI_REFRESH_MS, Gui_OnTimer, NULL);
    gtk_main();

    g_source_remove(g_Gui.timer);
    // Saves every map and detaches from the client.
    Mapper_Stop();
    free(g_Gui.snapshot);
    free(g_Gui.skills_snapshot);
    return 0;
}
