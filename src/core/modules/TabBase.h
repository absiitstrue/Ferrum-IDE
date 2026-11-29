#ifndef CREMNIY_TABBASE_H
#define CREMNIY_TABBASE_H

#include <gtk/gtk.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Подключи реальные заголовки буфера и контекста, когда они будут готовы на C11:
 * #include "core/file/FileDataBuffer.h"
 * #include "core/file/filecontext.h"
 */
typedef struct FileDataBuffer FileDataBuffer;
typedef struct FileContext FileContext;
typedef struct TabBase TabBase;

/**
 * @brief Git blame data transported through the common tab interface.
 *
 * Modules receive value objects and do not depend on the Git implementation.
 */
typedef struct {
    char *authorName;
    char *authorEmail;
    int64_t commitDate;
    char *shortOid;
    char *fullOid;
    char *commitSummary;
    bool isUncommitted;
} TabGitBlameLineInfo;

typedef struct {
    /* Получить лого инструмента для вкладки */
    GdkPaintable *(*icon)(const TabBase *self, void *user_data);

    /* Reveal and select a search match in this module. */
    bool (*revealSearchMatch)(TabBase *self,
                              int oneBasedLine,
                              int zeroBasedColumn,
                              int length,
                              void *user_data);

    /* Установить общий буфер данных */
    void (*setFileDataBuffer)(TabBase *self,
                            FileDataBuffer *newFileDataBuffer,
                            void *user_data);

    /* Обработчик изменения байта */
    void (*onByteChanged)(TabBase *self, int64_t pos, void *user_data);

    /* Обработчик изменения диапазона байтов */
    void (*onBytesChanged)(TabBase *self,
                             int64_t pos,
                             int64_t length,
                             void *user_data);

    /* Обработчик изменения выделения */
    void (*onSelectionChanged)(TabBase *self,
                                 int64_t pos,
                                 int64_t length,
                                 void *user_data);

    /* Обработчик полного изменения данных */
    void (*onDataChanged)(TabBase *self, void *user_data);

    /* Установить файл инструменту */
    void (*setFile)(TabBase *self, const char *filepath, void *user_data);

    /* Установить данные из файла во вкладку */
    void (*setTabData)(TabBase *self, void *user_data);

    /* Сохраняет данные из вкладки в файл */
    void (*saveTabData)(TabBase *self, void *user_data);

    /* Включение или отключение Word Wrap в зависимости от checked */
    void (*setWordWrapSlot)(TabBase *self, bool checked, void *user_data);

    /* Включение или отключение замены TAB на пробелы в зависимости от checked */
    void (*setTabReplaceSlot)(TabBase *self, bool checked, void *user_data);

    /* Устанавливает размер TAB в зависимости от width */
    void (*setTabWidthSlot)(TabBase *self, int width, void *user_data);

    /* Включение или отключение Git Blame в зависимости от checked */
    void (*setGitBlameSlot)(TabBase *self, bool checked, void *user_data);

    /* Return whether this module currently displays Git blame data. */
    bool (*gitBlameEnabled)(const TabBase *self, void *user_data);

    /* Deliver Git blame data through the common module boundary. */
    void (*setGitBlameData)(TabBase *self,
                          const char *filePath,
                          const TabGitBlameLineInfo *lines,
                          size_t lineCount,
                          void *user_data);

    /* Notify the tab that a Git blame request failed. */
    void (*setGitBlameError)(TabBase *self,
                           const char *filePath,
                           const char *error,
                           void *user_data);

    /* Ask the tab to refresh data supplied by the Git integration. */
    void (*refreshGitBlame)(TabBase *self, void *user_data);

    /* Request Git blame without accessing the Git component directly. */
    void (*gitBlameRequested)(TabBase *self, const char *filePath, void *user_data);

    /* Notify the application shell that the module's blame state changed. */
    void (*gitBlameEnabledChanged)(TabBase *self, bool enabled, void *user_data);

    /* Status bar information changed */
    void (*statusBarInfoChanged)(TabBase *self, const char *info, void *user_data);

    /* Обновить данные из файла во всех вкладках */
    void (*refreshDataAllTabsSignal)(TabBase *self, void *user_data);

    /* Изменение изначальных данных */
    void (*modifyData)(TabBase *self, void *user_data);

    /* Изначальные данные не отличаются от текущих */
    void (*dataEqual)(TabBase *self, void *user_data);
} TabBaseOps;

struct TabBase {
    GtkWidget *widget;

    /**
     * @brief Общий буфер данных
     *
     * Хранит все данные файла и обеспечивает синхронизацию между вкладками
     */
    FileDataBuffer *m_dataBuffer;

    /**
     * @brief Контекст файла
     */
    FileContext *m_fileContext;

    /**
     * @brief Флаг означающий изменения в данных
     *
     * Если true - данные изменены, false - данные равны данным в файле
     */
    bool m_modifyIndicator;

    TabBaseOps ops;
    void *user_data;
};

static inline void TabBase_init(TabBase *self,
                                GtkWidget *parent,
                                void (*destroyFileContext)(FileContext *ctx),
                                void *user_data) {
    (void)parent;
    (void)destroyFileContext;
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

static inline void TabBase_destroy(TabBase *self,
                                   void (*destroyFileContext)(FileContext *ctx)) {
    if (!self) {
        return;
    }
    if (self->m_fileContext && destroyFileContext) {
        destroyFileContext(self->m_fileContext);
        self->m_fileContext = NULL;
    }
}

static inline bool TabBase_revealSearchMatch(TabBase *self,
                                           int oneBasedLine,
                                           int zeroBasedColumn,
                                           int length) {
    if (!self || !self->ops.revealSearchMatch) {
        return false;
    }
    return self->ops.revealSearchMatch(self, oneBasedLine, zeroBasedColumn, length, self->user_data);
}

static inline bool TabBase_getModifyIndicator(const TabBase *self) {
    return self ? self->m_modifyIndicator : false;
}

static inline void TabBase_setModifyIndicator(TabBase *self, bool value) {
    if (!self) {
        return;
    }
    self->m_modifyIndicator = value;
}

static inline void TabBase_setFileDataBuffer(TabBase *self, FileDataBuffer *newFileDataBuffer) {
    if (!self) {
        return;
    }
    if (self->m_dataBuffer == newFileDataBuffer) {
        return;
    }
    self->m_dataBuffer = newFileDataBuffer;
    if (self->ops.setFileDataBuffer) {
        self->ops.setFileDataBuffer(self, newFileDataBuffer, self->user_data);
    }
}

static inline bool TabBase_gitBlameEnabled(const TabBase *self) {
    if (!self || !self->ops.gitBlameEnabled) {
        return false;
    }
    return self->ops.gitBlameEnabled(self, self->user_data);
}

#endif /* CREMNIY_TABBASE_H */
