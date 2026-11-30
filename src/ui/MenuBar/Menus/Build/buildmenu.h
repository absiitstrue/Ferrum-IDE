#ifndef BUILDMENU_H
#define BUILDMENU_H

#include <gio/gio.h>
#include <glib.h>

#include "ui/MenuBar/basemenu.h"

typedef struct {
    BaseMenu *base;
    GSimpleAction *build_action;
    GSimpleAction *open_build_configurator_action;
} BuildMenuData;

BaseMenu *BuildMenu(void);
void setupConnections(BaseMenu *menu, IDEWindow *ideWind);

#endif /* BUILDMENU_H */
