#ifndef CREMNIY_APPSETTINGS_H
#define CREMNIY_APPSETTINGS_H

#include <stdbool.h>
#include <stddef.h>

#ifndef CREMNIY_APPSETTINGS_KEY_LANGUAGE
#define CREMNIY_APPSETTINGS_KEY_LANGUAGE "application/language"
#endif

#ifndef CREMNIY_APPSETTINGS_KEY_EXCLUDED_PATTERNS
#define CREMNIY_APPSETTINGS_KEY_EXCLUDED_PATTERNS "workspace/files/excludedPatterns"
#endif

typedef struct CremAppSettings CremAppSettings;
typedef struct CremSettingValue CremSettingValue;
typedef struct CremSettingsNotifier CremSettingsNotifier;

typedef struct {
    char **items;
    size_t count;
    size_t cap;
} CremStringList;

typedef struct {
    void (*on_excluded_patterns_changed)(CremSettingsNotifier *notifier, void *user_data);
    void (*on_setting_changed)(CremSettingsNotifier *notifier,
                               const char *key,
                               void *user_data);
} CremSettingsNotifierOps;

struct CremSettingsNotifier {
    CremSettingsNotifierOps ops;
    void *user_data;
};

typedef struct {
    CremSettingValue *(*get_value)(CremAppSettings *st,
                                   const char *key,
                                   const CremSettingValue *default_value,
                                   void *user_data);
    bool (*set_value)(CremAppSettings *st,
                      const char *key,
                      const CremSettingValue *value,
                      void *user_data);
    bool (*contains)(CremAppSettings *st, const char *key, void *user_data);
    bool (*sync)(CremAppSettings *st, void *user_data);

    char *(*value_to_string_trim)(const CremSettingValue *value, void *user_data);
    char *(*value_to_string_raw)(const CremSettingValue *value, void *user_data);
    CremSettingValue *(*value_from_string)(const char *str, void *user_data);
    void (*value_free)(CremSettingValue *value, void *user_data);

    size_t (*get_module_keys)(void *user_data, char ***out_keys);
    bool (*file_is_regular)(const char *file_path, void *user_data);
    bool (*export_ini_file)(CremAppSettings *st,
                            const char *file_path,
                            const char *const *keys,
                            size_t key_count,
                            void *user_data);
    bool (*import_ini_file)(CremAppSettings *st,
                            const char *file_path,
                            const char *const *keys,
                            size_t key_count,
                            char ***out_changed_keys,
                            size_t *out_changed_count,
                            void *user_data);
} CremAppSettingsOps;

struct CremAppSettings {
    CremAppSettingsOps ops;
    CremSettingsNotifier *notifier;
    void *user_data;
};

void CremSettingsNotifier_init(CremSettingsNotifier *notifier,
                               const CremSettingsNotifierOps *ops,
                               void *user_data);
void CremSettingsNotifier_emitExcludedPatternsChanged(CremSettingsNotifier *notifier);
void CremSettingsNotifier_emitSettingChanged(CremSettingsNotifier *notifier, const char *key);

void CremStringList_init(CremStringList *list);
void CremStringList_free(CremStringList *list);
bool CremStringList_append(CremStringList *list, const char *str);
void CremStringList_removeAll(CremStringList *list, const char *target);

void CremAppSettings_init(CremAppSettings *st,
                          const CremAppSettingsOps *ops,
                          CremSettingsNotifier *notifier,
                          void *user_data);

const char *CremAppSettings_keyLanguage(void);
const char *CremAppSettings_keyExcludedPatterns(void);

char *CremAppSettings_language(CremAppSettings *st);
bool CremAppSettings_setLanguage(CremAppSettings *st, const char *locale);

bool CremAppSettings_excludedPatterns(CremAppSettings *st, CremStringList *out_list);
bool CremAppSettings_setExcludedPatterns(CremAppSettings *st, const CremStringList *patterns);

CremSettingValue *CremAppSettings_value(CremAppSettings *st,
                                        const char *key,
                                        const CremSettingValue *default_value);
bool CremAppSettings_setValue(CremAppSettings *st,
                              const char *key,
                              const CremSettingValue *value);
bool CremAppSettings_contains(CremAppSettings *st, const char *key);
bool CremAppSettings_sync(CremAppSettings *st);

bool CremAppSettings_exportToIni(CremAppSettings *st, const char *file_path, char **out_error);
bool CremAppSettings_importFromIni(CremAppSettings *st, const char *file_path, char **out_error);

#endif /* CREMNIY_APPSETTINGS_H */
