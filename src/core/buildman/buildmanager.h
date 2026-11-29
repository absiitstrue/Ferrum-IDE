#ifndef BUILDMANAGER_H
#define BUILDMANAGER_H

#include <sys/types.h>
#include "logView/logview.h"

typedef struct {
    pid_t pid;
    int stdout_fd;
    int stderr_fd;
    char *work_path;
    char *command;
    logView *log_view_widg;
} BuildManager;

void build_manager_init(BuildManager *bm, const char *work_path, const char *command, logView *log_view_widg);
void build_manager_destroy(BuildManager *bm);

void build_manager_build(BuildManager *bm);
void build_manager_poll(BuildManager *bm);
void build_manager_stop(BuildManager *bm);

#endif /* BUILDMANAGER_H */
