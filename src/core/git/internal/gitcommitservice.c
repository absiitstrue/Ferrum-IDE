#define _POSIX_C_SOURCE 200809L

#include "gitcommitservice.h"

#include "gitbranchservice.h"
#include "gitrepository.h"

#include <ctype.h>
#include <git2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *gcs_tr(const char *text) {
    return text ? text : "";
}

static char *gcs_strdup(const char *s) {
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

static char *gcs_strndup(const char *s, size_t max_len) {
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

static char *gcs_trim_copy(const char *s) {
    if (!s) {
        return gcs_strdup("");
    }
    while (*s && isspace((unsigned char)*s)) {
        ++s;
    }
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        --len;
    }
    return gcs_strndup(s, len);
}

static char *gcs_first_line(const char *msg) {
    if (!msg) {
        return gcs_strdup("");
    }
    const char *nl = strchr(msg, '\n');
    size_t len = nl ? (size_t)(nl - msg) : strlen(msg);
    if (len > 0 && msg[len - 1] == '\r') {
        --len;
    }
    return gcs_strndup(msg, len);
}

static void gcs_set_git_error_or(GitRepository *repository, const char *fallback) {
    const git_error *error = git_error_last();
    git_repository_set_error(repository,
                             (error && error->message) ? error->message : gcs_tr(fallback));
}

static int gcs_reset_impl(GitRepository *repository, const char *oid, git_reset_t resetType) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, gcs_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gcs_tr("Repository not open"));
        return 0;
    }

    git_oid commitOid;
    if (!oid || git_oid_fromstr(&commitOid, oid) != 0) {
        git_repository_set_error(repository, gcs_tr("Invalid commit OID"));
        return 0;
    }

    git_object *target = NULL;
    if (git_object_lookup(&target, repo_handle, &commitOid, GIT_OBJECT_COMMIT) != 0) {
        git_repository_set_error(repository, gcs_tr("Object not found"));
        return 0;
    }

    const int error = git_reset(repo_handle, target, resetType, NULL);
    git_object_free(target);
    if (error != 0) {
        gcs_set_git_error_or(repository, "Reset error");
        return 0;
    }

    git_repository_clear_error(repository);
    return 1;
}

int git_commit_service_create(GitRepository *repository, const char *message) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, gcs_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gcs_tr("Repository not open"));
        return 0;
    }

    git_index *index = NULL;
    if (git_repository_index(&index, repo_handle) != 0) {
        git_repository_set_error(repository, gcs_tr("Failed to get index"));
        return 0;
    }

    git_oid treeOid;
    int error = git_index_write_tree(&treeOid, index);
    if (error != 0) {
        git_index_free(index);
        git_repository_set_error(repository, gcs_tr("Failed to write tree"));
        return 0;
    }

    git_tree *tree = NULL;
    error = git_tree_lookup(&tree, repo_handle, &treeOid);
    git_index_free(index);
    if (error != 0) {
        git_repository_set_error(repository, gcs_tr("Failed to find tree"));
        return 0;
    }

    git_commit *parent = NULL;
    git_oid headOid;
    if (git_reference_name_to_id(&headOid, repo_handle, "HEAD") == 0) {
        git_commit_lookup(&parent, repo_handle, &headOid);
    }

    git_signature *signature = git_repository_create_signature(repository);
    if (!signature) {
        git_tree_free(tree);
        if (parent) {
            git_commit_free(parent);
        }
        return 0;
    }

    git_oid commitOid;
    const char *msg = message ? message : "";
    if (parent) {
        const git_commit *parents[1];
        parents[0] = parent;
        error = git_commit_create(&commitOid, repo_handle, "HEAD", signature, signature,
                                  NULL, msg, tree, 1, parents);
    } else {
        error = git_commit_create(&commitOid, repo_handle, "HEAD", signature, signature,
                                  NULL, msg, tree, 0, NULL);
    }

    git_signature_free(signature);
    git_tree_free(tree);
    if (parent) {
        git_commit_free(parent);
    }

    if (error != 0) {
        gcs_set_git_error_or(repository, "Failed to create commit");
        return 0;
    }

    git_repository_clear_error(repository);
    return 1;
}

GmStrList git_commit_service_history(const GitRepository *repository, int count) {
    GmStrList result;
    git_manager_str_list_init(&result);
    if (!repository || !git_repository_is_open(repository) || count <= 0) {
        return result;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return result;
    }

    git_revwalk *walker = NULL;
    if (git_revwalk_new(&walker, repo_handle) != 0) {
        return result;
    }

    git_revwalk_sorting(walker, GIT_SORT_TIME);
    git_revwalk_push_head(walker);
    git_oid oid;
    while ((int)result.count < count && git_revwalk_next(&oid, walker) == 0) {
        const char *oid_str = git_oid_tostr_s(&oid);
        if (oid_str) {
            git_manager_str_list_push(&result, oid_str);
        }
    }
    git_revwalk_free(walker);
    return result;
}

char *git_commit_service_message(const GitRepository *repository, const char *oid) {
    if (!repository || !git_repository_is_open(repository) || !oid) {
        return NULL;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return NULL;
    }

    git_oid commitOid;
    if (git_oid_fromstr(&commitOid, oid) != 0) {
        return NULL;
    }

    git_commit *commit = NULL;
    if (git_commit_lookup(&commit, repo_handle, &commitOid) != 0) {
        return NULL;
    }

    const char *raw_msg = git_commit_message(commit);
    char *result = gcs_trim_copy(raw_msg ? raw_msg : "");
    git_commit_free(commit);
    return result;
}

char *git_commit_service_author(const GitRepository *repository, const char *oid) {
    if (!repository || !git_repository_is_open(repository) || !oid) {
        return NULL;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return NULL;
    }

    git_oid commitOid;
    if (git_oid_fromstr(&commitOid, oid) != 0) {
        return NULL;
    }

    git_commit *commit = NULL;
    if (git_commit_lookup(&commit, repo_handle, &commitOid) != 0) {
        return NULL;
    }

    const git_signature *signature = git_commit_author(commit);
    const char *name = (signature && signature->name) ? signature->name : "";
    const char *email = (signature && signature->email) ? signature->email : "";

    size_t nlen = strlen(name);
    size_t elen = strlen(email);
    char *result = (char *)malloc(nlen + elen + 4);
    if (result) {
        memcpy(result, name, nlen);
        result[nlen] = ' ';
        result[nlen + 1] = '<';
        memcpy(result + nlen + 2, email, elen);
        result[nlen + 2 + elen] = '>';
        result[nlen + 3 + elen] = '\0';
    }

    git_commit_free(commit);
    return result;
}

int git_commit_service_checkout(GitRepository *repository, const char *oid) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, gcs_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gcs_tr("Repository not open"));
        return 0;
    }

    git_oid commitOid;
    if (!oid || git_oid_fromstr(&commitOid, oid) != 0) {
        git_repository_set_error(repository, gcs_tr("Invalid commit OID"));
        return 0;
    }

    git_commit *commit = NULL;
    int error = git_commit_lookup(&commit, repo_handle, &commitOid);
    if (error != 0) {
        git_repository_set_error(repository, gcs_tr("Commit not found"));
        return 0;
    }

    git_checkout_options options = GIT_CHECKOUT_OPTIONS_INIT;
    options.checkout_strategy = GIT_CHECKOUT_SAFE;
    error = git_checkout_tree(repo_handle, (const git_object *)commit, &options);
    if (error == 0) {
        error = git_repository_set_head_detached(repo_handle, &commitOid);
    }
    git_commit_free(commit);

    if (error != 0) {
        gcs_set_git_error_or(repository, "Checkout error");
        return 0;
    }

    git_repository_clear_error(repository);
    return 1;
}

int git_commit_service_reset_hard(GitRepository *repository, const char *oid) {
    return gcs_reset_impl(repository, oid, GIT_RESET_HARD);
}

int git_commit_service_reset_mixed(GitRepository *repository, const char *oid) {
    return gcs_reset_impl(repository, oid, GIT_RESET_MIXED);
}

int git_commit_service_revert(GitRepository *repository, const char *oid) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, gcs_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gcs_tr("Repository not open"));
        return 0;
    }

    git_oid commitOid;
    if (!oid || git_oid_fromstr(&commitOid, oid) != 0) {
        git_repository_set_error(repository, gcs_tr("Invalid commit OID"));
        return 0;
    }

    git_commit *commit = NULL;
    if (git_commit_lookup(&commit, repo_handle, &commitOid) != 0) {
        git_repository_set_error(repository, gcs_tr("Commit not found"));
        return 0;
    }

    const int error = git_revert(repo_handle, commit, NULL);
    git_commit_free(commit);
    if (error != 0) {
        gcs_set_git_error_or(repository, "Revert error");
        return 0;
    }

    git_repository_clear_error(repository);
    return 1;
}

int git_commit_service_amend(GitRepository *repository, const char *message) {
    if (!repository || !git_repository_is_open(repository)) {
        git_repository_set_error(repository, gcs_tr("Repository not open"));
        return 0;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        git_repository_set_error(repository, gcs_tr("Repository not open"));
        return 0;
    }

    git_oid headOid;
    if (git_reference_name_to_id(&headOid, repo_handle, "HEAD") != 0) {
        git_repository_set_error(repository, gcs_tr("Failed to get HEAD"));
        return 0;
    }

    git_commit *oldCommit = NULL;
    if (git_commit_lookup(&oldCommit, repo_handle, &headOid) != 0) {
        git_repository_set_error(repository, gcs_tr("Failed to find HEAD commit"));
        return 0;
    }

    git_signature *signature = git_repository_create_signature(repository);
    if (!signature) {
        git_commit_free(oldCommit);
        return 0;
    }

    git_tree *tree = NULL;
    if (git_commit_tree(&tree, oldCommit) != 0) {
        git_signature_free(signature);
        git_commit_free(oldCommit);
        git_repository_set_error(repository, gcs_tr("Failed to get commit tree"));
        return 0;
    }

    const unsigned int parentCount = git_commit_parentcount(oldCommit);
    const git_commit **parents = NULL;
    size_t actualParents = 0;
    if (parentCount > 0) {
        parents = (const git_commit **)calloc((size_t)parentCount, sizeof(const git_commit *));
        if (!parents) {
            git_tree_free(tree);
            git_signature_free(signature);
            git_commit_free(oldCommit);
            git_repository_set_error(repository, "Out of memory");
            return 0;
        }
        for (unsigned int i = 0; i < parentCount; ++i) {
            git_commit *parent = NULL;
            if (git_commit_parent(&parent, oldCommit, i) == 0) {
                parents[actualParents++] = parent;
            }
        }
    }

    git_oid newCommitOid;
    const char *msg = message ? message : "";
    const int error = git_commit_create(&newCommitOid, repo_handle, "HEAD", signature, signature,
                                        NULL, msg, tree, actualParents, parents);

    for (size_t i = 0; i < actualParents; ++i) {
        git_commit_free((git_commit *)parents[i]);
    }
    free((void *)parents);
    git_signature_free(signature);
    git_tree_free(tree);
    git_commit_free(oldCommit);

    if (error != 0) {
        gcs_set_git_error_or(repository, "Amend error");
        return 0;
    }

    git_repository_clear_error(repository);
    return 1;
}

char *git_commit_service_graph(const GitRepository *repository, int count) {
    if (!repository || !git_repository_is_open(repository) || count <= 0) {
        return NULL;
    }

    git_repository *repo_handle = git_repository_handle(repository);
    if (!repo_handle) {
        return NULL;
    }

    git_revwalk *walker = NULL;
    if (git_revwalk_new(&walker, repo_handle) != 0) {
        return NULL;
    }

    git_revwalk_sorting(walker, GIT_SORT_TIME | GIT_SORT_TOPOLOGICAL);
    if (git_revwalk_push_head(walker) != 0) {
        git_revwalk_free(walker);
        return NULL;
    }

    GmStrList branchList = git_branch_service_branches(repository);
    char *currentBranch = git_branch_service_current_branch(repository);

    size_t cap = 1024;
    size_t len = 0;
    char *result = (char *)malloc(cap);
    if (!result) {
        free(currentBranch);
        git_manager_str_list_free(&branchList);
        git_revwalk_free(walker);
        return NULL;
    }
    result[0] = '\0';

    git_oid oid;
    int commitCount = 0;
    while (commitCount < count && git_revwalk_next(&oid, walker) == 0) {
        git_commit *commit = NULL;
        if (git_commit_lookup(&commit, repo_handle, &oid) != 0) {
            continue;
        }

        const git_signature *signature = git_commit_author(commit);
        char *firstLine = gcs_first_line(git_commit_message(commit));
        const char *oidStr = git_oid_tostr_s(&oid);
        char shortOid[8];
        if (oidStr) {
            snprintf(shortOid, sizeof(shortOid), "%.7s", oidStr);
        } else {
            shortOid[0] = '\0';
        }

        const char *author = (signature && signature->name) ? signature->name : "";
        const char *email = (signature && signature->email) ? signature->email : "";

        char dateBuf[32];
        dateBuf[0] = '\0';
        if (signature) {
            time_t t = (time_t)signature->when.time;
            struct tm tm_buf;
            if (localtime_r(&t, &tm_buf) != NULL) {
                strftime(dateBuf, sizeof(dateBuf), "%Y-%m-%d %H:%M", &tm_buf);
            }
        }

        GmStrList refs;
        git_manager_str_list_init(&refs);
        for (size_t i = 0; i < branchList.count; ++i) {
            const char *branch = branchList.items[i];
            if (!branch) {
                continue;
            }
            size_t blen = strlen(branch);
            char *refName = (char *)malloc(sizeof("refs/heads/") + blen);
            if (!refName) {
                continue;
            }
            memcpy(refName, "refs/heads/", sizeof("refs/heads/") - 1);
            memcpy(refName + sizeof("refs/heads/") - 1, branch, blen + 1);

            git_oid branchOid;
            if (git_reference_name_to_id(&branchOid, repo_handle, refName) == 0 &&
                git_oid_equal(&oid, &branchOid)) {
                if (currentBranch && strcmp(branch, currentBranch) == 0) {
                    size_t itemLen = 2 + blen + 1;
                    char *item = (char *)malloc(itemLen);
                    if (item) {
                        snprintf(item, itemLen, "* %s", branch);
                        git_manager_str_list_push(&refs, item);
                        free(item);
                    }
                } else {
                    git_manager_str_list_push(&refs, branch);
                }
            }
            free(refName);
        }

        char *refText = NULL;
        if (refs.count > 0) {
            size_t rcap = 16;
            for (size_t i = 0; i < refs.count; ++i) {
                rcap += strlen(refs.items[i]) + 2;
            }
            refText = (char *)malloc(rcap);
            if (refText) {
                size_t rpos = 0;
                refText[rpos++] = ' ';
                refText[rpos++] = '(';
                for (size_t i = 0; i < refs.count; ++i) {
                    if (i > 0) {
                        refText[rpos++] = ',';
                        refText[rpos++] = ' ';
                    }
                    size_t ilen = strlen(refs.items[i]);
                    memcpy(refText + rpos, refs.items[i], ilen);
                    rpos += ilen;
                }
                refText[rpos++] = ')';
                refText[rpos] = '\0';
            }
        }
        git_manager_str_list_free(&refs);

        const char *refStr = refText ? refText : "";
        const char *msgStr = firstLine ? firstLine : "";

        int needed = snprintf(NULL, 0, "* %s %s%s\n  | %s <%s>\n  | %s\n",
                              shortOid, dateBuf, refStr, author, email, msgStr);
        if (needed > 0) {
            if (len + (size_t)needed + 1 > cap) {
                while (len + (size_t)needed + 1 > cap) {
                    cap *= 2;
                }
                char *grown = (char *)realloc(result, cap);
                if (!grown) {
                    free(refText);
                    free(firstLine);
                    git_commit_free(commit);
                    break;
                }
                result = grown;
            }
            snprintf(result + len, (size_t)needed + 1, "* %s %s%s\n  | %s <%s>\n  | %s\n",
                     shortOid, dateBuf, refStr, author, email, msgStr);
            len += (size_t)needed;
        }

        free(refText);
        free(firstLine);
        git_commit_free(commit);
        ++commitCount;
    }

    free(currentBranch);
    git_manager_str_list_free(&branchList);
    git_revwalk_free(walker);
    return result;
}
