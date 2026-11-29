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

#include "create_project_page.h"

#include <gio/gio.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "widgets/clickablelineedit.h"

struct _CremCreateProjectPage {
    GtkBox parent_instance;

    GtkWidget *name_label;
    GtkWidget *name_entry;

    GtkWidget *lang_label;
    GtkWidget *lang_dropdown;
    GtkStringList *lang_model;

    GtkWidget *path_label;
    GtkWidget *path_entry;

    GtkWidget *info_label;
};

G_DEFINE_FINAL_TYPE(CremCreateProjectPage, crem_create_project_page, GTK_TYPE_BOX)

enum {
    SIG_BACK_REQUESTED,
    SIG_PROJECT_CREATED,
    N_SIGNALS
};

static guint page_signals[N_SIGNALS] = { 0 };

static bool crem_is_valid_project_name(const char *s) {
    if (!s || s[0] == '\0') {
        return false;
    }
    for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; ++p) {
        unsigned char c = *p;
        bool is_alpha = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        bool is_digit = (c >= '0' && c <= '9');
        bool is_punct = (c == '_' || c == '-');
        if (!is_alpha && !is_digit && !is_punct) {
            return false;
        }
    }
    return true;
}

static void crem_set_widget_error_class(GtkWidget *widget, gboolean error) {
    if (!widget) {
        return;
    }
    if (error) {
        gtk_widget_add_css_class(widget, "error");
    } else {
        gtk_widget_remove_css_class(widget, "error");
    }
}

static void crem_reset_errors(CremCreateProjectPage *self) {
    if (!self) {
        return;
    }
    if (self->info_label) {
        gtk_widget_set_visible(self->info_label, FALSE);
    }
    crem_set_widget_error_class(self->name_label, FALSE);
    crem_set_widget_error_class(self->lang_label, FALSE);
    crem_set_widget_error_class(self->path_label, FALSE);
}

static void crem_set_field_error(CremCreateProjectPage *self,
                                   GtkWidget *label,
                                   const char *message) {
    if (!self) {
        return;
    }
    crem_set_widget_error_class(label, TRUE);
    if (self->info_label) {
        gtk_label_set_text(GTK_LABEL(self->info_label), message ? message : "");
        gtk_widget_set_visible(self->info_label, TRUE);
    }
}

static void on_name_entry_changed(GtkEditable *editable, gpointer user_data) {
    CremCreateProjectPage *self = CREM_CREATE_PROJECT_PAGE(user_data);
    if (!self || !editable) {
        return;
    }
    const char *text = gtk_editable_get_text(editable);
    if (!text || text[0] == '\0') {
        return;
    }

    size_t len = strlen(text);
    char *filtered = malloc(len + 1);
    if (!filtered) {
        return;
    }

    size_t out_pos = 0;
    bool changed = false;
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)text[i];
        bool ok = ((c >= 'A' && c <= 'Z') ||
                   (c >= 'a' && c <= 'z') ||
                   (c >= '0' && c <= '9') ||
                   (c == '_' || c == '-'));
        if (ok) {
            filtered[out_pos++] = (char)c;
        } else {
            changed = true;
        }
    }
    filtered[out_pos] = '\0';

    if (changed) {
        g_signal_handlers_block_by_func(editable, G_CALLBACK(on_name_entry_changed), user_data);
        int cursor_pos = gtk_editable_get_position(editable);
        gtk_editable_set_text(editable, filtered);
        if (cursor_pos > (int)out_pos) {
            cursor_pos = (int)out_pos;
        }
        gtk_editable_set_position(editable, cursor_pos);
        g_signal_handlers_unblock_by_func(editable, G_CALLBACK(on_name_entry_changed), user_data);
    }

    free(filtered);
}

static void on_folder_dialog_finished(GObject *source_object,
                                     GAsyncResult *res,
                                     gpointer user_data) {
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source_object);
    CremCreateProjectPage *self = CREM_CREATE_PROJECT_PAGE(user_data);
    if (!self) {
        return;
    }

    GError *err = NULL;
    GFile *folder = gtk_file_dialog_select_folder_finish(dialog, res, &err);
    if (folder) {
        char *path = g_file_get_path(folder);
        if (path) {
            if (self->path_entry) {
                crem_clickable_line_edit_set_text(self->path_entry, path);
            }
            g_free(path);
        }
        g_object_unref(folder);
    }
    if (err) {
        g_error_free(err);
    }
    g_object_unref(self);
}

static void on_path_entry_clicked(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    CremCreateProjectPage *self = CREM_CREATE_PROJECT_PAGE(user_data);
    if (!self) {
        return;
    }

    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Choose Location");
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
                                  on_folder_dialog_finished,
                                  g_object_ref(self));
    g_object_unref(dialog);
}

static void on_back_button_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    CremCreateProjectPage *self = CREM_CREATE_PROJECT_PAGE(user_data);
    if (self) {
        g_signal_emit(self, page_signals[SIG_BACK_REQUESTED], 0);
    }
}

static void on_create_button_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    CremCreateProjectPage *self = CREM_CREATE_PROJECT_PAGE(user_data);
    if (!self) {
        return;
    }

    crem_reset_errors(self);

    const char *raw_name = self->name_entry ? gtk_editable_get_text(GTK_EDITABLE(self->name_entry)) : "";
    gchar *trimmed_name = g_strdup(raw_name ? raw_name : "");
    g_strstrip(trimmed_name);

    if (trimmed_name[0] == '\0' || !crem_is_valid_project_name(trimmed_name)) {
        crem_set_field_error(self, self->name_label, "Please enter a project name");
        g_free(trimmed_name);
        return;
    }

    const char *loc_text = self->path_entry ? crem_clickable_line_edit_get_text(self->path_entry) : "";
    if (!loc_text || loc_text[0] == '\0' || !g_file_test(loc_text, G_FILE_TEST_IS_DIR)) {
        crem_set_field_error(self, self->path_label, "Please choose a valid directory");
        g_free(trimmed_name);
        return;
    }

    gchar *new_path = g_build_filename(loc_text, trimmed_name, NULL);
    g_free(trimmed_name);

    if (g_file_test(new_path, G_FILE_TEST_EXISTS)) {
        crem_set_field_error(self, self->name_label, "A folder with this name already exists");
        g_free(new_path);
        return;
    }

    if (g_mkdir_with_parents(new_path, 0755) != 0) {
        if (self->info_label) {
            gtk_label_set_text(GTK_LABEL(self->info_label), "Failed to create project directory");
            gtk_widget_set_visible(self->info_label, TRUE);
        }
        g_free(new_path);
        return;
    }

    const char *lang_name = "C";
    if (self->lang_dropdown) {
        guint idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(self->lang_dropdown));
        if (self->lang_model && idx < g_list_model_get_n_items(G_LIST_MODEL(self->lang_model))) {
            const char *item = gtk_string_list_get_string(self->lang_model, idx);
            if (item && item[0] != '\0') {
                lang_name = item;
            }
        }
    }

    g_signal_emit(self, page_signals[SIG_PROJECT_CREATED], 0, new_path, lang_name);
    g_free(new_path);
}

static void crem_create_project_page_finalize(GObject *object) {
    CremCreateProjectPage *self = CREM_CREATE_PROJECT_PAGE(object);
    self->lang_model = NULL;
    G_OBJECT_CLASS(crem_create_project_page_parent_class)->finalize(object);
}

static void crem_create_project_page_class_init(CremCreateProjectPageClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->finalize = crem_create_project_page_finalize;

    page_signals[SIG_BACK_REQUESTED] = g_signal_new(
        "back-requested",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0
    );

    page_signals[SIG_PROJECT_CREATED] = g_signal_new(
        "project-created",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL,
        G_TYPE_NONE, 2, G_TYPE_STRING, G_TYPE_STRING
    );
}

static void crem_create_project_page_init(CremCreateProjectPage *self) {
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_widget_set_name(GTK_WIDGET(self), "CreateProjectPage");
    gtk_widget_set_margin_start(GTK_WIDGET(self), 40);
    gtk_widget_set_margin_end(GTK_WIDGET(self), 40);
    gtk_widget_set_margin_top(GTK_WIDGET(self), 40);
    gtk_widget_set_margin_bottom(GTK_WIDGET(self), 40);
    gtk_box_set_spacing(GTK_BOX(self), 0);

    /* Title */
    GtkWidget *title = gtk_label_new("New Project");
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    gtk_widget_add_css_class(title, "title-2");
    gtk_box_append(GTK_BOX(self), title);

    GtkWidget *title_spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(title_spacer, -1, 24);
    gtk_box_append(GTK_BOX(self), title_spacer);

    /* Grid */
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);

    self->name_label = gtk_label_new("Project Name");
    gtk_widget_set_halign(self->name_label, GTK_ALIGN_START);

    self->name_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(self->name_entry), "my-project");
    gtk_widget_set_hexpand(self->name_entry, TRUE);
    g_signal_connect(self->name_entry, "changed", G_CALLBACK(on_name_entry_changed), self);

    gtk_grid_attach(GTK_GRID(grid), self->name_label, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), self->name_entry, 1, 0, 1, 1);

    self->lang_label = gtk_label_new("Language");
    gtk_widget_set_halign(self->lang_label, GTK_ALIGN_START);

    const char *const langs[] = { "C", "C++", "ASM", "C + ASM", "Rust", "Custom", NULL };
    self->lang_model = gtk_string_list_new(langs);
    self->lang_dropdown = gtk_drop_down_new(G_LIST_MODEL(self->lang_model), NULL);
    gtk_widget_set_hexpand(self->lang_dropdown, TRUE);

    gtk_grid_attach(GTK_GRID(grid), self->lang_label, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), self->lang_dropdown, 1, 1, 1, 1);

    self->path_label = gtk_label_new("Location");
    gtk_widget_set_halign(self->path_label, GTK_ALIGN_START);

    self->path_entry = crem_clickable_line_edit_new();
    crem_clickable_line_edit_set_read_only(self->path_entry, true);
    crem_clickable_line_edit_set_placeholder_text(self->path_entry, "Click to choose directory...");
    gtk_widget_set_hexpand(self->path_entry, TRUE);
    g_signal_connect(self->path_entry, "clicked", G_CALLBACK(on_path_entry_clicked), self);

    gtk_grid_attach(GTK_GRID(grid), self->path_label, 0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), self->path_entry, 1, 2, 1, 1);

    gtk_box_append(GTK_BOX(self), grid);

    /* Stretch */
    GtkWidget *stretch_spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(stretch_spacer, TRUE);
    gtk_box_append(GTK_BOX(self), stretch_spacer);

    /* Error label */
    self->info_label = gtk_label_new("");
    gtk_widget_set_name(self->info_label, "CreateProjectInfoLabel");
    gtk_label_set_justify(GTK_LABEL(self->info_label), GTK_JUSTIFY_CENTER);
    gtk_widget_set_halign(self->info_label, GTK_ALIGN_CENTER);
    gtk_widget_set_visible(self->info_label, FALSE);
    gtk_box_append(GTK_BOX(self), self->info_label);

    GtkWidget *err_spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(err_spacer, -1, 8);
    gtk_box_append(GTK_BOX(self), err_spacer);

    /* Buttons */
    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_END);

    GtkWidget *back_btn = gtk_button_new_with_label("Back");
    GtkWidget *create_btn = gtk_button_new_with_label("Create Project");

    gtk_box_append(GTK_BOX(btn_box), back_btn);
    gtk_box_append(GTK_BOX(btn_box), create_btn);
    gtk_box_append(GTK_BOX(self), btn_box);

    g_signal_connect(back_btn, "clicked", G_CALLBACK(on_back_button_clicked), self);
    g_signal_connect(create_btn, "clicked", G_CALLBACK(on_create_button_clicked), self);
}

GtkWidget *crem_create_project_page_new(void) {
    return g_object_new(CREM_TYPE_CREATE_PROJECT_PAGE, NULL);
}
