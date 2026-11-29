#pragma once

#include "blamelineinfo.h"
#include <stddef.h>

typedef struct GitRepository GitRepository;

typedef struct {
    char **items;
    size_t count;
    size_t cap;
} GmStrList;

typedef struct {
    void (*onRepositoryChanged)(void *user_data);
} GitManagerCallbacks;

/**
 * @brief Wrapper structure over libgit2 for all git operations
 * All methods return 1 on success and 0 on error.
 * Error text can be obtained via git_manager_last_error().
 */
typedef struct GitManager {
    GitRepository *m_repository;
    GitManagerCallbacks m_cbs;
    void *m_userData;
} GitManager;

void git_manager_str_list_init(GmStrList *list);
void git_manager_str_list_free(GmStrList *list);
int git_manager_str_list_push(GmStrList *list, const char *str);
void git_manager_blame_list_free(BlameLineInfo *lines, size_t count);

void git_manager_init(GitManager *mgr, void *user_data);
void git_manager_destroy(GitManager *mgr);
void git_manager_set_callbacks(GitManager *mgr,
                               const GitManagerCallbacks *cbs,
                               void *user_data);

/** @brief Open repository at path */
int git_manager_open(GitManager *mgr, const char *repoPath);

/** @brief Close current repository */
void git_manager_close(GitManager *mgr);

/** @brief Check if repository is open */
int git_manager_is_open(const GitManager *mgr);

/** @brief Get last error */
const char *git_manager_last_error(const GitManager *mgr);

/** @brief Get repository path */
const char *git_manager_repo_path(const GitManager *mgr);

/* Branches */

/** @brief Get list of all branches */
GmStrList git_manager_branches(const GitManager *mgr);

/** @brief Get current branch */
char *git_manager_current_branch(const GitManager *mgr);

/** @brief Checkout branch */
int git_manager_checkout_branch(GitManager *mgr, const char *branchName);

/** @brief Create new branch */
int git_manager_create_branch(GitManager *mgr, const char *branchName);

/** @brief Delete branch */
int git_manager_delete_branch(GitManager *mgr, const char *branchName);

/** @brief Rename branch */
int git_manager_rename_branch(GitManager *mgr, const char *oldName, const char *newName);

/* Commits */

/** @brief Create commit */
int git_manager_create_commit(GitManager *mgr, const char *message);

/** @brief Get commit history (returns OIDs as hex strings) */
GmStrList git_manager_commit_history(const GitManager *mgr, int count);

/** @brief Get commit message by OID */
char *git_manager_commit_message(const GitManager *mgr, const char *oid);

/** @brief Get commit author by OID */
char *git_manager_commit_author(const GitManager *mgr, const char *oid);

/** @brief Checkout commit (detached HEAD) */
int git_manager_checkout_commit(GitManager *mgr, const char *oid);

/** @brief Reset commit (reset --hard) */
int git_manager_reset_hard(GitManager *mgr, const char *oid);

/** @brief Reset commit (reset --mixed) */
int git_manager_reset_mixed(GitManager *mgr, const char *oid);

/** @brief Revert commit */
int git_manager_revert_commit(GitManager *mgr, const char *oid);

/** @brief Amend last commit */
int git_manager_amend_commit(GitManager *mgr, const char *message);

/* Synchronization */

/** @brief Push changes */
int git_manager_push(GitManager *mgr, const char *remote, const char *branch);

/** @brief Pull changes */
int git_manager_pull(GitManager *mgr, const char *remote, const char *branch);

/** @brief Fetch changes */
int git_manager_fetch(GitManager *mgr, const char *remote);

/* Merge */

/** @brief Merge branch */
int git_manager_merge(GitManager *mgr, const char *branchName);

/** @brief Check if there are conflicts */
int git_manager_has_conflicts(const GitManager *mgr);

/** @brief Get list of conflict files */
GmStrList git_manager_conflict_files(const GitManager *mgr);

/* Staging */

/** @brief Stage file */
int git_manager_stage_file(GitManager *mgr, const char *filePath);

/** @brief Unstage file */
int git_manager_unstage_file(GitManager *mgr, const char *filePath);

/** @brief Get diff for file */
char *git_manager_file_diff(const GitManager *mgr, const char *filePath);

/** @brief Get diff for staged changes */
char *git_manager_staged_diff(const GitManager *mgr);

/* Repository */

/** @brief Clone repository */
int git_manager_clone(GitManager *mgr, const char *url, const char *path);

/** @brief Initialize repository */
int git_manager_init_repo(GitManager *mgr, const char *path);

/** @brief Find git repository root by searching upwards */
char *git_manager_find_git_repository_root(const char *path);

/* Blame */

/**
 * @brief Get blame for file
 * @param relativeFilePath Path relative to repository root
 * @param outCount Output count of blame entries
 * @return Allocated array of blame info for each line
 */
BlameLineInfo *git_manager_blame_file(const GitManager *mgr,
                                      const char *relativeFilePath,
                                      size_t *outCount);

/* Additional */

/** @brief Get repository status */
char *git_manager_status(const GitManager *mgr);

/** @brief Save stash */
int git_manager_stash_save(GitManager *mgr, const char *message);

/** @brief Apply stash */
int git_manager_stash_apply(GitManager *mgr, int index);

/** @brief Drop stash */
int git_manager_stash_drop(GitManager *mgr, int index);

/** @brief Get stash list */
GmStrList git_manager_stash_list(const GitManager *mgr);

/** @brief Get log with branch graph (text representation) */
char *git_manager_log_graph(const GitManager *mgr, int count);
