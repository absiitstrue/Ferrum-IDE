#include "settingsregistry.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_warn_count = 0;

static void test_on_warn(const char *message, void *user_data) {
    (void)message;
    int *counter = (int *)user_data;
    if (counter) {
        (*counter)++;
    }
    g_warn_count++;
}

static char *dummy_cat_title(void *user_data) {
    (void)user_data;
    return "General";
}

static char *dummy_page_title(void *user_data) {
    (void)user_data;
    return "Editor";
}

static CremSettingsPage *dummy_create_page(void *parent_widget, void *user_data) {
    (void)parent_widget;
    (void)user_data;
    return NULL;
}

int main(void) {
    int local_warns = 0;
    CremSettingsRegistryOps ops = {
        .clone_value = NULL,
        .free_value = NULL,
        .on_warn = test_on_warn,
    };

    CremSettingsRegistry reg;
    CremSettingsRegistry_init(&reg, &ops, &local_warns);

    CremSettingsPageDescriptor bad = {0};
    bad.page_id = "bad_page";
    assert(!CremSettingsRegistry_registerPage(&reg, &bad));
    assert(g_warn_count == 1 && local_warns == 1);

    CremModuleOptionDescriptor opts[2];
    CremModuleOptionDescriptor_init(&opts[0]);
    CremModuleOptionDescriptor_init(&opts[1]);
    assert(CremModuleOptionDescriptor_set(&opts[0], "  ui/theme  ", "string", "dark"));
    assert(CremModuleOptionDescriptor_set(&opts[1], "ui/theme", "string", "light"));

    CremSettingsPageDescriptor p2 = {
        .page_id = "page_b",
        .category_id = "cat_main",
        .category_title = dummy_cat_title,
        .category_order = 10,
        .page_title = dummy_page_title,
        .page_order = 20,
        .create_page = dummy_create_page,
        .module_options = opts,
        .module_option_count = 2,
    };

    CremSettingsPageDescriptor p1 = {
        .page_id = "page_a",
        .category_id = "cat_main",
        .category_title = dummy_cat_title,
        .category_order = 10,
        .page_title = dummy_page_title,
        .page_order = 10,
        .create_page = dummy_create_page,
    };

    assert(!CremSettingsRegistry_registerModulePage(&reg, "   ", &p2));
    assert(CremSettingsRegistry_registerModulePage(&reg, " mod.editor ", &p2));
    assert(!CremSettingsRegistry_registerPage(&reg, &p2));
    assert(CremSettingsRegistry_registerPage(&reg, &p1));

    CremSettingsPageDescriptor *sorted = NULL;
    size_t page_cnt = CremSettingsRegistry_pages(&reg, &sorted);
    assert(page_cnt == 2);
    assert(strcmp(sorted[0].page_id, "page_a") == 0);
    assert(strcmp(sorted[1].page_id, "page_b") == 0);

    for (size_t i = 0; i < page_cnt; ++i) {
        CremSettingsPageDescriptor_free(&reg, &sorted[i]);
    }
    free(sorted);

    char **keys = NULL;
    size_t key_cnt = CremSettingsRegistry_moduleOptionKeys(&reg, &keys);
    assert(key_cnt == 1);
    assert(strcmp(keys[0], "ui/theme") == 0);
    CremSettingsRegistry_freeStringList(keys, key_cnt);

    CremModuleOptionDescriptor_free(&reg, &opts[0]);
    CremModuleOptionDescriptor_free(&reg, &opts[1]);
    CremSettingsRegistry_free(&reg);

    printf("ALL TESTS PASSED\n");
    return 0;
}
