#define _POSIX_C_SOURCE 200809L

#include "settingsregistry.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static char *crem_reg_strdup(const char *s) {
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

static char *crem_reg_trim_dup(const char *s) {
    if (!s) {
        return crem_reg_strdup("");
    }
    while (*s && isspace((unsigned char)*s)) {
        s++;
    }
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        len--;
    }
    char *out = malloc(len + 1);
    if (!out) {
        return NULL;
    }
    memcpy(out, s, len);
    out[len] = '\0';
    return out;
}

static void reg_warn(const CremSettingsRegistry *reg, const char *msg) {
    if (reg && reg->ops.on_warn && msg) {
        reg->ops.on_warn(msg, reg->user_data);
    }
}

CremSettingsRegistry *CremSettingsRegistry_instance(void) {
    static CremSettingsRegistry singleton;
    static bool initialized = false;
    if (!initialized) {
        CremSettingsRegistry_init(&singleton, NULL, NULL);
        initialized = true;
    }
    return &singleton;
}

void CremModuleOptionDescriptor_init(CremModuleOptionDescriptor *opt) {
    if (!opt) {
        return;
    }
    memset(opt, 0, sizeof(*opt));
}

void CremModuleOptionDescriptor_free(CremSettingsRegistry *reg, CremModuleOptionDescriptor *opt) {
    (void)reg;
    if (!opt) {
        return;
    }
    free(opt->key);
    free(opt->type_name);
    free(opt->default_value);
    memset(opt, 0, sizeof(*opt));
}

bool CremModuleOptionDescriptor_set(CremModuleOptionDescriptor *opt,
                                    const char *key,
                                    const char *type_name,
                                    const char *default_value) {
    if (!opt) {
        return false;
    }
    char *k = crem_reg_strdup(key);
    char *t = crem_reg_strdup(type_name);
    char *d = crem_reg_strdup(default_value);
    if (!k || !t || !d) {
        free(k);
        free(t);
        free(d);
        return false;
    }
    CremModuleOptionDescriptor_free(NULL, opt);
    opt->key = k;
    opt->type_name = t;
    opt->default_value = d;
    return true;
}

void CremSettingsPageDescriptor_init(CremSettingsPageDescriptor *desc) {
    if (!desc) {
        return;
    }
    memset(desc, 0, sizeof(*desc));
}

void CremSettingsPageDescriptor_free(CremSettingsRegistry *reg, CremSettingsPageDescriptor *desc) {
    if (!desc) {
        return;
    }
    free(desc->category_id);
    free(desc->page_id);
    free(desc->owner_id);
    for (size_t i = 0; i < desc->module_option_count; ++i) {
        CremModuleOptionDescriptor_free(reg, &desc->module_options[i]);
    }
    free(desc->module_options);
    memset(desc, 0, sizeof(*desc));
}

static bool clone_page_descriptor(CremSettingsPageDescriptor *dst,
                                  const CremSettingsPageDescriptor *src) {
    CremSettingsPageDescriptor_init(dst);
    dst->category_id = crem_reg_strdup(src->category_id);
    dst->page_id = crem_reg_strdup(src->page_id);
    dst->owner_id = crem_reg_strdup(src->owner_id);
    dst->category_title = src->category_title;
    dst->category_title_user_data = src->category_title_user_data;
    dst->page_title = src->page_title;
    dst->page_title_user_data = src->page_title_user_data;
    dst->category_order = src->category_order;
    dst->page_order = src->page_order;
    dst->create_page = src->create_page;
    dst->create_page_user_data = src->create_page_user_data;

    if (!dst->category_id || !dst->page_id || !dst->owner_id) {
        CremSettingsPageDescriptor_free(NULL, dst);
        return false;
    }

    if (src->module_option_count > 0 && src->module_options) {
        dst->module_options = calloc(src->module_option_count, sizeof(CremModuleOptionDescriptor));
        if (!dst->module_options) {
            CremSettingsPageDescriptor_free(NULL, dst);
            return false;
        }
        dst->module_option_count = src->module_option_count;
        for (size_t i = 0; i < src->module_option_count; ++i) {
            if (!CremModuleOptionDescriptor_set(&dst->module_options[i],
                                               src->module_options[i].key,
                                               src->module_options[i].type_name,
                                               src->module_options[i].default_value)) {
                CremSettingsPageDescriptor_free(NULL, dst);
                return false;
            }
            dst->module_options[i].notify = src->module_options[i].notify;
        }
    }
    return true;
}

void CremSettingsRegistry_init(CremSettingsRegistry *reg,
                               const CremSettingsRegistryOps *ops,
                               void *user_data) {
    if (!reg) {
        return;
    }
    memset(reg, 0, sizeof(*reg));
    if (ops) {
        reg->ops = *ops;
    }
    reg->user_data = user_data;
}

void CremSettingsRegistry_free(CremSettingsRegistry *reg) {
    if (!reg) {
        return;
    }
    for (size_t i = 0; i < reg->page_count; ++i) {
        CremSettingsPageDescriptor_free(reg, &reg->pages[i]);
    }
    free(reg->pages);
    memset(reg, 0, sizeof(*reg));
}

bool CremSettingsRegistry_registerPage(CremSettingsRegistry *reg,
                                       const CremSettingsPageDescriptor *descriptor) {
    if (!reg || !descriptor) {
        return false;
    }
    if (!descriptor->category_id || descriptor->category_id[0] == '\0' ||
        !descriptor->page_id || descriptor->page_id[0] == '\0' ||
        !descriptor->category_title || !descriptor->page_title || !descriptor->create_page) {
        reg_warn(reg, "Ignoring an incomplete settings page descriptor");
        return false;
    }

    for (size_t i = 0; i < reg->page_count; ++i) {
        if (reg->pages[i].page_id && strcmp(reg->pages[i].page_id, descriptor->page_id) == 0) {
            reg_warn(reg, "Ignoring duplicate settings page");
            return false;
        }
    }

    if (reg->page_count == reg->page_cap) {
        size_t new_cap = reg->page_cap == 0 ? 8 : reg->page_cap * 2;
        CremSettingsPageDescriptor *new_arr =
            realloc(reg->pages, new_cap * sizeof(CremSettingsPageDescriptor));
        if (!new_arr) {
            return false;
        }
        reg->pages = new_arr;
        reg->page_cap = new_cap;
    }

    if (!clone_page_descriptor(&reg->pages[reg->page_count], descriptor)) {
        return false;
    }
    reg->page_count += 1;
    return true;
}

bool CremSettingsRegistry_registerModulePage(CremSettingsRegistry *reg,
                                             const char *module_id,
                                             const CremSettingsPageDescriptor *descriptor) {
    if (!reg || !descriptor) {
        return false;
    }
    char *trimmed = crem_reg_trim_dup(module_id);
    if (!trimmed || trimmed[0] == '\0') {
        free(trimmed);
        reg_warn(reg, "Ignoring settings page without a module owner");
        return false;
    }

    CremSettingsPageDescriptor copy = *descriptor;
    copy.owner_id = trimmed;
    bool ok = CremSettingsRegistry_registerPage(reg, &copy);
    free(trimmed);
    return ok;
}

static int compare_descriptors(const void *a, const void *b) {
    const CremSettingsPageDescriptor *left = (const CremSettingsPageDescriptor *)a;
    const CremSettingsPageDescriptor *right = (const CremSettingsPageDescriptor *)b;

    if (left->category_order != right->category_order) {
        return (left->category_order < right->category_order) ? -1 : 1;
    }
    int cat_cmp = strcmp(left->category_id ? left->category_id : "",
                         right->category_id ? right->category_id : "");
    if (cat_cmp != 0) {
        return cat_cmp < 0 ? -1 : 1;
    }
    if (left->page_order != right->page_order) {
        return (left->page_order < right->page_order) ? -1 : 1;
    }
    int id_cmp = strcmp(left->page_id ? left->page_id : "",
                        right->page_id ? right->page_id : "");
    if (id_cmp != 0) {
        return id_cmp < 0 ? -1 : 1;
    }
    return 0;
}

size_t CremSettingsRegistry_pages(const CremSettingsRegistry *reg,
                                  CremSettingsPageDescriptor **out_pages) {
    if (out_pages) {
        *out_pages = NULL;
    }
    if (!reg || reg->page_count == 0) {
        return 0;
    }

    CremSettingsPageDescriptor *sorted =
        calloc(reg->page_count, sizeof(CremSettingsPageDescriptor));
    if (!sorted) {
        return 0;
    }

    for (size_t i = 0; i < reg->page_count; ++i) {
        if (!clone_page_descriptor(&sorted[i], &reg->pages[i])) {
            for (size_t j = 0; j < i; ++j) {
                CremSettingsPageDescriptor_free(NULL, &sorted[j]);
            }
            free(sorted);
            return 0;
        }
    }

    qsort(sorted, reg->page_count, sizeof(CremSettingsPageDescriptor), compare_descriptors);

    if (out_pages) {
        *out_pages = sorted;
    } else {
        for (size_t i = 0; i < reg->page_count; ++i) {
            CremSettingsPageDescriptor_free(NULL, &sorted[i]);
        }
        free(sorted);
    }
    return reg->page_count;
}

static bool key_already_seen(char *const *seen, size_t seen_count, const char *key) {
    for (size_t i = 0; i < seen_count; ++i) {
        if (seen[i] && strcmp(seen[i], key) == 0) {
            return true;
        }
    }
    return false;
}

size_t CremSettingsRegistry_moduleOptionKeys(const CremSettingsRegistry *reg,
                                           char ***out_keys) {
    if (out_keys) {
        *out_keys = NULL;
    }
    if (!reg) {
        return 0;
    }

    char **keys = NULL;
    size_t count = 0;
    size_t cap = 0;

    for (size_t p = 0; p < reg->page_count; ++p) {
        const CremSettingsPageDescriptor *page = &reg->pages[p];
        for (size_t o = 0; o < page->module_option_count; ++o) {
            char *trimmed = crem_reg_trim_dup(page->module_options[o].key);
            if (!trimmed) {
                goto fail;
            }
            if (trimmed[0] == '\0' || key_already_seen(keys, count, trimmed)) {
                free(trimmed);
                continue;
            }
            if (count == cap) {
                size_t new_cap = cap == 0 ? 8 : cap * 2;
                char **new_arr = realloc(keys, new_cap * sizeof(char *));
                if (!new_arr) {
                    free(trimmed);
                    goto fail;
                }
                keys = new_arr;
                cap = new_cap;
            }
            keys[count++] = trimmed;
        }
    }

    if (out_keys) {
        *out_keys = keys;
    } else {
        CremSettingsRegistry_freeStringList(keys, count);
    }
    return count;

fail:
    CremSettingsRegistry_freeStringList(keys, count);
    if (out_keys) {
        *out_keys = NULL;
    }
    return 0;
}

void CremSettingsRegistry_freeStringList(char **list, size_t count) {
    if (!list) {
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        free(list[i]);
    }
    free(list);
}
