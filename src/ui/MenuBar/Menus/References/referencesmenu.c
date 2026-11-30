/* referencesmenu.c */
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "core/modules/ModuleManager.h"
#include "core/modules/ReferenceBase.h"
#include "ui/MenuBar/basemenu.h"
#include "ui/MenuBar/menufactory.h"

typedef struct {
    BaseMenu base;
    GtkWidget *root_item;
    GtkWidget *menu_shell;
    bool destroyed;
} ReferencesMenu;

typedef struct {
    ReferencesMenu *menu;
    ReferenceBaseCreatorFunc creator;
} ReferenceActionCtx;

ReferencesMenu *ReferencesMenu_new(void);
void ReferencesMenu_free(ReferencesMenu *self);

static void on_ref_menu_destroy(GtkWidget *widget, gpointer user_data)
{
    (void)widget;
    ReferencesMenu *self = (ReferencesMenu *)user_data;
    if (!self) {
        return;
    }
    self->destroyed = true;
}

static void on_ref_action_ctx_free(gpointer data, GClosure *closure)
{
    (void)closure;
    free(data);
}

static void on_ref_action_activate(GtkMenuItem *item, gpointer user_data)
{
    (void)item;
    ReferenceActionCtx *ctx = (ReferenceActionCtx *)user_data;
    if (!ctx || !ctx->creator) {
        return;
    }
    if (ctx->menu && ctx->menu->destroyed) {
        return;
    }

    ReferenceBase *module = ctx->creator();
    if (!module) {
        return;
    }

    /* В Qt WA_DeleteOnClose удаляет окно при закрытии; в GTK завязываем destroy окна
     * на освобождение экземпляра модуля, чтобы не было утечек и double-free. */
    ReferenceBase_attachAutoDestroyOnClose(module);
    ReferenceBase_showWindow(module);
}

static GtkWidget *create_group_submenu(GtkWidget *root_shell, const char *group_name)
{
    GtkWidget *group_item = gtk_menu_item_new_with_label(group_name);
    GtkWidget *sub_menu = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(group_item), sub_menu);
    gtk_menu_shell_append(GTK_MENU_SHELL(root_shell), group_item);
    return sub_menu;
}

/* регистрируем меню */
__attribute__((constructor))
static void register_references_menu_constructor(void)
{
    MenuFactory_registerMenu(MenuFactory_instance(),
                             "6",
                             (MenuCreatorFunc)ReferencesMenu_new);
}

ReferencesMenu *ReferencesMenu_new(void)
{
    ReferencesMenu *self = calloc(1, sizeof(ReferencesMenu));
    if (!self) {
        return NULL;
    }

    self->root_item = gtk_menu_item_new_with_label("References");
    self->menu_shell = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(self->root_item), self->menu_shell);
    g_signal_connect(self->root_item, "destroy", G_CALLBACK(on_ref_menu_destroy), self);

    size_t group_count = 0;
    char **groups = ModuleManager_getReferenceGroups(ModuleManager_instance(), &group_count);

    if (groups) {
        for (size_t i = 0; i < group_count; i++) {
            const char *group = groups[i];
            if (!group) {
                continue;
            }

            size_t mod_count = 0;
            const ModuleDescriptionRef *desc_list =
                ModuleManager_getReferenceByGroup(ModuleManager_instance(), group, &mod_count);

            GtkWidget *target_shell = self->menu_shell;
            if (group[0] != '\0') {
                target_shell = create_group_submenu(self->menu_shell, group);
            }

            for (size_t j = 0; j < mod_count; j++) {
                const ModuleDescriptionRef *desc = &desc_list[j];
                const char *name = desc->name ? desc->name : "";
                GtkWidget *action_item = gtk_menu_item_new_with_label(name);
                gtk_menu_shell_append(GTK_MENU_SHELL(target_shell), action_item);

                if (desc->creator) {
                    ReferenceActionCtx *ctx = malloc(sizeof(ReferenceActionCtx));
                    if (ctx) {
                        ctx->menu = self;
                        ctx->creator = desc->creator;
                        g_signal_connect_data(action_item,
                                              "activate",
                                              G_CALLBACK(on_ref_action_activate),
                                              ctx,
                                              on_ref_action_ctx_free,
                                              0);
                    }
                }
            }

            free(groups[i]);
        }
        free(groups);
    }

    return self;
}

void ReferencesMenu_free(ReferencesMenu *self)
{
    if (!self) {
        return;
    }

    self->destroyed = true;

    if (self->root_item && GTK_IS_WIDGET(self->root_item)) {
        gtk_widget_destroy(self->root_item);
        self->root_item = NULL;
    }

    free(self);
}
