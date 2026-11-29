#include "filetab.h"

#include <glib.h>
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "ui/ToolsTabWidget/toolstabwidget.h"

struct _CremFileTab {
    GtkBox parent_instance;

    char *file_path;
    GtkWidget *tooltab_widget;
    bool pinned;
    bool modified;
};

G_DEFINE_FINAL_TYPE(CremFileTab, crem_file_tab, GTK_TYPE_BOX)

enum {
    PROP_0,
    PROP_FILE_PATH,
    N_PROPS
};

static GParamSpec *file_tab_props[N_PROPS] = { NULL };

enum {
    SIG_REMOVE_STAR_SIGNAL,
    SIG_SETUP_STAR_SIGNAL,
    SIG_REMOVE_STAR,
    SIG_SETUP_STAR,
    SIG_STATUS_BAR_INFO_CHANGED,
    SIG_SAVE_FILE_SIGNAL,
    SIG_SET_WORD_WRAP_SIGNAL,
    SIG_SET_TAB_REPLACE_SIGNAL,
    SIG_SET_TAB_WIDTH_SIGNAL,
    SIG_SET_GIT_BLAME_SIGNAL,
    SIG_GIT_BLAME_ENABLED_CHANGED,
    SIG_OPEN_TAB_MODULE,
    SIG_PINNED_CHANGED,
    N_SIGNALS
};

static guint file_tab_signals[N_SIGNALS] = { 0 };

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

static void on_tooltab_remove_star(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    CremFileTab *self = CREM_FILE_TAB(user_data);
    if (self) {
        crem_file_tab_remove_star(self);
    }
}

static void on_tooltab_setup_star(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    CremFileTab *self = CREM_FILE_TAB(user_data);
    if (self) {
        crem_file_tab_setup_star(self);
    }
}

static void on_tooltab_status_bar_info_changed(GtkWidget *widget,
                                               const char *info,
                                               gpointer user_data) {
    (void)widget;
    CremFileTab *self = CREM_FILE_TAB(user_data);
    if (self) {
        g_signal_emit(self,
                      file_tab_signals[SIG_STATUS_BAR_INFO_CHANGED],
                      0,
                      info ? info : "");
    }
}

static void on_tooltab_git_blame_enabled_changed(GtkWidget *widget,
                                                 gboolean enabled,
                                                 gpointer user_data) {
    (void)widget;
    CremFileTab *self = CREM_FILE_TAB(user_data);
    if (self) {
        g_signal_emit(self, file_tab_signals[SIG_GIT_BLAME_ENABLED_CHANGED], 0, enabled);
    }
}

static void on_self_save_file_signal(CremFileTab *self, gpointer user_data) {
    (void)user_data;
    if (self && self->tooltab_widget) {
        crem_tools_tab_widget_save_current_tab_data(self->tooltab_widget);
    }
}

static void on_self_set_word_wrap_signal(CremFileTab *self, gboolean checked, gpointer user_data) {
    (void)user_data;
    if (self && self->tooltab_widget) {
        crem_tools_tab_widget_set_word_wrap(self->tooltab_widget, checked ? true : false);
    }
}

static void on_self_set_tab_replace_signal(CremFileTab *self, gboolean checked, gpointer user_data) {
    (void)user_data;
    if (self && self->tooltab_widget) {
        crem_tools_tab_widget_set_tab_replace(self->tooltab_widget, checked ? true : false);
    }
}

static void on_self_set_tab_width_signal(CremFileTab *self, int width, gpointer user_data) {
    (void)user_data;
    if (self && self->tooltab_widget) {
        crem_tools_tab_widget_set_tab_width(self->tooltab_widget, width);
    }
}

static void on_self_set_git_blame_signal(CremFileTab *self, gboolean enabled, gpointer user_data) {
    (void)user_data;
    if (self && self->tooltab_widget) {
        crem_tools_tab_widget_set_git_blame(self->tooltab_widget, enabled ? true : false);
    }
}

static void on_self_open_tab_module(CremFileTab *self, const char *desc, gpointer user_data) {
    (void)user_data;
    if (self && self->tooltab_widget) {
        crem_tools_tab_widget_open_tab_module(self->tooltab_widget, desc ? desc : "");
    }
}

static void crem_file_tab_set_property(GObject *object,
                                     guint prop_id,
                                     const GValue *value,
                                     GParamSpec *pspec) {
    CremFileTab *self = CREM_FILE_TAB(object);
    switch (prop_id) {
        case PROP_FILE_PATH:
            free(self->file_path);
            self->file_path = crem_strdup(g_value_get_string(value));
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void crem_file_tab_get_property(GObject *object,
                                     guint prop_id,
                                     GValue *value,
                                     GParamSpec *pspec) {
    CremFileTab *self = CREM_FILE_TAB(object);
    switch (prop_id) {
        case PROP_FILE_PATH:
            g_value_set_string(value, self->file_path);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void crem_file_tab_finalize(GObject *object) {
    CremFileTab *self = CREM_FILE_TAB(object);
    free(self->file_path);
    self->file_path = NULL;
    G_OBJECT_CLASS(crem_file_tab_parent_class)->finalize(object);
}

static void crem_file_tab_class_init(CremFileTabClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->set_property = crem_file_tab_set_property;
    object_class->get_property = crem_file_tab_get_property;
    object_class->finalize = crem_file_tab_finalize;

    file_tab_props[PROP_FILE_PATH] = g_param_spec_string(
        "file-path",
        "File Path",
        "Path to the file opened in this tab",
        NULL,
        G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_STRINGS
    );
    g_object_class_install_properties(object_class, N_PROPS, file_tab_props);

    file_tab_signals[SIG_REMOVE_STAR_SIGNAL] = g_signal_new(
        "remove-star-signal",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_POINTER
    );

    file_tab_signals[SIG_SETUP_STAR_SIGNAL] = g_signal_new(
        "setup-star-signal",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_POINTER
    );

    file_tab_signals[SIG_REMOVE_STAR] = g_signal_new(
        "remove-star",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0
    );

    file_tab_signals[SIG_SETUP_STAR] = g_signal_new(
        "setup-star",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0
    );

    file_tab_signals[SIG_STATUS_BAR_INFO_CHANGED] = g_signal_new(
        "status-bar-info-changed",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING
    );

    file_tab_signals[SIG_SAVE_FILE_SIGNAL] = g_signal_new(
        "save-file-signal",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0
    );

    file_tab_signals[SIG_SET_WORD_WRAP_SIGNAL] = g_signal_new(
        "set-word-wrap-signal",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN
    );

    file_tab_signals[SIG_SET_TAB_REPLACE_SIGNAL] = g_signal_new(
        "set-tab-replace-signal",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN
    );

    file_tab_signals[SIG_SET_TAB_WIDTH_SIGNAL] = g_signal_new(
        "set-tab-width-signal",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_INT
    );

    file_tab_signals[SIG_SET_GIT_BLAME_SIGNAL] = g_signal_new(
        "set-git-blame-signal",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN
    );

    file_tab_signals[SIG_GIT_BLAME_ENABLED_CHANGED] = g_signal_new(
        "git-blame-enabled-changed",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN
    );

    file_tab_signals[SIG_OPEN_TAB_MODULE] = g_signal_new(
        "open-tab-module",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING
    );

    file_tab_signals[SIG_PINNED_CHANGED] = g_signal_new(
        "pinned-changed",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_POINTER
    );
}

static void crem_file_tab_init(CremFileTab *self) {
    self->file_path = NULL;
    self->tooltab_widget = NULL;
    self->pinned = false;
    self->modified = false;

    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_box_set_spacing(GTK_BOX(self), 0);

    g_signal_connect(self, "save-file-signal", G_CALLBACK(on_self_save_file_signal), NULL);
    g_signal_connect(self, "set-word-wrap-signal", G_CALLBACK(on_self_set_word_wrap_signal), NULL);
    g_signal_connect(self, "set-tab-replace-signal", G_CALLBACK(on_self_set_tab_replace_signal), NULL);
    g_signal_connect(self, "set-tab-width-signal", G_CALLBACK(on_self_set_tab_width_signal), NULL);
    g_signal_connect(self, "set-git-blame-signal", G_CALLBACK(on_self_set_git_blame_signal), NULL);
    g_signal_connect(self, "open-tab-module", G_CALLBACK(on_self_open_tab_module), NULL);
}

GtkWidget *crem_file_tab_new(GtkWidget *parent, const char *path) {
    (void)parent;
    const char *safe_path = path ? path : "";
    GtkWidget *widget = g_object_new(
        CREM_TYPE_FILE_TAB,
        "file-path", safe_path,
        NULL
    );
    CremFileTab *self = CREM_FILE_TAB(widget);

    self->tooltab_widget = crem_tools_tab_widget_new(widget, safe_path);
    if (self->tooltab_widget) {
        gtk_widget_set_name(self->tooltab_widget, "toolTabWidget");
        gtk_widget_set_hexpand(self->tooltab_widget, TRUE);
        gtk_widget_set_vexpand(self->tooltab_widget, TRUE);
        gtk_box_append(GTK_BOX(self), self->tooltab_widget);

        g_signal_connect(self->tooltab_widget, "remove-star-signal",
                         G_CALLBACK(on_tooltab_remove_star), self);
        g_signal_connect(self->tooltab_widget, "setup-star-signal",
                         G_CALLBACK(on_tooltab_setup_star), self);
        g_signal_connect(self->tooltab_widget, "status-bar-info-changed",
                         G_CALLBACK(on_tooltab_status_bar_info_changed), self);
        g_signal_connect(self->tooltab_widget, "git-blame-enabled-changed",
                         G_CALLBACK(on_tooltab_git_blame_enabled_changed), self);
    }

    return widget;
}

const char *crem_file_tab_get_file_path(const CremFileTab *self) {
    if (!self || !self->file_path) {
        return "";
    }
    return self->file_path;
}

bool crem_file_tab_is_pinned(const CremFileTab *self) {
    return self ? self->pinned : false;
}

bool crem_file_tab_is_modified(const CremFileTab *self) {
    return self ? self->modified : false;
}

bool crem_file_tab_git_blame_enabled(CremFileTab *self) {
    if (!self || !self->tooltab_widget) {
        return false;
    }
    return crem_tools_tab_widget_git_blame_enabled(self->tooltab_widget);
}

void crem_file_tab_set_pinned(CremFileTab *self, bool pinned) {
    if (!self || self->pinned == pinned) {
        return;
    }
    self->pinned = pinned;
    g_signal_emit(self, file_tab_signals[SIG_PINNED_CHANGED], 0, self);
}

void crem_file_tab_remove_star(CremFileTab *self) {
    if (!self) {
        return;
    }
    self->modified = false;
    g_signal_emit(self, file_tab_signals[SIG_REMOVE_STAR_SIGNAL], 0, self);
}

void crem_file_tab_setup_star(CremFileTab *self) {
    if (!self) {
        return;
    }
    self->modified = true;
    g_signal_emit(self, file_tab_signals[SIG_SETUP_STAR_SIGNAL], 0, self);
}

void crem_file_tab_save_file(CremFileTab *self) {
    if (!self) {
        return;
    }
    g_debug("CremFileTab::save_file");
    g_signal_emit(self, file_tab_signals[SIG_REMOVE_STAR_SIGNAL], 0, self);
    g_signal_emit(self, file_tab_signals[SIG_SAVE_FILE_SIGNAL], 0);
}

void crem_file_tab_set_word_wrap(CremFileTab *self, bool checked) {
    if (self) {
        g_signal_emit(self, file_tab_signals[SIG_SET_WORD_WRAP_SIGNAL], 0, checked ? TRUE : FALSE);
    }
}

void crem_file_tab_set_tab_replace(CremFileTab *self, bool checked) {
    if (self) {
        g_signal_emit(self, file_tab_signals[SIG_SET_TAB_REPLACE_SIGNAL], 0, checked ? TRUE : FALSE);
    }
}

void crem_file_tab_set_tab_width(CremFileTab *self, int width) {
    if (self) {
        g_signal_emit(self, file_tab_signals[SIG_SET_TAB_WIDTH_SIGNAL], 0, width);
    }
}

void crem_file_tab_set_git_blame(CremFileTab *self, bool checked) {
    if (self) {
        g_signal_emit(self, file_tab_signals[SIG_SET_GIT_BLAME_SIGNAL], 0, checked ? TRUE : FALSE);
    }
}
