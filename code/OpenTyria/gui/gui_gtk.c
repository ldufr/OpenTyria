// GTK 3 front end of the launcher, for Linux. Built as its own translation
// unit (not part of the unity build) because the unity build uses
// `-fshort-wchar` which GTK and glib must not be compiled with.

#include <gtk/gtk.h>
#include <cairo-ft.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <stdio.h>
#include <string.h>

#include "../launcher/Launcher.h"

enum { LOG_LEVEL_ERROR = 0, LOG_LEVEL_WARN = 1 };

#define GUI_MARK_PASSED  "\xE2\x9C\x94"     // U+2714 heavy check mark
#define GUI_MARK_FAILED  "\xE2\x9D\x8C"     // U+274C cross mark
#define GUI_GEAR         "\xE2\x9A\x99"     // U+2699 gear
// How long the checks stay on screen once they all passed.
#define GUI_HIDE_CHECKS_MS 1500
// How long the copy button shows a check mark.
#define GUI_COPIED_MS      1500
// How often the Servers panel rereads the player counts while open.
#define GUI_SERVERS_MS     1000
#define GUI_TITLE          "OpenTyria"
#define GUI_EM_DASH        "\xE2\x80\x94"

// The background image and title font are embedded in the executable. The
// Makefile passes their absolute paths; these defaults work when building from
// the repository root.
#ifndef GUI_BACKGROUND_PATH
# define GUI_BACKGROUND_PATH "assets/gui-background.png"
#endif
#ifndef GUI_TITLE_FONT_PATH
# define GUI_TITLE_FONT_PATH "assets/fonts/Marcellus-Regular.ttf"
#endif

__asm__(
    ".pushsection .rodata\n"
    ".balign 16\n"
    "Gui_BackgroundPng:\n"
    ".incbin \"" GUI_BACKGROUND_PATH "\"\n"
    "Gui_BackgroundPngEnd:\n"
    ".balign 16\n"
    "Gui_TitleFont:\n"
    ".incbin \"" GUI_TITLE_FONT_PATH "\"\n"
    "Gui_TitleFontEnd:\n"
    ".popsection\n");
extern const unsigned char Gui_BackgroundPng[] __attribute__((visibility("hidden")));
extern const unsigned char Gui_BackgroundPngEnd[] __attribute__((visibility("hidden")));
extern const unsigned char Gui_TitleFont[] __attribute__((visibility("hidden")));
extern const unsigned char Gui_TitleFontEnd[] __attribute__((visibility("hidden")));

static const char Gui_Css[] =
    "window.opentyria { background-color: #202020; }\n"
    ".panel { background-color: rgba(0, 0, 0, 0.6); border-radius: 10px; padding: 12px 16px; }\n"
    ".panel label { color: #f2f2f2; }\n"
    ".check-line { font-size: 11pt; }\n"
    ".overlay-button { background-image: none; background-color: rgba(0, 0, 0, 0.55); color: #ffffff;"
    "  border: none; border-radius: 8px; box-shadow: none; text-shadow: none; min-height: 36px; min-width: 36px;"
    "  padding: 0 12px; }\n"
    ".overlay-button:hover { background-color: rgba(0, 0, 0, 0.75); }\n"
    ".overlay-button:checked { background-color: rgba(0, 0, 0, 0.85); }\n"
    ".gear-icon { font-size: 20px; }\n"
    ".servers-bg { background-color: #181818; }\n"
    ".servers { padding: 16px; }\n"
    ".servers label { color: #eeeeee; }\n"
    ".servers .title { font-weight: bold; font-size: 14pt; }\n"
    ".servers .column { color: #9a9a9a; font-size: 9pt; }\n"
    ".servers .address { color: #c8c8c8; }\n"
    ".servers .online { color: #8fe08f; }\n"
    ".servers .offline { color: #9a9a9a; }\n"
    ".play-button { background-image: none; background-color: #2e7d32; color: #ffffff; font-weight: bold;"
    "  font-size: 14pt; border: none; border-radius: 8px; box-shadow: none; text-shadow: none;"
    "  min-height: 40px; }\n"
    ".play-button:hover { background-color: #388e3c; }\n"
    ".server-button { background-image: none; background-color: rgba(0, 0, 0, 0.6); color: #ffffff;"
    "  font-weight: bold; font-size: 14pt; border: none; border-radius: 8px; box-shadow: none;"
    "  text-shadow: none; min-height: 40px; }\n"
    ".server-button:hover { background-color: rgba(0, 0, 0, 0.75); }\n"
    ".server-button.running { color: #8fe08f; }\n"
    ".server-button.running:hover { background-color: #b23b3b; color: #ffffff; }\n"
    "progressbar trough { min-height: 40px; background-image: none; background-color: rgba(0, 0, 0, 0.6);"
    "  border: none; border-radius: 8px; }\n"
    "progressbar progress { min-height: 40px; background-image: none; background-color: rgba(201, 133, 26, 0.9);"
    "  border: none; border-radius: 8px; }\n"
    ".progress-text { color: #ffffff; font-weight: bold; text-shadow: 0 1px 2px #000000; }\n"
    ".version-text { color: #d8d8d8; font-size: 9pt; text-shadow: 0 1px 2px #000000; }\n"
    ".drawer-bg { background-color: rgba(18, 18, 18, 0.95); }\n"
    ".drawer { padding: 112px 18px 18px 18px; }\n"
    ".drawer > label { color: #eeeeee; }\n"
    ".drawer .heading { font-weight: bold; font-size: 12pt; }\n"
    ".drawer .hint { color: #b8b8b8; font-size: 9.5pt; }\n"
    ".drawer .locked { color: #ffcc66; }\n"
    ".drawer checkbutton label { color: #eeeeee; }\n"
    ".log-view, .log-view text { background-color: transparent; color: #e6e6e6; }\n";

typedef struct GuiCheckRow {
    GtkWidget *row;
    GtkWidget *icon_stack;
    GtkWidget *spinner;
    GtkWidget *mark;
    GtkWidget *label;
} GuiCheckRow;

// The settings drawer, the Servers panel and the logs. Only one is open.
typedef enum GuiPanel {
    GuiPanel_None,
    GuiPanel_Settings,
    GuiPanel_Servers,
    GuiPanel_Logs,
} GuiPanel;

typedef struct Gui {
    GtkWidget     *window;
    GdkPixbuf     *background;
    GdkPixbuf     *background_scaled;
    // The title drawn over the background or NULL if the font didn't load.
    cairo_font_face_t *title_font;
    // Everything but the settings drawer and the gear, on top of the image.
    GtkWidget     *content;

    GtkWidget     *checks_revealer;
    GuiCheckRow    checks[LauncherCheck_Count];
    GtkWidget     *progress;
    GtkWidget     *progress_label;
    // The OpenTyria version and the Guild Wars build above the progress bar.
    GtkWidget     *version_label;
    // Shows the progress bar or the Start server and Play buttons in its place.
    GtkWidget     *bottom_stack;
    GtkWidget     *progress_overlay;
    GtkWidget     *buttons_box;
    GtkWidget     *server_button;
    GtkWidget     *play_button;

    GtkWidget     *drawer;
    GtkWidget     *gear_button;
    GtkWidget     *servers_button;
    GtkWidget     *reset_button;
    GtkWidget     *clear_logs_button;
    GtkWidget     *backup_button;
    GtkWidget     *restore_button;
    GtkWidget     *folder_entry;
    GtkWidget     *browse_button;
    GtkWidget     *locked_label;
    GtkWidget     *trace_check;
    GtkWidget     *traces_button;
    // Set while the code changes `trace_check`.
    bool           syncing_trace;

    // The Servers panel. Rows 0 to 3 of the grid are the column titles, this
    // computer's server, its login message and the rule below them. The other
    // servers follow.
    GtkWidget     *servers_panel;
    GtkWidget     *servers_grid;
    GtkWidget     *local_name_entry;
    GtkWidget     *local_address_entry;
    GtkWidget     *local_players_label;
    GtkWidget     *regen_keys_button;
    GtkWidget     *copy_details_button;
    GtkWidget     *copy_details_image;
    GtkWidget     *local_connect_button;
    GtkWidget     *always_show_check;
    GtkWidget     *login_message_view;
    // Set while Gui_RefreshServers updates `always_show_check`.
    bool           syncing_always_show;
    // Widgets of the other servers' rows, destroyed when the list changes.
    GPtrArray     *remote_widgets;
    // The players label and Connect button of each other server.
    GPtrArray     *remote_players_labels;
    GPtrArray     *remote_connect_buttons;
    unsigned       servers_revision;
    bool           servers_built;
    guint          servers_timer;

    GuiPanel       panel;
    // Set while Gui_ShowPanel updates the toggle buttons.
    bool           syncing_toggles;

    GtkWidget     *logs_button;
    GtkWidget     *logs_panel;
    GtkWidget     *spacer;
    GtkWidget     *log_view;
    GtkTextBuffer *log_buffer;
    GtkTextMark   *log_end;

    guint          task_timer;
    guint          hide_timer;
    guint          copied_timer;
    // The "Play" step running next or -1.
    int            play_step;
    // The step "Play" or "Start server" stops before.
    int            play_end;
} Gui;

static Gui g_Gui;

static void Gui_Refresh(void);
static void Gui_ShowPanel(GuiPanel panel);
static void Gui_RefreshServers(void);

// --- Logs --------------------------------------------------------------------

typedef struct GuiLogLine {
    unsigned level;
    char    *text;
} GuiLogLine;

static gboolean Gui_AppendLog(gpointer data)
{
    GuiLogLine *line = data;
    Gui *gui = &g_Gui;

    if (gui->log_buffer != NULL) {
        GtkTextIter end;
        gtk_text_buffer_get_end_iter(gui->log_buffer, &end);

        const char *tag = NULL;
        if (line->level == LOG_LEVEL_ERROR) {
            tag = "error";
        } else if (line->level == LOG_LEVEL_WARN) {
            tag = "warn";
        }

        if (tag != NULL) {
            gtk_text_buffer_insert_with_tags_by_name(gui->log_buffer, &end, line->text, -1, tag, NULL);
        } else {
            gtk_text_buffer_insert(gui->log_buffer, &end, line->text, -1);
        }
        gtk_text_buffer_get_end_iter(gui->log_buffer, &end);
        gtk_text_buffer_insert(gui->log_buffer, &end, "\n", 1);
        if (gtk_widget_get_visible(gui->logs_panel)) {
            gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(gui->log_view), gui->log_end);
        }
    }

    g_free(line->text);
    g_free(line);
    return G_SOURCE_REMOVE;
}

// Called from any thread: hand the line to the GTK main loop.
static void Gui_LogSink(unsigned level, const char *text, void *param)
{
    (void)param;
    GuiLogLine *line = g_new(GuiLogLine, 1);
    line->level = level;
    line->text = g_strdup(text);
    g_idle_add(Gui_AppendLog, line);
}

// --- Dialogs -----------------------------------------------------------------

static void Gui_ShowMessage(GtkMessageType type, const char *primary, const char *secondary)
{
    GtkWidget *dialog = gtk_message_dialog_new(
        GTK_WINDOW(g_Gui.window), GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        type, GTK_BUTTONS_OK, "%s", primary);
    if (secondary != NULL && secondary[0] != 0) {
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", secondary);
    }
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

static bool Gui_Confirm(const char *primary, const char *secondary, const char *accept)
{
    GtkWidget *dialog = gtk_message_dialog_new(
        GTK_WINDOW(g_Gui.window), GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_WARNING, GTK_BUTTONS_NONE, "%s", primary);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", secondary);
    gtk_dialog_add_button(GTK_DIALOG(dialog), "_Cancel", GTK_RESPONSE_CANCEL);
    GtkWidget *button = gtk_dialog_add_button(GTK_DIALOG(dialog), accept, GTK_RESPONSE_ACCEPT);
    gtk_style_context_add_class(gtk_widget_get_style_context(button), GTK_STYLE_CLASS_DESTRUCTIVE_ACTION);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_CANCEL);
    int response = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    return response == GTK_RESPONSE_ACCEPT;
}

// Errors don't open a message box: the line saying what failed is logged and
// the logs are opened. The reason is the error logged just before it.
static void Gui_ReportFailure(const char *what)
{
    Launcher_LogError(what);
    Gui_ShowPanel(GuiPanel_Logs);
}

static void Gui_SetBusyCursor(bool busy)
{
    GdkWindow *window = gtk_widget_get_window(g_Gui.window);
    if (window != NULL) {
        GdkCursor *cursor = busy ? gdk_cursor_new_for_display(gdk_window_get_display(window), GDK_WATCH) : NULL;
        gdk_window_set_cursor(window, cursor);
        if (cursor != NULL) {
            g_object_unref(cursor);
        }
    }
    // Let the cursor change show before a blocking step runs.
    while (gtk_events_pending()) {
        gtk_main_iteration();
    }
}

// --- State -------------------------------------------------------------------

static gboolean Gui_HideChecks(gpointer data)
{
    (void)data;
    g_Gui.hide_timer = 0;
    gtk_revealer_set_reveal_child(GTK_REVEALER(g_Gui.checks_revealer), FALSE);
    return G_SOURCE_REMOVE;
}

static void Gui_RefreshChecks(bool *all_passed, bool *any_failed, int *finished, LauncherCheck *current)
{
    Gui *gui = &g_Gui;
    *all_passed = true;
    *any_failed = false;
    *finished = 0;
    *current = LauncherCheck_Count;

    for (int check = 0; check < LauncherCheck_Count; ++check) {
        LauncherCheckStatus status;
        Launcher_GetCheckStatus((LauncherCheck)check, &status);
        GuiCheckRow *row = &gui->checks[check];

        if (status.state != LauncherCheckState_Passed) {
            *all_passed = false;
        }
        if (status.state == LauncherCheckState_Passed || status.state == LauncherCheckState_Failed) {
            *finished += 1;
        }
        if (status.state == LauncherCheckState_Failed) {
            *any_failed = true;
        }
        if (status.state == LauncherCheckState_Running && *current == LauncherCheck_Count) {
            *current = (LauncherCheck)check;
        }

        // Lines show up as their check starts.
        gtk_widget_set_visible(row->row, status.state != LauncherCheckState_Pending);

        if (status.state == LauncherCheckState_Running) {
            gtk_spinner_start(GTK_SPINNER(row->spinner));
            gtk_stack_set_visible_child(GTK_STACK(row->icon_stack), row->spinner);
        } else {
            gtk_spinner_stop(GTK_SPINNER(row->spinner));
            gtk_stack_set_visible_child(GTK_STACK(row->icon_stack), row->mark);
            const char *mark = "";
            if (status.state == LauncherCheckState_Passed) {
                mark = "<span foreground=\"#5fd35f\">" GUI_MARK_PASSED "</span>";
            } else if (status.state == LauncherCheckState_Failed) {
                mark = GUI_MARK_FAILED;
            }
            gtk_label_set_markup(GTK_LABEL(row->mark), mark);
        }

        const char *color = status.state == LauncherCheckState_Failed ? "#ff9a9a" : "#c8c8c8";
        char *markup = g_markup_printf_escaped(
            "%s <span foreground=\"%s\">%s</span>",
            Launcher_CheckTitle((LauncherCheck)check), color, status.detail);
        gtk_label_set_markup(GTK_LABEL(row->label), markup);
        g_free(markup);
    }
}

// "Start server" until the server runs then "Server is running" which offers
// to stop it on hover. Play reads "Start server and play" until the server runs.
static void Gui_RefreshServerButton(void)
{
    Gui *gui = &g_Gui;
    bool running = Launcher_IsRunning();
    bool hovered = (gtk_widget_get_state_flags(gui->server_button) & GTK_STATE_FLAG_PRELIGHT) != 0;

    const char *label = "Start server";
    if (running) {
        label = hovered ? "Stop server" : "Server is running";
    }
    if (strcmp(gtk_button_get_label(GTK_BUTTON(gui->server_button)), label) != 0) {
        gtk_button_set_label(GTK_BUTTON(gui->server_button), label);
    }

    GtkStyleContext *style = gtk_widget_get_style_context(gui->server_button);
    if (running) {
        gtk_style_context_add_class(style, "running");
    } else {
        gtk_style_context_remove_class(style, "running");
    }
    gtk_widget_set_tooltip_text(gui->server_button,
        running ? "Stop the server" : "Start the server without launching Guild Wars");

    const char *play_label = running ? "Play" : "Start server and play";
    if (strcmp(gtk_button_get_label(GTK_BUTTON(gui->play_button)), play_label) != 0) {
        gtk_button_set_label(GTK_BUTTON(gui->play_button), play_label);
    }
}

static void Gui_Refresh(void)
{
    Gui *gui = &g_Gui;
    bool busy = Launcher_IsBusy();
    bool running = Launcher_IsRunning();
    bool playing = gui->play_step >= 0;

    bool all_passed, any_failed;
    int finished;
    LauncherCheck current;
    Gui_RefreshChecks(&all_passed, &any_failed, &finished, &current);

    double fraction;
    const char *text;
    if (playing) {
        fraction = (double)gui->play_step / gui->play_end;
        text = Launcher_PlayStepTitle((LauncherPlayStep)gui->play_step);
    } else if (busy) {
        fraction = (double)finished / LauncherCheck_Count;
        text = current != LauncherCheck_Count ? Launcher_CheckTitle(current) : "Checking...";
    } else if (running || all_passed) {
        // Hidden behind the buttons.
        fraction = 1.0;
        text = "";
    } else {
        fraction = (double)finished / LauncherCheck_Count;
        text = "A check failed. Fix it in the settings (" GUI_GEAR ").";
    }
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(gui->progress), fraction);
    gtk_label_set_text(GTK_LABEL(gui->progress_label), text);

    char version[128];
    Launcher_GetVersionText(version, sizeof(version));
    if (strcmp(gtk_label_get_text(GTK_LABEL(gui->version_label)), version) != 0) {
        gtk_label_set_text(GTK_LABEL(gui->version_label), version);
    }

    // The bar turns into the buttons once every check passed. While the server
    // runs Play opens another Guild Wars.
    bool can_play = !playing && (running || Launcher_CanStart());
    gtk_stack_set_visible_child(GTK_STACK(gui->bottom_stack), can_play ? gui->buttons_box : gui->progress_overlay);
    Gui_RefreshServerButton();

    // The server uses the database, keys and data folder so they can't change
    // under it.
    bool can_edit = !busy && !running && !playing;
    gtk_widget_set_sensitive(gui->reset_button, can_edit);
    gtk_widget_set_sensitive(gui->restore_button, can_edit);
    // A backup only reads the database and the log isn't used by the server so
    // both also work while the server runs.
    gtk_widget_set_sensitive(gui->backup_button, !busy);
    gtk_widget_set_sensitive(gui->clear_logs_button, !busy);
    // The setting also applies to a running server.
    gtk_widget_set_sensitive(gui->trace_check, !busy);
    gtk_widget_set_sensitive(gui->folder_entry, can_edit);
    gtk_widget_set_sensitive(gui->browse_button, can_edit);
    gtk_widget_set_sensitive(gui->regen_keys_button, can_edit);
    // Copying only reads the keys so it also works while the server runs.
    gtk_widget_set_sensitive(gui->copy_details_button, !busy && Launcher_GetClientKeys(NULL, 0));
    gtk_widget_set_visible(gui->locked_label, running);
    Gui_RefreshServers();

    // Keep the checks on screen until they all pass, then hide them shortly
    // after. The logs take their place while open.
    bool logs_open = gtk_widget_get_visible(gui->logs_panel);
    GtkRevealer *revealer = GTK_REVEALER(gui->checks_revealer);
    if (logs_open) {
        gtk_revealer_set_reveal_child(revealer, FALSE);
    } else if (busy || !all_passed) {
        if (gui->hide_timer != 0) {
            g_source_remove(gui->hide_timer);
            gui->hide_timer = 0;
        }
        gtk_revealer_set_reveal_child(revealer, TRUE);
    } else if (gtk_revealer_get_reveal_child(revealer) && gui->hide_timer == 0) {
        gui->hide_timer = g_timeout_add(GUI_HIDE_CHECKS_MS, Gui_HideChecks, NULL);
    }
}

static void Gui_ShowDataFolder(void)
{
    gtk_entry_set_text(GTK_ENTRY(g_Gui.folder_entry), Launcher_GetDataFolder());
}

static gboolean Gui_PollTask(gpointer data)
{
    (void)data;
    if (Launcher_PollTask()) {
        Gui_Refresh();
        return G_SOURCE_CONTINUE;
    }
    g_Gui.task_timer = 0;
    Gui_ShowDataFolder();
    Gui_Refresh();
    return G_SOURCE_REMOVE;
}

// Shows the checks again after they reran. They hide shortly after if they
// all passed.
static void Gui_ShowChecks(void)
{
    gtk_revealer_set_reveal_child(GTK_REVEALER(g_Gui.checks_revealer), TRUE);
}

static void Gui_WatchTask(int ret, const char *failure)
{
    Gui_ShowChecks();
    if (ret != 0) {
        Gui_ReportFailure(failure);
    } else if (g_Gui.task_timer == 0) {
        g_Gui.task_timer = g_timeout_add(100, Gui_PollTask, NULL);
    }
    Gui_Refresh();
}

// --- Settings drawer ---------------------------------------------------------

// Opens `panel` and closes the others (GuiPanel_None closes them all).
static void Gui_ShowPanel(GuiPanel panel)
{
    Gui *gui = &g_Gui;
    gui->panel = panel;

    gui->syncing_toggles = true;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(gui->gear_button), panel == GuiPanel_Settings);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(gui->servers_button), panel == GuiPanel_Servers);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(gui->logs_button), panel == GuiPanel_Logs);
    gui->syncing_toggles = false;

    gtk_revealer_set_reveal_child(GTK_REVEALER(gui->drawer), panel == GuiPanel_Settings);

    bool logs = panel == GuiPanel_Logs;
    gtk_widget_set_visible(gui->logs_panel, logs);
    gtk_widget_set_visible(gui->spacer, !logs);
    if (logs) {
        gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(gui->log_view), gui->log_end);
    }

    bool servers = panel == GuiPanel_Servers;
    gtk_widget_set_visible(gui->servers_panel, servers);
    if (servers) {
        Launcher_RefreshServers();
    }
    Gui_Refresh();
}

// The toggle buttons open their panel or close it again.
static void Gui_OnPanelToggled(GtkToggleButton *button, gpointer data)
{
    Gui *gui = &g_Gui;
    if (gui->syncing_toggles) {
        return;
    }
    GuiPanel panel = (GuiPanel)GPOINTER_TO_INT(data);
    if (gtk_toggle_button_get_active(button)) {
        Gui_ShowPanel(panel);
    } else if (gui->panel == panel) {
        Gui_ShowPanel(GuiPanel_None);
    }
}

static void Gui_OnResetDatabase(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    bool confirmed = Gui_Confirm(
        "Reset the database?",
        "This completely erases any existing data: every account, character, item, and "
        "guild is deleted and the database is recreated empty. This can't be undone.",
        "_Erase everything");
    if (confirmed) {
        Gui_WatchTask(Launcher_StartResetDatabase(), "Couldn't reset the database");
    }
}

static void Gui_OnClearLogs(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    bool confirmed = Gui_Confirm(
        "Clear the log?",
        "Every log line saved in the database is erased. The lines shown in Logs stay.",
        "_Clear log");
    if (confirmed && Launcher_ClearLogs() != 0) {
        Gui_ReportFailure("Couldn't clear the log");
    }
}

static void Gui_OnBackup(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    Gui_SetBusyCursor(true);
    char path[1024];
    int ret = Launcher_BackupDatabase(path, sizeof(path));
    Gui_SetBusyCursor(false);
    if (ret != 0) {
        Gui_ReportFailure("Couldn't back up the database");
        return;
    }
    Gui_ShowMessage(GTK_MESSAGE_INFO, "The database was backed up", path);
}

static void Gui_OnRestore(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    bool confirmed = Gui_Confirm(
        "Restore a backup?",
        "The database is replaced with the backup you pick next. Every account, character, "
        "and item made since that backup is lost.",
        "_Choose backup");
    if (!confirmed) {
        return;
    }

    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Restore the database", GTK_WINDOW(g_Gui.window), GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancel", GTK_RESPONSE_CANCEL,
        "_Restore", GTK_RESPONSE_ACCEPT,
        NULL);
    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "Database backups (*.db.gz)");
    gtk_file_filter_add_pattern(filter, "*.db.gz");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog), filter);
    GtkFileFilter *all = gtk_file_filter_new();
    gtk_file_filter_set_name(all, "All files");
    gtk_file_filter_add_pattern(all, "*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog), all);
    char backups[1024];
    Launcher_GetBackupFolder(backups, sizeof(backups));
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dialog), backups);

    char *path = NULL;
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
    }
    gtk_widget_destroy(dialog);
    if (path != NULL) {
        Gui_WatchTask(Launcher_StartRestoreDatabase(path), "Couldn't restore the database");
        g_free(path);
    }
}

static void Gui_ApplyDataFolder(bool only_if_changed)
{
    Gui *gui = &g_Gui;
    if (Launcher_IsBusy() || Launcher_IsRunning() || gui->play_step >= 0) {
        return;
    }

    char *path = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(gui->folder_entry))));
    if (!only_if_changed || strcmp(path, Launcher_GetDataFolder()) != 0) {
        // Failures show in the checks.
        Launcher_SetDataFolder(path);
        Gui_ShowChecks();
        Gui_Refresh();
    }
    g_free(path);
}

static void Gui_OnFolderActivate(GtkEntry *entry, gpointer data)
{
    (void)entry;
    (void)data;
    Gui_ApplyDataFolder(false);
}

static gboolean Gui_OnFolderFocusOut(GtkWidget *widget, GdkEvent *event, gpointer data)
{
    (void)widget;
    (void)event;
    (void)data;
    Gui_ApplyDataFolder(true);
    return FALSE;
}

static void Gui_OnBrowse(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Select the folder with Gw.dat",
        GTK_WINDOW(g_Gui.window), GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
        "_Cancel", GTK_RESPONSE_CANCEL,
        "_Select", GTK_RESPONSE_ACCEPT,
        NULL);

    const char *current = Launcher_GetDataFolder();
    if (current != NULL && current[0] != 0) {
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dialog), current);
    }

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        char *folder = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        if (folder != NULL) {
            gtk_entry_set_text(GTK_ENTRY(g_Gui.folder_entry), folder);
            g_free(folder);
            Gui_ApplyDataFolder(false);
        }
    }
    gtk_widget_destroy(dialog);
}

static GtkWidget* Gui_Label(const char *text, const char *style_class, bool wrap)
{
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
    if (wrap) {
        gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(label), 40);
    }
    if (style_class != NULL) {
        gtk_style_context_add_class(gtk_widget_get_style_context(label), style_class);
    }
    return label;
}

#define GUI_BACKUP_HINT \
    "Back up the current database to the backups folder. Restore replaces the database with a backup."
#define GUI_TRACE_HINT \
    "Record messages saves every message the server exchanges with the clients with its fields " \
    "decoded in the traces folder. A new file starts every time the server starts."
#define GUI_DATABASE_HINT \
    "Reset database recreates the database from scratch. Every account, character, and item is " \
    "erased. Clear log erases the log saved in the database."

static void Gui_OnTraceToggled(GtkToggleButton *button, gpointer data)
{
    (void)data;
    if (g_Gui.syncing_trace) {
        return;
    }
    if (Launcher_SetTraceMessages(gtk_toggle_button_get_active(button)) != 0) {
        Gui_ReportFailure("Couldn't change the setting");
        g_Gui.syncing_trace = true;
        gtk_toggle_button_set_active(button, Launcher_GetTraceMessages());
        g_Gui.syncing_trace = false;
    }
}

static void Gui_OnOpenTraces(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    char folder[1024];
    Launcher_GetTracesFolder(folder, sizeof(folder));
    if (folder[0] == 0) {
        Gui_ReportFailure("Couldn't create the traces folder");
        return;
    }
    char *uri = g_filename_to_uri(folder, NULL, NULL);
    GError *error = NULL;
    if (uri == NULL || !gtk_show_uri_on_window(GTK_WINDOW(g_Gui.window), uri, GDK_CURRENT_TIME, &error)) {
        char message[1024 + 64];
        snprintf(message, sizeof(message), "Couldn't open '%s'", folder);
        Gui_ReportFailure(message);
        if (error != NULL) {
            g_error_free(error);
        }
    }
    g_free(uri);
}

static GtkWidget* Gui_BuildDrawer(Gui *gui)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(box), "drawer");
    gtk_widget_set_size_request(box, 360, -1);

    gui->locked_label = Gui_Label("The settings are locked while the server is running.", "locked", true);
    gtk_box_pack_start(GTK_BOX(box), gui->locked_label, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(box), Gui_Label("Guild Wars data folder", "heading", false), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), Gui_Label(
        "The folder containing Gw.dat (and Gw.exe). It's checked again when you press "
        "Enter or leave the field.", "hint", true), FALSE, FALSE, 0);
    GtkWidget *folder_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gui->folder_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(gui->folder_entry), "Folder containing Gw.dat");
    gtk_widget_set_hexpand(gui->folder_entry, TRUE);
    g_signal_connect(gui->folder_entry, "activate", G_CALLBACK(Gui_OnFolderActivate), NULL);
    g_signal_connect(gui->folder_entry, "focus-out-event", G_CALLBACK(Gui_OnFolderFocusOut), NULL);
    gui->browse_button = gtk_button_new_with_label("Browse");
    g_signal_connect(gui->browse_button, "clicked", G_CALLBACK(Gui_OnBrowse), NULL);
    gtk_box_pack_start(GTK_BOX(folder_row), gui->folder_entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(folder_row), gui->browse_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), folder_row, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 8);

    gtk_box_pack_start(GTK_BOX(box), Gui_Label("Backup and restore", "heading", false), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), Gui_Label(GUI_BACKUP_HINT, "hint", true), FALSE, FALSE, 0);
    GtkWidget *backup_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gui->backup_button = gtk_button_new_with_label("Back up");
    g_signal_connect(gui->backup_button, "clicked", G_CALLBACK(Gui_OnBackup), NULL);
    gui->restore_button = gtk_button_new_with_label("Restore");
    g_signal_connect(gui->restore_button, "clicked", G_CALLBACK(Gui_OnRestore), NULL);
    gtk_box_pack_start(GTK_BOX(backup_row), gui->backup_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(backup_row), gui->restore_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), backup_row, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 8);

    gtk_box_pack_start(GTK_BOX(box), Gui_Label("Database", "heading", false), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), Gui_Label(GUI_DATABASE_HINT, "hint", true), FALSE, FALSE, 0);
    GtkWidget *db_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gui->reset_button = gtk_button_new_with_label("Reset database");
    gtk_style_context_add_class(gtk_widget_get_style_context(gui->reset_button), GTK_STYLE_CLASS_DESTRUCTIVE_ACTION);
    g_signal_connect(gui->reset_button, "clicked", G_CALLBACK(Gui_OnResetDatabase), NULL);
    gui->clear_logs_button = gtk_button_new_with_label("Clear log");
    g_signal_connect(gui->clear_logs_button, "clicked", G_CALLBACK(Gui_OnClearLogs), NULL);
    gtk_box_pack_start(GTK_BOX(db_row), gui->reset_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(db_row), gui->clear_logs_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), db_row, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 8);

    gtk_box_pack_start(GTK_BOX(box), Gui_Label("Debugging", "heading", false), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), Gui_Label(GUI_TRACE_HINT, "hint", true), FALSE, FALSE, 0);
    GtkWidget *trace_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gui->trace_check = gtk_check_button_new_with_label("Record messages");
    gui->syncing_trace = true;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(gui->trace_check), Launcher_GetTraceMessages());
    gui->syncing_trace = false;
    g_signal_connect(gui->trace_check, "toggled", G_CALLBACK(Gui_OnTraceToggled), NULL);
    gui->traces_button = gtk_button_new_with_label("Open traces folder");
    g_signal_connect(gui->traces_button, "clicked", G_CALLBACK(Gui_OnOpenTraces), NULL);
    gtk_box_pack_start(GTK_BOX(trace_row), gui->trace_check, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(trace_row), gui->traces_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), trace_row, FALSE, FALSE, 0);

    gui->drawer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(gui->drawer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT);
    gtk_revealer_set_transition_duration(GTK_REVEALER(gui->drawer), 200);
    gtk_widget_set_halign(gui->drawer, GTK_ALIGN_START);
    gtk_widget_set_valign(gui->drawer, GTK_ALIGN_FILL);

    // Scrolls when the window is too short for the settings.
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_style_context_add_class(gtk_widget_get_style_context(scroll), "drawer-bg");
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scroll), TRUE);
    gtk_container_add(GTK_CONTAINER(scroll), box);
    gtk_container_add(GTK_CONTAINER(gui->drawer), scroll);
    return gui->drawer;
}

// --- Logs panel --------------------------------------------------------------

static void Gui_OnExportLogs(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Export the logs", GTK_WINDOW(g_Gui.window), GTK_FILE_CHOOSER_ACTION_SAVE,
        "_Cancel", GTK_RESPONSE_CANCEL,
        "_Save", GTK_RESPONSE_ACCEPT,
        NULL);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dialog), TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "OpenTyria.log");

    char *path = NULL;
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
    }
    gtk_widget_destroy(dialog);
    if (path == NULL) {
        return;
    }

    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(g_Gui.log_buffer, &start, &end);
    char *text = gtk_text_buffer_get_text(g_Gui.log_buffer, &start, &end, FALSE);
    GError *error = NULL;
    if (!g_file_set_contents(path, text, -1, &error)) {
        char *message = g_strdup_printf("Couldn't export the logs: %s", error->message);
        Gui_ReportFailure(message);
        g_free(message);
        g_error_free(error);
    }
    g_free(text);
    g_free(path);
}

static GtkWidget* Gui_BuildLogsPanel(Gui *gui)
{
    GtkWidget *panel = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(panel), "panel");
    gtk_widget_set_vexpand(panel, TRUE);

    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *title = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(title), "<b>Logs</b>");
    GtkWidget *export_button = gtk_button_new_with_label("Export");
    gtk_style_context_add_class(gtk_widget_get_style_context(export_button), "overlay-button");
    g_signal_connect(export_button, "clicked", G_CALLBACK(Gui_OnExportLogs), NULL);
    gtk_box_pack_start(GTK_BOX(header), title, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(header), export_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(panel), header, FALSE, FALSE, 0);

    gui->log_view = gtk_text_view_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(gui->log_view), "log-view");
    gtk_text_view_set_editable(GTK_TEXT_VIEW(gui->log_view), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(gui->log_view), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(gui->log_view), TRUE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(gui->log_view), GTK_WRAP_WORD_CHAR);
    gui->log_buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(gui->log_view));
    gtk_text_buffer_create_tag(gui->log_buffer, "error", "foreground", "#ff7070", NULL);
    gtk_text_buffer_create_tag(gui->log_buffer, "warn", "foreground", "#ffcc66", NULL);
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(gui->log_buffer, &end);
    gui->log_end = gtk_text_buffer_create_mark(gui->log_buffer, NULL, &end, FALSE);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), gui->log_view);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_pack_start(GTK_BOX(panel), scroll, TRUE, TRUE, 0);

    gui->logs_panel = panel;
    return panel;
}

// --- Main view ---------------------------------------------------------------

static FT_Library g_GuiFreeType;
static const cairo_user_data_key_t Gui_TitleFontKey;

static void Gui_FreeTitleFace(void *face)
{
    FT_Done_Face((FT_Face)face);
}

// Loads the embedded Marcellus font for the title.
static cairo_font_face_t* Gui_LoadTitleFont(void)
{
    if (g_GuiFreeType == NULL && FT_Init_FreeType(&g_GuiFreeType) != 0) {
        g_GuiFreeType = NULL;
        fprintf(stderr, "Couldn't initialize FreeType for the title font\n");
        return NULL;
    }

    FT_Face face;
    FT_Long size = (FT_Long)(Gui_TitleFontEnd - Gui_TitleFont);
    if (FT_New_Memory_Face(g_GuiFreeType, Gui_TitleFont, size, 0, &face) != 0) {
        fprintf(stderr, "Couldn't load the title font\n");
        return NULL;
    }

    // Cairo may keep the face cached after the last reference goes away so the
    // FreeType face is only freed with it.
    cairo_font_face_t *result = cairo_ft_font_face_create_for_ft_face(face, 0);
    if (cairo_font_face_set_user_data(result, &Gui_TitleFontKey, face, Gui_FreeTitleFace) != CAIRO_STATUS_SUCCESS) {
        cairo_font_face_destroy(result);
        FT_Done_Face(face);
        return NULL;
    }
    return result;
}

// The title sits at the top of the background so every widget draws over it.
static void Gui_DrawTitle(cairo_t *cr, int width, int height)
{
    Gui *gui = &g_Gui;
    if (gui->title_font == NULL) {
        return;
    }

    double size = CLAMP(height * 0.31, 44.0, 110.0);
    cairo_save(cr);
    cairo_set_font_face(cr, gui->title_font);
    cairo_set_font_size(cr, size);

    cairo_text_extents_t extents;
    cairo_text_extents(cr, GUI_TITLE, &extents);
    double x = (width - extents.width) / 2.0 - extents.x_bearing;
    double y = 16.0 - extents.y_bearing;

    // A soft dark shadow keeps the light text readable on the bright leaves.
    double shadow = size / 28.0;
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.22);
    for (int dx = -1; dx <= 1; ++dx) {
        for (int dy = 0; dy <= 2; ++dy) {
            cairo_move_to(cr, x + dx * shadow, y + dy * shadow);
            cairo_show_text(cr, GUI_TITLE);
        }
    }

    cairo_set_source_rgb(cr, 0.98, 0.95, 0.89);
    cairo_move_to(cr, x, y);
    cairo_show_text(cr, GUI_TITLE);
    cairo_restore(cr);
}

// Scales the background to cover the window, cropping what doesn't fit.
static gboolean Gui_DrawBackground(GtkWidget *widget, cairo_t *cr, gpointer data)
{
    (void)data;
    Gui *gui = &g_Gui;
    int width = gtk_widget_get_allocated_width(widget);
    int height = gtk_widget_get_allocated_height(widget);

    cairo_set_source_rgb(cr, 0.12, 0.12, 0.12);
    cairo_paint(cr);
    if (gui->background == NULL || width <= 0 || height <= 0) {
        return FALSE;
    }

    int src_width = gdk_pixbuf_get_width(gui->background);
    int src_height = gdk_pixbuf_get_height(gui->background);
    double scale = MAX((double)width / src_width, (double)height / src_height);
    int scaled_width = MAX(1, (int)(src_width * scale + 0.5));
    int scaled_height = MAX(1, (int)(src_height * scale + 0.5));

    if (gui->background_scaled == NULL ||
        gdk_pixbuf_get_width(gui->background_scaled) != scaled_width ||
        gdk_pixbuf_get_height(gui->background_scaled) != scaled_height)
    {
        g_clear_object(&gui->background_scaled);
        gui->background_scaled = gdk_pixbuf_scale_simple(gui->background, scaled_width, scaled_height, GDK_INTERP_BILINEAR);
    }

    if (gui->background_scaled != NULL) {
        gdk_cairo_set_source_pixbuf(cr, gui->background_scaled, (width - scaled_width) / 2.0, (height - scaled_height) / 2.0);
        cairo_paint(cr);
    }
    Gui_DrawTitle(cr, width, height);
    return FALSE;
}

static GdkPixbuf* Gui_LoadBackground(void)
{
    GdkPixbufLoader *loader = gdk_pixbuf_loader_new();
    GError *error = NULL;
    GdkPixbuf *result = NULL;
    gsize size = (gsize)(Gui_BackgroundPngEnd - Gui_BackgroundPng);
    if (gdk_pixbuf_loader_write(loader, Gui_BackgroundPng, size, &error) && gdk_pixbuf_loader_close(loader, &error)) {
        result = gdk_pixbuf_loader_get_pixbuf(loader);
        if (result != NULL) {
            g_object_ref(result);
        }
    } else {
        fprintf(stderr, "Couldn't load the background image: %s\n", error ? error->message : "unknown error");
        g_clear_error(&error);
        gdk_pixbuf_loader_close(loader, NULL);
    }
    g_object_unref(loader);
    return result;
}

static GtkWidget* Gui_BuildChecksPanel(Gui *gui)
{
    GtkWidget *panel = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(panel), "panel");

    for (int check = 0; check < LauncherCheck_Count; ++check) {
        GuiCheckRow *row = &gui->checks[check];
        row->row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_style_context_add_class(gtk_widget_get_style_context(row->row), "check-line");

        row->spinner = gtk_spinner_new();
        row->mark = gtk_label_new("");
        gtk_widget_set_valign(row->mark, GTK_ALIGN_START);
        row->icon_stack = gtk_stack_new();
        gtk_stack_set_homogeneous(GTK_STACK(row->icon_stack), TRUE);
        gtk_stack_add_named(GTK_STACK(row->icon_stack), row->spinner, "spinner");
        gtk_stack_add_named(GTK_STACK(row->icon_stack), row->mark, "mark");
        gtk_widget_set_size_request(row->icon_stack, 22, 18);
        gtk_widget_set_valign(row->icon_stack, GTK_ALIGN_START);

        row->label = gtk_label_new("");
        gtk_label_set_xalign(GTK_LABEL(row->label), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(row->label), TRUE);
        gtk_label_set_line_wrap_mode(GTK_LABEL(row->label), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_selectable(GTK_LABEL(row->label), TRUE);
        gtk_widget_set_can_focus(row->label, FALSE);
        gtk_widget_set_hexpand(row->label, TRUE);

        gtk_box_pack_start(GTK_BOX(row->row), row->icon_stack, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row->row), row->label, TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(panel), row->row, FALSE, FALSE, 0);
        // Hidden until the check starts. show_all skips no_show_all widgets so
        // show the children first.
        gtk_widget_show_all(row->row);
        gtk_widget_hide(row->row);
        gtk_widget_set_no_show_all(row->row, TRUE);
    }

    gui->checks_revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(gui->checks_revealer), GTK_REVEALER_TRANSITION_TYPE_CROSSFADE);
    gtk_revealer_set_transition_duration(GTK_REVEALER(gui->checks_revealer), 400);
    gtk_revealer_set_reveal_child(GTK_REVEALER(gui->checks_revealer), TRUE);
    gtk_container_add(GTK_CONTAINER(gui->checks_revealer), panel);
    return gui->checks_revealer;
}

static void Gui_PlayDone(bool ok)
{
    Gui *gui = &g_Gui;
    int step = gui->play_step;
    gui->play_step = -1;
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

// Runs one step of "Play" per call so the progress bar updates in between.
static gboolean Gui_PlayNextStep(gpointer data)
{
    (void)data;
    Gui *gui = &g_Gui;

    Gui_SetBusyCursor(true);
    if (Launcher_RunPlayStep((LauncherPlayStep)gui->play_step) != 0) {
        Gui_PlayDone(false);
        return G_SOURCE_REMOVE;
    }

    gui->play_step += 1;
    if (gui->play_step >= gui->play_end) {
        Gui_PlayDone(true);
        return G_SOURCE_REMOVE;
    }
    Gui_Refresh();
    return G_SOURCE_CONTINUE;
}

// Runs the steps before `end`. Steps already done are skipped.
static void Gui_StartPlaySteps(LauncherPlayStep end)
{
    Gui *gui = &g_Gui;
    if (gui->play_step >= 0) {
        return;
    }

    // Once the server runs the progress only covers the client steps.
    gui->play_step = Launcher_IsRunning() ? LauncherPlayStep_Patch : 0;
    gui->play_end = end;
    Gui_Refresh();
    g_timeout_add(50, Gui_PlayNextStep, NULL);
}

static void Gui_OnPlayClicked(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    Gui_StartPlaySteps(LauncherPlayStep_Count);
}

static void Gui_OnServerClicked(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    if (g_Gui.play_step >= 0) {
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

static void Gui_OnServerHover(GtkWidget *widget, GtkStateFlags previous, gpointer data)
{
    (void)widget;
    (void)previous;
    (void)data;
    Gui_RefreshServerButton();
}

static GtkWidget* Gui_BuildBottomRow(Gui *gui)
{
    gui->progress = gtk_progress_bar_new();
    gtk_widget_set_valign(gui->progress, GTK_ALIGN_CENTER);
    gui->progress_label = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(gui->progress_label), "progress-text");
    gtk_label_set_ellipsize(GTK_LABEL(gui->progress_label), PANGO_ELLIPSIZE_END);
    gui->progress_overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(gui->progress_overlay), gui->progress);
    gtk_overlay_add_overlay(GTK_OVERLAY(gui->progress_overlay), gui->progress_label);

    gui->server_button = gtk_button_new_with_label("Start server");
    gtk_style_context_add_class(gtk_widget_get_style_context(gui->server_button), "server-button");
    g_signal_connect(gui->server_button, "clicked", G_CALLBACK(Gui_OnServerClicked), NULL);
    g_signal_connect(gui->server_button, "state-flags-changed", G_CALLBACK(Gui_OnServerHover), NULL);

    gui->play_button = gtk_button_new_with_label("Start server and play");
    gtk_style_context_add_class(gtk_widget_get_style_context(gui->play_button), "play-button");
    gtk_widget_set_tooltip_text(gui->play_button, "Start the server if needed and Guild Wars");
    g_signal_connect(gui->play_button, "clicked", G_CALLBACK(Gui_OnPlayClicked), NULL);

    gui->buttons_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_set_homogeneous(GTK_BOX(gui->buttons_box), TRUE);
    gtk_box_pack_start(GTK_BOX(gui->buttons_box), gui->server_button, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(gui->buttons_box), gui->play_button, TRUE, TRUE, 0);

    gui->bottom_stack = gtk_stack_new();
    gtk_stack_set_homogeneous(GTK_STACK(gui->bottom_stack), TRUE);
    gtk_stack_add_named(GTK_STACK(gui->bottom_stack), gui->progress_overlay, "progress");
    gtk_stack_add_named(GTK_STACK(gui->bottom_stack), gui->buttons_box, "buttons");
    gtk_widget_set_hexpand(gui->bottom_stack, TRUE);

    gui->version_label = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(gui->version_label), "version-text");
    gtk_label_set_xalign(GTK_LABEL(gui->version_label), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(gui->version_label), PANGO_ELLIPSIZE_END);

    // Closer to the bar than the content box spacing so it reads as its label.
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_pack_start(GTK_BOX(row), gui->version_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), gui->bottom_stack, FALSE, FALSE, 0);
    return row;
}

// `label` may be NULL to add a child to the button afterwards.
static GtkWidget* Gui_OverlayButton(const char *label, const char *extra_class, const char *tooltip)
{
    GtkWidget *button = label ? gtk_toggle_button_new_with_label(label) : gtk_toggle_button_new();
    GtkStyleContext *style = gtk_widget_get_style_context(button);
    gtk_style_context_add_class(style, "overlay-button");
    if (extra_class != NULL) {
        gtk_style_context_add_class(style, extra_class);
    }
    gtk_widget_set_tooltip_text(button, tooltip);
    gtk_widget_set_halign(button, GTK_ALIGN_START);
    gtk_widget_set_valign(button, GTK_ALIGN_START);
    return button;
}

// GtkOverlay gives its children at least their natural size. Long check
// details would make the content taller than the window and push the progress
// bar out of view, so the content gets exactly the window's size instead.
static gboolean Gui_OnChildPosition(GtkOverlay *overlay, GtkWidget *child, GdkRectangle *alloc, gpointer data)
{
    (void)data;
    if (child != g_Gui.content) {
        return FALSE;
    }
    gtk_widget_get_allocation(gtk_bin_get_child(GTK_BIN(overlay)), alloc);
    return TRUE;
}

// --- Servers panel -----------------------------------------------------------

enum {
    GuiServersCol_Name,
    GuiServersCol_Address,
    GuiServersCol_Players,
    GuiServersCol_Actions,
    GuiServersCol_Connect,
    GuiServersCol_Count,
};

// Row 0 has the column titles, row 1 this computer's server, row 2 its login
// message and row 3 the rule. The other servers start at this row.
#define GUI_SERVERS_FIRST_REMOTE_ROW 4

static GtkWidget* Gui_IconButton(const char *icon, const char *tooltip)
{
    GtkWidget *button = gtk_button_new_from_icon_name(icon, GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(button, tooltip);
    gtk_widget_set_valign(button, GTK_ALIGN_CENTER);
    return button;
}

static void Gui_SetPlayersLabel(GtkWidget *label, const LauncherServer *server, bool local)
{
    char text[64];
    if (server->online) {
        snprintf(text, sizeof(text), "%d", server->players);
    } else {
        snprintf(text, sizeof(text), "%s", local ? "Offline" : GUI_EM_DASH);
    }
    if (strcmp(gtk_label_get_text(GTK_LABEL(label)), text) != 0) {
        gtk_label_set_text(GTK_LABEL(label), text);
    }
    GtkStyleContext *style = gtk_widget_get_style_context(label);
    gtk_style_context_remove_class(style, server->online ? "offline" : "online");
    gtk_style_context_add_class(style, server->online ? "online" : "offline");
    gtk_widget_set_tooltip_text(label,
        server->online ? "Players logged in right now" :
        local ? "The server isn't running" : "The server didn't answer");
}

static bool Gui_DataFolderReady(void)
{
    LauncherCheckStatus status;
    Launcher_GetCheckStatus(LauncherCheck_DataFolder, &status);
    return status.state == LauncherCheckState_Passed;
}

static void Gui_SaveLocalServer(void)
{
    Gui *gui = &g_Gui;
    LauncherServer local;
    if (Launcher_GetServers(&local, 1) == 0) {
        return;
    }

    char *name = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(gui->local_name_entry))));
    char *address = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(gui->local_address_entry))));
    if (strcmp(name, local.name) != 0 || strcmp(address, local.address) != 0) {
        if (Launcher_SetLocalServer(name, address) != 0) {
            Gui_ReportFailure("Couldn't save the server");
            gtk_entry_set_text(GTK_ENTRY(gui->local_address_entry), local.address);
        } else if (name[0] == 0) {
            gtk_entry_set_text(GTK_ENTRY(gui->local_name_entry), LAUNCHER_DEFAULT_SERVER_NAME);
        }
    }
    g_free(name);
    g_free(address);
}

static void Gui_OnLocalServerActivate(GtkEntry *entry, gpointer data)
{
    (void)entry;
    (void)data;
    Gui_SaveLocalServer();
}

static gboolean Gui_OnLocalServerFocusOut(GtkWidget *widget, GdkEvent *event, gpointer data)
{
    (void)widget;
    (void)event;
    (void)data;
    Gui_SaveLocalServer();
    return FALSE;
}

static char* Gui_LoginMessageText(void)
{
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_Gui.login_message_view));
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    return gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
}

static void Gui_SaveLoginMessage(void)
{
    static char saved[LAUNCHER_LOGIN_MESSAGE_MAX];
    Launcher_GetLoginMessage(saved, sizeof(saved));
    char *text = Gui_LoginMessageText();
    if (strcmp(text, saved) != 0) {
        if (Launcher_SetLoginMessage(text) != 0) {
            Gui_ReportFailure("Couldn't save the login message");
        } else {
            // Show the text as it was saved (trimmed).
            Launcher_GetLoginMessage(saved, sizeof(saved));
            if (strcmp(text, saved) != 0) {
                gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_Gui.login_message_view)), saved, -1);
            }
        }
    }
    g_free(text);
}

static gboolean Gui_OnLoginMessageFocusOut(GtkWidget *widget, GdkEvent *event, gpointer data)
{
    (void)widget;
    (void)event;
    (void)data;
    Gui_SaveLoginMessage();
    return FALSE;
}

static void Gui_OnAlwaysShowToggled(GtkToggleButton *button, gpointer data)
{
    (void)data;
    if (g_Gui.syncing_always_show) {
        return;
    }
    bool always = gtk_toggle_button_get_active(button);
    if (Launcher_SetAlwaysShowLoginMessage(always) != 0) {
        Gui_ReportFailure("Couldn't save the setting");
        g_Gui.syncing_always_show = true;
        gtk_toggle_button_set_active(button, Launcher_GetAlwaysShowLoginMessage());
        g_Gui.syncing_always_show = false;
    }
}

static void Gui_OnRegenerateKeys(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    bool confirmed = Gui_Confirm(
        "Regenerate the keys?",
        "The keys in the database are replaced with new ones. Players who added this server "
        "can't connect to it until they add it again with the new connection details.",
        "_Regenerate");
    if (confirmed) {
        Gui_WatchTask(Launcher_StartRegenerateKeys(), "Couldn't regenerate the keys");
    }
}

static gboolean Gui_RestoreCopyIcon(gpointer data)
{
    (void)data;
    g_Gui.copied_timer = 0;
    gtk_image_set_from_icon_name(GTK_IMAGE(g_Gui.copy_details_image), "edit-copy-symbolic", GTK_ICON_SIZE_BUTTON);
    return G_SOURCE_REMOVE;
}

static void Gui_OnCopyDetails(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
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

    GtkClipboard *clipboard = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    gtk_clipboard_set_text(clipboard, text, -1);
    // Keep the text available after OpenTyria closes if a clipboard manager runs.
    gtk_clipboard_store(clipboard);

    gtk_image_set_from_icon_name(GTK_IMAGE(g_Gui.copy_details_image), "object-select-symbolic", GTK_ICON_SIZE_BUTTON);
    if (g_Gui.copied_timer != 0) {
        g_source_remove(g_Gui.copied_timer);
    }
    g_Gui.copied_timer = g_timeout_add(GUI_COPIED_MS, Gui_RestoreCopyIcon, NULL);
}

static void Gui_OnLocalConnect(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    // The progress shows on the main view.
    Gui_ShowPanel(GuiPanel_None);
    Gui_StartPlaySteps(LauncherPlayStep_Count);
}

static void Gui_OnRemoteConnect(GtkButton *button, gpointer data)
{
    (void)button;
    int64_t id = *(const int64_t *)data;
    Gui_SetBusyCursor(true);
    int ret = Launcher_ConnectServer(id);
    Gui_SetBusyCursor(false);
    if (ret != 0) {
        Gui_ReportFailure("Couldn't connect to the server");
    }
}

static void Gui_OnRemoveServer(GtkButton *button, gpointer data)
{
    (void)button;
    int64_t id = *(const int64_t *)data;
    bool confirmed = Gui_Confirm(
        "Remove the server?",
        "It can be added again with its connection details.",
        "_Remove");
    if (confirmed && Launcher_RemoveServer(id) != 0) {
        Gui_ReportFailure("Couldn't remove the server");
    }
    Gui_Refresh();
}

static void Gui_OnAddServer(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        "Add server", GTK_WINDOW(g_Gui.window), GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Cancel", GTK_RESPONSE_CANCEL,
        "_Add", GTK_RESPONSE_ACCEPT,
        NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 520, 320);

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    gtk_container_set_border_width(GTK_CONTAINER(content), 12);
    gtk_box_set_spacing(GTK_BOX(content), 8);
    GtkWidget *hint = gtk_label_new(
        "Paste the connection details the server's owner copied from their Servers panel.");
    gtk_label_set_xalign(GTK_LABEL(hint), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(hint), TRUE);
    gtk_box_pack_start(GTK_BOX(content), hint, FALSE, FALSE, 0);

    GtkWidget *text_view = gtk_text_view_new();
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(text_view), TRUE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(text_view), GTK_WRAP_CHAR);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(scroll), text_view);
    gtk_box_pack_start(GTK_BOX(content), scroll, TRUE, TRUE, 0);
    gtk_widget_show_all(dialog);
    gtk_widget_grab_focus(text_view);

    int ret = 0;
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));
        GtkTextIter start, end;
        gtk_text_buffer_get_bounds(buffer, &start, &end);
        char *text = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
        ret = Launcher_AddServer(text);
        g_free(text);
    }
    gtk_widget_destroy(dialog);
    // The dialog closes so the logs saying why can be read.
    if (ret != 0) {
        Gui_ReportFailure("Couldn't add the server");
    }
    Gui_Refresh();
}

static void Gui_OnServersBack(GtkButton *button, gpointer data)
{
    (void)button;
    (void)data;
    Gui_ShowPanel(GuiPanel_None);
}

static GtkWidget* Gui_ServersLabel(const char *text, const char *style_class)
{
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
    if (style_class != NULL) {
        gtk_style_context_add_class(gtk_widget_get_style_context(label), style_class);
    }
    return label;
}

static void Gui_AttachRemote(Gui *gui, GtkWidget *widget, int col, int row)
{
    gtk_grid_attach(GTK_GRID(gui->servers_grid), widget, col, row, 1, 1);
    g_ptr_array_add(gui->remote_widgets, widget);
}

// Recreates the rows of the other servers.
static void Gui_BuildRemoteRows(void)
{
    Gui *gui = &g_Gui;
    for (guint idx = 0; idx < gui->remote_widgets->len; ++idx) {
        gtk_widget_destroy(g_ptr_array_index(gui->remote_widgets, idx));
    }
    g_ptr_array_set_size(gui->remote_widgets, 0);
    g_ptr_array_set_size(gui->remote_players_labels, 0);
    g_ptr_array_set_size(gui->remote_connect_buttons, 0);

    static LauncherServer servers[LAUNCHER_SERVERS_MAX + 1];
    // The button callbacks get the id from here. Rows are rebuilt whenever
    // this changes.
    static int64_t ids[LAUNCHER_SERVERS_MAX + 1];
    gui->servers_revision = Launcher_GetServersRevision();
    size_t count = Launcher_GetServers(servers, LAUNCHER_SERVERS_MAX + 1);

    int row = GUI_SERVERS_FIRST_REMOTE_ROW;
    if (count <= 1) {
        GtkWidget *empty = Gui_ServersLabel(
            "No other servers yet.", "column");
        gtk_label_set_ellipsize(GTK_LABEL(empty), PANGO_ELLIPSIZE_NONE);
        gtk_label_set_line_wrap(GTK_LABEL(empty), TRUE);
        gtk_grid_attach(GTK_GRID(gui->servers_grid), empty, 0, row, GuiServersCol_Count, 1);
        g_ptr_array_add(gui->remote_widgets, empty);
    }

    for (size_t idx = 1; idx < count; ++idx, ++row) {
        const LauncherServer *server = &servers[idx];
        ids[idx] = server->id;

        GtkWidget *name = Gui_ServersLabel(server->name, NULL);
        gtk_widget_set_tooltip_text(name, server->name);
        Gui_AttachRemote(gui, name, GuiServersCol_Name, row);
        Gui_AttachRemote(gui, Gui_ServersLabel(server->address, "address"), GuiServersCol_Address, row);

        GtkWidget *players = Gui_ServersLabel("", NULL);
        Gui_SetPlayersLabel(players, server, false);
        Gui_AttachRemote(gui, players, GuiServersCol_Players, row);
        g_ptr_array_add(gui->remote_players_labels, players);

        GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        GtkWidget *remove = Gui_IconButton("user-trash-symbolic", "Remove this server");
        g_signal_connect(remove, "clicked", G_CALLBACK(Gui_OnRemoveServer), &ids[idx]);
        gtk_box_pack_start(GTK_BOX(actions), remove, FALSE, FALSE, 0);
        Gui_AttachRemote(gui, actions, GuiServersCol_Actions, row);

        GtkWidget *connect = gtk_button_new_with_label("Connect");
        gtk_widget_set_tooltip_text(connect, "Patch a copy of Gw.exe with this server's keys and launch it");
        g_signal_connect(connect, "clicked", G_CALLBACK(Gui_OnRemoteConnect), &ids[idx]);
        Gui_AttachRemote(gui, connect, GuiServersCol_Connect, row);
        g_ptr_array_add(gui->remote_connect_buttons, connect);
    }

    gtk_widget_show_all(gui->servers_grid);
    gui->servers_built = true;
}

// Updates the panel from the launcher. Called from Gui_Refresh and once a
// second while the panel is open.
static void Gui_RefreshServers(void)
{
    Gui *gui = &g_Gui;
    if (gui->servers_grid == NULL) {
        return;
    }
    if (!gui->servers_built || gui->servers_revision != Launcher_GetServersRevision()) {
        Gui_BuildRemoteRows();
    }

    static LauncherServer servers[LAUNCHER_SERVERS_MAX + 1];
    size_t count = Launcher_GetServers(servers, LAUNCHER_SERVERS_MAX + 1);
    if (count == 0) {
        return;
    }

    // Don't overwrite what's being typed.
    if (!gtk_widget_has_focus(gui->local_name_entry) &&
        strcmp(gtk_entry_get_text(GTK_ENTRY(gui->local_name_entry)), servers[0].name) != 0) {
        gtk_entry_set_text(GTK_ENTRY(gui->local_name_entry), servers[0].name);
    }
    if (!gtk_widget_has_focus(gui->local_address_entry) &&
        strcmp(gtk_entry_get_text(GTK_ENTRY(gui->local_address_entry)), servers[0].address) != 0) {
        gtk_entry_set_text(GTK_ENTRY(gui->local_address_entry), servers[0].address);
    }
    char public_address[64];
    char placeholder[128];
    if (Launcher_GetPublicAddress(public_address, sizeof(public_address))) {
        snprintf(placeholder, sizeof(placeholder), "%s (detected)", public_address);
    } else {
        snprintf(placeholder, sizeof(placeholder), "Detecting the public address...");
    }
    if (g_strcmp0(gtk_entry_get_placeholder_text(GTK_ENTRY(gui->local_address_entry)), placeholder) != 0) {
        gtk_entry_set_placeholder_text(GTK_ENTRY(gui->local_address_entry), placeholder);
    }
    Gui_SetPlayersLabel(gui->local_players_label, &servers[0], true);

    bool always = Launcher_GetAlwaysShowLoginMessage();
    if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(gui->always_show_check)) != always) {
        gui->syncing_always_show = true;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(gui->always_show_check), always);
        gui->syncing_always_show = false;
    }
    if (!gtk_widget_has_focus(gui->login_message_view)) {
        static char message[LAUNCHER_LOGIN_MESSAGE_MAX];
        Launcher_GetLoginMessage(message, sizeof(message));
        char *text = Gui_LoginMessageText();
        if (strcmp(text, message) != 0) {
            gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(gui->login_message_view)), message, -1);
        }
        g_free(text);
    }

    bool busy = Launcher_IsBusy();
    bool playing = gui->play_step >= 0;
    gtk_widget_set_sensitive(gui->local_connect_button, !playing && (Launcher_IsRunning() || Launcher_CanStart()));
    gtk_widget_set_tooltip_text(gui->local_connect_button,
        Launcher_IsRunning() ? "Launch Guild Wars on this server" : "Start this server and launch Guild Wars");

    bool can_connect = !busy && Gui_DataFolderReady();
    for (guint idx = 0; idx < gui->remote_players_labels->len && idx + 1 < count; ++idx) {
        Gui_SetPlayersLabel(g_ptr_array_index(gui->remote_players_labels, idx), &servers[idx + 1], false);
        gtk_widget_set_sensitive(g_ptr_array_index(gui->remote_connect_buttons, idx), can_connect);
    }
}

static gboolean Gui_OnServersTimer(gpointer data)
{
    (void)data;
    if (g_Gui.panel == GuiPanel_Servers) {
        Gui_RefreshServers();
    }
    return G_SOURCE_CONTINUE;
}

static GtkWidget* Gui_BuildServersPanel(Gui *gui)
{
    gui->remote_widgets = g_ptr_array_new();
    gui->remote_players_labels = g_ptr_array_new();
    gui->remote_connect_buttons = g_ptr_array_new();

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(box), "servers");

    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *back = gtk_button_new_from_icon_name("go-previous-symbolic", GTK_ICON_SIZE_LARGE_TOOLBAR);
    gtk_style_context_add_class(gtk_widget_get_style_context(back), "overlay-button");
    gtk_widget_set_tooltip_text(back, "Back");
    g_signal_connect(back, "clicked", G_CALLBACK(Gui_OnServersBack), NULL);
    GtkWidget *title = Gui_ServersLabel("Servers", "title");
    GtkWidget *add = gtk_button_new_with_label("Add server");
    gtk_widget_set_tooltip_text(add, "Paste the connection details of another player's server");
    gtk_widget_set_valign(add, GTK_ALIGN_CENTER);
    g_signal_connect(add, "clicked", G_CALLBACK(Gui_OnAddServer), NULL);
    gtk_box_pack_start(GTK_BOX(header), back, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(header), title, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(header), add, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), header, FALSE, FALSE, 0);

    GtkWidget *grid = gtk_grid_new();
    gui->servers_grid = grid;
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);

    static const char *const columns[GuiServersCol_Count] = { "Name", "Address", "Players", "", "" };
    for (int col = 0; col < GuiServersCol_Count; ++col) {
        gtk_grid_attach(GTK_GRID(grid), Gui_ServersLabel(columns[col], "column"), col, 0, 1, 1);
    }

    gui->local_name_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(gui->local_name_entry), LAUNCHER_DEFAULT_SERVER_NAME);
    gtk_entry_set_max_length(GTK_ENTRY(gui->local_name_entry), LAUNCHER_SERVER_NAME_MAX - 1);
    gtk_widget_set_hexpand(gui->local_name_entry, TRUE);
    gtk_widget_set_tooltip_text(gui->local_name_entry, "The name other players see for your server");
    g_signal_connect(gui->local_name_entry, "activate", G_CALLBACK(Gui_OnLocalServerActivate), NULL);
    g_signal_connect(gui->local_name_entry, "focus-out-event", G_CALLBACK(Gui_OnLocalServerFocusOut), NULL);
    gtk_grid_attach(GTK_GRID(grid), gui->local_name_entry, GuiServersCol_Name, 1, 1, 1);

    gui->local_address_entry = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(gui->local_address_entry), LAUNCHER_SERVER_ADDRESS_MAX - 1);
    gtk_widget_set_hexpand(gui->local_address_entry, TRUE);
    gtk_widget_set_tooltip_text(gui->local_address_entry,
        "The host name or IP address other players connect to. Leave it empty to use the "
        "detected public address. Forward TCP ports 6112 and 6601 to this computer. A change "
        "applies the next time the server starts.");
    g_signal_connect(gui->local_address_entry, "activate", G_CALLBACK(Gui_OnLocalServerActivate), NULL);
    g_signal_connect(gui->local_address_entry, "focus-out-event", G_CALLBACK(Gui_OnLocalServerFocusOut), NULL);
    gtk_grid_attach(GTK_GRID(grid), gui->local_address_entry, GuiServersCol_Address, 1, 1, 1);

    gui->local_players_label = Gui_ServersLabel("", NULL);
    gtk_grid_attach(GTK_GRID(grid), gui->local_players_label, GuiServersCol_Players, 1, 1, 1);

    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gui->regen_keys_button = Gui_IconButton("view-refresh-symbolic",
        "Regenerate keys. Players who added this server must add it again.");
    g_signal_connect(gui->regen_keys_button, "clicked", G_CALLBACK(Gui_OnRegenerateKeys), NULL);
    gui->copy_details_button = Gui_IconButton("edit-copy-symbolic",
        "Copy connection details: the name, address, and keys other players paste in Add server. "
        "The private key is never copied.");
    gui->copy_details_image = gtk_button_get_image(GTK_BUTTON(gui->copy_details_button));
    g_signal_connect(gui->copy_details_button, "clicked", G_CALLBACK(Gui_OnCopyDetails), NULL);
    gtk_box_pack_start(GTK_BOX(actions), gui->regen_keys_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions), gui->copy_details_button, FALSE, FALSE, 0);
    gtk_grid_attach(GTK_GRID(grid), actions, GuiServersCol_Actions, 1, 1, 1);

    gui->local_connect_button = gtk_button_new_with_label("Connect");
    gtk_style_context_add_class(gtk_widget_get_style_context(gui->local_connect_button), GTK_STYLE_CLASS_SUGGESTED_ACTION);
    g_signal_connect(gui->local_connect_button, "clicked", G_CALLBACK(Gui_OnLocalConnect), NULL);
    gtk_grid_attach(GTK_GRID(grid), gui->local_connect_button, GuiServersCol_Connect, 1, 1, 1);

    GtkWidget *login = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_box_pack_start(GTK_BOX(login), Gui_ServersLabel("Login message", "column"), FALSE, FALSE, 0);
    gui->login_message_view = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(gui->login_message_view), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(gui->login_message_view), 6);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(gui->login_message_view), 6);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(gui->login_message_view), 4);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(gui->login_message_view), 4);
    gtk_widget_set_tooltip_text(gui->login_message_view,
        "Shown after login in place of the user agreement. Leave it empty to show the user "
        "agreement. Guild Wars asks for it when it starts so restart it to see a change.");
    g_signal_connect(gui->login_message_view, "focus-out-event", G_CALLBACK(Gui_OnLoginMessageFocusOut), NULL);
    GtkWidget *login_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(login_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(login_scroll), GTK_SHADOW_IN);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(login_scroll), 96);
    gtk_container_add(GTK_CONTAINER(login_scroll), gui->login_message_view);
    gtk_box_pack_start(GTK_BOX(login), login_scroll, FALSE, FALSE, 0);
    gui->always_show_check = gtk_check_button_new_with_label("Always show login message");
    gtk_widget_set_tooltip_text(gui->always_show_check,
        "Show the login message on every login. Otherwise it only shows until the account "
        "accepts it. Applies from the next login.");
    g_signal_connect(gui->always_show_check, "toggled", G_CALLBACK(Gui_OnAlwaysShowToggled), NULL);
    gtk_box_pack_start(GTK_BOX(login), gui->always_show_check, FALSE, FALSE, 0);
    gtk_grid_attach(GTK_GRID(grid), login, 0, 2, GuiServersCol_Count, 1);

    gtk_grid_attach(GTK_GRID(grid), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), 0, 3, GuiServersCol_Count, 1);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_container_add(GTK_CONTAINER(scroll), grid);
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);

    GtkWidget *panel = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(panel), "servers-bg");
    gtk_widget_set_halign(panel, GTK_ALIGN_FILL);
    gtk_widget_set_valign(panel, GTK_ALIGN_FILL);
    gtk_box_pack_start(GTK_BOX(panel), box, TRUE, TRUE, 0);
    gui->servers_panel = panel;

    gui->servers_timer = g_timeout_add(GUI_SERVERS_MS, Gui_OnServersTimer, NULL);
    return panel;
}

static void Gui_OnDestroy(GtkWidget *widget, gpointer data)
{
    (void)widget;
    (void)data;
    // Stop forwarding logs to widgets that are going away.
    Launcher_SetLogSink(NULL, NULL);
    g_Gui.log_buffer = NULL;
    gtk_main_quit();
}

int Gui_Run(int argc, char **argv)
{
    if (!gtk_init_check(&argc, &argv)) {
        fprintf(stderr,
            "Couldn't open a window (no display?). Use the subcommands instead, "
            "see `OpenTyria help`.\n");
        return 1;
    }

    Gui *gui = &g_Gui;
    gui->play_step = -1;
    gui->background = Gui_LoadBackground();
    gui->title_font = Gui_LoadTitleFont();

    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, Gui_Css, -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    gui->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_style_context_add_class(gtk_widget_get_style_context(gui->window), "opentyria");
    gtk_window_set_title(GTK_WINDOW(gui->window), "OpenTyria");
    gtk_window_set_default_size(GTK_WINDOW(gui->window), 900, 600);
    gtk_widget_set_size_request(gui->window, 640, 440);
    g_signal_connect(gui->window, "destroy", G_CALLBACK(Gui_OnDestroy), NULL);

    GtkWidget *overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(gui->window), overlay);

    GtkWidget *background = gtk_drawing_area_new();
    g_signal_connect(background, "draw", G_CALLBACK(Gui_DrawBackground), NULL);
    gtk_container_add(GTK_CONTAINER(overlay), background);

    // Top bar (room for the gear and the Logs button), then the logs or empty
    // space, the checks and the progress bar (the buttons once ready).
    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gui->content = content;
    gtk_widget_set_margin_start(content, 16);
    gtk_widget_set_margin_end(content, 16);
    gtk_widget_set_margin_top(content, 16);
    gtk_widget_set_margin_bottom(content, 16);

    GtkWidget *top_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gui->logs_button = Gui_OverlayButton("Logs", NULL, "Show the logs");
    g_signal_connect(gui->logs_button, "toggled", G_CALLBACK(Gui_OnPanelToggled), GINT_TO_POINTER(GuiPanel_Logs));
    gtk_box_pack_end(GTK_BOX(top_bar), gui->logs_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(content), top_bar, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(content), Gui_BuildLogsPanel(gui), TRUE, TRUE, 0);
    gui->spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(gui->spacer, TRUE);
    gtk_box_pack_start(GTK_BOX(content), gui->spacer, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(content), Gui_BuildChecksPanel(gui), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(content), Gui_BuildBottomRow(gui), FALSE, FALSE, 0);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), content);
    g_signal_connect(overlay, "get-child-position", G_CALLBACK(Gui_OnChildPosition), NULL);

    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), Gui_BuildDrawer(gui));

    // Above the drawer so Settings can close it again.
    GtkWidget *nav = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_halign(nav, GTK_ALIGN_START);
    gtk_widget_set_valign(nav, GTK_ALIGN_START);
    gtk_widget_set_margin_start(nav, 16);
    gtk_widget_set_margin_top(nav, 16);

    gui->gear_button = Gui_OverlayButton(NULL, NULL, "Settings");
    GtkWidget *gear_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *gear_icon = gtk_label_new(GUI_GEAR);
    gtk_style_context_add_class(gtk_widget_get_style_context(gear_icon), "gear-icon");
    gtk_box_pack_start(GTK_BOX(gear_box), gear_icon, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(gear_box), gtk_label_new("Settings"), FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(gui->gear_button), gear_box);
    g_signal_connect(gui->gear_button, "toggled", G_CALLBACK(Gui_OnPanelToggled), GINT_TO_POINTER(GuiPanel_Settings));
    gtk_box_pack_start(GTK_BOX(nav), gui->gear_button, FALSE, FALSE, 0);

    gui->servers_button = Gui_OverlayButton(NULL, NULL, "Your server and the servers of other players");
    GtkWidget *servers_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(servers_box), gtk_image_new_from_icon_name("network-workgroup-symbolic", GTK_ICON_SIZE_LARGE_TOOLBAR), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(servers_box), gtk_label_new("Servers"), FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(gui->servers_button), servers_box);
    g_signal_connect(gui->servers_button, "toggled", G_CALLBACK(Gui_OnPanelToggled), GINT_TO_POINTER(GuiPanel_Servers));
    gtk_box_pack_start(GTK_BOX(nav), gui->servers_button, FALSE, FALSE, 0);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), nav);

    // Covers the whole window, the buttons above included.
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), Gui_BuildServersPanel(gui));

    Launcher_SetLogSink(Gui_LogSink, NULL);

    gtk_widget_show_all(gui->window);
    gtk_widget_hide(gui->logs_panel);
    gtk_widget_hide(gui->locked_label);
    gtk_widget_hide(gui->servers_panel);

    // Run the checks once the window is up so their progress shows.
    Gui_WatchTask(Launcher_StartChecks(), "Couldn't run the startup checks");
    gtk_main();

    if (gui->servers_timer != 0) {
        g_source_remove(gui->servers_timer);
        gui->servers_timer = 0;
    }
    g_clear_object(&gui->background_scaled);
    g_clear_object(&gui->background);
    if (gui->title_font != NULL) {
        cairo_font_face_destroy(gui->title_font);
        gui->title_font = NULL;
    }
    return 0;
}
