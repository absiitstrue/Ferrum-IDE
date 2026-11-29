#ifndef CREMNIY_LANGUAGE_MANAGER_H
#define CREMNIY_LANGUAGE_MANAGER_H

#include <stddef.h>

#ifndef APP_LANGUAGES
#define APP_LANGUAGES "en;ru;de"
#endif

typedef struct {
    void *base_translator;
    void *translator;
} LanguageManager;

LanguageManager *LanguageManager_instance(void);
void LanguageManager_loadUserDefaultLocale(LanguageManager *lm);
void LanguageManager_setLocale(LanguageManager *lm, const char *locale);
const char *LanguageManager_translationsPath(void);
char **LanguageManager_supportedLanguages(size_t *out_count);
void LanguageManager_freeSupportedLanguages(char **languages);

#endif /* CREMNIY_LANGUAGE_MANAGER_H */
