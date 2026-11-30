#ifndef MENUBARBUILDER_H
#define MENUBARBUILDER_H

#include <gtk/gtk.h>

typedef struct _IDEWindow IDEWindow;

GtkWidget *MenuBarBuilder(GtkWidget *mBar, IDEWindow *ideWind);

#endif /* MENUBARBUILDER_H */
