#include "findpanel.h"

#include <gio/gio.h>
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    GtkWidget *root;
    char *project_path;

    GtkWidget *replace_toggle;
    GtkWidget *search_entry;
    GtkWidget *scope_dropdown;
    GtkStringList *scope_model;

    GtkWidget *match_case_btn;
    GtkWidget *whole_word_btn;
    GtkWidget *regex_btn;

    GtkWidget *previous_btn;
    GtkWidget *next_btn;
    GtkWidget *close_btn;

    GtkWidget *replace_row;
    GtkWidget *replace_entry;
    GtkWidget *replace_btn;
    GtkWidget *replace_all_btn;

    GtkWidget *filter_row;
    GtkWidget *include_entry;
    GtkWidget *exclude_entry;

    GtkWidget *results_stack;
    GtkWidget *results_list;
    GtkWidget *empty_box;
    GtkWidget *empty_title_label;
    GtkWidget *empty_detail_label;
    GtkWidget *status_label;

    GtkEventController *key_controller;
    GHashTable *row_match_index;

    SearchReport report;
    gboolean replace_mode;
    guint search_timer_id;
    gboolean destroyed;

    FindPanelSearchCb on_search_requested;
    void *search_requested_user_data;

    FindPanelInvalidateCb on_search_invalidated;
    void *search_invalidated_user_data;

    FindPanelResultActivatedCb on_result_activated;
    void *result_activated_user_data;

    FindPanelReplaceCb on_replace_requested;
    void *replace_requested_user_data;

    FindPanelReplaceAllCb on_replace_all_requested;
    void *replace_all_requested_user_data;

    FindPanelStatusCb on_status_message;
    void *status_message_user_data;

    FindPanelCloseCb on_close_requested;
    void *close_requested_user_data;
} FindPanelData;

typedef struct {
    GMainLoop *loop;
    gboolean confirmed;
} ReplaceAllConfirmResult;

static FindPanelData *get_fp_data(GtkWidget *panel) {
    if (!panel) {
        return NULL;
    }
    return (FindPanelData *)g_object_get_data(G_OBJECT(panel), "find-panel-data");
}

static char *clean_path_str(const char *path) {
    if (!path || path[0] == '\0') {
        return g_strdup("");
    }
    char *canon = g_canonicalize_filename(path, NULL);
    if (!canon) {
        return g_strdup(path);
    }
    for (char *p = canon; *p != '\0'; p++) {
        if (*p == '\\') {
            *p = '/';
        }
    }
    return canon;
}

static void clear_report_data(SearchReport *report) {
    if (!report) {
        return;
    }
    g_free(report->error);
    report->error = NULL;
    if (report->matches) {
        for (size_t i = 0; i < report->match_count; i++) {
            g_free(report->matches[i].filePath);
            g_free(report->matches[i].preview);
        }
        g_free(report->matches);
        report->matches = NULL;
    }
    report->match_count = 0;
    report->filesSearched = 0;
    report->filesSkipped = 0;
    report->truncated = FALSE;
}

static void copy_report_data(SearchReport *dst, const SearchReport *src) {
    clear_report_data(dst);
    if (!dst || !src) {
        return;
    }
    dst->error = src->error ? g_strdup(src->error) : NULL;
    dst->filesSearched = src->filesSearched;
    dst->filesSkipped = src->filesSkipped;
    dst->truncated = src->truncated;
    dst->match_count = src->match_count;
    if (src->match_count > 0 && src->matches) {
        dst->matches = g_new0(SearchMatch, src->match_count);
        for (size_t i = 0; i < src->match_count; i++) {
            dst->matches[i].filePath = src->matches[i].filePath
                ? g_strdup(src->matches[i].filePath)
                : g_strdup("");
            dst->matches[i].preview = src->matches[i].preview
                ? g_strdup(src->matches[i].preview)
                : g_strdup("");
            dst->matches[i].line = src->matches[i].line;
            dst->matches[i].column = src->matches[i].column;
            dst->matches[i].length = src->matches[i].length;
        }
    }
}

static void cancel_search_timer(FindPanelData *data) {
    if (data && data->search_timer_id != 0) {
        g_source_remove(data->search_timer_id);
        data->search_timer_id = 0;
    }
}

static SearchScope get_selected_scope(FindPanelData *data) {
    if (!data || !data->scope_dropdown) {
        return SEARCH_SCOPE_CURRENT_FILE;
    }
    guint sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->scope_dropdown));
    if (sel == 1) {
        return SEARCH_SCOPE_OPEN_FILES;
    }
    if (sel == 2) {
        return SEARCH_SCOPE_PROJECT;
    }
    return SEARCH_SCOPE_CURRENT_FILE;
}

static void set_selected_scope(FindPanelData *data, SearchScope scope) {
    if (!data || !data->scope_dropdown) {
        return;
    }
    guint idx = 0;
    if (scope == SEARCH_SCOPE_OPEN_FILES) {
        idx = 1;
    } else if (scope == SEARCH_SCOPE_PROJECT) {
        idx = 2;
    }
    gtk_drop_down_set_selected(GTK_DROP_DOWN(data->scope_dropdown), idx);
}

static void set_widget_css_state(GtkWidget *widget, const char *state_class) {
    if (!widget) {
        return;
    }
    gtk_widget_remove_css_class(widget, "state-error");
    gtk_widget_remove_css_class(widget, "state-busy");
    gtk_widget_remove_css_class(widget, "state-warning");
    gtk_widget_remove_css_class(widget, "state-normal");
    if (state_class && state_class[0] != '\0') {
        gtk_widget_add_css_class(widget, state_class);
    }
}

static void clear_listbox_children(GtkListBox *box) {
    if (!box) {
        return;
    }
    GtkWidget *child = gtk_widget_get_first_child(GTK_WIDGET(box));
    while (child) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        gtk_list_box_remove(box, child);
        child = next;
    }
}

static gboolean on_search_timer_fired(gpointer user_data) {
    FindPanelData *data = (FindPanelData *)user_data;
    if (!data || data->destroyed) {
        return G_SOURCE_REMOVE;
    }
    data->search_timer_id = 0;
    if (data->on_search_requested) {
        SearchOptions opts = currentOptions(data->root);
        data->on_search_requested(&opts, data->search_requested_user_data);
        g_free(opts.query);
        g_free(opts.replacement);
        g_free(opts.includePattern);
        g_free(opts.excludePattern);
    }
    return G_SOURCE_REMOVE;
}

static void on_any_search_input_changed(GtkEditable *editable, gpointer user_data) {
    (void)editable;
    FindPanelData *data = (FindPanelData *)user_data;
    if (data && !data->destroyed) {
        scheduleSearch(data->root);
    }
}

static void on_replace_text_changed(GtkEditable *editable, gpointer user_data) {
    (void)editable;
    FindPanelData *data = (FindPanelData *)user_data;
    if (!data || data->destroyed || !data->regex_btn) {
        return;
    }
    if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(data->regex_btn))) {
        scheduleSearch(data->root);
    }
}

static void on_scope_changed(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)obj;
    (void)pspec;
    FindPanelData *data = (FindPanelData *)user_data;
    if (!data || data->destroyed) {
        return;
    }
    SearchScope scope = get_selected_scope(data);
    if (data->filter_row) {
        gtk_widget_set_visible(data->filter_row, scope == SEARCH_SCOPE_PROJECT);
    }
    scheduleSearch(data->root);
}

static void on_option_toggled(GtkToggleButton *btn, gpointer user_data) {
    (void)btn;
    FindPanelData *data = (FindPanelData *)user_data;
    if (data && !data->destroyed) {
        scheduleSearch(data->root);
    }
}

static void on_replace_toggle_toggled(GtkToggleButton *btn, gpointer user_data) {
    FindPanelData *data = (FindPanelData *)user_data;
    if (!data || data->destroyed || !btn) {
        return;
    }
    setReplaceMode(data->root, gtk_toggle_button_get_active(btn));
}

static void on_prev_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FindPanelData *data = (FindPanelData *)user_data;
    if (data && !data->destroyed) {
        selectAdjacentResult(data->root, FALSE);
    }
}

static void on_next_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FindPanelData *data = (FindPanelData *)user_data;
    if (data && !data->destroyed) {
        selectAdjacentResult(data->root, TRUE);
    }
}

static void on_replace_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FindPanelData *data = (FindPanelData *)user_data;
    if (data && !data->destroyed) {
        replaceCurrentResult(data->root);
    }
}

static void on_replace_all_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FindPanelData *data = (FindPanelData *)user_data;
    if (data && !data->destroyed) {
        replaceAllResults(data->root);
    }
}

static void on_close_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FindPanelData *data = (FindPanelData *)user_data;
    if (data && !data->destroyed && data->on_close_requested) {
        data->on_close_requested(data->close_requested_user_data);
    }
}

static void on_results_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer user_data) {
    (void)box;
    FindPanelData *data = (FindPanelData *)user_data;
    if (!data || data->destroyed || !data->replace_btn) {
        return;
    }
    gboolean has_match = FALSE;
    if (row && data->row_match_index) {
        gpointer val = g_hash_table_lookup(data->row_match_index, row);
        if (val) {
            int idx = GPOINTER_TO_INT(val) - 1;
            has_match = (idx >= 0 && (size_t)idx < data->report.match_count);
        }
    }
    gtk_widget_set_sensitive(data->replace_btn, data->replace_mode && has_match);
}

static void on_results_row_activated(GtkListBox *box, GtkListBoxRow *row, gpointer user_data) {
    (void)box;
    FindPanelData *data = (FindPanelData *)user_data;
    if (!data || data->destroyed || !row || !data->row_match_index) {
        return;
    }
    gpointer val = g_hash_table_lookup(data->row_match_index, row);
    if (!val) {
        return;
    }
    int idx = GPOINTER_TO_INT(val) - 1;
    if (idx >= 0 && (size_t)idx < data->report.match_count && data->on_result_activated) {
        data->on_result_activated(&data->report.matches[idx], data->result_activated_user_data);
    }
}

static gboolean on_panel_key_pressed(GtkEventControllerKey *controller, guint keyval, guint keycode, GdkModifierType state, gpointer user_data) {
    (void)controller;
    (void)keycode;
    FindPanelData *data = (FindPanelData *)user_data;
    if (!data || data->destroyed) {
        return FALSE;
    }

    guint mods = state & gtk_accelerator_get_default_mod_mask();
    if (keyval == GDK_KEY_Escape) {
        if (data->on_close_requested) {
            data->on_close_requested(data->close_requested_user_data);
        }
        return TRUE;
    }
    if (keyval == GDK_KEY_F3 && mods == 0) {
        selectAdjacentResult(data->root, TRUE);
        return TRUE;
    }
    if (keyval == GDK_KEY_F3 && mods == GDK_SHIFT_MASK) {
        selectAdjacentResult(data->root, FALSE);
        return TRUE;
    }
    return FALSE;
}

static void on_confirm_choice(GtkButton *btn, gpointer user_data) {
    ReplaceAllConfirmResult *res = (ReplaceAllConfirmResult *)user_data;
    if (!res || !btn) {
        return;
    }
    gpointer flag = g_object_get_data(G_OBJECT(btn), "confirm-choice");
    res->confirmed = (flag != NULL);
    if (res->loop && g_main_loop_is_running(res->loop)) {
        g_main_loop_quit(res->loop);
    }
}

static gboolean on_confirm_dialog_close(GtkWindow *win, gpointer user_data) {
    (void)win;
    ReplaceAllConfirmResult *res = (ReplaceAllConfirmResult *)user_data;
    if (res) {
        res->confirmed = FALSE;
        if (res->loop && g_main_loop_is_running(res->loop)) {
            g_main_loop_quit(res->loop);
        }
    }
    return FALSE;
}

static gboolean prompt_replace_all_confirm(GtkWidget *anchor, size_t match_count, size_t file_count) {
    ReplaceAllConfirmResult res = {
        .loop = g_main_loop_new(NULL, FALSE),
        .confirmed = FALSE
    };

    GtkRoot *root_win = anchor ? gtk_widget_get_root(anchor) : NULL;
    GtkWindow *parent = GTK_IS_WINDOW(root_win) ? GTK_WINDOW(root_win) : NULL;

    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), "Replace all matches");
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(dialog), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 360, -1);
    if (parent) {
        gtk_window_set_transient_for(GTK_WINDOW(dialog), parent);
    }

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_start(vbox, 16);
    gtk_widget_set_margin_end(vbox, 16);
    gtk_widget_set_margin_top(vbox, 16);
    gtk_widget_set_margin_bottom(vbox, 16);
    gtk_window_set_child(GTK_WINDOW(dialog), vbox);

    char msg[256];
    snprintf(
        msg,
        sizeof(msg),
        "Replace %zu match(es) in %zu file(s)?",
        match_count,
        file_count
    );
    GtkWidget *label = gtk_label_new(msg);
    label_set_wrap_safe:
    gtk_label_set_wrap(GTK_LABEL(label), TRUE);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(vbox), label);
    goto after_label;
    (void)label_set_wrap_safe;

after_label: {
    }

    GtkWidget *btn_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(btn_row, GTK_ALIGN_END);

    static int accept_marker = 1;
    GtkWidget *replace_btn = gtk_button_new_with_label("Replace all");
    GtkWidget *cancel_btn = gtk_button_new_with_label("Cancel");

    g_object_set_data(G_OBJECT(replace_btn), "confirm-choice", &accept_marker);
    g_signal_connect(replace_btn, "clicked", G_CALLBACK(on_confirm_choice), &res);
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_confirm_choice), &res);
    g_signal_connect(dialog, "close-request", G_CALLBACK(on_confirm_dialog_close), &res);

    gtk_box_append(GTK_BOX(btn_row), replace_btn);
    gtk_box_append(GTK_BOX(btn_row), cancel_btn);
    gtk_box_append(GTK_BOX(vbox), btn_row);

    gtk_window_present(GTK_WINDOW(dialog));
    g_main_loop_run(res.loop);

    g_main_loop_unref(res.loop);
    gtk_window_destroy(GTK_WINDOW(dialog));
    return res.confirmed;
}

static void on_panel_destroy(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    FindPanelData *data = (FindPanelData *)user_data;
    if (!data) {
        return;
    }
    data->destroyed = TRUE;
    cancel_search_timer(data);
    clear_report_data(&data->report);
    if (data->row_match_index) {
        g_hash_table_destroy(data->row_match_index);
        data->row_match_index = NULL;
    }
    g_free(data->project_path);
    g_free(data);
}

static GtkWidget *make_option_toggle(const char *text, const char *accessible_name, const char *tooltip) {
    GtkWidget *btn = gtk_toggle_button_new_with_label(text ? text : "");
    gtk_widget_add_css_class(btn, "search-option-button");
    gtk_widget_set_size_request(btn, 32, 30);
    if (accessible_name) {
        gtk_accessible_update_property(
            GTK_ACCESSIBLE(btn),
            GTK_ACCESSIBLE_PROPERTY_LABEL, accessible_name,
            -1
        );
    }
    if (tooltip) {
        gtk_widget_set_tooltip_text(btn, tooltip);
    }
    return btn;
}

void buildUi(GtkWidget *panel) {
    FindPanelData *data = get_fp_data(panel);
    if (!data || !data->root) {
        return;
    }

    GtkWidget *root_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 7);
    gtk_widget_set_margin_start(root_box, 10);
    gtk_widget_set_margin_end(root_box, 10);
    gtk_widget_set_margin_top(root_box, 8);
    gtk_widget_set_margin_bottom(root_box, 8);
    gtk_box_append(GTK_BOX(data->root), root_box);

    /* Search row */
    GtkWidget *search_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

    data->replace_toggle = gtk_toggle_button_new_with_label("›");
    gtk_widget_add_css_class(data->replace_toggle, "search-disclosure-button");
    gtk_widget_set_tooltip_text(data->replace_toggle, "Show replace controls (Ctrl+H)");
    gtk_accessible_update_property(
        GTK_ACCESSIBLE(data->replace_toggle),
        GTK_ACCESSIBLE_PROPERTY_LABEL, "Show replace controls",
        -1
    );

    GtkWidget *search_label = gtk_label_new("Search");
    gtk_widget_add_css_class(search_label, "search-field-label");

    data->search_entry = gtk_entry_new();
    gtk_widget_add_css_class(data->search_entry, "search-query-edit");
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->search_entry), "Text or regular expression");
    gtk_widget_set_hexpand(data->search_entry, TRUE);
    gtk_accessible_update_property(
        GTK_ACCESSIBLE(data->search_entry),
        GTK_ACCESSIBLE_PROPERTY_LABEL, "Search text",
        -1
    );

    data->close_btn = gtk_button_new_from_icon_name("window-close-symbolic");
    gtk_widget_add_css_class(data->close_btn, "search-close-button");
    gtk_widget_set_size_request(data->close_btn, 32, 30);
    gtk_widget_set_tooltip_text(data->close_btn, "Close search (Esc)");
    gtk_accessible_update_property(
        GTK_ACCESSIBLE(data->close_btn),
        GTK_ACCESSIBLE_PROPERTY_LABEL, "Close search",
        -1
    );

    gtk_box_append(GTK_BOX(search_row), data->replace_toggle);
    gtk_box_append(GTK_BOX(search_row), search_label);
    gtk_box_append(GTK_BOX(search_row), data->search_entry);
    gtk_box_append(GTK_BOX(search_row), data->close_btn);
    gtk_box_append(GTK_BOX(root_box), search_row);

    /* Options row */
    GtkWidget *options_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(options_row, 38);
    gtk_widget_set_margin_end(options_row, 38);

    data->scope_model = gtk_string_list_new(NULL);
    gtk_string_list_append(data->scope_model, "Current file");
    gtk_string_list_append(data->scope_model, "Open files");
    gtk_string_list_append(data->scope_model, "Entire project");

    data->scope_dropdown = gtk_drop_down_new(G_LIST_MODEL(data->scope_model), NULL);
    gtk_widget_add_css_class(data->scope_dropdown, "search-scope-combo");
    gtk_widget_set_hexpand(data->scope_dropdown, TRUE);
    gtk_accessible_update_property(
        GTK_ACCESSIBLE(data->scope_dropdown),
        GTK_ACCESSIBLE_PROPERTY_LABEL, "Search scope",
        -1
    );

    data->match_case_btn = make_option_toggle("Aa", "Match case", "Match case");
    data->whole_word_btn = make_option_toggle("W", "Match whole word", "Match whole word");
    data->regex_btn = make_option_toggle(".*", "Use regular expression", "Use regular expression");

    gtk_box_append(GTK_BOX(options_row), data->scope_dropdown);
    gtk_box_append(GTK_BOX(options_row), data->match_case_btn);
    gtk_box_append(GTK_BOX(options_row), data->whole_word_btn);
    gtk_box_append(GTK_BOX(options_row), data->regex_btn);
    gtk_box_append(GTK_BOX(root_box), options_row);

    /* Navigation row */
    GtkWidget *nav_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(nav_row, 38);
    gtk_widget_set_margin_end(nav_row, 38);

    data->previous_btn = gtk_button_new_with_label("Previous");
    gtk_widget_set_tooltip_text(data->previous_btn, "Previous result (Shift+F3)");
    gtk_widget_set_hexpand(data->previous_btn, TRUE);

    data->next_btn = gtk_button_new_with_label("Next");
    gtk_widget_set_tooltip_text(data->next_btn, "Next result (F3)");
    gtk_widget_set_hexpand(data->next_btn, TRUE);

    gtk_box_append(GTK_BOX(nav_row), data->previous_btn);
    gtk_box_append(GTK_BOX(nav_row), data->next_btn);
    gtk_box_append(GTK_BOX(root_box), nav_row);

    /* Replace row */
    data->replace_row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_start(data->replace_row, 38);
    gtk_widget_set_margin_end(data->replace_row, 38);

    GtkWidget *replace_field_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *replace_label = gtk_label_new("Replace");
    data->replace_entry = gtk_entry_new();
    gtk_widget_add_css_class(data->replace_entry, "search-replacement-edit");
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->replace_entry), "Replacement text");
    gtk_widget_set_hexpand(data->replace_entry, TRUE);
    gtk_accessible_update_property(
        GTK_ACCESSIBLE(data->replace_entry),
        GTK_ACCESSIBLE_PROPERTY_LABEL, "Replacement text",
        -1
    );

    gtk_box_append(GTK_BOX(replace_field_row), replace_label);
    gtk_box_append(GTK_BOX(replace_field_row), data->replace_entry);

    GtkWidget *replace_actions_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    data->replace_btn = gtk_button_new_with_label("Replace result");
    gtk_widget_set_hexpand(data->replace_btn, TRUE);
    data->replace_all_btn = gtk_button_new_with_label("Replace all");
    gtk_widget_set_hexpand(data->replace_all_btn, TRUE);

    gtk_box_append(GTK_BOX(replace_actions_row), data->replace_btn);
    gtk_box_append(GTK_BOX(replace_actions_row), data->replace_all_btn);

    gtk_box_append(GTK_BOX(data->replace_row), replace_field_row);
    gtk_box_append(GTK_BOX(data->replace_row), replace_actions_row);
    gtk_box_append(GTK_BOX(root_box), data->replace_row);

    /* Filter row */
    data->filter_row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_start(data->filter_row, 38);
    gtk_widget_set_margin_end(data->filter_row, 38);

    GtkWidget *inc_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *inc_label = gtk_label_new("Include");
    gtk_widget_set_size_request(inc_label, 64, -1);
    gtk_widget_set_halign(inc_label, GTK_ALIGN_START);
    data->include_entry = gtk_entry_new();
    gtk_widget_add_css_class(data->include_entry, "search-include-edit");
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->include_entry), "For example: *.cpp, src/*");
    gtk_widget_set_hexpand(data->include_entry, TRUE);
    gtk_accessible_update_property(
        GTK_ACCESSIBLE(data->include_entry),
        GTK_ACCESSIBLE_PROPERTY_LABEL, "Files to include",
        -1
    );
    gtk_box_append(GTK_BOX(inc_row), inc_label);
    gtk_box_append(GTK_BOX(inc_row), data->include_entry);

    GtkWidget *exc_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *exc_label = gtk_label_new("Exclude");
    gtk_widget_set_size_request(exc_label, 64, -1);
    gtk_widget_set_halign(exc_label, GTK_ALIGN_START);
    data->exclude_entry = gtk_entry_new();
    gtk_widget_add_css_class(data->exclude_entry, "search-exclude-edit");
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->exclude_entry), "For example: build, *.min.js");
    gtk_widget_set_hexpand(data->exclude_entry, TRUE);
    gtk_accessible_update_property(
        GTK_ACCESSIBLE(data->exclude_entry),
        GTK_ACCESSIBLE_PROPERTY_LABEL, "Files to exclude",
        -1
    );
    gtk_box_append(GTK_BOX(exc_row), exc_label);
    gtk_box_append(GTK_BOX(exc_row), data->exclude_entry);

    gtk_box_append(GTK_BOX(data->filter_row), inc_row);
    gtk_box_append(GTK_BOX(data->filter_row), exc_row);
    gtk_box_append(GTK_BOX(root_box), data->filter_row);

    /* Results stack */
    data->results_stack = gtk_stack_new();
    gtk_widget_set_vexpand(data->results_stack, TRUE);
    gtk_widget_set_hexpand(data->results_stack, TRUE);

    GtkWidget *scroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(scroller),
        GTK_POLICY_AUTOMATIC,
        GTK_POLICY_AUTOMATIC
    );

    data->results_list = gtk_list_box_new();
    gtk_widget_add_css_class(data->results_list, "search-results-list");
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(data->results_list), GTK_SELECTION_SINGLE);
    gtk_accessible_update_property(
        GTK_ACCESSIBLE(data->results_list),
        GTK_ACCESSIBLE_PROPERTY_LABEL, "Search results",
        -1
    );
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), data->results_list);

    data->empty_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    gtk_widget_set_valign(data->empty_box, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(data->empty_box, GTK_ALIGN_CENTER);

    data->empty_title_label = gtk_label_new("");
    gtk_widget_add_css_class(data->empty_title_label, "search-empty-title");
    gtk_label_set_justify(GTK_LABEL(data->empty_title_label), GTK_JUSTIFY_CENTER);

    data->empty_detail_label = gtk_label_new("");
    gtk_widget_add_css_class(data->empty_detail_label, "search-empty-detail");
    gtk_label_set_justify(GTK_LABEL(data->empty_detail_label), GTK_JUSTIFY_CENTER);
    gtk_label_set_wrap(GTK_LABEL(data->empty_detail_label), TRUE);

    gtk_box_append(GTK_BOX(data->empty_box), data->empty_title_label);
    gtk_box_append(GTK_BOX(data->empty_box), data->empty_detail_label);

    gtk_stack_add_named(GTK_STACK(data->results_stack), scroller, "results");
    gtk_stack_add_named(GTK_STACK(data->results_stack), data->empty_box, "empty");
    gtk_box_append(GTK_BOX(root_box), data->results_stack);

    /* Status label */
    data->status_label = gtk_label_new("");
    gtk_widget_add_css_class(data->status_label, "search-status-label");
    gtk_widget_set_halign(data->status_label, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(data->status_label), TRUE);
    gtk_accessible_update_property(
        GTK_ACCESSIBLE(data->status_label),
        GTK_ACCESSIBLE_PROPERTY_LABEL, "Search status",
        -1
    );
    gtk_box_append(GTK_BOX(root_box), data->status_label);

    /* Signals */
    g_signal_connect(data->search_entry, "changed", G_CALLBACK(on_any_search_input_changed), data);
    g_signal_connect(data->replace_entry, "changed", G_CALLBACK(on_replace_text_changed), data);
    g_signal_connect(data->scope_dropdown, "notify::selected", G_CALLBACK(on_scope_changed), data);
    g_signal_connect(data->match_case_btn, "toggled", G_CALLBACK(on_option_toggled), data);
    g_signal_connect(data->whole_word_btn, "toggled", G_CALLBACK(on_option_toggled), data);
    g_signal_connect(data->regex_btn, "toggled", G_CALLBACK(on_option_toggled), data);
    g_signal_connect(data->include_entry, "changed", G_CALLBACK(on_any_search_input_changed), data);
    g_signal_connect(data->exclude_entry, "changed", G_CALLBACK(on_any_search_input_changed), data);
    g_signal_connect(data->replace_toggle, "toggled", G_CALLBACK(on_replace_toggle_toggled), data);
    g_signal_connect(data->previous_btn, "clicked", G_CALLBACK(on_prev_btn_clicked), data);
    g_signal_connect(data->next_btn, "clicked", G_CALLBACK(on_next_btn_clicked), data);
    g_signal_connect(data->replace_btn, "clicked", G_CALLBACK(on_replace_btn_clicked), data);
    g_signal_connect(data->replace_all_btn, "clicked", G_CALLBACK(on_replace_all_btn_clicked), data);
    g_signal_connect(data->close_btn, "clicked", G_CALLBACK(on_close_btn_clicked), data);
    g_signal_connect(data->results_list, "row-selected", G_CALLBACK(on_results_row_selected), data);
    g_signal_connect(data->results_list, "row-activated", G_CALLBACK(on_results_row_activated), data);

    data->key_controller = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(data->key_controller, GTK_PHASE_CAPTURE);
    g_signal_connect(data->key_controller, "key-pressed", G_CALLBACK(on_panel_key_pressed), data);
    gtk_widget_add_controller(data->root, data->key_controller);

    if (data->scope_model) {
        g_object_weak_ref(G_OBJECT(data->root), (GWeakNotify)g_object_unref, data->scope_model);
    }

    gtk_widget_set_visible(data->filter_row, FALSE);
    setReplaceMode(panel, FALSE);
    showEmptyState(panel, "Search this project", "Enter text above to find matches.");
}

GtkWidget *FindPanel_new(const char *projectPath, GtkWidget *parent) {
    (void)parent;

    FindPanelData *data = g_new0(FindPanelData, 1);
    if (!data) {
        return NULL;
    }

    data->project_path = clean_path_str(projectPath);
    data->row_match_index = g_hash_table_new(g_direct_hash, g_direct_equal);
    data->replace_mode = FALSE;
    data->search_timer_id = 0;
    data->destroyed = FALSE;
    memset(&data->report, 0, sizeof(data->report));

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(box, "search-panel");
    gtk_widget_set_size_request(box, 340, -1);
    gtk_widget_set_vexpand(box, TRUE);

    data->root = box;
    g_object_set_data(G_OBJECT(box), "find-panel-data", data);
    g_signal_connect(box, "destroy", G_CALLBACK(on_panel_destroy), data);

    buildUi(box);
    return box;
}

void FindPanel_setCallbacks(
    GtkWidget *panel,
    FindPanelSearchCb on_search_requested,
    void *search_requested_user_data,
    FindPanelInvalidateCb on_search_invalidated,
    void *search_invalidated_user_data,
    FindPanelResultActivatedCb on_result_activated,
    void *result_activated_user_data,
    FindPanelReplaceCb on_replace_requested,
    void *replace_requested_user_data,
    FindPanelReplaceAllCb on_replace_all_requested,
    void *replace_all_requested_user_data,
    FindPanelStatusCb on_status_message,
    void *status_message_user_data,
    FindPanelCloseCb on_close_requested,
    void *close_requested_user_data
) {
    FindPanelData *data = get_fp_data(panel);
    if (!data) {
        return;
    }

    data->on_search_requested = on_search_requested;
    data->search_requested_user_data = search_requested_user_data;

    data->on_search_invalidated = on_search_invalidated;
    data->search_invalidated_user_data = search_invalidated_user_data;

    data->on_result_activated = on_result_activated;
    data->result_activated_user_data = result_activated_user_data;

    data->on_replace_requested = on_replace_requested;
    data->replace_requested_user_data = replace_requested_user_data;

    data->on_replace_all_requested = on_replace_all_requested;
    data->replace_all_requested_user_data = replace_all_requested_user_data;

    data->on_status_message = on_status_message;
    data->status_message_user_data = status_message_user_data;

    data->on_close_requested = on_close_requested;
    data->close_requested_user_data = close_requested_user_data;
}

void open(GtkWidget *panel, SearchScope scope, gboolean replace_mode, const char *initialQuery) {
    FindPanelData *data = get_fp_data(panel);
    if (!data || data->destroyed) {
        return;
    }

    set_selected_scope(data, scope);
    if (data->filter_row) {
        gtk_widget_set_visible(data->filter_row, scope == SEARCH_SCOPE_PROJECT);
    }

    if (data->replace_toggle) {
        g_signal_handlers_block_by_func(data->replace_toggle, G_CALLBACK(on_replace_toggle_toggled), data);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(data->replace_toggle), replace_mode);
        g_signal_handlers_unblock_by_func(data->replace_toggle, G_CALLBACK(on_replace_toggle_toggled), data);
    }
    setReplaceMode(panel, replace_mode);

    if (initialQuery && initialQuery[0] != '\0' && data->search_entry) {
        gtk_editable_set_text(GTK_EDITABLE(data->search_entry), initialQuery);
    }

    if (data->search_entry) {
        gtk_widget_grab_focus(data->search_entry);
        if (!initialQuery || initialQuery[0] == '\0') {
            gtk_editable_select_region(GTK_EDITABLE(data->search_entry), 0, -1);
        }
    }

    scheduleSearch(panel);
}

void nextResult(GtkWidget *panel) {
    selectAdjacentResult(panel, TRUE);
}

void previousResult(GtkWidget *panel) {
    selectAdjacentResult(panel, FALSE);
}

void refresh(GtkWidget *panel) {
    scheduleSearch(panel);
}

gboolean eventFilter(GtkWidget *panel, GObject *obj, GdkEvent *event) {
    (void)obj;
    FindPanelData *data = get_fp_data(panel);
    if (!data || data->destroyed || !event) {
        return FALSE;
    }
    if (gdk_event_get_event_type(event) == GDK_KEY_PRESS) {
        if (gdk_key_event_get_keyval(event) == GDK_KEY_Escape) {
            if (data->on_close_requested) {
                data->on_close_requested(data->close_requested_user_data);
            }
            return TRUE;
        }
    }
    return FALSE;
}

void scheduleSearch(GtkWidget *panel) {
    FindPanelData *data = get_fp_data(panel);
    if (!data || data->destroyed) {
        return;
    }
    if (data->on_search_invalidated) {
        data->on_search_invalidated(data->search_invalidated_user_data);
    }
    cancel_search_timer(data);
    data->search_timer_id = g_timeout_add(220, on_search_timer_fired, data);
}

SearchOptions currentOptions(const GtkWidget *panel) {
    SearchOptions opts;
    memset(&opts, 0, sizeof(opts));

    FindPanelData *data = get_fp_data((GtkWidget *)panel);
    if (!data) {
        opts.query = g_strdup("");
        opts.replacement = g_strdup("");
        opts.includePattern = g_strdup("");
        opts.excludePattern = g_strdup("");
        return opts;
    }

    const char *q = data->search_entry ? gtk_editable_get_text(GTK_EDITABLE(data->search_entry)) : "";
    const char *r = data->replace_entry ? gtk_editable_get_text(GTK_EDITABLE(data->replace_entry)) : "";
    const char *inc = data->include_entry ? gtk_editable_get_text(GTK_EDITABLE(data->include_entry)) : "";
    const char *exc = data->exclude_entry ? gtk_editable_get_text(GTK_EDITABLE(data->exclude_entry)) : "";

    opts.query = g_strdup(q ? q : "");
    opts.replacement = g_strdup(r ? r : "");
    opts.scope = get_selected_scope(data);
    opts.caseSensitive = data->match_case_btn
        ? gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(data->match_case_btn))
        : FALSE;
    opts.wholeWord = data->whole_word_btn
        ? gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(data->whole_word_btn))
        : FALSE;
    opts.regularExpression = data->regex_btn
        ? gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(data->regex_btn))
        : FALSE;
    opts.includePattern = g_strdup(inc ? inc : "");
    opts.excludePattern = g_strdup(exc ? exc : "");
    return opts;
}

void setReplaceMode(GtkWidget *panel, gboolean enabled) {
    FindPanelData *data = get_fp_data(panel);
    if (!data || data->destroyed) {
        return;
    }

    data->replace_mode = enabled;
    if (data->replace_row) {
        gtk_widget_set_visible(data->replace_row, enabled);
    }
    if (data->replace_toggle) {
        gtk_button_set_label(GTK_BUTTON(data->replace_toggle), enabled ? "⌄" : "›");
    }

    int sel_idx = selectedMatchIndex(panel);
    gboolean has_matches = (data->report.match_count > 0);
    gboolean can_replace_all = (enabled && has_matches && !data->report.truncated);

    if (data->replace_btn) {
        gtk_widget_set_sensitive(data->replace_btn, enabled && sel_idx >= 0);
    }
    if (data->replace_all_btn) {
        gtk_widget_set_sensitive(data->replace_all_btn, can_replace_all);
    }
}

void setSearching(GtkWidget *panel, gboolean searching) {
    FindPanelData *data = get_fp_data(panel);
    if (!data || data->destroyed) {
        return;
    }

    if (data->status_label) {
        set_widget_css_state(data->status_label, searching ? "state-busy" : "state-normal");
        if (searching) {
            gtk_label_set_text(GTK_LABEL(data->status_label), "Searching…");
        }
    }

    gboolean has_matches = (data->report.match_count > 0);
    int sel_idx = selectedMatchIndex(panel);

    if (data->previous_btn) {
        gtk_widget_set_sensitive(data->previous_btn, !searching && has_matches);
    }
    if (data->next_btn) {
        gtk_widget_set_sensitive(data->next_btn, !searching && has_matches);
    }
    if (data->replace_btn) {
        gtk_widget_set_sensitive(data->replace_btn, !searching && data->replace_mode && sel_idx >= 0);
    }
    if (data->replace_all_btn) {
        gtk_widget_set_sensitive(
            data->replace_all_btn,
            !searching && data->replace_mode && has_matches && !data->report.truncated
        );
    }
}

void showReport(GtkWidget *panel, const SearchReport *report) {
    FindPanelData *data = get_fp_data(panel);
    if (!data || data->destroyed || !report) {
        return;
    }

    copy_report_data(&data->report, report);
    clear_listbox_children(GTK_LIST_BOX(data->results_list));
    if (data->row_match_index) {
        g_hash_table_remove_all(data->row_match_index);
    }

    if (data->report.error && data->report.error[0] != '\0') {
        set_widget_css_state(data->search_entry, "state-error");
        showEmptyState(panel, "Unable to search", data->report.error);
        if (data->status_label) {
            set_widget_css_state(data->status_label, "state-error");
            gtk_label_set_text(GTK_LABEL(data->status_label), data->report.error);
        }
        return;
    }

    set_widget_css_state(data->search_entry, NULL);

    if (data->report.match_count == 0) {
        const char *detail = (data->report.filesSearched == 0)
            ? "Open a text file or choose another scope."
            : "Try another query or adjust the file filters.";
        showEmptyState(panel, "No matches found", detail);
    } else {
        GHashTable *file_counts = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
        GHashTable *file_count_labels = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);

        GtkListBoxRow *first_match_row = NULL;

        for (size_t i = 0; i < data->report.match_count; i++) {
            const SearchMatch *m = &data->report.matches[i];
            const char *fpath = m->filePath ? m->filePath : "";

            guint prev_cnt = GPOINTER_TO_UINT(g_hash_table_lookup(file_counts, fpath));
            if (prev_cnt == 0) {
                GtkWidget *hdr_row = gtk_list_box_row_new();
                gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(hdr_row), FALSE);
                gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(hdr_row), FALSE);

                GtkWidget *hdr_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
                gtk_widget_set_margin_start(hdr_box, 6);
                gtk_widget_set_margin_end(hdr_box, 6);
                gtk_widget_set_margin_top(hdr_box, 6);
                gtk_widget_set_margin_bottom(hdr_box, 4);

                char *disp = displayPath(panel, fpath);
                GtkWidget *path_lbl = gtk_label_new(disp ? disp : fpath);
                gtk_widget_set_halign(path_lbl, GTK_ALIGN_START);
                gtk_widget_set_hexpand(path_lbl, TRUE);
                gtk_label_set_ellipsize(GTK_LABEL(path_lbl), PANGO_ELLIPSIZE_MIDDLE);
                gtk_widget_set_tooltip_text(path_lbl, fpath);
                PangoAttrList *attrs = pango_attr_list_new();
                pango_attr_list_insert(attrs, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
                gtk_label_set_attributes(GTK_LABEL(path_lbl), attrs);
                pango_attr_list_unref(attrs);
                g_free(disp);

                GtkWidget *cnt_lbl = gtk_label_new("");
                gtk_widget_set_halign(cnt_lbl, GTK_ALIGN_END);

                gtk_box_append(GTK_BOX(hdr_box), path_lbl);
                gtk_box_append(GTK_BOX(hdr_box), cnt_lbl);
                gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(hdr_row), hdr_box);
                gtk_list_box_append(GTK_LIST_BOX(data->results_list), hdr_row);

                g_hash_table_insert(file_count_labels, g_strdup(fpath), cnt_lbl);
            }

            guint new_cnt = prev_cnt + 1;
            g_hash_table_insert(file_counts, g_strdup(fpath), GUINT_TO_POINTER(new_cnt));

            GtkWidget *item_row = gtk_list_box_row_new();
            gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(item_row), TRUE);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(item_row), TRUE);

            GtkWidget *item_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
            gtk_widget_set_margin_start(item_box, 18);
            gtk_widget_set_margin_end(item_box, 6);
            gtk_widget_set_margin_top(item_box, 3);
            gtk_widget_set_margin_bottom(item_box, 3);

            const char *preview_txt = (m->preview && m->preview[0] != '\0') ? m->preview : "Empty line";
            GtkWidget *prev_lbl = gtk_label_new(preview_txt);
            gtk_widget_set_halign(prev_lbl, GTK_ALIGN_START);
            gtk_widget_set_hexpand(prev_lbl, TRUE);
            gtk_label_set_ellipsize(GTK_LABEL(prev_lbl), PANGO_ELLIPSIZE_END);
            gtk_widget_set_tooltip_text(prev_lbl, m->preview ? m->preview : "");

            char loc_buf[96];
            snprintf(loc_buf, sizeof(loc_buf), "Line %d, column %d", m->line, m->column + 1);
            GtkWidget *loc_lbl = gtk_label_new(loc_buf);
            gtk_widget_set_halign(loc_lbl, GTK_ALIGN_END);

            gtk_box_append(GTK_BOX(item_box), prev_lbl);
            gtk_box_append(GTK_BOX(item_box), loc_lbl);
            gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(item_row), item_box);
            gtk_list_box_append(GTK_LIST_BOX(data->results_list), item_row);

            if (data->row_match_index) {
                g_hash_table_insert(data->row_match_index, item_row, GINT_TO_POINTER((int)i + 1));
            }
            if (!first_match_row) {
                first_match_row = GTK_LIST_BOX_ROW(item_row);
            }
        }

        GHashTableIter iter;
        gpointer key_ptr = NULL;
        gpointer val_ptr = NULL;
        g_hash_table_iter_init(&iter, file_count_labels);
        while (g_hash_table_iter_next(&iter, &key_ptr, &val_ptr)) {
            const char *fpath = (const char *)key_ptr;
            GtkLabel *cnt_lbl = GTK_LABEL(val_ptr);
            guint cnt = GPOINTER_TO_UINT(g_hash_table_lookup(file_counts, fpath));
            char cbuf[64];
            snprintf(cbuf, sizeof(cbuf), "%u match(es)", cnt);
            gtk_label_set_text(cnt_lbl, cbuf);
        }

        g_hash_table_destroy(file_count_labels);
        g_hash_table_destroy(file_counts);

        if (data->results_stack) {
            gtk_stack_set_visible_child_name(GTK_STACK(data->results_stack), "results");
        }
        if (first_match_row) {
            gtk_list_box_select_row(GTK_LIST_BOX(data->results_list), first_match_row);
        }
    }

    char status_buf[512];
    int pos = snprintf(
        status_buf,
        sizeof(status_buf),
        "%zu match(es) in %zu file(s)",
        data->report.match_count,
        data->report.filesSearched
    );
    if (data->report.filesSkipped > 0 && pos > 0 && (size_t)pos < sizeof(status_buf)) {
        pos += snprintf(
            status_buf + pos,
            sizeof(status_buf) - (size_t)pos,
            " · %zu binary, unreadable, or large file(s) skipped",
            data->report.filesSkipped
        );
    }
    if (data->report.truncated && pos > 0 && (size_t)pos < sizeof(status_buf)) {
        snprintf(
            status_buf + pos,
            sizeof(status_buf) - (size_t)pos,
            " · Result limit reached"
        );
    }

    if (data->status_label) {
        set_widget_css_state(data->status_label, data->report.truncated ? "state-warning" : "state-normal");
        gtk_label_set_text(GTK_LABEL(data->status_label), status_buf);
    }

    gboolean has_matches = (data->report.match_count > 0);
    int sel_idx = selectedMatchIndex(panel);

    if (data->previous_btn) {
        gtk_widget_set_sensitive(data->previous_btn, has_matches);
    }
    if (data->next_btn) {
        gtk_widget_set_sensitive(data->next_btn, has_matches);
    }
    if (data->replace_btn) {
        gtk_widget_set_sensitive(data->replace_btn, data->replace_mode && sel_idx >= 0);
    }
    if (data->replace_all_btn) {
        gtk_widget_set_sensitive(data->replace_all_btn, data->replace_mode && has_matches && !data->report.truncated);
        gtk_widget_set_tooltip_text(
            data->replace_all_btn,
            data->report.truncated ? "Refine the search before replacing all matches." : ""
        );
    }

    if (data->on_status_message) {
        data->on_status_message(status_buf, data->status_message_user_data);
    }
}

void setReport(GtkWidget *panel, const SearchReport *report) {
    setSearching(panel, FALSE);
    showReport(panel, report);
}

void showEmptyState(GtkWidget *panel, const char *title, const char *detail) {
    FindPanelData *data = get_fp_data(panel);
    if (!data || data->destroyed) {
        return;
    }

    if (data->empty_title_label) {
        gtk_label_set_text(GTK_LABEL(data->empty_title_label), title ? title : "");
    }
    if (data->empty_detail_label) {
        gboolean has_detail = (detail && detail[0] != '\0');
        gtk_label_set_text(GTK_LABEL(data->empty_detail_label), has_detail ? detail : "");
        gtk_widget_set_visible(data->empty_detail_label, has_detail);
    }
    if (data->results_stack) {
        gtk_stack_set_visible_child_name(GTK_STACK(data->results_stack), "empty");
    }
    if (data->previous_btn) {
        gtk_widget_set_sensitive(data->previous_btn, FALSE);
    }
    if (data->next_btn) {
        gtk_widget_set_sensitive(data->next_btn, FALSE);
    }
    if (data->replace_btn) {
        gtk_widget_set_sensitive(data->replace_btn, FALSE);
    }
    if (data->replace_all_btn) {
        gtk_widget_set_sensitive(data->replace_all_btn, FALSE);
    }
}

int selectedMatchIndex(const GtkWidget *panel) {
    FindPanelData *data = get_fp_data((GtkWidget *)panel);
    if (!data || !data->results_list || !data->row_match_index) {
        return -1;
    }
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(data->results_list));
    if (!row) {
        return -1;
    }
    gpointer val = g_hash_table_lookup(data->row_match_index, row);
    if (!val) {
        return -1;
    }
    int idx = GPOINTER_TO_INT(val) - 1;
    if (idx < 0 || (size_t)idx >= data->report.match_count) {
        return -1;
    }
    return idx;
}

void activateCurrentResult(GtkWidget *panel) {
    FindPanelData *data = get_fp_data(panel);
    if (!data || data->destroyed) {
        return;
    }
    int idx = selectedMatchIndex(panel);
    if (idx < 0) {
        return;
    }
    if (data->on_result_activated) {
        data->on_result_activated(&data->report.matches[idx], data->result_activated_user_data);
    }
}

void selectAdjacentResult(GtkWidget *panel, gboolean forward) {
    FindPanelData *data = get_fp_data(panel);
    if (!data || data->destroyed || data->report.match_count == 0 || !data->results_list || !data->row_match_index) {
        return;
    }

    int total = (int)data->report.match_count;
    int idx = selectedMatchIndex(panel);
    if (idx < 0) {
        idx = forward ? 0 : (total - 1);
    } else {
        idx = (idx + (forward ? 1 : -1) + total) % total;
    }

    GHashTableIter iter;
    gpointer k = NULL;
    gpointer v = NULL;
    g_hash_table_iter_init(&iter, data->row_match_index);
    while (g_hash_table_iter_next(&iter, &k, &v)) {
        int item_idx = GPOINTER_TO_INT(v) - 1;
        if (item_idx == idx) {
            GtkListBoxRow *target_row = GTK_LIST_BOX_ROW(k);
            gtk_list_box_select_row(GTK_LIST_BOX(data->results_list), target_row);
            gtk_widget_grab_focus(GTK_WIDGET(target_row));
            activateCurrentResult(panel);
            break;
        }
    }
}

void replaceCurrentResult(GtkWidget *panel) {
    FindPanelData *data = get_fp_data(panel);
    if (!data || data->destroyed) {
        return;
    }
    int idx = selectedMatchIndex(panel);
    if (idx < 0) {
        return;
    }
    if (data->on_replace_requested) {
        SearchOptions opts = currentOptions(panel);
        data->on_replace_requested(&data->report.matches[idx], &opts, data->replace_requested_user_data);
        g_free(opts.query);
        g_free(opts.replacement);
        g_free(opts.includePattern);
        g_free(opts.excludePattern);
    }
}

void replaceAllResults(GtkWidget *panel) {
    FindPanelData *data = get_fp_data(panel);
    if (!data || data->destroyed || data->report.match_count == 0 || !data->report.matches) {
        return;
    }

    GHashTable *unique_files = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (size_t i = 0; i < data->report.match_count; i++) {
        const char *fp = data->report.matches[i].filePath;
        if (fp) {
            g_hash_table_insert(unique_files, g_strdup(fp), GINT_TO_POINTER(1));
        }
    }
    size_t file_count = (size_t)g_hash_table_size(unique_files);
    g_hash_table_destroy(unique_files);

    if (!prompt_replace_all_confirm(panel, data->report.match_count, file_count)) {
        return;
    }

    if (data->on_replace_all_requested) {
        SearchOptions opts = currentOptions(panel);
        data->on_replace_all_requested(&data->report, &opts, data->replace_all_requested_user_data);
        g_free(opts.query);
        g_free(opts.replacement);
        g_free(opts.includePattern);
        g_free(opts.excludePattern);
    }
}

char *displayPath(const GtkWidget *panel, const char *filePath) {
    FindPanelData *data = get_fp_data((GtkWidget *)panel);
    if (!filePath || filePath[0] == '\0') {
        return g_strdup("");
    }

    char *base_clean = clean_path_str((data && data->project_path && data->project_path[0] != '\0')
        ? data->project_path
        : ".");
    char *target_clean = clean_path_str(filePath);

    size_t base_len = strlen(base_clean);
    gboolean has_prefix = FALSE;
    const char *rel_start = NULL;

    if (base_len > 0 && strncmp(target_clean, base_clean, base_len) == 0) {
        if (target_clean[base_len] == '/') {
            has_prefix = TRUE;
            rel_start = target_clean + base_len + 1;
        } else if (target_clean[base_len] == '\0') {
            has_prefix = TRUE;
            rel_start = "";
        }
    }

    char *result = NULL;
    if (has_prefix && rel_start && rel_start[0] != '\0') {
        result = g_strdup(rel_start);
    } else {
        result = g_path_get_basename(filePath);
    }

    g_free(target_clean);
    g_free(base_clean);
    return result ? result : g_strdup("");
}
