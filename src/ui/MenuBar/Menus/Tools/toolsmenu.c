/* toolsmenu.c */
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "core/modules/ModuleManager.h"
#include "core/modules/WindowBase.h"
#include "ui/MenuBar/basemenu.h"
#include "ui/MenuBar/menufactory.h"
#include "ui/idewindow.h"

typedef struct {
    BaseMenu base;
    GtkWidget *root_item;
    GtkWidget *menu_shell;
    IDEWindow *ide_wind;
    gulong open_tab_signal_id;
    bool destroyed;
} ToolsMenu;

typedef struct {
    ToolsMenu *menu;
    ModuleDescriptionTab desc;
} TabModuleActionCtx;

typedef struct {
    ToolsMenu *menu;
    ModuleDescriptionWindow desc;
} WindowModuleActionCtx;

ToolsMenu *ToolsMenu_new(void);
void ToolsMenu_free(ToolsMenu *self);
void ToolsMenu_setupConnections(ToolsMenu *self, IDEWindow *ideWind);
void ToolsMenu_openTabModule(ToolsMenu *self, const ModuleDescriptionTab *desc);

static void disconnect_signal_safe(gpointer instance, gulong *handler_id)
{
    if (instance && handler_id && *handler_id != 0) {
        if (g_signal_handler_is_connected(instance, *handler_id)) {
            g_signal_handler_disconnect(instance, *handler_id);
        }
        *handler_id = 0;
    }
}

static void on_tools_menu_destroy(GtkWidget *widget, gpointer user_data)
{
    (void)widget;
    ToolsMenu *self = (ToolsMenu *)user_data;
    if (!self) {
        return;
    }
    self->destroyed = true;
    disconnect_signal_safe(self->ide_wind, &self->open_tab_signal_id);
}

static void on_tab_ctx_free(gpointer data, GClosure *closure)
{
    (void)closure;
    free(data);
}

static void on_window_ctx_free(gpointer data, GClosure *closure)
{
    (void)closure;
    free(data);
}

static void on_tab_module_activate(GtkMenuItem *item, gpointer user_data)
{
    (void)item;
    TabModuleActionCtx *ctx = (TabModuleActionCtx *)user_data;
    if (!ctx || !ctx->menu || ctx->menu->destroyed) {
        return;
    }
    ToolsMenu_openTabModule(ctx->menu, &ctx->desc);
}

static void on_window_module_activate(GtkMenuItem *item, gpointer user_data)
{
    (void)item;
    WindowModuleActionCtx *ctx = (WindowModuleActionCtx *)user_data;
    if (!ctx || !ctx->menu || ctx->menu->destroyed || !ctx->desc.creator) {
        return;
    }

    WindowBase *module = ctx->desc.creator();
    if (!module) {
        return;
    }

    /* В Qt WA_DeleteOnClose освобождает окно при закрытии; в GTK завязываем уничтожение
     * экземпляра модуля на destroy окна, чтобы избежать утечек и повторного освобождения. */
    WindowBase_attachAutoDestroyOnClose(module);
    WindowBase_showWindow(module);
}

static GtkWidget *append_submenu(GtkWidget *parent_shell, const char *label)
{
    GtkWidget *item = gtk_menu_item_new_with_label(label);
    GtkWidget *sub = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(item), sub);
    gtk_menu_shell_append(GTK_MENU_SHELL(parent_shell), item);
    return sub;
}

/* регистрируем меню */
__attribute__((constructor))
static void register_tools_menu_constructor(void)
{
    MenuFactory_registerMenu(MenuFactory_instance(),
                             "5",
                             (MenuCreatorFunc)ToolsMenu_new);
}

ToolsMenu *ToolsMenu_new(void)
{
    ToolsMenu *self = calloc(1, sizeof(ToolsMenu));
    if (!self) {
        return NULL;
    }

    self->root_item = gtk_menu_item_new_with_label("Tools");
    self->menu_shell = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(self->root_item), self->menu_shell);
    g_signal_connect(self->root_item, "destroy", G_CALLBACK(on_tools_menu_destroy), self);

    GtkWidget *tabModulesMenu = append_submenu(self->menu_shell, "Tabs");
    GtkWidget *windowModulesMenu = append_submenu(self->menu_shell, "Windows");

    /* Modules: Tabs */
    size_t tab_group_count = 0;
    char **tabGroups = ModuleManager_getTabGroups(ModuleManager_instance(), &tab_group_count);
    if (tabGroups) {
        for (size_t i = 0; i < tab_group_count; i++) {
            const char *group = tabGroups[i];
            if (!group) {
                continue;
            }
            if (strcmp(group, "always") == 0) {
                free(tabGroups[i]);
                continue;
            }

            size_t mod_count = 0;
            const ModuleDescriptionTab *creatorTabModules =
                ModuleManager_getTabByGroup(ModuleManager_instance(), group, &mod_count);

            GtkWidget *groupMenu = tabModulesMenu;
            if (group[0] != '\0') {
                groupMenu = append_submenu(tabModulesMenu, group);
            }

            for (size_t j = 0; j < mod_count; j++) {
                const ModuleDescriptionTab *desc = &creatorTabModules[j];
                const char *name = desc->name ? desc->name : "";
                GtkWidget *newAction = gtk_menu_item_new_with_label(name);
                gtk_menu_shell_append(GTK_MENU_SHELL(groupMenu), newAction);

                TabModuleActionCtx *ctx = malloc(sizeof(TabModuleActionCtx));
                if (ctx) {
                    ctx->menu = self;
                    ctx->desc = *desc;
                    g_signal_connect_data(newAction,
                                          "activate",
                                          G_CALLBACK(on_tab_module_activate),
                                          ctx,
                                          on_tab_ctx_free,
                                          0);
                }
            }

            free(tabGroups[i]);
        }
        free(tabGroups);
    }

    /* Modules: Windows */
    size_t win_group_count = 0;
    char **windowGroups = ModuleManager_getWindowGroups(ModuleManager_instance(), &win_group_count);
    if (windowGroups) {
        for (size_t i = 0; i < win_group_count; i++) {
            const char *group = windowGroups[i];
            if (!group) {
                continue;
            }

            size_t mod_count = 0;
            const ModuleDescriptionWindow *descWindowModules =
                ModuleManager_getWindowByGroup(ModuleManager_instance(), group, &mod_count);

            GtkWidget *groupMenu = windowModulesMenu;
            if (group[0] != '\0') {
                groupMenu = append_submenu(windowModulesMenu, group);
            }

            for (size_t j = 0; j < mod_count; j++) {
                const ModuleDescriptionWindow *desc = &descWindowModules[j];
                const char *name = desc->name ? desc->name : "";
                GtkWidget *newAction = gtk_menu_item_new_with_label(name);
                gtk_menu_shell_append(GTK_MENU_SHELL(groupMenu), newAction);

                WindowModuleActionCtx *ctx = malloc(sizeof(WindowModuleActionCtx));
                if (ctx) {
                    ctx->menu = self;
                    ctx->desc = *desc;
                    g_signal_connect_data(newAction,
                                          "activate",
                                          G_CALLBACK(on_window_module_activate),
                                          ctx,
                                          on_window_ctx_free,
                                          0);
                }
            }

            free(windowGroups[i]);
        }
        free(windowGroups);
    }

    return self;
}

void ToolsMenu_free(ToolsMenu *self)
{
    if (!self) {
        return;
    }

    self->destroyed = true;
    disconnect_signal_safe(self->ide_wind, &self->open_tab_signal_id);

    if (self->root_item && GTK_IS_WIDGET(self->root_item)) {
        gtk_widget_destroy(self->root_item);
        self->root_item = NULL;
    }

    free(self);
}

void ToolsMenu_setupConnections(ToolsMenu *self, IDEWindow *ideWind)
{
    if (!self || self->destroyed || !ideWind) {
        return;
    }
    disconnect_signal_safe(self->ide_wind, &self->open_tab_signal_id);
    self->ide_wind = ideWind;
    self->open_tab_signal_id = IDEWindow_connectOpenTabModule(ideWind, self);
}

void ToolsMenu_openTabModule(ToolsMenu *self, const ModuleDescriptionTab *desc)
{
    if (!self || self->destroyed || !self->ide_wind || !desc) {
        return;
    }
    IDEWindow_openTabModule(self->ide_wind, desc);
}
