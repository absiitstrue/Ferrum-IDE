#ifndef CREMNIY_SETTINGS_REGISTRY_H
#define CREMNIY_SETTINGS_REGISTRY_H

#include <stdbool.h>
#include <stddef.h>

typedef struct CremSettingValue CremSettingValue;
typedef struct CremSettingsPage CremSettingsPage;
typedef struct CremModuleOptionDescriptor CremModuleOptionDescriptor;
typedef struct CremSettingsPageDescriptor CremSettingsPageDescriptor;
typedef struct CremSettingsRegistry CremSettingsRegistry;

struct CremModuleOptionDescriptor {
    char *key;
    char *type_name;
    char *default_value;
    bool notify;
};

typedef struct {
    CremSettingValue *(*clone_value)(const CremSettingValue *val, void *user_data);
    void (*free_value)(CremSettingValue *val, void *user_data);
    void (*on_warn)(const char *message, void *user_data);
} CremSettingsRegistryOps;

struct CremSettingsPageDescriptor {
    char *page_id;
    char *category_id;
    char *(*category_title)(void *user_data);
    void *category_title_user_data;
    int category_order;
    char *(*page_title)(void *user_data);
    void *page_title_user_data;
    int page_order;
    char *owner_id;
    CremSettingsPage *(*create_page)(void *parent_widget, void *user_data);
    void *create_page_user_data;
    CremModuleOptionDescriptor *module_options;
    size_t module_option_count;
};

struct CremSettingsRegistry {
    CremSettingsRegistryOps ops;
    void *user_data;
    CremSettingsPageDescriptor *pages;
    size_t page_count;
    size_t page_cap;
};

CremSettingsRegistry *CremSettingsRegistry_instance(void);

void CremSettingsRegistry_init(CremSettingsRegistry *reg,
                               const CremSettingsRegistryOps *ops,
                               void *user_data);
void CremSettingsRegistry_free(CremSettingsRegistry *reg);

void CremModuleOptionDescriptor_init(CremModuleOptionDescriptor *opt);
void CremModuleOptionDescriptor_free(CremSettingsRegistry *reg, CremModuleOptionDescriptor *opt);
bool CremModuleOptionDescriptor_set(CremModuleOptionDescriptor *opt,
                                    const char *key,
                                    const char *type_name,
                                    const char *default_value);

void CremSettingsPageDescriptor_init(CremSettingsPageDescriptor *desc);
void CremSettingsPageDescriptor_free(CremSettingsRegistry *reg, CremSettingsPageDescriptor *desc);

bool CremSettingsRegistry_registerPage(CremSettingsRegistry *reg,
                                       const CremSettingsPageDescriptor *descriptor);
bool CremSettingsRegistry_registerModulePage(CremSettingsRegistry *reg,
                                             const char *module_id,
                                             const CremSettingsPageDescriptor *descriptor);

size_t CremSettingsRegistry_pages(const CremSettingsRegistry *reg,
                                  CremSettingsPageDescriptor **out_pages);

size_t CremSettingsRegistry_moduleOptionKeys(const CremSettingsRegistry *reg,
                                           char ***out_keys);
void CremSettingsRegistry_freeStringList(char **list, size_t count);

#endif /* CREMNIY_SETTINGS_REGISTRY_H */
