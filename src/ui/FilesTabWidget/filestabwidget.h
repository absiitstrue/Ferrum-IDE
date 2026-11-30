#ifndef FILESTABWIDGET_H
#define FILESTABWIDGET_H

#include <gtk/gtk.h>
#include <stddef.h>

#include "core/FindEngine/findtypes.h"
#include "core/modules/ModuleManager.h"
#include "project_info_manager.h"
#include "widgets/filetab.h"

typedef void (*FilesTabWidgetStatusBarCb)(const char *info, void *user_data);
typedef void (*FilesTabWidgetSearchDocsCb)(void *user_data);
typedef void (*FilesTabWidgetGitBlameCb)(gboolean enabled, void *user_data);
typedef void (*FilesTabWidgetWordWrapCb)(gboolean checked, void *user_data);
typedef void (*FilesTabWidgetTabReplaceCb)(gboolean checked, void *user_data);
typedef void (*FilesTabWidgetTabWidthCb)(int width, void *user_data);
typedef void (*FilesTabWidgetSetGitBlameCb)(gboolean checked, void *user_data);
typedef void (*FilesTabWidgetOpenModuleCb)(const ModuleDescription *desc, void *user_data);

GtkWidget *FilesTabWidget_new(GtkWidget *parent);
void FilesTabWidget_setCallbacks(
    GtkWidget *widget,
    FilesTabWidgetStatusBarCb on_status_bar_info_changed,
    void *status_bar_user_data,
    FilesTabWidgetSearchDocsCb on_search_documents_changed,
    void *search_docs_user_data,
    FilesTabWidgetGitBlameCb on_git_blame_enabled_changed,
    void *git_blame_user_data,
    FilesTabWidgetWordWrapCb on_set_word_wrap,
    void *word_wrap_user_data,
    FilesTabWidgetTabReplaceCb on_set_tab_replace,
    void *tab_replace_user_data,
    FilesTabWidgetTabWidthCb on_set_tab_width,
    void *tab_width_user_data,
    FilesTabWidgetSetGitBlameCb on_set_git_blame,
    void *set_git_blame_user_data,
    FilesTabWidgetOpenModuleCb on_open_tab_module,
    void *open_module_user_data
);
void FilesTabWidget_emitOpenTabModule(GtkWidget *widget, const ModuleDescription *desc);
void FilesTabWidget_freeSearchDocuments(SearchDocument *docs, size_t count);

void tabSelect(GtkWidget *widget, int index);
void createBuildTab(GtkWidget *widget, const ProjectInfo *projInfo);
void openFile(GtkWidget *widget, const char *fullPath, const char *fileName);
SearchDocument *searchDocuments(const GtkWidget *widget, SearchScope scope, size_t *out_count);
char *documentContents(const GtkWidget *widget, const char *filePath, size_t *out_size, gboolean *found);
gboolean replaceOpenDocument(GtkWidget *widget, const char *filePath, const char *contents, size_t size);
gboolean openSearchMatch(GtkWidget *widget, const SearchMatch *match);
char *selectedSearchText(const GtkWidget *widget);
gboolean gitBlameEnabled(const GtkWidget *widget);

gboolean eventFilter(GtkWidget *widget, GObject *obj, GdkEvent *event);

void removeStar(GtkWidget *widget, GtkWidget *tab_page);
void setupStar(GtkWidget *widget, GtkWidget *tab_page);
void updatePinnedState(GtkWidget *widget, GtkWidget *tab_page);
void saveFileSlot(GtkWidget *widget);
void closeTab(GtkWidget *widget, int index);
void onTabMoved(GtkWidget *widget, int from, int to);

void setWordWrapSlot(GtkWidget *widget, gboolean checked);
void setTabReplaceSlot(GtkWidget *widget, gboolean checked);
void setTabWidthSlot(GtkWidget *widget, int width);
void setGitBlameSlot(GtkWidget *widget, gboolean checked);

void switchTab(GtkWidget *widget, int page);
void setPinnedTabText(GtkWidget *widget, int index, GtkWidget *tab_page);
int pinnedCount(const GtkWidget *widget);

#endif /* FILESTABWIDGET_H */
