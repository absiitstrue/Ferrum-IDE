/* gitmenu.c */
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "core/git/gitblameservice.h"
#include "core/git/gitmanager.h"
#include "ui/MenuBar/menufactory.h"
#include "ui/idewindow.h"

typedef struct {
    GtkWidget *root_item;      /* верхний пункт меню ("Git") */
    GtkWidget *menu_shell;     /* выпадающее меню */

    GtkWidget *checkoutBranch;
    GtkWidget *createBranch;
    GtkWidget *deleteBranch;
    GtkWidget *renameBranch;
    GtkWidget *listBranches;

    GtkWidget *createCommit;
    GtkWidget *showHistory;
    GtkWidget *checkoutCommit;
    GtkWidget *resetHard;
    GtkWidget *resetMixed;
    GtkWidget *revertCommit;
    GtkWidget *amendCommit;

    GtkWidget *push;
    GtkWidget *pull;
    GtkWidget *fetch;

    GtkWidget *mergeBranch;
    GtkWidget *showConflicts;

    GtkWidget *stageFile;
    GtkWidget *unstageFile;
    GtkWidget *showDiff;
    GtkWidget *showStagedDiff;

    GtkWidget *cloneRepo;
    GtkWidget *initRepo;
    GtkWidget *openRepo;

    GtkWidget *showStatus;
    GtkWidget *stashSave;
    GtkWidget *stashApply;
    GtkWidget *stashDrop;
    GtkWidget *stashList;
    GtkWidget *showLogGraph;

    GtkWidget *toggleBlame;

    GitManager *m_git;
    IDEWindow *m_ideWind;
    guint repo_watch_timer_id;
    gulong blame_toggle_handler_id;
    gulong window_blame_signal_id;
    gulong repo_changed_signal_id;
    bool block_blame_sync;
    bool destroyed;
} GitMenu;

typedef struct {
    char *result;
    gboolean accepted;
    GMainLoop *loop;
} InputModalCtx;

typedef struct {
    gboolean confirmed;
    GMainLoop *loop;
} ConfirmCtx;

typedef struct {
    GMainLoop *loop;
} DialogWaitCtx;

GitMenu *GitMenu_new(void);
void GitMenu_free(GitMenu *self);
void GitMenu_setupConnections(GitMenu *self, IDEWindow *ideWind);

void GitMenu_showError(GitMenu *self, const char *title, const char *message);
void GitMenu_showInfo(GitMenu *self, const char *title, const char *message);
char *GitMenu_inputDialog(GitMenu *self, const char *title, const char *label);

void GitMenu_onCheckoutBranch(GitMenu *self);
void GitMenu_onCreateBranch(GitMenu *self);
void GitMenu_onDeleteBranch(GitMenu *self);
void GitMenu_onRenameBranch(GitMenu *self);
void GitMenu_onListBranches(GitMenu *self);

void GitMenu_onCreateCommit(GitMenu *self);
void GitMenu_onShowHistory(GitMenu *self);
void GitMenu_onCheckoutCommit(GitMenu *self);
void GitMenu_onRepoWatchTimeout(GitMenu *self);
void GitMenu_onResetHard(GitMenu *self);
void GitMenu_onResetMixed(GitMenu *self);
void GitMenu_onRevertCommit(GitMenu *self);
void GitMenu_onAmendCommit(GitMenu *self);

void GitMenu_onPush(GitMenu *self);
void GitMenu_onPull(GitMenu *self);
void GitMenu_onFetch(GitMenu *self);

void GitMenu_onMergeBranch(GitMenu *self);
void GitMenu_onShowConflicts(GitMenu *self);

void GitMenu_onStageFile(GitMenu *self);
void GitMenu_onUnstageFile(GitMenu *self);
void GitMenu_onShowDiff(GitMenu *self);
void GitMenu_onShowStagedDiff(GitMenu *self);

void GitMenu_onCloneRepo(GitMenu *self);
void GitMenu_onInitRepo(GitMenu *self);
void GitMenu_onOpenRepo(GitMenu *self);

void GitMenu_onShowStatus(GitMenu *self);
void GitMenu_onStashSave(GitMenu *self);
void GitMenu_onStashApply(GitMenu *self);
void GitMenu_onStashDrop(GitMenu *self);
void GitMenu_onStashList(GitMenu *self);
void GitMenu_onShowLogGraph(GitMenu *self);

static void disconnect_signal_safe(gpointer instance, gulong *handler_id)
{
    if (instance && handler_id && *handler_id != 0) {
        if (g_signal_handler_is_connected(instance, *handler_id)) {
            g_signal_handler_disconnect(instance, *handler_id);
        }
        *handler_id = 0;
    }
}

static void on_root_item_destroy(GtkWidget *widget, gpointer user_data)
{
    (void)widget;
    GitMenu *self = (GitMenu *)user_data;
    if (!self) {
        return;
    }
    self->destroyed = true;
    if (self->repo_watch_timer_id != 0) {
        g_source_remove(self->repo_watch_timer_id);
        self->repo_watch_timer_id = 0;
    }
    disconnect_signal_safe(self->toggleBlame, &self->blame_toggle_handler_id);
    disconnect_signal_safe(self->m_ideWind, &self->window_blame_signal_id);
    disconnect_signal_safe(self->m_git, &self->repo_changed_signal_id);
}

static void on_simple_activate(GtkMenuItem *item, gpointer user_data)
{
    GitMenu *self = (GitMenu *)user_data;
    if (!self || self->destroyed) {
        return;
    }
    if (self->checkoutBranch && item == GTK_MENU_ITEM(self->checkoutBranch)) {
        GitMenu_onCheckoutBranch(self);
    } else if (self->createBranch && item == GTK_MENU_ITEM(self->createBranch)) {
        GitMenu_onCreateBranch(self);
    } else if (self->deleteBranch && item == GTK_MENU_ITEM(self->deleteBranch)) {
        GitMenu_onDeleteBranch(self);
    } else if (self->renameBranch && item == GTK_MENU_ITEM(self->renameBranch)) {
        GitMenu_onRenameBranch(self);
    } else if (self->listBranches && item == GTK_MENU_ITEM(self->listBranches)) {
        GitMenu_onListBranches(self);
    } else if (self->createCommit && item == GTK_MENU_ITEM(self->createCommit)) {
        GitMenu_onCreateCommit(self);
    } else if (self->showHistory && item == GTK_MENU_ITEM(self->showHistory)) {
        GitMenu_onShowHistory(self);
    } else if (self->checkoutCommit && item == GTK_MENU_ITEM(self->checkoutCommit)) {
        GitMenu_onCheckoutCommit(self);
    } else if (self->resetHard && item == GTK_MENU_ITEM(self->resetHard)) {
        GitMenu_onResetHard(self);
    } else if (self->resetMixed && item == GTK_MENU_ITEM(self->resetMixed)) {
        GitMenu_onResetMixed(self);
    } else if (self->revertCommit && item == GTK_MENU_ITEM(self->revertCommit)) {
        GitMenu_onRevertCommit(self);
    } else if (self->amendCommit && item == GTK_MENU_ITEM(self->amendCommit)) {
        GitMenu_onAmendCommit(self);
    } else if (self->push && item == GTK_MENU_ITEM(self->push)) {
        GitMenu_onPush(self);
    } else if (self->pull && item == GTK_MENU_ITEM(self->pull)) {
        GitMenu_onPull(self);
    } else if (self->fetch && item == GTK_MENU_ITEM(self->fetch)) {
        GitMenu_onFetch(self);
    } else if (self->mergeBranch && item == GTK_MENU_ITEM(self->mergeBranch)) {
        GitMenu_onMergeBranch(self);
    } else if (self->showConflicts && item == GTK_MENU_ITEM(self->showConflicts)) {
        GitMenu_onShowConflicts(self);
    } else if (self->stageFile && item == GTK_MENU_ITEM(self->stageFile)) {
        GitMenu_onStageFile(self);
    } else if (self->unstageFile && item == GTK_MENU_ITEM(self->unstageFile)) {
        GitMenu_onUnstageFile(self);
    } else if (self->showDiff && item == GTK_MENU_ITEM(self->showDiff)) {
        GitMenu_onShowDiff(self);
    } else if (self->showStagedDiff && item == GTK_MENU_ITEM(self->showStagedDiff)) {
        GitMenu_onShowStagedDiff(self);
    } else if (self->cloneRepo && item == GTK_MENU_ITEM(self->cloneRepo)) {
        GitMenu_onCloneRepo(self);
    } else if (self->initRepo && item == GTK_MENU_ITEM(self->initRepo)) {
        GitMenu_onInitRepo(self);
    } else if (self->openRepo && item == GTK_MENU_ITEM(self->openRepo)) {
        GitMenu_onOpenRepo(self);
    } else if (self->showStatus && item == GTK_MENU_ITEM(self->showStatus)) {
        GitMenu_onShowStatus(self);
    } else if (self->stashSave && item == GTK_MENU_ITEM(self->stashSave)) {
        GitMenu_onStashSave(self);
    } else if (self->stashApply && item == GTK_MENU_ITEM(self->stashApply)) {
        GitMenu_onStashApply(self);
    } else if (self->stashDrop && item == GTK_MENU_ITEM(self->stashDrop)) {
        GitMenu_onStashDrop(self);
    } else if (self->stashList && item == GTK_MENU_ITEM(self->stashList)) {
        GitMenu_onStashList(self);
    } else if (self->showLogGraph && item == GTK_MENU_ITEM(self->showLogGraph)) {
        GitMenu_onShowLogGraph(self);
    }
}

static gboolean on_repo_watch_source(gpointer user_data)
{
    GitMenu *self = (GitMenu *)user_data;
    if (!self || self->destroyed) {
        return G_SOURCE_REMOVE;
    }
    GitMenu_onRepoWatchTimeout(self);
    return G_SOURCE_CONTINUE;
}

static void on_toggle_blame_toggled(GtkCheckMenuItem *check_item, gpointer user_data)
{
    GitMenu *self = (GitMenu *)user_data;
    if (!self || self->destroyed || self->block_blame_sync) {
        return;
    }
    if (self->m_ideWind) {
        gboolean active = gtk_check_menu_item_get_active(check_item);
        IDEWindow_on_SetGitBlame(self->m_ideWind, active);
    }
}

static void on_window_blame_changed(IDEWindow *win, gboolean enabled, gpointer user_data)
{
    (void)win;
    GitMenu *self = (GitMenu *)user_data;
    if (!self || self->destroyed || !self->toggleBlame) {
        return;
    }
    self->block_blame_sync = true;
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(self->toggleBlame), enabled);
    self->block_blame_sync = false;
}

static gboolean on_idle_sync_blame(gpointer user_data)
{
    GitMenu *self = (GitMenu *)user_data;
    if (!self || self->destroyed || !self->m_ideWind || !self->toggleBlame) {
        return G_SOURCE_REMOVE;
    }
    gboolean enabled = IDEWindow_gitBlameEnabled(self->m_ideWind);
    self->block_blame_sync = true;
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(self->toggleBlame), enabled);
    self->block_blame_sync = false;
    return G_SOURCE_REMOVE;
}

static void on_git_repository_changed(GitManager *mgr, gpointer user_data)
{
    (void)mgr;
    (void)user_data;
    GitBlameService *blame = GitBlameService_instance();
    if (blame) {
        GitBlameService_repositoryChanged(blame);
    }
}

static void on_input_dialog_response(GtkDialog *dialog, gint response_id, gpointer user_data)
{
    InputModalCtx *ctx = (InputModalCtx *)user_data;
    GtkWidget *entry = g_object_get_data(G_OBJECT(dialog), "input-entry");
    if (response_id == GTK_RESPONSE_ACCEPT && entry) {
        const char *txt = gtk_entry_get_text(GTK_ENTRY(entry));
        ctx->result = g_strdup(txt ? txt : "");
        ctx->accepted = TRUE;
    } else {
        ctx->result = NULL;
        ctx->accepted = FALSE;
    }
    if (ctx->loop && g_main_loop_is_running(ctx->loop)) {
        g_main_loop_quit(ctx->loop);
    }
}

static void on_input_entry_activate(GtkEntry *entry, gpointer user_data)
{
    (void)entry;
    GtkDialog *dialog = GTK_DIALOG(user_data);
    gtk_dialog_response(dialog, GTK_RESPONSE_ACCEPT);
}

static gboolean on_input_dialog_delete(GtkWidget *widget, GdkEvent *event, gpointer user_data)
{
    (void)widget;
    (void)event;
    InputModalCtx *ctx = (InputModalCtx *)user_data;
    ctx->result = NULL;
    ctx->accepted = FALSE;
    if (ctx->loop && g_main_loop_is_running(ctx->loop)) {
        g_main_loop_quit(ctx->loop);
    }
    return TRUE;
}

static void on_confirm_response(GtkDialog *dialog, gint response_id, gpointer user_data)
{
    (void)dialog;
    ConfirmCtx *ctx = (ConfirmCtx *)user_data;
    ctx->confirmed = (response_id == GTK_RESPONSE_YES);
    if (ctx->loop && g_main_loop_is_running(ctx->loop)) {
        g_main_loop_quit(ctx->loop);
    }
}

static gboolean on_confirm_delete(GtkWidget *widget, GdkEvent *event, gpointer user_data)
{
    (void)widget;
    (void)event;
    ConfirmCtx *ctx = (ConfirmCtx *)user_data;
    ctx->confirmed = FALSE;
    if (ctx->loop && g_main_loop_is_running(ctx->loop)) {
        g_main_loop_quit(ctx->loop);
    }
    return TRUE;
}

static void on_text_dialog_response(GtkDialog *dialog, gint response_id, gpointer user_data)
{
    (void)dialog;
    (void)response_id;
    DialogWaitCtx *ctx = (DialogWaitCtx *)user_data;
    if (ctx->loop && g_main_loop_is_running(ctx->loop)) {
        g_main_loop_quit(ctx->loop);
    }
}

static gboolean on_text_dialog_delete(GtkWidget *widget, GdkEvent *event, gpointer user_data)
{
    (void)widget;
    (void)event;
    DialogWaitCtx *ctx = (DialogWaitCtx *)user_data;
    if (ctx->loop && g_main_loop_is_running(ctx->loop)) {
        g_main_loop_quit(ctx->loop);
    }
    return TRUE;
}

static void show_text_dialog(GitMenu *self,
                             const char *title,
                             const char *content,
                             int width,
                             int height,
                             gboolean monospace)
{
    GtkWindow *parent = (self && self->m_ideWind) ? GTK_WINDOW(self->m_ideWind) : NULL;
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        title ? title : "",
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Close",
        GTK_RESPONSE_CLOSE,
        NULL
    );
    gtk_window_set_default_size(GTK_WINDOW(dlg), width, height);

    GtkWidget *content_area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_box_set_spacing(GTK_BOX(content_area), 6);
    gtk_container_set_border_width(GTK_CONTAINER(content_area), 8);

    GtkWidget *scrolled = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
                                   GTK_POLICY_AUTOMATIC,
                                   GTK_POLICY_AUTOMATIC);
    gtk_widget_set_hexpand(scrolled, TRUE);
    gtk_widget_set_vexpand(scrolled, TRUE);

    GtkWidget *text_view = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(text_view), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(text_view), FALSE);

    if (monospace) {
        GtkCssProvider *provider = gtk_css_provider_new();
        gtk_css_provider_load_from_data(provider,
            "textview { font-family: monospace; font-size: 10pt; }",
            -1, NULL);
        GtkStyleContext *style_ctx = gtk_widget_get_style_context(text_view);
        gtk_style_context_add_provider(style_ctx,
                                       GTK_STYLE_PROVIDER(provider),
                                       GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        g_object_unref(provider);
    }

    GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));
    gtk_text_buffer_set_text(buf, content ? content : "", -1);

    gtk_container_add(GTK_CONTAINER(scrolled), text_view);
    gtk_box_pack_start(GTK_BOX(content_area), scrolled, TRUE, TRUE, 0);

    DialogWaitCtx ctx;
    ctx.loop = g_main_loop_new(NULL, FALSE);

    g_signal_connect(dlg, "response", G_CALLBACK(on_text_dialog_response), &ctx);
    g_signal_connect(dlg, "delete-event", G_CALLBACK(on_text_dialog_delete), &ctx);

    gtk_widget_show_all(dlg);
    g_main_loop_run(ctx.loop);
    g_main_loop_unref(ctx.loop);
    gtk_widget_destroy(dlg);
}

static char *select_directory_dialog(GitMenu *self, const char *title)
{
    GtkWindow *parent = (self && self->m_ideWind) ? GTK_WINDOW(self->m_ideWind) : NULL;
    GtkWidget *chooser = gtk_file_chooser_dialog_new(
        title ? title : "Select Directory",
        parent,
        GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
        "_Cancel", GTK_RESPONSE_CANCEL,
        "_Select", GTK_RESPONSE_ACCEPT,
        NULL
    );

    DialogWaitCtx ctx;
    ctx.loop = g_main_loop_new(NULL, FALSE);
    g_signal_connect(chooser, "response", G_CALLBACK(on_text_dialog_response), &ctx);
    g_signal_connect(chooser, "delete-event", G_CALLBACK(on_text_dialog_delete), &ctx);

    gtk_widget_show_all(chooser);
    g_main_loop_run(ctx.loop);

    char *folder = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));
    g_main_loop_unref(ctx.loop);
    gtk_widget_destroy(chooser);

    return folder;
}

static gboolean ensure_repo_open(GitMenu *self)
{
    if (!self || !self->m_git || !GitManager_isOpen(self->m_git)) {
        GitMenu_showError(self, "Error", "Repository not open");
        return FALSE;
    }
    return TRUE;
}

/* регистрируем меню */
__attribute__((constructor))
static void register_git_menu_constructor(void)
{
    MenuFactory_registerMenu(MenuFactory_instance(), "7", (MenuCreatorFunc)GitMenu_new);
}

static GtkWidget *make_sub_menu(GtkWidget *parent_shell, const char *label)
{
    GtkWidget *item = gtk_menu_item_new_with_label(label);
    GtkWidget *sub = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(item), sub);
    gtk_menu_shell_append(GTK_MENU_SHELL(parent_shell), item);
    return sub;
}

static GtkWidget *append_action_item(GitMenu *self, GtkWidget *menu_shell, const char *label)
{
    GtkWidget *item = gtk_menu_item_new_with_label(label);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_shell), item);
    g_signal_connect(item, "activate", G_CALLBACK(on_simple_activate), self);
    return item;
}

GitMenu *GitMenu_new(void)
{
    GitMenu *self = calloc(1, sizeof(GitMenu));
    if (!self) {
        return NULL;
    }

    self->root_item = gtk_menu_item_new_with_label("Git");
    self->menu_shell = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(self->root_item), self->menu_shell);
    g_signal_connect(self->root_item, "destroy", G_CALLBACK(on_root_item_destroy), self);

    /* Ветки */
    GtkWidget *branchMenu = make_sub_menu(self->menu_shell, "Branches");
    self->checkoutBranch = append_action_item(self, branchMenu, "Checkout Branch");
    self->createBranch = append_action_item(self, branchMenu, "Create Branch");
    self->deleteBranch = append_action_item(self, branchMenu, "Delete Branch");
    self->renameBranch = append_action_item(self, branchMenu, "Rename Branch");
    gtk_menu_shell_append(GTK_MENU_SHELL(branchMenu), gtk_separator_menu_item_new());
    self->listBranches = append_action_item(self, branchMenu, "List Branches");

    /* Коммиты */
    GtkWidget *commitMenu = make_sub_menu(self->menu_shell, "Commits");
    self->createCommit = append_action_item(self, commitMenu, "Create Commit");
    self->showHistory = append_action_item(self, commitMenu, "Commit History");
    gtk_menu_shell_append(GTK_MENU_SHELL(commitMenu), gtk_separator_menu_item_new());
    self->checkoutCommit = append_action_item(self, commitMenu, "Checkout Commit");
    self->resetHard = append_action_item(self, commitMenu, "Reset (hard)");
    self->resetMixed = append_action_item(self, commitMenu, "Reset (mixed)");
    self->revertCommit = append_action_item(self, commitMenu, "Revert Commit");
    gtk_menu_shell_append(GTK_MENU_SHELL(commitMenu), gtk_separator_menu_item_new());
    self->amendCommit = append_action_item(self, commitMenu, "Amend Commit");

    /* Синхронизация */
    GtkWidget *syncMenu = make_sub_menu(self->menu_shell, "Sync");
    self->push = append_action_item(self, syncMenu, "Push");
    self->pull = append_action_item(self, syncMenu, "Pull");
    self->fetch = append_action_item(self, syncMenu, "Fetch");

    /* Слияние */
    GtkWidget *mergeMenu = make_sub_menu(self->menu_shell, "Merge");
    self->mergeBranch = append_action_item(self, mergeMenu, "Merge Branch");
    self->showConflicts = append_action_item(self, mergeMenu, "Show Conflicts");

    /* Индексация */
    GtkWidget *stagingMenu = make_sub_menu(self->menu_shell, "Staging");
    self->stageFile = append_action_item(self, stagingMenu, "Stage File");
    self->unstageFile = append_action_item(self, stagingMenu, "Unstage File");
    gtk_menu_shell_append(GTK_MENU_SHELL(stagingMenu), gtk_separator_menu_item_new());
    self->showDiff = append_action_item(self, stagingMenu, "Show Diff");
    self->showStagedDiff = append_action_item(self, stagingMenu, "Show Staged Diff");

    /* Репозиторий */
    GtkWidget *repoMenu = make_sub_menu(self->menu_shell, "Repository");
    self->cloneRepo = append_action_item(self, repoMenu, "Clone Repository");
    self->initRepo = append_action_item(self, repoMenu, "Init Repository");
    self->openRepo = append_action_item(self, repoMenu, "Open Repository");

    /* Дополнительно */
    GtkWidget *extraMenu = make_sub_menu(self->menu_shell, "Extra");
    self->showStatus = append_action_item(self, extraMenu, "Status");
    gtk_menu_shell_append(GTK_MENU_SHELL(extraMenu), gtk_separator_menu_item_new());
    self->stashSave = append_action_item(self, extraMenu, "Save Stash");
    self->stashApply = append_action_item(self, extraMenu, "Apply Stash");
    self->stashDrop = append_action_item(self, extraMenu, "Delete Stash");
    self->stashList = append_action_item(self, extraMenu, "Stash List");
    gtk_menu_shell_append(GTK_MENU_SHELL(extraMenu), gtk_separator_menu_item_new());
    self->showLogGraph = append_action_item(self, extraMenu, "Log Graph");

    gtk_menu_shell_append(GTK_MENU_SHELL(self->menu_shell), gtk_separator_menu_item_new());
    self->toggleBlame = gtk_check_menu_item_new_with_label("Inline Git Blame");
    gtk_menu_shell_append(GTK_MENU_SHELL(self->menu_shell), self->toggleBlame);

    return self;
}

void GitMenu_free(GitMenu *self)
{
    if (!self) {
        return;
    }

    self->destroyed = true;

    if (self->repo_watch_timer_id != 0) {
        g_source_remove(self->repo_watch_timer_id);
        self->repo_watch_timer_id = 0;
    }

    disconnect_signal_safe(self->toggleBlame, &self->blame_toggle_handler_id);
    disconnect_signal_safe(self->m_ideWind, &self->window_blame_signal_id);
    disconnect_signal_safe(self->m_git, &self->repo_changed_signal_id);

    if (self->root_item && GTK_IS_WIDGET(self->root_item)) {
        gtk_widget_destroy(self->root_item);
        self->root_item = NULL;
    }

    if (self->m_git) {
        GitManager_free(self->m_git);
        self->m_git = NULL;
    }

    free(self);
}

void GitMenu_setupConnections(GitMenu *self, IDEWindow *ideWind)
{
    if (!self || self->destroyed || !ideWind) {
        return;
    }

    if (self->repo_watch_timer_id != 0) {
        g_source_remove(self->repo_watch_timer_id);
        self->repo_watch_timer_id = 0;
    }
    disconnect_signal_safe(self->toggleBlame, &self->blame_toggle_handler_id);
    disconnect_signal_safe(self->m_ideWind, &self->window_blame_signal_id);
    disconnect_signal_safe(self->m_git, &self->repo_changed_signal_id);

    /* создаём менеджер и запоминаем окно */
    if (!self->m_git) {
        self->m_git = GitManager_new();
    }
    self->m_ideWind = ideWind;

    /* автообнаружение репозитория у открытой папки проекта */
    const char *projectPath = IDEWindow_getProjectPath(ideWind);
    if (projectPath && projectPath[0] != '\0') {
        char *repoPath = GitManager_findGitRepositoryRoot(projectPath);
        if (repoPath && repoPath[0] != '\0') {
            GitManager_open(self->m_git, repoPath);
        }
        free(repoPath);
    }

    /* проверяем путь раз в 2 секунды */
    self->repo_watch_timer_id = g_timeout_add(2000, on_repo_watch_source, self);

    self->blame_toggle_handler_id = g_signal_connect(
        self->toggleBlame, "toggled", G_CALLBACK(on_toggle_blame_toggled), self
    );
    self->window_blame_signal_id = g_signal_connect(
        ideWind, "git-blame-enabled-changed", G_CALLBACK(on_window_blame_changed), self
    );

    g_idle_add(on_idle_sync_blame, self);

    if (self->m_git) {
        self->repo_changed_signal_id = g_signal_connect(
            self->m_git, "repository-changed", G_CALLBACK(on_git_repository_changed), self
        );
    }
}

/* Вспомогательные методы */

void GitMenu_showError(GitMenu *self, const char *title, const char *message)
{
    GtkWindow *parent = (self && self->m_ideWind) ? GTK_WINDOW(self->m_ideWind) : NULL;
    GtkWidget *dlg = gtk_message_dialog_new(
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_WARNING,
        GTK_BUTTONS_OK,
        "%s",
        message ? message : ""
    );
    if (title) {
        gtk_window_set_title(GTK_WINDOW(dlg), title);
    }
    DialogWaitCtx ctx;
    ctx.loop = g_main_loop_new(NULL, FALSE);
    g_signal_connect(dlg, "response", G_CALLBACK(on_text_dialog_response), &ctx);
    g_signal_connect(dlg, "delete-event", G_CALLBACK(on_text_dialog_delete), &ctx);
    gtk_widget_show_all(dlg);
    g_main_loop_run(ctx.loop);
    g_main_loop_unref(ctx.loop);
    gtk_widget_destroy(dlg);
}

void GitMenu_showInfo(GitMenu *self, const char *title, const char *message)
{
    GtkWindow *parent = (self && self->m_ideWind) ? GTK_WINDOW(self->m_ideWind) : NULL;
    GtkWidget *dlg = gtk_message_dialog_new(
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_INFO,
        GTK_BUTTONS_OK,
        "%s",
        message ? message : ""
    );
    if (title) {
        gtk_window_set_title(GTK_WINDOW(dlg), title);
    }
    DialogWaitCtx ctx;
    ctx.loop = g_main_loop_new(NULL, FALSE);
    g_signal_connect(dlg, "response", G_CALLBACK(on_text_dialog_response), &ctx);
    g_signal_connect(dlg, "delete-event", G_CALLBACK(on_text_dialog_delete), &ctx);
    gtk_widget_show_all(dlg);
    g_main_loop_run(ctx.loop);
    g_main_loop_unref(ctx.loop);
    gtk_widget_destroy(dlg);
}

char *GitMenu_inputDialog(GitMenu *self, const char *title, const char *label)
{
    GtkWindow *parent = (self && self->m_ideWind) ? GTK_WINDOW(self->m_ideWind) : NULL;
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        title ? title : "",
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Cancel", GTK_RESPONSE_CANCEL,
        "_OK", GTK_RESPONSE_ACCEPT,
        NULL
    );

    GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_box_set_spacing(GTK_BOX(area), 6);
    gtk_container_set_border_width(GTK_CONTAINER(area), 10);

    GtkWidget *lbl = gtk_label_new(label ? label : "");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_box_pack_start(GTK_BOX(area), lbl, FALSE, FALSE, 0);

    GtkWidget *entry = gtk_entry_new();
    gtk_box_pack_start(GTK_BOX(area), entry, FALSE, FALSE, 0);
    g_object_set_data(G_OBJECT(dlg), "input-entry", entry);

    InputModalCtx ctx;
    ctx.result = NULL;
    ctx.accepted = FALSE;
    ctx.loop = g_main_loop_new(NULL, FALSE);

    g_signal_connect(entry, "activate", G_CALLBACK(on_input_entry_activate), dlg);
    g_signal_connect(dlg, "response", G_CALLBACK(on_input_dialog_response), &ctx);
    g_signal_connect(dlg, "delete-event", G_CALLBACK(on_input_dialog_delete), &ctx);

    gtk_widget_show_all(dlg);
    gtk_widget_grab_focus(entry);
    g_main_loop_run(ctx.loop);
    g_main_loop_unref(ctx.loop);
    gtk_widget_destroy(dlg);

    if (!ctx.accepted) {
        g_free(ctx.result);
        return NULL;
    }
    return ctx.result;
}

/* Ветки */

void GitMenu_onCheckoutBranch(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *branch = GitMenu_inputDialog(self, "Checkout Branch", "Enter branch name:");
    if (!branch || branch[0] == '\0') {
        g_free(branch);
        return;
    }

    if (GitManager_checkoutBranch(self->m_git, branch)) {
        char *msg = g_strdup_printf("Переключились на ветку: %s", branch);
        GitMenu_showInfo(self, "Success", msg);
        g_free(msg);
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(branch);
}

void GitMenu_onCreateBranch(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *branch = GitMenu_inputDialog(self, "Create Branch", "Enter new branch name:");
    if (!branch || branch[0] == '\0') {
        g_free(branch);
        return;
    }

    if (GitManager_createBranch(self->m_git, branch)) {
        char *msg = g_strdup_printf("Branch created: %s", branch);
        GitMenu_showInfo(self, "Success", msg);
        g_free(msg);
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(branch);
}

void GitMenu_onDeleteBranch(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *branch = GitMenu_inputDialog(self, "Delete Branch", "Enter branch name to delete:");
    if (!branch || branch[0] == '\0') {
        g_free(branch);
        return;
    }

    if (GitManager_deleteBranch(self->m_git, branch)) {
        char *msg = g_strdup_printf("Удалена ветка: %s", branch);
        GitMenu_showInfo(self, "Success", msg);
        g_free(msg);
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(branch);
}

void GitMenu_onRenameBranch(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *oldName = GitMenu_inputDialog(self, "Rename Branch", "Current branch name:");
    if (!oldName || oldName[0] == '\0') {
        g_free(oldName);
        return;
    }

    char *newName = GitMenu_inputDialog(self, "Rename Branch", "New branch name:");
    if (!newName || newName[0] == '\0') {
        g_free(oldName);
        g_free(newName);
        return;
    }

    if (GitManager_renameBranch(self->m_git, oldName, newName)) {
        char *msg = g_strdup_printf("Ветка переименована: %s -> %s", oldName, newName);
        GitMenu_showInfo(self, "Success", msg);
        g_free(msg);
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(oldName);
    g_free(newName);
}

void GitMenu_onListBranches(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    size_t count = 0;
    char **branches = GitManager_branches(self->m_git, &count);
    char *current = GitManager_currentBranch(self->m_git);

    GString *buf = g_string_new("");
    for (size_t i = 0; i < count; i++) {
        if (!branches[i]) {
            continue;
        }
        if (current && strcmp(branches[i], current) == 0) {
            g_string_append_printf(buf, "* %s (current)\n", branches[i]);
        } else {
            g_string_append_printf(buf, "  %s\n", branches[i]);
        }
    }

    GitMenu_showInfo(self, "Branches", buf->str);
    g_string_free(buf, TRUE);

    if (branches) {
        for (size_t i = 0; i < count; i++) {
            free(branches[i]);
        }
        free(branches);
    }
    free(current);
}

/* Коммиты */

void GitMenu_onCreateCommit(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *message = GitMenu_inputDialog(self, "Create Commit", "Enter commit message:");
    if (!message || message[0] == '\0') {
        g_free(message);
        return;
    }

    if (GitManager_createCommit(self->m_git, message)) {
        GitMenu_showInfo(self, "Success", "Commit created");
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(message);
}

void GitMenu_onShowHistory(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    size_t count = 0;
    char **history = GitManager_commitHistory(self->m_git, 30, &count);
    if (!history || count == 0) {
        free(history);
        GitMenu_showInfo(self, "History", "No commits");
        return;
    }

    GString *buf = g_string_new("");
    for (size_t i = 0; i < count; i++) {
        const char *oid = history[i];
        if (!oid) {
            continue;
        }
        char *msg = GitManager_commitMessage(self->m_git, oid);
        char *author = GitManager_commitAuthor(self->m_git, oid);

        char short_oid[8];
        snprintf(short_oid, sizeof(short_oid), "%.7s", oid);

        char short_msg[61];
        snprintf(short_msg, sizeof(short_msg), "%.60s", msg ? msg : "");

        g_string_append_printf(buf, "%s | %s | %s\n",
                               short_oid,
                               author ? author : "",
                               short_msg);
        free(msg);
        free(author);
    }

    /* показываем в диалоге */
    show_text_dialog(self, "Commit History", buf->str, 700, 500, FALSE);
    g_string_free(buf, TRUE);

    for (size_t i = 0; i < count; i++) {
        free(history[i]);
    }
    free(history);
}

void GitMenu_onCheckoutCommit(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *oid = GitMenu_inputDialog(self, "Checkout Commit", "Enter commit hash:");
    if (!oid || oid[0] == '\0') {
        g_free(oid);
        return;
    }

    if (GitManager_checkoutCommit(self->m_git, oid)) {
        char *msg = g_strdup_printf("Переключились на коммит: %s", oid);
        GitMenu_showInfo(self, "Success", msg);
        g_free(msg);
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(oid);
}

void GitMenu_onRepoWatchTimeout(GitMenu *self)
{
    if (!self || self->destroyed || !self->m_ideWind || !self->m_git) {
        return;
    }

    const char *projectPath = IDEWindow_getProjectPath(self->m_ideWind);
    if (!projectPath || projectPath[0] == '\0') {
        return;
    }

    bool currentlyOpen = GitManager_isOpen(self->m_git);
    char *repoPath = GitManager_findGitRepositoryRoot(projectPath);
    bool hasRepo = (repoPath && repoPath[0] != '\0');

    if (!currentlyOpen && hasRepo) {
        GitManager_open(self->m_git, repoPath);
    } else if (currentlyOpen && !hasRepo) {
        GitManager_close(self->m_git);
    }

    free(repoPath);
}

void GitMenu_onResetHard(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    GtkWindow *parent = self->m_ideWind ? GTK_WINDOW(self->m_ideWind) : NULL;
    GtkWidget *dlg = gtk_message_dialog_new(
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_QUESTION,
        GTK_BUTTONS_YES_NO,
        "This will delete all uncommitted changes. Continue?"
    );
    gtk_window_set_title(GTK_WINDOW(dlg), "Reset (hard)");

    ConfirmCtx ctx;
    ctx.confirmed = FALSE;
    ctx.loop = g_main_loop_new(NULL, FALSE);

    g_signal_connect(dlg, "response", G_CALLBACK(on_confirm_response), &ctx);
    g_signal_connect(dlg, "delete-event", G_CALLBACK(on_confirm_delete), &ctx);

    gtk_widget_show_all(dlg);
    g_main_loop_run(ctx.loop);
    g_main_loop_unref(ctx.loop);
    gtk_widget_destroy(dlg);

    if (!ctx.confirmed) {
        return;
    }

    char *oid = GitMenu_inputDialog(self, "Reset (hard)", "Enter commit hash to reset:");
    if (!oid || oid[0] == '\0') {
        g_free(oid);
        return;
    }

    if (GitManager_resetHard(self->m_git, oid)) {
        GitMenu_showInfo(self, "Success", "Reset completed");
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(oid);
}

void GitMenu_onResetMixed(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *oid = GitMenu_inputDialog(self, "Reset (mixed)", "Enter commit hash to reset:");
    if (!oid || oid[0] == '\0') {
        g_free(oid);
        return;
    }

    if (GitManager_resetMixed(self->m_git, oid)) {
        GitMenu_showInfo(self, "Success", "Reset completed");
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(oid);
}

void GitMenu_onRevertCommit(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *oid = GitMenu_inputDialog(self, "Revert Commit", "Enter commit hash to revert:");
    if (!oid || oid[0] == '\0') {
        g_free(oid);
        return;
    }

    if (GitManager_revertCommit(self->m_git, oid)) {
        GitMenu_showInfo(self, "Success", "Commit reverted");
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(oid);
}

void GitMenu_onAmendCommit(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *message = GitMenu_inputDialog(self, "Amend Commit", "New message:");
    if (!message || message[0] == '\0') {
        g_free(message);
        return;
    }

    if (GitManager_amendCommit(self->m_git, message)) {
        GitMenu_showInfo(self, "Success", "Last commit amended");
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(message);
}

/* Синхронизация */

void GitMenu_onPush(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    if (GitManager_push(self->m_git)) {
        GitMenu_showInfo(self, "Success", "Changes pushed");
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
}

void GitMenu_onPull(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    if (GitManager_pull(self->m_git)) {
        GitMenu_showInfo(self, "Success", "Changes pulled");
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
}

void GitMenu_onFetch(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    if (GitManager_fetch(self->m_git)) {
        GitMenu_showInfo(self, "Success", "Changes fetched");
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
}

/* Слияние */

void GitMenu_onMergeBranch(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *branch = GitMenu_inputDialog(self, "Merge", "Enter branch name to merge:");
    if (!branch || branch[0] == '\0') {
        g_free(branch);
        return;
    }

    if (GitManager_merge(self->m_git, branch)) {
        if (GitManager_hasConflicts(self->m_git)) {
            GitMenu_showError(self, "Conflicts", "Conflicts detected. Resolve them and make a commit.");
        } else {
            GitMenu_showInfo(self, "Success", "Merge completed");
        }
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(branch);
}

void GitMenu_onShowConflicts(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    size_t count = 0;
    char **conflicts = GitManager_conflictFiles(self->m_git, &count);
    if (!conflicts || count == 0) {
        free(conflicts);
        GitMenu_showInfo(self, "Conflicts", "No conflicts");
    } else {
        GString *buf = g_string_new("");
        for (size_t i = 0; i < count; i++) {
            if (!conflicts[i]) {
                continue;
            }
            if (i > 0 && buf->len > 0) {
                g_string_append_c(buf, '\n');
            }
            g_string_append(buf, conflicts[i]);
            free(conflicts[i]);
        }
        free(conflicts);
        GitMenu_showInfo(self, "Conflict files", buf->str);
        g_string_free(buf, TRUE);
    }
}

/* Индексация */

void GitMenu_onStageFile(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *file = GitMenu_inputDialog(self, "Stage File", "Enter file path (relative to repo root):");
    if (!file || file[0] == '\0') {
        g_free(file);
        return;
    }

    if (GitManager_stageFile(self->m_git, file)) {
        char *msg = g_strdup_printf("Файл добавлен в индекс: %s", file);
        GitMenu_showInfo(self, "Success", msg);
        g_free(msg);
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(file);
}

void GitMenu_onUnstageFile(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *file = GitMenu_inputDialog(self, "Unstage File", "Enter file path:");
    if (!file || file[0] == '\0') {
        g_free(file);
        return;
    }

    if (GitManager_unstageFile(self->m_git, file)) {
        char *msg = g_strdup_printf("Файл убран из индекса: %s", file);
        GitMenu_showInfo(self, "Success", msg);
        g_free(msg);
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(file);
}

void GitMenu_onShowDiff(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *file = GitMenu_inputDialog(self, "Show Diff", "Enter file path:");
    if (!file || file[0] == '\0') {
        g_free(file);
        return;
    }

    char *diff = GitManager_fileDiff(self->m_git, file);
    if (!diff || diff[0] == '\0') {
        free(diff);
        free(file);
        GitMenu_showInfo(self, "Diff", "No changes");
        return;
    }

    char *title = g_strdup_printf("Diff: %s", file);
    show_text_dialog(self, title, diff, 700, 500, FALSE);
    g_free(title);
    free(diff);
    g_free(file);
}

void GitMenu_onShowStagedDiff(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *diff = GitManager_stagedDiff(self->m_git);
    if (!diff || diff[0] == '\0') {
        free(diff);
        GitMenu_showInfo(self, "Staged Diff", "No staged changes");
        return;
    }

    show_text_dialog(self, "Staged Diff", diff, 700, 500, FALSE);
    free(diff);
}

/* Репозиторий */

void GitMenu_onCloneRepo(GitMenu *self)
{
    if (!self || self->destroyed) {
        return;
    }
    if (!self->m_git) {
        self->m_git = GitManager_new();
    }

    char *url = GitMenu_inputDialog(self, "Clone Repository", "Repository URL:");
    if (!url || url[0] == '\0') {
        g_free(url);
        return;
    }

    char *path = select_directory_dialog(self, "Select folder to clone into");
    if (!path || path[0] == '\0') {
        g_free(path);
        g_free(url);
        return;
    }

    if (GitManager_clone(self->m_git, url, path)) {
        char *msg = g_strdup_printf("Репозиторий клонирован в: %s", path);
        GitMenu_showInfo(self, "Success", msg);
        g_free(msg);
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }

    g_free(path);
    g_free(url);
}

void GitMenu_onInitRepo(GitMenu *self)
{
    if (!self || self->destroyed) {
        return;
    }
    if (!self->m_git) {
        self->m_git = GitManager_new();
    }

    char *path = select_directory_dialog(self, "Select folder to initialize");
    if (!path || path[0] == '\0') {
        g_free(path);
        return;
    }

    if (GitManager_init(self->m_git, path)) {
        char *msg = g_strdup_printf("Репозиторий инициализирован в: %s", path);
        GitMenu_showInfo(self, "Success", msg);
        g_free(msg);
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }

    g_free(path);
}

void GitMenu_onOpenRepo(GitMenu *self)
{
    if (!self || self->destroyed) {
        return;
    }
    if (!self->m_git) {
        self->m_git = GitManager_new();
    }

    /* пользователь сам выбирает папку с репозиторием */
    char *path = select_directory_dialog(self, "Select repository folder");
    if (!path || path[0] == '\0') {
        g_free(path);
        return;
    }

    if (GitManager_open(self->m_git, path)) {
        char *msg = g_strdup_printf("Репозиторий открыт: %s", path);
        GitMenu_showInfo(self, "Success", msg);
        g_free(msg);
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }

    g_free(path);
}

/* Дополнительно */

void GitMenu_onShowStatus(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *status = GitManager_status(self->m_git);
    if (!status || status[0] == '\0') {
        free(status);
        GitMenu_showInfo(self, "Status", "No changes");
        return;
    }

    show_text_dialog(self, "Repository status", status, 600, 400, FALSE);
    free(status);
}

void GitMenu_onStashSave(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *message = GitMenu_inputDialog(self, "Save Stash", "Message (optional):");

    if (GitManager_stashSave(self->m_git, message ? message : "")) {
        GitMenu_showInfo(self, "Success", "Changes saved to stash");
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
    g_free(message);
}

void GitMenu_onStashApply(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *indexStr = GitMenu_inputDialog(self, "Apply Stash", "Stash index (0 - latest):");
    int index = indexStr ? atoi(indexStr) : 0;
    g_free(indexStr);

    if (GitManager_stashApply(self->m_git, index)) {
        GitMenu_showInfo(self, "Success", "Stash applied");
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
}

void GitMenu_onStashDrop(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *indexStr = GitMenu_inputDialog(self, "Delete Stash", "Stash index (0 - latest):");
    int index = indexStr ? atoi(indexStr) : 0;
    g_free(indexStr);

    if (GitManager_stashDrop(self->m_git, index)) {
        GitMenu_showInfo(self, "Success", "Stash deleted");
    } else {
        GitMenu_showError(self, "Error", GitManager_lastError(self->m_git));
    }
}

void GitMenu_onStashList(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    size_t count = 0;
    char **stashes = GitManager_stashList(self->m_git, &count);
    if (!stashes || count == 0) {
        free(stashes);
        GitMenu_showInfo(self, "Stash list", "No stash saved");
        return;
    }

    GString *buf = g_string_new("");
    for (size_t i = 0; i < count; i++) {
        g_string_append_printf(buf, "%zu: %s\n", i, stashes[i] ? stashes[i] : "");
        free(stashes[i]);
    }
    free(stashes);

    GitMenu_showInfo(self, "Stash list", buf->str);
    g_string_free(buf, TRUE);
}

void GitMenu_onShowLogGraph(GitMenu *self)
{
    if (!ensure_repo_open(self)) {
        return;
    }

    char *log = GitManager_logGraph(self->m_git, 50);
    if (!log || log[0] == '\0') {
        free(log);
        GitMenu_showInfo(self, "Log", "No commits");
        return;
    }

    show_text_dialog(self, "Log Graph", log, 800, 600, TRUE);
    free(log);
}
