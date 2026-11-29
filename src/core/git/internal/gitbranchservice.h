#pragma once

#include "../gitmanager.h"

typedef struct GitRepository GitRepository;

GmStrList git_branch_service_branches(const GitRepository *repository);
char *git_branch_service_current_branch(const GitRepository *repository);
int git_branch_service_checkout(GitRepository *repository, const char *branchName);
int git_branch_service_create(GitRepository *repository, const char *branchName);
int git_branch_service_remove(GitRepository *repository, const char *branchName);
int git_branch_service_rename(GitRepository *repository,
                              const char *oldName,
                              const char *newName);
