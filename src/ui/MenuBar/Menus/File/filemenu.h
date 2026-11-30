#ifndef FILEMENU_H
#define FILEMENU_H

#include <gio/gio.h>
#include <glib.h>

#include "ui/MenuBar/basemenu.h"

typedef struct {
    BaseMenu *base;
    GSimpleAction *open_project_action;
    GSimpleAction *new_project_action;
    GSimpleAction *save_file_action;
    GSimpleAction *close_project_action;
} FileMenuData;

BaseMenu *FileMenu(void);
void setupConnections(BaseMenu *menu, IDEWindow *ideWind);

#endif /* FILEMENU_H */
