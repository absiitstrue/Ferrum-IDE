#pragma once

#include <glib.h>
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "terminalwidget.h"

G_BEGIN_DECLS

#define CREM_TYPE_TERMINAL_PANEL (crem_terminal_panel_get_type())
G_DECLARE_FINAL_TYPE(CremTerminalPanel, crem_terminal_panel, CREM, TERMINAL_PANEL, GtkBox)

struct _CremTerminalPanel {
    GtkBox parent_instance;

    char *working_directory;
    char *project_name;
    int next_terminal_number;

    GtkWidget *notebook;
    GtkWidget *new_button;
    GtkWidget *close_button;
    GPtrArray *tabs;
};

enum {
    CREM_TERMINAL_PANEL_SIG_CLOSE_REQUESTED,
    CREM_TERMINAL_PANEL_N_SIGNALS
};

static guint crem_terminal_panel_signals[CREM_TERMINAL_PANEL_N_SIGNALS] = { 0 };

G_DEFINE_FINAL_TYPE(CremTerminalPanel, crem_terminal_panel, GTK_TYPE_BOX)

static char *crem_term_strdup(const char *s) {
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

static GtkWidget *crem_term_create_button(const char *icon_name,
                                          const char *fallback_text,
                                          const char *tooltip) {
    GtkWidget *btn = gtk_button_new();
    char *resource_path = g_strdup_printf("/icons/phoicons/icons/%s.svg",
                                          icon_name ? icon_name : "");
    GBytes *bytes = NULL;
    if (resource_path) {
        bytes = g_resources_lookup_data(resource_path, G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
    }

    if (bytes) {
        GtkWidget *img = gtk_image_new_from_resource(resource_path);
        gtk_button_set_child(GTK_BUTTON(btn), img);
        g_bytes_unref(bytes);
    } else {
        GtkWidget *lbl = gtk_label_new(fallback_text ? fallback_text : "");
        gtk_button_set_child(GTK_BUTTON(btn), lbl);
    }

    g_free(resource_path);

    gtk_widget_set_size_request(btn, 28, 28);
    gtk_button_set_has_frame(GTK_BUTTON(btn), FALSE);
    if (tooltip && tooltip[0] != '\0') {
        gtk_widget_set_tooltip_text(btn, tooltip);
    }
    return btn;
}

static GtkWidget *crem_term_current_widget(CremTerminalPanel *self) {
    if (!self || !self->notebook) {
        return NULL;
    }
    gint page = gtk_notebook_get_current_page(GTK_NOTEBOOK(self->notebook));
    if (page < 0) {
        return NULL;
    }
    return gtk_notebook_get_nth_page(GTK_NOTEBOOK(self->notebook), page);
}

static void crem_term_update_actions(CremTerminalPanel *self) {
    if (!self || !self->close_button) {
        return;
    }
    gtk_widget_set_sensitive(self->close_button,
                             crem_term_current_widget(self) != NULL ? TRUE : FALSE);
}

static void crem_term_focus_active(CremTerminalPanel *self) {
    GtkWidget *cur = crem_term_current_widget(self);
    if (cur) {
        gtk_widget_grab_focus(cur);
    }
}

static void crem_term_close_tab_at(CremTerminalPanel *self, int index) {
    if (!self || !self->notebook) {
        return;
    }
    gint n_pages = gtk_notebook_get_n_pages(GTK_NOTEBOOK(self->notebook));
    if (index < 0 || index >= n_pages) {
        return;
    }

    GtkWidget *child = gtk_notebook_get_nth_page(GTK_NOTEBOOK(self->notebook), index);
    if (child && self->tabs) {
        g_ptr_array_remove(self->tabs, child);
    }

    gtk_notebook_remove_page(GTK_NOTEBOOK(self->notebook), index);

    if (gtk_notebook_get_n_pages(GTK_NOTEBOOK(self->notebook)) == 0) {
        g_signal_emit(self,
                      crem_terminal_panel_signals[CREM_TERMINAL_PANEL_SIG_CLOSE_REQUESTED],
                      0);
        return;
    }

    crem_term_update_actions(self);
    crem_term_focus_active(self);
}

static void on_tab_close_clicked(GtkButton *btn, gpointer user_data) {
    CremTerminalPanel *self = CREM_TERMINAL_PANEL(user_data);
    if (!self || !self->notebook || !btn) {
        return;
    }

    GtkWidget *term_widget = GTK_WIDGET(g_object_get_data(G_OBJECT(btn), "crem-term-widget"));
    if (!term_widget) {
        return;
    }

    gint idx = gtk_notebook_page_num(GTK_NOTEBOOK(self->notebook), term_widget);
    if (idx >= 0) {
        crem_term_close_tab_at(self, idx);
    }
}

static void on_terminal_close_requested(GtkWidget *terminal, gpointer user_data) {
    CremTerminalPanel *self = CREM_TERMINAL_PANEL(user_data);
    if (!self || !self->notebook || !terminal) {
        return;
    }

    gint idx = gtk_notebook_page_num(GTK_NOTEBOOK(self->notebook), terminal);
    if (idx >= 0) {
        crem_term_close_tab_at(self, idx);
    }
}

static void crem_term_spawn_new(CremTerminalPanel *self) {
    if (!self || !self->notebook) {
        return;
    }

    int term_num = self->next_terminal_number++;
    const char *wd = (self->working_directory && self->working_directory[0] != '\0')
        ? self->working_directory
        : g_get_home_dir();
    const char *proj = (self->project_name && self->project_name[0] != '\0')
        ? self->project_name
        : "terminal";

    GtkWidget *terminal = crem_terminal_widget_new(GTK_WIDGET(self->notebook), wd);
    if (!terminal) {
        return;
    }

    char *title_text = g_strdup_printf("[%d] %s", term_num, proj);
    GtkWidget *tab_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *tab_label = gtk_label_new(title_text ? title_text : "");
    gtk_label_set_ellipsize(GTK_LABEL(tab_label), PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(tab_box), tab_label);

    GtkWidget *tab_close = gtk_button_new_from_icon_name("window-close-symbolic");
    gtk_button_set_has_frame(GTK_BUTTON(tab_close), FALSE);
    g_object_set_data(G_OBJECT(tab_close), "crem-term-widget", terminal);
    gtk_box_append(GTK_BOX(tab_box), tab_close);

    gint page_idx = gtk_notebook_append_page(GTK_NOTEBOOK(self->notebook), terminal, tab_box);
    gtk_notebook_set_tab_reorderable(GTK_NOTEBOOK(self->notebook), terminal, TRUE);
    if (wd) {
        gtk_notebook_set_menu_label_text(GTK_NOTEBOOK(self->notebook), terminal, wd);
        gtk_widget_set_tooltip_text(tab_box, wd);
    }

    if (self->tabs) {
        g_ptr_array_add(self->tabs, terminal);
    }

    g_signal_connect(tab_close, "clicked", G_CALLBACK(on_tab_close_clicked), self);
    g_signal_connect_swapped(terminal, "new-terminal-requested",
                             G_CALLBACK(crem_term_spawn_new), self);
    g_signal_connect(terminal, "close-requested",
                     G_CALLBACK(on_terminal_close_requested), self);

    if (page_idx >= 0) {
        gtk_notebook_set_current_page(GTK_NOTEBOOK(self->notebook), page_idx);
    }

    g_free(title_text);
    crem_term_update_actions(self);
    gtk_widget_grab_focus(terminal);
}

static void on_term_new_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    crem_term_spawn_new(CREM_TERMINAL_PANEL(user_data));
}

static void on_term_close_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    CremTerminalPanel *self = CREM_TERMINAL_PANEL(user_data);
    if (!self || !self->notebook) {
        return;
    }
    crem_term_close_tab_at(self, gtk_notebook_get_current_page(GTK_NOTEBOOK(self->notebook)));
}

static void on_term_page_switched(GtkNotebook *notebook,
                                  GtkWidget *page,
                                  guint page_num,
                                  gpointer user_data) {
    (void)notebook;
    (void)page;
    (void)page_num;
    CremTerminalPanel *self = CREM_TERMINAL_PANEL(user_data);
    crem_term_update_actions(self);
    crem_term_focus_active(self);
}

static void crem_terminal_panel_finalize(GObject *object) {
    CremTerminalPanel *self = CREM_TERMINAL_PANEL(object);
    free(self->working_directory);
    self->working_directory = NULL;
    free(self->project_name);
    self->project_name = NULL;
    if (self->tabs) {
        g_ptr_array_free(self->tabs, TRUE);
        self->tabs = NULL;
    }
    G_OBJECT_CLASS(crem_terminal_panel_parent_class)->finalize(object);
}

static void crem_terminal_panel_class_init(CremTerminalPanelClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->finalize = crem_terminal_panel_finalize;

    crem_terminal_panel_signals[CREM_TERMINAL_PANEL_SIG_CLOSE_REQUESTED] = g_signal_new(
        "close-requested",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0
    );
}

static void crem_terminal_panel_init(CremTerminalPanel *self) {
    self->working_directory = NULL;
    self->project_name = NULL;
    self->next_terminal_number = 1;
    self->new_button = NULL;
    self->close_button = NULL;
    self->tabs = g_ptr_array_new();

    gtk_widget_set_name(GTK_WIDGET(self), "terminalPanel");
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_box_set_spacing(GTK_BOX(self), 0);

    self->notebook = gtk_notebook_new();
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(self->notebook), TRUE);
    gtk_widget_set_hexpand(self->notebook, TRUE);
    gtk_widget_set_vexpand(self->notebook, TRUE);
    gtk_box_append(GTK_BOX(self), self->notebook);

    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_margin_end(actions, 4);

    self->new_button = crem_term_create_button("plus", "+", "New Terminal");
    self->close_button = crem_term_create_button("trash", "×", "Kill Terminal");

    gtk_box_append(GTK_BOX(actions), self->new_button);
    gtk_box_append(GTK_BOX(actions), self->close_button);
    gtk_notebook_set_action_widget(GTK_NOTEBOOK(self->notebook), actions, GTK_PACK_END);

    g_signal_connect(self->new_button, "clicked", G_CALLBACK(on_term_new_clicked), self);
    g_signal_connect(self->close_button, "clicked", G_CALLBACK(on_term_close_clicked), self);
    g_signal_connect(self->notebook, "switch-page", G_CALLBACK(on_term_page_switched), self);
}

static inline GtkWidget *crem_terminal_panel_new(const char *working_directory, GtkWidget *parent) {
    (void)parent;
    GtkWidget *widget = g_object_new(CREM_TYPE_TERMINAL_PANEL, NULL);
    CremTerminalPanel *self = CREM_TERMINAL_PANEL(widget);

    const char *wd = (working_directory && working_directory[0] != '\0')
        ? working_directory
        : g_get_home_dir();
    self->working_directory = crem_term_strdup(wd);

    gchar *base = g_path_get_basename(wd);
    const char *app_name = g_get_application_name();
    if (base && base[0] != '\0' && strcmp(base, "/") != 0) {
        self->project_name = crem_term_strdup(base);
    } else if (app_name && app_name[0] != '\0') {
        self->project_name = crem_term_strdup(app_name);
    } else {
        self->project_name = crem_term_strdup("terminal");
    }
    g_free(base);

    crem_term_spawn_new(self);
    return widget;
}

G_END_DECLS
