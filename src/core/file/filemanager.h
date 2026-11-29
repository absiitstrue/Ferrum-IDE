#ifndef FILEMANAGER_H
#define FILEMANAGER_H

#include <stddef.h>
#include "filecontext.h"

typedef struct {
    char *data;
    size_t size;
} FmByteBuf;

typedef struct {
    char *raw_json;
} FmJsonObj;

void file_manager_save_file(FileContext *fc, const FmByteBuf *data);
FmByteBuf file_manager_open_file(FileContext *fc);

void file_manager_save_json(FileContext *fc, const FmJsonObj *json);
FmJsonObj file_manager_load_json(FileContext *fc);

#endif // FILEMANAGER_H
