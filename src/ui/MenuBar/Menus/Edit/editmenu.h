#ifndef EDITMENU_H
#define EDITMENU_H

#include <gio/gio.h>
#include <glib.h>

#include "ui/MenuBar/basemenu.h"

typedef struct {
    BaseMenu *base;
    GSimpleAction *find_action;
    GSimpleAction *find_open_files_action;
    GSimpleAction *find_in_project_action;
    GSimpleAction *replace_action;
    GSimpleAction *settings_action;
} EditMenuData;

BaseMenu *EditMenu(void);
void setupConnections(BaseMenu *menu, IDEWindow *ideWind);

#endif /* EDITMENU_H */
