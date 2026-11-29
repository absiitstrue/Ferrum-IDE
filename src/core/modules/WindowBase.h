#ifndef CREMNIY_WINDOWBASE_H
#define CREMNIY_WINDOWBASE_H

#include <gtk/gtk.h>

typedef struct {
    GtkWindow *window;
    GtkWidget *parent;
} CremWindowBase;

static inline void CremWindowBase_init(CremWindowBase *self, GtkWidget *parent) {
    if (!self) {
        return;
    }
    self->parent = parent;
    GtkWidget *win = gtk_window_new();
    self->window = GTK_WINDOW(win);
    if (parent && GTK_IS_WINDOW(parent)) {
        gtk_window_set_transient_for(self->window, GTK_WINDOW(parent));
    }
}

static inline void CremWindowBase_showWindow(CremWindowBase *self) {
    if (!self || !self->window) {
        return;
    }
    gtk_window_present(self->window);
}

typedef CremWindowBase WindowBase;

#endif /* CREMNIY_WINDOWBASE_H */
