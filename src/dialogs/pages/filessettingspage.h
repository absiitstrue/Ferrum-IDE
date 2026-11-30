#ifndef FILESSETTINGSPAGE_H
#define FILESSETTINGSPAGE_H

#include <gtk/gtk.h>

GtkWidget *FilesSettingsPage(GtkWidget *parent);
void load(GtkWidget *page);
gboolean validate(GtkWidget *page, char **errorMessage);
void apply(GtkWidget *page);

#endif /* FILESSETTINGSPAGE_H */
