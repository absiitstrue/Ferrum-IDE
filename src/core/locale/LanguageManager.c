#define _POSIX_C_SOURCE 200809L

#include "LanguageManager.h"

#include <stdlib.h>
#include <string.h>

#ifndef APP_LANGUAGES
#define APP_LANGUAGES "en;ru;de"
#endif

static size_t count_char(const char *str, char ch) {
    if (!str) {
        return 0;
    }
    size_t cnt = 0;
    while (*str) {
        if (*str == ch) {
            ++cnt;
        }
        ++str;
    }
    return cnt;
}

static void free_string_list(char **items, size_t count) {
    if (!items) {
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        free(items[i]);
    }
    free(items);
}

LanguageManager *LanguageManager_instance(void) {
    static LanguageManager instance = {NULL, NULL};
    return &instance;
}

void LanguageManager_loadUserDefaultLocale(LanguageManager *lm) {
    (void)lm;
}

void LanguageManager_setLocale(LanguageManager *lm, const char *locale) {
    (void)lm;
    (void)locale;
}

const char *LanguageManager_translationsPath(void) {
    return "";
}

char **LanguageManager_supportedLanguages(size_t *out_count) {
    if (!out_count) {
        return NULL;
    }
    *out_count = 0;

    const char *src = APP_LANGUAGES;
    if (!src) {
        return NULL;
    }

    size_t parts = count_char(src, ';') + 1;
    char **list = malloc((parts + 1) * sizeof(*list));
    if (!list) {
        return NULL;
    }

    size_t idx = 0;
    while (*src) {
        const char *start = src;
        while (*src && *src != ';') {
            ++src;
        }
        size_t len = (size_t)(src - start);
        char *token = malloc(len + 1);
        if (!token) {
            free_string_list(list, idx);
            return NULL;
        }
        memcpy(token, start, len);
        token[len] = '\0';
        list[idx++] = token;

        if (*src == ';') {
            ++src;
        }
    }

    list[idx] = NULL;
    *out_count = idx;
    return list;
}
