#include "idewindow.h"

#include <gio/gio.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/FindEngine/findengine.h"
#include "core/settings/appsettings.h"
#include "dialogs/configurebuild.h"
#include "dialogs/settingsdialog.h"
#include "ui/FindPanel/findpanel.h"
#include "ui/MenuBar/menubarbuilder.h"
#include "widgets/terminal/terminalpanel.h"

struct _CremIdeWindow {
    GtkApplicationWindow parent_instance;

    char *project_path;
    CremProjectInfo project_info;
    int find_generation;

    GtkWidget *root_box;
    GtkWidget *vertical_paned;
    GtkWidget *main_paned;

    GtkWidget *left_sidebar;
    GtkWidget *files_tree_view;

    GtkWidget *files_tab_widget;
    GtkWidget *search_panel;
    GtkWidget *terminal_panel;

    GtkWidget *status_bar;
    GtkWidget *status_label;

    GtkShortcutController *window_shortcuts;
};

G_DEFINE_FINAL_TYPE(CremIdeWindow, crem_ide_window, GTK_TYPE_APPLICATION_WINDOW)

enum {
    PROP_0,
    PROP_PROJECT_PATH,
    N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = { NULL };

enum {
    SIG_SAVE_FILE,
    SIG_SET_WORD_WRAP,
    SIG_SET_TAB_REPLACE,
    SIG_SET_TAB_WIDTH,
    SIG_SET_GIT_BLAME,
    SIG_GIT_BLAME_ENABLED_CHANGED,
    SIG_OPEN_TAB_MODULE,
    SIG_TERMINAL_VISIBILITY_CHANGED,
    SIG_CLOSE_PROJECT,
    N_SIGNALS
};

static guint ide_signals[N_SIGNALS] = { 0 };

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

static void crem_set_status_text(CremIdeWindow *self, const char *text) {
    if (!self || !self->status_label) {
        return;
    }
    gtk_label_set_text(GTK_LABEL(self->status_label), text ? text : "");
}

static GtkWidget *crem_current_file_tab(CremIdeWindow *self) {
    if (!self || !self->files_tab_widget) {
        return NULL;
    }
    return crem_files_tab_widget_current_widget(self->files_tab_widget);
}

static void crem_close_search_panel(CremIdeWindow *self) {
    if (!self) {
        return;
    }
    if (self->search_panel) {
        gtk_widget_set_visible(self->search_panel, FALSE);
    }
    GtkWidget *tab = crem_current_file_tab(self);
    if (tab) {
        gtk_widget_grab_focus(tab);
    }
}

static gboolean on_shortcut_escape(GtkWidget *widget, GVariant *args, gpointer user_data) {
    (void)widget;
    (void)args;
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    if (self->search_panel && gtk_widget_get_visible(self->search_panel)) {
        crem_close_search_panel(self);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_shortcut_f3(GtkWidget *widget, GVariant *args, gpointer user_data) {
    (void)widget;
    (void)args;
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    if (self->search_panel && gtk_widget_get_visible(self->search_panel)) {
        crem_find_panel_next_result(self->search_panel);
    } else {
        crem_ide_window_on_find(self);
    }
    return TRUE;
}

static gboolean on_shortcut_shift_f3(GtkWidget *widget, GVariant *args, gpointer user_data) {
    (void)widget;
    (void)args;
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    if (self->search_panel && gtk_widget_get_visible(self->search_panel)) {
        crem_find_panel_previous_result(self->search_panel);
    } else {
        crem_ide_window_on_find(self);
    }
    return TRUE;
}

static void on_files_tab_status_changed(GtkWidget *widget, const char *info, gpointer user_data) {
    (void)widget;
    crem_set_status_text(CREM_IDE_WINDOW(user_data), info);
}

static void on_files_tab_close_requested(GtkWidget *widget, int page_index, gpointer user_data) {
    (void)user_data;
    crem_files_tab_widget_close_tab(widget, page_index);
}

static void on_files_tab_git_blame_changed(GtkWidget *widget, gboolean enabled, gpointer user_data) {
    (void)widget;
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    g_signal_emit(self, ide_signals[SIG_GIT_BLAME_ENABLED_CHANGED], 0, enabled);
}

static void on_files_tab_search_docs_changed(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    if (self->search_panel && gtk_widget_get_visible(self->search_panel)) {
        crem_find_panel_refresh(self->search_panel);
    }
}

static void on_file_tree_open_requested(GtkWidget *widget,
                                        const char *file_path,
                                        const char *file_name,
                                        gpointer user_data) {
    (void)widget;
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    if (self->files_tab_widget) {
        crem_files_tab_widget_open_file(self->files_tab_widget, file_path, file_name);
    }
}

static void on_search_panel_close_requested(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    crem_close_search_panel(CREM_IDE_WINDOW(user_data));
}

static void on_search_panel_status_message(GtkWidget *widget, const char *message, gpointer user_data) {
    (void)widget;
    crem_set_status_text(CREM_IDE_WINDOW(user_data), message);
}

static void on_search_panel_invalidated(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    self->find_generation++;
}

typedef struct {
    CremIdeWindow *window;
    int generation;
    CremSearchScope scope;
    char *project_path;
    CremSearchOptions options;
    CremSearchDocument *documents;
    size_t document_count;
    CremSearchReport report;
} CremFindTaskData;

static void crem_find_task_data_free(CremFindTaskData *data) {
    if (!data) {
        return;
    }
    if (data->window) {
        g_object_unref(data->window);
    }
    free(data->project_path);
    crem_search_options_clear(&data->options);
    if (data->documents) {
        for (size_t i = 0; i < data->document_count; ++i) {
            crem_search_document_clear(&data->documents[i]);
        }
        free(data->documents);
    }
    crem_search_report_clear(&data->report);
    free(data);
}

static void run_find_thread_func(GTask *task,
                                 gpointer source_object,
                                 gpointer task_data,
                                 GCancellable *cancellable) {
    (void)source_object;
    (void)cancellable;
    CremFindTaskData *data = (CremFindTaskData *)task_data;
    if (!data) {
        g_task_return_boolean(task, FALSE);
        return;
    }

    if (data->scope == CREM_SEARCH_SCOPE_PROJECT) {
        data->report = crem_find_engine_search_project(data->project_path,
                                                       data->documents,
                                                       data->document_count,
                                                       &data->options);
    } else {
        data->report = crem_find_engine_search_documents(data->documents,
                                                         data->document_count,
                                                         &data->options);
    }
    g_task_return_boolean(task, TRUE);
}

static void on_find_task_finished(GObject *source_object, GAsyncResult *res, gpointer user_data) {
    (void)source_object;
    (void)res;
    CremFindTaskData *data = (CremFindTaskData *)user_data;
    if (!data) {
        return;
    }

    CremIdeWindow *self = data->window;
    if (self && g_object_is_floating(self) == FALSE && data->generation == self->find_generation) {
        if (self->search_panel) {
            crem_find_panel_set_report(self->search_panel, &data->report);
        }
    }

    crem_find_task_data_free(data);
}

static void on_search_panel_search_requested(GtkWidget *widget,
                                             const CremSearchOptions *options,
                                             gpointer user_data) {
    (void)widget;
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    if (!self || !options) {
        return;
    }

    int generation = ++self->find_generation;
    if (!options->query || options->query[0] == '\0') {
        CremSearchReport empty_report;
        memset(&empty_report, 0, sizeof(empty_report));
        if (self->search_panel) {
            crem_find_panel_set_report(self->search_panel, &empty_report);
        }
        return;
    }

    CremSearchOptions effective;
    memset(&effective, 0, sizeof(effective));
    if (!crem_search_options_copy(&effective, options)) {
        return;
    }
    crem_app_settings_get_excluded_patterns(&effective.excluded_patterns, &effective.excluded_count);

    CremSearchScope doc_scope = (options->scope == CREM_SEARCH_SCOPE_CURRENT_FILE)
        ? CREM_SEARCH_SCOPE_CURRENT_FILE
        : CREM_SEARCH_SCOPE_OPEN_FILES;

    CremSearchDocument *docs = NULL;
    size_t doc_count = 0;
    if (self->files_tab_widget) {
        crem_files_tab_widget_collect_search_documents(self->files_tab_widget,
                                                       doc_scope,
                                                       &docs,
                                                       &doc_count);
    }

    if (self->search_panel) {
        crem_find_panel_set_searching(self->search_panel, TRUE);
    }

    CremFindTaskData *task_data = calloc(1, sizeof(*task_data));
    if (!task_data) {
        crem_search_options_clear(&effective);
        if (docs) {
            for (size_t i = 0; i < doc_count; ++i) {
                crem_search_document_clear(&docs[i]);
            }
            free(docs);
        }
        return;
    }

    task_data->window = g_object_ref(self);
    task_data->generation = generation;
    task_data->scope = options->scope;
    task_data->project_path = crem_strdup(self->project_path ? self->project_path : "");
    task_data->options = effective;
    task_data->documents = docs;
    task_data->document_count = doc_count;

    GTask *task = g_task_new(G_OBJECT(self), NULL, on_find_task_finished, task_data);
    g_task_run_in_thread(task, run_find_thread_func);
    g_object_unref(task);
}

static void on_search_panel_result_activated(GtkWidget *widget,
                                             const CremSearchMatch *match,
                                             gpointer user_data) {
    (void)widget;
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    if (self && self->files_tab_widget && match) {
        crem_files_tab_widget_open_search_match(self->files_tab_widget, match);
    }
}

static bool crem_read_find_document(CremIdeWindow *self,
                                   const char *file_path,
                                   uint8_t **out_data,
                                   size_t *out_len) {
    *out_data = NULL;
    *out_len = 0;
    if (!file_path) {
        return false;
    }

    bool found = false;
    if (self && self->files_tab_widget) {
        if (crem_files_tab_widget_get_document_contents(self->files_tab_widget,
                                                        file_path,
                                                        &found,
                                                        out_data,
                                                        out_len)) {
            if (found) {
                return true;
            }
        }
    }

    GError *err = NULL;
    gchar *contents = NULL;
    gsize len = 0;
    if (!g_file_get_contents(file_path, &contents, &len, &err)) {
        if (err) {
            g_error_free(err);
        }
        return false;
    }

    uint8_t *buf = malloc(len > 0 ? len : 1);
    if (!buf) {
        g_free(contents);
        return false;
    }
    if (len > 0) {
        memcpy(buf, contents, len);
    }
    g_free(contents);

    *out_data = buf;
    *out_len = (size_t)len;
    return true;
}

static bool crem_write_find_document(CremIdeWindow *self,
                                    const char *file_path,
                                    const uint8_t *data,
                                    size_t len,
                                    char **out_error) {
    if (out_error) {
        *out_error = NULL;
    }
    if (!file_path) {
        if (out_error) {
            *out_error = crem_strdup("Invalid file path.");
        }
        return false;
    }

    if (self && self->files_tab_widget) {
        if (crem_files_tab_widget_replace_open_document(self->files_tab_widget,
                                                        file_path,
                                                        data,
                                                        len)) {
            return true;
        }
    }

    GError *err = NULL;
    const gchar *write_buf = (len > 0 && data) ? (const gchar *)data : "";
    if (!g_file_set_contents(file_path, write_buf, (gssize)len, &err)) {
        if (out_error) {
            *out_error = crem_strdup(err && err->message ? err->message : "Write failed.");
        }
        if (err) {
            g_error_free(err);
        }
        return false;
    }
    return true;
}

static char *crem_display_find_path(CremIdeWindow *self, const char *file_path) {
    if (!file_path) {
        return crem_strdup("");
    }
    if (self && self->project_path && self->project_path[0] != '\0') {
        GFile *proj_file = g_file_new_for_path(self->project_path);
        GFile *target_file = g_file_new_for_path(file_path);
        char *rel = g_file_get_relative_path(proj_file, target_file);
        g_object_unref(proj_file);
        g_object_unref(target_file);
        if (rel) {
            for (char *p = rel; *p; ++p) {
                if (*p == '\\') {
                    *p = '/';
                }
            }
            char *res = crem_strdup(rel);
            g_free(rel);
            return res;
        }
    }
    gchar *base = g_path_get_basename(file_path);
    char *res = crem_strdup(base ? base : file_path);
    g_free(base);
    return res;
}

static void crem_show_warning_dialog(CremIdeWindow *self, const char *title, const char *message) {
    GtkAlertDialog *dialog = gtk_alert_dialog_new("%s", title ? title : "Warning");
    gtk_alert_dialog_set_detail(dialog, message ? message : "");
    gtk_alert_dialog_show(dialog, self ? GTK_WINDOW(self) : NULL);
    g_object_unref(dialog);
}

static void on_search_panel_replace_requested(GtkWidget *widget,
                                              const CremSearchMatch *match,
                                              const CremSearchOptions *options,
                                              gpointer user_data) {
    (void)widget;
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    if (!self || !match || !options) {
        return;
    }

    char *disp_path = crem_display_find_path(self, match->file_path);
    uint8_t *contents = NULL;
    size_t contents_len = 0;
    if (!crem_read_find_document(self, match->file_path, &contents, &contents_len)) {
        char msg[512];
        snprintf(msg, sizeof(msg), "Unable to read %s.", disp_path ? disp_path : "");
        crem_show_warning_dialog(self, "Unable to replace", msg);
        free(disp_path);
        return;
    }

    CremReplacementResult repl;
    memset(&repl, 0, sizeof(repl));
    crem_find_engine_replace_match(contents, contents_len, match, options, &repl);
    free(contents);

    if (repl.error && repl.error[0] != '\0') {
        crem_show_warning_dialog(self, "Unable to replace", repl.error);
        crem_replacement_result_clear(&repl);
        free(disp_path);
        if (self->search_panel) {
            crem_find_panel_refresh(self->search_panel);
        }
        return;
    }

    char *write_err = NULL;
    if (!crem_write_find_document(self, match->file_path, repl.contents, repl.contents_len, &write_err)) {
        char msg[1024];
        snprintf(msg,
                 sizeof(msg),
                 "Unable to write %s: %s",
                 disp_path ? disp_path : "",
                 write_err ? write_err : "");
        crem_show_warning_dialog(self, "Unable to replace", msg);
        free(write_err);
        crem_replacement_result_clear(&repl);
        free(disp_path);
        return;
    }

    char status_msg[512];
    snprintf(status_msg, sizeof(status_msg), "Replaced one match in %s.", disp_path ? disp_path : "");
    crem_set_status_text(self, status_msg);

    crem_replacement_result_clear(&repl);
    free(disp_path);
    if (self->search_panel) {
        crem_find_panel_refresh(self->search_panel);
    }
}

static void on_search_panel_replace_all_requested(GtkWidget *widget,
                                                  const CremSearchReport *report,
                                                  const CremSearchOptions *options,
                                                  gpointer user_data) {
    (void)widget;
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    if (!self || !report || !options) {
        return;
    }

    GHashTable *unique_paths = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (size_t i = 0; i < report->match_count; ++i) {
        const char *fp = report->matches[i].file_path;
        if (fp && !g_hash_table_contains(unique_paths, fp)) {
            g_hash_table_add(unique_paths, g_strdup(fp));
        }
    }

    int replaced_total = 0;
    GString *errors = g_string_new(NULL);

    GHashTableIter iter;
    gpointer key = NULL;
    g_hash_table_iter_init(&iter, unique_paths);
    while (g_hash_table_iter_next(&iter, &key, NULL)) {
        const char *file_path = (const char *)key;
        char *disp_path = crem_display_find_path(self, file_path);

        uint8_t *contents = NULL;
        size_t contents_len = 0;
        if (!crem_read_find_document(self, file_path, &contents, &contents_len)) {
            if (errors->len > 0) {
                g_string_append_c(errors, '\n');
            }
            g_string_append_printf(errors, "Unable to read %s", disp_path ? disp_path : "");
            free(disp_path);
            continue;
        }

        CremReplacementResult repl;
        memset(&repl, 0, sizeof(repl));
        crem_find_engine_replace_all(contents, contents_len, options, &repl);
        free(contents);

        if (repl.error && repl.error[0] != '\0') {
            if (errors->len > 0) {
                g_string_append_c(errors, '\n');
            }
            g_string_append_printf(errors, "%s: %s", disp_path ? disp_path : "", repl.error);
            crem_replacement_result_clear(&repl);
            free(disp_path);
            continue;
        }

        if (repl.replacements == 0) {
            crem_replacement_result_clear(&repl);
            free(disp_path);
            continue;
        }

        char *write_err = NULL;
        if (!crem_write_find_document(self, file_path, repl.contents, repl.contents_len, &write_err)) {
            if (errors->len > 0) {
                g_string_append_c(errors, '\n');
            }
            g_string_append_printf(errors,
                                   "Unable to write %s: %s",
                                   disp_path ? disp_path : "",
                                   write_err ? write_err : "");
            free(write_err);
            crem_replacement_result_clear(&repl);
            free(disp_path);
            continue;
        }

        replaced_total += repl.replacements;
        crem_replacement_result_clear(&repl);
        free(disp_path);
    }

    g_hash_table_destroy(unique_paths);

    if (errors->len > 0) {
        char detail[2048];
        snprintf(detail,
                 sizeof(detail),
                 "Replaced %d match(es).\n\n%s",
                 replaced_total,
                 errors->str);
        crem_show_warning_dialog(self, "Some files were not changed", detail);
    } else {
        char status_msg[256];
        snprintf(status_msg, sizeof(status_msg), "Replaced %d match(es).", replaced_total);
        crem_set_status_text(self, status_msg);
    }

    g_string_free(errors, TRUE);

    if (self->search_panel) {
        crem_find_panel_refresh(self->search_panel);
    }
}

static void on_terminal_panel_close_requested(GtkWidget *widget, gpointer user_data) {
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    if (!self || self->terminal_panel != widget) {
        return;
    }

    self->terminal_panel = NULL;
    if (self->vertical_paned && gtk_widget_get_parent(widget) == self->vertical_paned) {
        gtk_paned_set_end_child(GTK_PANED(self->vertical_paned), NULL);
    }
    g_signal_emit(self, ide_signals[SIG_TERMINAL_VISIBILITY_CHANGED], 0, FALSE);

    GtkWidget *tab = crem_current_file_tab(self);
    if (tab) {
        gtk_widget_grab_focus(tab);
    }
}

static gboolean on_configure_build_idle(gpointer user_data) {
    CremIdeWindow *self = CREM_IDE_WINDOW(user_data);
    if (self) {
        crem_ide_window_configurate_build(self);
    }
    return G_SOURCE_REMOVE;
}

static void crem_ide_window_set_property(GObject *object,
                                         guint prop_id,
                                         const GValue *value,
                                         GParamSpec *pspec) {
    CremIdeWindow *self = CREM_IDE_WINDOW(object);
    switch (prop_id) {
        case PROP_PROJECT_PATH:
            free(self->project_path);
            self->project_path = crem_strdup(g_value_get_string(value));
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void crem_ide_window_get_property(GObject *object,
                                         guint prop_id,
                                         GValue *value,
                                         GParamSpec *pspec) {
    CremIdeWindow *self = CREM_IDE_WINDOW(object);
    switch (prop_id) {
        case PROP_PROJECT_PATH:
            g_value_set_string(value, self->project_path);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void crem_ide_window_finalize(GObject *object) {
    CremIdeWindow *self = CREM_IDE_WINDOW(object);
    free(self->project_path);
    self->project_path = NULL;
    crem_project_info_clear(&self->project_info);
    G_OBJECT_CLASS(crem_ide_window_parent_class)->finalize(object);
}

static void crem_ide_window_class_init(CremIdeWindowClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->set_property = crem_ide_window_set_property;
    object_class->get_property = crem_ide_window_get_property;
    object_class->finalize = crem_ide_window_finalize;

    obj_props[PROP_PROJECT_PATH] = g_param_spec_string(
        "project-path",
        "Project Path",
        "Path to the opened project directory",
        NULL,
        G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_STRINGS
    );
    g_object_class_install_properties(object_class, N_PROPS, obj_props);

    ide_signals[SIG_SAVE_FILE] = g_signal_new(
        "save-file",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0
    );

    ide_signals[SIG_SET_WORD_WRAP] = g_signal_new(
        "set-word-wrap",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN
    );

    ide_signals[SIG_SET_TAB_REPLACE] = g_signal_new(
        "set-tab-replace",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN
    );

    ide_signals[SIG_SET_TAB_WIDTH] = g_signal_new(
        "set-tab-width",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_INT
    );

    ide_signals[SIG_SET_GIT_BLAME] = g_signal_new(
        "set-git-blame",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN
    );

    ide_signals[SIG_GIT_BLAME_ENABLED_CHANGED] = g_signal_new(
        "git-blame-enabled-changed",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN
    );

    ide_signals[SIG_OPEN_TAB_MODULE] = g_signal_new(
        "open-tab-module",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING
    );

    ide_signals[SIG_TERMINAL_VISIBILITY_CHANGED] = g_signal_new(
        "terminal-visibility-changed",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN
    );

    ide_signals[SIG_CLOSE_PROJECT] = g_signal_new(
        "close-project",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0
    );
}

static void crem_ide_window_init(CremIdeWindow *self) {
    self->project_path = NULL;
    memset(&self->project_info, 0, sizeof(self->project_info));
    self->find_generation = 0;
    self->terminal_panel = NULL;

    gtk_window_set_title(GTK_WINDOW(self), "Cremniy");
    gtk_window_set_default_size(GTK_WINDOW(self), 1200, 800);
    gtk_window_maximize(GTK_WINDOW(self));

    self->root_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_window_set_child(GTK_WINDOW(self), self->root_box);

    GtkWidget *menubar = crem_menu_bar_builder_build(GTK_WIDGET(self));
    if (menubar) {
        gtk_box_append(GTK_BOX(self->root_box), menubar);
    }

    self->vertical_paned = gtk_paned_new(GTK_ORIENTATION_VERTICAL);
    gtk_widget_set_vexpand(self->vertical_paned, TRUE);
    gtk_box_append(GTK_BOX(self->root_box), self->vertical_paned);

    self->main_paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_set_start_child(GTK_PANED(self->vertical_paned), self->main_paned);
    gtk_paned_set_resize_start_child(GTK_PANED(self->vertical_paned), TRUE);
    gtk_paned_set_shrink_start_child(GTK_PANED(self->vertical_paned), FALSE);
    gtk_paned_set_resize_end_child(GTK_PANED(self->vertical_paned), TRUE);
    gtk_paned_set_shrink_end_child(GTK_PANED(self->vertical_paned), TRUE);
    gtk_paned_set_position(GTK_PANED(self->vertical_paned), 800);

    self->left_sidebar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(self->left_sidebar, 200, -1);

    self->files_tab_widget = crem_files_tab_widget_new();
    gtk_widget_set_name(self->files_tab_widget, "filesTabWidget");
    gtk_widget_set_hexpand(self->files_tab_widget, TRUE);
    gtk_widget_set_vexpand(self->files_tab_widget, TRUE);

    gtk_paned_set_start_child(GTK_PANED(self->main_paned), self->left_sidebar);
    gtk_paned_set_resize_start_child(GTK_PANED(self->main_paned), FALSE);
    gtk_paned_set_shrink_start_child(GTK_PANED(self->main_paned), FALSE);

    gtk_paned_set_end_child(GTK_PANED(self->main_paned), self->files_tab_widget);
    gtk_paned_set_resize_end_child(GTK_PANED(self->main_paned), TRUE);
    gtk_paned_set_shrink_end_child(GTK_PANED(self->main_paned), FALSE);
    gtk_paned_set_position(GTK_PANED(self->main_paned), 200);

    self->status_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(self->status_bar, 8);
    gtk_widget_set_margin_end(self->status_bar, 8);
    gtk_widget_set_margin_top(self->status_bar, 2);
    gtk_widget_set_margin_bottom(self->status_bar, 2);

    self->status_label = gtk_label_new("");
    gtk_widget_set_hexpand(self->status_label, TRUE);
    gtk_label_set_xalign(GTK_LABEL(self->status_label), 1.0f);
    gtk_box_append(GTK_BOX(self->status_bar), self->status_label);
    gtk_box_append(GTK_BOX(self->root_box), self->status_bar);

    g_signal_connect(self->files_tab_widget, "status-bar-info-changed",
                     G_CALLBACK(on_files_tab_status_changed), self);
    g_signal_connect(self->files_tab_widget, "tab-close-requested",
                     G_CALLBACK(on_files_tab_close_requested), self);
    g_signal_connect(self->files_tab_widget, "git-blame-enabled-changed",
                     G_CALLBACK(on_files_tab_git_blame_changed), self);
    g_signal_connect(self->files_tab_widget, "search-documents-changed",
                     G_CALLBACK(on_files_tab_search_docs_changed), self);

    self->window_shortcuts = GTK_SHORTCUT_CONTROLLER(gtk_shortcut_controller_new());
    gtk_shortcut_controller_set_scope(self->window_shortcuts, GTK_SHORTCUT_SCOPE_MANAGED);

    gtk_shortcut_controller_add_shortcut(
        self->window_shortcuts,
        gtk_shortcut_new(gtk_keyval_trigger_new(GDK_KEY_Escape, 0),
                         gtk_callback_action_new(on_shortcut_escape, self, NULL))
    );
    gtk_shortcut_controller_add_shortcut(
        self->window_shortcuts,
        gtk_shortcut_new(gtk_keyval_trigger_new(GDK_KEY_F3, 0),
                         gtk_callback_action_new(on_shortcut_f3, self, NULL))
    );
    gtk_shortcut_controller_add_shortcut(
        self->window_shortcuts,
        gtk_shortcut_new(gtk_keyval_trigger_new(GDK_KEY_F3, GDK_SHIFT_MASK),
                         gtk_callback_action_new(on_shortcut_shift_f3, self, NULL))
    );

    gtk_widget_add_controller(GTK_WIDGET(self), GTK_EVENT_CONTROLLER(self->window_shortcuts));
}

GtkWidget *crem_ide_window_new(GtkApplication *app, const char *project_path) {
    const char *safe_path = project_path ? project_path : "";
    GtkWidget *win = g_object_new(
        CREM_TYPE_IDE_WINDOW,
        "application", app,
        "project-path", safe_path,
        NULL
    );
    CremIdeWindow *self = CREM_IDE_WINDOW(win);

    if (!crem_project_info_load(safe_path, &self->project_info)) {
        gchar *dir_name = g_path_get_basename(safe_path);
        crem_project_info_clear(&self->project_info);
        self->project_info.name = crem_strdup(dir_name ? dir_name : "");
        self->project_info.path = crem_strdup(safe_path);
        g_free(dir_name);
        crem_project_info_save(&self->project_info);
    }

    self->files_tree_view = crem_file_tree_panel_new(safe_path);
    gtk_widget_set_vexpand(self->files_tree_view, TRUE);
    gtk_box_append(GTK_BOX(self->left_sidebar), self->files_tree_view);
    g_signal_connect(self->files_tree_view, "open-file-requested",
                     G_CALLBACK(on_file_tree_open_requested), self);

    self->search_panel = crem_find_panel_new(safe_path);
    gtk_widget_set_visible(self->search_panel, FALSE);
    gtk_widget_set_size_request(self->search_panel, 360, -1);
    gtk_box_append(GTK_BOX(self->root_box), self->search_panel);

    g_signal_connect(self->search_panel, "close-requested",
                     G_CALLBACK(on_search_panel_close_requested), self);
    g_signal_connect(self->search_panel, "status-message",
                     G_CALLBACK(on_search_panel_status_message), self);
    g_signal_connect(self->search_panel, "search-requested",
                     G_CALLBACK(on_search_panel_search_requested), self);
    g_signal_connect(self->search_panel, "search-invalidated",
                     G_CALLBACK(on_search_panel_invalidated), self);
    g_signal_connect(self->search_panel, "result-activated",
                     G_CALLBACK(on_search_panel_result_activated), self);
    g_signal_connect(self->search_panel, "replace-requested",
                     G_CALLBACK(on_search_panel_replace_requested), self);
    g_signal_connect(self->search_panel, "replace-all-requested",
                     G_CALLBACK(on_search_panel_replace_all_requested), self);

    g_idle_add(on_configure_build_idle, self);

    return win;
}

bool crem_ide_window_git_blame_enabled(CremIdeWindow *self) {
    if (!self || !self->files_tab_widget) {
        return false;
    }
    return crem_files_tab_widget_git_blame_enabled(self->files_tab_widget);
}

void crem_ide_window_configurate_build(CremIdeWindow *self) {
    if (!self) {
        return;
    }
    const char *cmd = self->project_info.build_command;
    if (!cmd) {
        crem_ide_window_open_build_configurate(self);
        return;
    }
    gchar *trimmed = g_strdup(cmd);
    g_strstrip(trimmed);
    bool empty = (trimmed[0] == '\0');
    g_free(trimmed);
    if (empty) {
        crem_ide_window_open_build_configurate(self);
    }
}

void crem_ide_window_open_build_configurate(CremIdeWindow *self) {
    if (!self) {
        return;
    }
    if (crem_configure_build_dialog_run(GTK_WINDOW(self), &self->project_info)) {
        crem_project_info_save(&self->project_info);
    }
}

void crem_ide_window_on_build(CremIdeWindow *self) {
    if (self && self->files_tab_widget) {
        crem_files_tab_widget_create_build_tab(self->files_tab_widget, &self->project_info);
    }
}

void crem_ide_window_on_open_build_configurate(CremIdeWindow *self) {
    crem_ide_window_open_build_configurate(self);
}

void crem_ide_window_on_toggle_terminal(CremIdeWindow *self, bool checked) {
    if (!self) {
        return;
    }

    if (checked && !self->terminal_panel) {
        GtkWidget *panel = crem_terminal_panel_new(self->project_path);
        self->terminal_panel = panel;
        if (self->vertical_paned) {
            gtk_paned_set_end_child(GTK_PANED(self->vertical_paned), panel);
            gtk_paned_set_position(GTK_PANED(self->vertical_paned), 800);
        }
        g_signal_connect(panel, "close-requested",
                         G_CALLBACK(on_terminal_panel_close_requested), self);
    }

    if (!self->terminal_panel) {
        g_signal_emit(self, ide_signals[SIG_TERMINAL_VISIBILITY_CHANGED], 0, FALSE);
        return;
    }

    gtk_widget_set_visible(self->terminal_panel, checked ? TRUE : FALSE);
    g_signal_emit(self, ide_signals[SIG_TERMINAL_VISIBILITY_CHANGED], 0, checked ? TRUE : FALSE);

    if (checked) {
        crem_terminal_panel_focus_active(self->terminal_panel);
    }
}

void crem_ide_window_on_set_word_wrap(CremIdeWindow *self, bool checked) {
    if (self) {
        g_signal_emit(self, ide_signals[SIG_SET_WORD_WRAP], 0, checked ? TRUE : FALSE);
    }
}

void crem_ide_window_on_set_tab_replace(CremIdeWindow *self, bool checked) {
    if (self) {
        g_signal_emit(self, ide_signals[SIG_SET_TAB_REPLACE], 0, checked ? TRUE : FALSE);
    }
}

void crem_ide_window_on_set_tab_width(CremIdeWindow *self, int width) {
    if (self) {
        g_signal_emit(self, ide_signals[SIG_SET_TAB_WIDTH], 0, width);
    }
}

void crem_ide_window_on_set_git_blame(CremIdeWindow *self, bool enabled) {
    if (self) {
        g_signal_emit(self, ide_signals[SIG_SET_GIT_BLAME], 0, enabled ? TRUE : FALSE);
    }
}

void crem_ide_window_on_toggle_file_tree(CremIdeWindow *self, bool checked) {
    if (self && self->left_sidebar) {
        gtk_widget_set_visible(self->left_sidebar, checked ? TRUE : FALSE);
    }
}

void crem_ide_window_on_closing_project(CremIdeWindow *self) {
    if (!self) {
        return;
    }
    g_signal_emit(self, ide_signals[SIG_CLOSE_PROJECT], 0);
    gtk_window_destroy(GTK_WINDOW(self));
}

void crem_ide_window_on_new_project(CremIdeWindow *self) {
    (void)self;
}

void crem_ide_window_on_open_project(CremIdeWindow *self) {
    (void)self;
}

void crem_ide_window_on_save_file(CremIdeWindow *self) {
    if (!self) {
        return;
    }
    g_debug("CremIdeWindow::on_save_file");
    g_signal_emit(self, ide_signals[SIG_SAVE_FILE], 0);
}

void crem_ide_window_on_open_settings(CremIdeWindow *self) {
    if (!self) {
        return;
    }
    crem_settings_dialog_run(GTK_WINDOW(self));
}

void crem_ide_window_show_search(CremIdeWindow *self, CremSearchScope scope, bool replace_mode) {
    if (!self) {
        return;
    }
    if (self->search_panel) {
        gtk_widget_set_visible(self->search_panel, TRUE);
    }

    int total_width = gtk_widget_get_width(GTK_WIDGET(self->main_paned));
    if (total_width < 1) {
        total_width = 1200;
    }
    int sidebar_width = gtk_widget_get_width(self->left_sidebar);
    if (sidebar_width < 180) {
        sidebar_width = 180;
    }
    int panel_width = total_width / 3;
    if (panel_width < 360) {
        panel_width = 360;
    }
    if (panel_width > 480) {
        panel_width = 480;
    }
    int editor_width = total_width - sidebar_width - panel_width;
    if (editor_width < 320) {
        editor_width = 320;
    }
    if (self->main_paned) {
        gtk_paned_set_position(GTK_PANED(self->main_paned), sidebar_width);
    }

    const char *selected_text = NULL;
    if (self->files_tab_widget) {
        selected_text = crem_files_tab_widget_selected_search_text(self->files_tab_widget);
    }
    if (self->search_panel) {
        crem_find_panel_open(self->search_panel, scope, replace_mode, selected_text);
    }
}

void crem_ide_window_on_find(CremIdeWindow *self) {
    crem_ide_window_show_search(self, CREM_SEARCH_SCOPE_CURRENT_FILE, false);
}

void crem_ide_window_on_find_open_files(CremIdeWindow *self) {
    crem_ide_window_show_search(self, CREM_SEARCH_SCOPE_OPEN_FILES, false);
}

void crem_ide_window_on_find_in_project(CremIdeWindow *self) {
    crem_ide_window_show_search(self, CREM_SEARCH_SCOPE_PROJECT, false);
}

void crem_ide_window_on_replace(CremIdeWindow *self) {
    crem_ide_window_show_search(self, CREM_SEARCH_SCOPE_CURRENT_FILE, true);
}
