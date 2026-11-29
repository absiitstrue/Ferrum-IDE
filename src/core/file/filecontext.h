#ifndef FILECONTEXT_H
#define FILECONTEXT_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    // путь к файлу (ссылка на FileTab->m_filePath)
    char *m_filePath;
    // количество загруженных (текущих отображаемых) байтов
    uint64_t m_bytesCount;
    // начало в файле (номер байта)
    uint64_t m_startOffset;
    // конец в файле (номер байта)
    uint64_t m_endOffset;
} FileContext;

static inline void file_context_init(FileContext *ctx, const char *filepath) {
    if (!ctx) {
        return;
    }
    ctx->m_filePath = NULL;
    ctx->m_bytesCount = 0;
    ctx->m_startOffset = 0;
    ctx->m_endOffset = 0;

    if (filepath) {
        size_t len = strlen(filepath);
        ctx->m_filePath = (char *)malloc(len + 1);
        if (ctx->m_filePath) {
            memcpy(ctx->m_filePath, filepath, len + 1);
        }
    }
}

static inline void file_context_destroy(FileContext *ctx) {
    if (!ctx) {
        return;
    }
    free(ctx->m_filePath);
    ctx->m_filePath = NULL;
    ctx->m_bytesCount = 0;
    ctx->m_startOffset = 0;
    ctx->m_endOffset = 0;
}

// - - Getters - -
static inline const char *file_context_file_path(const FileContext *ctx) {
    return ctx ? ctx->m_filePath : NULL;
}

static inline uint64_t file_context_bytes_count(const FileContext *ctx) {
    return ctx ? ctx->m_bytesCount : 0;
}

static inline uint64_t file_context_start_offset(const FileContext *ctx) {
    return ctx ? ctx->m_startOffset : 0;
}

static inline uint64_t file_context_end_offset(const FileContext *ctx) {
    return ctx ? ctx->m_endOffset : 0;
}

#endif // FILECONTEXT_H
