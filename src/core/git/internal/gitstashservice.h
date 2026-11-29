#pragma once

#include "../gitmanager.h"

typedef struct GitRepository GitRepository;

int git_stash_service_save(GitRepository *repository, const char *message);
int git_stash_service_apply(GitRepository *repository, int index);
int git_stash_service_drop(GitRepository *repository, int index);
GmStrList git_stash_service_list(const GitRepository *repository);
