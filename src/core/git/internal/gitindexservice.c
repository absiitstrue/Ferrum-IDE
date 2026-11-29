#define _POSIX_C_SOURCE 200809L

#include "gitindexservice.h"

#include "gitrepository.h"

#include <git2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *gis_tr(const char *text) {
    return text ? text : "";
}

static char *gis_strdup(const char *s, size_t len) {
    if (!s) {
        char *p = (char *)malloc(1);
        if (p) {
            p[0] = '\0';
        }
        return p;
    }
    char *p = (char *)malloc(len + 1);
    if (!p) {
        return NULL;
    }
    if (len > 0) {
        memcpy(p, s, len);
    }
    p[len] = '\0';
    return p;
}

static char *gis_diff_to_str(git_diff *diff) {
    git_buf buffer = GIT_BUF_INIT;
    const int error = git_diff_to_buf(&buffer, diff, GIT_DIFF_FORMAT_PATCH);
    git_diff_free(diff);
    if (error != 0) {
        git_buf_dispose(&buffer);
        return NULL;
    }

    char *result = gis_strdup(buffer.ptr ? buffer.ptr : "", buffer.size);
    git_buf_dispose(&buffer);
    return result;
}

static int gis_append_fmt(char **buf, size_t *len, size_t *cap, const char *fmt, const char *arg) {
    const char *safe_arg = arg ? arg : "";
    int needed = snprintf(NULL, 0, fmt, safe_arg);
    if (needed < 0) {
        return 0;
    }
    size_t req = (size_t)needed;
    if (*len + req + 1 > *cap) {
        size_t new_cap = *cap ? *cap : 256;
        while (*len + req + 1 > new_cap) {
            new_cap *= 2;
        }
        char *grown = (char *)realloc(*buf, new_cap);
        if (!grown) {
            return 0;
        }
        *buf = grown;
        *cap = new_cap;
    }
    snprintf(*buf + *len, req + 1, fmt, safe_arg);
    *len += req;
    return 1;
}

int git_index_service_has_conflicts(const GitRepository *repository) {
    if (!repository || !git_repository_is_open(repository)) {
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return 0;
    }

    git_index *index = NULL;
    if (git_repository_index(&index, repo_handle) != 0) {
        return 0;
    }

    const int result = git_index_has_conflicts(index) ? 1 : 0;
    git_index_free(index);
    return result;
}

GmStrList git_index_service_conflict_files(const GitRepository *repository) {
    GmStrList result;
    git_manager_str_list_init(&result);
    if (!repository || !git_repository_is_open(repository)) {
        return result;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return result;
    }

    git_index *index = NULL;
    if (git_repository_index(&index, repo_handle) != 0) {
        return result;
    }

    git_index_conflict_iterator *iterator = NULL;
    if (git_index_conflict_iterator_new(&iterator, index) != 0) {
        git_index_free(index);
        return result;
    }

    const git_index_entry *ancestor = NULL;
    const git_index_entry *ours = NULL;
    const git_index_entry *theirs = NULL;
    while (git_index_conflict_next(&ancestor, &ours, &theirs, iterator) == 0) {
        if (ours && ours->path) {
            git_manager_str_list_push(&result, ours->path);
        } else if (theirs && theirs->path) {
            git_manager_str_list_push(&result, theirs->path);
        }
    }

    git_index_conflict_iterator_free(iterator);
    git_index_free(index);
    return result;
}

int git_index_service_stage(GitRepository *repository, const char *filePath) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, gis_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gis_tr("Repository not open"));
        return 0;
    }

    git_index *index = NULL;
    if (git_repository_index(&index, repo_handle) != 0) {
        git_repository_set_error(repository, gis_tr("Failed to get index"));
        return 0;
    }

    int error = git_index_add_bypath(index, filePath ? filePath : "");
    if (error == 0) {
        error = git_index_write(index);
    }
    git_index_free(index);

    if (error != 0) {
        const git_error *gitError = git_error_last();
        git_repository_set_error(repository,
                                 (gitError && gitError->message)
                                     ? gitError->message
                                     : gis_tr("Failed to add file"));
        return 0;
    }

    git_repository_clear_error(repository);
    return 1;
}

int git_index_service_unstage(GitRepository *repository, const char *filePath) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, gis_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gis_tr("Repository not open"));
        return 0;
    }

    git_index *index = NULL;
    if (git_repository_index(&index, repo_handle) != 0) {
        git_repository_set_error(repository, gis_tr("Failed to get index"));
        return 0;
    }

    int error = git_index_remove_bypath(index, filePath ? filePath : "");
    if (error == 0) {
        error = git_index_write(index);
    }
    git_index_free(index);

    if (error != 0) {
        const git_error *gitError = git_error_last();
        git_repository_set_error(repository,
                                 (gitError && gitError->message)
                                     ? gitError->message
                                     : gis_tr("Failed to remove file from index"));
        return 0;
    }

    git_repository_clear_error(repository);
    return 1;
}

char *git_index_service_file_diff(const GitRepository *repository, const char *filePath) {
    if (!repository || !git_repository_is_open(repository)) {
        return NULL;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return NULL;
    }

    git_diff_options options = GIT_DIFF_OPTIONS_INIT;
    options.flags = GIT_DIFF_INCLUDE_UNTRACKED;

    char *path_mut = NULL;
    if (filePath && filePath[0] != '\0') {
        size_t len = strlen(filePath);
        path_mut = (char *)malloc(len + 1);
        if (!path_mut) {
            return NULL;
        }
        memcpy(path_mut, filePath, len + 1);
        options.pathspec.strings = &path_mut;
        options.pathspec.count = 1;
    }

    git_diff *diff = NULL;
    int err = git_diff_index_to_workdir(&diff, repo_handle, NULL, &options);
    free(path_mut);
    if (err != 0) {
        return NULL;
    }
    return gis_diff_to_str(diff);
}

char *git_index_service_staged_diff(const GitRepository *repository) {
    if (!repository || !git_repository_is_open(repository)) {
        return NULL;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return NULL;
    }

    git_diff *diff = NULL;
    git_diff_options options = GIT_DIFF_OPTIONS_INIT;
    if (git_diff_tree_to_index(&diff, repo_handle, NULL, NULL, &options) != 0) {
        return NULL;
    }
    return gis_diff_to_str(diff);
}

char *git_index_service_status(const GitRepository *repository, const char *currentBranch) {
    if (!repository || !git_repository_is_open(repository)) {
        return NULL;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return NULL;
    }

    git_status_options options = GIT_STATUS_OPTIONS_INIT;
    options.flags = GIT_STATUS_OPT_INCLUDE_UNTRACKED
                    | GIT_STATUS_OPT_RENAMES_HEAD_TO_INDEX
                    | GIT_STATUS_OPT_SORT_CASE_SENSITIVELY;

    git_status_list *statusList = NULL;
    if (git_status_list_new(&statusList, repo_handle, &options) != 0) {
        return NULL;
    }

    const char *branch = (currentBranch && currentBranch[0] != '\0') ? currentBranch : "HEAD";
    size_t cap = 512;
    size_t len = 0;
    char *result = (char *)malloc(cap);
    if (!result) {
        git_status_list_free(statusList);
        return NULL;
    }
    result[0] = '\0';

    if (!gis_append_fmt(&result, &len, &cap, gis_tr("On branch %s\n"), branch)) {
        free(result);
        git_status_list_free(statusList);
        return NULL;
    }

    const size_t count = git_status_list_entrycount(statusList);
    for (size_t i = 0; i < count; ++i) {
        const git_status_entry *entry = git_status_byindex(statusList, i);
        if (!entry) {
            continue;
        }

        const char *path = "";
        if (entry->head_to_index && entry->head_to_index->old_file.path) {
            path = entry->head_to_index->old_file.path;
        } else if (entry->index_to_workdir && entry->index_to_workdir->old_file.path) {
            path = entry->index_to_workdir->old_file.path;
        }

        const unsigned int flags = entry->status;
        if (flags & GIT_STATUS_INDEX_NEW) {
            gis_append_fmt(&result, &len, &cap, gis_tr("  new:    %s\n"), path);
        }
        if (flags & GIT_STATUS_INDEX_MODIFIED) {
            gis_append_fmt(&result, &len, &cap, gis_tr("  modified: %s\n"), path);
        }
        if (flags & GIT_STATUS_INDEX_DELETED) {
            gis_append_fmt(&result, &len, &cap, gis_tr("  deleted: %s\n"), path);
        }
        if (flags & GIT_STATUS_INDEX_RENAMED) {
            gis_append_fmt(&result, &len, &cap, gis_tr("  renamed: %s\n"), path);
        }
        if (flags & GIT_STATUS_WT_NEW) {
            gis_append_fmt(&result, &len, &cap, gis_tr("  untracked: %s\n"), path);
        }
        if (flags & GIT_STATUS_WT_MODIFIED) {
            gis_append_fmt(&result, &len, &cap, gis_tr("  modified: %s\n"), path);
        }
        if (flags & GIT_STATUS_WT_DELETED) {
            gis_append_fmt(&result, &len, &cap, gis_tr("  deleted: %s\n"), path);
        }
    }

    git_status_list_free(statusList);
    return result;
}
