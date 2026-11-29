#pragma once

#include <gtk/gtk.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

G_BEGIN_DECLS

#define CREM_TYPE_TERMINAL_WIDGET (crem_terminal_widget_get_type())
G_DECLARE_FINAL_TYPE(CremTerminalWidget, crem_terminal_widget, CREM, TERMINAL_WIDGET, GtkBox)

GtkWidget *crem_terminal_widget_new(GtkWidget *parent, const char *working_directory);

bool crem_terminal_widget_is_running(CremTerminalWidget *self);
void crem_terminal_widget_restart_shell(CremTerminalWidget *self);
void crem_terminal_widget_stop_shell(CremTerminalWidget *self);
ssize_t crem_terminal_widget_write_to_pty(CremTerminalWidget *self, const void *data, size_t len);
bool crem_terminal_widget_resize_pty(CremTerminalWidget *self, int cols, int rows);

G_END_DECLS
