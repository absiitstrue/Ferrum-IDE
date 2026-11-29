#ifndef CREMNIY_FILE_TREE_PANEL_H
#define CREMNIY_FILE_TREE_PANEL_H

#include <gtk/gtk.h>
#include <stdbool.h>

G_BEGIN_DECLS

#define CREM_TYPE_FILE_TREE_PANEL (crem_file_tree_panel_get_type())
G_DECLARE_FINAL_TYPE(CremFileTreePanel, crem_file_tree_panel, CREM, FILE_TREE_PANEL, GtkBox)

GtkWidget *crem_file_tree_panel_new(GtkWidget *parent, const char *root_path);

const char *crem_file_tree_panel_current_path(CremFileTreePanel *self);

void crem_file_tree_panel_set_read_only(CremFileTreePanel *self, bool read_only);

G_END_DECLS

#endif /* CREMNIY_FILE_TREE_PANEL_H */
