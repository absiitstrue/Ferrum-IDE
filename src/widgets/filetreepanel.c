#include "filetreepanel.h"

#include <gio/gio.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "core/icons/iconprovider.h"
#include "dialogs/filecreatedialog.h"
#include "exclusionfilterproxymodel.h"

typedef struct {
    char *name;
    char *path;
    bool is_dir;
    GListStore *children;
} CremTreeNode;

struct _CremFileTreePanel {
    GtkBox parent_instance;

    GtkWidget *scrolled_window;
    GtkWidget *tree_view;
    GtkTreeModel *model;
    GtkTreeModel *source_model;
    GtkTreeModelFilter *filter_model;
    char *root_path;
    char *context_path;
    CremIconProvider *icon_provider;
    bool read_only;
};

G_DEFINE_FINAL_TYPE(CremFileTreePanel, crem_file_tree_panel, GTK_TYPE_BOX)

enum {
    PROP_0,
    PROP_ROOT_PATH,
    N_PROPS
};

static GParamSpec *tree_panel_props[N_PROPS] = { NULL };

enum {
    SIG_OPEN_FILE_REQUESTED,
    N_SIGNALS
};

static guint tree_panel_signals[N_SIGNALS] = { 0 };

enum {
    COL_ICON_NAME = 0,
    COL_NAME,
    COL_PATH,
    COL_IS_DIR,
    N_COLS
};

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

static void crem_set_context_path(CremFileTreePanel *self, const char *path) {
    if (!self) {
        return;
    }
    free(self->context_path);
    self->context_path = (path && path[0] != '\0') ? crem_strdup(path) : NULL;
}

static void crem_populate_tree_store(GtkTreeStore *store,
                                    GtkTreeIter *parent_iter,
                                    const char *dir_path,
                                    CremIconProvider *icons) {
    if (!store || !dir_path || dir_path[0] == '\0') {
        return;
    }

    GDir *dir = g_dir_open(dir_path, 0, NULL);
    if (!dir) {
        return;
    }

    const gchar *entry_name = NULL;
    while ((entry_name = g_dir_read_name(dir)) != NULL) {
        if (strcmp(entry_name, ".") == 0 || strcmp(entry_name, "..") == 0) {
            continue;
        }

        char *full_path = g_build_filename(dir_path, entry_name, NULL);
        if (!full_path) {
            continue;
        }

        bool is_dir = g_file_test(full_path, G_FILE_TEST_IS_DIR) ? true : false;
        const char *icon_name = crem_icon_provider_icon_for_entry(icons, entry_name, is_dir);

        GtkTreeIter iter;
        gtk_tree_store_append(store, &iter, parent_iter);
        gtk_tree_store_set(store, &iter,
                           COL_ICON_NAME, icon_name ? icon_name : (is_dir ? "folder" : "text-x-generic"),
                           COL_NAME, entry_name,
                           COL_PATH, full_path,
                           COL_IS_DIR, is_dir ? TRUE : FALSE,
                           -1);

        if (is_dir) {
            crem_populate_tree_store(store, &iter, full_path, icons);
        }

        g_free(full_path);
    }

    g_dir_close(dir);
}

static gboolean crem_filter_visible_func(GtkTreeModel *model,
                                         GtkTreeIter *iter,
                                         gpointer user_data) {
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(user_data);
    if (!self || !model || !iter) {
        return TRUE;
    }

    gchar *name = NULL;
    gchar *path = NULL;
    gboolean is_dir = FALSE;
    gtk_tree_model_get(model, iter,
                       COL_NAME, &name,
                       COL_PATH, &path,
                       COL_IS_DIR, &is_dir,
                       -1);

    gboolean visible = crem_exclusion_filter_is_visible(name ? name : "",
                                                        path ? path : "",
                                                        is_dir ? true : false)
        ? TRUE
        : FALSE;

    g_free(name);
    g_free(path);
    return visible;
}

static bool crem_get_selected_source_info(CremFileTreePanel *self,
                                          GtkTreeIter *out_src_iter,
                                          char **out_path,
                                          char **out_name,
                                          bool *out_is_dir) {
    if (!self || !self->tree_view || !self->filter_model || !self->source_model) {
        return false;
    }

    GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(self->tree_view));
    GtkTreeIter filter_iter;
    if (!gtk_tree_selection_get_selected(selection, NULL, &filter_iter)) {
        return false;
    }

    GtkTreeIter src_iter;
    gtk_tree_model_filter_convert_iter_to_child_iter(self->filter_model, &src_iter, &filter_iter);

    gchar *path = NULL;
    gchar *name = NULL;
    gboolean is_dir = FALSE;
    gtk_tree_model_get(self->source_model, &src_iter,
                       COL_PATH, &path,
                       COL_NAME, &name,
                       COL_IS_DIR, &is_dir,
                       -1);

    if (out_src_iter) {
        *out_src_iter = src_iter;
    }
    if (out_path) {
        *out_path = path ? crem_strdup(path) : crem_strdup("");
    }
    if (out_name) {
        *out_name = name ? crem_strdup(name) : crem_strdup("");
    }
    if (out_is_dir) {
        *out_is_dir = is_dir ? true : false;
    }

    g_free(path);
    g_free(name);
    return true;
}

static const char *crem_current_path(CremFileTreePanel *self) {
    if (!self) {
        return "";
    }
    if (self->context_path && self->context_path[0] != '\0') {
        return self->context_path;
    }

    char *sel_path = NULL;
    if (crem_get_selected_source_info(self, NULL, &sel_path, NULL, NULL)) {
        if (sel_path && sel_path[0] != '\0') {
            crem_set_context_path(self, sel_path);
            free(sel_path);
            return self->context_path ? self->context_path : "";
        }
    }
    free(sel_path);

    return self->root_path ? self->root_path : "";
}

static void crem_open_selected(CremFileTreePanel *self) {
    if (!self || !self->tree_view || !self->filter_model) {
        return;
    }

    char *path = NULL;
    char *name = NULL;
    bool is_dir = false;
    if (!crem_get_selected_source_info(self, NULL, &path, &name, &is_dir)) {
        return;
    }

    if (is_dir) {
        GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(self->tree_view));
        GtkTreeIter filter_iter;
        if (gtk_tree_selection_get_selected(selection, NULL, &filter_iter)) {
            GtkTreePath *tpath = gtk_tree_model_get_path(GTK_TREE_MODEL(self->filter_model), &filter_iter);
            if (tpath) {
                gtk_tree_view_expand_row(GTK_TREE_VIEW(self->tree_view), tpath, FALSE);
                gtk_tree_path_free(tpath);
            }
        }
    } else {
        g_signal_emit(self,
                      tree_panel_signals[SIG_OPEN_FILE_REQUESTED],
                      0,
                      path ? path : "",
                      name ? name : "");
    }

    free(path);
    free(name);
}

static void on_delete_confirm_response(GObject *source_object,
                                       GAsyncResult *res,
                                       gpointer user_data) {
    GtkAlertDialog *alert = GTK_ALERT_DIALOG(source_object);
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(user_data);
    if (!self) {
        return;
    }

    int choice = gtk_alert_dialog_choose_finish(alert, res, NULL);
    if (choice == 0) {
        GtkTreeIter src_iter;
        char *path = NULL;
        if (crem_get_selected_source_info(self, &src_iter, &path, NULL, NULL)) {
            if (path && path[0] != '\0') {
                GFile *file = g_file_new_for_path(path);
                g_file_delete(file, NULL, NULL);
                g_object_unref(file);
            }
            if (GTK_IS_TREE_STORE(self->source_model)) {
                gtk_tree_store_remove(GTK_TREE_STORE(self->source_model), &src_iter);
            }
        }
        free(path);
    }

    g_object_unref(self);
}

static void crem_remove_selected(CremFileTreePanel *self) {
    if (!self || self->read_only) {
        return;
    }

    char *path = NULL;
    char *name = NULL;
    if (!crem_get_selected_source_info(self, NULL, &path, &name, NULL)) {
        return;
    }
    if (!path || path[0] == '\0') {
        free(path);
        free(name);
        return;
    }

    char *detail = g_strdup_printf("Are you sure you want to delete the file \"%s\"?",
                                   name ? name : path);
    const char *buttons[] = { "Yes", "No", NULL };

    GtkAlertDialog *alert = gtk_alert_dialog_new("Delete");
    gtk_alert_dialog_set_detail(alert, detail ? detail : "");
    gtk_alert_dialog_set_buttons(alert, buttons);
    gtk_alert_dialog_set_cancel_button(alert, 1);
    gtk_alert_dialog_set_default_button(alert, 1);
    g_free(detail);

    GtkWindow *parent_win = NULL;
    GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(self));
    if (root && GTK_IS_WINDOW(root)) {
        parent_win = GTK_WINDOW(root);
    }

    gtk_alert_dialog_choose(alert,
                            parent_win,
                            NULL,
                            on_delete_confirm_response,
                            g_object_ref(self));
    g_object_unref(alert);
    free(path);
    free(name);
}

static void on_tree_row_activated(GtkTreeView *tree_view,
                                  GtkTreePath *path,
                                  GtkTreeViewColumn *column,
                                  gpointer user_data) {
    (void)tree_view;
    (void)path;
    (void)column;
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(user_data);
    crem_open_selected(self);
}

static void on_action_open(GSimpleAction *action, GVariant *parameter, gpointer user_data) {
    (void)action;
    (void)parameter;
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(user_data);
    crem_open_selected(self);
}

static void on_action_create_dir(GSimpleAction *action, GVariant *parameter, gpointer user_data) {
    (void)action;
    (void)parameter;
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(user_data);
    if (!self || self->read_only) {
        return;
    }
    GtkWindow *parent_win = NULL;
    GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(self));
    if (root && GTK_IS_WINDOW(root)) {
        parent_win = GTK_WINDOW(root);
    }
    GtkWidget *dlg = crem_file_create_dialog_new(parent_win, crem_current_path(self), true);
    if (dlg) {
        gtk_window_present(GTK_WINDOW(dlg));
    }
}

static void on_action_create_file(GSimpleAction *action, GVariant *parameter, gpointer user_data) {
    (void)action;
    (void)parameter;
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(user_data);
    if (!self || self->read_only) {
        return;
    }
    GtkWindow *parent_win = NULL;
    GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(self));
    if (root && GTK_IS_WINDOW(root)) {
        parent_win = GTK_WINDOW(root);
    }
    GtkWidget *dlg = crem_file_create_dialog_new(parent_win, crem_current_path(self), false);
    if (dlg) {
        gtk_window_present(GTK_WINDOW(dlg));
    }
}

static void on_action_rename(GSimpleAction *action, GVariant *parameter, gpointer user_data) {
    (void)action;
    (void)parameter;
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(user_data);
    if (!self || self->read_only || !self->tree_view || !self->filter_model) {
        return;
    }
    GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(self->tree_view));
    GtkTreeIter filter_iter;
    if (gtk_tree_selection_get_selected(selection, NULL, &filter_iter)) {
        GtkTreePath *tpath = gtk_tree_model_get_path(GTK_TREE_MODEL(self->filter_model), &filter_iter);
        GtkTreeViewColumn *col = gtk_tree_view_get_column(GTK_TREE_VIEW(self->tree_view), 0);
        if (tpath && col) {
            gtk_tree_view_set_cursor(GTK_TREE_VIEW(self->tree_view), tpath, col, TRUE);
        }
        if (tpath) {
            gtk_tree_path_free(tpath);
        }
    }
}

static void on_action_delete(GSimpleAction *action, GVariant *parameter, gpointer user_data) {
    (void)action;
    (void)parameter;
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(user_data);
    crem_remove_selected(self);
}

static gboolean on_key_pressed(GtkEventControllerKey *controller,
                               guint keyval,
                               guint keycode,
                               GdkModifierType state,
                               gpointer user_data) {
    (void)controller;
    (void)keycode;
    (void)state;
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(user_data);
    if (keyval == GDK_KEY_Delete || keyval == GDK_KEY_KP_Delete) {
        crem_remove_selected(self);
        return TRUE;
    }
    return FALSE;
}

static void on_context_menu_pressed(GtkGestureClick *gesture,
                                    int n_press,
                                    double x,
                                    double y,
                                    gpointer user_data) {
    (void)gesture;
    (void)n_press;
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(user_data);
    if (!self || !self->tree_view || !self->filter_model) {
        return;
    }

    GtkTreePath *tpath = NULL;
    GtkTreeViewColumn *col = NULL;
    bool on_item = gtk_tree_view_get_path_at_pos(GTK_TREE_VIEW(self->tree_view),
                                                  (int)x,
                                                  (int)y,
                                                  &tpath,
                                                  &col,
                                                  NULL,
                                                  NULL)
        ? true
        : false;

    bool is_dir = false;
    if (on_item && tpath) {
        GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(self->tree_view));
        gtk_tree_selection_unselect_all(selection);
        gtk_tree_selection_select_path(selection, tpath);

        GtkTreeIter filter_iter;
        if (gtk_tree_model_get_iter(GTK_TREE_MODEL(self->filter_model), &filter_iter, tpath)) {
            GtkTreeIter src_iter;
            gtk_tree_model_filter_convert_iter_to_child_iter(self->filter_model, &src_iter, &filter_iter);
            gchar *path = NULL;
            gboolean dir_flag = FALSE;
            gtk_tree_model_get(self->source_model, &src_iter,
                               COL_PATH, &path,
                               COL_IS_DIR, &dir_flag,
                               -1);
            crem_set_context_path(self, path);
            is_dir = dir_flag ? true : false;
            g_free(path);
        }
    } else {
        crem_set_context_path(self, self->root_path);
    }

    if (tpath) {
        gtk_tree_path_free(tpath);
    }

    GMenu *menu = g_menu_new();
    if (!on_item || is_dir) {
        g_menu_append(menu, "Create Folder", "tree.create-dir");
        g_menu_append(menu, "Create File", "tree.create-file");
    }
    if (on_item) {
        g_menu_append(menu, "Open", "tree.open");
        g_menu_append(menu, "Rename", "tree.rename");
        g_menu_append(menu, "Delete", "tree.delete");
    }

    if (g_menu_model_get_n_items(G_MENU_MODEL(menu)) > 0) {
        GtkWidget *popover = gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
        gtk_widget_set_parent(popover, self->tree_view);
        GdkRectangle rect = { (int)x, (int)y, 1, 1 };
        gtk_popover_set_pointing_to(GTK_POPOVER(popover), &rect);
        gtk_popover_popup(GTK_POPOVER(popover));
    }

    g_object_unref(menu);
}

static void on_cell_edited(GtkCellRendererText *renderer,
                           gchar *path_str,
                           gchar *new_text,
                           gpointer user_data) {
    (void)renderer;
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(user_data);
    if (!self || self->read_only || !new_text || new_text[0] == '\0' || !self->filter_model) {
        return;
    }

    GtkTreePath *filter_path = gtk_tree_path_new_from_string(path_str);
    if (!filter_path) {
        return;
    }

    GtkTreeIter filter_iter;
    if (gtk_tree_model_get_iter(GTK_TREE_MODEL(self->filter_model), &filter_iter, filter_path)) {
        GtkTreeIter src_iter;
        gtk_tree_model_filter_convert_iter_to_child_iter(self->filter_model, &src_iter, &filter_iter);

        gchar *old_path = NULL;
        gtk_tree_model_get(self->source_model, &src_iter, COL_PATH, &old_path, -1);
        if (old_path && old_path[0] != '\0') {
            gchar *parent_dir = g_path_get_dirname(old_path);
            char *target_path = g_build_filename(parent_dir, new_text, NULL);
            GFile *src_file = g_file_new_for_path(old_path);
            GFile *dst_file = g_file_new_for_path(target_path);
            if (g_file_move(src_file, dst_file, G_FILE_COPY_NONE, NULL, NULL, NULL, NULL)) {
                if (GTK_IS_TREE_STORE(self->source_model)) {
                    gtk_tree_store_set(GTK_TREE_STORE(self->source_model), &src_iter,
                                       COL_NAME, new_text,
                                       COL_PATH, target_path,
                                       -1);
                }
            }
            g_object_unref(src_file);
            g_object_unref(dst_file);
            g_free(target_path);
            g_free(parent_dir);
        }
        g_free(old_path);
    }

    gtk_tree_path_free(filter_path);
}

static void crem_file_tree_panel_setup_model(CremFileTreePanel *self) {
    if (!self) {
        return;
    }

    GtkTreeStore *store = gtk_tree_store_new(N_COLS,
                                             G_TYPE_STRING,
                                             G_TYPE_STRING,
                                             G_TYPE_STRING,
                                             G_TYPE_BOOLEAN);
    self->source_model = GTK_TREE_MODEL(store);

    if (self->root_path && self->root_path[0] != '\0') {
        crem_populate_tree_store(store, NULL, self->root_path, self->icon_provider);
    }

    self->filter_model = GTK_TREE_MODEL_FILTER(
        gtk_tree_model_filter_new(self->source_model, NULL)
    );
    gtk_tree_model_filter_set_visible_func(self->filter_model,
                                           crem_filter_visible_func,
                                           self,
                                           NULL);
    self->model = GTK_TREE_MODEL(self->filter_model);
    gtk_tree_view_set_model(GTK_TREE_VIEW(self->tree_view), self->model);
}

static void crem_file_tree_panel_setup_ui(CremFileTreePanel *self) {
    if (!self) {
        return;
    }

    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_box_set_spacing(GTK_BOX(self), 0);

    self->scrolled_window = gtk_scrolled_window_new();
    gtk_widget_set_hexpand(self->scrolled_window, TRUE);
    gtk_widget_set_vexpand(self->scrolled_window, TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(self->scrolled_window),
                                   GTK_POLICY_AUTOMATIC,
                                   GTK_POLICY_AUTOMATIC);

    self->tree_view = gtk_tree_view_new();
    gtk_widget_set_size_request(self->tree_view, 180, -1);
    gtk_widget_set_hexpand(self->tree_view, TRUE);
    gtk_widget_set_vexpand(self->tree_view, TRUE);
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(self->tree_view), FALSE);
    gtk_tree_view_set_enable_tree_lines(GTK_TREE_VIEW(self->tree_view), TRUE);
    gtk_tree_view_set_reorderable(GTK_TREE_VIEW(self->tree_view), !self->read_only);

    GtkTreeViewColumn *column = gtk_tree_view_column_new();
    gtk_tree_view_column_set_title(column, "Files");

    GtkCellRenderer *pix_renderer = gtk_cell_renderer_pixbuf_new();
    gtk_tree_view_column_pack_start(column, pix_renderer, FALSE);
    gtk_tree_view_column_add_attribute(column, pix_renderer, "icon-name", COL_ICON_NAME);

    GtkCellRenderer *text_renderer = gtk_cell_renderer_text_new();
    g_object_set(text_renderer, "editable", !self->read_only, NULL);
    g_signal_connect(text_renderer, "edited", G_CALLBACK(on_cell_edited), self);
    gtk_tree_view_column_pack_start(column, text_renderer, TRUE);
    gtk_tree_view_column_add_attribute(column, text_renderer, "text", COL_NAME);

    gtk_tree_view_append_column(GTK_TREE_VIEW(self->tree_view), column);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(self->scrolled_window), self->tree_view);
    gtk_box_append(GTK_BOX(self), self->scrolled_window);
}

static void crem_file_tree_panel_setup_actions_and_events(CremFileTreePanel *self) {
    if (!self) {
        return;
    }

    GSimpleActionGroup *group = g_simple_action_group_new();

    GSimpleAction *act_open = g_simple_action_new("open", NULL);
    g_signal_connect(act_open, "activate", G_CALLBACK(on_action_open), self);
    g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(act_open));
    g_object_unref(act_open);

    GSimpleAction *act_create_dir = g_simple_action_new("create-dir", NULL);
    g_signal_connect(act_create_dir, "activate", G_CALLBACK(on_action_create_dir), self);
    g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(act_create_dir));
    g_object_unref(act_create_dir);

    GSimpleAction *act_create_file = g_simple_action_new("create-file", NULL);
    g_signal_connect(act_create_file, "activate", G_CALLBACK(on_action_create_file), self);
    g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(act_create_file));
    g_object_unref(act_create_file);

    GSimpleAction *act_rename = g_simple_action_new("rename", NULL);
    g_signal_connect(act_rename, "activate", G_CALLBACK(on_action_rename), self);
    g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(act_rename));
    g_object_unref(act_rename);

    GSimpleAction *act_delete = g_simple_action_new("delete", NULL);
    g_signal_connect(act_delete, "activate", G_CALLBACK(on_action_delete), self);
    g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(act_delete));
    g_object_unref(act_delete);

    gtk_widget_insert_action_group(GTK_WIDGET(self), "tree", G_ACTION_GROUP(group));
    g_object_unref(group);

    g_signal_connect(self->tree_view, "row-activated", G_CALLBACK(on_tree_row_activated), self);

    GtkEventController *key_ctrl = gtk_event_controller_key_new();
    g_signal_connect(key_ctrl, "key-pressed", G_CALLBACK(on_key_pressed), self);
    gtk_widget_add_controller(self->tree_view, key_ctrl);

    GtkGesture *right_click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(right_click), GDK_BUTTON_SECONDARY);
    g_signal_connect(right_click, "pressed", G_CALLBACK(on_context_menu_pressed), self);
    gtk_widget_add_controller(self->tree_view, GTK_EVENT_CONTROLLER(right_click));
}

static void crem_file_tree_panel_set_property(GObject *object,
                                              guint prop_id,
                                              const GValue *value,
                                              GParamSpec *pspec) {
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(object);
    switch (prop_id) {
        case PROP_ROOT_PATH:
            free(self->root_path);
            self->root_path = crem_strdup(g_value_get_string(value));
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void crem_file_tree_panel_get_property(GObject *object,
                                              guint prop_id,
                                              GValue *value,
                                              GParamSpec *pspec) {
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(object);
    switch (prop_id) {
        case PROP_ROOT_PATH:
            g_value_set_string(value, self->root_path);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void crem_file_tree_panel_finalize(GObject *object) {
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(object);
    free(self->root_path);
    self->root_path = NULL;
    free(self->context_path);
    self->context_path = NULL;
    if (self->icon_provider) {
        crem_icon_provider_free(self->icon_provider);
        self->icon_provider = NULL;
    }
    if (self->filter_model) {
        g_object_unref(self->filter_model);
        self->filter_model = NULL;
    }
    if (self->source_model) {
        g_object_unref(self->source_model);
        self->source_model = NULL;
    }
    self->model = NULL;
    G_OBJECT_CLASS(crem_file_tree_panel_parent_class)->finalize(object);
}

static void crem_file_tree_panel_class_init(CremFileTreePanelClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->set_property = crem_file_tree_panel_set_property;
    object_class->get_property = crem_file_tree_panel_get_property;
    object_class->finalize = crem_file_tree_panel_finalize;

    tree_panel_props[PROP_ROOT_PATH] = g_param_spec_string(
        "root-path",
        "Root Path",
        "Root project directory path",
        NULL,
        G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_STRINGS
    );
    g_object_class_install_properties(object_class, N_PROPS, tree_panel_props);

    tree_panel_signals[SIG_OPEN_FILE_REQUESTED] = g_signal_new(
        "open-file-requested",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 2, G_TYPE_STRING, G_TYPE_STRING
    );
}

static void crem_file_tree_panel_init(CremFileTreePanel *self) {
    self->scrolled_window = NULL;
    self->tree_view = NULL;
    self->model = NULL;
    self->source_model = NULL;
    self->filter_model = NULL;
    self->root_path = NULL;
    self->context_path = NULL;
    self->icon_provider = crem_icon_provider_new();
    self->read_only = false;

    crem_file_tree_panel_setup_ui(self);
    crem_file_tree_panel_setup_actions_and_events(self);
}

GtkWidget *crem_file_tree_panel_new(GtkWidget *parent, const char *root_path) {
    (void)parent;
    const char *safe_root = root_path ? root_path : "";
    GtkWidget *widget = g_object_new(
        CREM_TYPE_FILE_TREE_PANEL,
        "root-path", safe_root,
        NULL
    );
    CremFileTreePanel *self = CREM_FILE_TREE_PANEL(widget);
    crem_file_tree_panel_setup_model(self);
    return widget;
}

const char *crem_file_tree_panel_current_path(CremFileTreePanel *self) {
    return crem_current_path(self);
}

void crem_file_tree_panel_set_read_only(CremFileTreePanel *self, bool read_only) {
    if (!self) {
        return;
    }
    self->read_only = read_only;
    if (self->tree_view) {
        gtk_tree_view_set_reorderable(GTK_TREE_VIEW(self->tree_view), !read_only);
    }
}
