#define _POSIX_C_SOURCE 200809L

#include "buildmanager.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef BM_BUF_SIZE
#define BM_BUF_SIZE 4096
#endif

static char *bm_strdup(const char *s) {
    if (!s) {
        return NULL;
    }
    size_t n = strlen(s);
    char *p = (char *)malloc(n + 1);
    if (!p) {
        return NULL;
    }
    memcpy(p, s, n + 1);
    return p;
}

static void bm_set_blocking(int fd, int blocking) {
    if (fd < 0) {
        return;
    }
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        return;
    }
    if (blocking) {
        flags &= ~O_NONBLOCK;
    } else {
        flags |= O_NONBLOCK;
    }
    (void)fcntl(fd, F_SETFL, flags);
}

static void bm_close_fd(int *fd) {
    if (fd && *fd >= 0) {
        close(*fd);
        *fd = -1;
    }
}

static void bm_drain_fd(int fd, int blocking, logView *lv, int is_stderr) {
    if (fd < 0) {
        return;
    }
    bm_set_blocking(fd, blocking);

    char buf[BM_BUF_SIZE + 1];
    for (;;) {
        ssize_t n = read(fd, buf, BM_BUF_SIZE);
        if (n > 0) {
            buf[n] = '\0';
            if (lv) {
                if (is_stderr) {
                    log_view_on_error_received(lv, buf);
                } else {
                    log_view_on_output_received(lv, buf);
                }
            }
        } else if (n == 0) {
            break;
        } else {
            if (errno == EINTR) {
                continue;
            }
            if (!blocking && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                break;
            }
            break;
        }
    }
}

void build_manager_init(BuildManager *bm, const char *work_path, const char *command, logView *log_view_widg) {
    if (!bm) {
        return;
    }
    memset(bm, 0, sizeof(*bm));
    bm->pid = -1;
    bm->stdout_fd = -1;
    bm->stderr_fd = -1;
    bm->work_path = bm_strdup(work_path);
    bm->command = bm_strdup(command);
    bm->log_view_widg = log_view_widg;
}

void build_manager_destroy(BuildManager *bm) {
    if (!bm) {
        return;
    }
    build_manager_stop(bm);
    free(bm->work_path);
    bm->work_path = NULL;
    free(bm->command);
    bm->command = NULL;
    bm->log_view_widg = NULL;
}

void build_manager_build(BuildManager *bm) {
    if (!bm || !bm->command || bm->command[0] == '\0' || bm->pid > 0) {
        return;
    }

    int out_pipe[2] = {-1, -1};
    int err_pipe[2] = {-1, -1};

    if (pipe(out_pipe) != 0) {
        return;
    }
    if (pipe(err_pipe) != 0) {
        close(out_pipe[0]);
        close(out_pipe[1]);
        return;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(out_pipe[0]);
        close(out_pipe[1]);
        close(err_pipe[0]);
        close(err_pipe[1]);
        return;
    }

    if (pid == 0) {
        close(out_pipe[0]);
        close(err_pipe[0]);

        (void)setpgid(0, 0);

        if (dup2(out_pipe[1], STDOUT_FILENO) < 0 || dup2(err_pipe[1], STDERR_FILENO) < 0) {
            _exit(127);
        }

        close(out_pipe[1]);
        close(err_pipe[1]);

        if (bm->work_path && bm->work_path[0] != '\0') {
            if (chdir(bm->work_path) != 0) {
                _exit(127);
            }
        }

        char *argv_sh[4];
        argv_sh[0] = "sh";
        argv_sh[1] = "-c";
        argv_sh[2] = bm->command;
        argv_sh[3] = NULL;

        execvp("sh", argv_sh);
        _exit(127);
    }

    (void)setpgid(pid, pid);
    close(out_pipe[1]);
    close(err_pipe[1]);

    bm->pid = pid;
    bm->stdout_fd = out_pipe[0];
    bm->stderr_fd = err_pipe[0];
    bm_set_blocking(bm->stdout_fd, 0);
    bm_set_blocking(bm->stderr_fd, 0);
}

void build_manager_poll(BuildManager *bm) {
    if (!bm || bm->pid <= 0) {
        return;
    }

    bm_drain_fd(bm->stdout_fd, 0, bm->log_view_widg, 0);
    bm_drain_fd(bm->stderr_fd, 0, bm->log_view_widg, 1);

    int status = 0;
    pid_t w;
    do {
        w = waitpid(bm->pid, &status, WNOHANG);
    } while (w < 0 && errno == EINTR);

    if (w == bm->pid) {
        bm_drain_fd(bm->stdout_fd, 1, bm->log_view_widg, 0);
        bm_drain_fd(bm->stderr_fd, 1, bm->log_view_widg, 1);
        bm->pid = -1;
        bm_close_fd(&bm->stdout_fd);
        bm_close_fd(&bm->stderr_fd);
        if (bm->log_view_widg) {
            log_view_on_output_received(bm->log_view_widg, "Finish");
        }
    }
}

void build_manager_stop(BuildManager *bm) {
    if (!bm) {
        return;
    }
    if (bm->pid > 0) {
        pid_t pgid = getpgid(bm->pid);
        if (pgid > 1) {
            (void)kill(-pgid, SIGKILL);
        } else {
            (void)kill(bm->pid, SIGKILL);
        }
        pid_t w;
        do {
            w = waitpid(bm->pid, NULL, 0);
        } while (w < 0 && errno == EINTR);
        bm->pid = -1;
    }
    bm_close_fd(&bm->stdout_fd);
    bm_close_fd(&bm->stderr_fd);
}
