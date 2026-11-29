#define _GNU_SOURCE

#include "gitrepository.h"

#include <git2.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *gr_tr(const char *text) {
    return text ? text : "";
}

static char *gr_strdup(const char *s) {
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

static void gr_set_str(char **dst, const char *src) {
    free(*dst);
    *dst = NULL;
    if (src) {
        *dst = gr_strdup(src);
    }
}

static int gr_has_git_marker(const char *dirPath) {
    if (!dirPath || dirPath[0] == '\0') {
        return 0;
    }
    size_t dlen = strlen(dirPath);
    const char *sep = (dirPath[dlen - 1] == '/') ? "" : "/";
    size_t sep_len = strlen(sep);
    // dirPath + sep + ".git" + '\0'
    char *marker = (char *)malloc(dlen + sep_len + 5);
    if (!marker) {
        return 0;
    }
    memcpy(marker, dirPath, dlen);
    memcpy(marker + dlen, sep, sep_len);
    memcpy(marker + dlen + sep_len, ".git", 5);

    struct stat st;
    int exists = (stat(marker, &st) == 0 && (S_ISDIR(st.st_mode) || S_ISREG(st.st_mode))) ? 1 : 0;
    free(marker);
    return exists;
}

static char *gr_parent_dir(const char *path) {
    if (!path || path[0] == '\0') {
        return NULL;
    }
    size_t len = strlen(path);
    while (len > 1 && path[len - 1] == '/') {
        --len;
    }
    const char *slash = NULL;
    for (size_t i = len; i > 0; --i) {
        if (path[i - 1] == '/') {
            slash = path + (i - 1);
            break;
        }
    }
    if (!slash) {
        return NULL;
    }
    if (slash == path) {
        return gr_strdup("/");
    }
    size_t plen = (size_t)(slash - path);
    char *out = (char *)malloc(plen + 1);
    if (!out) {
        return NULL;
    }
    memcpy(out, path, plen);
    out[plen] = '\0';
    return out;
}

void git_repo_init(GitRepository *repo) {
    if (!repo) {
        return;
    }
    memset(repo, 0, sizeof(*repo));
    git_libgit2_init();
}

void git_repository_destroy(GitRepository *repo) {
    if (!repo) {
        return;
    }
    git_repository_close(repo);
    free(repo->m_lastError);
    repo->m_lastError = NULL;
    git_libgit2_shutdown();
}

int git_repo_open(GitRepository *repo, const char *path) {
    if (!repo) {
        return 0;
    }
    git_repository_close(repo);

    git_repository *repository = NULL;
    const int error = git_repository_open(&repository, path ? path : "");
    if (error != 0) {
        const git_error *gitError = git_error_last();
        git_repository_set_error(repo,
                                 (gitError && gitError->message)
                                     ? gitError->message
                                     : gr_tr("Failed to open repository"));
        return 0;
    }

    git_repository_adopt(repo, repository, path ? path : "");
    git_repository_clear_error(repo);
    return 1;
}

int git_repository_clone(GitRepository *repo, const char *url, const char *path) {
    if (!repo) {
        return 0;
    }
    git_clone_options options = GIT_CLONE_OPTIONS_INIT;
    git_repository *repository = NULL;
    const int error = git_clone(&repository, url ? url : "", path ? path : "", &options);
    if (error != 0) {
        const git_error *gitError = git_error_last();
        git_repository_set_error(repo,
                                 (gitError && gitError->message)
                                     ? gitError->message
                                     : gr_tr("Clone error"));
        return 0;
    }

    git_repository_adopt(repo, repository, path ? path : "");
    git_repository_clear_error(repo);
    return 1;
}

int git_repository_init_repo(GitRepository *repo, const char *path) {
    if (!repo) {
        return 0;
    }
    git_repository *repository = NULL;
    const int error = git_repository_init(&repository, path ? path : "", 0);
    if (error != 0) {
        const git_error *gitError = git_error_last();
        git_repository_set_error(repo,
                                 (gitError && gitError->message)
                                     ? gitError->message
                                     : gr_tr("Init error"));
        return 0;
    }

    git_repository_adopt(repo, repository, path ? path : "");
    git_repository_clear_error(repo);
    return 1;
}

void git_repository_close(GitRepository *repo) {
    if (!repo) {
        return;
    }
    if (repo->m_repository) {
        git_repository_free(repo->m_repository);
        repo->m_repository = NULL;
    }
    free(repo->m_path);
    repo->m_path = NULL;
}

void git_repository_adopt(GitRepository *repo, git_repository *repository, const char *path) {
    if (!repo) {
        return;
    }
    if (repo->m_repository != repository) {
        git_repository_close(repo);
    }
    repo->m_repository = repository;
    gr_set_str(&repo->m_path, path ? path : "");
}

int git_repository_is_open(const GitRepository *repo) {
    return (repo && repo->m_repository != NULL) ? 1 : 0;
}

git_repository *git_repository_handle(const GitRepository *repo) {
    return repo ? repo->m_repository : NULL;
}

const char *git_repo_path(const GitRepository *repo) {
    return (repo && repo->m_path) ? repo->m_path : "";
}

const char *git_repository_last_error(const GitRepository *repo) {
    return (repo && repo->m_lastError) ? repo->m_lastError : "";
}

void git_repository_set_error(const GitRepository *repo, const char *error) {
    if (!repo) {
        return;
    }
    GitRepository *mutable_repo = (GitRepository *)repo;
    gr_set_str(&mutable_repo->m_lastError, error ? error : "");
}

void git_repository_clear_error(const GitRepository *repo) {
    if (!repo) {
        return;
    }
    GitRepository *mutable_repo = (GitRepository *)repo;
    free(mutable_repo->m_lastError);
    mutable_repo->m_lastError = NULL;
}

char *git_repository_user_name(const GitRepository *repo) {
    if (!repo || !repo->m_repository) {
        return gr_strdup(gr_tr("User"));
    }

    git_config *config = NULL;
    if (git_repository_config(&config, repo->m_repository) != 0) {
        return gr_strdup(gr_tr("User"));
    }

    const char *value = NULL;
    const int error = git_config_get_string(&value, config, "user.name");
    char *name = (error == 0 && value) ? gr_strdup(value) : gr_strdup(gr_tr("User"));
    git_config_free(config);
    return name;
}

char *git_repository_user_email(const GitRepository *repo) {
    if (!repo || !repo->m_repository) {
        return gr_strdup("user@example.com");
    }

    git_config *config = NULL;
    if (git_repository_config(&config, repo->m_repository) != 0) {
        return gr_strdup("user@example.com");
    }

    const char *value = NULL;
    const int error = git_config_get_string(&value, config, "user.email");
    char *email = (error == 0 && value) ? gr_strdup(value) : gr_strdup("user@example.com");
    git_config_free(config);
    return email;
}

git_signature *git_repository_create_signature(const GitRepository *repo) {
    if (!repo) {
        return NULL;
    }
    char *name = git_repository_user_name(repo);
    char *email = git_repository_user_email(repo);
    if (!name || !email) {
        free(name);
        free(email);
        git_repository_set_error(repo, gr_tr("Failed to create signature"));
        return NULL;
    }

    git_signature *signature = NULL;
    const int err = git_signature_now(&signature, name, email);
    free(name);
    free(email);
    if (err != 0) {
        git_repository_set_error(repo, gr_tr("Failed to create signature"));
        return NULL;
    }
    return signature;
}

char *git_repository_discover_root(const char *path) {
    if (!path || path[0] == '\0') {
        return NULL;
    }

    char resolved[PATH_MAX];
    const char *start = path;
    if (realpath(path, resolved) != NULL) {
        start = resolved;
    }

    struct stat st;
    char *current = NULL;
    if (stat(start, &st) == 0 && !S_ISDIR(st.st_mode)) {
        current = gr_parent_dir(start);
    } else {
        current = gr_strdup(start);
    }
    if (!current) {
        return NULL;
    }

    for (;;) {
        if (gr_has_git_marker(current)) {
            return current;
        }
        char *parent = gr_parent_dir(current);
        if (!parent || strcmp(parent, current) == 0) {
            free(parent);
            break;
        }
        free(current);
        current = parent;
    }

    free(current);
    return NULL;
}
