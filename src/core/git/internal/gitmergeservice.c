#define _POSIX_C_SOURCE 200809L

#include "gitmergeservice.h"

#include "gitindexservice.h"
#include "gitrepository.h"

#include <git2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *gms_tr(const char *text) {
    return text ? text : "";
}

static int gms_fail_with_last_error(GitRepository *repository, const char *fallback) {
    const git_error *error = git_error_last();
    git_repository_set_error(repository,
                             (error && error->message) ? error->message : gms_tr(fallback));
    return 0;
}

static char *gms_make_ref_name(const char *branchName) {
    const char *name = branchName ? branchName : "";
    if (strncmp(name, "refs/", 5) == 0) {
        size_t len = strlen(name);
        char *buf = (char *)malloc(len + 1);
        if (!buf) {
            return NULL;
        }
        memcpy(buf, name, len + 1);
        return buf;
    }

    static const char prefix[] = "refs/heads/";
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

int git_merge_service_merge(GitRepository *repository, const char *branchName) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, gms_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gms_tr("Repository not open"));
        return 0;
    }

    char *referenceName = gms_make_ref_name(branchName);
    if (!referenceName) {
        git_repository_set_error(repository, "Out of memory");
        return 0;
    }

    git_oid mergeOid;
    const int ref_err = git_reference_name_to_id(&mergeOid, repo_handle, referenceName);
    free(referenceName);
    if (ref_err != 0) {
        char msg[512];
        snprintf(msg, sizeof(msg), gms_tr("Failed to find: %s"), branchName ? branchName : "");
        git_repository_set_error(repository, msg);
        return 0;
    }

    git_annotated_commit *annotatedCommit = NULL;
    if (git_annotated_commit_lookup(&annotatedCommit, repo_handle, &mergeOid) != 0) {
        return gms_fail_with_last_error(repository, gms_tr("Failed to find commit for merge"));
    }

    const git_annotated_commit *mergeHeads[1];
    mergeHeads[0] = annotatedCommit;
    git_merge_options mergeOptions = GIT_MERGE_OPTIONS_INIT;
    git_checkout_options checkoutOptions = GIT_CHECKOUT_OPTIONS_INIT;
    checkoutOptions.checkout_strategy = GIT_CHECKOUT_SAFE;

    const int mergeError = git_merge(repo_handle, mergeHeads, 1, &mergeOptions, &checkoutOptions);
    git_annotated_commit_free(annotatedCommit);
    if (mergeError != 0) {
        return gms_fail_with_last_error(repository, gms_tr("Merge error"));
    }

    if (git_index_service_has_conflicts(repository)) {
        return 1;
    }

    git_index *index = NULL;
    if (git_repository_index(&index, repo_handle) != 0) {
        return gms_fail_with_last_error(repository, gms_tr("Failed to get index"));
    }

    git_oid treeOid;
    const int writeTreeError = git_index_write_tree(&treeOid, index);
    git_index_free(index);
    if (writeTreeError != 0) {
        return gms_fail_with_last_error(repository, gms_tr("Failed to write tree"));
    }

    git_tree *tree = NULL;
    git_commit *headCommit = NULL;
    git_commit *mergedCommit = NULL;
    git_signature *signature = NULL;

    int error = git_tree_lookup(&tree, repo_handle, &treeOid);
    git_oid headOid;
    if (error == 0) {
        error = git_reference_name_to_id(&headOid, repo_handle, "HEAD");
    }
    if (error == 0) {
        error = git_commit_lookup(&headCommit, repo_handle, &headOid);
    }
    if (error == 0) {
        error = git_commit_lookup(&mergedCommit, repo_handle, &mergeOid);
    }
    if (error == 0) {
        signature = git_repository_create_signature(repository);
        if (!signature) {
            error = -1;
        }
    }

    if (error == 0) {
        const git_commit *parents[2];
        parents[0] = headCommit;
        parents[1] = mergedCommit;
        git_oid commitOid;
        char message[512];
        snprintf(message, sizeof(message), gms_tr("Merge branch '%s'"),
                 branchName ? branchName : "");
        error = git_commit_create(&commitOid,
                                  repo_handle,
                                  "HEAD",
                                  signature,
                                  signature,
                                  NULL,
                                  message,
                                  tree,
                                  2,
                                  parents);
    }

    git_signature_free(signature);
    git_commit_free(mergedCommit);
    git_commit_free(headCommit);
    git_tree_free(tree);

    if (error != 0) {
        return gms_fail_with_last_error(repository, gms_tr("Failed to create merge commit"));
    }

    git_repository_state_cleanup(repo_handle);
    git_repository_clear_error(repository);
    return 1;
}
