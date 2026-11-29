#include "filemanager.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

static int fm_dir_exists(const char *path) {
    struct stat st;
    if (!path || !*path) {
        return 0;
    }
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int fm_file_exists(const char *path) {
    struct stat st;
    if (!path || !*path) {
        return 0;
    }
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static int fm_mkdir_p(const char *path) {
    if (!path || !*path) {
        return 0;
    }

    char tmp[4096];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(tmp)) {
        return 0;
    }

    memcpy(tmp, path, len + 1);
    while (len > 1 && tmp[len - 1] == '/') {
        tmp[--len] = '\0';
    }

    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0775) != 0 && errno != EEXIST) {
                return 0;
            }
            *p = '/';
        }
    }

    if (mkdir(tmp, 0775) != 0 && errno != EEXIST) {
        return 0;
    }
    return 1;
}

static int fm_ensure_parent_dir(const char *filepath) {
    if (!filepath || !*filepath) {
        return 0;
    }

    const char *slash = strrchr(filepath, '/');
    if (!slash) {
        return 1;
    }

    size_t dir_len = (size_t)(slash - filepath);
    if (dir_len == 0) {
        return 1;
    }

    char dir_path[4096];
    if (dir_len >= sizeof(dir_path)) {
        return 0;
    }

    memcpy(dir_path, filepath, dir_len);
    dir_path[dir_len] = '\0';

    if (fm_dir_exists(dir_path)) {
        return 1;
    }
    return fm_mkdir_p(dir_path);
}

void file_manager_save_file(FileContext *fc, const FmByteBuf *data) {
    if (!fc || !fc->m_filePath || !*fc->m_filePath) {
        return;
    }

    if (!fm_ensure_parent_dir(fc->m_filePath)) {
        fprintf(stderr, "File open failed: cannot create parent directory for %s\n", fc->m_filePath);
        return;
    }

    FILE *f = fopen(fc->m_filePath, "wb");
    if (!f) {
        fprintf(stderr, "File open failed: %s: %s\n", fc->m_filePath, strerror(errno));
        return;
    }

    if (data && data->data && data->size > 0) {
        (void)fwrite(data->data, 1, data->size, f);
    }
    fclose(f);
}

FmByteBuf file_manager_open_file(FileContext *fc) {
    FmByteBuf out;
    out.data = NULL;
    out.size = 0;

    if (!fc || !fc->m_filePath || !*fc->m_filePath) {
        return out;
    }

    FILE *file = fopen(fc->m_filePath, "rb");
    if (!file) {
        return out;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return out;
    }

    long sz = ftell(file);
    if (sz < 0) {
        fclose(file);
        return out;
    }
    rewind(file);

    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(file);
        return out;
    }

    size_t n = fread(buf, 1, (size_t)sz, file);
    buf[n] = '\0';
    fclose(file);

    out.data = buf;
    out.size = n;

    fc->m_bytesCount = (uint64_t)n;
    fc->m_startOffset = 0;
    fc->m_endOffset = (n == 0) ? 0 : (uint64_t)(n - 1);

    return out;
}

void file_manager_save_json(FileContext *fc, const FmJsonObj *json) {
    if (!fc || !fc->m_filePath || !*fc->m_filePath) {
        return;
    }

    if (!fm_file_exists(fc->m_filePath)) {
        (void)fm_ensure_parent_dir(fc->m_filePath);
    }

    printf("%s\n", fc->m_filePath);

    FILE *f = fopen(fc->m_filePath, "wb");
    if (!f) {
        return;
    }

    printf("file open\n");

    const char *text = (json && json->raw_json) ? json->raw_json : "{}";
    size_t text_len = strlen(text);
    (void)fwrite(text, 1, text_len, f);

    printf("%s\n", text);
    fclose(f);
}

FmJsonObj file_manager_load_json(FileContext *fc) {
    FmJsonObj root;
    root.raw_json = NULL;

    if (!fc || !fc->m_filePath || !*fc->m_filePath) {
        return root;
    }

    FILE *file = fopen(fc->m_filePath, "rb");
    if (!file) {
        return root;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return root;
    }

    long sz = ftell(file);
    if (sz < 0) {
        fclose(file);
        return root;
    }
    rewind(file);

    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(file);
        return root;
    }

    size_t n = fread(buf, 1, (size_t)sz, file);
    buf[n] = '\0';
    fclose(file);

    root.raw_json = buf;
    return root;
}
