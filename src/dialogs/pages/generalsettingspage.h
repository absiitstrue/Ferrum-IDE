#ifndef GENERALSETTINGSPAGE_H
#define GENERALSETTINGSPAGE_H

#include <gtk/gtk.h>

GtkWidget *GeneralSettingsPage(GtkWidget *parent);
void load(GtkWidget *page);
gboolean validate(GtkWidget *page, char **errorMessage);
void apply(GtkWidget *page);

#endif /* GENERALSETTINGSPAGE_H */
