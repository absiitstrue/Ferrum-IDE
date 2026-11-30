#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <gtk/gtk.h>

typedef struct _SettingsPage SettingsPage;

gboolean SettingsDialog(GtkWindow *parent);
void onExportIni(GtkButton *button, gpointer user_data);
void onImportIni(GtkButton *button, gpointer user_data);
void onAccept(GtkButton *button, gpointer user_data);
void showSelectedPage(GtkListBox *box, GtkListBoxRow *row, gpointer user_data);

#endif /* SETTINGSDIALOG_H */
