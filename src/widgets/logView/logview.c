#pragma once

#include <glib.h>
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

G_BEGIN_DECLS

#define CREM_TYPE_LOG_VIEW (crem_log_view_get_type())
G_DECLARE_FINAL_TYPE(CremLogView, crem_log_view, CREM, LOG_VIEW, GtkBox)

struct _CremLogView {
    GtkBox parent_instance;

    GtkWidget *scrolled_window;
    GtkWidget *text_view;
    GtkTextBuffer *buffer;
    GtkTextTag *error_tag;
    GtkTextTag *output_tag;
    int max_lines;
};

G_DEFINE_FINAL_TYPE(CremLogView, crem_log_view, GTK_TYPE_BOX)

static void crem_log_view_trim_lines(CremLogView *self) {
    if (!self || !self->buffer || self->max_lines <= 0) {
        return;
    }

    int line_count = gtk_text_buffer_get_line_count(self->buffer);
    if (line_count <= self->max_lines) {
        return;
    }

    int excess = line_count - self->max_lines;
    GtkTextIter start, end;
    gtk_text_buffer_get_start_iter(self->buffer, &start);
    gtk_text_buffer_get_iter_at_line(self->buffer, &end, excess);
    gtk_text_buffer_delete(self->buffer, &start, &end);
}

static void crem_log_view_append_line(CremLogView *self, const char *log, GtkTextTag *tag) {
    if (!self || !self->buffer) {
        return;
    }

    const char *text = log ? log : "";
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(self->buffer, &end);

    GtkTextMark *mark = gtk_text_buffer_create_mark(self->buffer, NULL, &end, FALSE);

    if (tag) {
        gtk_text_buffer_insert_with_tags(self->buffer, &end, text, -1, tag, NULL);
    } else {
        gtk_text_buffer_insert(self->buffer, &end, text, -1);
    }

    gtk_text_buffer_get_end_iter(self->buffer, &end);
    gtk_text_buffer_insert(self->buffer, &end, "\n", 1);

    crem_log_view_trim_lines(self);

    if (mark && self->text_view) {
        gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(self->text_view), mark);
        gtk_text_buffer_delete_mark(self->buffer, mark);
    }
}

static void crem_log_view_finalize(GObject *object) {
    CremLogView *self = CREM_LOG_VIEW(object);
    self->buffer = NULL;
    self->error_tag = NULL;
    self->output_tag = NULL;
    G_OBJECT_CLASS(crem_log_view_parent_class)->finalize(object);
}

static void crem_log_view_class_init(CremLogViewClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->finalize = crem_log_view_finalize;
}

static void crem_log_view_init(CremLogView *self) {
    self->max_lines = 1000;

    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_box_set_spacing(GTK_BOX(self), 0);

    self->scrolled_window = gtk_scrolled_window_new();
    gtk_widget_set_hexpand(self->scrolled_window, TRUE);
    gtk_widget_set_vexpand(self->scrolled_window, TRUE);

    self->text_view = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(self->text_view), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(self->text_view), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(self->text_view), TRUE);
    gtk_widget_set_hexpand(self->text_view, TRUE);
    gtk_widget_set_vexpand(self->text_view, TRUE);

    self->buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(self->text_view));
    self->error_tag = gtk_text_buffer_create_tag(self->buffer,
                                                   "log-error",
                                                   "foreground", "#ff4d4d",
                                                   NULL);
    self->output_tag = gtk_text_buffer_create_tag(self->buffer,
                                                    "log-output",
                                                    "foreground", "#ffffff",
                                                    NULL);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(self->scrolled_window), self->text_view);
    gtk_box_append(GTK_BOX(self), self->scrolled_window);
}

static inline GtkWidget *crem_log_view_new(void) {
    return g_object_new(CREM_TYPE_LOG_VIEW, NULL);
}

static inline void crem_log_view_on_error_received(GtkWidget *widget, const char *log) {
    if (!widget || !CREM_IS_LOG_VIEW(widget)) {
        return;
    }
    CremLogView *self = CREM_LOG_VIEW(widget);
    crem_log_view_append_line(self, log, self->error_tag);
}

static inline void crem_log_view_on_output_received(GtkWidget *widget, const char *log) {
    if (!widget || !CREM_IS_LOG_VIEW(widget)) {
        return;
    }
    CremLogView *self = CREM_LOG_VIEW(widget);
    crem_log_view_append_line(self, log, self->output_tag);
}

G_END_DECLS
