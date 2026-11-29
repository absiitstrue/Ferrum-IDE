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

#include "project_card.h"

#include <glib.h>
#include <gtk/gtk.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

struct _CremProjectCard {
    GtkBox parent_instance;

    char *path;
};

G_DEFINE_FINAL_TYPE(CremProjectCard, crem_project_card, GTK_TYPE_BOX)

enum {
    PROP_0,
    PROP_PATH,
    N_PROPS
};

static GParamSpec *card_props[N_PROPS] = { NULL };

enum {
    SIG_OPEN_REQUESTED,
    SIG_REMOVE_REQUESTED,
    N_SIGNALS
};

static guint card_signals[N_SIGNALS] = { 0 };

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

static const char *crem_short_lang(const char *lang) {
    if (!lang || lang[0] == '\0') {
        return "?";
    }
    if (strcmp(lang, "C++") == 0) {
        return "CPP";
    }
    if (strcmp(lang, "C") == 0) {
        return "C";
    }
    if (strcmp(lang, "ASM") == 0) {
        return "ASM";
    }
    if (strcmp(lang, "C + ASM") == 0) {
        return "C+ASM";
    }
    if (strcmp(lang, "Rust") == 0) {
        return "RS";
    }
    if (strcmp(lang, "Custom") == 0) {
        return "USR";
    }
    if (strcmp(lang, "?") == 0) {
        return "?";
    }
    return lang;
}

static void on_open_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    CremProjectCard *self = CREM_PROJECT_CARD(user_data);
    if (self) {
        g_signal_emit(self, card_signals[SIG_OPEN_REQUESTED], 0, self->path ? self->path : "");
    }
}

static void on_remove_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    CremProjectCard *self = CREM_PROJECT_CARD(user_data);
    if (self) {
        g_signal_emit(self, card_signals[SIG_REMOVE_REQUESTED], 0, self->path ? self->path : "");
    }
}

static void crem_project_card_set_property(GObject *object,
                                           guint prop_id,
                                           const GValue *value,
                                           GParamSpec *pspec) {
    CremProjectCard *self = CREM_PROJECT_CARD(object);
    switch (prop_id) {
        case PROP_PATH:
            free(self->path);
            self->path = crem_strdup(g_value_get_string(value));
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void crem_project_card_get_property(GObject *object,
                                           guint prop_id,
                                           GValue *value,
                                           GParamSpec *pspec) {
    CremProjectCard *self = CREM_PROJECT_CARD(object);
    switch (prop_id) {
        case PROP_PATH:
            g_value_set_string(value, self->path);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void crem_project_card_finalize(GObject *object) {
    CremProjectCard *self = CREM_PROJECT_CARD(object);
    free(self->path);
    self->path = NULL;
    G_OBJECT_CLASS(crem_project_card_parent_class)->finalize(object);
}

static void crem_project_card_class_init(CremProjectCardClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->set_property = crem_project_card_set_property;
    object_class->get_property = crem_project_card_get_property;
    object_class->finalize = crem_project_card_finalize;

    card_props[PROP_PATH] = g_param_spec_string(
        "path",
        "Path",
        "Project directory path",
        NULL,
        G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_STRINGS
    );
    g_object_class_install_properties(object_class, N_PROPS, card_props);

    card_signals[SIG_OPEN_REQUESTED] = g_signal_new(
        "open-requested",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING
    );

    card_signals[SIG_REMOVE_REQUESTED] = g_signal_new(
        "remove-requested",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING
    );
}

static void crem_project_card_init(CremProjectCard *self) {
    self->path = NULL;
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_name(GTK_WIDGET(self), "ProjectCard");
    gtk_widget_set_size_request(GTK_WIDGET(self), -1, 72);
    gtk_widget_set_margin_start(GTK_WIDGET(self), 14);
    gtk_widget_set_margin_end(GTK_WIDGET(self), 14);
    gtk_widget_set_margin_top(GTK_WIDGET(self), 8);
    gtk_widget_set_margin_bottom(GTK_WIDGET(self), 8);
    gtk_box_set_spacing(GTK_BOX(self), 12);
}

GtkWidget *crem_project_card_new(const CremRecentProject *project) {
    const char *raw_path = (project && project->path) ? project->path : "";
    GtkWidget *widget = g_object_new(
        CREM_TYPE_PROJECT_CARD,
        "path", raw_path,
        NULL
    );
    CremProjectCard *self = CREM_PROJECT_CARD(widget);

    const char *language = (project && project->language && project->language[0] != '\0')
        ? project->language
        : "?";

    GtkWidget *badge = gtk_label_new(crem_short_lang(language));
    gtk_widget_set_name(badge, "ProjectCardBadge");
    gtk_widget_set_size_request(badge, 42, 42);
    gtk_label_set_xalign(GTK_LABEL(badge), 0.5f);
    gtk_label_set_yalign(GTK_LABEL(badge), 0.5f);
    gtk_widget_add_css_class(badge, "project-card-badge");
    gtk_box_append(GTK_BOX(self), badge);

    GtkWidget *info_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    gtk_widget_set_hexpand(info_box, TRUE);
    gtk_widget_set_valign(info_box, GTK_ALIGN_CENTER);

    char *display_name = NULL;
    if (project && project->name && project->name[0] != '\0') {
        display_name = crem_strdup(project->name);
    } else if (raw_path[0] != '\0') {
        gchar *base = g_path_get_basename(raw_path);
        display_name = crem_strdup(base ? base : raw_path);
        g_free(base);
    } else {
        display_name = crem_strdup("");
    }

    GtkWidget *name_label = gtk_label_new(display_name ? display_name : "");
    gtk_widget_set_name(name_label, "ProjectCardName");
    gtk_widget_set_halign(name_label, GTK_ALIGN_START);
    free(display_name);

    GtkWidget *path_label = gtk_label_new(raw_path);
    gtk_widget_set_name(path_label, "ProjectCardPath");
    gtk_widget_set_halign(path_label, GTK_ALIGN_START);
    gtk_widget_set_tooltip_text(path_label, raw_path);

    char formatted_last[32] = { 0 };
    if (project && project->last_opened_at && project->last_opened_at[0] != '\0') {
        size_t i = 0;
        while (project->last_opened_at[i] != '\0' && i < 16 && i < sizeof(formatted_last) - 1) {
            char ch = project->last_opened_at[i];
            formatted_last[i] = (ch == 'T') ? ' ' : ch;
            ++i;
        }
        formatted_last[i] = '\0';
    }

    GtkWidget *last_label = gtk_label_new(formatted_last);
    gtk_widget_set_name(last_label, "ProjectCardLastOpened");
    gtk_widget_set_halign(last_label, GTK_ALIGN_START);

    gtk_box_append(GTK_BOX(info_box), name_label);
    gtk_box_append(GTK_BOX(info_box), path_label);
    gtk_box_append(GTK_BOX(info_box), last_label);
    gtk_box_append(GTK_BOX(self), info_box);

    GtkWidget *open_btn = gtk_button_new_with_label("Open");
    gtk_widget_set_name(open_btn, "ProjectCardOpenBtn");
    gtk_widget_set_valign(open_btn, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(self), open_btn);

    GtkWidget *remove_btn = gtk_button_new_with_label("Remove");
    gtk_widget_set_name(remove_btn, "ProjectCardRemoveBtn");
    gtk_widget_set_valign(remove_btn, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(self), remove_btn);

    g_signal_connect(open_btn, "clicked", G_CALLBACK(on_open_clicked), self);
    g_signal_connect(remove_btn, "clicked", G_CALLBACK(on_remove_clicked), self);

    return widget;
}

const char *crem_project_card_path(const CremProjectCard *self) {
    if (!self || !self->path) {
        return "";
    }
    return self->path;
}
