/*
 * This file is part of the Cremniy IDE source code.
 *
 * Copyright (c) 2026 Cremniy IDE
 * SPDX-License-Identifier: GPL-3.0 license
 *
 * Repository:
 * https://github.com/munirov/cremniy
 *
 * Modified by Ilya (https://github.com/kykyrudza) on 2026-05-12
 */

#include "recent_projects_page.h"

#include <gio/gio.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "../ProjectCard/project_card.h"
#include "projects_history_manager.h"

struct _CremRecentProjectsPage {
    GtkBox parent_instance;

    GtkWidget *scroll_area;
    GtkWidget *cards_box;
    GtkWidget *stretch_spacer;
    GtkWidget *toolbar;
};

G_DEFINE_FINAL_TYPE(CremRecentProjectsPage, crem_recent_projects_page, GTK_TYPE_BOX)

enum {
    SIG_OPEN_PROJECT_REQUESTED,
    SIG_NEW_PROJECT_REQUESTED,
    N_SIGNALS
};

static guint recent_signals[N_SIGNALS] = { 0 };

static char *crem_strdup(const char *s) {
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

static void crem_clear_cards(CremRecentProjectsPage *self) {
    if (!self || !self->cards_box) {
        return;
    }

    GtkWidget *child = gtk_widget_get_first_child(self->cards_box);
    while (child) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        if (child != self->stretch_spacer) {
            gtk_box_remove(GTK_BOX(self->cards_box), child);
        }
        child = next;
    }
}

static void on_card_open_requested(GtkWidget *card, const char *path, gpointer user_data) {
    (void)card;
    CremRecentProjectsPage *self = CREM_RECENT_PROJECTS_PAGE(user_data);
    if (self) {
        g_signal_emit(self, recent_signals[SIG_OPEN_PROJECT_REQUESTED], 0, path ? path : "");
    }
}

static void on_card_remove_requested(GtkWidget *card, const char *path, gpointer user_data) {
    (void)card;
    CremRecentProjectsPage *self = CREM_RECENT_PROJECTS_PAGE(user_data);
    if (!self) {
        return;
    }
    if (path && path[0] != '\0') {
        crem_projects_history_manager_remove_project(path);
    }
    crem_recent_projects_page_reload(self);
}

static void on_open_folder_dialog_finished(GObject *source_object,
                                           GAsyncResult *res,
                                           gpointer user_data) {
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source_object);
    CremRecentProjectsPage *self = CREM_RECENT_PROJECTS_PAGE(user_data);
    if (!self) {
        return;
    }

    GError *err = NULL;
    GFile *folder = gtk_file_dialog_select_folder_finish(dialog, res, &err);
    if (folder) {
        char *path = g_file_get_path(folder);
        if (path && path[0] != '\0') {
            char *dup_path = crem_strdup(path);
            g_signal_emit(self,
                          recent_signals[SIG_OPEN_PROJECT_REQUESTED],
                          0,
                          dup_path ? dup_path : path);
            free(dup_path);
        }
        g_free(path);
        g_object_unref(folder);
    }
    if (err) {
        g_error_free(err);
    }
    g_object_unref(self);
}

static void on_open_button_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    CremRecentProjectsPage *self = CREM_RECENT_PROJECTS_PAGE(user_data);
    if (!self) {
        return;
    }

    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Open Project");
    gtk_file_dialog_set_modal(dialog, TRUE);

    const char *home = g_get_home_dir();
    if (home && home[0] != '\0') {
        GFile *initial_folder = g_file_new_for_path(home);
        gtk_file_dialog_set_initial_folder(dialog, initial_folder);
        g_object_unref(initial_folder);
    }

    GtkWindow *parent_win = NULL;
    GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(self));
    if (root && GTK_IS_WINDOW(root)) {
        parent_win = GTK_WINDOW(root);
    }

    gtk_file_dialog_select_folder(dialog,
                                  parent_win,
                                  NULL,
                                  on_open_folder_dialog_finished,
                                  g_object_ref(self));
    g_object_unref(dialog);
}

static void on_create_button_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    CremRecentProjectsPage *self = CREM_RECENT_PROJECTS_PAGE(user_data);
    if (self) {
        g_signal_emit(self, recent_signals[SIG_NEW_PROJECT_REQUESTED], 0);
    }
}

static void crem_recent_projects_page_class_init(CremRecentProjectsPageClass *klass) {
    recent_signals[SIG_OPEN_PROJECT_REQUESTED] = g_signal_new(
        "open-project-requested",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING
    );

    recent_signals[SIG_NEW_PROJECT_REQUESTED] = g_signal_new(
        "new-project-requested",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0
    );
}

static void crem_recent_projects_page_init(CremRecentProjectsPage *self) {
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_box_set_spacing(GTK_BOX(self), 0);

    self->scroll_area = gtk_scrolled_window_new();
    gtk_widget_set_name(self->scroll_area, "CardsScrollArea");
    gtk_widget_set_vexpand(self->scroll_area, TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(self->scroll_area),
                                   GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);

    self->cards_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_set_spacing(GTK_BOX(self->cards_box), 0);

    self->stretch_spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(self->stretch_spacer, TRUE);
    gtk_box_append(GTK_BOX(self->cards_box), self->stretch_spacer);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(self->scroll_area), self->cards_box);
    gtk_box_append(GTK_BOX(self), self->scroll_area);

    self->toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_name(self->toolbar, "WelcomeToolbar");
    gtk_widget_set_size_request(self->toolbar, -1, 48);
    gtk_widget_set_margin_start(self->toolbar, 12);
    gtk_widget_set_margin_end(self->toolbar, 12);

    GtkWidget *toolbar_spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(toolbar_spacer, TRUE);
    gtk_box_append(GTK_BOX(self->toolbar), toolbar_spacer);

    GtkWidget *open_btn = gtk_button_new_with_label("Open...");
    GtkWidget *create_btn = gtk_button_new_with_label("New Project");

    gtk_box_append(GTK_BOX(self->toolbar), open_btn);
    gtk_box_append(GTK_BOX(self->toolbar), create_btn);
    gtk_box_append(GTK_BOX(self), self->toolbar);

    g_signal_connect(open_btn, "clicked", G_CALLBACK(on_open_button_clicked), self);
    g_signal_connect(create_btn, "clicked", G_CALLBACK(on_create_button_clicked), self);

    crem_recent_projects_page_reload(self);
}

GtkWidget *crem_recent_projects_page_new(void) {
    return g_object_new(CREM_TYPE_RECENT_PROJECTS_PAGE, NULL);
}

void crem_recent_projects_page_reload(CremRecentProjectsPage *self) {
    if (!self || !self->cards_box) {
        return;
    }

    crem_clear_cards(self);

    CremRecentProject *projects = NULL;
    size_t project_count = 0;
    if (!crem_projects_history_manager_load(&projects, &project_count) || !projects) {
        return;
    }

    for (size_t i = 0; i < project_count; ++i) {
        GtkWidget *card = crem_project_card_new(&projects[i]);
        if (!card) {
            continue;
        }
        g_signal_connect(card, "open-requested", G_CALLBACK(on_card_open_requested), self);
        g_signal_connect(card, "remove-requested", G_CALLBACK(on_card_remove_requested), self);
        gtk_box_insert_child_after(GTK_BOX(self->cards_box), card, NULL);
    }

    crem_recent_projects_list_free(projects, project_count);
}
