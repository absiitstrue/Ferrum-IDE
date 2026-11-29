#ifndef CREMNIY_SETTINGS_PAGE_H
#define CREMNIY_SETTINGS_PAGE_H

#include <stdbool.h>

typedef struct CremSettingsPage CremSettingsPage;
typedef struct CremWidgetRef CremWidgetRef;

typedef struct {
    void (*load)(CremSettingsPage *page, void *user_data);
    bool (*validate)(const CremSettingsPage *page, char **out_error_message, void *user_data);
    void (*apply)(CremSettingsPage *page, void *user_data);
    void (*destroy)(CremSettingsPage *page, void *user_data);
} CremSettingsPageOps;

struct CremSettingsPage {
    CremSettingsPageOps ops;
    CremWidgetRef *widget;
    CremWidgetRef *parent;
    void *user_data;
};

void CremSettingsPage_init(CremSettingsPage *page,
                           const CremSettingsPageOps *ops,
                           CremWidgetRef *widget,
                           CremWidgetRef *parent,
                           void *user_data);
void CremSettingsPage_free(CremSettingsPage *page);
void CremSettingsPage_load(CremSettingsPage *page);
bool CremSettingsPage_validate(const CremSettingsPage *page, char **out_error_message);
void CremSettingsPage_apply(CremSettingsPage *page);

#endif /* CREMNIY_SETTINGS_PAGE_H */
