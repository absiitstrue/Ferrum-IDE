#define _POSIX_C_SOURCE 200809L

#include "project_info_manager.h"

#include <stdlib.h>
#include <string.h>

static char *crem_strdup_safe(const char *src) {
    if (!src) {
        src = "";
    }
    size_t len = strlen(src);
    char *copy = malloc(len + 1);
    if (!copy) {
        return NULL;
    }
    memcpy(copy, src, len + 1);
    return copy;
}

static char *crem_join_path(const char *dir, const char *file_name) {
    if (!dir) {
        dir = "";
    }
    if (!file_name) {
        file_name = "";
    }

    size_t dir_len = strlen(dir);
    size_t file_len = strlen(file_name);
    bool need_sep = (dir_len > 0 && dir[dir_len - 1] != '/' &&
                     file_len > 0 && file_name[0] != '/');

    size_t total = dir_len + (need_sep ? 1 : 0) + file_len;
    char *out = malloc(total + 1);
    if (!out) {
        return NULL;
    }

    memcpy(out, dir, dir_len);
    size_t pos = dir_len;
    if (need_sep) {
        out[pos++] = '/';
    }
    memcpy(out + pos, file_name, file_len);
    out[total] = '\0';
    return out;
}

void ProjectInfo_init(ProjectInfo *info) {
    if (!info) {
        return;
    }
    memset(info, 0, sizeof(*info));
}

void ProjectInfo_free(ProjectInfo *info) {
    if (!info) {
        return;
    }
    free(info->name);
    free(info->language);
    free(info->buildCommand);
    free(info->path);
    memset(info, 0, sizeof(*info));
}

bool ProjectInfo_setFields(ProjectInfo *info,
                           const char *name,
                           const char *language,
                           const char *buildCommand,
                           const char *path) {
    if (!info) {
        return false;
    }

    char *n = crem_strdup_safe(name);
    char *l = crem_strdup_safe(language);
    char *b = crem_strdup_safe(buildCommand ? buildCommand : "");
    char *p = crem_strdup_safe(path);

    if (!n || !l || !b || !p) {
        free(n);
        free(l);
        free(b);
        free(p);
        return false;
    }

    ProjectInfo_free(info);
    info->name = n;
    info->language = l;
    info->buildCommand = b;
    info->path = p;
    return true;
}

void ProjectInfoManager_init(ProjectInfoManager *mgr,
                             const char *project_info_file_name,
                             const ProjectInfoManagerOps *ops,
                             void *user_data) {
    if (!mgr) {
        return;
    }
    memset(mgr, 0, sizeof(*mgr));
    mgr->project_info_file_name =
        (project_info_file_name && project_info_file_name[0] != '\0')
            ? project_info_file_name
            : CREMNIY_DEFAULT_PROJECT_INFO_FILE;
    if (ops) {
        mgr->ops = *ops;
    }
    mgr->user_data = user_data;
}

char *ProjectInfoManager_projectInfoFilePath(const ProjectInfoManager *mgr,
                                             const char *project_path) {
    const char *file_name = (mgr && mgr->project_info_file_name && mgr->project_info_file_name[0] != '\0')
                                ? mgr->project_info_file_name
                                : CREMNIY_DEFAULT_PROJECT_INFO_FILE;
    if (!project_path) {
        return NULL;
    }
    return crem_join_path(project_path, file_name);
}

bool ProjectInfoManager_loadProjectInfo(const ProjectInfoManager *mgr,
                                        const char *project_path,
                                        ProjectInfo *out_info) {
    if (!mgr || !project_path || !out_info) {
        return false;
    }
    if (!mgr->ops.file_context_new || !mgr->ops.load_json ||
        !mgr->ops.json_is_empty || !mgr->ops.project_info_from_json) {
        return false;
    }

    char *full_path = ProjectInfoManager_projectInfoFilePath(mgr, project_path);
    if (!full_path) {
        return false;
    }

    CremFileContext *fctx = mgr->ops.file_context_new(full_path, mgr->user_data);
    free(full_path);
    if (!fctx) {
        return false;
    }

    CremJsonObject *json_obj = mgr->ops.load_json(fctx, mgr->user_data);
    if (!json_obj || mgr->ops.json_is_empty(json_obj, mgr->user_data)) {
        if (json_obj && mgr->ops.json_free) {
            mgr->ops.json_free(json_obj, mgr->user_data);
        }
        if (mgr->ops.file_context_free) {
            mgr->ops.file_context_free(fctx, mgr->user_data);
        }
        return false;
    }

    bool ok = mgr->ops.project_info_from_json(json_obj, out_info, mgr->user_data);

    if (mgr->ops.json_free) {
        mgr->ops.json_free(json_obj, mgr->user_data);
    }
    if (mgr->ops.file_context_free) {
        mgr->ops.file_context_free(fctx, mgr->user_data);
    }
    return ok;
}

bool ProjectInfoManager_saveProjectInfo(const ProjectInfoManager *mgr,
                                        const ProjectInfo *proj_info) {
    if (!mgr || !proj_info || !proj_info->path) {
        return false;
    }
    if (!mgr->ops.file_context_new || !mgr->ops.project_info_to_json || !mgr->ops.save_json) {
        return false;
    }

    char *full_path = ProjectInfoManager_projectInfoFilePath(mgr, proj_info->path);
    if (!full_path) {
        return false;
    }

    CremFileContext *fctx = mgr->ops.file_context_new(full_path, mgr->user_data);
    free(full_path);
    if (!fctx) {
        return false;
    }

    CremJsonObject *json_obj = mgr->ops.project_info_to_json(proj_info, mgr->user_data);
    bool saved = false;
    if (json_obj) {
        saved = mgr->ops.save_json(fctx, json_obj, mgr->user_data);
        if (mgr->ops.json_free) {
            mgr->ops.json_free(json_obj, mgr->user_data);
        }
    }

    if (mgr->ops.file_context_free) {
        mgr->ops.file_context_free(fctx, mgr->user_data);
    }
    return saved;
}
