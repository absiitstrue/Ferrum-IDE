#define _POSIX_C_SOURCE 200809L

#include "gitmanager.h"

#include "internal/gitblameengine.h"
#include "internal/gitbranchservice.h"
#include "internal/gitcommitservice.h"
#include "internal/gitindexservice.h"
#include "internal/gitmergeservice.h"
#include "internal/gitremoteservice.h"
#include "internal/gitrepository.h"
#include "internal/gitstashservice.h"

#include <stdlib.h>
#include <string.h>

static void gm_emit_repo_changed(GitManager *mgr) {
    if (!mgr) {
        return;
    }
    void (*cb)(void *) = mgr->m_cbs.onRepositoryChanged;
    void *ud = mgr->m_userData;
    if (cb) {
        cb(ud);
    }
}

void git_manager_str_list_init(GmStrList *list) {
    if (!list) {
        return;
    }
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

void git_manager_str_list_free(GmStrList *list) {
    if (!list) {
        return;
    }
    for (size_t i = 0; i < list->count; ++i) {
        free(list->items[i]);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

int git_manager_str_list_push(GmStrList *list, const char *str) {
    if (!list) {
        return 0;
    }
    if (list->count == list->cap) {
        size_t new_cap = list->cap ? list->cap * 2 : 8;
        char **p = (char **)realloc(list->items, new_cap * sizeof(char *));
        if (!p) {
            return 0;
        }
        list->items = p;
        list->cap = new_cap;
    }
    const char *src = str ? str : "";
    size_t len = strlen(src);
    char *copy = (char *)malloc(len + 1);
    if (!copy) {
        return 0;
    }
    memcpy(copy, src, len + 1);
    list->items[list->count++] = copy;
    return 1;
}

void git_manager_blame_list_free(BlameLineInfo *lines, size_t count) {
    if (!lines) {
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        blame_line_info_destroy(&lines[i]);
    }
    free(lines);
}

void git_manager_init(GitManager *mgr, void *user_data) {
    if (!mgr) {
        return;
    }
    memset(mgr, 0, sizeof(*mgr));
    mgr->m_userData = user_data;
    mgr->m_repository = (GitRepository *)malloc(sizeof(GitRepository));
    if (mgr->m_repository) {
        git_repo_init(mgr->m_repository);
    }
}

void git_manager_destroy(GitManager *mgr) {
    if (!mgr) {
        return;
    }
    if (mgr->m_repository) {
        git_repository_destroy(mgr->m_repository);
        free(mgr->m_repository);
        mgr->m_repository = NULL;
    }
    memset(&mgr->m_cbs, 0, sizeof(mgr->m_cbs));
    mgr->m_userData = NULL;
}

void git_manager_set_callbacks(GitManager *mgr,
                               const GitManagerCallbacks *cbs,
                               void *user_data) {
    if (!mgr) {
        return;
    }
    if (cbs) {
        mgr->m_cbs = *cbs;
    } else {
        memset(&mgr->m_cbs, 0, sizeof(mgr->m_cbs));
    }
    if (user_data) {
        mgr->m_userData = user_data;
    }
}

int git_manager_open(GitManager *mgr, const char *repoPath) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    return git_repo_open(mgr->m_repository, repoPath);
}

void git_manager_close(GitManager *mgr) {
    if (!mgr || !mgr->m_repository) {
        return;
    }
    git_repository_close(mgr->m_repository);
}

int git_manager_is_open(const GitManager *mgr) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    return git_repository_is_open(mgr->m_repository);
}

const char *git_manager_last_error(const GitManager *mgr) {
    if (!mgr || !mgr->m_repository) {
        return "";
    }
    return git_repository_last_error(mgr->m_repository);
}

const char *git_manager_repo_path(const GitManager *mgr) {
    if (!mgr || !mgr->m_repository) {
        return "";
    }
    return git_repo_path(mgr->m_repository);
}

// Ветки

GmStrList git_manager_branches(const GitManager *mgr) {
    GmStrList out;
    git_manager_str_list_init(&out);
    if (!mgr || !mgr->m_repository) {
        return out;
    }
    return git_branch_service_branches(mgr->m_repository);
}

char *git_manager_current_branch(const GitManager *mgr) {
    if (!mgr || !mgr->m_repository) {
        return NULL;
    }
    return git_branch_service_current_branch(mgr->m_repository);
}

int git_manager_checkout_branch(GitManager *mgr, const char *branchName) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_branch_service_checkout(mgr->m_repository, branchName);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_create_branch(GitManager *mgr, const char *branchName) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_branch_service_create(mgr->m_repository, branchName);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_delete_branch(GitManager *mgr, const char *branchName) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_branch_service_remove(mgr->m_repository, branchName);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_rename_branch(GitManager *mgr, const char *oldName, const char *newName) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_branch_service_rename(mgr->m_repository, oldName, newName);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

// Коммиты

int git_manager_create_commit(GitManager *mgr, const char *message) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_commit_service_create(mgr->m_repository, message);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

GmStrList git_manager_commit_history(const GitManager *mgr, int count) {
    GmStrList out;
    git_manager_str_list_init(&out);
    if (!mgr || !mgr->m_repository) {
        return out;
    }
    return git_commit_service_history(mgr->m_repository, count);
}

char *git_manager_commit_message(const GitManager *mgr, const char *oid) {
    if (!mgr || !mgr->m_repository) {
        return NULL;
    }
    return git_commit_service_message(mgr->m_repository, oid);
}

char *git_manager_commit_author(const GitManager *mgr, const char *oid) {
    if (!mgr || !mgr->m_repository) {
        return NULL;
    }
    return git_commit_service_author(mgr->m_repository, oid);
}

int git_manager_checkout_commit(GitManager *mgr, const char *oid) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_commit_service_checkout(mgr->m_repository, oid);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_reset_hard(GitManager *mgr, const char *oid) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_commit_service_reset_hard(mgr->m_repository, oid);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_reset_mixed(GitManager *mgr, const char *oid) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_commit_service_reset_mixed(mgr->m_repository, oid);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_revert_commit(GitManager *mgr, const char *oid) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_commit_service_revert(mgr->m_repository, oid);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_amend_commit(GitManager *mgr, const char *message) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_commit_service_amend(mgr->m_repository, message);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

// Синхронизация

int git_manager_push(GitManager *mgr, const char *remote, const char *branch) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    return git_remote_service_push(mgr->m_repository, remote, branch);
}

int git_manager_pull(GitManager *mgr, const char *remote, const char *branch) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_remote_service_pull(mgr->m_repository, remote, branch);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_fetch(GitManager *mgr, const char *remote) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    return git_remote_service_fetch(mgr->m_repository, remote);
}

// Слияние

int git_manager_merge(GitManager *mgr, const char *branchName) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_merge_service_merge(mgr->m_repository, branchName);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_has_conflicts(const GitManager *mgr) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    return git_index_service_has_conflicts(mgr->m_repository);
}

GmStrList git_manager_conflict_files(const GitManager *mgr) {
    GmStrList out;
    git_manager_str_list_init(&out);
    if (!mgr || !mgr->m_repository) {
        return out;
    }
    return git_index_service_conflict_files(mgr->m_repository);
}

// Индексация

int git_manager_stage_file(GitManager *mgr, const char *filePath) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_index_service_stage(mgr->m_repository, filePath);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_unstage_file(GitManager *mgr, const char *filePath) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_index_service_unstage(mgr->m_repository, filePath);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

char *git_manager_file_diff(const GitManager *mgr, const char *filePath) {
    if (!mgr || !mgr->m_repository) {
        return NULL;
    }
    return git_index_service_file_diff(mgr->m_repository, filePath);
}

char *git_manager_staged_diff(const GitManager *mgr) {
    if (!mgr || !mgr->m_repository) {
        return NULL;
    }
    return git_index_service_staged_diff(mgr->m_repository);
}

// Репозиторий

int git_manager_clone(GitManager *mgr, const char *url, const char *path) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_repository_clone(mgr->m_repository, url, path);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_init_repo(GitManager *mgr, const char *path) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_repository_init_repo(mgr->m_repository, path);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

char *git_manager_find_git_repository_root(const char *path) {
    return git_repository_discover_root(path);
}

BlameLineInfo *git_manager_blame_file(const GitManager *mgr,
                                      const char *relativeFilePath,
                                      size_t *outCount) {
    if (outCount) {
        *outCount = 0;
    }
    if (!mgr || !mgr->m_repository) {
        return NULL;
    }
    return git_blame_engine_blame_file(mgr->m_repository, relativeFilePath, outCount);
}

// Дополнительно

char *git_manager_status(const GitManager *mgr) {
    if (!mgr || !mgr->m_repository) {
        return NULL;
    }
    char *branch = git_manager_current_branch(mgr);
    char *st = git_index_service_status(mgr->m_repository, branch ? branch : "");
    free(branch);
    return st;
}

int git_manager_stash_save(GitManager *mgr, const char *message) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_stash_service_save(mgr->m_repository, message);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_stash_apply(GitManager *mgr, int index) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_stash_service_apply(mgr->m_repository, index);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

int git_manager_stash_drop(GitManager *mgr, int index) {
    if (!mgr || !mgr->m_repository) {
        return 0;
    }
    int success = git_stash_service_drop(mgr->m_repository, index);
    if (success) {
        gm_emit_repo_changed(mgr);
    }
    return success;
}

GmStrList git_manager_stash_list(const GitManager *mgr) {
    GmStrList out;
    git_manager_str_list_init(&out);
    if (!mgr || !mgr->m_repository) {
        return out;
    }
    return git_stash_service_list(mgr->m_repository);
}

char *git_manager_log_graph(const GitManager *mgr, int count) {
    if (!mgr || !mgr->m_repository) {
        return NULL;
    }
    return git_commit_service_graph(mgr->m_repository, count);
}
