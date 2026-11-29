#ifndef CREMNIY_FILE_TAB_H
#define CREMNIY_FILE_TAB_H

#include <gtk/gtk.h>
#include <stdbool.h>

#include "core/modules/ModuleManager.h"
#include "ui/ToolsTabWidget/toolstabwidget.h"

G_BEGIN_DECLS

#define CREM_TYPE_FILE_TAB (crem_file_tab_get_type())
G_DECLARE_FINAL_TYPE(CremFileTab, crem_file_tab, CREM, FILE_TAB, GtkBox)

GtkWidget *crem_file_tab_new(GtkWidget *parent, const char *path);

const char *crem_file_tab_get_file_path(const CremFileTab *self);
bool crem_file_tab_is_pinned(const CremFileTab *self);
bool crem_file_tab_is_modified(const CremFileTab *self);
bool crem_file_tab_git_blame_enabled(CremFileTab *self);

void crem_file_tab_set_pinned(CremFileTab *self, bool pinned);
void crem_file_tab_remove_star(CremFileTab *self);
void crem_file_tab_setup_star(CremFileTab *self);
void crem_file_tab_save_file(CremFileTab *self);

void crem_file_tab_set_word_wrap(CremFileTab *self, bool checked);
void crem_file_tab_set_tab_replace(CremFileTab *self, bool checked);
void crem_file_tab_set_tab_width(CremFileTab *self, int width);
void crem_file_tab_set_git_blame(CremFileTab *self, bool checked);

G_END_DECLS

#endif /* CREMNIY_FILE_TAB_H */
