#ifndef FILECREATEDIALOG_H
#define FILECREATEDIALOG_H

#include <gtk/gtk.h>

gboolean FileCreateDialog(GtkWindow *parent, const char *path, gboolean is_dir);
void onCreateClicked(GtkButton *button, gpointer user_data);

#endif /* FILECREATEDIALOG_H */
