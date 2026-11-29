#ifndef FILEDATABUFFER_H
#define FILEDATABUFFER_H

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    char *data;
    size_t size;
    size_t cap;
} FdbByteBuf;

typedef struct {
    FdbByteBuf before;
    FdbByteBuf after;
    int64_t cursorPosBefore;
    int64_t cursorPosAfter;
} FdbHistoryEntry;

typedef struct {
    FdbHistoryEntry *items;
    size_t count;
    size_t cap;
} FdbHistoryList;

typedef struct {
    int64_t chunkIndex;
    FdbByteBuf data;
} FdbChunkEntry;

typedef struct {
    int64_t pos;
    char value;
} FdbByteOverride;

typedef struct {
    void (*onByteChanged)(void *user_data, int64_t pos);
    void (*onBytesChanged)(void *user_data, int64_t pos, int64_t length);
    void (*onDataChanged)(void *user_data);
    void (*onSelectionChanged)(void *user_data, int64_t pos, int64_t length);
    void (*onCursorRestoreRequested)(void *user_data, int64_t cursorPos);
} FileDataBufferCallbacks;

typedef struct {
    pthread_mutex_t m_mutex;
    FILE *m_file;
    char *m_filePath;
    int64_t m_baseSize;
    int64_t m_chunkSize;
    int m_maxCachedChunks;
    int m_fileBacked;
    int m_materialized;
    FdbChunkEntry *m_cachedChunks;
    size_t m_cachedChunksCount;
    size_t m_cachedChunksCap;
    FdbByteOverride *m_overrides;
    size_t m_overridesCount;
    size_t m_overridesCap;
    FdbByteBuf m_data;
    uint32_t m_originalHash;
    int64_t m_selectionPos;
    int64_t m_selectionLength;
    FdbHistoryList m_undoStack;
    FdbHistoryList m_redoStack;
    int m_maxHistoryEntries;
    int m_historyGroupActive;
    FdbByteBuf m_historyGroupBefore;
    FdbByteBuf m_historyGroupAfter;
    int64_t m_pendingCursorBefore;
    int64_t m_pendingCursorAfter;
    int64_t m_historyGroupCursorBefore;
    int64_t m_historyGroupCursorAfter;
    FileDataBufferCallbacks m_cbs;
    void *m_userData;
} FileDataBuffer;

void fdb_init(FileDataBuffer *buf, void *user_data);
void fdb_destroy(FileDataBuffer *buf);
void fdb_set_callbacks(FileDataBuffer *buf, const FileDataBufferCallbacks *cbs, void *user_data);

int fdb_open_file(FileDataBuffer *buf, const char *filePath);
const char *fdb_file_path(const FileDataBuffer *buf);

// Получить все данные (потокобезопасно)
int fdb_data(const FileDataBuffer *buf, FdbByteBuf *out);

// Прочитать диапазон без материализации всего файла
int fdb_read(const FileDataBuffer *buf, int64_t pos, int64_t length, FdbByteBuf *out);

// Загрузить данные как исходное состояние документа
void fdb_load_data(FileDataBuffer *buf, const char *data, size_t size);

// Полностью заменить рабочую копию данных, не сбрасывая dirty-state
void fdb_replace_data(FileDataBuffer *buf, const char *data, size_t size);

// Вставить или удалить диапазон байтов
void fdb_insert_bytes(FileDataBuffer *buf, int64_t pos, const char *bytes, size_t len);
void fdb_remove_bytes(FileDataBuffer *buf, int64_t pos, int64_t length);

// Отменить/повторить последнее изменение
void fdb_undo(FileDataBuffer *buf);
void fdb_redo(FileDataBuffer *buf);
int fdb_can_undo(const FileDataBuffer *buf);
int fdb_can_redo(const FileDataBuffer *buf);
void fdb_begin_history_group(FileDataBuffer *buf);
void fdb_end_history_group(FileDataBuffer *buf);
void fdb_end_history_group_locked(FileDataBuffer *buf);

// Установить позицию курсора для следующей записи истории
void fdb_set_pending_cursor_pos(FileDataBuffer *buf, int64_t cursorBefore, int64_t cursorAfter);

// Изменить один байт
void fdb_set_byte(FileDataBuffer *buf, int64_t pos, char byte);

// Получить один байт
char fdb_get_byte(const FileDataBuffer *buf, int64_t pos);

// Изменить диапазон байтов
void fdb_set_bytes(FileDataBuffer *buf, int64_t pos, const char *bytes, size_t len);

// Размер буфера
int64_t fdb_size(const FileDataBuffer *buf);

// Установить выделение
void fdb_set_selection(FileDataBuffer *buf, int64_t pos, int64_t length);

// Получить текущее выделение
void fdb_get_selection(const FileDataBuffer *buf, int64_t *pos, int64_t *length);

// Получить хеш оригинальных данных (для проверки изменений)
uint32_t fdb_original_hash(const FileDataBuffer *buf);

// Получить хеш текущих данных
uint32_t fdb_current_hash(const FileDataBuffer *buf);

// Проверить, изменены ли данные
int fdb_is_modified(const FileDataBuffer *buf);

// Сбросить флаг изменений (после сохранения)
void fdb_mark_saved(FileDataBuffer *buf);

int fdb_save_to_file(FileDataBuffer *buf, const char *filePath);

int64_t fdb_index_of(const FileDataBuffer *buf, const char *needle, size_t needle_len, int64_t from);
int64_t fdb_last_index_of(const FileDataBuffer *buf, const char *needle, size_t needle_len, int64_t from);

int fdb_is_file_backed(const FileDataBuffer *buf);
int fdb_is_materialized(const FileDataBuffer *buf);
int fdb_is_large_file(const FileDataBuffer *buf);

#endif // FILEDATABUFFER_H
