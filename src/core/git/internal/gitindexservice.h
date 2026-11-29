#pragma once

#include "../gitmanager.h"

typedef struct GitRepository GitRepository;

int git_index_service_has_conflicts(const GitRepository *repository);
GmStrList git_index_service_conflict_files(const GitRepository *repository);
int git_index_service_stage(GitRepository *repository, const char *filePath);
int git_index_service_unstage(GitRepository *repository, const char *filePath);
char *git_index_service_file_diff(const GitRepository *repository, const char *filePath);
char *git_index_service_staged_diff(const GitRepository *repository);
char *git_index_service_status(const GitRepository *repository, const char *currentBranch);
