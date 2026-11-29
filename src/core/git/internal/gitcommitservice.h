#pragma once

#include "../gitmanager.h"

typedef struct GitRepository GitRepository;

int git_commit_service_create(GitRepository *repository, const char *message);
GmStrList git_commit_service_history(const GitRepository *repository, int count);
char *git_commit_service_message(const GitRepository *repository, const char *oid);
char *git_commit_service_author(const GitRepository *repository, const char *oid);
int git_commit_service_checkout(GitRepository *repository, const char *oid);
int git_commit_service_reset_hard(GitRepository *repository, const char *oid);
int git_commit_service_reset_mixed(GitRepository *repository, const char *oid);
int git_commit_service_revert(GitRepository *repository, const char *oid);
int git_commit_service_amend(GitRepository *repository, const char *message);
char *git_commit_service_graph(const GitRepository *repository, int count);
