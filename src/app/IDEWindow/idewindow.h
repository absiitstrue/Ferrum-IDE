#ifndef CREMNIY_IDE_WINDOW_H
#define CREMNIY_IDE_WINDOW_H

#include <gtk/gtk.h>
#include <stdbool.h>
#include <stddef.h>

#include "core/FindEngine/findengine.h"
#include "core/modules/ModuleManager.h"
#include "core/settings/appsettings.h"
#include "core/settings/exclusionfilterproxymodel.h"
#include "dialogs/configurebuild.h"
#include "dialogs/settingsdialog.h"
#include "core/project/project_info_manager.h"
#include "ui/FilesTabWidget/filestabwidget.h"
#include "ui/FindPanel/findpanel.h"
#include "ui/MenuBar/menubarbuilder.h"
#include "widgets/filetreepanel.h"
#include "widgets/terminal/terminalpanel.h"

G_BEGIN_DECLS

#define CREM_TYPE_IDE_WINDOW (crem_ide_window_get_type())
G_DECLARE_FINAL_TYPE(CremIdeWindow, crem_ide_window, CREM, IDE_WINDOW, GtkApplicationWindow)

GtkWidget *crem_ide_window_new(GtkApplication *app, const char *project_path);

bool crem_ide_window_git_blame_enabled(CremIdeWindow *self);

void crem_ide_window_configurate_build(CremIdeWindow *self);
void crem_ide_window_open_build_configurate(CremIdeWindow *self);

void crem_ide_window_on_build(CremIdeWindow *self);
void crem_ide_window_on_open_build_configurate(CremIdeWindow *self);
void crem_ide_window_on_new_project(CremIdeWindow *self);
void crem_ide_window_on_open_project(CremIdeWindow *self);
void crem_ide_window_on_save_file(CremIdeWindow *self);
void crem_ide_window_on_closing_project(CremIdeWindow *self);
void crem_ide_window_on_open_settings(CremIdeWindow *self);

void crem_ide_window_on_find(CremIdeWindow *self);
void crem_ide_window_on_find_open_files(CremIdeWindow *self);
void crem_ide_window_on_find_in_project(CremIdeWindow *self);
void crem_ide_window_on_replace(CremIdeWindow *self);

void crem_ide_window_on_toggle_terminal(CremIdeWindow *self, bool checked);
void crem_ide_window_on_set_word_wrap(CremIdeWindow *self, bool checked);
void crem_ide_window_on_set_tab_replace(CremIdeWindow *self, bool checked);
void crem_ide_window_on_set_tab_width(CremIdeWindow *self, int width);
void crem_ide_window_on_set_git_blame(CremIdeWindow *self, bool enabled);
void crem_ide_window_on_toggle_file_tree(CremIdeWindow *self, bool checked);

void crem_ide_window_show_search(CremIdeWindow *self, CremSearchScope scope, bool replace_mode);

G_END_DECLS

#endif /* CREMNIY_IDE_WINDOW_H */
