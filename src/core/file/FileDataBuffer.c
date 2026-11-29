#define _POSIX_C_SOURCE 200809L
#include "FileDataBuffer.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef FDB_LARGE_FILE_THRESHOLD
#define FDB_LARGE_FILE_THRESHOLD (16LL * 1024LL * 1024LL)
#endif

#ifndef FDB_DEFAULT_CHUNK_SIZE
#define FDB_DEFAULT_CHUNK_SIZE (64LL * 1024LL)
#endif

#ifndef FDB_MAX_CACHED_CHUNKS
#define FDB_MAX_CACHED_CHUNKS 64
#endif

#ifndef FDB_MAX_HISTORY_ENTRIES
#define FDB_MAX_HISTORY_ENTRIES 128
#endif

static int64_t fdb_min_i64(int64_t a, int64_t b) {
    return a < b ? a : b;
}

static int64_t fdb_max_i64(int64_t a, int64_t b) {
    return a > b ? a : b;
}

static int64_t fdb_clamp_i64(int64_t v, int64_t lo, int64_t hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static char *fdb_strdup_safe(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *copy = (char *)malloc(n + 1);
    if (!copy) return NULL;
    memcpy(copy, s, n + 1);
    return copy;
}

static void fdb_buf_init(FdbByteBuf *b) {
    b->data = NULL;
    b->size = 0;
    b->cap = 0;
}

static void fdb_buf_free(FdbByteBuf *b) {
    free(b->data);
    b->data = NULL;
    b->size = 0;
    b->cap = 0;
}

static int fdb_buf_reserve(FdbByteBuf *b, size_t needed) {
    if (needed <= b->cap) return 1;
    size_t new_cap = b->cap ? b->cap : 64;
    while (new_cap < needed) {
        if (new_cap > (SIZE_MAX / 2)) {
            new_cap = needed;
            break;
        }
        new_cap *= 2;
    }
    char *p = (char *)realloc(b->data, new_cap);
    if (!p) return 0;
    b->data = p;
    b->cap = new_cap;
    return 1;
}

static int fdb_buf_assign(FdbByteBuf *b, const char *src, size_t len) {
    if (!fdb_buf_reserve(b, len + 1)) return 0;
    if (len > 0 && src) {
        memcpy(b->data, src, len);
    }
    b->data[len] = '\0';
    b->size = len;
    return 1;
}

static int fdb_buf_append(FdbByteBuf *b, const char *src, size_t len) {
    if (len == 0) return 1;
    if (!fdb_buf_reserve(b, b->size + len + 1)) return 0;
    memcpy(b->data + b->size, src, len);
    b->size += len;
    b->data[b->size] = '\0';
    return 1;
}

static int fdb_buf_equal(const FdbByteBuf *a, const FdbByteBuf *b) {
    if (a->size != b->size) return 0;
    if (a->size == 0) return 1;
    return memcmp(a->data, b->data, a->size) == 0;
}

static uint32_t fdb_fnv1a_32(const char *data, size_t len) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; ++i) {
        h ^= (uint8_t)data[i];
        h *= 16777619u;
    }
    return h;
}

static void fdb_history_entry_free(FdbHistoryEntry *e) {
    fdb_buf_free(&e->before);
    fdb_buf_free(&e->after);
    e->cursorPosBefore = 0;
    e->cursorPosAfter = 0;
}

static void fdb_history_list_clear(FdbHistoryList *list) {
    for (size_t i = 0; i < list->count; ++i) {
        fdb_history_entry_free(&list->items[i]);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static int fdb_history_list_push(FdbHistoryList *list, const FdbByteBuf *before, const FdbByteBuf *after,
                                  int64_t cur_before, int64_t cur_after, size_t max_entries) {
    if (max_entries == 0) return 1;

    if (list->count >= max_entries) {
        size_t drop = (list->count - max_entries) + 1;
        for (size_t i = 0; i < drop; ++i) {
            fdb_history_entry_free(&list->items[i]);
        }
        memmove(list->items, list->items + drop, (list->count - drop) * sizeof(FdbHistoryEntry));
        list->count -= drop;
    }

    if (list->count == list->cap) {
        size_t new_cap = list->cap ? list->cap * 2 : 16;
        if (new_cap > max_entries) new_cap = max_entries;
        FdbHistoryEntry *p = (FdbHistoryEntry *)realloc(list->items, new_cap * sizeof(FdbHistoryEntry));
        if (!p) return 0;
        list->items = p;
        list->cap = new_cap;
    }

    FdbHistoryEntry *dst = &list->items[list->count];
    fdb_buf_init(&dst->before);
    fdb_buf_init(&dst->after);
    if (!fdb_buf_assign(&dst->before, before->data, before->size) ||
        !fdb_buf_assign(&dst->after, after->data, after->size)) {
        fdb_history_entry_free(dst);
        return 0;
    }
    dst->cursorPosBefore = cur_before;
    dst->cursorPosAfter = cur_after;
    list->count++;
    return 1;
}

static int fdb_history_list_pop_last(FdbHistoryList *list, FdbHistoryEntry *out) {
    if (list->count == 0) return 0;
    *out = list->items[list->count - 1];
    list->count--;
    return 1;
}

static void fdb_chunk_cache_clear(FileDataBuffer *buf) {
    for (size_t i = 0; i < buf->m_cachedChunksCount; ++i) {
        fdb_buf_free(&buf->m_cachedChunks[i].data);
    }
    free(buf->m_cachedChunks);
    buf->m_cachedChunks = NULL;
    buf->m_cachedChunksCount = 0;
    buf->m_cachedChunksCap = 0;
}

static void fdb_reset_overlay_locked(FileDataBuffer *buf) {
    free(buf->m_overrides);
    buf->m_overrides = NULL;
    buf->m_overridesCount = 0;
    buf->m_overridesCap = 0;
}

static void fdb_close_file_locked(FileDataBuffer *buf) {
    if (buf->m_file) {
        fclose(buf->m_file);
        buf->m_file = NULL;
    }
    fdb_chunk_cache_clear(buf);
    buf->m_fileBacked = 0;
    buf->m_materialized = 1;
    buf->m_baseSize = (int64_t)buf->m_data.size;
}

static void fdb_touch_chunk_locked(FileDataBuffer *buf, size_t idx) {
    if (idx == 0 || idx >= buf->m_cachedChunksCount) return;
    FdbChunkEntry item = buf->m_cachedChunks[idx];
    memmove(&buf->m_cachedChunks[1], &buf->m_cachedChunks[0], idx * sizeof(FdbChunkEntry));
    buf->m_cachedChunks[0] = item;
}

static void fdb_trim_chunk_cache_locked(FileDataBuffer *buf) {
    size_t max_chunks = buf->m_maxCachedChunks ? buf->m_maxCachedChunks : FDB_MAX_CACHED_CHUNKS;
    while (buf->m_cachedChunksCount > max_chunks) {
        size_t last = buf->m_cachedChunksCount - 1;
        fdb_buf_free(&buf->m_cachedChunks[last].data);
        buf->m_cachedChunksCount--;
    }
}

static int fdb_chunk_locked(FileDataBuffer *buf, int64_t chunk_index, FdbByteBuf *out) {
    fdb_buf_init(out);

    for (size_t i = 0; i < buf->m_cachedChunksCount; ++i) {
        if (buf->m_cachedChunks[i].chunkIndex == chunk_index) {
            fdb_touch_chunk_locked(buf, i);
            return fdb_buf_assign(out, buf->m_cachedChunks[0].data.data, buf->m_cachedChunks[0].data.size);
        }
    }

    if (!buf->m_fileBacked || !buf->m_file) return 0;

    int64_t chunk_size = buf->m_chunkSize > 0 ? buf->m_chunkSize : FDB_DEFAULT_CHUNK_SIZE;
    int64_t offset = chunk_index * chunk_size;
    if (fseeko(buf->m_file, (off_t)offset, SEEK_SET) != 0) return 0;

    char *tmp = (char *)malloc((size_t)chunk_size);
    if (!tmp) return 0;

    size_t n = fread(tmp, 1, (size_t)chunk_size, buf->m_file);
    if (n == 0 && ferror(buf->m_file)) {
        free(tmp);
        return 0;
    }

    if (buf->m_cachedChunksCount == buf->m_cachedChunksCap) {
        size_t new_cap = buf->m_cachedChunksCap ? buf->m_cachedChunksCap * 2 : 16;
        FdbChunkEntry *p = (FdbChunkEntry *)realloc(buf->m_cachedChunks, new_cap * sizeof(FdbChunkEntry));
        if (!p) {
            free(tmp);
            return 0;
        }
        buf->m_cachedChunks = p;
        buf->m_cachedChunksCap = new_cap;
    }

    if (buf->m_cachedChunksCount > 0) {
        memmove(&buf->m_cachedChunks[1], &buf->m_cachedChunks[0],
                buf->m_cachedChunksCount * sizeof(FdbChunkEntry));
    }
    buf->m_cachedChunks[0].chunkIndex = chunk_index;
    fdb_buf_init(&buf->m_cachedChunks[0].data);
    if (!fdb_buf_assign(&buf->m_cachedChunks[0].data, tmp, n)) {
        free(tmp);
        return 0;
    }
    buf->m_cachedChunksCount++;
    free(tmp);

    fdb_trim_chunk_cache_locked(buf);
    return fdb_buf_assign(out, buf->m_cachedChunks[0].data.data, buf->m_cachedChunks[0].data.size);
}

static int fdb_base_read_locked(const FileDataBuffer *buf, int64_t pos, int64_t length, FdbByteBuf *out) {
    fdb_buf_init(out);
    if (!buf->m_fileBacked || !buf->m_file || length <= 0) return 0;

    int64_t chunk_size = buf->m_chunkSize > 0 ? buf->m_chunkSize : FDB_DEFAULT_CHUNK_SIZE;
    int64_t start_chunk = pos / chunk_size;
    int64_t end_chunk = (pos + length - 1) / chunk_size;

    if (!fdb_buf_reserve(out, (size_t)length + 1)) return 0;

    int64_t remaining = length;
    int64_t current_pos = pos;
    FileDataBuffer *mutable_buf = (FileDataBuffer *)buf;

    for (int64_t chunk_index = start_chunk; chunk_index <= end_chunk && remaining > 0; ++chunk_index) {
        FdbByteBuf chunk;
        if (!fdb_chunk_locked(mutable_buf, chunk_index, &chunk)) {
            break;
        }
        if (chunk.size == 0) {
            fdb_buf_free(&chunk);
            break;
        }

        int64_t chunk_start = chunk_index * chunk_size;
        int64_t offset_in_chunk = current_pos - chunk_start;
        int64_t avail = (int64_t)chunk.size - offset_in_chunk;
        if (avail > 0) {
            int64_t take = fdb_min_i64(remaining, avail);
            fdb_buf_append(out, chunk.data + offset_in_chunk, (size_t)take);
            current_pos += take;
            remaining -= take;
        }
        fdb_buf_free(&chunk);
    }

    return 1;
}

static int fdb_read_locked(const FileDataBuffer *buf, int64_t pos, int64_t length, FdbByteBuf *out) {
    fdb_buf_init(out);
    int64_t total_size = buf->m_materialized ? (int64_t)buf->m_data.size : buf->m_baseSize;
    if (pos < 0 || length <= 0 || pos >= total_size) return 0;

    int64_t bounded_length = fdb_min_i64(length, total_size - pos);
    if (buf->m_materialized) {
        return fdb_buf_assign(out, buf->m_data.data + pos, (size_t)bounded_length);
    }

    if (!fdb_base_read_locked(buf, pos, bounded_length, out)) {
        return 0;
    }

    for (size_t i = 0; i < buf->m_overridesCount; ++i) {
        int64_t k = buf->m_overrides[i].pos;
        if (k >= pos && k < pos + bounded_length) {
            out->data[k - pos] = buf->m_overrides[i].value;
        }
    }
    return 1;
}

static int fdb_materialize_locked(const FileDataBuffer *buf, FdbByteBuf *out) {
    fdb_buf_init(out);
    if (buf->m_materialized) {
        return fdb_buf_assign(out, buf->m_data.data, buf->m_data.size);
    }

    if (!fdb_buf_reserve(out, (size_t)buf->m_baseSize + 1)) return 0;

    int64_t chunk_size = buf->m_chunkSize > 0 ? buf->m_chunkSize : FDB_DEFAULT_CHUNK_SIZE;
    int64_t offset = 0;
    while (offset < buf->m_baseSize) {
        int64_t len = fdb_min_i64(chunk_size, buf->m_baseSize - offset);
        FdbByteBuf part;
        if (!fdb_read_locked(buf, offset, len, &part)) {
            fdb_buf_free(out);
            return 0;
        }
        fdb_buf_append(out, part.data, part.size);
        fdb_buf_free(&part);
        offset += len;
    }
    return 1;
}

static void fdb_apply_data_snapshot_locked(FileDataBuffer *buf, const FdbByteBuf *data) {
    fdb_buf_assign(&buf->m_data, data->data, data->size);
    fdb_close_file_locked(buf);
    buf->m_materialized = 1;
    buf->m_fileBacked = 0;
    buf->m_baseSize = (int64_t)buf->m_data.size;
    fdb_reset_overlay_locked(buf);

    if (buf->m_selectionPos > (int64_t)buf->m_data.size) {
        buf->m_selectionPos = (int64_t)buf->m_data.size;
    }
    if (buf->m_selectionPos < 0) {
        buf->m_selectionLength = 0;
    } else {
        buf->m_selectionLength = fdb_clamp_i64(buf->m_selectionLength, 0,
                                               (int64_t)buf->m_data.size - buf->m_selectionPos);
    }
}

static void fdb_push_history_locked(FileDataBuffer *buf, const FdbByteBuf *before, const FdbByteBuf *after) {
    size_t max_entries = buf->m_maxHistoryEntries ? buf->m_maxHistoryEntries : FDB_MAX_HISTORY_ENTRIES;

    if (buf->m_historyGroupActive) {
        if (buf->m_historyGroupBefore.size == 0 && buf->m_historyGroupAfter.size == 0) {
            fdb_buf_assign(&buf->m_historyGroupBefore, before->data, before->size);
            buf->m_historyGroupCursorBefore = buf->m_pendingCursorBefore;
        }
        fdb_buf_assign(&buf->m_historyGroupAfter, after->data, after->size);
        buf->m_historyGroupCursorAfter = buf->m_pendingCursorAfter;
        buf->m_pendingCursorBefore = 0;
        buf->m_pendingCursorAfter = 0;
        fdb_history_list_clear(&buf->m_redoStack);
        return;
    }

    fdb_history_list_push(&buf->m_undoStack, before, after,
                          buf->m_pendingCursorBefore, buf->m_pendingCursorAfter, max_entries);
    buf->m_pendingCursorBefore = 0;
    buf->m_pendingCursorAfter = 0;
    fdb_history_list_clear(&buf->m_redoStack);
}

static uint32_t fdb_compute_current_hash_locked(const FileDataBuffer *buf) {
    if (buf->m_materialized) {
        return fdb_fnv1a_32(buf->m_data.data, buf->m_data.size);
    }

    uint32_t h = 2166136261u;
    int64_t chunk_size = buf->m_chunkSize > 0 ? buf->m_chunkSize : FDB_DEFAULT_CHUNK_SIZE;
    int64_t offset = 0;
    while (offset < buf->m_baseSize) {
        int64_t len = fdb_min_i64(chunk_size, buf->m_baseSize - offset);
        FdbByteBuf part;
        if (fdb_read_locked(buf, offset, len, &part)) {
            for (size_t i = 0; i < part.size; ++i) {
                h ^= (uint8_t)part.data[i];
                h *= 16777619u;
            }
            fdb_buf_free(&part);
        }
        offset += len;
    }
    return h;
}

void fdb_init(FileDataBuffer *buf, void *user_data) {
    if (!buf) return;
    memset(buf, 0, sizeof(*buf));
    pthread_mutex_init(&buf->m_mutex, NULL);
    buf->m_userData = user_data;
    buf->m_chunkSize = FDB_DEFAULT_CHUNK_SIZE;
    buf->m_maxCachedChunks = FDB_MAX_CACHED_CHUNKS;
    buf->m_maxHistoryEntries = FDB_MAX_HISTORY_ENTRIES;
    buf->m_materialized = 1;
}

void fdb_destroy(FileDataBuffer *buf) {
    if (!buf) return;
    pthread_mutex_lock(&buf->m_mutex);
    fdb_close_file_locked(buf);
    fdb_buf_free(&buf->m_data);
    fdb_reset_overlay_locked(buf);
    fdb_history_list_clear(&buf->m_undoStack);
    fdb_history_list_clear(&buf->m_redoStack);
    fdb_buf_free(&buf->m_historyGroupBefore);
    fdb_buf_free(&buf->m_historyGroupAfter);
    free(buf->m_filePath);
    buf->m_filePath = NULL;
    pthread_mutex_unlock(&buf->m_mutex);
    pthread_mutex_destroy(&buf->m_mutex);
}

void fdb_set_callbacks(FileDataBuffer *buf, const FileDataBufferCallbacks *cbs, void *user_data) {
    if (!buf) return;
    pthread_mutex_lock(&buf->m_mutex);
    if (cbs) {
        buf->m_cbs = *cbs;
    } else {
        memset(&buf->m_cbs, 0, sizeof(buf->m_cbs));
    }
    if (user_data) {
        buf->m_userData = user_data;
    }
    pthread_mutex_unlock(&buf->m_mutex);
}

int fdb_open_file(FileDataBuffer *buf, const char *filePath) {
    if (!buf || !filePath || !*filePath) return 0;

    struct stat st;
    if (stat(filePath, &st) != 0 || !S_ISREG(st.st_mode)) {
        return 0;
    }

    pthread_mutex_lock(&buf->m_mutex);
    fdb_close_file_locked(buf);
    free(buf->m_filePath);
    buf->m_filePath = NULL;

    FILE *f = fopen(filePath, "rb");
    if (!f) {
        pthread_mutex_unlock(&buf->m_mutex);
        return 0;
    }

    char *path_copy = fdb_strdup_safe(filePath);
    if (!path_copy) {
        fclose(f);
        pthread_mutex_unlock(&buf->m_mutex);
        return 0;
    }

    buf->m_file = f;
    buf->m_filePath = path_copy;
    buf->m_baseSize = (int64_t)st.st_size;

    if (buf->m_baseSize < FDB_LARGE_FILE_THRESHOLD) {
        fdb_buf_free(&buf->m_data);
        if (buf->m_baseSize > 0) {
            if (!fdb_buf_reserve(&buf->m_data, (size_t)buf->m_baseSize + 1)) {
                fclose(f);
                buf->m_file = NULL;
                free(buf->m_filePath);
                buf->m_filePath = NULL;
                pthread_mutex_unlock(&buf->m_mutex);
                return 0;
            }
            size_t n = fread(buf->m_data.data, 1, (size_t)buf->m_baseSize, f);
            buf->m_data.size = n;
            buf->m_data.data[n] = '\0';
        }
        fclose(f);
        buf->m_file = NULL;
        buf->m_fileBacked = 0;
        buf->m_materialized = 1;
        buf->m_baseSize = (int64_t)buf->m_data.size;
    } else {
        buf->m_fileBacked = 1;
        buf->m_materialized = 0;
        fdb_buf_free(&buf->m_data);
    }

    fdb_chunk_cache_clear(buf);
    fdb_reset_overlay_locked(buf);
    fdb_history_list_clear(&buf->m_undoStack);
    fdb_history_list_clear(&buf->m_redoStack);
    buf->m_originalHash = fdb_compute_current_hash_locked(buf);

    void (*on_data_changed)(void *) = buf->m_cbs.onDataChanged;
    void *ud = buf->m_userData;
    pthread_mutex_unlock(&buf->m_mutex);

    if (on_data_changed) on_data_changed(ud);
    return 1;
}

const char *fdb_file_path(const FileDataBuffer *buf) {
    if (!buf) return NULL;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    const char *p = buf->m_filePath;
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
    return p;
}

int fdb_data(const FileDataBuffer *buf, FdbByteBuf *out) {
    if (!buf || !out) return 0;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    int ok = fdb_materialize_locked(buf, out);
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
    return ok;
}

int fdb_read(const FileDataBuffer *buf, int64_t pos, int64_t length, FdbByteBuf *out) {
    if (!buf || !out) return 0;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    int ok = fdb_read_locked(buf, pos, length, out);
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
    return ok;
}

void fdb_load_data(FileDataBuffer *buf, const char *data, size_t size) {
    if (!buf) return;
    pthread_mutex_lock(&buf->m_mutex);
    fdb_close_file_locked(buf);
    free(buf->m_filePath);
    buf->m_filePath = NULL;

    fdb_buf_assign(&buf->m_data, data, size);
    buf->m_baseSize = (int64_t)buf->m_data.size;
    buf->m_fileBacked = 0;
    buf->m_materialized = 1;
    fdb_reset_overlay_locked(buf);
    fdb_history_list_clear(&buf->m_undoStack);
    fdb_history_list_clear(&buf->m_redoStack);
    buf->m_originalHash = fdb_fnv1a_32(buf->m_data.data, buf->m_data.size);

    void (*on_data_changed)(void *) = buf->m_cbs.onDataChanged;
    void *ud = buf->m_userData;
    pthread_mutex_unlock(&buf->m_mutex);

    if (on_data_changed) on_data_changed(ud);
}

void fdb_replace_data(FileDataBuffer *buf, const char *data, size_t size) {
    if (!buf) return;
    pthread_mutex_lock(&buf->m_mutex);

    FdbByteBuf before, after;
    fdb_materialize_locked(buf, &before);
    fdb_buf_init(&after);
    fdb_buf_assign(&after, data, size);

    if (fdb_buf_equal(&before, &after)) {
        fdb_buf_free(&before);
        fdb_buf_free(&after);
        pthread_mutex_unlock(&buf->m_mutex);
        return;
    }

    fdb_push_history_locked(buf, &before, &after);
    fdb_apply_data_snapshot_locked(buf, &after);

    fdb_buf_free(&before);
    fdb_buf_free(&after);

    void (*on_data_changed)(void *) = buf->m_cbs.onDataChanged;
    void *ud = buf->m_userData;
    pthread_mutex_unlock(&buf->m_mutex);

    if (on_data_changed) on_data_changed(ud);
}

void fdb_insert_bytes(FileDataBuffer *buf, int64_t pos, const char *bytes, size_t len) {
    if (!buf || !bytes || len == 0) return;

    pthread_mutex_lock(&buf->m_mutex);
    FdbByteBuf before, after;
    fdb_materialize_locked(buf, &before);
    fdb_buf_init(&after);
    fdb_buf_assign(&after, before.data, before.size);

    int64_t clamped = fdb_clamp_i64(pos, 0, (int64_t)after.size);
    size_t ins_pos = (size_t)clamped;

    if (!fdb_buf_reserve(&after, after.size + len + 1)) {
        fdb_buf_free(&before);
        fdb_buf_free(&after);
        pthread_mutex_unlock(&buf->m_mutex);
        return;
    }

    memmove(after.data + ins_pos + len, after.data + ins_pos, after.size - ins_pos);
    memcpy(after.data + ins_pos, bytes, len);
    after.size += len;
    after.data[after.size] = '\0';

    fdb_push_history_locked(buf, &before, &after);
    fdb_apply_data_snapshot_locked(buf, &after);

    fdb_buf_free(&before);
    fdb_buf_free(&after);

    void (*on_data_changed)(void *) = buf->m_cbs.onDataChanged;
    void *ud = buf->m_userData;
    pthread_mutex_unlock(&buf->m_mutex);

    if (on_data_changed) on_data_changed(ud);
}

void fdb_remove_bytes(FileDataBuffer *buf, int64_t pos, int64_t length) {
    if (!buf || length <= 0) return;

    pthread_mutex_lock(&buf->m_mutex);
    FdbByteBuf before;
    fdb_materialize_locked(buf, &before);
    int64_t total = (int64_t)before.size;
    if (pos < 0 || pos >= total) {
        fdb_buf_free(&before);
        pthread_mutex_unlock(&buf->m_mutex);
        return;
    }

    int64_t bounded_len = fdb_min_i64(length, total - pos);
    size_t rm_pos = (size_t)pos;
    size_t rm_len = (size_t)bounded_len;

    FdbByteBuf after;
    fdb_buf_init(&after);
    fdb_buf_assign(&after, before.data, before.size);
    memmove(after.data + rm_pos, after.data + rm_pos + rm_len, after.size - rm_pos - rm_len);
    after.size -= rm_len;
    after.data[after.size] = '\0';

    fdb_push_history_locked(buf, &before, &after);
    fdb_apply_data_snapshot_locked(buf, &after);

    fdb_buf_free(&before);
    fdb_buf_free(&after);

    void (*on_data_changed)(void *) = buf->m_cbs.onDataChanged;
    void *ud = buf->m_userData;
    pthread_mutex_unlock(&buf->m_mutex);

    if (on_data_changed) on_data_changed(ud);
}

void fdb_undo(FileDataBuffer *buf) {
    if (!buf) return;
    pthread_mutex_lock(&buf->m_mutex);
    fdb_end_history_group_locked(buf);

    FdbHistoryEntry entry;
    if (!fdb_history_list_pop_last(&buf->m_undoStack, &entry)) {
        pthread_mutex_unlock(&buf->m_mutex);
        return;
    }

    size_t max_entries = buf->m_maxHistoryEntries ? buf->m_maxHistoryEntries : FDB_MAX_HISTORY_ENTRIES;
    fdb_history_list_push(&buf->m_redoStack, &entry.before, &entry.after,
                          entry.cursorPosBefore, entry.cursorPosAfter, max_entries);
    fdb_apply_data_snapshot_locked(buf, &entry.before);
    int64_t cursor_pos = entry.cursorPosBefore;
    fdb_history_entry_free(&entry);

    void (*on_data_changed)(void *) = buf->m_cbs.onDataChanged;
    void (*on_cursor_restore)(void *, int64_t) = buf->m_cbs.onCursorRestoreRequested;
    void *ud = buf->m_userData;
    pthread_mutex_unlock(&buf->m_mutex);

    if (on_data_changed) on_data_changed(ud);
    if (on_cursor_restore) on_cursor_restore(ud, cursor_pos);
}

void fdb_redo(FileDataBuffer *buf) {
    if (!buf) return;
    pthread_mutex_lock(&buf->m_mutex);
    fdb_end_history_group_locked(buf);

    FdbHistoryEntry entry;
    if (!fdb_history_list_pop_last(&buf->m_redoStack, &entry)) {
        pthread_mutex_unlock(&buf->m_mutex);
        return;
    }

    size_t max_entries = buf->m_maxHistoryEntries ? buf->m_maxHistoryEntries : FDB_MAX_HISTORY_ENTRIES;
    fdb_history_list_push(&buf->m_undoStack, &entry.before, &entry.after,
                          entry.cursorPosBefore, entry.cursorPosAfter, max_entries);
    fdb_apply_data_snapshot_locked(buf, &entry.after);
    int64_t cursor_pos = entry.cursorPosAfter;
    fdb_history_entry_free(&entry);

    void (*on_data_changed)(void *) = buf->m_cbs.onDataChanged;
    void (*on_cursor_restore)(void *, int64_t) = buf->m_cbs.onCursorRestoreRequested;
    void *ud = buf->m_userData;
    pthread_mutex_unlock(&buf->m_mutex);

    if (on_data_changed) on_data_changed(ud);
    if (on_cursor_restore) on_cursor_restore(ud, cursor_pos);
}

int fdb_can_undo(const FileDataBuffer *buf) {
    if (!buf) return 0;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    int ok = buf->m_undoStack.count > 0 ? 1 : 0;
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
    return ok;
}

int fdb_can_redo(const FileDataBuffer *buf) {
    if (!buf) return 0;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    int ok = buf->m_redoStack.count > 0 ? 1 : 0;
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
    return ok;
}

void fdb_begin_history_group(FileDataBuffer *buf) {
    if (!buf) return;
    pthread_mutex_lock(&buf->m_mutex);
    if (buf->m_historyGroupActive) {
        pthread_mutex_unlock(&buf->m_mutex);
        return;
    }
    buf->m_historyGroupActive = 1;
    fdb_buf_free(&buf->m_historyGroupBefore);
    fdb_buf_free(&buf->m_historyGroupAfter);
    buf->m_historyGroupCursorBefore = 0;
    buf->m_historyGroupCursorAfter = 0;
    pthread_mutex_unlock(&buf->m_mutex);
}

void fdb_set_pending_cursor_pos(FileDataBuffer *buf, int64_t cursorBefore, int64_t cursorAfter) {
    if (!buf) return;
    pthread_mutex_lock(&buf->m_mutex);
    buf->m_pendingCursorBefore = cursorBefore;
    buf->m_pendingCursorAfter = cursorAfter;
    pthread_mutex_unlock(&buf->m_mutex);
}

void fdb_end_history_group(FileDataBuffer *buf) {
    if (!buf) return;
    pthread_mutex_lock(&buf->m_mutex);
    fdb_end_history_group_locked(buf);
    pthread_mutex_unlock(&buf->m_mutex);
}

void fdb_end_history_group_locked(FileDataBuffer *buf) {
    if (!buf->m_historyGroupActive) return;

    if (buf->m_historyGroupBefore.size > 0 || buf->m_historyGroupAfter.size > 0) {
        size_t max_entries = buf->m_maxHistoryEntries ? buf->m_maxHistoryEntries : FDB_MAX_HISTORY_ENTRIES;
        fdb_history_list_push(&buf->m_undoStack, &buf->m_historyGroupBefore, &buf->m_historyGroupAfter,
                              buf->m_historyGroupCursorBefore, buf->m_historyGroupCursorAfter, max_entries);
        fdb_history_list_clear(&buf->m_redoStack);
    }

    buf->m_historyGroupActive = 0;
    fdb_buf_free(&buf->m_historyGroupBefore);
    fdb_buf_free(&buf->m_historyGroupAfter);
    buf->m_historyGroupCursorBefore = 0;
    buf->m_historyGroupCursorAfter = 0;
}

void fdb_set_byte(FileDataBuffer *buf, int64_t pos, char byte) {
    if (!buf) return;
    pthread_mutex_lock(&buf->m_mutex);

    FdbByteBuf before;
    fdb_materialize_locked(buf, &before);
    int64_t total_size = (int64_t)before.size;
    if (pos < 0 || pos >= total_size || before.data[pos] == byte) {
        fdb_buf_free(&before);
        pthread_mutex_unlock(&buf->m_mutex);
        return;
    }

    FdbByteBuf after;
    fdb_buf_init(&after);
    fdb_buf_assign(&after, before.data, before.size);
    after.data[pos] = byte;

    fdb_push_history_locked(buf, &before, &after);
    fdb_apply_data_snapshot_locked(buf, &after);

    fdb_buf_free(&before);
    fdb_buf_free(&after);

    void (*on_byte_changed)(void *, int64_t) = buf->m_cbs.onByteChanged;
    void (*on_data_changed)(void *) = buf->m_cbs.onDataChanged;
    void *ud = buf->m_userData;
    pthread_mutex_unlock(&buf->m_mutex);

    if (on_byte_changed) on_byte_changed(ud, pos);
    if (on_data_changed) on_data_changed(ud);
}

char fdb_get_byte(const FileDataBuffer *buf, int64_t pos) {
    if (!buf) return 0;
    FdbByteBuf b;
    if (!fdb_read(buf, pos, 1, &b) || b.size == 0) {
        fdb_buf_free(&b);
        return 0;
    }
    char c = b.data[0];
    fdb_buf_free(&b);
    return c;
}

void fdb_set_bytes(FileDataBuffer *buf, int64_t pos, const char *bytes, size_t len) {
    if (!buf || !bytes || len == 0) return;

    pthread_mutex_lock(&buf->m_mutex);
    FdbByteBuf before;
    fdb_materialize_locked(buf, &before);
    int64_t total_size = (int64_t)before.size;
    if (pos < 0 || pos >= total_size) {
        fdb_buf_free(&before);
        pthread_mutex_unlock(&buf->m_mutex);
        return;
    }

    int64_t max_length = fdb_min_i64((int64_t)len, total_size - pos);
    if (max_length <= 0) {
        fdb_buf_free(&before);
        pthread_mutex_unlock(&buf->m_mutex);
        return;
    }

    FdbByteBuf after;
    fdb_buf_init(&after);
    fdb_buf_assign(&after, before.data, before.size);

    int changed = 0;
    for (int64_t i = 0; i < max_length; ++i) {
        if (after.data[pos + i] != bytes[i]) {
            after.data[pos + i] = bytes[i];
            changed = 1;
        }
    }

    if (!changed) {
        fdb_buf_free(&before);
        fdb_buf_free(&after);
        pthread_mutex_unlock(&buf->m_mutex);
        return;
    }

    fdb_push_history_locked(buf, &before, &after);
    fdb_apply_data_snapshot_locked(buf, &after);

    fdb_buf_free(&before);
    fdb_buf_free(&after);

    void (*on_bytes_changed)(void *, int64_t, int64_t) = buf->m_cbs.onBytesChanged;
    void (*on_data_changed)(void *) = buf->m_cbs.onDataChanged;
    void *ud = buf->m_userData;
    pthread_mutex_unlock(&buf->m_mutex);

    if (on_bytes_changed) on_bytes_changed(ud, pos, max_length);
    if (on_data_changed) on_data_changed(ud);
}

int64_t fdb_size(const FileDataBuffer *buf) {
    if (!buf) return 0;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    int64_t s = buf->m_materialized ? (int64_t)buf->m_data.size : buf->m_baseSize;
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
    return s;
}

void fdb_set_selection(FileDataBuffer *buf, int64_t pos, int64_t length) {
    if (!buf) return;
    pthread_mutex_lock(&buf->m_mutex);
    if (buf->m_selectionPos == pos && buf->m_selectionLength == length) {
        pthread_mutex_unlock(&buf->m_mutex);
        return;
    }
    buf->m_selectionPos = pos;
    buf->m_selectionLength = length;

    void (*on_sel_changed)(void *, int64_t, int64_t) = buf->m_cbs.onSelectionChanged;
    void *ud = buf->m_userData;
    pthread_mutex_unlock(&buf->m_mutex);

    if (on_sel_changed) on_sel_changed(ud, pos, length);
}

void fdb_get_selection(const FileDataBuffer *buf, int64_t *pos, int64_t *length) {
    if (!buf) return;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    if (pos) *pos = buf->m_selectionPos;
    if (length) *length = buf->m_selectionLength;
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
}

uint32_t fdb_original_hash(const FileDataBuffer *buf) {
    if (!buf) return 0;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    uint32_t h = buf->m_originalHash;
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
    return h;
}

uint32_t fdb_current_hash(const FileDataBuffer *buf) {
    if (!buf) return 0;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    uint32_t h = fdb_compute_current_hash_locked(buf);
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
    return h;
}

int fdb_is_modified(const FileDataBuffer *buf) {
    if (!buf) return 0;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    int mod = (fdb_compute_current_hash_locked(buf) != buf->m_originalHash) ? 1 : 0;
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
    return mod;
}

void fdb_mark_saved(FileDataBuffer *buf) {
    if (!buf) return;
    pthread_mutex_lock(&buf->m_mutex);
    buf->m_originalHash = fdb_compute_current_hash_locked(buf);
    pthread_mutex_unlock(&buf->m_mutex);
}

int fdb_save_to_file(FileDataBuffer *buf, const char *filePath) {
    if (!buf) return 0;
    pthread_mutex_lock(&buf->m_mutex);

    const char *target = (filePath && *filePath) ? filePath : buf->m_filePath;
    if (!target || !*target) {
        pthread_mutex_unlock(&buf->m_mutex);
        return 0;
    }

    FdbByteBuf payload;
    if (!fdb_materialize_locked(buf, &payload)) {
        pthread_mutex_unlock(&buf->m_mutex);
        return 0;
    }

    int keep_file_backed = buf->m_fileBacked;
    int source_was_open = (buf->m_file != NULL);
    if (source_was_open) {
        fclose(buf->m_file);
        buf->m_file = NULL;
    }

    char tmp_path[4096];
    int n_tmp = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%ld", target, (long)getpid());
    if (n_tmp < 0 || n_tmp >= (int)sizeof(tmp_path)) {
        fdb_buf_free(&payload);
        pthread_mutex_unlock(&buf->m_mutex);
        return 0;
    }

    FILE *out = fopen(tmp_path, "wb");
    if (!out) {
        if (source_was_open && buf->m_filePath) {
            buf->m_file = fopen(buf->m_filePath, "rb");
        }
        fdb_buf_free(&payload);
        pthread_mutex_unlock(&buf->m_mutex);
        return 0;
    }

    size_t written = 0;
    if (payload.size > 0) {
        written = fwrite(payload.data, 1, payload.size, out);
    }
    fflush(out);
    int err = ferror(out);
    fclose(out);

    if (err || written != payload.size) {
        unlink(tmp_path);
        if (source_was_open && buf->m_filePath) {
            buf->m_file = fopen(buf->m_filePath, "rb");
        }
        fdb_buf_free(&payload);
        pthread_mutex_unlock(&buf->m_mutex);
        return 0;
    }

    if (rename(tmp_path, target) != 0) {
        unlink(tmp_path);
        if (source_was_open && buf->m_filePath) {
            buf->m_file = fopen(buf->m_filePath, "rb");
        }
        fdb_buf_free(&payload);
        pthread_mutex_unlock(&buf->m_mutex);
        return 0;
    }

    char *new_path = fdb_strdup_safe(target);
    if (new_path) {
        free(buf->m_filePath);
        buf->m_filePath = new_path;
    }

    fdb_close_file_locked(buf);
    buf->m_baseSize = (int64_t)payload.size;
    fdb_reset_overlay_locked(buf);

    if (keep_file_backed || (int64_t)payload.size >= FDB_LARGE_FILE_THRESHOLD) {
        FILE *rf = fopen(buf->m_filePath, "rb");
        if (rf) {
            buf->m_file = rf;
            fdb_buf_free(&buf->m_data);
            buf->m_fileBacked = 1;
            buf->m_materialized = 0;
        } else {
            fdb_buf_assign(&buf->m_data, payload.data, payload.size);
            buf->m_fileBacked = 0;
            buf->m_materialized = 1;
        }
    } else {
        fdb_buf_assign(&buf->m_data, payload.data, payload.size);
        buf->m_fileBacked = 0;
        buf->m_materialized = 1;
    }

    buf->m_originalHash = fdb_compute_current_hash_locked(buf);
    fdb_buf_free(&payload);
    pthread_mutex_unlock(&buf->m_mutex);
    return 1;
}

int64_t fdb_index_of(const FileDataBuffer *buf, const char *needle, size_t needle_len, int64_t from) {
    if (!buf || !needle || needle_len == 0) return -1;

    FdbByteBuf cur;
    if (!fdb_data(buf, &cur)) return -1;

    int64_t start = fdb_max_i64(0, from);
    if ((size_t)start + needle_len > cur.size) {
        fdb_buf_free(&cur);
        return -1;
    }

    for (size_t i = (size_t)start; i + needle_len <= cur.size; ++i) {
        if (memcmp(cur.data + i, needle, needle_len) == 0) {
            fdb_buf_free(&cur);
            return (int64_t)i;
        }
    }

    fdb_buf_free(&cur);
    return -1;
}

int64_t fdb_last_index_of(const FileDataBuffer *buf, const char *needle, size_t needle_len, int64_t from) {
    if (!buf || !needle || needle_len == 0) return -1;

    FdbByteBuf cur;
    if (!fdb_data(buf, &cur) || cur.size < needle_len) {
        fdb_buf_free(&cur);
        return -1;
    }

    size_t max_start = cur.size - needle_len;
    size_t start = max_start;
    if (from >= 0 && (size_t)from < max_start) {
        start = (size_t)from;
    }

    for (size_t i = start + 1; i > 0; --i) {
        size_t idx = i - 1;
        if (memcmp(cur.data + idx, needle, needle_len) == 0) {
            fdb_buf_free(&cur);
            return (int64_t)idx;
        }
    }

    fdb_buf_free(&cur);
    return -1;
}

int fdb_is_file_backed(const FileDataBuffer *buf) {
    if (!buf) return 0;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    int v = buf->m_fileBacked ? 1 : 0;
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
    return v;
}

int fdb_is_materialized(const FileDataBuffer *buf) {
    if (!buf) return 0;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    int v = buf->m_materialized ? 1 : 0;
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
    return v;
}

int fdb_is_large_file(const FileDataBuffer *buf) {
    if (!buf) return 0;
    pthread_mutex_lock((pthread_mutex_t *)&buf->m_mutex);
    int64_t sz = buf->m_materialized ? (int64_t)buf->m_data.size : buf->m_baseSize;
    int v = (sz >= FDB_LARGE_FILE_THRESHOLD) ? 1 : 0;
    pthread_mutex_unlock((pthread_mutex_t *)&buf->m_mutex);
    return v;
}
