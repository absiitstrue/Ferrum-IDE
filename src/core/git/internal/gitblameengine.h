#pragma once

#include "../blamelineinfo.h"

#include <stddef.h>

typedef struct GitRepository GitRepository;

/** Computes synchronous blame data for an opened repository. */
BlameLineInfo *git_blame_engine_blame_file(GitRepository *repository,
                                           const char *relativeFilePath,
                                           size_t *outCount);
