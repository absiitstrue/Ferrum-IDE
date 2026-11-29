#define _POSIX_C_SOURCE 200809L

#include "gitbranchservice.h"

#include "gitrepository.h"

#include <git2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *gbs_tr(const char *text) {
    return text ? text : "";
}

static char *gbs_strdup(const char *s) {
    if (!s) {
        return NULL;
    }
    size_t len = strlen(s);
    char *p = (char *)malloc(len + 1);
    if (!p) {
        return NULL;
    }
    memcpy(p, s, len + 1);
    return p;
}

static char *gbs_make_branch_ref(const char *branchName) {
    static const char prefix[] = "refs/heads/";
    const char *name = branchName ? branchName : "";
    size_t plen = sizeof(prefix) - 1;
    size_t nlen = strlen(name);
    char *buf = (char *)malloc(plen + nlen + 1);
    if (!buf) {
        return NULL;
    }
    memcpy(buf, prefix, plen);
    memcpy(buf + plen, name, nlen + 1);
    return buf;
}

static void gbs_set_fmt_error(GitRepository *repository, const char *fmt, const char *arg) {
    char msg[512];
    snprintf(msg, sizeof(msg), fmt, arg ? arg : "");
    git_repository_set_error(repository, msg);
}

GmStrList git_branch_service_branches(const GitRepository *repository) {
    GmStrList result;
    git_manager_str_list_init(&result);
    if (!repository || !git_repository_is_open(repository)) {
        return result;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return result;
    }

    git_branch_iterator *iterator = NULL;
    if (git_branch_iterator_new(&iterator, repo_handle, GIT_BRANCH_LOCAL) != 0) {
        return result;
    }

    git_reference *reference = NULL;
    git_branch_t type;
    while (git_branch_next(&reference, &type, iterator) == 0) {
        const char *name = NULL;
        if (git_branch_name(&name, reference) == 0 && name) {
            git_manager_str_list_push(&result, name);
        }
        git_reference_free(reference);
        reference = NULL;
    }
    git_branch_iterator_free(iterator);
    return result;
}

char *git_branch_service_current_branch(const GitRepository *repository) {
    if (!repository || !git_repository_is_open(repository)) {
        return NULL;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return NULL;
    }

    git_reference *head = NULL;
    if (git_repository_head(&head, repo_handle) != 0) {
        return NULL;
    }

    const char *name = NULL;
    char *branchName = NULL;
    if (git_branch_name(&name, head) == 0 && name) {
        branchName = gbs_strdup(name);
    }
    git_reference_free(head);
    return branchName;
}

int git_branch_service_checkout(GitRepository *repository, const char *branchName) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, gbs_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gbs_tr("Repository not open"));
        return 0;
    }

    char *referenceName = gbs_make_branch_ref(branchName);
    if (!referenceName) {
        git_repository_set_error(repository, "Out of memory");
        return 0;
    }

    git_reference *reference = NULL;
    int error = git_reference_dwim(&reference, repo_handle, referenceName);
    if (error != 0) {
        free(referenceName);
        gbs_set_fmt_error(repository, gbs_tr("Branch not found: %s"), branchName);
        return 0;
    }

    const git_oid *target_oid = git_reference_target(reference);
    git_object *target_obj = NULL;
    if (!target_oid || git_object_lookup(&target_obj, repo_handle, target_oid, GIT_OBJECT_COMMIT) != 0) {
        git_reference_free(reference);
        free(referenceName);
        const git_error *gitError = git_error_last();
        git_repository_set_error(repository,
                                 (gitError && gitError->message)
                                     ? gitError->message
                                     : gbs_tr("Checkout error"));
        return 0;
    }

    git_checkout_options options = GIT_CHECKOUT_OPTIONS_INIT;
    options.checkout_strategy = GIT_CHECKOUT_SAFE;
    error = git_checkout_tree(repo_handle, target_obj, &options);
    git_object_free(target_obj);
    if (error != 0) {
        git_reference_free(reference);
        free(referenceName);
        const git_error *gitError = git_error_last();
        git_repository_set_error(repository,
                                 (gitError && gitError->message)
                                     ? gitError->message
                                     : gbs_tr("Checkout error"));
        return 0;
    }

    error = git_repository_set_head(repo_handle, referenceName);
    git_reference_free(reference);
    free(referenceName);
    if (error != 0) {
        const git_error *gitError = git_error_last();
        git_repository_set_error(repository,
                                 (gitError && gitError->message)
                                     ? gitError->message
                                     : gbs_tr("HEAD setup error"));
        return 0;
    }

    git_repository_clear_error(repository);
    return 1;
}

int git_branch_service_create(GitRepository *repository, const char *branchName) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, gbs_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gbs_tr("Repository not open"));
        return 0;
    }

    git_oid headOid;
    if (git_reference_name_to_id(&headOid, repo_handle, "HEAD") != 0) {
        git_repository_set_error(repository, gbs_tr("Failed to get HEAD"));
        return 0;
    }

    git_commit *commit = NULL;
    if (git_commit_lookup(&commit, repo_handle, &headOid) != 0) {
        git_repository_set_error(repository, gbs_tr("Failed to find HEAD commit"));
        return 0;
    }

    git_reference *reference = NULL;
    const int error = git_branch_create(
        &reference, repo_handle, branchName ? branchName : "", commit, 0);
    git_commit_free(commit);
    if (error != 0) {
        const git_error *gitError = git_error_last();
        git_repository_set_error(repository,
                                 (gitError && gitError->message)
                                     ? gitError->message
                                     : gbs_tr("Failed to create branch"));
        return 0;
    }

    git_reference_free(reference);
    git_repository_clear_error(repository);
    return 1;
}

int git_branch_service_remove(GitRepository *repository, const char *branchName) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, gbs_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gbs_tr("Repository not open"));
        return 0;
    }

    char *referenceName = gbs_make_branch_ref(branchName);
    if (!referenceName) {
        git_repository_set_error(repository, "Out of memory");
        return 0;
    }

    git_reference *reference = NULL;
    if (git_reference_dwim(&reference, repo_handle, referenceName) != 0) {
        free(referenceName);
        gbs_set_fmt_error(repository, gbs_tr("Branch not found: %s"), branchName);
        return 0;
    }
    free(referenceName);

    const int error = git_branch_delete(reference);
    git_reference_free(reference);
    if (error != 0) {
        const git_error *gitError = git_error_last();
        git_repository_set_error(repository,
                                 (gitError && gitError->message)
                                     ? gitError->message
                                     : gbs_tr("Failed to delete branch"));
        return 0;
    }

    git_repository_clear_error(repository);
    return 1;
}

int git_branch_service_rename(GitRepository *repository,
                              const char *oldName,
                              const char *newName) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, gbs_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gbs_tr("Repository not open"));
        return 0;
    }

    char *referenceName = gbs_make_branch_ref(oldName);
    if (!referenceName) {
        git_repository_set_error(repository, "Out of memory");
        return 0;
    }

    git_reference *reference = NULL;
    if (git_reference_dwim(&reference, repo_handle, referenceName) != 0) {
        free(referenceName);
        gbs_set_fmt_error(repository, gbs_tr("Branch not found: %s"), oldName);
        return 0;
    }
    free(referenceName);

    git_reference *renamedReference = NULL;
    const int error = git_branch_move(
        &renamedReference, reference, newName ? newName : "", 0);
    git_reference_free(reference);
    if (error != 0) {
        const git_error *gitError = git_error_last();
        git_repository_set_error(repository,
                                 (gitError && gitError->message)
                                     ? gitError->message
                                     : gbs_tr("Failed to rename branch"));
        return 0;
    }

    git_reference_free(renamedReference);
    git_repository_clear_error(repository);
    return 1;
}
