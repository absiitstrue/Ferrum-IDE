#include "filemenu.h"

#include <glib.h>

#include "ui/MenuBar/menufactory.h"

static void file_menu_setup_connections(IDEWindow *ide_wind, void *user_data) {
    FileMenuData *data = (FileMenuData *)user_data;
    if (!data || !ide_wind) {
        return;
    }

    if (data->new_project_action) {
        g_signal_connect_swapped(
            data->new_project_action,
            "activate",
            G_CALLBACK(on_NewProject),
            ide_wind
        );
    }
    if (data->open_project_action) {
        g_signal_connect_swapped(
            data->open_project_action,
            "activate",
            G_CALLBACK(on_OpenProject),
            ide_wind
        );
    }
    if (data->save_file_action) {
        g_signal_connect_swapped(
            data->save_file_action,
            "activate",
            G_CALLBACK(on_SaveFile),
            ide_wind
        );
    }
    if (data->close_project_action) {
        g_signal_connect_swapped(
            data->close_project_action,
            "activate",
            G_CALLBACK(on_ClosingProject),
            ide_wind
        );
    }
}

static void free_file_menu_data(gpointer ptr) {
    FileMenuData *data = (FileMenuData *)ptr;
    if (!data) {
        return;
    }
    if (data->new_project_action) {
        g_object_unref(data->new_project_action);
    }
    if (data->open_project_action) {
        g_object_unref(data->open_project_action);
    }
    if (data->save_file_action) {
        g_object_unref(data->save_file_action);
    }
    if (data->close_project_action) {
        g_object_unref(data->close_project_action);
    }
    g_free(data);
}

BaseMenu *FileMenu(void) {
    BaseMenu *menu = BaseMenu_new("File");
    if (!menu) {
        return NULL;
    }

    FileMenuData *data = g_new0(FileMenuData, 1);
    if (!data) {
        BaseMenu_free(menu);
        return NULL;
    }

    data->base = menu;
    data->new_project_action = g_simple_action_new("new-project", NULL);
    data->open_project_action = g_simple_action_new("open-project", NULL);
    data->save_file_action = g_simple_action_new("save-file", NULL);
    data->close_project_action = g_simple_action_new("close-project", NULL);

    if (menu->action_group) {
        g_action_map_add_action(G_ACTION_MAP(menu->action_group), G_ACTION(data->new_project_action));
        g_action_map_add_action(G_ACTION_MAP(menu->action_group), G_ACTION(data->open_project_action));
        g_action_map_add_action(G_ACTION_MAP(menu->action_group), G_ACTION(data->save_file_action));
        g_action_map_add_action(G_ACTION_MAP(menu->action_group), G_ACTION(data->close_project_action));
    }

    if (menu->menu_model) {
        GMenu *project_section = g_menu_new();
        g_menu_append(project_section, "Open Project", "menu.open-project");
        g_menu_append(project_section, "New Project", "menu.new-project");
        g_menu_append_section(menu->menu_model, NULL, G_MENU_MODEL(project_section));
        g_object_unref(project_section);

        GMenu *save_section = g_menu_new();
        g_menu_append(save_section, "Save File", "menu.save-file");
        g_menu_append_section(menu->menu_model, NULL, G_MENU_MODEL(save_section));
        g_object_unref(save_section);

        GMenu *close_section = g_menu_new();
        g_menu_append(close_section, "Close Project", "menu.close-project");
        g_menu_append_section(menu->menu_model, NULL, G_MENU_MODEL(close_section));
        g_object_unref(close_section);
    }

    menu->setup_connections = file_menu_setup_connections;
    menu->user_data = data;

    if (menu->menu_model) {
        g_object_weak_ref(G_OBJECT(menu->menu_model), (GWeakNotify)free_file_menu_data, data);
    } else {
        free_file_menu_data(data);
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

static BaseMenu *create_file_menu_cb(void *user_data) {
    (void)user_data;
    return FileMenu();
}

static void register_file_menu(void) {
    MenuFactory_registerMenu("1", create_file_menu_cb, NULL);
}

(void)register_file_menu;
