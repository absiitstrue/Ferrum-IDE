#pragma once

#include "blamelineinfo.h"

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char *filePath;
    uint64_t version;
} GbsPathVersion;

typedef struct {
    void (*onBlameReady)(void *user_data, const char *filePath,
                         const BlameLineInfo *result, size_t resultCount);
    void (*onBlameFailed)(void *user_data, const char *filePath, const char *error);
    void (*onRepositoryChanged)(void *user_data);
} GitBlameServiceCallbacks;

/**
 * @brief Application-facing interface for asynchronous Git blame requests.
 *
 * The service owns background execution and request correlation. Module state
 * and presentation are routed through TabBase by the application shell.
 */
typedef struct GitBlameService {
    pthread_mutex_t mutex;
    GbsPathVersion *versions;
    size_t versionsCount;
    size_t versionsCap;
    uint64_t nextRequestVersion;
    GitBlameServiceCallbacks cbs;
    void *userData;
} GitBlameService;

GitBlameService *git_blame_service_instance(void);
void git_blame_service_init(GitBlameService *svc, void *user_data);
void git_blame_service_destroy(GitBlameService *svc);
void git_blame_service_set_callbacks(GitBlameService *svc,
                                     const GitBlameServiceCallbacks *cbs,
                                     void *user_data);
void git_blame_service_request_blame(GitBlameService *svc, const char *filePath);
