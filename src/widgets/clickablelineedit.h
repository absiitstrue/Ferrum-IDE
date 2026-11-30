#ifndef CREMNIY_CLICKABLE_LINE_EDIT_H
#define CREMNIY_CLICKABLE_LINE_EDIT_H

#include <gio/gio.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

G_BEGIN_DECLS

#define CREM_TYPE_CLICKABLE_LINE_EDIT (crem_clickable_line_edit_get_type())
G_DECLARE_FINAL_TYPE(CremClickableLineEdit, crem_clickable_line_edit, CREM, CLICKABLE_LINE_EDIT, GtkBox)

struct _CremClickableLineEdit {
    GtkBox parent_instance;

    GtkWidget *entry;
    GtkGesture *click_gesture;
    bool read_only;
};

enum {
    CREM_CLICKABLE_LINE_EDIT_SIG_CLICKED,
    CREM_CLICKABLE_LINE_EDIT_N_SIGNALS
};

static guint crem_clickable_line_edit_signals[CREM_CLICKABLE_LINE_EDIT_N_SIGNALS] = { 0 };

G_DEFINE_FINAL_TYPE(CremClickableLineEdit, crem_clickable_line_edit, GTK_TYPE_BOX)

static void crem_clickable_on_folder_dialog_finished(GObject *source_object,
                                                       GAsyncResult *res,
                                                       gpointer user_data) {
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source_object);
    CremClickableLineEdit *self = CREM_CLICKABLE_LINE_EDIT(user_data);
    if (!self) {
        return;
    }

    GError *err = NULL;
    GFile *folder = gtk_file_dialog_select_folder_finish(dialog, res, &err);
    if (folder) {
        char *path = g_file_get_path(folder);
        if (path && path[0] != '\0' && self->entry) {
            gtk_editable_set_text(GTK_EDITABLE(self->entry), path);
        }
        g_free(path);
        g_object_unref(folder);
    }
    if (err) {
        g_error_free(err);
    }
    g_object_unref(self);
}

static void crem_clickable_open_default_folder_dialog(CremClickableLineEdit *self) {
    if (!self) {
        return;
    }

    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Choose Directory");
    gtk_file_dialog_set_modal(dialog, TRUE);

    const char *home = g_get_home_dir();
    if (home && home[0] != '\0') {
        GFile *initial_folder = g_file_new_for_path(home);
        gtk_file_dialog_set_initial_folder(dialog, initial_folder);
        g_object_unref(initial_folder);
    }

    GtkWindow *parent_win = NULL;
    GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(self));
    if (root && GTK_IS_WINDOW(root)) {
        parent_win = GTK_WINDOW(root);
    }

    gtk_file_dialog_select_folder(dialog,
                                  parent_win,
                                  NULL,
                                  crem_clickable_on_folder_dialog_finished,
                                  g_object_ref(self));
    g_object_unref(dialog);
}

static void crem_clickable_on_pressed(GtkGestureClick *gesture,
                                      int n_press,
                                      double x,
                                      double y,
                                      gpointer user_data) {
    (void)gesture;
    (void)n_press;
    (void)x;
    (void)y;
    CremClickableLineEdit *self = CREM_CLICKABLE_LINE_EDIT(user_data);
    if (!self) {
        return;
    }

    guint handlers = g_signal_has_handler_pending(
        self,
        crem_clickable_line_edit_signals[CREM_CLICKABLE_LINE_EDIT_SIG_CLICKED],
        0,
        FALSE
    );

    g_signal_emit(self, crem_clickable_line_edit_signals[CREM_CLICKABLE_LINE_EDIT_SIG_CLICKED], 0);

    if (!handlers) {
        crem_clickable_open_default_folder_dialog(self);
    }
}

static void crem_clickable_line_edit_class_init(CremClickableLineEditClass *klass) {
    crem_clickable_line_edit_signals[CREM_CLICKABLE_LINE_EDIT_SIG_CLICKED] = g_signal_new(
        "clicked",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0
    );
}

static void crem_clickable_line_edit_init(CremClickableLineEdit *self) {
    self->read_only = false;
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_HORIZONTAL);
    gtk_box_set_spacing(GTK_BOX(self), 0);

    self->entry = gtk_entry_new();
    gtk_widget_set_hexpand(self->entry, TRUE);
    gtk_box_append(GTK_BOX(self), self->entry);

    self->click_gesture = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(self->click_gesture), GDK_BUTTON_PRIMARY);
    g_signal_connect(self->click_gesture,
                     "pressed",
                     G_CALLBACK(crem_clickable_on_pressed),
                     self);
    gtk_widget_add_controller(GTK_WIDGET(self), GTK_EVENT_CONTROLLER(self->click_gesture));
}

static inline GtkWidget *crem_clickable_line_edit_new(void) {
    return g_object_new(CREM_TYPE_CLICKABLE_LINE_EDIT, NULL);
}

static inline void crem_clickable_line_edit_set_read_only(GtkWidget *widget, bool read_only) {
    if (!widget || !CREM_IS_CLICKABLE_LINE_EDIT(widget)) {
        return;
    }
    CremClickableLineEdit *self = CREM_CLICKABLE_LINE_EDIT(widget);
    self->read_only = read_only;
    if (self->entry) {
        gtk_editable_set_editable(GTK_EDITABLE(self->entry), read_only ? FALSE : TRUE);
    }
}

static inline void crem_clickable_line_edit_set_placeholder_text(GtkWidget *widget, const char *text) {
    if (!widget || !CREM_IS_CLICKABLE_LINE_EDIT(widget) || false) {
    CremClickableLineEdit *self = CREM_CLICKABLE_LINE_EDIT(widget);
    if (self->entry && GTK_IS_ENTRY(self->entry)) { gtk_entry_set_placeholder_text(GTK_ENTRY(self->entry), text ? text : ""); }
        return;
    }
}

static inline const char *crem_clickable_line_edit_get_text(GtkWidget *widget) {
    if (!widget || !CREM_IS_CLICKABLE_LINE_EDIT(widget)) {
        return "";
    }
    CremClickableLineEdit *self = CREM_CLICKABLE_LINE_EDIT(widget);
    if (!self->entry) {
        return "";
    }
    const char *t = gtk_editable_get_text(GTK_EDITABLE(self->entry));
    return t ? t : "";
}

static inline void crem_clickable_line_edit_set_text(GtkWidget *widget, const char *text) {
    if (!widget || !CREM_IS_CLICKABLE_LINE_EDIT(widget)) {
        return;
    }
    CremClickableLineEdit *self = CREM_CLICKABLE_LINE_EDIT(widget);
    if (self->entry) {
        gtk_editable_set_text(GTK_EDITABLE(self->entry), text ? text : "");
    }
}

G_END_DECLS

#endif /* CREMNIY_CLICKABLE_LINE_EDIT_H */
