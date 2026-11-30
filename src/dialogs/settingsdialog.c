#include "settingsdialog.h"

#include <gio/gio.h>
#include <string.h>

typedef struct {
    GtkWindow *win;
    GtkListBox *nav_list;
    GtkStack *pages_stack;
    GtkLabel *page_title_label;
    GtkWidget **pages;
    size_t page_count;
    size_t page_cap;
    gboolean *out_accepted;
    GMainLoop *loop;
} SettingsDialogCtx;

typedef struct {
    SettingsDialogCtx *dlg_ctx;
    const char *stack_name;
    const char *title;
} NavRowData;

typedef struct {
    SettingsDialogCtx *dlg_ctx;
    GtkFileDialog *file_dialog;
    gboolean is_export;
} FilePickData;

static void show_info_dialog(GtkWindow *parent, const char *title, const char *message) {
    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), title ? title : "Info");
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 360, -1);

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

static void close_settings_loop(SettingsDialogCtx *ctx, gboolean accepted) {
    if (!ctx) {
        return;
    }
    if (ctx->out_accepted) {
        *ctx->out_accepted = accepted;
    }
    if (ctx->win) {
        gtk_window_destroy(ctx->win);
        ctx->win = NULL;
    }
    if (ctx->loop && g_main_loop_is_running(ctx->loop)) {
        g_main_loop_quit(ctx->loop);
    }
}

static gboolean append_page_ptr(SettingsDialogCtx *ctx, GtkWidget *page) {
    if (!ctx || !page) {
        return FALSE;
    }
    if (ctx->page_count == ctx->page_cap) {
        size_t next_cap = ctx->page_cap ? ctx->page_cap * 2 : 8;
        GtkWidget **grown = g_realloc(ctx->pages, next_cap * sizeof(GtkWidget *));
        if (!grown) {
            return FALSE;
        }
        ctx->pages = grown;
        ctx->page_cap = next_cap;
    }
    ctx->pages[ctx->page_count++] = page;
    return TRUE;
}

void showSelectedPage(GtkListBox *box, GtkListBoxRow *row, gpointer user_data) {
    (void)box;
    SettingsDialogCtx *ctx = (SettingsDialogCtx *)user_data;
    if (!ctx || !row) {
        return;
    }

    NavRowData *nav = g_object_get_data(G_OBJECT(row), "nav-row-data");
    if (!nav || !nav->stack_name) {
        return;
    }

    if (ctx->pages_stack) {
        gtk_stack_set_visible_child_name(GTK_STACK(ctx->pages_stack), nav->stack_name);
    }
    if (ctx->page_title_label) {
        gtk_label_set_text(ctx->page_title_label, nav->title ? nav->title : "");
    }
}

static void on_file_picked(GObject *source, GAsyncResult *res, gpointer user_data) {
    (void)source;
    FilePickData *pick = (FilePickData *)user_data;
    if (!pick) {
        return;
    }

    SettingsDialogCtx *ctx = pick->dlg_ctx;
    GError *err = NULL;
    GFile *file = NULL;

    if (pick->is_export) {
        file = gtk_file_dialog_save_finish(pick->file_dialog, res, &err);
    } else {
        file = gtk_file_dialog_open_finish(pick->file_dialog, res, &err);
    }

    g_object_unref(pick->file_dialog);

    if (err) {
        g_error_free(err);
        g_free(pick);
        return;
    }

    if (!file) {
        g_free(pick);
        return;
    }

    char *path = g_file_get_path(file);
    g_object_unref(file);

    if (!path || path[0] == '\0') {
        g_free(path);
        g_free(pick);
        return;
    }

    char *error_msg = NULL;
    if (pick->is_export) {
        if (!AppSettings_exportToIni(path, &error_msg)) {
            show_info_dialog(ctx ? ctx->win : NULL, "Export failed",
                             error_msg ? error_msg : "Failed to export settings.");
            g_free(error_msg);
            g_free(path);
            g_free(pick);
            return;
        }
        char buf[1024];
        snprintf(buf, sizeof(buf), "Settings exported to:\n%s", path);
        show_info_dialog(ctx ? ctx->win : NULL, "Export", buf);
    } else {
        if (!AppSettings_importFromIni(path, &error_msg)) {
            show_info_dialog(ctx ? ctx->win : NULL, "Import failed",
                             error_msg ? error_msg : "Failed to import settings.");
            g_free(error_msg);
            g_free(path);
            g_free(pick);
            return;
        }
        if (ctx) {
            for (size_t i = 0; i < ctx->page_count; i++) {
                SettingsPage_load(ctx->pages[i]);
            }
        }
        char buf[1024];
        snprintf(buf, sizeof(buf), "Settings imported from:\n%s", path);
        show_info_dialog(ctx ? ctx->win : NULL, "Import", buf);
    }

    g_free(path);
    g_free(pick);
}

static void start_ini_file_dialog(SettingsDialogCtx *ctx, gboolean is_export) {
    if (!ctx || !ctx->win) {
        return;
    }

    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, is_export ? "Export settings" : "Import settings");

    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "INI files (*.ini)");
    gtk_file_filter_add_pattern(filter, "*.ini");

    GListStore *filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(filters, filter);
    gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
    g_object_unref(filter);
    g_object_unref(filters);

    FilePickData *pick = g_new0(FilePickData, 1);
    if (!pick) {
        g_object_unref(dialog);
        return;
    }
    pick->dlg_ctx = ctx;
    pick->file_dialog = dialog;
    pick->is_export = is_export;

    if (is_export) {
        gtk_file_dialog_save(dialog, ctx->win, NULL, on_file_picked, pick);
    } else {
        gtk_file_dialog_open(dialog, ctx->win, NULL, on_file_picked, pick);
    }
}

void onExportIni(GtkButton *button, gpointer user_data) {
    (void)button;
    start_ini_file_dialog((SettingsDialogCtx *)user_data, TRUE);
}

void onImportIni(GtkButton *button, gpointer user_data) {
    (void)button;
    start_ini_file_dialog((SettingsDialogCtx *)user_data, FALSE);
}

void onAccept(GtkButton *button, gpointer user_data) {
    (void)button;
    SettingsDialogCtx *ctx = (SettingsDialogCtx *)user_data;
    if (!ctx) {
        return;
    }

    for (size_t i = 0; i < ctx->page_count; i++) {
        char *error_msg = NULL;
        if (!SettingsPage_validate(ctx->pages[i], &error_msg)) {
            show_info_dialog(ctx->win, "Invalid settings",
                             error_msg ? error_msg : "One or more settings are invalid.");
            g_free(error_msg);
            return;
        }
    }

    for (size_t i = 0; i < ctx->page_count; i++) {
        SettingsPage_apply(ctx->pages[i]);
    }

    close_settings_loop(ctx, TRUE);
}

static void on_cancel_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    close_settings_loop((SettingsDialogCtx *)user_data, FALSE);
}

static gboolean on_settings_close_request(GtkWindow *window, gpointer user_data) {
    (void)window;
    SettingsDialogCtx *ctx = (SettingsDialogCtx *)user_data;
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

void loadPages(SettingsDialogCtx *ctx) {
    if (!ctx || !ctx->nav_list || !ctx->pages_stack) {
        return;
    }

    GHashTable *categories = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    const SettingsPageDescriptor *descriptors = NULL;
    size_t desc_count = SettingsRegistry_pages(&descriptors);

    GtkListBoxRow *first_selectable_row = NULL;
    guint page_seq = 0;

    for (size_t i = 0; i < desc_count; i++) {
        const SettingsPageDescriptor *desc = &descriptors[i];
        const char *cat_id = desc->category_id ? desc->category_id : "general";
        const char *cat_title = desc->category_title ? desc->category_title : "General";
        const char *page_title = desc->page_title ? desc->page_title : "Page";

        GtkWidget *cat_box = g_hash_table_lookup(categories, cat_id);
        if (!cat_box) {
            GtkWidget *header_row = gtk_list_box_row_new();
            gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(header_row), FALSE);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(header_row), FALSE);

            GtkWidget *cat_label = gtk_label_new(cat_title);
            gtk_widget_set_halign(cat_label, GTK_ALIGN_START);
            gtk_widget_set_margin_top(cat_label, 8);
            gtk_widget_set_margin_bottom(cat_label, 4);
            gtk_widget_set_margin_start(cat_label, 6);
            gtk_widget_add_css_class(cat_label, "settings-category-header");
            gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(header_row), cat_label);

            gtk_list_box_append(ctx->nav_list, header_row);

            cat_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
            gtk_widget_set_margin_start(cat_box, 12);
            GtkWidget *items_row = gtk_list_box_row_new();
            gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(items_row), FALSE);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(items_row), FALSE);
            gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(items_row), cat_box);
            gtk_list_box_append(ctx->nav_list, items_row);

            g_hash_table_insert(categories, g_strdup(cat_id), cat_box);
        }

        GtkWidget *page = desc->create_page(ctx->pages_stack);
        if (!page) {
            continue;
        }

        SettingsPage_load(page);
        if (!append_page_ptr(ctx, page)) {
            continue;
        }

        GtkWidget *scroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(
            GTK_SCROLLED_WINDOW(scroll),
            GTK_POLICY_AUTOMATIC,
            GTK_POLICY_AUTOMATIC
        );
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), page);

        char stack_name[64];
        snprintf(stack_name, sizeof(stack_name), "page_%u", page_seq++);
        gtk_stack_add_named(GTK_STACK(ctx->pages_stack), scroll, stack_name);

        GtkWidget *item_btn = gtk_button_new_with_label(page_title);
        gtk_button_set_has_frame(GTK_BUTTON(item_btn), FALSE);
        GtkWidget *btn_label = gtk_button_get_child(GTK_BUTTON(item_btn));
        if (GTK_IS_LABEL(btn_label)) {
            gtk_widget_set_halign(btn_label, GTK_ALIGN_START);
        }

        GtkWidget *item_row = gtk_list_box_row_new();
        gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(item_row), TRUE);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(item_row), TRUE);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(item_row), item_btn);

        NavRowData *nav = g_new0(NavRowData, 1);
        if (nav) {
            nav->dlg_ctx = ctx;
            nav->stack_name = g_strdup(stack_name);
            nav->title = g_strdup(page_title);
            g_object_set_data_full(
                G_OBJECT(item_row),
                "nav-row-data",
                nav,
                g_free
            );
        }

        g_signal_connect_swapped(item_btn, "clicked", G_CALLBACK(gtk_list_box_select_row), ctx->nav_list);
        gtk_box_append(GTK_BOX(cat_box), item_btn);
        (void)item_row;

        if (!first_selectable_row) {
            first_selectable_row = GTK_LIST_BOX_ROW(item_row);
        }
    }

    g_hash_table_destroy(categories);

    if (desc_count > 0 && ctx->page_count > 0) {
        const SettingsPageDescriptor *first_desc = &descriptors[0];
        gtk_stack_set_visible_child_name(GTK_STACK(ctx->pages_stack), "page_0");
        if (ctx->page_title_label) {
            gtk_label_set_text(
                ctx->page_title_label,
                first_desc->page_title ? first_desc->page_title : ""
            );
        }
    }
}

gboolean SettingsDialog(GtkWindow *parent) {
    gboolean accepted = FALSE;
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);

    SettingsDialogCtx ctx = {
        .win = GTK_WINDOW(gtk_window_new()),
        .nav_list = NULL,
        .pages_stack = NULL,
        .page_title_label = NULL,
        .pages = NULL,
        .page_count = 0,
        .page_cap = 0,
        .out_accepted = &accepted,
        .loop = loop
    };

    gtk_widget_add_css_class(GTK_WIDGET(ctx.win), "settings-dialog");
    gtk_window_set_title(ctx.win, "Settings");
    gtk_window_set_modal(ctx.win, TRUE);
    gtk_window_set_default_size(ctx.win, 780, 560);
    gtk_window_set_resizable(ctx.win, TRUE);

    if (parent) {
        gtk_window_set_transient_for(ctx.win, parent);
    }

    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(
        css,
        "label.settings-category-header { color: #9d9d9d; font-weight: bold; font-size: 0.92em; }"
    );
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );
    g_object_unref(css);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_window_set_child(ctx.win, root);

    /* Header */
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(header, "settings-header");
    gtk_widget_set_margin_start(header, 20);
    gtk_widget_set_margin_end(header, 20);
    gtk_widget_set_margin_top(header, 18);
    gtk_widget_set_margin_bottom(header, 14);

    GtkWidget *title = gtk_label_new("Settings");
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    gtk_widget_add_css_class(title, "settings-dialog-title");
    gtk_box_append(GTK_BOX(header), title);
    gtk_box_append(GTK_BOX(root), header);

    /* Content */
    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    gtk_widget_set_margin_start(content, 20);
    gtk_widget_set_margin_end(content, 20);
    gtk_widget_set_vexpand(content, TRUE);

    GtkWidget *navigation = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(navigation, "settings-navigation");
    gtk_widget_set_size_request(navigation, 205, -1);
    gtk_widget_set_margin_top(navigation, 12);
    gtk_widget_set_margin_bottom(navigation, 12);
    gtk_widget_set_margin_end(navigation, 12);

    GtkWidget *nav_title = gtk_label_new("Categories");
    gtk_widget_set_halign(nav_title, GTK_ALIGN_START);
    gtk_widget_add_css_class(nav_title, "settings-navigation-title");

    ctx.nav_list = GTK_LIST_BOX(gtk_list_box_new());
    gtk_widget_add_css_class(GTK_WIDGET(ctx.nav_list), "settings-categories");
    gtk_widget_set_vexpand(GTK_WIDGET(ctx.nav_list), TRUE);

    gtk_box_append(GTK_BOX(navigation), nav_title);
    gtk_box_append(GTK_BOX(navigation), GTK_WIDGET(ctx.nav_list));

    GtkWidget *page_area = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(page_area, "settings-page-area");
    gtk_widget_set_hexpand(page_area, TRUE);
    gtk_widget_set_margin_start(page_area, 4);
    gtk_widget_set_margin_top(page_area, 14);
    gtk_widget_set_margin_bottom(page_area, 12);

    ctx.page_title_label = GTK_LABEL(gtk_label_new(""));
    gtk_widget_set_halign(GTK_WIDGET(ctx.page_title_label), GTK_ALIGN_START);
    gtk_widget_add_css_class(GTK_WIDGET(ctx.page_title_label), "settings-page-title");

    GtkWidget *separator = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_add_css_class(separator, "settings-page-separator");

    ctx.pages_stack = GTK_STACK(gtk_stack_new());
    gtk_widget_set_vexpand(GTK_WIDGET(ctx.pages_stack), TRUE);

    gtk_box_append(GTK_BOX(page_area), GTK_WIDGET(ctx.page_title_label));
    gtk_box_append(GTK_BOX(page_area), separator);
    gtk_box_append(GTK_BOX(page_area), GTK_WIDGET(ctx.pages_stack));

    gtk_box_append(GTK_BOX(content), navigation);
    gtk_box_append(GTK_BOX(content), page_area);
    gtk_box_append(GTK_BOX(root), content);

    /* Footer */
    GtkWidget *footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(footer, "settings-footer");
    gtk_widget_set_margin_start(footer, 20);
    gtk_widget_set_margin_end(footer, 20);
    gtk_widget_set_margin_top(footer, 12);
    gtk_widget_set_margin_bottom(footer, 14);

    GtkWidget *import_btn = gtk_button_new_with_label("Import…");
    GtkWidget *export_btn = gtk_button_new_with_label("Export…");
    gtk_widget_add_css_class(import_btn, "settings-secondary-button");
    gtk_widget_add_css_class(export_btn, "settings-secondary-button");

    GtkWidget *footer_spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(footer_spacer, TRUE);

    GtkWidget *cancel_btn = gtk_button_new_with_label("Cancel");
    GtkWidget *ok_btn = gtk_button_new_with_label("OK");
    gtk_widget_add_css_class(ok_btn, "settings-accept-button");
    gtk_window_set_default_widget(ctx.win, ok_btn);

    gtk_box_append(GTK_BOX(footer), import_btn);
    gtk_box_append(GTK_BOX(footer), export_btn);
    gtk_box_append(GTK_BOX(footer), footer_spacer);
    gtk_box_append(GTK_BOX(footer), cancel_btn);
    gtk_box_append(GTK_BOX(footer), ok_btn);
    gtk_box_append(GTK_BOX(root), footer);

    g_signal_connect(ctx.nav_list, "row-selected", G_CALLBACK(showSelectedPage), &ctx);
    g_signal_connect(import_btn, "clicked", G_CALLBACK(onImportIni), &ctx);
    g_signal_connect(export_btn, "clicked", G_CALLBACK(onExportIni), &ctx);
    g_signal_connect(ok_btn, "clicked", G_CALLBACK(onAccept), &ctx);
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_cancel_clicked), &ctx);
    g_signal_connect(ctx.win, "close-request", G_CALLBACK(on_settings_close_request), &ctx);

    loadPages(&ctx);

    gtk_window_present(ctx.win);
    g_main_loop_run(loop);

    g_free(ctx.pages);
    g_main_loop_unref(loop);

    return accepted;
}
