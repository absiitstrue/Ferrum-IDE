#define _POSIX_C_SOURCE 200809L

#include "gitstashservice.h"

#include "gitrepository.h"

#include <ctype.h>
#include <git2.h>
#include <stdlib.h>
#include <string.h>

static const char *gss_tr(const char *text) {
    return text ? text : "";
}

static char *gss_trim_copy(const char *s) {
    if (!s) {
        char *empty = (char *)malloc(1);
        if (empty) {
            empty[0] = '\0';
        }
        return empty;
    }
    while (*s && isspace((unsigned char)*s)) {
        ++s;
    }
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        --len;
    }
    char *out = (char *)malloc(len + 1);
    if (!out) {
        return NULL;
    }
    if (len > 0) {
        memcpy(out, s, len);
    }
    out[len] = '\0';
    return out;
}

static int gss_ensure_open(const GitRepository *repository) {
    if (repository && git_repository_is_open(repository)) {
        return 1;
    }
    git_repository_set_error(repository, gss_tr("Repository not open"));
    return 0;
}

static int gss_fail_with_last_error(const GitRepository *repository, const char *fallback) {
    const git_error *error = git_error_last();
    git_repository_set_error(repository,
                             (error && error->message) ? error->message : gss_tr(fallback));
    return 0;
}

static int gss_collect_stash(size_t index, const char *message, const git_oid *stash_id, void *payload) {
    (void)index;
    (void)stash_id;
    GmStrList *result = (GmStrList *)payload;
    if (!result) {
        return 0;
    }
    char *trimmed = gss_trim_copy(message ? message : "");
    if (trimmed) {
        git_manager_str_list_push(result, trimmed);
        free(trimmed);
    }
    return 0;
}

int git_stash_service_save(GitRepository *repository, const char *message) {
    if (!gss_ensure_open(repository)) {
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gss_tr("Repository not open"));
        return 0;
    }

    git_signature *signature = git_repository_create_signature(repository);
    if (!signature) {
        return 0;
    }

    const char *msg_arg = (message && message[0] != '\0') ? message : NULL;
    const int error = git_stash_save(NULL,
                                     repo_handle,
                                     signature,
                                     msg_arg,
                                     GIT_STASH_DEFAULT);
    git_signature_free(signature);

    if (error != 0) {
        return gss_fail_with_last_error(repository, gss_tr("Stash save error"));
    }

    git_repository_clear_error(repository);
    return 1;
}

int git_stash_service_apply(GitRepository *repository, int index) {
    if (!gss_ensure_open(repository)) {
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gss_tr("Repository not open"));
        return 0;
    }

    if (index < 0 || git_stash_apply(repo_handle, (size_t)index, NULL) != 0) {
        return gss_fail_with_last_error(repository, gss_tr("Stash apply error"));
    }

    git_repository_clear_error(repository);
    return 1;
}

int git_stash_service_drop(GitRepository *repository, int index) {
    if (!gss_ensure_open(repository)) {
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gss_tr("Repository not open"));
        return 0;
    }

    if (index < 0 || git_stash_drop(repo_handle, (size_t)index) != 0) {
        return gss_fail_with_last_error(repository, gss_tr("Stash delete error"));
    }

    git_repository_clear_error(repository);
    return 1;
}

GmStrList git_stash_service_list(const GitRepository *repository) {
    GmStrList result;
    git_manager_str_list_init(&result);
    if (!repository || !git_repository_is_open(repository)) {
        return result;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return result;
    }

    git_stash_foreach(repo_handle, gss_collect_stash, &result);
    return result;
}
