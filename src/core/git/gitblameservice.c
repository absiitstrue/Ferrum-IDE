#define _GNU_SOURCE

#include "gitblameservice.h"

#include "internal/gitblameengine.h"
#include "internal/gitrepository.h"

#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    BlameLineInfo *lines;
    size_t linesCount;
    char *error;
} BlameRequestResult;

typedef struct {
    GitBlameService *service;
    char *absolutePath;
    uint64_t requestVersion;
} BlameWorkerArg;

static char *gbs_strdup(const char *s) {
    if (!s) {
        return NULL;
    }
    size_t n = strlen(s);
    char *p = (char *)malloc(n + 1);
    if (!p) {
        return NULL;
    }
    memcpy(p, s, n + 1);
    return p;
}

static void gbs_set_str(char **dst, const char *src) {
    if (!dst) {
        return;
    }
    free(*dst);
    *dst = src ? gbs_strdup(src) : NULL;
}

static char *gbs_absolute_path(const char *path) {
    if (!path || path[0] == '\0') {
        return gbs_strdup("");
    }
    char resolved[PATH_MAX];
    if (realpath(path, resolved) != NULL) {
        return gbs_strdup(resolved);
    }
    if (path[0] == '/') {
        return gbs_strdup(path);
    }
    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd)) != NULL) {
        size_t clen = strlen(cwd);
        size_t plen = strlen(path);
        char *buf = (char *)malloc(clen + 1 + plen + 1);
        if (buf) {
            memcpy(buf, cwd, clen);
            buf[clen] = '/';
            memcpy(buf + clen + 1, path, plen + 1);
            return buf;
        }
    }
    return gbs_strdup(path);
}

static char *gbs_parent_dir(const char *path) {
    if (!path || path[0] == '\0') {
        return gbs_strdup("");
    }
    const char *slash = strrchr(path, '/');
    if (!slash) {
        return gbs_strdup(".");
    }
    if (slash == path) {
        return gbs_strdup("/");
    }
    size_t len = (size_t)(slash - path);
    char *dir = (char *)malloc(len + 1);
    if (!dir) {
        return NULL;
    }
    memcpy(dir, path, len);
    dir[len] = '\0';
    return dir;
}

static char *gbs_relative_path(const char *root, const char *abs_path) {
    if (!root || !abs_path) {
        return gbs_strdup(abs_path ? abs_path : "");
    }
    size_t rlen = strlen(root);
    if (rlen == 1 && root[0] == '/') {
        return gbs_strdup(abs_path[0] == '/' ? abs_path + 1 : abs_path);
    }
    if (strncmp(abs_path, root, rlen) == 0 && abs_path[rlen] == '/') {
        return gbs_strdup(abs_path + rlen + 1);
    }
    if (strcmp(abs_path, root) == 0) {
        return gbs_strdup(".");
    }
    return gbs_strdup(abs_path);
}

static void gbs_free_lines(BlameLineInfo *lines, size_t count) {
    if (!lines) {
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        blame_line_info_destroy(&lines[i]);
    }
    free(lines);
}

static void gbs_free_result(BlameRequestResult *res) {
    if (!res) {
        return;
    }
    gbs_free_lines(res->lines, res->linesCount);
    res->lines = NULL;
    res->linesCount = 0;
    free(res->error);
    res->error = NULL;
}

static size_t gbs_find_version_idx_locked(const GitBlameService *svc, const char *path) {
    for (size_t i = 0; i < svc->versionsCount; ++i) {
        if (svc->versions[i].filePath && strcmp(svc->versions[i].filePath, path) == 0) {
            return i;
        }
    }
    return svc->versionsCount;
}

static uint64_t gbs_get_version_locked(const GitBlameService *svc, const char *path) {
    size_t idx = gbs_find_version_idx_locked(svc, path);
    if (idx < svc->versionsCount) {
        return svc->versions[idx].version;
    }
    return 0;
}

static int gbs_set_version_locked(GitBlameService *svc, const char *path, uint64_t version) {
    size_t idx = gbs_find_version_idx_locked(svc, path);
    if (idx < svc->versionsCount) {
        svc->versions[idx].version = version;
        return 1;
    }
    if (svc->versionsCount == svc->versionsCap) {
        size_t new_cap = svc->versionsCap ? svc->versionsCap * 2 : 8;
        GbsPathVersion *p = (GbsPathVersion *)realloc(svc->versions, new_cap * sizeof(GbsPathVersion));
        if (!p) {
            return 0;
        }
        svc->versions = p;
        svc->versionsCap = new_cap;
    }
    svc->versions[svc->versionsCount].filePath = gbs_strdup(path);
    if (!svc->versions[svc->versionsCount].filePath) {
        return 0;
    }
    svc->versions[svc->versionsCount].version = version;
    svc->versionsCount++;
    return 1;
}

static void gbs_remove_version_locked(GitBlameService *svc, const char *path) {
    size_t idx = gbs_find_version_idx_locked(svc, path);
    if (idx >= svc->versionsCount) {
        return;
    }
    free(svc->versions[idx].filePath);
    if (idx + 1 < svc->versionsCount) {
        memmove(&svc->versions[idx], &svc->versions[idx + 1],
                (svc->versionsCount - idx - 1) * sizeof(GbsPathVersion));
    }
    svc->versionsCount--;
}

static void *gbs_blame_worker(void *arg) {
    BlameWorkerArg *w = (BlameWorkerArg *)arg;
    BlameRequestResult result;
    memset(&result, 0, sizeof(result));

    if (!w) {
        return NULL;
    }

    char *dir = gbs_parent_dir(w->absolutePath);
    char *repoRoot = git_repository_discover_root(dir);
    free(dir);

    if (!repoRoot || repoRoot[0] == '\0') {
        free(repoRoot);
    } else {
        GitRepository repository;
        git_repo_init(&repository);
        if (!git_repo_open(&repository, repoRoot)) {
            const char *err = git_repository_last_error(&repository);
            gbs_set_str(&result.error, (err && err[0]) ? err : "Failed to open git repository");
        } else {
            char *relativePath = gbs_relative_path(repoRoot, w->absolutePath);
            result.lines = git_blame_engine_blame_file(&repository, relativePath, &result.linesCount);
            if (result.linesCount == 0) {
                const char *err = git_repository_last_error(&repository);
                if (err && err[0] != '\0') {
                    gbs_set_str(&result.error, err);
                }
            }
            free(relativePath);
        }
        git_repository_destroy(&repository);
        free(repoRoot);
    }

    GitBlameService *svc = w->service;
    int deliver = 0;
    int has_error = 0;
    GitBlameServiceCallbacks cbs;
    void *ud = NULL;

    pthread_mutex_lock(&svc->mutex);
    cbs = svc->cbs;
    ud = svc->userData;
    if (gbs_get_version_locked(svc, w->absolutePath) == w->requestVersion) {
        gbs_remove_version_locked(svc, w->absolutePath);
        deliver = 1;
        has_error = (result.error != NULL && result.error[0] != '\0') ? 1 : 0;
    }
    pthread_mutex_unlock(&svc->mutex);

    if (deliver) {
        if (!has_error) {
            if (cbs.onBlameReady) {
                cbs.onBlameReady(ud, w->absolutePath, result.lines, result.linesCount);
            }
        } else {
            if (cbs.onBlameFailed) {
                cbs.onBlameFailed(ud, w->absolutePath, result.error);
            }
        }
    }

    gbs_free_result(&result);
    free(w->absolutePath);
    free(w);
    return NULL;
}

GitBlameService *git_blame_service_instance(void) {
    static GitBlameService service;
    static pthread_once_t once = PTHREAD_ONCE_INIT;

    pthread_once(&once, ({
        void init_once(void) {
            git_blame_service_init(&service, NULL);
        }
        init_once;
    }));
    return &service;
}

void git_blame_service_init(GitBlameService *svc, void *user_data) {
    if (!svc) {
        return;
    }
    memset(svc, 0, sizeof(*svc));
    pthread_mutex_init(&svc->mutex, NULL);
    svc->userData = user_data;
}

void git_blame_service_destroy(GitBlameService *svc) {
    if (!svc) {
        return;
    }
    pthread_mutex_lock(&svc->mutex);
    for (size_t i = 0; i < svc->versionsCount; ++i) {
        free(svc->versions[i].filePath);
    }
    free(svc->versions);
    svc->versions = NULL;
    svc->versionsCount = 0;
    svc->versionsCap = 0;
    pthread_mutex_unlock(&svc->mutex);
    pthread_mutex_destroy(&svc->mutex);
}

void git_blame_service_set_callbacks(GitBlameService *svc,
                                     const GitBlameServiceCallbacks *cbs,
                                     void *user_data) {
    if (!svc) {
        return;
    }
    pthread_mutex_lock(&svc->mutex);
    if (cbs) {
        svc->cbs = *cbs;
    } else {
        memset(&svc->cbs, 0, sizeof(svc->cbs));
    }
    if (user_data) {
        svc->userData = user_data;
    }
    pthread_mutex_unlock(&svc->mutex);
}

void git_blame_service_request_blame(GitBlameService *svc, const char *filePath) {
    if (!svc) {
        return;
    }

    pthread_mutex_lock(&svc->mutex);
    GitBlameServiceCallbacks cbs = svc->cbs;
    void *ud = svc->userData;

    if (!filePath || filePath[0] == '\0') {
        pthread_mutex_unlock(&svc->mutex);
        if (cbs.onBlameReady) {
            cbs.onBlameReady(ud, "", NULL, 0);
        }
        return;
    }

    char *abs_path = gbs_absolute_path(filePath);
    if (!abs_path) {
        pthread_mutex_unlock(&svc->mutex);
        return;
    }

    uint64_t ver = ++svc->nextRequestVersion;
    if (!gbs_set_version_locked(svc, abs_path, ver)) {
        free(abs_path);
        pthread_mutex_unlock(&svc->mutex);
        return;
    }
    pthread_mutex_unlock(&svc->mutex);

    BlameWorkerArg *arg = (BlameWorkerArg *)malloc(sizeof(BlameWorkerArg));
    if (!arg) {
        pthread_mutex_lock(&svc->mutex);
        gbs_remove_version_locked(svc, abs_path);
        pthread_mutex_unlock(&svc->mutex);
        free(abs_path);
        return;
    }

    arg->service = svc;
    arg->absolutePath = abs_path;
    arg->requestVersion = ver;

    pthread_t th;
    if (pthread_create(&th, NULL, gbs_blame_worker, arg) != 0) {
        pthread_mutex_lock(&svc->mutex);
        gbs_remove_version_locked(svc, abs_path);
        pthread_mutex_unlock(&svc->mutex);
        free(abs_path);
        free(arg);
        return;
    }
    pthread_detach(th);
}
