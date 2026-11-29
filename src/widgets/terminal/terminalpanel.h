#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define CREM_TYPE_TERMINAL_PANEL (crem_terminal_panel_get_type())
G_DECLARE_FINAL_TYPE(CremTerminalPanel, crem_terminal_panel, CREM, TERMINAL_PANEL, GtkBox)

GtkWidget *crem_terminal_panel_new(const char *working_directory, GtkWidget *parent);

void crem_terminal_panel_focus_active_terminal(CremTerminalPanel *self);
void crem_terminal_panel_new_terminal(CremTerminalPanel *self);
void crem_terminal_panel_close_active_terminal(CremTerminalPanel *self);

G_END_DECLS
