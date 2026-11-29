#define _POSIX_C_SOURCE 200809L

#include "projects_history_manager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static char *crem_strdup(const char *s) {
    if (!s) {
        s = "";
    }
    size_t len = strlen(s);
    char *out = malloc(len + 1);
    if (!out) {
        return NULL;
    }
    memcpy(out, s, len + 1);
    return out;
}

static char *default_iso_time_now(void *user_data) {
    (void)user_data;
    time_t now = time(NULL);
    struct tm tm_buf;
    if (!localtime_r(&now, &tm_buf)) {
        return crem_strdup("");
    }
    char buf[64];
    if (strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S%z", &tm_buf) == 0) {
        return crem_strdup("");
    }
    return crem_strdup(buf);
}

static bool default_dir_exists(const char *path, void *user_data) {
    (void)user_data;
    if (!path || path[0] == '\0') {
        return false;
    }
    struct stat st;
    if (stat(path, &st) != 0) {
        return false;
    }
    return S_ISDIR(st.st_mode);
}

static char *default_history_path(const ProjectsHistoryManager *mgr, void *user_data) {
    (void)mgr;
    (void)user_data;
    const char *xdg_data = getenv("XDG_DATA_HOME");
    const char *home = getenv("HOME");
    char base[1024];

    if (xdg_data && xdg_data[0] != '\0') {
        snprintf(base, sizeof(base), "%s/cremniy", xdg_data);
    } else if (home && home[0] != '\0') {
        snprintf(base, sizeof(base), "%s/.local/share/cremniy", home);
    } else {
        snprintf(base, sizeof(base), ".");
    }

    size_t blen = strlen(base);
    const char *suffix = "/recent_projects.json";
    size_t slen = strlen(suffix);
    char *out = malloc(blen + slen + 1);
    if (!out) {
        return NULL;
    }
    memcpy(out, base, blen);
    memcpy(out + blen, suffix, slen + 1);
    return out;
}

void RecentProject_init(RecentProject *proj) {
    if (!proj) {
        return;
    }
    memset(proj, 0, sizeof(*proj));
}

void RecentProject_free(RecentProject *proj) {
    if (!proj) {
        return;
    }
    free(proj->path);
    free(proj->name);
    free(proj->language);
    free(proj->lastOpenedAt);
    memset(proj, 0, sizeof(*proj));
}

bool RecentProject_set(RecentProject *proj,
                       const char *path,
                       const char *name,
                       const char *language,
                       const char *lastOpenedAt) {
    if (!proj) {
        return false;
    }
    char *p = crem_strdup(path);
    char *n = crem_strdup(name);
    char *l = crem_strdup(language);
    char *t = crem_strdup(lastOpenedAt);
    if (!p || !n || !l || !t) {
        free(p);
        free(n);
        free(l);
        free(t);
        return false;
    }
    RecentProject_free(proj);
    proj->path = p;
    proj->name = n;
    proj->language = l;
    proj->lastOpenedAt = t;
    return true;
}

bool RecentProject_clone(RecentProject *dst, const RecentProject *src) {
    if (!dst || !src) {
        return false;
    }
    return RecentProject_set(dst, src->path, src->name, src->language, src->lastOpenedAt);
}

void RecentProjectList_init(RecentProjectList *list) {
    if (!list) {
        return;
    }
    memset(list, 0, sizeof(*list));
}

void RecentProjectList_free(RecentProjectList *list) {
    if (!list) {
        return;
    }
    for (size_t i = 0; i < list->count; ++i) {
        RecentProject_free(&list->items[i]);
    }
    free(list->items);
    memset(list, 0, sizeof(*list));
}

static bool list_ensure_cap(RecentProjectList *list, size_t min_cap) {
    if (list->cap >= min_cap) {
        return true;
    }
    size_t new_cap = list->cap == 0 ? 8 : list->cap * 2;
    while (new_cap < min_cap) {
        new_cap *= 2;
    }
    RecentProject *new_items = realloc(list->items, new_cap * sizeof(*new_items));
    if (!new_items) {
        return false;
    }
    list->items = new_items;
    list->cap = new_cap;
    return true;
}

bool RecentProjectList_append(RecentProjectList *list, const RecentProject *proj) {
    if (!list || !proj) {
        return false;
    }
    if (!list_ensure_cap(list, list->count + 1)) {
        return false;
    }
    RecentProject_init(&list->items[list->count]);
    if (!RecentProject_clone(&list->items[list->count], proj)) {
        return false;
    }
    list->count += 1;
    return true;
}

bool RecentProjectList_prepend(RecentProjectList *list, const RecentProject *proj) {
    if (!list || !proj) {
        return false;
    }
    if (!list_ensure_cap(list, list->count + 1)) {
        return false;
    }
    memmove(&list->items[1], &list->items[0], list->count * sizeof(RecentProject));
    RecentProject_init(&list->items[0]);
    if (!RecentProject_clone(&list->items[0], proj)) {
        memmove(&list->items[0], &list->items[1], list->count * sizeof(RecentProject));
        return false;
    }
    list->count += 1;
    return true;
}

bool RecentProjectList_removeAt(RecentProjectList *list, size_t index) {
    if (!list || index >= list->count) {
        return false;
    }
    RecentProject_free(&list->items[index]);
    if (index + 1 < list->count) {
        memmove(&list->items[index],
                &list->items[index + 1],
                (list->count - index - 1) * sizeof(RecentProject));
    }
    list->count -= 1;
    return true;
}

void ProjectsHistoryManager_init(ProjectsHistoryManager *mgr,
                                 size_t max_length,
                                 const ProjectsHistoryManagerOps *ops,
                                 void *user_data) {
    if (!mgr) {
        return;
    }
    memset(mgr, 0, sizeof(*mgr));
    mgr->max_length = max_length > 0 ? max_length : CREMNIY_RECENT_PROJECTS_MAX_LENGTH;
    if (ops) {
        mgr->ops = *ops;
    }
    if (!mgr->ops.get_default_path_location) {
        mgr->ops.get_default_path_location = default_history_path;
    }
    if (!mgr->ops.dir_exists) {
        mgr->ops.dir_exists = default_dir_exists;
    }
    if (!mgr->ops.current_iso_time) {
        mgr->ops.current_iso_time = default_iso_time_now;
    }
    mgr->user_data = user_data;
}

char *ProjectsHistoryManager_getDefaultPathLocation(const ProjectsHistoryManager *mgr) {
    if (!mgr || !mgr->ops.get_default_path_location) {
        return default_history_path(mgr, NULL);
    }
    return mgr->ops.get_default_path_location(mgr, mgr->user_data);
}

bool ProjectsHistoryManager_loadRawProjectsHistory(const ProjectsHistoryManager *mgr,
                                                   RecentProjectList *out_list) {
    if (!mgr || !out_list || !mgr->ops.load_raw_history) {
        return false;
    }
    char *path = ProjectsHistoryManager_getDefaultPathLocation(mgr);
    if (!path) {
        return false;
    }
    bool ok = mgr->ops.load_raw_history(mgr, path, out_list, mgr->user_data);
    free(path);
    return ok;
}

bool ProjectsHistoryManager_saveRawProjectsHistory(const ProjectsHistoryManager *mgr,
                                                   const RecentProjectList *projects) {
    if (!mgr || !projects || !mgr->ops.save_raw_history) {
        return false;
    }
    char *path = ProjectsHistoryManager_getDefaultPathLocation(mgr);
    if (!path) {
        return false;
    }
    bool ok = mgr->ops.save_raw_history(mgr, path, projects, mgr->user_data);
    free(path);
    return ok;
}

bool ProjectsHistoryManager_loadProjectsHistory(const ProjectsHistoryManager *mgr,
                                                RecentProjectList *out_list) {
    if (!mgr || !out_list) {
        return false;
    }
    ProjectsHistoryManager_checkDirectoryExists(mgr);
    return ProjectsHistoryManager_loadRawProjectsHistory(mgr, out_list);
}

bool ProjectsHistoryManager_saveProjectHistory(const ProjectsHistoryManager *mgr,
                                               const RecentProject *project) {
    if (!mgr || !project) {
        return false;
    }

    RecentProjectList list;
    RecentProjectList_init(&list);
    ProjectsHistoryManager_loadProjectsHistory(mgr, &list);

    if (project->path) {
        for (size_t i = 0; i < list.count; ++i) {
            if (list.items[i].path && strcmp(list.items[i].path, project->path) == 0) {
                RecentProjectList_removeAt(&list, i);
                break;
            }
        }
    }

    RecentProject updated;
    RecentProject_init(&updated);
    if (!RecentProject_clone(&updated, project)) {
        RecentProjectList_free(&list);
        return false;
    }

    char *iso_time = mgr->ops.current_iso_time(mgr->user_data);
    if (iso_time) {
        free(updated.lastOpenedAt);
        updated.lastOpenedAt = iso_time;
    }

    if (!RecentProjectList_prepend(&list, &updated)) {
        RecentProject_free(&updated);
        RecentProjectList_free(&list);
        return false;
    }
    RecentProject_free(&updated);

    while (list.count > mgr->max_length) {
        RecentProjectList_removeAt(&list, list.count - 1);
    }

    bool saved = ProjectsHistoryManager_saveRawProjectsHistory(mgr, &list);
    RecentProjectList_free(&list);
    return saved;
}

bool ProjectsHistoryManager_checkDirectoryExists(const ProjectsHistoryManager *mgr) {
    if (!mgr || !mgr->ops.load_raw_history || !mgr->ops.save_raw_history) {
        return false;
    }

    RecentProjectList raw;
    RecentProjectList_init(&raw);
    if (!ProjectsHistoryManager_loadRawProjectsHistory(mgr, &raw)) {
        RecentProjectList_free(&raw);
        return false;
    }

    RecentProjectList valid;
    RecentProjectList_init(&valid);
    for (size_t i = 0; i < raw.count; ++i) {
        if (raw.items[i].path && mgr->ops.dir_exists(raw.items[i].path, mgr->user_data)) {
            RecentProjectList_append(&valid, &raw.items[i]);
        }
    }

    bool saved = ProjectsHistoryManager_saveRawProjectsHistory(mgr, &valid);
    RecentProjectList_free(&valid);
    RecentProjectList_free(&raw);
    return saved;
}

bool ProjectsHistoryManager_removeProjectFromHistory(const ProjectsHistoryManager *mgr,
                                                     const char *project_path) {
    if (!mgr || !project_path) {
        return false;
    }

    RecentProjectList list;
    RecentProjectList_init(&list);
    if (!ProjectsHistoryManager_loadProjectsHistory(mgr, &list)) {
        RecentProjectList_free(&list);
        return false;
    }

    for (size_t i = 0; i < list.count; ++i) {
        if (list.items[i].path && strcmp(list.items[i].path, project_path) == 0) {
            RecentProjectList_removeAt(&list, i);
            break;
        }
    }

    bool saved = ProjectsHistoryManager_saveRawProjectsHistory(mgr, &list);
    RecentProjectList_free(&list);
    return saved;
}
