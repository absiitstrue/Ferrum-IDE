#pragma once

#include <stddef.h>

typedef struct git_repository git_repository;
typedef struct git_signature git_signature;

/**
 * Owns the libgit2 repository handle and the error state shared by Git
 * operation services. No UI or application workflow belongs here.
 */
typedef struct GitRepository {
    git_repository *m_repository;
    char *m_path;
    char *m_lastError;
} GitRepository;


void git_repo_init(GitRepository *repo);

void git_repository_destroy(GitRepository *repo);


int git_repo_open(GitRepository *repo, const char *path);

int git_repository_clone(GitRepository *repo, const char *url, const char *path);

int git_repository_init_repo(GitRepository *repo, const char *path);

void git_repository_close(GitRepository *repo);

void git_repository_adopt(GitRepository *repo, git_repository *repository, const char *path);


int git_repository_is_open(const GitRepository *repo);

git_repository *git_repository_handle(const GitRepository *repo);

const char *git_repo_path(const GitRepository *repo);


const char *git_repository_last_error(const GitRepository *repo);

void git_repository_set_error(const GitRepository *repo, const char *error);

void git_repository_clear_error(const GitRepository *repo);


char *git_repository_user_name(const GitRepository *repo);

char *git_repository_user_email(const GitRepository *repo);

git_signature *git_repository_create_signature(const GitRepository *repo);


char *git_repository_discover_root(const char *path);
