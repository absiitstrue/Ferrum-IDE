#ifndef VIEWMENU_H
#define VIEWMENU_H

#include <gtk/gtk.h>
#include <stdbool.h>

#include "ui/MenuBar/basemenu.h"

typedef struct _IDEWindow IDEWindow;

typedef struct _ViewMenu {
    BaseMenu base;

    GtkWidget *root_item;
    GtkWidget *menu_shell;

    GtkWidget *m_wordWrap;
    GtkWidget *m_tabReplace;
    GtkWidget *m_tabWidth2;
    GtkWidget *m_tabWidth4;
    GtkWidget *m_tabWidth8;
    GtkWidget *m_terminal;
    GtkWidget *m_fileTree;

    IDEWindow *ide_wind;
    GtkAccelGroup *accel_group;

    gulong word_wrap_id;
    gulong tab_replace_id;
    gulong tab_width2_id;
    gulong tab_width4_id;
    gulong tab_width8_id;
    gulong terminal_id;
    gulong term_vis_changed_id;
    gulong file_tree_id;

    bool block_tab_width_sync;
    bool block_terminal_sync;
    bool destroyed;
} ViewMenu;

ViewMenu *ViewMenu_new(void);
void ViewMenu_free(ViewMenu *self);
void ViewMenu_setupConnections(ViewMenu *self, IDEWindow *ideWind);

#endif /* VIEWMENU_H */
