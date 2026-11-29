#pragma once

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/**
 * @brief Git metadata associated with a single line in a file.
 *
 * This transport type belongs to the Git core component. UI consumers may
 * render it in any way without making the Git implementation depend on them.
 */
typedef struct {
    char *authorName;
    char *authorEmail;
    time_t commitDate;
    char *shortOid;
    char *fullOid;
    char *commitSummary;
    int isUncommitted;
} BlameLineInfo;

static inline void blame_line_info_init(BlameLineInfo *info) {
    if (!info) {
        return;
    }
    memset(info, 0, sizeof(*info));
}

static inline void blame_line_info_destroy(BlameLineInfo *info) {
    if (!info) {
        return;
    }
    free(info->authorName);
    free(info->authorEmail);
    free(info->shortOid);
    free(info->fullOid);
    free(info->commitSummary);
    memset(info, 0, sizeof(*info));
}
