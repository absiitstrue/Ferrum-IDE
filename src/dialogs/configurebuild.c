#include "configurebuild.h"
#include <string.h>

typedef struct {
    GtkWindow *win;
    ProjectInfo *proj_info;
    GtkEntry *build_command_entry;
    gboolean *out_accepted;
    GMainLoop *loop;
} ConfigureBuildCtx;

static void trim_in_place(char *str) {
    if (!str || !*str) {
        return;
    }

    size_t len = strlen(str);
    size_t start = 0;
    while (start < len && (str[start] == ' ' || str[start] == '\t' ||
                           str[start] == '\r' || str[start] == '\n')) {
        start++;
    }

    size_t end = len;
    while (end > start && (str[end - 1] == ' ' || str[end - 1] == '\t' ||
                           str[end - 1] == '\r' || str[end - 1] == '\n')) {
        end--;
    }

    size_t new_len = end - start;
    if (start > 0 && new_len > 0) {
        memmove(str, str + start, new_len);
    }
    str[new_len] = '\0';
}

static void close_loop(ConfigureBuildCtx *ctx) {
    if (ctx && ctx->loop && g_main_loop_is_running(ctx->loop)) {
        g_main_loop_quit(ctx->loop);
    }
}

void saveConfigureClicked(GtkButton *button, gpointer user_data) {
    (void)button;
    ConfigureBuildCtx *ctx = (ConfigureBuildCtx *)user_data;
    if (!ctx) {
        return;
    }

    if (ctx->proj_info && ctx->build_command_entry) {
        const char *raw_text = gtk_editable_get_text(GTK_EDITABLE(ctx->build_command_entry));
        if (raw_text) {
            snprintf(ctx->proj_info->buildCommand, sizeof(ctx->proj_info->buildCommand), "%s", raw_text);
            trim_in_place(ctx->proj_info->buildCommand);
        } else {
            ctx->proj_info->buildCommand[0] = '\0';
        }
    }

    if (ctx->out_accepted) {
        *ctx->out_accepted = TRUE;
    }

    if (ctx->win) {
        gtk_window_destroy(ctx->win);
        ctx->win = NULL;
    }

    close_loop(ctx);
}

void cancelClicked(GtkButton *button, gpointer user_data) {
    (void)button;
    ConfigureBuildCtx *ctx = (ConfigureBuildCtx *)user_data;
    if (!ctx) {
        return;
    }

    if (ctx->out_accepted) {
        *ctx->out_accepted = FALSE;
    }

    if (ctx->win) {
        gtk_window_destroy(ctx->win);
        ctx->win = NULL;
    }

    close_loop(ctx);
}

static gboolean on_window_close_request(GtkWindow *window, gpointer user_data) {
    (void)window;
    ConfigureBuildCtx *ctx = (ConfigureBuildCtx *)user_data;
    if (ctx) {
        if (ctx->out_accepted) {
            *ctx->out_accepted = FALSE;
        }
        ctx->win = NULL;
        close_loop(ctx);
    }
    return FALSE;
}

gboolean ConfigureBuild(ProjectInfo *projInfo, GtkWindow *parent) {
    gboolean accepted = FALSE;
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);

    ConfigureBuildCtx ctx = {
        .win = GTK_WINDOW(gtk_window_new()),
        .proj_info = projInfo,
        .build_command_entry = NULL,
        .out_accepted = &accepted,
        .loop = loop
    };

    gtk_window_set_title(ctx.win, "Configure Build");
    gtk_window_set_modal(ctx.win, TRUE);
    gtk_window_set_default_size(ctx.win, 480, -1);

    if (parent) {
        gtk_window_set_transient_for(ctx.win, parent);
    }

    /* Root box */
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_margin_start(root, 40);
    gtk_widget_set_margin_end(root, 40);
    gtk_widget_set_margin_top(root, 40);
    gtk_widget_set_margin_bottom(root, 40);
    gtk_window_set_child(ctx.win, root);

    /* Title */
    GtkWidget *title = gtk_label_new("Build");
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    gtk_widget_set_margin_bottom(title, 24);

    GtkCssProvider *title_css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(
        title_css,
        "label.build-dialog-title { color: #e0e0e0; font-size: 16px; font-weight: bold; }"
    );
    gtk_widget_add_css_class(title, "build-dialog-title");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(title_css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );
    g_object_unref(title_css);

    gtk_box_append(GTK_BOX(root), title);

    /* Grid */
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    gtk_widget_set_margin_bottom(grid, 16);

    GtkWidget *build_command_label = gtk_label_new("Build Command");
    gtk_widget_set_halign(build_command_label, GTK_ALIGN_START);
    gtk_widget_set_valign(build_command_label, GTK_ALIGN_CENTER);

    GtkWidget *entry = gtk_entry_new();
    ctx.build_command_entry = GTK_ENTRY(entry);
    gtk_widget_set_hexpand(entry, TRUE);

    if (!projInfo || projInfo->buildCommand[0] == '\0') {
        gtk_entry_set_placeholder_text(
            GTK_ENTRY(entry),
            "e.g. cmake --build . (executed in the project root directory)"
        );
    } else {
        gtk_editable_set_text(GTK_EDITABLE(entry), projInfo->buildCommand);
    }

    gtk_grid_attach(GTK_GRID(grid), build_command_label, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), entry, 1, 0, 1, 1);

    gtk_box_append(GTK_BOX(root), grid);

    /* Spacer expanding vertically */
    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(root), spacer);

    /* Buttons */
    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_END);

    GtkWidget *cancel_btn = gtk_button_new_with_label("Cancel");
    GtkWidget *apply_btn = gtk_button_new_with_label("Apply");

    gtk_box_append(GTK_BOX(btn_box), cancel_btn);
    gtk_box_append(GTK_BOX(btn_box), apply_btn);
    gtk_box_append(GTK_BOX(root), btn_box);

    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(cancelClicked), &ctx);
    g_signal_connect(apply_btn, "clicked", G_CALLBACK(saveConfigureClicked), &ctx);
    g_signal_connect(ctx.win, "close-request", G_CALLBACK(on_window_close_request), &ctx);

    gtk_window_present(ctx.win);
    g_main_loop_run(loop);
    g_main_loop_unref(loop);

    return accepted;
}
