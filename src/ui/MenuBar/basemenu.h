#ifndef BASEMENU_H
#define BASEMENU_H

#include <gio/gio.h>
#include <glib.h>
#include <gtk/gtk.h>

typedef struct _IDEWindow IDEWindow;

typedef struct {
    char *menu_name;
    GMenu *menu_model;
    GSimpleActionGroup *action_group;
    void (*setup_connections)(IDEWindow *ide_wind, void *user_data);
    void *user_data;
} BaseMenu;

static inline BaseMenu *BaseMenu_new(const char *menu_name) {
    BaseMenu *menu = g_new0(BaseMenu, 1);
    if (!menu) {
        return NULL;
    }
    menu->menu_name = g_strdup(menu_name ? menu_name : "");
    menu->menu_model = g_menu_new();
    menu->action_group = g_simple_action_group_new();
    return menu;
}

static inline void BaseMenu_free(BaseMenu *menu) {
    if (!menu) {
        return;
    }
    g_free(menu->menu_name);
    if (menu->menu_model) {
        g_object_unref(menu->menu_model);
    }
    if (menu->action_group) {
        g_object_unref(menu->action_group);
    }
    g_free(menu);
}

static inline void setupConnections(BaseMenu *menu, IDEWindow *ideWind) {
    if (menu && menu->setup_connections) {
        menu->setup_connections(ideWind, menu->user_data);
    }
}

#endif /* BASEMENU_H */
