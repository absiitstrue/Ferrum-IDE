/*
 * This file is part of the Cremniy IDE source code.
 *
 * Copyright (c) 2026 Cremniy IDE
 * SPDX-License-Identifier: GPL-3.0 license
 *
 * Repository:
 * https://github.com/munirov/cremniy
 *
 * Created by Dmitriy on 2026-03-27
 * Modified by Ilya (https://github.com/kykyrudza) on 2026-05-12
 */

#ifndef CREMNIY_PROJECTS_HISTORY_MANAGER_H
#define CREMNIY_PROJECTS_HISTORY_MANAGER_H

#include <stdbool.h>
#include <stddef.h>

#ifndef CREMNIY_RECENT_PROJECTS_MAX_LENGTH
#define CREMNIY_RECENT_PROJECTS_MAX_LENGTH 15U
#endif

typedef struct RecentProject {
    char *path;
    char *name;
    char *language;
    char *lastOpenedAt;
} RecentProject;

typedef struct RecentProjectList {
    RecentProject *items;
    size_t count;
    size_t cap;
} RecentProjectList;

typedef struct ProjectsHistoryManager ProjectsHistoryManager;

typedef struct {
    char *(*get_default_path_location)(const ProjectsHistoryManager *mgr, void *user_data);
    bool (*load_raw_history)(const ProjectsHistoryManager *mgr,
                             const char *history_file_path,
                             RecentProjectList *out_list,
                             void *user_data);
    bool (*save_raw_history)(const ProjectsHistoryManager *mgr,
                             const char *history_file_path,
                             const RecentProjectList *list,
                             void *user_data);
    bool (*dir_exists)(const char *path, void *user_data);
    char *(*current_iso_time)(void *user_data);
} ProjectsHistoryManagerOps;

struct ProjectsHistoryManager {
    size_t max_length;
    ProjectsHistoryManagerOps ops;
    void *user_data;
};

void RecentProject_init(RecentProject *proj);
void RecentProject_free(RecentProject *proj);
bool RecentProject_set(RecentProject *proj,
                       const char *path,
                       const char *name,
                       const char *language,
                       const char *lastOpenedAt);
bool RecentProject_clone(RecentProject *dst, const RecentProject *src);

void RecentProjectList_init(RecentProjectList *list);
void RecentProjectList_free(RecentProjectList *list);
bool RecentProjectList_append(RecentProjectList *list, const RecentProject *proj);
bool RecentProjectList_prepend(RecentProjectList *list, const RecentProject *proj);
bool RecentProjectList_removeAt(RecentProjectList *list, size_t index);

void ProjectsHistoryManager_init(ProjectsHistoryManager *mgr,
                                 size_t max_length,
                                 const ProjectsHistoryManagerOps *ops,
                                 void *user_data);

char *ProjectsHistoryManager_getDefaultPathLocation(const ProjectsHistoryManager *mgr);

bool ProjectsHistoryManager_loadRawProjectsHistory(const ProjectsHistoryManager *mgr,
                                                   RecentProjectList *out_list);

bool ProjectsHistoryManager_saveRawProjectsHistory(const ProjectsHistoryManager *mgr,
                                                   const RecentProjectList *projects);

bool ProjectsHistoryManager_loadProjectsHistory(const ProjectsHistoryManager *mgr,
                                                RecentProjectList *out_list);

bool ProjectsHistoryManager_saveProjectHistory(const ProjectsHistoryManager *mgr,
                                               const RecentProject *project);

bool ProjectsHistoryManager_checkDirectoryExists(const ProjectsHistoryManager *mgr);

bool ProjectsHistoryManager_removeProjectFromHistory(const ProjectsHistoryManager *mgr,
                                                     const char *project_path);

#endif /* CREMNIY_PROJECTS_HISTORY_MANAGER_H */
