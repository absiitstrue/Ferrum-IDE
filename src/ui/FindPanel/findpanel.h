#ifndef FINDPANEL_H
#define FINDPANEL_H

#include <glib.h>
#include <gtk/gtk.h>
#include <stddef.h>

#include "core/FindEngine/findtypes.h"

typedef void (*FindPanelSearchCb)(const SearchOptions *options, void *user_data);
typedef void (*FindPanelInvalidateCb)(void *user_data);
typedef void (*FindPanelResultActivatedCb)(const SearchMatch *match, void *user_data);
typedef void (*FindPanelReplaceCb)(const SearchMatch *match, const SearchOptions *options, void *user_data);
typedef void (*FindPanelReplaceAllCb)(const SearchReport *report, const SearchOptions *options, void *user_data);
typedef void (*FindPanelStatusCb)(const char *message, void *user_data);
typedef void (*FindPanelCloseCb)(void *user_data);

GtkWidget *FindPanel_new(const char *projectPath, GtkWidget *parent);
void FindPanel_setCallbacks(
    GtkWidget *panel,
    FindPanelSearchCb on_search_requested,
    void *search_requested_user_data,
    FindPanelInvalidateCb on_search_invalidated,
    void *search_invalidated_user_data,
    FindPanelResultActivatedCb on_result_activated,
    void *result_activated_user_data,
    FindPanelReplaceCb on_replace_requested,
    void *replace_requested_user_data,
    FindPanelReplaceAllCb on_replace_all_requested,
    void *replace_all_requested_user_data,
    FindPanelStatusCb on_status_message,
    void *status_message_user_data,
    FindPanelCloseCb on_close_requested,
    void *close_requested_user_data
);

void open(GtkWidget *panel, SearchScope scope, gboolean replaceMode, const char *initialQuery);
void nextResult(GtkWidget *panel);
void previousResult(GtkWidget *panel);
void refresh(GtkWidget *panel);
void setReport(GtkWidget *panel, const SearchReport *report);
void setSearching(GtkWidget *panel, gboolean searching);

gboolean eventFilter(GtkWidget *panel, GObject *obj, GdkEvent *event);

void scheduleSearch(GtkWidget *panel);
void activateCurrentResult(GtkWidget *panel);
void replaceCurrentResult(GtkWidget *panel);
void replaceAllResults(GtkWidget *panel);

SearchOptions currentOptions(const GtkWidget *panel);
void buildUi(GtkWidget *panel);
void setReplaceMode(GtkWidget *panel, gboolean enabled);
void showReport(GtkWidget *panel, const SearchReport *report);
void showEmptyState(GtkWidget *panel, const char *title, const char *detail);
void selectAdjacentResult(GtkWidget *panel, gboolean forward);
int selectedMatchIndex(const GtkWidget *panel);
char *displayPath(const GtkWidget *panel, const char *filePath);

#endif /* FINDPANEL_H */
