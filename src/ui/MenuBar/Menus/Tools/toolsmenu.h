#ifndef TOOLSMENU_H
#define TOOLSMENU_H

#include <gtk/gtk.h>

#include "core/modules/ModuleManager.h"
#include "ui/MenuBar/basemenu.h"

typedef struct _IDEWindow IDEWindow;

typedef struct _ToolsMenu {
    BaseMenu base;
    GtkWidget *root_item;
    GtkWidget *menu_shell;
    IDEWindow *ide_wind;
    gulong open_tab_signal_id;
    bool destroyed;
} ToolsMenu;

ToolsMenu *ToolsMenu_new(void);
void ToolsMenu_free(ToolsMenu *self);
void ToolsMenu_setupConnections(ToolsMenu *self, IDEWindow *ideWind);
void ToolsMenu_openTabModule(ToolsMenu *self, const ModuleDescriptionTab *desc);

#endif /* TOOLSMENU_H */
