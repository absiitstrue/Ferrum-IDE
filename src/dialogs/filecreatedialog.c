#include "filecreatedialog.h"

#include <errno.h>
#include <fcntl.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    GtkWindow *win;
    GtkEntry *entry;
    char *dir_path;
    gboolean is_dir;
    gboolean *out_accepted;
    GMainLoop *loop;
} FileCreateDialogCtx;

static void show_message_dialog(GtkWindow *parent, const char *title, const char *message) {
    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), title ? title : "Message");
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 320, -1);

    if (parent) {
        gtk_window_set_transient_for(GTK_WINDOW(dialog), parent);
    }

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(box, 16);
    gtk_widget_set_margin_end(box, 16);
    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 16);
    gtk_window_set_child(GTK_WINDOW(dialog), box);

    GtkWidget *label = gtk_label_new(message ? message : "");
    gtk_label_set_wrap(GTK_LABEL(label), TRUE);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(box), label);

    GtkWidget *ok_btn = gtk_button_new_with_label("OK");
    gtk_widget_set_halign(ok_btn, GTK_ALIGN_END);
    gtk_box_append(GTK_BOX(box), ok_btn);

    GMainLoop *msg_loop = g_main_loop_new(NULL, FALSE);
    g_signal_connect_swapped(ok_btn, "clicked", G_CALLBACK(g_main_loop_quit), msg_loop);
    g_signal_connect_swapped(dialog, "close-request", G_CALLBACK(g_main_loop_quit), msg_loop);

    gtk_window_present(GTK_WINDOW(dialog));
    g_main_loop_run(msg_loop);

    g_main_loop_unref(msg_loop);
    gtk_window_destroy(GTK_WINDOW(dialog));
}

static void close_dialog_loop(FileCreateDialogCtx *ctx) {
    if (!ctx) {
        return;
    }
    if (ctx->win) {
        gtk_window_destroy(ctx->win);
        ctx->win = NULL;
    }
    if (ctx->loop && g_main_loop_is_running(ctx->loop)) {
        g_main_loop_quit(ctx->loop);
    }
}

static gboolean ensure_dir_recursive(const char *path) {
    if (!path || *path == '\0') {
        return FALSE;
    }
    if (g_mkdir_with_parents(path, 0755) == 0) {
        return TRUE;
    }
    return g_file_test(path, G_FILE_TEST_IS_DIR);
}

void onCreateClicked(GtkButton *button, gpointer user_data) {
    (void)button;
    FileCreateDialogCtx *ctx = (FileCreateDialogCtx *)user_data;
    if (!ctx || !ctx->entry) {
        return;
    }

    const char *file_name = gtk_editable_get_text(GTK_EDITABLE(ctx->entry));
    if (!file_name || file_name[0] == '\0') {
        show_message_dialog(
            ctx->win,
            "Error",
            ctx->is_dir ? "Enter folder name!" : "Enter file name!"
        );
        return;
    }

    if (!ctx->dir_path || ctx->dir_path[0] == '\0') {
        show_message_dialog(ctx->win, "Error", "No directory specified!");
        return;
    }

    if (!g_file_test(ctx->dir_path, G_FILE_TEST_IS_DIR)) {
        char msg[1024];
        snprintf(msg, sizeof(msg), "Directory does not exist: %s", ctx->dir_path);
        show_message_dialog(ctx->win, "Error", msg);
        return;
    }

    char *full_path = g_build_filename(ctx->dir_path, file_name, NULL);
    if (!full_path) {
        show_message_dialog(ctx->win, "Error", "Memory allocation failed!");
        return;
    }

    if (ctx->is_dir) {
        if (!ensure_dir_recursive(full_path)) {
            g_free(full_path);
            show_message_dialog(ctx->win, "Error", "Failed to create directory!");
            return;
        }
        g_free(full_path);
        if (ctx->out_accepted) {
            *ctx->out_accepted = TRUE;
        }
        close_dialog_loop(ctx);
    } else {
        char *parent_dir = g_path_get_dirname(full_path);
        if (!parent_dir || !ensure_dir_recursive(parent_dir)) {
            g_free(parent_dir);
            g_free(full_path);
            show_message_dialog(ctx->win, "Error", "Failed to create parent directory!");
            return;
        }
        g_free(parent_dir);

        int fd = open(full_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) {
            char msg[1024];
            snprintf(msg, sizeof(msg), "Failed to create file: %s", strerror(errno));
            g_free(full_path);
            show_message_dialog(ctx->win, "Error", msg);
            return;
        }

        close(fd);
        g_free(full_path);

        if (ctx->out_accepted) {
            *ctx->out_accepted = TRUE;
        }
        close_dialog_loop(ctx);
    }
}

static gboolean on_dialog_close_request(GtkWindow *window, gpointer user_data) {
    (void)window;
    FileCreateDialogCtx *ctx = (FileCreateDialogCtx *)user_data;
    if (ctx) {
        if (ctx->out_accepted) {
            *ctx->out_accepted = FALSE;
        }
        ctx->win = NULL;
        if (ctx->loop && g_main_loop_is_running(ctx->loop)) {
            g_main_loop_quit(ctx->loop);
        }
    }
    return FALSE;
}

gboolean FileCreateDialog(GtkWindow *parent, const char *path, gboolean _is_dir) {
    gboolean accepted = FALSE;
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);

    FileCreateDialogCtx ctx = {
        .win = GTK_WINDOW(gtk_window_new()),
        .entry = GTK_ENTRY(gtk_entry_new()),
        .dir_path = path ? g_strdup(path) : NULL,
        .is_dir = _is_dir,
        .out_accepted = &accepted,
        .loop = loop
    };

    if (_is_dir) {
        gtk_window_set_title(ctx.win, "Create folder");
        gtk_entry_set_placeholder_text(ctx.entry, "Enter folder name...");
    } else {
        gtk_window_set_title(ctx.win, "Create file");
        gtk_entry_set_placeholder_text(ctx.entry, "Enter file name...");
    }

    gtk_window_set_default_size(ctx.win, 300, 100);
    gtk_window_set_resizable(ctx.win, FALSE);
    gtk_window_set_modal(ctx.win, TRUE);
    if (parent) {
        gtk_window_set_transient_for(ctx.win, parent);
    }

    GtkWidget *layout = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(layout, 12);
    gtk_widget_set_margin_end(layout, 12);
    gtk_widget_set_margin_top(layout, 12);
    gtk_widget_set_margin_bottom(layout, 12);
    gtk_window_set_child(ctx.win, layout);

    gtk_box_append(GTK_BOX(layout), GTK_WIDGET(ctx.entry));

    GtkWidget *button = gtk_button_new_with_label("Create");
    gtk_box_append(GTK_BOX(layout), button);

    g_signal_connect(button, "clicked", G_CALLBACK(onCreateClicked), &ctx);
    g_signal_connect(ctx.win, "close-request", G_CALLBACK(on_dialog_close_request), &ctx);

    gtk_window_present(ctx.win);
    g_main_loop_run(loop);

    g_free(ctx.dir_path);
    g_main_loop_unref(loop);

    return accepted;
}
