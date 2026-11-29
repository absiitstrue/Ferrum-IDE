#ifndef CREMNIY_EXCLUSION_FILTER_MODEL_H
#define CREMNIY_EXCLUSION_FILTER_MODEL_H

#include <stdbool.h>
#include <stddef.h>

#ifndef CREMNIY_DROP_MOVE_ACTION
#define CREMNIY_DROP_MOVE_ACTION 2
#endif

typedef struct CremExclusionFilterModel CremExclusionFilterModel;
typedef struct CremFilterRowInfo CremFilterRowInfo;

struct CremFilterRowInfo {
    const char *file_name;
    const char *file_path;
    const char *root_path;
    bool index_valid;
};

typedef struct {
    size_t (*load_excluded_patterns)(char ***out_patterns, void *user_data);
    bool (*has_source_model)(void *user_data);
    bool (*get_row_info)(int source_row,
                         const void *parent_ref,
                         CremFilterRowInfo *out_info,
                         void *user_data);
    bool (*confirm_move)(void *user_data);
    bool (*perform_drop_move)(const void *data_ref,
                              int drop_action,
                              int row,
                              int column,
                              const void *parent_ref,
                              void *user_data);
    void (*on_filter_changed)(CremExclusionFilterModel *model, void *user_data);
} CremExclusionFilterOps;

struct CremExclusionFilterModel {
    CremExclusionFilterOps ops;
    char **patterns;
    size_t pattern_count;
    size_t pattern_cap;
    void *user_data;
};

void CremExclusionFilterModel_init(CremExclusionFilterModel *model,
                                   const CremExclusionFilterOps *ops,
                                   void *user_data);
void CremExclusionFilterModel_free(CremExclusionFilterModel *model);

bool CremExclusionFilterModel_reloadPatterns(CremExclusionFilterModel *model);

bool CremExclusionFilterModel_filterAcceptsRow(const CremExclusionFilterModel *model,
                                               int source_row,
                                               const void *source_parent);

bool CremExclusionFilterModel_dropMimeData(CremExclusionFilterModel *model,
                                           const void *data_ref,
                                           int drop_action,
                                           int row,
                                           int column,
                                           const void *parent_ref);

bool crem_glob_match_ascii(const char *pattern, const char *text);

#endif /* CREMNIY_EXCLUSION_FILTER_MODEL_H */
