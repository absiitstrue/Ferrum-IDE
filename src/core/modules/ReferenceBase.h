#ifndef CREMNIY_REFERENCEBASE_H
#define CREMNIY_REFERENCEBASE_H

#include <gtk/gtk.h>

typedef struct CremReferenceBase CremReferenceBase;

typedef struct {
    void (*init_window)(CremReferenceBase *self, void *user_data);
    void (*init_widgets)(CremReferenceBase *self, void *user_data);
    void (*show_window)(CremReferenceBase *self, void *user_data);
} CremReferenceBaseOps;

struct CremReferenceBase {
    GtkWidget *widget;
    CremReferenceBaseOps ops;
    void *user_data;
};

static inline void CremReferenceBase_default_show_window(CremReferenceBase *self, void *user_data) {
    (void)user_data;
    if (!self || !self->widget) {
        return;
    }
    if (GTK_IS_WINDOW(self->widget)) {
        gtk_window_present(GTK_WINDOW(self->widget));
    } else {
        gtk_widget_set_visible(self->widget, TRUE);
    }
}

static inline void CremReferenceBase_init(CremReferenceBase *self,
                                            GtkWidget *widget,
                                            void (*init_window)(CremReferenceBase *self, void *user_data),
                                            void (*init_widgets)(CremReferenceBase *self, void *user_data),
                                            void (*show_window)(CremReferenceBase *self, void *user_data),
                                            void *user_data) {
    if (!self) {
        return;
    }
    self->widget = widget;
    self->ops.init_window = init_window;
    self->ops.init_widgets = init_widgets;
    self->ops.show_window = show_window ? show_window : CremReferenceBase_default_show_window;
    self->user_data = user_data;
}

static inline void CremReferenceBase_showWindow(CremReferenceBase *self) {
    if (!self || !self->ops.show_window) {
        return;
    }
    self->ops.show_window(self, self->user_data);
}

typedef CremReferenceBase ReferenceBase;

#endif /* CREMNIY_REFERENCEBASE_H */
