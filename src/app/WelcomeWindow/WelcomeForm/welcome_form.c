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

#include "welcome_form.h"

#include <gio/gio.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "../CreateProjectPage/create_project_page.h"
#include "../RecentProjectsPage/recent_projects_page.h"
#include "app/IDEWindow/idewindow.h"
#include "projects_history_manager.h"

struct _CremWelcomeForm {
    GtkApplicationWindow parent_instance;

    GtkWidget *stack;
    GtkWidget *recent_page;
    GtkWidget *create_page;
    GtkCssProvider *css_provider;
};

G_DEFINE_FINAL_TYPE(CremWelcomeForm, crem_welcome_form, GTK_TYPE_APPLICATION_WINDOW)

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

static void crem_load_styles(CremWelcomeForm *self) {
    if (!self) {
        return;
    }

    const char *const css_paths[] = {
        "/styles/base.css",
        "/styles/welcome.css",
        "styles/base.css",
        "styles/welcome.css"
    };

    GString *combined = g_string_new(NULL);
    for (size_t i = 0; i < sizeof(css_paths) / sizeof(css_paths[0]); ++i) {
        const char *p = css_paths[i];
        if (p[0] == '/') {
            GBytes *bytes = g_resources_lookup_data(p, G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
            if (bytes) {
                gsize sz = 0;
                gconstpointer raw = g_bytes_get_data(bytes, &sz);
                if (raw && sz > 0) {
                    g_string_append_len(combined, (const gchar *)raw, (gssize)sz);
                    g_string_append_c(combined, '\n');
                }
                g_bytes_unref(bytes);
            }
        } else {
            gchar *contents = NULL;
            gsize len = 0;
            if (g_file_get_contents(p, &contents, &len, NULL) && contents) {
                g_string_append_len(combined, contents, (gssize)len);
                g_string_append_c(combined, '\n');
                g_free(contents);
            }
        }
    }

    if (combined->len > 0) {
        if (!self->css_provider) {
            self->css_provider = gtk_css_provider_new();
            GdkDisplay *display = gtk_widget_get_display(GTK_WIDGET(self));
            if (display) {
                gtk_style_context_add_provider_for_display(
                    display,
                    GTK_STYLE_PROVIDER(self->css_provider),
                    GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
                );
            }
        }
        gtk_css_provider_load_from_string(self->css_provider, combined->str);
    }

    g_string_free(combined, TRUE);
}

static void on_ide_window_close_project(GtkWidget *ide_win, gpointer user_data) {
    (void)ide_win;
    CremWelcomeForm *self = CREM_WELCOME_FORM(user_data);
    if (!self) {
        return;
    }
    if (self->recent_page) {
        crem_recent_projects_page_reload(CREM_RECENT_PROJECTS_PAGE(self->recent_page));
    }
    gtk_widget_set_visible(GTK_WIDGET(self), TRUE);
    gtk_window_present(GTK_WINDOW(self));
}

static void crem_open_project_impl(CremWelcomeForm *self, const char *path, const char *language) {
    if (!self || !path || path[0] == '\0') {
        return;
    }
    if (!g_file_test(path, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_DIR)) {
        return;
    }

    gchar *dir_name = g_path_get_basename(path);

    CremRecentProject project;
    memset(&project, 0, sizeof(project));
    project.path = crem_strdup(path);
    project.name = crem_strdup(dir_name ? dir_name : "");
    project.language = crem_strdup(language ? language : "");
    project.last_opened_at = NULL;
    g_free(dir_name);

    crem_projects_history_manager_save_project(&project);
    crem_recent_project_clear(&project);

    gtk_widget_set_visible(GTK_WIDGET(self), FALSE);

    GtkApplication *app = gtk_window_get_application(GTK_WINDOW(self));
    GtkWidget *mw = crem_ide_window_new(app, path);
    if (!mw) {
        gtk_widget_set_visible(GTK_WIDGET(self), TRUE);
        return;
    }

    gtk_window_set_default_size(GTK_WINDOW(mw), 1200, 800);
    gtk_window_maximize(GTK_WINDOW(mw));

    g_signal_connect(mw, "close-project", G_CALLBACK(on_ide_window_close_project), self);
    gtk_window_present(GTK_WINDOW(mw));
}

static void on_recent_open_project_requested(GtkWidget *page, const char *path, gpointer user_data) {
    (void)page;
    CremWelcomeForm *self = CREM_WELCOME_FORM(user_data);
    crem_open_project_impl(self, path, "");
}

static void on_recent_new_project_requested(GtkWidget *page, gpointer user_data) {
    (void)page;
    CremWelcomeForm *self = CREM_WELCOME_FORM(user_data);
    if (self && self->stack && self->create_page) {
        gtk_stack_set_visible_child(GTK_STACK(self->stack), self->create_page);
    }
}

static void on_create_back_requested(GtkWidget *page, gpointer user_data) {
    (void)page;
    CremWelcomeForm *self = CREM_WELCOME_FORM(user_data);
    if (self && self->stack && self->recent_page) {
        gtk_stack_set_visible_child(GTK_STACK(self->stack), self->recent_page);
    }
}

static void on_create_project_created(GtkWidget *page,
                                      const char *path,
                                      const char *language,
                                      gpointer user_data) {
    (void)page;
    CremWelcomeForm *self = CREM_WELCOME_FORM(user_data);
    crem_open_project_impl(self, path, language);
}

static void crem_welcome_form_dispose(GObject *object) {
    CremWelcomeForm *self = CREM_WELCOME_FORM(object);
    if (self->css_provider) {
        GdkDisplay *display = gtk_widget_get_display(GTK_WIDGET(self));
        if (display) {
            gtk_style_context_remove_provider_for_display(
                display,
                GTK_STYLE_PROVIDER(self->css_provider)
            );
        }
        g_clear_object(&self->css_provider);
    }
    G_OBJECT_CLASS(crem_welcome_form_parent_class)->dispose(object);
}

static void crem_welcome_form_class_init(CremWelcomeFormClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = crem_welcome_form_dispose;
}

static void crem_welcome_form_init(CremWelcomeForm *self) {
    self->stack = NULL;
    self->recent_page = NULL;
    self->create_page = NULL;
    self->css_provider = NULL;

    gtk_window_set_title(GTK_WINDOW(self), "Cremniy");
    gtk_window_set_default_size(GTK_WINDOW(self), 500, 380);

    crem_load_styles(self);

    self->stack = gtk_stack_new();
    gtk_widget_set_hexpand(self->stack, TRUE);
    gtk_widget_set_vexpand(self->stack, TRUE);
    gtk_window_set_child(GTK_WINDOW(self), self->stack);

    self->recent_page = crem_recent_projects_page_new();
    self->create_page = crem_create_project_page_new();

    gtk_stack_add_named(GTK_STACK(self->stack), self->recent_page, "recent");
    gtk_stack_add_named(GTK_STACK(self->stack), self->create_page, "create");
    gtk_stack_set_visible_child(GTK_STACK(self->stack), self->recent_page);

    g_signal_connect(self->recent_page, "open-project-requested",
                     G_CALLBACK(on_recent_open_project_requested), self);
    g_signal_connect(self->recent_page, "new-project-requested",
                     G_CALLBACK(on_recent_new_project_requested), self);
    g_signal_connect(self->create_page, "back-requested",
                     G_CALLBACK(on_create_back_requested), self);
    g_signal_connect(self->create_page, "project-created",
                     G_CALLBACK(on_create_project_created), self);
}

GtkWidget *crem_welcome_form_new(GtkApplication *app) {
    return g_object_new(
        CREM_TYPE_WELCOME_FORM,
        "application", app,
        NULL
    );
}

void crem_welcome_form_open_project(CremWelcomeForm *self, const char *path, const char *language) {
    crem_open_project_impl(self, path, language);
}
