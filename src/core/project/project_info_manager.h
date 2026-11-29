#ifndef CREMNIY_PROJECT_INFO_MANAGER_H
#define CREMNIY_PROJECT_INFO_MANAGER_H

#include <stdbool.h>
#include <stddef.h>

#ifndef CREMNIY_DEFAULT_PROJECT_INFO_FILE
#define CREMNIY_DEFAULT_PROJECT_INFO_FILE "project.cremniy"
#endif

typedef struct CremFileContext CremFileContext;
typedef struct CremJsonObject CremJsonObject;
typedef struct ProjectInfoManager ProjectInfoManager;

typedef struct {
    char *name;
    char *language;
    char *buildCommand;
    char *path;
} ProjectInfo;

typedef struct {
    CremFileContext *(*file_context_new)(const char *path, void *user_data);
    void (*file_context_free)(CremFileContext *ctx, void *user_data);
    CremJsonObject *(*load_json)(CremFileContext *ctx, void *user_data);
    bool (*json_is_empty)(const CremJsonObject *obj, void *user_data);
    void (*json_free)(CremJsonObject *obj, void *user_data);
    bool (*save_json)(CremFileContext *ctx, const CremJsonObject *obj, void *user_data);
    CremJsonObject *(*project_info_to_json)(const ProjectInfo *info, void *user_data);
    bool (*project_info_from_json)(const CremJsonObject *obj,
                                   ProjectInfo *out_info,
                                   void *user_data);
} ProjectInfoManagerOps;

struct ProjectInfoManager {
    const char *project_info_file_name;
    ProjectInfoManagerOps ops;
    void *user_data;
};

void ProjectInfo_init(ProjectInfo *info);
void ProjectInfo_free(ProjectInfo *info);
bool ProjectInfo_setFields(ProjectInfo *info,
                           const char *name,
                           const char *language,
                           const char *buildCommand,
                           const char *path);

void ProjectInfoManager_init(ProjectInfoManager *mgr,
                             const char *project_info_file_name,
                             const ProjectInfoManagerOps *ops,
                             void *user_data);

char *ProjectInfoManager_projectInfoFilePath(const ProjectInfoManager *mgr,
                                             const char *project_path);

bool ProjectInfoManager_loadProjectInfo(const ProjectInfoManager *mgr,
                                        const char *project_path,
                                        ProjectInfo *out_info);

bool ProjectInfoManager_saveProjectInfo(const ProjectInfoManager *mgr,
                                        const ProjectInfo *proj_info);

#endif /* CREMNIY_PROJECT_INFO_MANAGER_H */
