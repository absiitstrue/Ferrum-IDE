#ifndef FERRUM_GITMENU_H
#define FERRUM_GITMENU_H

#include <gtk/gtk.h>
#include <stdbool.h>

#include "ui/MenuBar/basemenu.h"
#include "core/git/gitmanager.h"

typedef struct _IDEWindow IDEWindow;

/**
 * @brief Git menu for repository operations
 *
 * Contains all Git operations: branches, commits, synchronization,
 * merge, staging, repository, and additional functions.
 */
typedef struct _GitMenu {
    BaseMenu base;

    /* Pointers to manager and IDE window */
    GitManager *m_git;
    IDEWindow *m_ideWind;
    GWeakRef ide_wind_weak;

    /* Submenus */
    GtkWidget *m_branchMenu;        /* Branches */
    GtkWidget *m_commitMenu;        /* Commits */
    GtkWidget *m_syncMenu;          /* Synchronization */
    GtkWidget *m_mergeMenu;         /* Merge */
    GtkWidget *m_stagingMenu;       /* Staging */
    GtkWidget *m_repoMenu;          /* Repository */
    GtkWidget *m_extraMenu;         /* Additional */

    /* Branch actions */
    GtkWidget *m_checkoutBranch;
    GtkWidget *m_createBranch;
    GtkWidget *m_deleteBranch;
    GtkWidget *m_renameBranch;
    GtkWidget *m_listBranches;

    /* Commit actions */
    GtkWidget *m_createCommit;
    GtkWidget *m_showHistory;
    GtkWidget *m_checkoutCommit;
    GtkWidget *m_resetHard;
    GtkWidget *m_resetMixed;
    GtkWidget *m_revertCommit;
    GtkWidget *m_amendCommit;

    /* Synchronization actions */
    GtkWidget *m_push;
    GtkWidget *m_pull;
    GtkWidget *m_fetch;

    /* Merge actions */
    GtkWidget *m_mergeBranch;
    GtkWidget *m_showConflicts;

    /* Staging actions */
    GtkWidget *m_stageFile;
    GtkWidget *m_unstageFile;
    GtkWidget *m_showDiff;
    GtkWidget *m_showStagedDiff;

    /* Repository actions */
    GtkWidget *m_cloneRepo;
    GtkWidget *m_initRepo;
    GtkWidget *m_openRepo;

    /* Additional actions */
    GtkWidget *m_showStatus;
    GtkWidget *m_stashSave;
    GtkWidget *m_stashApply;
    GtkWidget *m_stashDrop;
    GtkWidget *m_stashList;
    GtkWidget *m_showLogGraph;
    GtkWidget *m_toggleBlame;

    /** @brief Timer source ID for automatic repository monitoring */
    guint m_repoWatchTimer;
    bool destroyed;
} GitMenu;

GitMenu *GitMenu_new(void);
void GitMenu_free(GitMenu *self);
void GitMenu_setupConnections(GitMenu *self, IDEWindow *ideWind);

/** @brief Show error message */
void GitMenu_showError(GitMenu *self, const char *title, const char *message);

/** @brief Show information message */
void GitMenu_showInfo(GitMenu *self, const char *title, const char *message);

/** @brief Request text input */
char *GitMenu_inputDialog(GitMenu *self, const char *title, const char *label);

/* Handlers for actions */
void GitMenu_onCheckoutBranch(GitMenu *self);
void GitMenu_onCreateBranch(GitMenu *self);
void GitMenu_onDeleteBranch(GitMenu *self);
void GitMenu_onRenameBranch(GitMenu *self);
void GitMenu_onListBranches(GitMenu *self);

void GitMenu_onCreateCommit(GitMenu *self);
void GitMenu_onShowHistory(GitMenu *self);
void GitMenu_onCheckoutCommit(GitMenu *self);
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

void GitMenu_onRepoWatchTimeout(GitMenu *self);

#endif /* FERRUM_GITMENU_H */
