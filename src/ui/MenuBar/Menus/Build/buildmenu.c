#include "buildmenu.h"

#include <glib.h>

#include "ui/MenuBar/menufactory.h"

static void build_menu_setup_connections(IDEWindow *ide_wind, void *user_data) {
    BuildMenuData *data = (BuildMenuData *)user_data;
    if (!data || !ide_wind) {
        return;
    }

    if (data->build_action) {
        g_signal_connect_swapped(data->build_action, "activate", G_CALLBACK(on_Build), ide_wind);
    }
    if (data->open_build_configurator_action) {
        g_signal_connect_swapped(
            data->open_build_configurator_action,
            "activate",
            G_CALLBACK(on_openBuildConfigurate),
            ide_wind
        );
    }
}

static void free_build_menu_data(gpointer ptr) {
    BuildMenuData *data = (BuildMenuData *)ptr;
    if (!data) {
        return;
    }
    if (data->build_action) {
        g_object_unref(data->build_action);
    }
    if (data->open_build_configurator_action) {
        g_object_unref(data->open_build_configurator_action);
    }
    g_free(data);
}

BaseMenu *BuildMenu(void) {
    BaseMenu *menu = BaseMenu_new("Build");
    if (!menu) {
        return NULL;
    }

    BuildMenuData *data = g_new0(BuildMenuData, 1);
    if (!data) {
        BaseMenu_free(menu);
        return NULL;
    }

    data->base = menu;
    data->build_action = g_simple_action_new("build", NULL);
    data->open_build_configurator_action = g_simple_action_new("open-build-configurator", NULL);

    if (menu->action_group) {
        g_action_map_add_action(G_ACTION_MAP(menu->action_group), G_ACTION(data->build_action));
        g_action_map_add_action(
            G_ACTION_MAP(menu->action_group),
            G_ACTION(data->open_build_configurator_action)
        );
    }

    if (menu->menu_model) {
        GMenu *main_section = g_menu_new();
        g_menu_append(main_section, "Build", "menu.build");
        g_menu_append_section(menu->menu_model, NULL, G_MENU_MODEL(main_section));
        g_object_unref(main_section);

        GMenu *config_section = g_menu_new();
        g_menu_append(config_section, "Configurate", "menu.open-build-configurator");
        g_menu_append_section(menu->menu_model, NULL, G_MENU_MODEL(config_section));
        g_object_unref(config_section);
    }

    menu->setup_connections = build_menu_setup_connections;
    menu->user_data = data;

    if (menu->menu_model) {
        g_object_weak_ref(G_OBJECT(menu->menu_model), (GWeakNotify)free_build_menu_data, data);
    } else {
        free_build_menu_data(data);
        menu->user_data = NULL;
    }

    return menu;
}

void setupConnections(BaseMenu *menu, IDEWindow *ideWind) {
    if (!menu || !menu->setup_connections) {
        return;
    }
    menu->setup_connections(ideWind, menu->user_data);
}

static BaseMenu *create_build_menu_cb(void *user_data) {
    (void)user_data;
    return BuildMenu();
}

static void register_build_menu(void) {
    MenuFactory_registerMenu("4", create_build_menu_cb, NULL);
}

(void)register_build_menu;
