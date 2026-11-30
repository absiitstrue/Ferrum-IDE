#include "editmenu.h"

#include <glib.h>

#include "ui/MenuBar/menufactory.h"

static void edit_menu_setup_connections(IDEWindow *ide_wind, void *user_data) {
    EditMenuData *data = (EditMenuData *)user_data;
    if (!data || !ide_wind) {
        return;
    }

    if (data->find_action) {
        g_signal_connect_swapped(data->find_action, "activate", G_CALLBACK(on_Find), ide_wind);
    }
    if (data->replace_action) {
        g_signal_connect_swapped(data->replace_action, "activate", G_CALLBACK(on_Replace), ide_wind);
    }
    if (data->find_open_files_action) {
        g_signal_connect_swapped(
            data->find_open_files_action,
            "activate",
            G_CALLBACK(on_FindOpenFiles),
            ide_wind
        );
    }
    if (data->find_in_project_action) {
        g_signal_connect_swapped(
            data->find_in_project_action,
            "activate",
            G_CALLBACK(on_FindInProject),
            ide_wind
        );
    }
    if (data->settings_action) {
        g_signal_connect_swapped(data->settings_action, "activate", G_CALLBACK(on_openSettings), ide_wind);
    }
}

static void free_edit_menu_data(gpointer ptr) {
    EditMenuData *data = (EditMenuData *)ptr;
    if (!data) {
        return;
    }
    if (data->find_action) {
        g_object_unref(data->find_action);
    }
    if (data->replace_action) {
        g_object_unref(data->replace_action);
    }
    if (data->find_open_files_action) {
        g_object_unref(data->find_open_files_action);
    }
    if (data->find_in_project_action) {
        g_object_unref(data->find_in_project_action);
    }
    if (data->settings_action) {
        g_object_unref(data->settings_action);
    }
    g_free(data);
}

BaseMenu *EditMenu(void) {
    BaseMenu *menu = BaseMenu_new("Edit");
    if (!menu) {
        return NULL;
    }

    EditMenuData *data = g_new0(EditMenuData, 1);
    if (!data) {
        BaseMenu_free(menu);
        return NULL;
    }

    data->base = menu;
    data->find_action = g_simple_action_new("find", NULL);
    data->replace_action = g_simple_action_new("replace", NULL);
    data->find_open_files_action = g_simple_action_new("find-open-files", NULL);
    data->find_in_project_action = g_simple_action_new("find-in-project", NULL);
    data->settings_action = g_simple_action_new("settings", NULL);

    if (menu->action_group) {
        g_action_map_add_action(G_ACTION_MAP(menu->action_group), G_ACTION(data->find_action));
        g_action_map_add_action(G_ACTION_MAP(menu->action_group), G_ACTION(data->replace_action));
        g_action_map_add_action(G_ACTION_MAP(menu->action_group), G_ACTION(data->find_open_files_action));
        g_action_map_add_action(G_ACTION_MAP(menu->action_group), G_ACTION(data->find_in_project_action));
        g_action_map_add_action(G_ACTION_MAP(menu->action_group), G_ACTION(data->settings_action));
    }

    if (menu->menu_model) {
        GMenu *find_section = g_menu_new();
        g_menu_append(find_section, "Find", "menu.find");
        g_menu_append(find_section, "Replace", "menu.replace");
        g_menu_append(find_section, "Find in Open Files", "menu.find-open-files");
        g_menu_append(find_section, "Find in Project", "menu.find-in-project");
        g_menu_append_section(menu->menu_model, NULL, G_MENU_MODEL(find_section));
        g_object_unref(find_section);

        GMenu *settings_section = g_menu_new();
        g_menu_append(settings_section, "Settings", "menu.settings");
        g_menu_append_section(menu->menu_model, NULL, G_MENU_MODEL(settings_section));
        g_object_unref(settings_section);
    }

    menu->setup_connections = edit_menu_setup_connections;
    menu->user_data = data;

    if (menu->menu_model) {
        g_object_weak_ref(G_OBJECT(menu->menu_model), (GWeakNotify)free_edit_menu_data, data);
    } else {
        free_edit_menu_data(data);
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

static BaseMenu *create_edit_menu_cb(void *user_data) {
    (void)user_data;
    return EditMenu();
}

static void register_edit_menu(void) {
    MenuFactory_registerMenu("2", create_edit_menu_cb, NULL);
}

(void)register_edit_menu;
