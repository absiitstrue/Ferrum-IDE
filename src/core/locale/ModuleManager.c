#define _POSIX_C_SOURCE 200809L

#include "ModuleManager.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static char *crem_strdup_trimmed(const char *src) {
    if (!src) {
        src = "";
    }
    while (*src && isspace((unsigned char)*src)) {
        ++src;
    }
    const char *end = src + strlen(src);
    while (end > src && isspace((unsigned char)*(end - 1))) {
        --end;
    }
    size_t len = (size_t)(end - src);
    char *out = malloc(len + 1);
    if (!out) {
        return NULL;
    }
    memcpy(out, src, len);
    out[len] = '\0';
    return out;
}

static CremModuleGroup *find_group_mut(ModuleManager *mm, const char *trimmed_group) {
    if (!mm || !trimmed_group) {
        return NULL;
    }
    for (size_t i = 0; i < mm->group_count; ++i) {
        if (mm->groups[i].group && strcmp(mm->groups[i].group, trimmed_group) == 0) {
            return &mm->groups[i];
        }
    }
    return NULL;
}

static const CremModuleGroup *find_group_const(const ModuleManager *mm, const char *trimmed_group) {
    if (!mm || !trimmed_group) {
        return NULL;
    }
    for (size_t i = 0; i < mm->group_count; ++i) {
        if (mm->groups[i].group && strcmp(mm->groups[i].group, trimmed_group) == 0) {
            return &mm->groups[i];
        }
    }
    return NULL;
}

static int compare_group_names(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    bool empty_a = (!sa || sa[0] == '\0');
    bool empty_b = (!sb || sb[0] == '\0');
    bool non_empty_a = !empty_a;
    bool non_empty_b = !empty_b;

    if (non_empty_a != non_empty_b) {
        return non_empty_a ? -1 : 1;
    }
    return strcmp(sa ? sa : "", sb ? sb : "");
}

ModuleManager *ModuleManager_instance(void) {
    static ModuleManager inst = {NULL, 0, 0};
    return &inst;
}

bool ModuleManager_registerModule(ModuleManager *mm,
                                  const char *group,
                                  CremModuleNameFn name,
                                  void *name_user_data,
                                  CremModuleCreatorFn creator,
                                  void *creator_user_data,
                                  int position) {
    if (!mm || !creator) {
        return false;
    }

    char *trimmed = crem_strdup_trimmed(group);
    if (!trimmed) {
        return false;
    }

    CremModuleGroup *grp = find_group_mut(mm, trimmed);
    if (!grp) {
        if (mm->group_count == mm->group_cap) {
            size_t new_cap = mm->group_cap == 0 ? 8 : mm->group_cap * 2;
            CremModuleGroup *new_groups = realloc(mm->groups, new_cap * sizeof(*new_groups));
            if (!new_groups) {
                free(trimmed);
                return false;
            }
            mm->groups = new_groups;
            mm->group_cap = new_cap;
        }
        grp = &mm->groups[mm->group_count];
        grp->group = trimmed;
        grp->items = NULL;
        grp->count = 0;
        grp->cap = 0;
        mm->group_count += 1;
    } else {
        free(trimmed);
    }

    if (grp->count == grp->cap) {
        size_t new_cap = grp->cap == 0 ? 4 : grp->cap * 2;
        CremModuleDescription *new_items = realloc(grp->items, new_cap * sizeof(*new_items));
        if (!new_items) {
            return false;
        }
        grp->items = new_items;
        grp->cap = new_cap;
    }

    CremModuleDescription desc = {
        .creator = creator,
        .creator_user_data = creator_user_data,
        .name = name,
        .name_user_data = name_user_data,
        .position = position
    };

    grp->items[grp->count] = desc;
    grp->count += 1;
    return true;
}

void *ModuleManager_create(const ModuleManager *mm, const char *group, size_t index) {
    char *trimmed = crem_strdup_trimmed(group);
    if (!trimmed) {
        return NULL;
    }

    const CremModuleGroup *grp = find_group_const(mm, trimmed);
    free(trimmed);

    if (!grp || index >= grp->count || !grp->items[index].creator) {
        return NULL;
    }

    return grp->items[index].creator(grp->items[index].creator_user_data);
}

const CremModuleDescription *ModuleManager_getByGroup(const ModuleManager *mm,
                                                      const char *group,
                                                      size_t *out_count) {
    if (out_count) {
        *out_count = 0;
    }
    char *trimmed = crem_strdup_trimmed(group);
    if (!trimmed) {
        return NULL;
    }

    const CremModuleGroup *grp = find_group_const(mm, trimmed);
    free(trimmed);

    if (!grp) {
        return NULL;
    }
    if (out_count) {
        *out_count = grp->count;
    }
    return grp->items;
}

char **ModuleManager_getGroups(const ModuleManager *mm, size_t *out_count) {
    if (out_count) {
        *out_count = 0;
    }
    if (!mm || mm->group_count == 0) {
        return NULL;
    }

    char **keys = calloc(mm->group_count, sizeof(*keys));
    if (!keys) {
        return NULL;
    }

    for (size_t i = 0; i < mm->group_count; ++i) {
        const char *g = mm->groups[i].group ? mm->groups[i].group : "";
        size_t len = strlen(g);
        keys[i] = malloc(len + 1);
        if (!keys[i]) {
            ModuleManager_freeGroups(keys, mm->group_count);
            return NULL;
        }
        memcpy(keys[i], g, len + 1);
    }

    qsort(keys, mm->group_count, sizeof(*keys), compare_group_names);
    if (out_count) {
        *out_count = mm->group_count;
    }
    return keys;
}

void ModuleManager_freeGroups(char **groups, size_t count) {
    if (!groups) {
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        free(groups[i]);
    }
    free(groups);
}

void ModuleManager_destroy(ModuleManager *mm) {
    if (!mm) {
        return;
    }
    for (size_t i = 0; i < mm->group_count; ++i) {
        free(mm->groups[i].group);
        free(mm->groups[i].items);
    }
    free(mm->groups);
    mm->groups = NULL;
    mm->group_count = 0;
    mm->group_cap = 0;
}
