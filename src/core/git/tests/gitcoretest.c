#define _POSIX_C_SOURCE 200809L

#include "gitmanager.h"

#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

static int gct_mkdir_p(const char *path) {
    if (!path || path[0] == '\0') {
        return 0;
    }

    char tmp[PATH_MAX];
    size_t len = strlen(path);
    if (len >= sizeof(tmp)) {
        return 0;
    }
    memcpy(tmp, path, len + 1);

    for (size_t i = 1; i < len; ++i) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
                return 0;
            }
            tmp[i] = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
        return 0;
    }
    return 1;
}

static int gct_write_file(const char *path, const char *contents) {
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        return 0;
    }
    size_t len = strlen(contents);
    size_t written = fwrite(contents, 1, len, fp);
    fclose(fp);
    return written == len ? 1 : 0;
}

static char *gct_make_temp_dir(const char *prefix) {
    char templ[PATH_MAX];
    int n = snprintf(templ, sizeof(templ), "/tmp/%s-XXXXXX", prefix);
    if (n <= 0 || (size_t)n >= sizeof(templ)) {
        return NULL;
    }
    char *dir = mkdtemp(templ);
    if (!dir) {
        return NULL;
    }
    size_t len = strlen(dir);
    char *out = (char *)malloc(len + 1);
    if (out) {
        memcpy(out, dir, len + 1);
    }
    return out;
}

static void gct_on_repo_changed(void *user_data) {
    int *count = (int *)user_data;
    if (count) {
        *count += 1;
    }
}

static void test_discovers_repository_from_nested_directory(void) {
    char *temp_dir = gct_make_temp_dir("gitcoretest");
    assert(temp_dir != NULL);

    char git_dir[PATH_MAX];
    char nested_dir[PATH_MAX];
    char expected_repo[PATH_MAX];
    snprintf(git_dir, sizeof(git_dir), "%s/repo/.git", temp_dir);
    snprintf(nested_dir, sizeof(nested_dir), "%s/repo/src/nested", temp_dir);
    snprintf(expected_repo, sizeof(expected_repo), "%s/repo", temp_dir);

    assert(gct_mkdir_p(git_dir));
    assert(gct_mkdir_p(nested_dir));

    char *found = git_manager_find_git_repository_root(nested_dir);
    assert(found != NULL);
    assert(strcmp(found, expected_repo) == 0);

    free(found);
    free(temp_dir);
}

static void test_discovers_worktree_marker_file(void) {
    char *temp_dir = gct_make_temp_dir("gitcoretest");
    assert(temp_dir != NULL);

    char src_dir[PATH_MAX];
    char marker_path[PATH_MAX];
    char expected_repo[PATH_MAX];
    snprintf(src_dir, sizeof(src_dir), "%s/worktree/src", temp_dir);
    snprintf(marker_path, sizeof(marker_path), "%s/worktree/.git", temp_dir);
    snprintf(expected_repo, sizeof(expected_repo), "%s/worktree", temp_dir);

    assert(gct_mkdir_p(src_dir));
    assert(gct_write_file(marker_path, "gitdir: ../repository/.git/worktrees/worktree\n"));

    char *found = git_manager_find_git_repository_root(src_dir);
    assert(found != NULL);
    assert(strcmp(found, expected_repo) == 0);

    free(found);
    free(temp_dir);
}

static void test_returns_empty_outside_repository(void) {
    char *temp_dir = gct_make_temp_dir("gitcoretest");
    assert(temp_dir != NULL);

    char *found = git_manager_find_git_repository_root(temp_dir);
    assert(found == NULL || found[0] == '\0');

    free(found);
    free(temp_dir);
}

static void test_owns_repository_lifecycle(void) {
    char *temp_dir = gct_make_temp_dir("gitcoretest");
    assert(temp_dir != NULL);

    char repo_path[PATH_MAX];
    snprintf(repo_path, sizeof(repo_path), "%s/repository", temp_dir);
    assert(gct_mkdir_p(repo_path));

    GitManager git;
    git_manager_init(&git, NULL);

    assert(git_manager_init_repo(&git, repo_path));
    assert(git_manager_is_open(&git));

    const char *opened_path = git_manager_repo_path(&git);
    assert(opened_path != NULL);
    assert(strcmp(opened_path, repo_path) == 0);

    git_manager_close(&git);
    assert(!git_manager_is_open(&git));
    const char *closed_path = git_manager_repo_path(&git);
    assert(closed_path == NULL || closed_path[0] == '\0');

    git_manager_destroy(&git);
    free(temp_dir);
}

static void test_reports_commit_validation_errors(void) {
    GitManager git;
    git_manager_init(&git, NULL);

    assert(!git_manager_checkout_commit(&git, "not-an-oid"));
    const char *err = git_manager_last_error(&git);
    assert(err != NULL && strcmp(err, "Repository not open") == 0);

    git_manager_destroy(&git);
}

static void test_stages_files_and_reports_status(void) {
    char *temp_dir = gct_make_temp_dir("gitcoretest");
    assert(temp_dir != NULL);

    char file_path[PATH_MAX];
    snprintf(file_path, sizeof(file_path), "%s/tracked.txt", temp_dir);

    GitManager git;
    git_manager_init(&git, NULL);

    int changed_count = 0;
    GitManagerCallbacks callbacks;
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.onRepositoryChanged = gct_on_repo_changed;
    git_manager_set_callbacks(&git, &callbacks, &changed_count);

    assert(git_manager_init_repo(&git, temp_dir));
    assert(gct_write_file(file_path, "contents\n"));

    assert(git_manager_stage_file(&git, "tracked.txt"));
    assert(changed_count == 2);

    char *status_after_stage = git_manager_status(&git);
    assert(status_after_stage != NULL && strstr(status_after_stage, "tracked.txt") != NULL);
    free(status_after_stage);

    assert(git_manager_unstage_file(&git, "tracked.txt"));
    assert(changed_count == 3);

    char *status_after_unstage = git_manager_status(&git);
    assert(status_after_unstage != NULL && strstr(status_after_unstage, "untracked:") != NULL);
    free(status_after_unstage);

    git_manager_destroy(&git);
    free(temp_dir);
}

static void test_filters_diff_by_file(void) {
    char *temp_dir = gct_make_temp_dir("gitcoretest");
    assert(temp_dir != NULL);

    char first_path[PATH_MAX];
    char second_path[PATH_MAX];
    snprintf(first_path, sizeof(first_path), "%s/first.txt", temp_dir);
    snprintf(second_path, sizeof(second_path), "%s/second.txt", temp_dir);

    GitManager git;
    git_manager_init(&git, NULL);

    assert(git_manager_init_repo(&git, temp_dir));
    assert(gct_write_file(first_path, "first\n"));
    assert(gct_write_file(second_path, "second\n"));
    assert(git_manager_stage_file(&git, "first.txt"));
    assert(git_manager_stage_file(&git, "second.txt"));
    assert(git_manager_create_commit(&git, "initial"));

    GmStrList history = git_manager_commit_history(&git, 1);
    assert(history.count == 1);
    git_manager_str_list_free(&history);

    char *graph = git_manager_log_graph(&git, 1);
    assert(graph != NULL && strstr(graph, "initial") != NULL);
    free(graph);

    assert(gct_write_file(first_path, "first changed\n"));
    assert(gct_write_file(second_path, "second changed\n"));

    char *diff = git_manager_file_diff(&git, "first.txt");
    assert(diff != NULL);
    assert(strstr(diff, "first.txt") != NULL);
    assert(strstr(diff, "second.txt") == NULL);
    free(diff);

    git_manager_destroy(&git);
    free(temp_dir);
}

int main(void) {
    test_discovers_repository_from_nested_directory();
    test_discovers_worktree_marker_file();
    test_returns_empty_outside_repository();
    test_owns_repository_lifecycle();
    test_reports_commit_validation_errors();
    test_stages_files_and_reports_status();
    test_filters_diff_by_file();
    return 0;
}
