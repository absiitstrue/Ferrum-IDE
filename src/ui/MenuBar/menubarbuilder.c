#include "menubarbuilder.h"

#include <glib.h>
#include <stdio.h>

#include "basemenu.h"
#include "menufactory.h"

typedef struct {
    GtkWidget *menu_bar;
    IDEWindow *ide_wind;
    GPtrArray *menus;
} MenuBarBuilderData;

static void free_base_menu_item(gpointer ptr) {
    BaseMenu *menu = (BaseMenu *)ptr;
    BaseMenu_free(menu);
}

static void on_menu_bar_destroy(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    MenuBarBuilderData *data = (MenuBarBuilderData *)user_data;
    if (!data) {
        return;
    }
    if (data->menus) {
        g_ptr_array_free(data->menus, TRUE);
        data->menus = NULL;
    }
    g_free(data);
}

static void attach_menu_to_popover_bar(GtkWidget *menu_bar, BaseMenu *menu) {
    if (!menu_bar || !menu || !menu->menu_model) {
        return;
    }

    const char *title = (menu->menu_name && menu->menu_name[0] != '\0')
        ? menu->menu_name
        : "Menu";

    GtkWidget *btn = gtk_menu_button_new();
    gtk_menu_button_set_label(GTK_MENU_BUTTON(btn), title);
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(btn), G_MENU_MODEL(menu->menu_model));

    if (menu->action_group) {
        gtk_widget_insert_action_group(btn, "menu", G_ACTION_GROUP(menu->action_group));
    }

    gtk_box_append(GTK_BOX(menu_bar), btn);
}

GtkWidget *MenuBarBuilder(GtkWidget *mBar, IDEWindow *ideWind) {
    MenuBarBuilderData *data = g_new0(MenuBarBuilderData, 1);
    if (!data) {
        return mBar;
    }

    GtkWidget *bar = mBar ? mBar : gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    data->menu_bar = bar;
    data->ide_wind = ideWind;
    data->menus = g_ptr_array_new_with_free_func(free_base_menu_item);

    g_object_set_data(G_OBJECT(bar), "menu-bar-builder-data", data);
    g_signal_connect(bar, "destroy", G_CALLBACK(on_menu_bar_destroy), data);

    size_t menu_count = 0;
    const char *const *menu_ids = MenuFactory_availableMenus(&menu_count);

    g_print("Available menus: %zu\n", menu_count);
    for (size_t i = 0; i < menu_count; i++) {
        if (menu_ids && menu_ids[i]) {
            g_print("  - %s\n", menu_ids[i]);
        }
    }

    if (menu_ids && menu_count > 0) {
        for (size_t i = 0; i < menu_count; i++) {
            if (!menu_ids[i]) {
                continue;
            }
            BaseMenu *menu = MenuFactory_create(menu_ids[i]);
            if (!menu) {
                continue;
            }
            g_ptr_array_add(data->menus, menu);
            setupConnections(menu, ideWind);
            attach_menu_to_popover_bar(bar, menu);
        }
    }

    return bar;
}
