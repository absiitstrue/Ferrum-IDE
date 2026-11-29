#ifndef CREMNIY_TABBASE_H
#define CREMNIY_TABBASE_H

#include <gtk/gtk.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct CremFileDataBuffer CremFileDataBuffer;
typedef struct CremFileContext CremFileContext;
typedef struct CremTabBase CremTabBase;

typedef struct {
    char *author_name;
    char *author_email;
    int64_t commit_date_unix;
    char *short_oid;
    char *full_oid;
    char *commit_summary;
    bool is_uncommitted;
} TabGitBlameLineInfo;

typedef struct {
    GdkPaintable *(*icon)(const CremTabBase *self, void *user_data);
    bool (*reveal_search_match)(CremTabBase *self,
                                int one_based_line,
                                int zero_based_column,
                                int length,
                                void *user_data);
    void (*set_file_data_buffer)(CremTabBase *self,
                               CremFileDataBuffer *new_buffer,
                               void *user_data);
    void (*on_byte_changed)(CremTabBase *self, int64_t pos, void *user_data);
    void (*on_bytes_changed)(CremTabBase *self, int64_t pos, int64_t length, void *user_data);
    void (*on_selection_changed)(CremTabBase *self, int64_t pos, int64_t length, void *user_data);
    void (*on_data_changed)(CremTabBase *self, void *user_data);
    void (*set_file)(CremTabBase *self, const char *filepath, void *user_data);
    void (*set_tab_data)(CremTabBase *self, void *user_data);
    void (*save_tab_data)(CremTabBase *self, void *user_data);
    void (*set_word_wrap)(CremTabBase *self, bool checked, void *user_data);
    void (*set_tab_replace)(CremTabBase *self, bool checked, void *user_data);
    void (*set_tab_width)(CremTabBase *self, int width, void *user_data);
    void (*set_git_blame)(CremTabBase *self, bool checked, void *user_data);
    bool (*git_blame_enabled)(const CremTabBase *self, void *user_data);
    void (*set_git_blame_data)(CremTabBase *self,
                               const char *file_path,
                               const TabGitBlameLineInfo *lines,
                               size_t line_count,
                               void *user_data);
    void (*set_git_blame_error)(CremTabBase *self,
                                const char *file_path,
                                const char *error,
                                void *user_data);
    void (*refresh_git_blame)(CremTabBase *self, void *user_data);

    /* Уведомления / события вкладки (замена сигналов Qt) */
    void (*on_git_blame_requested)(CremTabBase *self, const char *file_path, void *user_data);
    void (*on_git_blame_enabled_changed)(CremTabBase *self, bool enabled, void *user_data);
    void (*on_status_bar_info_changed)(CremTabBase *self, const char *info, void *user_data);
    void (*on_refresh_data_all_tabs)(CremTabBase *self, void *user_data);
    void (*on_modify_data)(CremTabBase *self, void *user_data);
    void (*on_data_equal)(CremTabBase *self, void *user_data);
} CremTabBaseOps;

struct CremTabBase {
    GtkWidget *widget;
    CremFileDataBuffer *m_dataBuffer;
    CremFileContext *m_fileContext;
    bool m_modifyIndicator;
    CremTabBaseOps ops;
    void *user_data;
};

static inline void CremTabBase_init(CremTabBase *self,
                                      GtkWidget *parent_or_widget,
                                      void (*destroy_file_context)(CremFileContext *ctx),
                                      void *user_data) {
    (void)parent_or_widget;
    (void)destroy_file_context;
    if (!self) {
        return;
    }
    self->widget = NULL;
    self->m_dataBuffer = NULL;
    self->m_fileContext = NULL;
    self->m_modifyIndicator = false;
    memset(&self->ops, 0, sizeof(self->ops));
    self->user_data = user_data;
}

static inline void CremTabBase_destroy(CremTabBase *self,
                                         void (*destroy_file_context)(CremFileContext *ctx)) {
    if (!self) {
        return;
    }
    if (self->m_fileContext && destroy_file_context) {
        destroy_file_context(self->m_fileContext);
        self->m_fileContext = NULL;
    }
}

static inline bool CremTabBase_getModifyIndicator(const CremTabBase *self) {
    return self ? self->m_modifyIndicator : false;
}

static inline void CremTabBase_setModifyIndicator(CremTabBase *self, bool value) {
    if (!self) {
        return;
    }
    self->m_modifyIndicator = value;
}

static inline void CremTabBase_setFileDataBuffer(CremTabBase *self,
                                                 CremFileDataBuffer *new_buffer) {
    if (!self) {
        return;
    }
    if (self->ops.set_file_data_buffer) {
        self->ops.set_file_data_buffer(self, new_buffer, self->user_data);
        return;
    }
    self->m_dataBuffer = new_buffer;
}

typedef CremTabBase TabBase;

#endif /* CREMNIY_TABBASE_H */
