#define _POSIX_C_SOURCE 200809L

#include "gitremoteservice.h"

#include "gitbranchservice.h"
#include "gitmergeservice.h"
#include "gitrepository.h"

#include <git2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *grs_tr(const char *text) {
    return text ? text : "";
}

static void grs_set_git_error_or(GitRepository *repository, const char *fallback) {
    const git_error *error = git_error_last();
    git_repository_set_error(repository,
                             (error && error->message) ? error->message : grs_tr(fallback));
}

int git_remote_service_push(GitRepository *repository,
                            const char *remote,
                            const char *branch) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, grs_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, grs_tr("Repository not open"));
        return 0;
    }

    char *current_branch = NULL;
    const char *resolved_branch = branch;
    if (!resolved_branch || resolved_branch[0] == '\0') {
        current_branch = git_branch_service_current_branch(repository);
        resolved_branch = current_branch;
    }
    if (!resolved_branch || resolved_branch[0] == '\0') {
        free(current_branch);
        git_repository_set_error(repository, grs_tr("Push branch not specified"));
        return 0;
    }

    const char *remote_name = remote ? remote : "";
    git_remote *gitRemote = NULL;
    if (git_remote_lookup(&gitRemote, repo_handle, remote_name) != 0) {
        free(current_branch);
        char msg[512];
        snprintf(msg, sizeof(msg), grs_tr("Remote not found: %s"), remote_name);
        git_repository_set_error(repository, msg);
        return 0;
    }

    size_t blen = strlen(resolved_branch);
    // "refs/heads/" + branch + ":refs/heads/" + branch + '\0'
    size_t refspec_len = (sizeof("refs/heads/") - 1) + blen + (sizeof(":refs/heads/") - 1) + blen;
    char *refspec = (char *)malloc(refspec_len + 1);
    if (!refspec) {
        git_remote_free(gitRemote);
        free(current_branch);
        git_repository_set_error(repository, "Out of memory");
        return 0;
    }
    snprintf(refspec, refspec_len + 1, "refs/heads/%s:refs/heads/%s",
             resolved_branch, resolved_branch);

    git_strarray refspecs;
    refspecs.strings = &refspec;
    refspecs.count = 1;

    git_push_options options = GIT_PUSH_OPTIONS_INIT;
    const int error = git_remote_push(gitRemote, &refspecs, &options);
    free(refspec);
    git_remote_free(gitRemote);
    free(current_branch);

    if (error != 0) {
        grs_set_git_error_or(repository, "Push error");
        return 0;
    }

    git_repository_clear_error(repository);
    return 1;
}

int git_remote_service_pull(GitRepository *repository,
                            const char *remote,
                            const char *branch) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, grs_tr("Repository not open"));
        return 0;
    }
    if (!git_remote_service_fetch(repository, remote)) {
        return 0;
    }

    char *current_branch = NULL;
    const char *resolved_branch = branch;
    if (!resolved_branch || resolved_branch[0] == '\0') {
        current_branch = git_branch_service_current_branch(repository);
        resolved_branch = current_branch;
    }
    if (!resolved_branch || resolved_branch[0] == '\0') {
        free(current_branch);
        git_repository_set_error(repository, grs_tr("Branch not specified"));
        return 0;
    }

    const char *remote_name = remote ? remote : "";
    size_t rlen = strlen(remote_name);
    size_t blen = strlen(resolved_branch);
    // "refs/remotes/" + remote + "/" + branch + '\0'
    size_t ref_len = (sizeof("refs/remotes/") - 1) + rlen + 1 + blen;
    char *remoteReference = (char *)malloc(ref_len + 1);
    if (!remoteReference) {
        free(current_branch);
        git_repository_set_error(repository, "Out of memory");
        return 0;
    }
    snprintf(remoteReference, ref_len + 1, "refs/remotes/%s/%s",
             remote_name, resolved_branch);

    const int merged = git_merge_service_merge(repository, remoteReference);
    free(remoteReference);
    free(current_branch);
    return merged;
}

int git_remote_service_fetch(GitRepository *repository, const char *remote) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, grs_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, grs_tr("Repository not open"));
        return 0;
    }

    const char *remote_name = remote ? remote : "";
    git_remote *gitRemote = NULL;
    if (git_remote_lookup(&gitRemote, repo_handle, remote_name) != 0) {
        char msg[512];
        snprintf(msg, sizeof(msg), grs_tr("Remote not found: %s"), remote_name);
        git_repository_set_error(repository, msg);
        return 0;
    }

    git_fetch_options options = GIT_FETCH_OPTIONS_INIT;
    const int error = git_remote_fetch(gitRemote, NULL, &options, NULL);
    git_remote_free(gitRemote);
    if (error != 0) {
        grs_set_git_error_or(repository, "Fetch error");
        return 0;
    }

    git_repository_clear_error(repository);
    return 1;
}
