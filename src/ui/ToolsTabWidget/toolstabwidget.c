/* toolstabwidget.c */
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "core/file/FileDataBuffer.h"
#include "core/git/gitblameservice.h"
#include "core/modules/ModuleManager.h"
#include "core/modules/TabBase.h"
#include "Modules/Tabs/CodeEditor/codeeditortab.h"
#include "ui/ToolsTabWidget/toolstabwidget.h"

typedef struct {
    GtkWidget *notebook;
    char *m_filePath;
    FileDataBuffer *m_sharedBuffer;

    gulong switch_page_id;
    gulong page_removed_id;
    bool destroyed;
} ToolsTabWidget;

typedef struct {
    ToolsTabWidget *tw;
    TabBase *tab;
    gulong refresh_all_id;
    gulong modify_data_id;
    gulong data_equal_id;
    gulong status_info_id;
    gulong blame_enabled_id;
    gulong blame_req_id;
    gulong blame_ready_id;
    gulong blame_fail_id;
    gulong repo_changed_id;
} TabBinding;

typedef struct {
    ToolsTabWidget *tw;
    GtkWidget *page_widget;
    GtkWidget *label_widget;
    GtkWidget *close_btn;
    gulong close_clicked_id;
} TabHeaderCtx;

static TabGitBlameLineInfo *toTabBlameLines(const BlameLineInfo *lines, size_t count, size_t *out_count)
{
    if (out_count) {
        *out_count = 0;
    }
    if (!lines || count == 0) {
        return NULL;
    }
    TabGitBlameLineInfo *result = calloc(count, sizeof(TabGitBlameLineInfo));
    if (!result) {
        return NULL;
    }
    for (size_t i = 0; i < count; i++) {
        result[i].authorName = g_strdup(lines[i].authorName ? lines[i].authorName : "");
        result[i].authorEmail = g_strdup(lines[i].authorEmail ? lines[i].authorEmail : "");
        result[i].commitDate = g_strdup(lines[i].commitDate ? lines[i].commitDate : "");
        result[i].shortOid = g_strdup(lines[i].shortOid ? lines[i].shortOid : "");
        result[i].fullOid = g_strdup(lines[i].fullOid ? lines[i].fullOid : "");
        result[i].commitSummary = g_strdup(lines[i].commitSummary ? lines[i].commitSummary : "");
        result[i].isUncommitted = lines[i].isUncommitted;
    }
    if (out_count) {
        *out_count = count;
    }
    return result;
}

static void freeTabBlameLines(TabGitBlameLineInfo *lines, size_t count)
{
    if (!lines) {
        return;
    }
    for (size_t i = 0; i < count; i++) {
        g_free(lines[i].authorName);
        g_free(lines[i].authorEmail);
        g_free(lines[i].commitDate);
        g_free(lines[i].shortOid);
        g_free(lines[i].fullOid);
        g_free(lines[i].commitSummary);
    }
    free(lines);
}

static void disconnect_handler_safe(gpointer obj, gulong *id)
{
    if (obj && id && *id != 0) {
        if (g_signal_handler_is_connected(obj, *id)) {
            g_signal_handler_disconnect(obj, *id);
        }
        *id = 0;
    }
}

static int tw_count(ToolsTabWidget *tw)
{
    if (!tw || !tw->notebook || !GTK_IS_NOTEBOOK(tw->notebook)) {
        return 0;
    }
    return gtk_notebook_get_n_pages(GTK_NOTEBOOK(tw->notebook));
}

static int tw_current_index(ToolsTabWidget *tw)
{
    if (!tw || !tw->notebook || !GTK_IS_NOTEBOOK(tw->notebook)) {
        return -1;
    }
    return gtk_notebook_get_current_page(GTK_NOTEBOOK(tw->notebook));
}

static GtkWidget *tw_page_at(ToolsTabWidget *tw, int index)
{
    if (!tw || !tw->notebook || index < 0 || index >= tw_count(tw)) {
        return NULL;
    }
    return gtk_notebook_get_nth_page(GTK_NOTEBOOK(tw->notebook), index);
}

static TabBase *widget_to_tab(GtkWidget *w)
{
    if (!w) {
        return NULL;
    }
    return (TabBase *)g_object_get_data(G_OBJECT(w), "ferrum-tab-base");
}

static gboolean page_get_bool(GtkWidget *page, const char *key, gboolean fallback)
{
    if (!page) {
        return fallback;
    }
    gpointer val = g_object_get_data(G_OBJECT(page), key);
    if (!val) {
        return fallback;
    }
    return GPOINTER_TO_INT(val) != 0;
}

static void page_set_bool(GtkWidget *page, const char *key, gboolean val)
{
    if (page) {
        g_object_set_data(G_OBJECT(page), key, GINT_TO_POINTER(val ? 1 : 0));
    }
}

static int page_get_int(GtkWidget *page, const char *key, int fallback)
{
    if (!page) {
        return fallback;
    }
    gpointer val = g_object_get_data(G_OBJECT(page), key);
    if (!val) {
        return fallback;
    }
    return GPOINTER_TO_INT(val);
}

static void page_set_int(GtkWidget *page, const char *key, int val)
{
    if (page) {
        g_object_set_data(G_OBJECT(page), key, GINT_TO_POINTER(val));
    }
}

static void tab_binding_detach_and_free(gpointer data)
{
    TabBinding *b = (TabBinding *)data;
    if (!b) {
        return;
    }
    GitBlameService *service = GitBlameService_instance();
    disconnect_handler_safe(b->tab, &b->refresh_all_id);
    disconnect_handler_safe(b->tab, &b->modify_data_id);
    disconnect_handler_safe(b->tab, &b->data_equal_id);
    disconnect_handler_safe(b->tab, &b->status_info_id);
    disconnect_handler_safe(b->tab, &b->blame_enabled_id);
    disconnect_handler_safe(b->tab, &b->blame_req_id);
    disconnect_handler_safe(service, &b->blame_ready_id);
    disconnect_handler_safe(service, &b->blame_fail_id);
    disconnect_handler_safe(service, &b->repo_changed_id);
    free(b);
}

static void on_tab_refresh_all(TabBase *tab, gpointer user_data)
{
    (void)tab;
    ToolsTabWidget *tw = (ToolsTabWidget *)user_data;
    if (!tw || tw->destroyed) {
        return;
    }
    ToolsTabWidget_refreshDataAllTabs(tw);
}

static void on_tab_modify_data(TabBase *tab, gpointer user_data)
{
    (void)tab;
    ToolsTabWidget *tw = (ToolsTabWidget *)user_data;
    if (!tw || tw->destroyed) {
        return;
    }
    ToolsTabWidget_setupStar(tw);
}

static void on_tab_data_equal(TabBase *tab, gpointer user_data)
{
    (void)tab;
    ToolsTabWidget *tw = (ToolsTabWidget *)user_data;
    if (!tw || tw->destroyed) {
        return;
    }
    ToolsTabWidget_removeStar(tw);
}

static void on_tab_status_info_changed(TabBase *tab, const char *info, gpointer user_data)
{
    ToolsTabWidget *tw = (ToolsTabWidget *)user_data;
    if (!tw || tw->destroyed || !tab) {
        return;
    }
    GtkWidget *page = TabBase_getWidget(tab);
    if (page) {
        g_object_set_data_full(G_OBJECT(page),
                               "lastStatusBarInfo",
                               g_strdup(info ? info : ""),
                               g_free);
    }
    int cur = tw_current_index(tw);
    if (cur >= 0 && tw_page_at(tw, cur) == page) {
        ToolsTabWidget_emitStatusBarInfoChanged(tw, info ? info : "");
    }
}

static void on_tab_blame_enabled_changed(TabBase *tab, gboolean enabled, gpointer user_data)
{
    (void)tab;
    ToolsTabWidget *tw = (ToolsTabWidget *)user_data;
    if (!tw || tw->destroyed) {
        return;
    }
    ToolsTabWidget_emitGitBlameEnabledChanged(tw, enabled);
}

static void on_tab_blame_requested(TabBase *tab, const char *filePath, gpointer user_data)
{
    (void)tab;
    (void)user_data;
    GitBlameService *service = GitBlameService_instance();
    if (service) {
        GitBlameService_requestBlame(service, filePath);
    }
}

static void on_service_blame_ready(GitBlameService *service,
                                   const char *filePath,
                                   const BlameLineInfo *lines,
                                   size_t count,
                                   gpointer user_data)
{
    (void)service;
    TabBase *tab = (TabBase *)user_data;
    if (!tab) {
        return;
    }
    size_t out_n = 0;
    TabGitBlameLineInfo *converted = toTabBlameLines(lines, count, &out_n);
    TabBase_setGitBlameData(tab, filePath, converted, out_n);
    freeTabBlameLines(converted, out_n);
}

static void on_service_blame_failed(GitBlameService *service,
                                    const char *filePath,
                                    const char *error,
                                    gpointer user_data)
{
    (void)service;
    TabBase *tab = (TabBase *)user_data;
    if (!tab) {
        return;
    }
    TabBase_setGitBlameError(tab, filePath, error);
}

static void on_service_repository_changed(GitBlameService *service, gpointer user_data)
{
    (void)service;
    TabBase *tab = (TabBase *)user_data;
    if (!tab) {
        return;
    }
    TabBase_refreshGitBlame(tab);
}

static void on_tab_close_button_clicked(GtkButton *btn, gpointer user_data)
{
    (void)btn;
    TabHeaderCtx *ctx = (TabHeaderCtx *)user_data;
    if (!ctx || !ctx->tw || ctx->tw->destroyed || !ctx->page_widget) {
        return;
    }
    int page_num = gtk_notebook_page_num(GTK_NOTEBOOK(ctx->tw->notebook), ctx->page_widget);
    if (page_num >= 0) {
        ToolsTabWidget_closeToolTab(ctx->tw, page_num);
    }
}

static void on_tab_header_destroy(GtkWidget *widget, gpointer user_data)
{
    (void)widget;
    TabHeaderCtx *ctx = (TabHeaderCtx *)user_data;
    if (!ctx) {
        return;
    }
    disconnect_handler_safe(ctx->close_btn, &ctx->close_clicked_id);
    free(ctx);
}

static GtkWidget *build_tab_label_widget(ToolsTabWidget *tw,
                                         GtkWidget *page_widget,
                                         TabBase *tab,
                                         const char *title,
                                         bool closable)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(box, GTK_ALIGN_FILL);

    GtkWidget *icon = TabBase_getIconWidget(tab);
    if (icon) {
        gtk_box_pack_start(GTK_BOX(box), icon, FALSE, FALSE, 0);
    }

    GtkWidget *lbl = gtk_label_new(title ? title : "");
    gtk_box_pack_start(GTK_BOX(box), lbl, TRUE, TRUE, 0);

    TabHeaderCtx *ctx = calloc(1, sizeof(TabHeaderCtx));
    if (ctx) {
        ctx->tw = tw;
        ctx->page_widget = page_widget;
        ctx->label_widget = lbl;
    }

    if (closable) {
        GtkWidget *btn = gtk_button_new_from_icon_name("window-close-symbolic", GTK_ICON_SIZE_MENU);
        gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
        gtk_widget_set_focus_on_click(btn, FALSE);
        gtk_box_pack_start(GTK_BOX(box), btn, FALSE, FALSE, 0);
        if (ctx) {
            ctx->close_btn = btn;
            ctx->close_clicked_id = g_signal_connect(btn,
                                                     "clicked",
                                                     G_CALLBACK(on_tab_close_button_clicked),
                                                     ctx);
        }
    }

    if (ctx) {
        g_signal_connect(box, "destroy", G_CALLBACK(on_tab_header_destroy), ctx);
    }

    g_object_set_data(G_OBJECT(page_widget), "ferrum-tab-close-btn",
                      closable ? g_object_get_data(G_OBJECT(page_widget), "ferrum-tab-close-btn") : NULL);
    if (closable && ctx && ctx->close_btn) {
        g_object_set_data(G_OBJECT(page_widget), "ferrum-tab-close-btn", ctx->close_btn);
    }

    gtk_widget_show_all(box);
    return box;
}

static void on_notebook_switch_page(GtkNotebook *notebook,
                                   GtkWidget *page,
                                   guint page_num,
                                   gpointer user_data)
{
    (void)notebook;
    ToolsTabWidget *tw = (ToolsTabWidget *)user_data;
    if (!tw || tw->destroyed || !page) {
        return;
    }

    TabBase *tab = widget_to_tab(page);
    if (!tab) {
        return;
    }

    if (!page_get_bool(page, "tabDataLoaded", FALSE)) {
        g_debug("ToolsTabWidget currentChanged: loading tab index=%u ptr=%p", page_num, (void *)tab);
        TabBase_setTabData(tab);
        page_set_bool(page, "tabDataLoaded", TRUE);
    }

    const char *lastInfo = (const char *)g_object_get_data(G_OBJECT(page), "lastStatusBarInfo");
    ToolsTabWidget_emitStatusBarInfoChanged(tw, lastInfo ? lastInfo : "");
}

static void on_notebook_destroy(GtkWidget *widget, gpointer user_data)
{
    (void)widget;
    ToolsTabWidget *tw = (ToolsTabWidget *)user_data;
    if (!tw) {
        return;
    }
    tw->destroyed = true;
    disconnect_handler_safe(tw->notebook, &tw->switch_page_id);
}

ToolsTabWidget *ToolsTabWidget_new(GtkWidget *parent, const char *path)
{
    ToolsTabWidget *tw = calloc(1, sizeof(ToolsTabWidget));
    if (!tw) {
        return NULL;
    }

    tw->m_filePath = g_strdup(path ? path : "");
    tw->notebook = gtk_notebook_new();
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(tw->notebook), TRUE);
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(tw->notebook), TRUE);

    if (parent && GTK_IS_CONTAINER(parent)) {
        gtk_container_add(GTK_CONTAINER(parent), tw->notebook);
    }

    g_signal_connect(tw->notebook, "destroy", G_CALLBACK(on_notebook_destroy), tw);

    /* Создаем общий буфер данных для всех вкладок */
    tw->m_sharedBuffer = FileDataBuffer_new(tw->notebook);
    if (tw->m_sharedBuffer) {
        FileDataBuffer_openFile(tw->m_sharedBuffer, tw->m_filePath);
    }

    ToolsTabWidget_createAlwaysTabs(tw);

    if (tw_count(tw) > 0) {
        GtkWidget *first_page = tw_page_at(tw, 0);
        TabBase *tab = widget_to_tab(first_page);
        if (tab) {
            g_debug("ToolsTabWidget ctor: preloading first tab %p", (void *)tab);
            TabBase_setTabData(tab);
            page_set_bool(first_page, "tabDataLoaded", TRUE);
        }
    }

    tw->switch_page_id = g_signal_connect(tw->notebook,
                                          "switch-page",
                                          G_CALLBACK(on_notebook_switch_page),
                                          tw);

    gtk_widget_show_all(tw->notebook);
    return tw;
}

void ToolsTabWidget_free(ToolsTabWidget *tw)
{
    if (!tw) {
        return;
    }
    tw->destroyed = true;
    disconnect_handler_safe(tw->notebook, &tw->switch_page_id);

    if (tw->notebook && GTK_IS_WIDGET(tw->notebook)) {
        gtk_widget_destroy(tw->notebook);
        tw->notebook = NULL;
    }

    if (tw->m_sharedBuffer) {
        FileDataBuffer_free(tw->m_sharedBuffer);
        tw->m_sharedBuffer = NULL;
    }

    g_free(tw->m_filePath);
    tw->m_filePath = NULL;
    free(tw);
}

GtkWidget *ToolsTabWidget_getWidget(ToolsTabWidget *tw)
{
    return tw ? tw->notebook : NULL;
}

CodeEditorTab *ToolsTabWidget_codeEditorTab(ToolsTabWidget *tw, bool activate)
{
    if (!tw || tw->destroyed) {
        return NULL;
    }
    int n = tw_count(tw);
    for (int index = 0; index < n; ++index) {
        GtkWidget *page = tw_page_at(tw, index);
        CodeEditorTab *editor = TabBase_asCodeEditorTab(widget_to_tab(page));
        if (!editor) {
            continue;
        }
        if (activate) {
            gtk_notebook_set_current_page(GTK_NOTEBOOK(tw->notebook), index);
        }
        return editor;
    }
    return NULL;
}

bool ToolsTabWidget_revealSearchMatch(ToolsTabWidget *tw,
                                      int oneBasedLine,
                                      int zeroBasedColumn,
                                      int length)
{
    if (!tw || tw->destroyed) {
        return false;
    }
    int n = tw_count(tw);
    for (int index = 0; index < n; ++index) {
        GtkWidget *page = tw_page_at(tw, index);
        TabBase *tab = widget_to_tab(page);
        if (!tab || !TabBase_revealSearchMatch(tab, oneBasedLine, zeroBasedColumn, length)) {
            continue;
        }
        gtk_notebook_set_current_page(GTK_NOTEBOOK(tw->notebook), index);
        return true;
    }
    return false;
}

bool ToolsTabWidget_gitBlameEnabled(const ToolsTabWidget *tw)
{
    if (!tw || tw->destroyed || !tw->notebook) {
        return false;
    }
    int n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(tw->notebook));
    for (int index = 0; index < n; ++index) {
        GtkWidget *page = gtk_notebook_get_nth_page(GTK_NOTEBOOK(tw->notebook), index);
        const TabBase *tab = (const TabBase *)widget_to_tab(page);
        if (tab && TabBase_gitBlameEnabled(tab)) {
            return true;
        }
    }
    return false;
}

void ToolsTabWidget_updateCloseButtons(ToolsTabWidget *tw)
{
    if (!tw || tw->destroyed || !tw->notebook) {
        return;
    }
    int n = tw_count(tw);
    for (int index = 0; index < n; ++index) {
        GtkWidget *page = tw_page_at(tw, index);
        if (!page) {
            continue;
        }
        if (page_get_bool(page, "toolTabClosable", FALSE)) {
            continue;
        }
        GtkWidget *close_btn = (GtkWidget *)g_object_get_data(G_OBJECT(page), "ferrum-tab-close-btn");
        if (close_btn && GTK_IS_WIDGET(close_btn)) {
            gtk_widget_hide(close_btn);
        }
    }
}

void ToolsTabWidget_createAlwaysTabs(ToolsTabWidget *tw)
{
    if (!tw || tw->destroyed) {
        return;
    }

    const char *m_alwaysVisibleGroup = "always";
    size_t group_count = 0;
    char **groups = ModuleManager_getTabGroups(ModuleManager_instance(), &group_count);
    bool has_always = false;
    if (groups) {
        for (size_t i = 0; i < group_count; i++) {
            if (groups[i] && strcmp(groups[i], m_alwaysVisibleGroup) == 0) {
                has_always = true;
            }
            free(groups[i]);
        }
        free(groups);
    }
    if (!has_always) {
        return;
    }

    size_t desc_count = 0;
    const ModuleDescriptionTab *tabsDesc =
        ModuleManager_getTabByGroup(ModuleManager_instance(), m_alwaysVisibleGroup, &desc_count);

    for (size_t i = 0; i < desc_count; i++) {
        ToolsTabWidget_createTab(tw, &tabsDesc[i], true, false);
    }

    if (tw_count(tw) > 0) {
        gtk_notebook_set_current_page(GTK_NOTEBOOK(tw->notebook), 0);
    }
}

void ToolsTabWidget_connectGitIntegration(ToolsTabWidget *tw, TabBase *tab, TabBinding *binding)
{
    (void)tw;
    if (!tab || !binding) {
        return;
    }
    GitBlameService *service = GitBlameService_instance();

    binding->blame_req_id = g_signal_connect(tab,
                                             "git-blame-requested",
                                             G_CALLBACK(on_tab_blame_requested),
                                             NULL);
    if (service) {
        binding->blame_ready_id = g_signal_connect(service,
                                                   "blame-ready",
                                                   G_CALLBACK(on_service_blame_ready),
                                                   tab);
        binding->blame_fail_id = g_signal_connect(service,
                                                  "blame-failed",
                                                  G_CALLBACK(on_service_blame_failed),
                                                  tab);
        binding->repo_changed_id = g_signal_connect(service,
                                                    "repository-changed",
                                                    G_CALLBACK(on_service_repository_changed),
                                                    tab);
    }
}

void ToolsTabWidget_createTab(ToolsTabWidget *tw,
                              const ModuleDescriptionTab *desc,
                              bool isAlways,
                              bool tabClosable)
{
    if (!tw || tw->destroyed || !desc || !desc->creator) {
        return;
    }

    TabBase *tab = desc->creator();
    if (!tab) {
        return;
    }

    GtkWidget *page = TabBase_getWidget(tab);
    if (!page) {
        return;
    }

    g_object_set_data(G_OBJECT(page), "ferrum-tab-base", tab);
    page_set_int(page, "toolTabOrder", desc->position);
    page_set_bool(page, "toolTabClosable", tabClosable ? TRUE : FALSE);
    page_set_bool(page, "tabDataLoaded", FALSE);

    TabBinding *binding = calloc(1, sizeof(TabBinding));
    if (binding) {
        binding->tw = tw;
        binding->tab = tab;
        binding->refresh_all_id = g_signal_connect(tab,
                                                   "refresh-data-all-tabs",
                                                   G_CALLBACK(on_tab_refresh_all),
                                                   tw);
        binding->modify_data_id = g_signal_connect(tab,
                                                   "modify-data",
                                                   G_CALLBACK(on_tab_modify_data),
                                                   tw);
        binding->data_equal_id = g_signal_connect(tab,
                                                  "data-equal",
                                                  G_CALLBACK(on_tab_data_equal),
                                                  tw);
        binding->status_info_id = g_signal_connect(tab,
                                                   "status-bar-info-changed",
                                                   G_CALLBACK(on_tab_status_info_changed),
                                                   tw);
        binding->blame_enabled_id = g_signal_connect(tab,
                                                     "git-blame-enabled-changed",
                                                     G_CALLBACK(on_tab_blame_enabled_changed),
                                                     tw);
        ToolsTabWidget_connectGitIntegration(tw, tab, binding);
        g_object_set_data_full(G_OBJECT(page),
                               "ferrum-tab-binding",
                               binding,
                               tab_binding_detach_and_free);
    }

    TabBase_setFile(tab, tw->m_filePath);
    TabBase_setFileDataBuffer(tab, tw->m_sharedBuffer);

    int insertIndex = tw_count(tw);
    if (isAlways) {
        int n = tw_count(tw);
        for (int index = 0; index < n; ++index) {
            GtkWidget *existingWidget = tw_page_at(tw, index);
            const bool existingClosable = page_get_bool(existingWidget, "toolTabClosable", FALSE);
            const int existingOrder = page_get_int(existingWidget, "toolTabOrder", 0);
            if (existingClosable || desc->position < existingOrder) {
                insertIndex = index;
                break;
            }
        }
    }

    GtkWidget *tab_label = build_tab_label_widget(tw,
                                                  page,
                                                  tab,
                                                  desc->name ? desc->name : "",
                                                  tabClosable);
    gtk_notebook_insert_page(GTK_NOTEBOOK(tw->notebook), page, tab_label, insertIndex);
    gtk_widget_show_all(page);
    ToolsTabWidget_updateCloseButtons(tw);
}

void ToolsTabWidget_refreshDataAllTabs(ToolsTabWidget *tw)
{
    if (!tw || tw->destroyed) {
        return;
    }
    int cur = tw_current_index(tw);
    int n = tw_count(tw);
    for (int tabIndex = 0; tabIndex < n; tabIndex++) {
        if (tabIndex != cur) {
            TabBase *tab = widget_to_tab(tw_page_at(tw, tabIndex));
            if (tab) {
                TabBase_setTabData(tab);
            }
        }
    }
}

void ToolsTabWidget_closeToolTab(ToolsTabWidget *tw, int index)
{
    if (!tw || tw->destroyed) {
        return;
    }
    GtkWidget *toolWidget = tw_page_at(tw, index);
    if (!toolWidget || !page_get_bool(toolWidget, "toolTabClosable", FALSE)) {
        return;
    }

    TabBase *tab = widget_to_tab(toolWidget);
    gtk_notebook_remove_page(GTK_NOTEBOOK(tw->notebook), index);
    if (tab) {
        TabBase_deleteLater(tab);
    }
    ToolsTabWidget_updateCloseButtons(tw);
}

void ToolsTabWidget_saveCurrentTabData(ToolsTabWidget *tw)
{
    if (!tw || tw->destroyed) {
        return;
    }
    int cur = tw_current_index(tw);
    TabBase *tab = widget_to_tab(tw_page_at(tw, cur));
    if (tab) {
        TabBase_saveTabData(tab);
    }
}

void ToolsTabWidget_removeStar(ToolsTabWidget *tw)
{
    if (!tw || tw->destroyed) {
        return;
    }
    int total = tw_count(tw);
    int cur = tw_current_index(tw);
    int toolCount_WithoutModIndicator = 0;

    for (int tabIndex = 0; tabIndex < total; tabIndex++) {
        if (tabIndex != cur) {
            TabBase *tab = widget_to_tab(tw_page_at(tw, tabIndex));
            if (!tab) {
                g_warning("ToolsTabWidget: removeStar(): null tab at index %d", tabIndex);
                continue;
            }
            g_debug("ToolsTabWidget: removeStar()");
            if (!TabBase_getModifyIndicator(tab)) {
                g_debug("ToolsTabWidget: removeStar(): toolCount_WithoutModIndicator++");
                toolCount_WithoutModIndicator++;
            }
        }
    }

    g_debug("ToolsTabWidget: removeStar(): %d : %d", toolCount_WithoutModIndicator, total);

    if (toolCount_WithoutModIndicator == (total - 1)) {
        g_debug("ToolsTabWidget: removeStar(): removeStarSignal");
        ToolsTabWidget_emitRemoveStarSignal(tw);
        g_debug("ToolsTabWidget: removeStar(): removeStarSignal returned");
    }
}

void ToolsTabWidget_setupStar(ToolsTabWidget *tw)
{
    if (!tw || tw->destroyed) {
        return;
    }
    g_debug("ToolsTabWidget: setupStar()");
    ToolsTabWidget_emitSetupStarSignal(tw);
}

void ToolsTabWidget_setWordWrapSlot(ToolsTabWidget *tw, bool checked)
{
    if (!tw || tw->destroyed) {
        return;
    }
    g_debug("signal: word wrap");
    int n = tw_count(tw);
    for (int i = 0; i < n; i++) {
        TabBase *tab = widget_to_tab(tw_page_at(tw, i));
        if (tab) {
            TabBase_setWordWrapSlot(tab, checked);
        }
    }
}

void ToolsTabWidget_setTabReplaceSlot(ToolsTabWidget *tw, bool checked)
{
    if (!tw || tw->destroyed) {
        return;
    }
    g_debug("signal: tab replace");
    int n = tw_count(tw);
    for (int i = 0; i < n; i++) {
        TabBase *tab = widget_to_tab(tw_page_at(tw, i));
        if (tab) {
            TabBase_setTabReplaceSlot(tab, checked);
        }
    }
}

void ToolsTabWidget_setTabWidthSlot(ToolsTabWidget *tw, int width)
{
    if (!tw || tw->destroyed) {
        return;
    }
    g_debug("signal: tab width");
    int n = tw_count(tw);
    for (int i = 0; i < n; i++) {
        TabBase *tab = widget_to_tab(tw_page_at(tw, i));
        if (tab) {
            TabBase_setTabWidthSlot(tab, width);
        }
    }
}

void ToolsTabWidget_setGitBlameSlot(ToolsTabWidget *tw, bool checked)
{
    if (!tw || tw->destroyed) {
        return;
    }
    int n = tw_count(tw);
    for (int i = 0; i < n; i++) {
        TabBase *tab = widget_to_tab(tw_page_at(tw, i));
        if (tab) {
            TabBase_setGitBlameSlot(tab, checked);
        }
    }
}

void ToolsTabWidget_openTabModule(ToolsTabWidget *tw, const ModuleDescriptionTab *desc)
{
    if (!tw || tw->destroyed || !desc) {
        return;
    }
    g_debug("ToolsTabWidget::openTabModule(): %s", desc->name ? desc->name : "");
    ToolsTabWidget_createTab(tw, desc, false, true);
    int n = tw_count(tw);
    if (n > 0) {
        gtk_notebook_set_current_page(GTK_NOTEBOOK(tw->notebook), n - 1);
    }
}
