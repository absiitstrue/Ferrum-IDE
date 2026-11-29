#ifndef CREMNIY_MODULEMANAGER_H
#define CREMNIY_MODULEMANAGER_H

#include <stdbool.h>
#include <stddef.h>

typedef void *(*CremModuleCreatorFn)(void *user_data);
typedef const char *(*CremModuleNameFn)(void *user_data);

typedef struct {
    CremModuleCreatorFn creator;
    void *creator_user_data;
    CremModuleNameFn name;
    void *name_user_data;
    int position;
} CremModuleDescription;

typedef struct {
    char *group;
    CremModuleDescription *items;
    size_t count;
    size_t cap;
} CremModuleGroup;

typedef struct {
    CremModuleGroup *groups;
    size_t group_count;
    size_t group_cap;
} ModuleManager;

ModuleManager *ModuleManager_instance(void);

bool ModuleManager_registerModule(ModuleManager *mm,
                                  const char *group,
                                  CremModuleNameFn name,
                                  void *name_user_data,
                                  CremModuleCreatorFn creator,
                                  void *creator_user_data,
                                  int position);

void *ModuleManager_create(const ModuleManager *mm, const char *group, size_t index);

const CremModuleDescription *ModuleManager_getByGroup(const ModuleManager *mm,
                                                      const char *group,
                                                      size_t *out_count);

char **ModuleManager_getGroups(const ModuleManager *mm, size_t *out_count);
void ModuleManager_freeGroups(char **groups, size_t count);
void ModuleManager_destroy(ModuleManager *mm);

#endif /* CREMNIY_MODULEMANAGER_H */
