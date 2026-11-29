#include "terminalwidget.h"

#include <errno.h>
#include <fcntl.h>
#include <gio/gio.h>
#include <glib.h>
#include <pango/pango.h>
#include <pty.h>
#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

struct _CremTerminalWidget {
    GtkBox parent_instance;

    char *working_directory;
    GtkWidget *scrolled_window;
    GtkWidget *text_view;
    GtkTextBuffer *buffer;
    GtkTextTag *error_tag;
    GtkTextTag *status_tag;

    int master_fd;
    pid_t child_pid;
    GIOChannel *io_channel;
    guint io_watch_id;
    guint start_idle_id;
    bool running;
    int font_size_pt;
    int cols;
    int rows;
};

enum {
    SIG_PROCESS_STARTED,
    SIG_PROCESS_FINISHED,
    SIG_NEW_TERMINAL_REQUESTED,
    SIG_CLOSE_REQUESTED,
    N_SIGNALS
};

static guint terminal_widget_signals[N_SIGNALS] = { 0 };

G_DEFINE_FINAL_TYPE(CremTerminalWidget, crem_terminal_widget, GTK_TYPE_BOX)

static char *crem_tw_strdup(const char *s) {
    if (!s) {
        return NULL;
    }
    size_t len = strlen(s);
    char *copy = malloc(len + 1);
    if (!copy) {
        return NULL;
    }
    memcpy(copy, s, len + 1);
    return copy;
}

static void crem_tw_apply_font(CremTerminalWidget *self) {
    if (!self || !self->text_view) {
        return;
    }
    int pt = self->font_size_pt > 6 ? self->font_size_pt : 10;
    char *css = g_strdup_printf(
        "textview#terminalView { font-family: \"JetBrains Mono\", monospace; font-size: %dpt; background-color: #1e1e1e; color: #cccccc; }",
        pt
    );
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider, css);
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );
    g_object_unref(provider);
    g_free(css);
}

static void crem_tw_append_utf8(CremTerminalWidget *self, const char *text, size_t len, GtkTextTag *tag) {
    if (!self || !self->buffer || !text) {
        return;
    }

    char *valid = g_utf8_make_valid(text, (gssize)len);
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(self->buffer, &end);

    if (tag) {
        gtk_text_buffer_insert_with_tags(self->buffer, &end, valid, -1, tag, NULL);
    } else {
        gtk_text_buffer_insert(self->buffer, &end, valid, -1);
    }

    g_free(valid);

    gtk_text_buffer_get_end_iter(self->buffer, &end);
    GtkTextMark *mark = gtk_text_buffer_create_mark(self->buffer, NULL, &end, FALSE);
    if (mark && self->text_view) {
        gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(self->text_view), mark);
        gtk_text_buffer_delete_mark(self->buffer, mark);
    }
}

static void crem_tw_write_status(CremTerminalWidget *self, const char *msg, bool error) {
    if (!self || !msg) {
        return;
    }
    char *line = g_strdup_printf("\r\n%s\r\n", msg);
    crem_tw_append_utf8(self, line, strlen(line), error ? self->error_tag : self->status_tag);
    g_free(line);
}

static void crem_tw_cleanup_pty(CremTerminalWidget *self) {
    if (!self) {
        return;
    }
    if (self->io_watch_id > 0) {
        g_source_remove(self->io_watch_id);
        self->io_watch_id = 0;
    }
    if (self->io_channel) {
        g_io_channel_unref(self->io_channel);
        self->io_channel = NULL;
    }
    if (self->master_fd >= 0) {
        close(self->master_fd);
        self->master_fd = -1;
    }
    self->running = false;
}

static gboolean on_pty_io_ready(GIOChannel *source, GIOCondition condition, gpointer user_data) {
    (void)source;
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(user_data);
    if (!self || self->master_fd < 0) {
        return G_SOURCE_REMOVE;
    }

    if (condition & (G_IO_IN | G_IO_PRI)) {
        char buf[4096];
        ssize_t n = read(self->master_fd, buf, sizeof(buf));
        if (n > 0) {
            crem_tw_append_utf8(self, buf, (size_t)n, NULL);
            return G_SOURCE_CONTINUE;
        }
        if (n < 0 && errno == EINTR) {
            return G_SOURCE_CONTINUE;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return G_SOURCE_CONTINUE;
        }
    }

    int status = 0;
    int exit_code = 0;
    if (self->child_pid > 0) {
        pid_t r = waitpid(self->child_pid, &status, WNOHANG);
        if (r == self->child_pid) {
            if (WIFEXITED(status)) {
                exit_code = WEXITSTATUS(status);
            } else if (WIFSIGNALED(status)) {
                exit_code = 128 + WTERMSIG(status);
            }
            self->child_pid = -1;
        }
    }

    crem_tw_cleanup_pty(self);

    char *msg = g_strdup_printf("Process exited with code %d.", exit_code);
    crem_tw_write_status(self, msg, exit_code != 0);
    g_free(msg);

    g_signal_emit(self, terminal_widget_signals[SIG_PROCESS_FINISHED], 0, exit_code);
    return G_SOURCE_REMOVE;
}

static const char *crem_tw_default_shell(void) {
    const char *env_shell = g_getenv("SHELL");
    if (env_shell && env_shell[0] != '\0' && g_file_test(env_shell, G_FILE_TEST_IS_EXECUTABLE)) {
        return env_shell;
    }
    if (g_file_test("/bin/bash", G_FILE_TEST_IS_EXECUTABLE)) {
        return "/bin/bash";
    }
    if (g_file_test("/bin/sh", G_FILE_TEST_IS_EXECUTABLE)) {
        return "/bin/sh";
    }
    return NULL;
}

static gboolean crem_tw_start_shell_idle(gpointer user_data) {
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(user_data);
    if (!self) {
        return G_SOURCE_REMOVE;
    }
    self->start_idle_id = 0;

    if (self->running) {
        return G_SOURCE_REMOVE;
    }

    const char *shell = crem_tw_default_shell();
    if (!shell) {
        crem_tw_write_status(self, "No supported shell was found.", true);
        return G_SOURCE_REMOVE;
    }

    const char *wd = (self->working_directory && g_file_test(self->working_directory, G_FILE_TEST_IS_DIR))
        ? self->working_directory
        : g_get_home_dir();

    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    ws.ws_col = (unsigned short)(self->cols > 0 ? self->cols : 80);
    ws.ws_row = (unsigned short)(self->rows > 0 ? self->rows : 24);

    int master_fd = -1;
    pid_t pid = forkpty(&master_fd, NULL, NULL, &ws);
    if (pid < 0) {
        crem_tw_write_status(self, strerror(errno), true);
        return G_SOURCE_REMOVE;
    }

    if (pid == 0) {
        if (wd && wd[0] != '\0') {
            if (chdir(wd) != 0) {
                const char *home = g_get_home_dir();
                if (home) {
                    (void)chdir(home);
                }
            }
        }
        g_setenv("TERM", "xterm-256color", TRUE);
        g_setenv("COLORTERM", "truecolor", TRUE);
        const char *app_name = g_get_application_name();
        if (app_name && app_name[0] != '\0') {
            g_setenv("TERM_PROGRAM", app_name, TRUE);
        }

        const char *argv[2];
        argv[0] = shell;
        argv[1] = NULL;
        execvp(shell, (char *const *)argv);
        _exit(127);
    }

    int flags = fcntl(master_fd, F_GETFL, 0);
    if (flags >= 0) {
        (void)fcntl(master_fd, F_SETFL, flags | O_NONBLOCK);
    }

    self->master_fd = master_fd;
    self->child_pid = pid;
    self->running = true;

    self->io_channel = g_io_channel_unix_new(master_fd);
    g_io_channel_set_encoding(self->io_channel, NULL, NULL);
    g_io_channel_set_buffered(self->io_channel, FALSE);
    self->io_watch_id = g_io_add_watch(
        self->io_channel,
        G_IO_IN | G_IO_PRI | G_IO_HUP | G_IO_ERR,
        on_pty_io_ready,
        self
    );

    g_signal_emit(self, terminal_widget_signals[SIG_PROCESS_STARTED], 0, (gint64)pid);
    return G_SOURCE_REMOVE;
}

static void crem_tw_schedule_start(CremTerminalWidget *self) {
    if (!self) {
        return;
    }
    if (self->start_idle_id > 0) {
        g_source_remove(self->start_idle_id);
        self->start_idle_id = 0;
    }
    self->start_idle_id = g_idle_add(crem_tw_start_shell_idle, self);
}

static void on_tw_copy_activate(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(user_data);
    if (!self || !self->buffer) {
        return;
    }
    GtkTextIter start, end;
    if (gtk_text_buffer_get_selection_bounds(self->buffer, &start, &end)) {
        char *sel = gtk_text_buffer_get_text(self->buffer, &start, &end, FALSE);
        if (sel) {
            GdkClipboard *cb = gtk_widget_get_clipboard(GTK_WIDGET(self));
            gdk_clipboard_set_text(cb, sel);
            g_free(sel);
        }
    }
}

static void on_tw_paste_activate(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(user_data);
    if (!self || !self->running || self->master_fd < 0) {
        return;
    }
    GdkClipboard *cb = gtk_widget_get_clipboard(GTK_WIDGET(self));
    const char *text = gdk_clipboard_get_formats(cb) ? NULL : NULL;
    (void)text;
}

static void on_tw_select_all_activate(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(user_data);
    if (!self || !self->buffer) {
        return;
    }
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(self->buffer, &start, &end);
    gtk_text_buffer_select_range(self->buffer, &start, &end);
}

static void on_tw_clear_activate(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(user_data);
    if (self && self->buffer) {
        gtk_text_buffer_set_text(self->buffer, "", 0);
    }
}

static void on_tw_restart_activate(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    crem_terminal_widget_restart_shell(CREM_TERMINAL_WIDGET(user_data));
}

static void on_tw_new_terminal_activate(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(user_data);
    if (self) {
        g_signal_emit(self, terminal_widget_signals[SIG_NEW_TERMINAL_REQUESTED], 0);
    }
}

static void on_tw_close_terminal_activate(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(user_data);
    if (self) {
        g_signal_emit(self, terminal_widget_signals[SIG_CLOSE_REQUESTED], 0);
    }
}

static void on_tw_right_click(GtkGestureClick *gesture,
                              int n_press,
                              double x,
                              double y,
                              gpointer user_data) {
    (void)gesture;
    (void)n_press;
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(user_data);
    if (!self || !self->text_view) {
        return;
    }

    GMenu *menu = g_menu_new();
    g_menu_append(menu, "Copy", "term.copy");
    g_menu_append(menu, "Paste", "term.paste");
    g_menu_append(menu, "Select All", "term.select-all");
    g_menu_append(menu, "Clear", "term.clear");
    g_menu_append(menu, "Restart Terminal", "term.restart");
    g_menu_append(menu, "New Terminal", "term.new-terminal");
    g_menu_append(menu, "Kill Terminal", "term.close-terminal");

    GtkWidget *popover = gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
    gtk_widget_set_parent(popover, self->text_view);
    GdkRectangle rect = { (int)x, (int)y, 1, 1 };
    gtk_popover_set_pointing_to(GTK_POPOVER(popover), &rect);
    gtk_popover_popup(GTK_POPOVER(popover));
    g_object_unref(menu);
}

static gboolean on_tw_key_pressed(GtkEventControllerKey *controller,
                                 guint keyval,
                                 guint keycode,
                                 GdkModifierType state,
                                 gpointer user_data) {
    (void)controller;
    (void)keycode;
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(user_data);
    if (!self) {
        return FALSE;
    }

    bool ctrl = (state & GDK_CONTROL_MASK) != 0;
    bool shift = (state & GDK_SHIFT_MASK) != 0;

    if (ctrl && shift && (keyval == GDK_KEY_C || keyval == GDK_KEY_c)) {
        on_tw_copy_activate(NULL, NULL, self);
        return TRUE;
    }
    if (ctrl && (keyval == GDK_KEY_plus || keyval == GDK_KEY_equal || keyval == GDK_KEY_KP_Add)) {
        self->font_size_pt += 1;
        crem_tw_apply_font(self);
        return TRUE;
    }
    if (ctrl && (keyval == GDK_KEY_minus || keyval == GDK_KEY_KP_Subtract)) {
        if (self->font_size_pt > 7) {
            self->font_size_pt -= 1;
            crem_tw_apply_font(self);
        }
        return TRUE;
    }

    if (!self->running || self->master_fd < 0) {
        return FALSE;
    }

    if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) {
        crem_terminal_widget_write_to_pty(self, "\r", 1);
        return TRUE;
    }
    if (keyval == GDK_KEY_BackSpace) {
        crem_terminal_widget_write_to_pty(self, "\x7f", 1);
        return TRUE;
    }
    if (keyval == GDK_KEY_Tab || keyval == GDK_KEY_KP_Tab) {
        crem_terminal_widget_write_to_pty(self, "\t", 1);
        return TRUE;
    }
    if (keyval == GDK_KEY_Escape) {
        crem_terminal_widget_write_to_pty(self, "\x1b", 1);
        return TRUE;
    }
    if (keyval == GDK_KEY_Up) {
        crem_terminal_widget_write_to_pty(self, "\x1b[A", 3);
        return TRUE;
    }
    if (keyval == GDK_KEY_Down) {
        crem_terminal_widget_write_to_pty(self, "\x1b[B", 3);
        return TRUE;
    }
    if (keyval == GDK_KEY_Right) {
        crem_terminal_widget_write_to_pty(self, "\x1b[C", 3);
        return TRUE;
    }
    if (keyval == GDK_KEY_Left) {
        crem_terminal_widget_write_to_pty(self, "\x1b[D", 3);
        return TRUE;
    }

    if (ctrl && !shift && keyval >= 'a' && keyval <= 'z') {
        char ch = (char)(keyval - 'a' + 1);
        crem_terminal_widget_write_to_pty(self, &ch, 1);
        return TRUE;
    }
    if (ctrl && !shift && keyval >= 'A' && keyval <= 'Z') {
        char ch = (char)(keyval - 'A' + 1);
        crem_terminal_widget_write_to_pty(self, &ch, 1);
        return TRUE;
    }

    guint32 ch32 = gdk_keyval_to_unicode(keyval);
    if (ch32 != 0 && g_unichar_isgraph(ch32)) {
        char utf8[8];
        int len = g_unichar_to_utf8(ch32, utf8);
        if (len > 0) {
            crem_terminal_widget_write_to_pty(self, utf8, (size_t)len);
            return TRUE;
        }
    }

    return FALSE;
}

static void crem_terminal_widget_dispose(GObject *object) {
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(object);
    if (self->start_idle_id > 0) {
        g_source_remove(self->start_idle_id);
        self->start_idle_id = 0;
    }
    crem_terminal_widget_stop_shell(self);
    G_OBJECT_CLASS(crem_terminal_widget_parent_class)->dispose(object);
}

static void crem_terminal_widget_finalize(GObject *object) {
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(object);
    free(self->working_directory);
    self->working_directory = NULL;
    G_OBJECT_CLASS(crem_terminal_widget_parent_class)->finalize(object);
}

static void crem_terminal_widget_class_init(CremTerminalWidgetClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = crem_terminal_widget_dispose;
    object_class->finalize = crem_terminal_widget_finalize;

    terminal_widget_signals[SIG_PROCESS_STARTED] = g_signal_new(
        "process-started",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_INT64
    );

    terminal_widget_signals[SIG_PROCESS_FINISHED] = g_signal_new(
        "process-finished",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_INT
    );

    terminal_widget_signals[SIG_NEW_TERMINAL_REQUESTED] = g_signal_new(
        "new-terminal-requested",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0
    );

    terminal_widget_signals[SIG_CLOSE_REQUESTED] = g_signal_new(
        "close-requested",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0
    );
}

static void crem_terminal_widget_init(CremTerminalWidget *self) {
    self->working_directory = NULL;
    self->master_fd = -1;
    self->child_pid = -1;
    self->io_channel = NULL;
    self->io_watch_id = 0;
    self->start_idle_id = 0;
    self->running = false;
    self->font_size_pt = 10;
    self->cols = 80;
    self->rows = 24;

    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_box_set_spacing(GTK_BOX(self), 0);

    self->scrolled_window = gtk_scrolled_window_new();
    gtk_widget_set_hexpand(self->scrolled_window, TRUE);
    gtk_widget_set_vexpand(self->scrolled_window, TRUE);

    self->text_view = gtk_text_view_new();
    gtk_widget_set_name(self->text_view, "terminalView");
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(self->text_view), TRUE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(self->text_view), TRUE);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(self->text_view), FALSE);
    gtk_widget_set_hexpand(self->text_view, TRUE);
    gtk_widget_set_vexpand(self->text_view, TRUE);

    self->buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(self->text_view));
    self->error_tag = gtk_text_buffer_create_tag(self->buffer,
                                                 "term-err",
                                                 "foreground", "#f14c4c",
                                                 NULL);
    self->status_tag = gtk_text_buffer_create_tag(self->buffer,
                                                  "term-status",
                                                  "foreground", "#808080",
                                                  NULL);

    crem_tw_apply_font(self);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(self->scrolled_window), self->text_view);
    gtk_box_append(GTK_BOX(self), self->scrolled_window);

    GSimpleActionGroup *group = g_simple_action_group_new();

    struct {
        const char *name;
        GCallback cb;
    } actions[] = {
        { "copy", G_CALLBACK(on_tw_copy_activate) },
        { "paste", G_CALLBACK(on_tw_paste_activate) },
        { "select-all", G_CALLBACK(on_tw_select_all_activate) },
        { "clear", G_CALLBACK(on_tw_clear_activate) },
        { "restart", G_CALLBACK(on_tw_restart_activate) },
        { "new-terminal", G_CALLBACK(on_tw_new_terminal_activate) },
        { "close-terminal", G_CALLBACK(on_tw_close_terminal_activate) },
    };

    for (size_t i = 0; i < sizeof(actions) / sizeof(actions[0]); ++i) {
        GSimpleAction *act = g_simple_action_new(actions[i].name, NULL);
        g_signal_connect(act, "activate", actions[i].cb, self);
        g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(act));
        g_object_unref(act);
    }

    gtk_widget_insert_action_group(GTK_WIDGET(self), "term", G_ACTION_GROUP(group));
    g_object_unref(group);

    GtkEventController *key_ctrl = gtk_event_controller_key_new();
    g_signal_connect(key_ctrl, "key-pressed", G_CALLBACK(on_tw_key_pressed), self);
    gtk_widget_add_controller(self->text_view, key_ctrl);

    GtkGesture *right_click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(right_click), GDK_BUTTON_SECONDARY);
    g_signal_connect(right_click, "pressed", G_CALLBACK(on_tw_right_click), self);
    gtk_widget_add_controller(self->text_view, GTK_EVENT_CONTROLLER(right_click));
}

GtkWidget *crem_terminal_widget_new(GtkWidget *parent, const char *working_directory) {
    (void)parent;
    GtkWidget *widget = g_object_new(CREM_TYPE_TERMINAL_WIDGET, NULL);
    CremTerminalWidget *self = CREM_TERMINAL_WIDGET(widget);

    const char *wd = (working_directory && working_directory[0] != '\0')
        ? working_directory
        : g_get_home_dir();
    self->working_directory = crem_tw_strdup(wd);

    crem_tw_schedule_start(self);
    return widget;
}

bool crem_terminal_widget_is_running(CremTerminalWidget *self) {
    return self ? self->running : false;
}

void crem_terminal_widget_stop_shell(CremTerminalWidget *self) {
    if (!self) {
        return;
    }
    if (self->child_pid > 0) {
        kill(self->child_pid, SIGTERM);
        int status = 0;
        if (waitpid(self->child_pid, &status, WNOHANG) == 0) {
            usleep(50000);
            if (waitpid(self->child_pid, &status, WNOHANG) == 0) {
                kill(self->child_pid, SIGKILL);
                (void)waitpid(self->child_pid, &status, 0);
            }
        }
        self->child_pid = -1;
    }
    crem_tw_cleanup_pty(self);
}

void crem_terminal_widget_restart_shell(CremTerminalWidget *self) {
    if (!self) {
        return;
    }
    crem_terminal_widget_stop_shell(self);
    if (self->buffer) {
        gtk_text_buffer_set_text(self->buffer, "", 0);
    }
    crem_tw_schedule_start(self);
}

ssize_t crem_terminal_widget_write_to_pty(CremTerminalWidget *self, const void *data, size_t len) {
    if (!self || !self->running || self->master_fd < 0 || !data || len == 0) {
        return 0;
    }
    const uint8_t *ptr = (const uint8_t *)data;
    size_t written_total = 0;
    while (written_total < len) {
        ssize_t n = write(self->master_fd, ptr + written_total, len - written_total);
        if (n > 0) {
            written_total += (size_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    return (ssize_t)written_total;
}

bool crem_terminal_widget_resize_pty(CremTerminalWidget *self, int cols, int rows) {
    if (!self || cols <= 0 || rows <= 0) {
        return false;
    }
    self->cols = cols;
    self->rows = rows;
    if (!self->running || self->master_fd < 0) {
        return true;
    }
    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    ws.ws_col = (unsigned short)cols;
    ws.ws_row = (unsigned short)rows;
    return ioctl(self->master_fd, TIOCSWINSZ, &ws) == 0;
}
