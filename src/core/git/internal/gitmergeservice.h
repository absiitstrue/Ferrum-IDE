#pragma once

typedef struct GitRepository GitRepository;

int git_merge_service_merge(GitRepository *repository, const char *branchName);
