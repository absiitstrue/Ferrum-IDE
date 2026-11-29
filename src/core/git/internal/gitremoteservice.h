#pragma once

typedef struct GitRepository GitRepository;

int git_remote_service_push(GitRepository *repository,
                            const char *remote,
                            const char *branch);
int git_remote_service_pull(GitRepository *repository,
                            const char *remote,
                            const char *branch);
int git_remote_service_fetch(GitRepository *repository, const char *remote);
