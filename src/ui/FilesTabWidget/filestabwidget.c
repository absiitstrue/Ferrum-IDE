#include "filestabwidget.h"

#include <gio/gio.h>
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Modules/Tabs/CodeEditor/codeeditortab.h"
#include "buildTab/buildtab.h"
#include "core/file/FileDataBuffer.h"

typedef struct {
    GtkWidget *page_widget;
    GtkWidget *tab_label_widget;
    GtkLabel *title_label;
    GtkImage *pin_icon;
    char *title_text;
    char *file_path;
    gboolean is_file_tab;
    gboolean is_pinned;
    gboolean is_unsaved;
    gboolean git_blame_enabled;
    char *last_status_bar_info;
    FileDataBuffer *shared_buffer;
    GtkWidget *tools_tab_widget;
    GtkWidget *code_editor_tab;
} TabEntry;

typedef struct {
    GtkWidget *root;
    GtkNotebook *notebook;
    GtkEventController *key_controller;
    GtkEventController *wheel_controller;
    GtkEventController *motion_controller;

    GPtrArray *tabs;
    gboolean adjusting_tab_move;
    gboolean destroyed;

    FilesTabWidgetStatusBarCb on_status_bar_info_changed;
    void *status_bar_user_data;

    FilesTabWidgetSearchDocsCb on_search_documents_changed;
    void *search_docs_user_data;

    FilesTabWidgetGitBlameCb on_git_blame_enabled_changed;
    void *git_blame_user_data;

    FilesTabWidgetWordWrapCb on_set_word_wrap;
    void *word_wrap_user_data;

    FilesTabWidgetTabReplaceCb on_set_tab_replace;
    void *tab_replace_user_data;

    FilesTabWidgetTabWidthCb on_set_tab_width;
    void *tab_width_user_data;

    FilesTabWidgetSetGitBlameCb on_set_git_blame;
    void *set_git_blame_user_data;

    FilesTabWidgetOpenModuleCb on_open_tab_module;
    void *open_module_user_data;
} FilesTabWidgetData;

typedef struct {
    FilesTabWidgetData *data;
    TabEntry *entry;
} TabContextMenuData;

typedef struct {
    GMainLoop *loop;
    int choice; /* 1 = Yes, 2 = No, 0 = Cancel */
} SavePromptResult;

static FilesTabWidgetData *get_ftw_data(GtkWidget *widget) {
    if (!widget) {
        return NULL;
    }
    return (FilesTabWidgetData *)g_object_get_data(G_OBJECT(widget), "files-tab-widget-data");
}

static char *comparablePath(const char *path) {
    if (!path || path[0] == '\0') {
        return g_strdup("");
    }

    char *abs_path = NULL;
    if (g_path_is_absolute(path)) {
        abs_path = g_strdup(path);
    } else {
        char *cwd = g_get_current_dir();
        abs_path = g_build_filename(cwd ? cwd : ".", path, NULL);
        g_free(cwd);
    }

    char *canonical = g_canonicalize_filename(abs_path, NULL);
    g_free(abs_path);
    if (!canonical) {
        return g_strdup("");
    }

    for (char *p = canonical; *p != '\0'; p++) {
        if (*p == '\\') {
            *p = '/';
        }
    }
    return canonical;
}

static gboolean samePath(const char *left, const char *right) {
    char *a = comparablePath(left);
    char *b = comparablePath(right);
#ifdef _WIN32
    gboolean eq = (g_ascii_strcasecmp(a, b) == 0);
#else
    gboolean eq = (strcmp(a, b) == 0);
#endif
    g_free(a);
    g_free(b);
    return eq;
}

static int find_tab_index_by_entry(FilesTabWidgetData *data, const TabEntry *entry) {
    if (!data || !data->notebook || !entry || !entry->page_widget) {
        return -1;
    }
    int n_pages = gtk_notebook_get_n_pages(data->notebook);
    for (int i = 0; i < n_pages; i++) {
        if (gtk_notebook_get_nth_page(data->notebook, i) == entry->page_widget) {
            return i;
        }
    }
    return -1;
}

static TabEntry *find_entry_by_page(FilesTabWidgetData *data, GtkWidget *page) {
    if (!data || !data->tabs || !page) {
        return NULL;
    }
    for (guint i = 0; i < data->tabs->len; i++) {
        TabEntry *entry = g_ptr_array_index(data->tabs, i);
        if (entry && entry->page_widget == page) {
            return entry;
        }
    }
    return NULL;
}

static TabEntry *get_current_entry(FilesTabWidgetData *data) {
    if (!data || !data->notebook) {
        return NULL;
    }
    int idx = gtk_notebook_get_current_page(data->notebook);
    if (idx < 0) {
        return NULL;
    }
    return find_entry_by_page(data, gtk_notebook_get_nth_page(data->notebook, idx));
}

static void free_tab_entry(gpointer ptr) {
    TabEntry *entry = (TabEntry *)ptr;
    if (!entry) {
        return;
    }
    g_free(entry->title_text);
    g_free(entry->file_path);
    g_free(entry->last_status_bar_info);
    g_free(entry);
}

static void emit_status_bar_info(FilesTabWidgetData *data, const char *info) {
    if (data && !data->destroyed && data->on_status_bar_info_changed) {
        data->on_status_bar_info_changed(info ? info : "", data->status_bar_user_data);
    }
}

static void emit_search_docs_changed(FilesTabWidgetData *data) {
    if (data && !data->destroyed && data->on_search_documents_changed) {
        data->on_search_documents_changed(data->search_docs_user_data);
    }
}

static void emit_git_blame_changed(FilesTabWidgetData *data, gboolean enabled) {
    if (data && !data->destroyed && data->on_git_blame_enabled_changed) {
        data->on_git_blame_enabled_changed(enabled, data->git_blame_user_data);
    }
}

static void refresh_tab_label(TabEntry *entry) {
    if (!entry) {
        return;
    }

    char *display = NULL;
    if (entry->file_path && entry->file_path[0] != '\0') {
        char *base = g_path_get_basename(entry->file_path);
        display = g_strdup_printf("%s%s", base ? base : "", entry->is_unsaved ? "*" : "");
        g_free(base);
    } else if (entry->title_text) {
        display = g_strdup_printf("%s%s", entry->title_text, entry->is_unsaved ? "*" : "");
    } else {
        display = g_strdup(entry->is_unsaved ? "*" : "");
    }

    if (entry->title_label) {
        gtk_label_set_text(entry->title_label, display ? display : "");
    }
    g_free(display);

    if (entry->pin_icon) {
        if (entry->is_pinned) {
            gtk_image_set_from_icon_name(entry->pin_icon, "emblem-pinned");
            gtk_widget_set_visible(GTK_WIDGET(entry->pin_icon), TRUE);
        } else {
            gtk_widget_set_visible(GTK_WIDGET(entry->pin_icon), FALSE);
        }
    }
}

static GtkWidget *build_tab_header_widget(TabEntry *entry, const char *initial_title) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

    GtkWidget *icon = gtk_image_new_from_icon_name("emblem-pinned");
    gtk_widget_set_visible(icon, entry && entry->is_pinned);
    gtk_box_append(GTK_BOX(box), icon);

    GtkWidget *label = gtk_label_new(initial_title ? initial_title : "");
    gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 28);
    gtk_box_append(GTK_BOX(box), label);

    if (entry) {
        entry->tab_label_widget = box;
        entry->title_label = GTK_LABEL(label);
        entry->pin_icon = GTK_IMAGE(icon);
    }
    return box;
}

static int count_pinned_tabs(FilesTabWidgetData *data) {
    if (!data || !data->notebook) {
        return 0;
    }
    int pinned = 0;
    int n_pages = gtk_notebook_get_n_pages(data->notebook);
    for (int i = 0; i < n_pages; i++) {
        TabEntry *entry = find_entry_by_page(data, gtk_notebook_get_nth_page(data->notebook, i));
        if (entry && entry->is_pinned) {
            pinned++;
        }
    }
    return pinned;
}

static void on_save_choice_clicked(GtkButton *btn, gpointer user_data) {
    SavePromptResult *res = (SavePromptResult *)user_data;
    if (!res || !btn) {
        return;
    }
    int *choice_ptr = g_object_get_data(G_OBJECT(btn), "save-choice");
    if (choice_ptr) {
        res->choice = *choice_ptr;
    }
    if (res->loop && g_main_loop_is_running(res->loop)) {
        g_main_loop_quit(res->loop);
    }
}

static gboolean on_save_dialog_close(GtkWindow *win, gpointer user_data) {
    (void)win;
    SavePromptResult *res = (SavePromptResult *)user_data;
    if (res) {
        res->choice = 0;
        if (res->loop && g_main_loop_is_running(res->loop)) {
            g_main_loop_quit(res->loop);
        }
    }
    return FALSE;
}

static int prompt_save_unsaved_file(GtkWindow *parent) {
    SavePromptResult res = {
        .loop = g_main_loop_new(NULL, FALSE),
        .choice = 0
    };

    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), "Save File");
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(dialog), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 340, -1);
    if (parent) {
        gtk_window_set_transient_for(GTK_WINDOW(dialog), parent);
    }

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_start(vbox, 16);
    gtk_widget_set_margin_end(vbox, 16);
    gtk_widget_set_margin_top(vbox, 16);
    gtk_widget_set_margin_bottom(vbox, 16);
    gtk_window_set_child(GTK_WINDOW(dialog), vbox);

    GtkWidget *label = gtk_label_new("Do you want to save this file?");
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(vbox), label);

    GtkWidget *btn_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(btn_row, GTK_ALIGN_END);

    static int val_yes = 1;
    static int val_no = 2;
    static int val_cancel = 0;

    GtkWidget *yes_btn = gtk_button_new_with_label("Yes");
    GtkWidget *no_btn = gtk_button_new_with_label("No");
    GtkWidget *cancel_btn = gtk_button_new_with_label("Cancel");

    g_object_set_data(G_OBJECT(yes_btn), "save-choice", &val_yes);
    g_object_set_data(G_OBJECT(no_btn), "save-choice", &val_no);
    g_object_set_data(G_OBJECT(cancel_btn), "save-choice", &val_cancel);

    g_signal_connect(yes_btn, "clicked", G_CALLBACK(on_save_choice_clicked), &res);
    g_signal_connect(no_btn, "clicked", G_CALLBACK(on_save_choice_clicked), &res);
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_save_choice_clicked), &res);
    g_signal_connect(dialog, "close-request", G_CALLBACK(on_save_dialog_close), &res);

    gtk_box_append(GTK_BOX(btn_row), yes_btn);
    gtk_box_append(GTK_BOX(btn_row), no_btn);
    gtk_box_append(GTK_BOX(btn_row), cancel_btn);
    gtk_box_append(GTK_BOX(vbox), btn_row);

    gtk_window_present(GTK_WINDOW(dialog));
    g_main_loop_run(res.loop);

    g_main_loop_unref(res.loop);
    gtk_window_destroy(GTK_WINDOW(dialog));
    return res.choice;
}

static void on_pin_menu_activate(GSimpleAction *action, GVariant *parameter, gpointer user_data) {
    (void)action;
    (void)parameter;
    TabContextMenuData *ctx = (TabContextMenuData *)user_data;
    if (!ctx || !ctx->data || !ctx->entry) {
        return;
    }

    FilesTabWidgetData *data = ctx->data;
    TabEntry *entry = ctx->entry;
    entry->is_pinned = !entry->is_pinned;

    int idx = find_tab_index_by_entry(data, entry);
    if (idx >= 0) {
        if (entry->is_pinned && idx != 0) {
            data->adjusting_tab_move = TRUE;
            gtk_notebook_reorder_child(data->notebook, entry->page_widget, 0);
            data->adjusting_tab_move = FALSE;
            idx = 0;
        }
        refresh_tab_label(entry);
    }
}

static void free_tab_context_menu_data(gpointer ptr) {
    g_free(ptr);
}

static void show_tab_context_menu(FilesTabWidgetData *data, TabEntry *entry, double x, double y) {
    if (!data || !data->notebook || !entry) {
        return;
    }

    GMenu *menu = g_menu_new();
    g_menu_append(menu, entry->is_pinned ? "Unpin" : "Pin", "tabmenu.toggle-pin");

    GtkWidget *popover = gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
    g_object_unref(menu);

    GSimpleActionGroup *group = g_simple_action_group_new();
    GSimpleAction *toggle_action = g_simple_action_new("toggle-pin", NULL);

    TabContextMenuData *ctx = g_new0(TabContextMenuData, 1);
    ctx->data = data;
    ctx->entry = entry;

    g_signal_connect_data(
        toggle_action,
        "activate",
        G_CALLBACK(on_pin_menu_activate),
        ctx,
        (GClosureNotify)free_tab_context_menu_data,
        0
    );
    g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(toggle_action));
    g_object_unref(toggle_action);

    gtk_widget_insert_action_group(popover, "tabmenu", G_ACTION_GROUP(group));
    g_object_unref(group);

    gtk_widget_set_parent(popover, GTK_WIDGET(data->notebook));
    GdkRectangle rect = {
        .x = (int)x,
        .y = (int)y,
        .width = 1,
        .height = 1
    };
    gtk_popover_set_pointing_to(GTK_POPOVER(popover), &rect);
    gtk_popover_popup(GTK_POPOVER(popover));
}

static void on_tab_right_click_pressed(GtkGestureClick *gesture, int n_press, double x, double y, gpointer user_data) {
    (void)n_press;
    FilesTabWidgetData *data = (FilesTabWidgetData *)user_data;
    if (!data || !data->notebook || !gesture) {
        return;
    }

    int n_pages = gtk_notebook_get_n_pages(data->notebook);
    int hit_index = -1;
    for (int i = 0; i < n_pages; i++) {
        GtkWidget *page = gtk_notebook_get_nth_page(data->notebook, i);
        GtkWidget *tab_lbl = gtk_notebook_get_tab_label(data->notebook, page);
        if (!tab_lbl) {
            continue;
        }
        graphene_point_t pt = { .x = (float)x, .y = (float)y };
        graphene_point_t out_pt;
        if (gtk_widget_compute_point(GTK_WIDGET(data->notebook), tab_lbl, &pt, &out_pt)) {
            int w = gtk_widget_get_width(tab_lbl);
            int h = gtk_widget_get_height(tab_lbl);
            if (out_pt.x >= 0.0f && out_pt.x <= (float)w &&
                out_pt.y >= 0.0f && out_pt.y <= (float)h) {
                hit_index = i;
                break;
            }
        }
    }

    if (hit_index >= 0) {
        GtkWidget *page = gtk_notebook_get_nth_page(data->notebook, hit_index);
        TabEntry *entry = find_entry_by_page(data, page);
        if (entry) {
            show_tab_context_menu(data, entry, x, y);
            gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
        }
    }
}

static gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval, guint keycode, GdkModifierType state, gpointer user_data) {
    (void)controller;
    (void)keycode;
    FilesTabWidgetData *data = (FilesTabWidgetData *)user_data;
    if (!data || !data->notebook) {
        return FALSE;
    }

    guint mods = state & gtk_accelerator_get_default_mod_mask();
    if (mods == GDK_ALT_MASK) {
        if (keyval == GDK_KEY_Left) {
            switchTab(data->root, -1);
            return TRUE;
        }
        if (keyval == GDK_KEY_Right) {
            switchTab(data->root, 1);
            return TRUE;
        }
    } else if (mods == GDK_CONTROL_MASK && (keyval == GDK_KEY_w || keyval == GDK_KEY_W)) {
        closeTab(data->root, gtk_notebook_get_current_page(data->notebook));
        return TRUE;
    }
    return FALSE;
}

static gboolean on_scroll_event(GtkEventControllerScroll *controller, double dx, double dy, gpointer user_data) {
    (void)controller;
    FilesTabWidgetData *data = (FilesTabWidgetData *)user_data;
    if (!data || !data->notebook) {
        return FALSE;
    }

    GdkModifierType state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(controller));
    guint mods = state & gtk_accelerator_get_default_mod_mask();
    int n_pages = gtk_notebook_get_n_pages(data->notebook);
    if (mods == GDK_ALT_MASK && n_pages > 1) {
        double delta = (dy != 0.0) ? -dy : dx;
        if (delta != 0.0) {
            switchTab(data->root, delta > 0.0 ? 1 : -1);
            return TRUE;
        }
    }
    return FALSE;
}

static gboolean on_motion_event(GtkEventControllerMotion *controller, double x, double y, gpointer user_data) {
    (void)controller;
    (void)x;
    (void)y;
    FilesTabWidgetData *data = (FilesTabWidgetData *)user_data;
    if (!data || !data->notebook) {
        return FALSE;
    }
    if (gtk_notebook_get_n_pages(data->notebook) <= 1) {
        return TRUE;
    }
    return FALSE;
}

static void on_notebook_switch_page(GtkNotebook *notebook, GtkWidget *page, guint page_num, gpointer user_data) {
    (void)notebook;
    (void)page;
    FilesTabWidgetData *data = (FilesTabWidgetData *)user_data;
    if (data) {
        tabSelect(data->root, (int)page_num);
    }
}

static void on_notebook_page_reordered(GtkNotebook *notebook, GtkWidget *child, guint page_num, gpointer user_data) {
    (void)notebook;
    (void)child;
    FilesTabWidgetData *data = (FilesTabWidgetData *)user_data;
    if (data) {
        onTabMoved(data->root, -1, (int)page_num);
    }
}

static void on_widget_destroy(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    FilesTabWidgetData *data = (FilesTabWidgetData *)user_data;
    if (!data) {
        return;
    }
    data->destroyed = TRUE;
    if (data->tabs) {
        g_ptr_array_free(data->tabs, TRUE);
        data->tabs = NULL;
    }
    g_free(data);
}

GtkWidget *FilesTabWidget_new(GtkWidget *parent) {
    (void)parent;

    FilesTabWidgetData *data = g_new0(FilesTabWidgetData, 1);
    if (!data) {
        return NULL;
    }

    data->tabs = g_ptr_array_new_with_free_func(free_tab_entry);
    data->adjusting_tab_move = FALSE;
    data->destroyed = FALSE;

    GtkWidget *notebook = gtk_notebook_new();
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(notebook), TRUE);
    gtk_widget_set_hexpand(notebook, TRUE);
    gtk_widget_set_vexpand(notebook, TRUE);
    gtk_widget_set_focusable(notebook, TRUE);

    data->root = notebook;
    data->notebook = GTK_NOTEBOOK(notebook);

    g_object_set_data(G_OBJECT(notebook), "files-tab-widget-data", data);

    g_signal_connect(notebook, "switch-page", G_CALLBACK(on_notebook_switch_page), data);
    g_signal_connect(notebook, "page-reordered", G_CALLBACK(on_notebook_page_reordered), data);
    g_signal_connect(notebook, "destroy", G_CALLBACK(on_widget_destroy), data);

    data->key_controller = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(data->key_controller, GTK_PHASE_CAPTURE);
    g_signal_connect(data->key_controller, "key-pressed", G_CALLBACK(on_key_pressed), data);
    gtk_widget_add_controller(notebook, data->key_controller);

    data->wheel_controller = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
    gtk_event_controller_set_propagation_phase(data->wheel_controller, GTK_PHASE_CAPTURE);
    g_signal_connect(data->wheel_controller, "scroll", G_CALLBACK(on_scroll_event), data);
    gtk_widget_add_controller(notebook, data->wheel_controller);

    data->motion_controller = gtk_event_controller_motion_new();
    gtk_event_controller_set_propagation_phase(data->motion_controller, GTK_PHASE_CAPTURE);
    g_signal_connect(data->motion_controller, "motion", G_CALLBACK(on_motion_event), data);
    gtk_widget_add_controller(notebook, data->motion_controller);

    GtkGesture *right_click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(right_click), GDK_BUTTON_SECONDARY);
    g_signal_connect(right_click, "pressed", G_CALLBACK(on_tab_right_click_pressed), data);
    gtk_widget_add_controller(notebook, GTK_EVENT_CONTROLLER(right_click));

    return notebook;
}

void FilesTabWidget_setCallbacks(
    GtkWidget *widget,
    FilesTabWidgetStatusBarCb on_status_bar_info_changed,
    void *status_bar_user_data,
    FilesTabWidgetSearchDocsCb on_search_documents_changed,
    void *search_docs_user_data,
    FilesTabWidgetGitBlameCb on_git_blame_enabled_changed,
    void *git_blame_user_data,
    FilesTabWidgetWordWrapCb on_set_word_wrap,
    void *word_wrap_user_data,
    FilesTabWidgetTabReplaceCb on_set_tab_replace,
    void *tab_replace_user_data,
    FilesTabWidgetTabWidthCb on_set_tab_width,
    void *tab_width_user_data,
    FilesTabWidgetSetGitBlameCb on_set_git_blame,
    void *set_git_blame_user_data,
    FilesTabWidgetOpenModuleCb on_open_tab_module,
    void *open_module_user_data
) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data) {
        return;
    }

    data->on_status_bar_info_changed = on_status_bar_info_changed;
    data->status_bar_user_data = status_bar_user_data;

    data->on_search_documents_changed = on_search_documents_changed;
    data->search_docs_user_data = search_docs_user_data;

    data->on_git_blame_enabled_changed = on_git_blame_enabled_changed;
    data->git_blame_user_data = git_blame_user_data;

    data->on_set_word_wrap = on_set_word_wrap;
    data->word_wrap_user_data = word_wrap_user_data;

    data->on_set_tab_replace = on_set_tab_replace;
    data->tab_replace_user_data = tab_replace_user_data;

    data->on_set_tab_width = on_set_tab_width;
    data->tab_width_user_data = tab_width_user_data;

    data->on_set_git_blame = on_set_git_blame;
    data->set_git_blame_user_data = set_git_blame_user_data;

    data->on_open_tab_module = on_open_tab_module;
    data->open_module_user_data = open_module_user_data;
}

void FilesTabWidget_emitOpenTabModule(GtkWidget *widget, const ModuleDescription *desc) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !desc) {
        return;
    }
    if (data->on_open_tab_module) {
        data->on_open_tab_module(desc, data->open_module_user_data);
    }
}

void tabSelect(GtkWidget *widget, int index) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !data->notebook) {
        return;
    }

    int n_pages = gtk_notebook_get_n_pages(data->notebook);
    if (index < 0 || index >= n_pages) {
        emit_status_bar_info(data, "");
        emit_git_blame_changed(data, FALSE);
        return;
    }

    GtkWidget *page = gtk_notebook_get_nth_page(data->notebook, index);
    TabEntry *entry = find_entry_by_page(data, page);
    if (!entry || !entry->is_file_tab) {
        emit_status_bar_info(data, "");
        emit_git_blame_changed(data, FALSE);
        return;
    }

    emit_status_bar_info(data, entry->last_status_bar_info ? entry->last_status_bar_info : "");
    emit_search_docs_changed(data);
    emit_git_blame_changed(data, entry->git_blame_enabled);
}

void createBuildTab(GtkWidget *widget, const ProjectInfo *projInfo) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !data->notebook || !projInfo) {
        return;
    }

    GtkWidget *build_page = BuildTab_new(projInfo, widget);
    if (!build_page) {
        return;
    }

    char *title = g_strdup_printf("Build '%s'", projInfo->name ? projInfo->name : "");
    TabEntry *entry = g_new0(TabEntry, 1);
    entry->page_widget = build_page;
    entry->title_text = title;
    entry->is_file_tab = FALSE;

    GtkWidget *header = build_tab_header_widget(entry, title);
    g_ptr_array_add(data->tabs, entry);

    int new_idx = gtk_notebook_append_page(data->notebook, build_page, header);
    gtk_notebook_set_tab_reorderable(data->notebook, build_page, TRUE);
    if (new_idx >= 0) {
        gtk_notebook_set_current_page(data->notebook, new_idx);
    }
}

void openFile(GtkWidget *widget, const char *filePath, const char *tabTitle) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !data->notebook || !filePath) {
        return;
    }

    int n_pages = gtk_notebook_get_n_pages(data->notebook);
    for (int i = 0; i < n_pages; i++) {
        GtkWidget *page = gtk_notebook_get_nth_page(data->notebook, i);
        TabEntry *existing = find_entry_by_page(data, page);
        if (existing && existing->is_file_tab && existing->file_path &&
            samePath(existing->file_path, filePath)) {
            gtk_notebook_set_current_page(data->notebook, i);
            return;
        }
    }

    GtkWidget *file_page = FileTab_new(widget, filePath);
    if (!file_page) {
        return;
    }

    const char *effective_title = (tabTitle && tabTitle[0] != '\0') ? tabTitle : filePath;
    TabEntry *entry = g_new0(TabEntry, 1);
    entry->page_widget = file_page;
    entry->title_text = g_strdup(effective_title);
    entry->file_path = g_strdup(filePath);
    entry->is_file_tab = TRUE;
    entry->shared_buffer = FileTab_sharedBuffer(file_page);
    entry->tools_tab_widget = FileTab_toolsTabWidget(file_page);
    entry->code_editor_tab = entry->tools_tab_widget
        ? ToolsTabWidget_codeEditorTab(entry->tools_tab_widget, FALSE)
        : NULL;
    entry->git_blame_enabled = FileTab_gitBlameEnabled(file_page);
    entry->is_pinned = FileTab_isPinned(file_page);
    entry->is_unsaved = FileTab_isFileUnsaved(file_page);

    GtkWidget *header = build_tab_header_widget(entry, effective_title);
    refresh_tab_label(entry);
    g_ptr_array_add(data->tabs, entry);

    int new_idx = gtk_notebook_append_page(data->notebook, file_page, header);
    gtk_notebook_set_tab_reorderable(data->notebook, file_page, TRUE);
    if (new_idx >= 0) {
        gtk_notebook_set_current_page(data->notebook, new_idx);
    }

    emit_git_blame_changed(data, entry->git_blame_enabled);
}

gboolean gitBlameEnabled(const GtkWidget *widget) {
    FilesTabWidgetData *data = get_ftw_data((GtkWidget *)widget);
    if (!data) {
        return FALSE;
    }
    TabEntry *cur = get_current_entry(data);
    return (cur && cur->is_file_tab) ? cur->git_blame_enabled : FALSE;
}

SearchDocument *searchDocuments(const GtkWidget *widget, SearchScope scope, size_t *out_count) {
    if (out_count) {
        *out_count = 0;
    }
    FilesTabWidgetData *data = get_ftw_data((GtkWidget *)widget);
    if (!data || !data->notebook || !out_count) {
        return NULL;
    }

    if (scope == SEARCH_SCOPE_CURRENT_FILE) {
        TabEntry *cur = get_current_entry(data);
        if (!cur || !cur->is_file_tab || !cur->shared_buffer) {
            return NULL;
        }
        SearchDocument *docs = g_new0(SearchDocument, 1);
        if (!docs) {
            return NULL;
        }
        docs[0].filePath = g_strdup(cur->file_path ? cur->file_path : "");
        docs[0].data = FileDataBuffer_data(cur->shared_buffer);
        *out_count = 1;
        return docs;
    }

    int n_pages = gtk_notebook_get_n_pages(data->notebook);
    if (n_pages <= 0) {
        return NULL;
    }

    SearchDocument *docs = g_new0(SearchDocument, (size_t)n_pages);
    if (!docs) {
        return NULL;
    }

    size_t count = 0;
    for (int i = 0; i < n_pages; i++) {
        TabEntry *entry = find_entry_by_page(data, gtk_notebook_get_nth_page(data->notebook, i));
        if (!entry || !entry->is_file_tab || !entry->shared_buffer) {
            continue;
        }
        docs[count].filePath = g_strdup(entry->file_path ? entry->file_path : "");
        docs[count].data = FileDataBuffer_data(entry->shared_buffer);
        count++;
    }

    if (count == 0) {
        g_free(docs);
        return NULL;
    }

    *out_count = count;
    return docs;
}

void FilesTabWidget_freeSearchDocuments(SearchDocument *docs, size_t count) {
    if (!docs) {
        return;
    }
    for (size_t i = 0; i < count; i++) {
        g_free(docs[i].filePath);
    }
    g_free(docs);
}

char *documentContents(const GtkWidget *widget, const char *filePath, size_t *out_size, gboolean *found) {
    if (out_size) {
        *out_size = 0;
    }
    if (found) {
        *found = FALSE;
    }
    FilesTabWidgetData *data = get_ftw_data((GtkWidget *)widget);
    if (!data || !data->notebook || !filePath) {
        return NULL;
    }

    int n_pages = gtk_notebook_get_n_pages(data->notebook);
    for (int i = 0; i < n_pages; i++) {
        TabEntry *entry = find_entry_by_page(data, gtk_notebook_get_nth_page(data->notebook, i));
        if (!entry || !entry->is_file_tab || !entry->file_path || !entry->shared_buffer) {
            continue;
        }
        if (samePath(entry->file_path, filePath)) {
            if (found) {
                *found = TRUE;
            }
            return FileDataBuffer_dataCopy(entry->shared_buffer, out_size);
        }
    }
    return NULL;
}

gboolean replaceOpenDocument(GtkWidget *widget, const char *filePath, const char *contents, size_t size) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !data->notebook || !filePath) {
        return FALSE;
    }

    int n_pages = gtk_notebook_get_n_pages(data->notebook);
    for (int i = 0; i < n_pages; i++) {
        TabEntry *entry = find_entry_by_page(data, gtk_notebook_get_nth_page(data->notebook, i));
        if (!entry || !entry->is_file_tab || !entry->file_path || !entry->shared_buffer) {
            continue;
        }
        if (samePath(entry->file_path, filePath)) {
            FileDataBuffer_replaceData(entry->shared_buffer, contents, size);
            return TRUE;
        }
    }
    return FALSE;
}

gboolean openSearchMatch(GtkWidget *widget, const SearchMatch *match) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !match || !match->filePath) {
        return FALSE;
    }

    char *base = g_path_get_basename(match->filePath);
    openFile(widget, match->filePath, base ? base : match->filePath);
    g_free(base);

    TabEntry *cur = get_current_entry(data);
    if (!cur || !cur->tools_tab_widget) {
        return FALSE;
    }
    return ToolsTabWidget_revealSearchMatch(cur->tools_tab_widget, match->line, match->column, match->length);
}

char *selectedSearchText(const GtkWidget *widget) {
    FilesTabWidgetData *data = get_ftw_data((GtkWidget *)widget);
    if (!data) {
        return NULL;
    }
    TabEntry *cur = get_current_entry(data);
    if (!cur || !cur->tools_tab_widget) {
        return NULL;
    }
    GtkWidget *editor = ToolsTabWidget_codeEditorTab(cur->tools_tab_widget, FALSE);
    if (!editor) {
        return NULL;
    }
    return CodeEditorTab_selectedSearchText(editor);
}

void removeStar(GtkWidget *widget, GtkWidget *tab_page) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data) {
        return;
    }
    TabEntry *entry = find_entry_by_page(data, tab_page);
    int idx = find_tab_index_by_entry(data, entry);
    if (entry && idx >= 0) {
        entry->is_unsaved = FALSE;
        setPinnedTabText(widget, idx, tab_page);
    }
}

void setupStar(GtkWidget *widget, GtkWidget *tab_page) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data) {
        return;
    }
    TabEntry *entry = find_entry_by_page(data, tab_page);
    int idx = find_tab_index_by_entry(data, entry);
    if (entry && idx >= 0) {
        entry->is_unsaved = TRUE;
        setPinnedTabText(widget, idx, tab_page);
    }
}

void updatePinnedState(GtkWidget *widget, GtkWidget *tab_page) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !data->notebook) {
        return;
    }
    TabEntry *entry = find_entry_by_page(data, tab_page);
    int idx = find_tab_index_by_entry(data, entry);
    if (!entry || idx < 0) {
        return;
    }

    entry->is_pinned = FileTab_isPinned(tab_page);
    if (entry->is_pinned && idx != 0) {
        data->adjusting_tab_move = TRUE;
        gtk_notebook_reorder_child(data->notebook, entry->page_widget, 0);
        data->adjusting_tab_move = FALSE;
        idx = 0;
    }
    setPinnedTabText(widget, idx, tab_page);
}

void saveFileSlot(GtkWidget *widget) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !data->notebook) {
        return;
    }
    if (gtk_notebook_get_n_pages(data->notebook) > 0) {
        TabEntry *cur = get_current_entry(data);
        if (cur && cur->is_file_tab && cur->page_widget) {
            FileTab_saveFile(cur->page_widget);
            cur->is_unsaved = FileTab_isFileUnsaved(cur->page_widget);
            int idx = find_tab_index_by_entry(data, cur);
            if (idx >= 0) {
                setPinnedTabText(widget, idx, cur->page_widget);
            }
        }
    }
}

gboolean eventFilter(GtkWidget *widget, GObject *obj, GdkEvent *event) {
    (void)obj;
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !data->notebook || !event) {
        return FALSE;
    }

    GdkEventType etype = gdk_event_get_event_type(event);
    if (etype == GDK_KEY_PRESS) {
        guint keyval = gdk_key_event_get_keyval(event);
        GdkModifierType state = gdk_event_get_modifier_state(event);
        guint mods = state & gtk_accelerator_get_default_mod_mask();
        if (mods == GDK_ALT_MASK) {
            if (keyval == GDK_KEY_Left) {
                switchTab(widget, -1);
                return TRUE;
            }
            if (keyval == GDK_KEY_Right) {
                switchTab(widget, 1);
                return TRUE;
            }
        } else if (mods == GDK_CONTROL_MASK && (keyval == GDK_KEY_w || keyval == GDK_KEY_W)) {
            closeTab(widget, gtk_notebook_get_current_page(data->notebook));
            return TRUE;
        }
    } else if (etype == GDK_SCROLL) {
        double dx = 0.0;
        double dy = 0.0;
        gdk_scroll_event_get_deltas(event, &dx, &dy);
        GdkModifierType state = gdk_event_get_modifier_state(event);
        guint mods = state & gtk_accelerator_get_default_mod_mask();
        if (mods == GDK_ALT_MASK && gtk_notebook_get_n_pages(data->notebook) > 1) {
            double delta = (dy != 0.0) ? -dy : dx;
            if (delta != 0.0) {
                switchTab(widget, delta > 0.0 ? 1 : -1);
                return TRUE;
            }
        }
    }
    return FALSE;
}

void closeTab(GtkWidget *widget, int index) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !data->notebook) {
        return;
    }

    int n_pages = gtk_notebook_get_n_pages(data->notebook);
    if (index < 0 || index >= n_pages) {
        return;
    }

    GtkWidget *page = gtk_notebook_get_nth_page(data->notebook, index);
    TabEntry *entry = find_entry_by_page(data, page);
    if (entry && entry->is_pinned) {
        return;
    }

    if (entry && entry->is_file_tab && entry->is_unsaved) {
        GtkRoot *root_win = gtk_widget_get_root(widget);
        GtkWindow *parent_win = GTK_IS_WINDOW(root_win) ? GTK_WINDOW(root_win) : NULL;
        int choice = prompt_save_unsaved_file(parent_win);
        if (choice == 1) {
            FileTab_saveFile(entry->page_widget);
        } else if (choice == 0) {
            return;
        }
    }

    gtk_notebook_remove_page(data->notebook, index);

    if (entry && data->tabs) {
        g_ptr_array_remove(data->tabs, entry);
    }

    if (gtk_notebook_get_n_pages(data->notebook) == 0) {
        emit_status_bar_info(data, "");
    }
    emit_search_docs_changed(data);
}

void switchTab(GtkWidget *widget, int page) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !data->notebook) {
        return;
    }

    int total = gtk_notebook_get_n_pages(data->notebook);
    if (total <= 0) {
        return;
    }

    int new_idx = gtk_notebook_get_current_page(data->notebook) + page;
    if (new_idx < 0) {
        new_idx = total - 1;
    } else if (new_idx >= total) {
        new_idx = 0;
    }
    gtk_notebook_set_current_page(data->notebook, new_idx);
}

void onTabMoved(GtkWidget *widget, int from, int to) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !data->notebook || data->adjusting_tab_move) {
        return;
    }

    int total = gtk_notebook_get_n_pages(data->notebook);
    if (to < 0 || to >= total) {
        return;
    }

    GtkWidget *page = gtk_notebook_get_nth_page(data->notebook, to);
    TabEntry *entry = find_entry_by_page(data, page);
    if (!entry) {
        return;
    }

    int pinned = count_pinned_tabs(data);
    gboolean is_pinned = entry->is_pinned;
    gboolean to_pinned_zone = (to < pinned);
    gboolean from_pinned_zone = (from >= 0 && from < pinned);

    if (is_pinned) {
        if (from_pinned_zone && to_pinned_zone) {
            return;
        }
        if (from >= 0 && from < total) {
            data->adjusting_tab_move = TRUE;
            gtk_notebook_reorder_child(data->notebook, page, from);
            data->adjusting_tab_move = FALSE;
        }
        return;
    }

    if (!is_pinned && to_pinned_zone) {
        int target = (pinned < total) ? pinned : (total - 1);
        if (target >= 0 && target != to) {
            data->adjusting_tab_move = TRUE;
            gtk_notebook_reorder_child(data->notebook, page, target);
            data->adjusting_tab_move = FALSE;
        }
    }
}

void setPinnedTabText(GtkWidget *widget, int index, GtkWidget *tab_page) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (!data || !data->notebook) {
        return;
    }

    int total = gtk_notebook_get_n_pages(data->notebook);
    if (index < 0 || index >= total) {
        return;
    }

    GtkWidget *page = tab_page ? tab_page : gtk_notebook_get_nth_page(data->notebook, index);
    TabEntry *entry = find_entry_by_page(data, page);
    if (!entry) {
        return;
    }

    if (entry->is_file_tab && entry->page_widget) {
        entry->is_pinned = FileTab_isPinned(entry->page_widget);
        entry->is_unsaved = FileTab_isFileUnsaved(entry->page_widget);
    }

    refresh_tab_label(entry);
}

int pinnedCount(const GtkWidget *widget) {
    FilesTabWidgetData *data = get_ftw_data((GtkWidget *)widget);
    return count_pinned_tabs(data);
}

void setWordWrapSlot(GtkWidget *widget, gboolean checked) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (data && data->on_set_word_wrap) {
        data->on_set_word_wrap(checked, data->word_wrap_user_data);
    }
}

void setTabReplaceSlot(GtkWidget *widget, gboolean checked) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (data && data->on_set_tab_replace) {
        data->on_set_tab_replace(checked, data->tab_replace_user_data);
    }
}

void setTabWidthSlot(GtkWidget *widget, int width) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (data && data->on_set_tab_width) {
        data->on_set_tab_width(width, data->tab_width_user_data);
    }
}

void setGitBlameSlot(GtkWidget *widget, gboolean checked) {
    FilesTabWidgetData *data = get_ftw_data(widget);
    if (data && data->on_set_git_blame) {
        data->on_set_git_blame(checked, data->set_git_blame_user_data);
    }
}
