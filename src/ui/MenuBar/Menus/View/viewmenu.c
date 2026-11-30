/* viewmenu.c */
#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>
#include <stdbool.h>
#include <stdlib.h>

#include "ui/MenuBar/basemenu.h"
#include "ui/MenuBar/menufactory.h"
#include "ui/idewindow.h"

typedef struct {
    BaseMenu base;
    GtkWidget *root_item;
    GtkWidget *menu_shell;

    GtkWidget *m_wordWrap;
    GtkWidget *m_tabReplace;
    GtkWidget *m_tabWidth2;
    GtkWidget *m_tabWidth4;
    GtkWidget *m_tabWidth8;
    GtkWidget *m_terminal;
    GtkWidget *m_fileTree;

    IDEWindow *ide_wind;
    GtkAccelGroup *accel_group;

    gulong word_wrap_id;
    gulong tab_replace_id;
    gulong tab_width2_id;
    gulong tab_width4_id;
    gulong tab_width8_id;
    gulong terminal_id;
    gulong term_vis_changed_id;
    gulong file_tree_id;

    bool block_tab_width_sync;
    bool block_terminal_sync;
    bool destroyed;
} ViewMenu;

typedef struct {
    ViewMenu *menu;
    int width;
} TabWidthCtx;

ViewMenu *ViewMenu_new(void);
void ViewMenu_free(ViewMenu *self);
void ViewMenu_setupConnections(ViewMenu *self, IDEWindow *ideWind);

static void disconnect_signal_safe(gpointer instance, gulong *handler_id)
{
    if (instance && handler_id && *handler_id != 0) {
        if (g_signal_handler_is_connected(instance, *handler_id)) {
            g_signal_handler_disconnect(instance, *handler_id);
        }
        *handler_id = 0;
    }
}

static void on_view_menu_destroy(GtkWidget *widget, gpointer user_data)
{
    (void)widget;
    ViewMenu *self = (ViewMenu *)user_data;
    if (!self) {
        return;
    }
    self->destroyed = true;
    disconnect_signal_safe(self->m_wordWrap, &self->word_wrap_id);
    disconnect_signal_safe(self->m_tabReplace, &self->tab_replace_id);
    disconnect_signal_safe(self->m_tabWidth2, &self->tab_width2_id);
    disconnect_signal_safe(self->m_tabWidth4, &self->tab_width4_id);
    disconnect_signal_safe(self->m_tabWidth8, &self->tab_width8_id);
    disconnect_signal_safe(self->m_terminal, &self->terminal_id);
    disconnect_signal_safe(self->ide_wind, &self->term_vis_changed_id);
    disconnect_signal_safe(self->m_fileTree, &self->file_tree_id);

    if (self->accel_group) {
        g_object_unref(self->accel_group);
        self->accel_group = NULL;
    }
}

static void on_tab_width_ctx_free(gpointer data, GClosure *closure)
{
    (void)closure;
    free(data);
}

static void sync_tab_width_radio(ViewMenu *self, int width)
{
    if (!self || self->destroyed || self->block_tab_width_sync) {
        return;
    }
    self->block_tab_width_sync = true;
    if (width == 2 && self->m_tabWidth2) {
        gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(self->m_tabWidth2), TRUE);
    } else if (width == 4 && self->m_tabWidth4) {
        gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(self->m_tabWidth4), TRUE);
    } else if (width == 8 && self->m_tabWidth8) {
        gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(self->m_tabWidth8), TRUE);
    }
    self->block_tab_width_sync = false;
}

static void on_word_wrap_activate(GtkCheckMenuItem *item, gpointer user_data)
{
    ViewMenu *self = (ViewMenu *)user_data;
    if (!self || self->destroyed || !self->ide_wind) {
        return;
    }
    IDEWindow_on_SetWordWrap(self->ide_wind, gtk_check_menu_item_get_active(item));
}

static void on_tab_replace_activate(GtkCheckMenuItem *item, gpointer user_data)
{
    ViewMenu *self = (ViewMenu *)user_data;
    if (!self || self->destroyed || !self->ide_wind) {
        return;
    }
    IDEWindow_on_SetTabReplace(self->ide_wind, gtk_check_menu_item_get_active(item));
}

static void on_tab_width_activate(GtkCheckMenuItem *item, gpointer user_data)
{
    TabWidthCtx *ctx = (TabWidthCtx *)user_data;
    if (!ctx || !ctx->menu || ctx->menu->destroyed || ctx->menu->block_tab_width_sync) {
        return;
    }
    if (!gtk_check_menu_item_get_active(item)) {
        return;
    }
    sync_tab_width_radio(ctx->menu, ctx->width);
    if (ctx->menu->ide_wind) {
        IDEWindow_on_SetTabWidth(ctx->menu->ide_wind, ctx->width);
    }
}

static void on_terminal_activate(GtkCheckMenuItem *item, gpointer user_data)
{
    ViewMenu *self = (ViewMenu *)user_data;
    if (!self || self->destroyed || self->block_terminal_sync || !self->ide_wind) {
        return;
    }
    IDEWindow_on_Toggle_Terminal(self->ide_wind, gtk_check_menu_item_get_active(item));
}

static void on_terminal_visibility_changed(IDEWindow *win, gboolean visible, gpointer user_data)
{
    (void)win;
    ViewMenu *self = (ViewMenu *)user_data;
    if (!self || self->destroyed || !self->m_terminal) {
        return;
    }
    self->block_terminal_sync = true;
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(self->m_terminal), visible);
    self->block_terminal_sync = false;
}

static void on_file_tree_activate(GtkCheckMenuItem *item, gpointer user_data)
{
    ViewMenu *self = (ViewMenu *)user_data;
    if (!self || self->destroyed || !self->ide_wind) {
        return;
    }
    IDEWindow_on_Toggle_FileTree(self->ide_wind, gtk_check_menu_item_get_active(item));
}

static GtkWidget *create_tab_width_item(ViewMenu *self,
                                        GSList **group_ptr,
                                        const char *label,
                                        int width,
                                        gulong *out_handler_id)
{
    GtkWidget *item = gtk_radio_menu_item_new_with_label(*group_ptr, label);
    *group_ptr = gtk_radio_menu_item_get_group(GTK_RADIO_MENU_ITEM(item));

    TabWidthCtx *ctx = malloc(sizeof(TabWidthCtx));
    if (ctx) {
        ctx->menu = self;
        ctx->width = width;
        gulong hid = g_signal_connect_data(item,
                                           "toggled",
                                           G_CALLBACK(on_tab_width_activate),
                                           ctx,
                                           on_tab_width_ctx_free,
                                           0);
        if (out_handler_id) {
            *out_handler_id = hid;
        }
    }
    return item;
}

/* регистрируем меню */
__attribute__((constructor))
static void register_view_menu_constructor(void)
{
    MenuFactory_registerMenu(MenuFactory_instance(), "3", (MenuCreatorFunc)ViewMenu_new);
}

ViewMenu *ViewMenu_new(void)
{
    ViewMenu *self = calloc(1, sizeof(ViewMenu));
    if (!self) {
        return NULL;
    }

    self->root_item = gtk_menu_item_new_with_label("View");
    self->menu_shell = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(self->root_item), self->menu_shell);
    g_signal_connect(self->root_item, "destroy", G_CALLBACK(on_view_menu_destroy), self);

    self->accel_group = gtk_accel_group_new();

    self->m_wordWrap = gtk_check_menu_item_new_with_label("Word Wrap");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(self->m_wordWrap), TRUE);

    self->m_tabReplace = gtk_check_menu_item_new_with_label("Insert spaces instead of tab");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(self->m_tabReplace), FALSE);

    GtkWidget *tabWidthItem = gtk_menu_item_new_with_label("Tab Width");
    GtkWidget *tabWidthMenu = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(tabWidthItem), tabWidthMenu);

    GSList *radio_group = NULL;
    self->m_tabWidth2 = create_tab_width_item(self, &radio_group, "2", 2, &self->tab_width2_id);
    self->m_tabWidth4 = create_tab_width_item(self, &radio_group, "4", 4, &self->tab_width4_id);
    self->m_tabWidth8 = create_tab_width_item(self, &radio_group, "8", 8, &self->tab_width8_id);

    self->block_tab_width_sync = true;
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(self->m_tabWidth4), TRUE);
    self->block_tab_width_sync = false;

    gtk_menu_shell_append(GTK_MENU_SHELL(tabWidthMenu), self->m_tabWidth2);
    gtk_menu_shell_append(GTK_MENU_SHELL(tabWidthMenu), self->m_tabWidth4);
    gtk_menu_shell_append(GTK_MENU_SHELL(tabWidthMenu), self->m_tabWidth8);

    self->m_terminal = gtk_check_menu_item_new_with_label("Show terminal");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(self->m_terminal), FALSE);
    gtk_widget_add_accelerator(self->m_terminal,
                             "activate",
                             self->accel_group,
                             GDK_KEY_grave,
                             GDK_CONTROL_MASK,
                             GTK_ACCEL_VISIBLE);
    gtk_widget_add_accelerator(self->m_terminal,
                             "activate",
                             self->accel_group,
                             GDK_KEY_Cyrillic_io,
                             GDK_CONTROL_MASK,
                             GTK_ACCEL_VISIBLE);

    self->m_fileTree = gtk_check_menu_item_new_with_label("File Tree");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(self->m_fileTree), TRUE);
    gtk_widget_add_accelerator(self->m_fileTree,
                             "activate",
                             self->accel_group,
                             GDK_KEY_b,
                             GDK_CONTROL_MASK,
                             GTK_ACCEL_VISIBLE);

    gtk_menu_shell_append(GTK_MENU_SHELL(self->menu_shell), self->m_wordWrap);
    gtk_menu_shell_append(GTK_MENU_SHELL(self->menu_shell), self->m_tabReplace);
    gtk_menu_shell_append(GTK_MENU_SHELL(self->menu_shell), tabWidthItem);
    gtk_menu_shell_append(GTK_MENU_SHELL(self->menu_shell), gtk_separator_menu_item_new());
    gtk_menu_shell_append(GTK_MENU_SHELL(self->menu_shell), self->m_terminal);
    gtk_menu_shell_append(GTK_MENU_SHELL(self->menu_shell), self->m_fileTree);

    return self;
}

void ViewMenu_free(ViewMenu *self)
{
    if (!self) {
        return;
    }
    self->destroyed = true;
    on_view_menu_destroy(self->root_item, self);
    if (self->root_item && GTK_IS_WIDGET(self->root_item)) {
        gtk_widget_destroy(self->root_item);
        self->root_item = NULL;
    }
    free(self);
}

void ViewMenu_setupConnections(ViewMenu *self, IDEWindow *ideWind)
{
    if (!self || self->destroyed || !ideWind) {
        return;
    }

    disconnect_signal_safe(self->m_wordWrap, &self->word_wrap_id);
    disconnect_signal_safe(self->m_tabReplace, &self->tab_replace_id);
    disconnect_signal_safe(self->m_terminal, &self->terminal_id);
    disconnect_signal_safe(self->ide_wind, &self->term_vis_changed_id);
    disconnect_signal_safe(self->m_fileTree, &self->file_tree_id);

    if (self->accel_group && GTK_IS_WINDOW(ideWind)) {
        gtk_window_add_accel_group(GTK_WINDOW(ideWind), self->accel_group);
    }

    self->ide_wind = ideWind;

    self->word_wrap_id = g_signal_connect(self->m_wordWrap,
                                          "toggled",
                                          G_CALLBACK(on_word_wrap_activate),
                                          self);
    self->tab_replace_id = g_signal_connect(self->m_tabReplace,
                                            "toggled",
                                            G_CALLBACK(on_tab_replace_activate),
                                            self);
    self->terminal_id = g_signal_connect(self->m_terminal,
                                         "toggled",
                                         G_CALLBACK(on_terminal_activate),
                                         self);
    self->term_vis_changed_id = g_signal_connect(ideWind,
                                                 "terminal-visibility-changed",
                                                 G_CALLBACK(on_terminal_visibility_changed),
                                                 self);
    self->file_tree_id = g_signal_connect(self->m_fileTree,
                                          "toggled",
                                          G_CALLBACK(on_file_tree_activate),
                                          self);
}
