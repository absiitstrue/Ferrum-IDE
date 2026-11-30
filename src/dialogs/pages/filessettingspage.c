#include "filessettingspage.h"

#include <glib.h>
#include <string.h>

#include "core/settings/appsettings.h"
#include "core/settings/settingsregistry.h"

typedef struct {
    GtkWidget *root;
    GtkTextView *excluded_view;
    GtkTextBuffer *excluded_buffer;
} FilesSettingsPageData;

static const char *categoryTitle(void) {
    return "Workspace";
}

static const char *pageTitle(void) {
    return "Files";
}

static void trim_ascii_whitespace(char *str) {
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

static char *get_buffer_all_text(GtkTextBuffer *buffer) {
    if (!buffer) {
        return g_strdup("");
    }
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    char *text = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    return text ? text : g_strdup("");
}

static void free_page_data(gpointer data) {
    FilesSettingsPageData *page_data = (FilesSettingsPageData *)data;
    if (!page_data) {
        return;
    }
    g_free(page_data);
}

static FilesSettingsPageData *get_page_data(GtkWidget *page) {
    if (!page) {
        return NULL;
    }
    return (FilesSettingsPageData *)g_object_get_data(G_OBJECT(page), "files-settings-page-data");
}

void load(GtkWidget *page) {
    FilesSettingsPageData *data = get_page_data(page);
    if (!data || !data->excluded_buffer) {
        return;
    }

    size_t count = 0;
    const char *const *patterns = AppSettings_excludedPatterns(&count);
    if (!patterns || count == 0) {
        gtk_text_buffer_set_text(data->excluded_buffer, "", -1);
        return;
    }

    GString *joined = g_string_new("");
    for (size_t i = 0; i < count; i++) {
        if (!patterns[i]) {
            continue;
        }
        if (joined->len > 0) {
            g_string_append_c(joined, '\n');
        }
        g_string_append(joined, patterns[i]);
    }

    gtk_text_buffer_set_text(data->excluded_buffer, joined->str, -1);
    g_string_free(joined, TRUE);
}

gboolean validate(GtkWidget *page, char **errorMessage) {
    FilesSettingsPageData *data = get_page_data(page);
    if (!data || !data->excluded_buffer) {
        return TRUE;
    }

    char *raw = get_buffer_all_text(data->excluded_buffer);
    char **lines = g_strsplit(raw, "\n", -1);
    g_free(raw);

    if (!lines) {
        return TRUE;
    }

    GHashTable *seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    gboolean valid = TRUE;

    for (size_t i = 0; lines[i] != NULL; i++) {
        trim_ascii_whitespace(lines[i]);
        if (lines[i][0] == '\0') {
            continue;
        }
        if (g_hash_table_contains(seen, lines[i])) {
            if (errorMessage) {
                *errorMessage = g_strdup("Excluded patterns must not be repeated.");
            }
            valid = FALSE;
            break;
        }
        g_hash_table_insert(seen, g_strdup(lines[i]), GINT_TO_POINTER(1));
    }

    g_hash_table_destroy(seen);
    g_strfreev(lines);
    return valid;
}

void apply(GtkWidget *page) {
    FilesSettingsPageData *data = get_page_data(page);
    if (!data || !data->excluded_buffer) {
        return;
    }

    char *raw = get_buffer_all_text(data->excluded_buffer);
    char **lines = g_strsplit(raw, "\n", -1);
    g_free(raw);

    if (!lines) {
        AppSettings_setExcludedPatterns(NULL, 0);
        return;
    }

    size_t cap = 8;
    size_t count = 0;
    char **normalized = g_new0(char *, cap);

    for (size_t i = 0; lines[i] != NULL; i++) {
        trim_ascii_whitespace(lines[i]);
        if (lines[i][0] == '\0') {
            continue;
        }
        if (count == cap) {
            cap *= 2;
            normalized = g_realloc(normalized, cap * sizeof(char *));
        }
        normalized[count++] = g_strdup(lines[i]);
    }

    AppSettings_setExcludedPatterns((const char *const *)normalized, count);

    for (size_t i = 0; i < count; i++) {
        g_free(normalized[i]);
    }
    g_free(normalized);
    g_strfreev(lines);
}

static GtkWidget *create_files_settings_page_cb(GtkWidget *parent) {
    (void)parent;
    return FilesSettingsPage(parent);
}

static void register_files_settings_page(void) {
    SettingsPageDescriptor desc = {
        .id = "workspace.files",
        .category_id = "workspace",
        .category_title = &categoryTitle,
        .category_order = 200,
        .page_title = &pageTitle,
        .page_order = 100,
        .scope = "application",
        .create_page = &create_files_settings_page_cb
    };
    SettingsRegistry_registerPage(&desc);
}

GtkWidget *FilesSettingsPage(GtkWidget *parent) {
    (void)parent;

    FilesSettingsPageData *data = g_new0(FilesSettingsPageData, 1);
    if (!data) {
        return NULL;
    }

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    data->root = root;

    GtkWidget *hint = gtk_label_new(
        "One pattern per line. Examples: node_modules, .git, *.log, dist/"
    );
    gtk_widget_set_halign(hint, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
    gtk_widget_add_css_class(hint, "settings-hint-label");
    gtk_box_append(GTK_BOX(root), hint);

    GtkWidget *scroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(scroller),
        GTK_POLICY_AUTOMATIC,
        GTK_POLICY_AUTOMATIC
    );
    gtk_widget_set_vexpand(scroller, TRUE);
    gtk_widget_set_hexpand(scroller, TRUE);

    GtkWidget *view = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view), GTK_WRAP_WORD_CHAR);
    data->excluded_view = GTK_TEXT_VIEW(view);
    data->excluded_buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), view);
    gtk_box_append(GTK_BOX(root), scroller);

    g_object_set_data_full(G_OBJECT(root), "files-settings-page-data", data, free_page_data);

    return root;
}

static void init_files_settings_page_module(void) {
    register_files_settings_page();
}
