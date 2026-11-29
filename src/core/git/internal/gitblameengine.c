#define _POSIX_C_SOURCE 200809L

#include "gitblameengine.h"

#include "gitrepository.h"

#include <git2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *gbe_tr(const char *text) {
    return text ? text : "";
}

static char *gbe_strdup(const char *s) {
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

static char *gbe_strndup(const char *s, size_t max_len) {
    if (!s) {
        return NULL;
    }
    size_t len = strlen(s);
    if (len > max_len) {
        len = max_len;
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

static char *gbe_first_line(const char *msg) {
    if (!msg) {
        return gbe_strdup("");
    }
    const char *nl = strchr(msg, '\n');
    size_t len = nl ? (size_t)(nl - msg) : strlen(msg);
    if (len > 0 && msg[len - 1] == '\r') {
        --len;
    }
    return gbe_strndup(msg, len);
}

static int gbe_copy_blame_info(BlameLineInfo *dst, const BlameLineInfo *src) {
    blame_line_info_destroy(dst);
    blame_line_info_init(dst);

    dst->isUncommitted = src->isUncommitted;
    dst->commitDate = src->commitDate;

    if (src->authorName) {
        dst->authorName = gbe_strdup(src->authorName);
        if (!dst->authorName) {
            goto fail;
        }
    }
    if (src->authorEmail) {
        dst->authorEmail = gbe_strdup(src->authorEmail);
        if (!dst->authorEmail) {
            goto fail;
        }
    }
    if (src->shortOid) {
        dst->shortOid = gbe_strdup(src->shortOid);
        if (!dst->shortOid) {
            goto fail;
        }
    }
    if (src->fullOid) {
        dst->fullOid = gbe_strdup(src->fullOid);
        if (!dst->fullOid) {
            goto fail;
        }
    }
    if (src->commitSummary) {
        dst->commitSummary = gbe_strdup(src->commitSummary);
        if (!dst->commitSummary) {
            goto fail;
        }
    }
    return 1;

fail:
    blame_line_info_destroy(dst);
    return 0;
}

BlameLineInfo *git_blame_engine_blame_file(GitRepository *repository,
                                           const char *relativeFilePath,
                                           size_t *outCount) {
    if (outCount) {
        *outCount = 0;
    }
    if (!repository || !git_repository_is_open(repository)) {
        return NULL;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return NULL;
    }

    git_blame_options options = GIT_BLAME_OPTIONS_INIT;
    options.flags = GIT_BLAME_TRACK_COPIES_SAME_FILE;

    const char *path = relativeFilePath ? relativeFilePath : "";
    if (strncmp(path, "./", 2) == 0) {
        path += 2;
    }

    git_blame *blame = NULL;
    const int error = git_blame_file(&blame, repo_handle, path, &options);
    if (error != 0) {
        const git_error *gitError = git_error_last();
        git_repository_set_error(repository,
                                 (gitError && gitError->message)
                                     ? gitError->message
                                     : gbe_tr("Blame error"));
        return NULL;
    }

    const uint32_t hunkCount = git_blame_get_hunk_count(blame);
    uint32_t totalLines = 0;
    for (uint32_t i = 0; i < hunkCount; ++i) {
        const git_blame_hunk *hunk = git_blame_get_hunk_byindex(blame, i);
        if (!hunk) {
            continue;
        }
        uint32_t end_line = (uint32_t)(hunk->final_start_line_number + hunk->lines_in_hunk - 1);
        if (end_line > totalLines) {
            totalLines = end_line;
        }
    }

    BlameLineInfo *result = NULL;
    if (totalLines > 0) {
        result = (BlameLineInfo *)calloc((size_t)totalLines, sizeof(BlameLineInfo));
        if (!result) {
            git_blame_free(blame);
            git_repository_set_error(repository, "Out of memory");
            return NULL;
        }
        for (uint32_t k = 0; k < totalLines; ++k) {
            blame_line_info_init(&result[k]);
        }
    }

    for (uint32_t i = 0; i < hunkCount; ++i) {
        const git_blame_hunk *hunk = git_blame_get_hunk_byindex(blame, i);
        if (!hunk) {
            continue;
        }

        BlameLineInfo info;
        blame_line_info_init(&info);

        if (git_oid_is_zero(&hunk->final_commit_id)) {
            info.isUncommitted = 1;
            info.authorName = gbe_strdup(gbe_tr("You"));
            info.commitSummary = gbe_strdup(gbe_tr("Uncommitted changes"));
        } else {
            git_commit *commit = NULL;
            if (git_commit_lookup(&commit, repo_handle, &hunk->final_commit_id) == 0) {
                const git_signature *signature = git_commit_author(commit);
                if (signature) {
                    info.authorName = gbe_strdup(signature->name ? signature->name : "");
                    info.authorEmail = gbe_strdup(signature->email ? signature->email : "");
                    info.commitDate = (time_t)signature->when.time;
                }
                const char *full_oid_str = git_oid_tostr_s(&hunk->final_commit_id);
                info.fullOid = gbe_strdup(full_oid_str ? full_oid_str : "");
                info.shortOid = gbe_strndup(info.fullOid ? info.fullOid : "", 7);
                info.commitSummary = gbe_first_line(git_commit_message(commit));
                git_commit_free(commit);
            }
        }

        for (uint32_t j = 0; j < hunk->lines_in_hunk; ++j) {
            const uint32_t lineIndex = (uint32_t)(hunk->final_start_line_number + j - 1);
            if (lineIndex < totalLines) {
                if (!gbe_copy_blame_info(&result[lineIndex], &info)) {
                    blame_line_info_destroy(&info);
                    for (uint32_t k = 0; k < totalLines; ++k) {
                        blame_line_info_destroy(&result[k]);
                    }
                    free(result);
                    git_blame_free(blame);
                    git_repository_set_error(repository, "Out of memory");
                    return NULL;
                }
            }
        }

        blame_line_info_destroy(&info);
    }

    git_blame_free(blame);
    git_repository_clear_error(repository);
    if (outCount) {
        *outCount = (size_t)totalLines;
    }
    return result;
}
