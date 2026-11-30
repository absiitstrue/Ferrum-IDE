#include "generalsettingspage.h"

#include <gio/gio.h>
#include <glib.h>
#include <string.h>

#include "core/locale/LanguageManager.h"
#include "core/settings/appsettings.h"
#include "core/settings/settingsregistry.h"

typedef struct {
    GtkWidget *root;
    GtkDropDown *language_dropdown;
    GtkStringList *locales_store;
    gboolean has_languages;
} GeneralSettingsPageData;

static const char *categoryTitle(void) {
    return "Application";
}

static const char *pageTitle(void) {
    return "General";
}

static void show_info_popup(GtkWidget *anchor, const char *title, const char *message) {
    GtkRoot *root = anchor ? gtk_widget_get_root(anchor) : NULL;
    GtkWindow *parent = GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : NULL;

    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), title ? title : "Information");
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 340, -1);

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

static char *native_language_name_for_locale(const char *locale) {
    if (!locale || locale[0] == '\0') {
        return g_strdup("");
    }

    char *canonical = g_strdup(locale);
    for (char *p = canonical; *p != '\0'; p++) {
        if (*p == '-') {
            *p = '_';
        }
    }

    char *dot = strchr(canonical, '.');
    if (dot) {
        *dot = '\0';
    }

    char *lang_code = g_strdup(canonical);
    char *sep = strchr(lang_code, '_');
    if (sep) {
        *sep = '\0';
    }

    const char *label = canonical;
    if (g_ascii_strcasecmp(lang_code, "en") == 0) {
        label = "English";
    } else if (g_ascii_strcasecmp(lang_code, "ru") == 0) {
        label = "Русский";
    }

    char *result = g_strdup(label);
    g_free(lang_code);
    g_free(canonical);
    return result;
}

static GeneralSettingsPageData *get_general_page_data(GtkWidget *page) {
    if (!page) {
        return NULL;
    }
    return (GeneralSettingsPageData *)g_object_get_data(G_OBJECT(page), "general-settings-page-data");
}

void load(GtkWidget *page) {
    GeneralSettingsPageData *data = get_general_page_data(page);
    if (!data || !data->language_dropdown || !data->locales_store) {
        return;
    }

    const char *current_locale = AppSettings_language();
    guint n_items = g_list_model_get_n_items(G_LIST_MODEL(data->locales_store));
    guint matched_idx = 0;
    gboolean found = FALSE;

    if (current_locale && current_locale[0] != '\0') {
        for (guint i = 0; i < n_items; i++) {
            const char *item_locale = gtk_string_list_get_string(data->locales_store, i);
            if (item_locale && strcmp(item_locale, current_locale) == 0) {
                matched_idx = i;
                found = TRUE;
                break;
            }
        }
    }

    if (n_items > 0) {
        gtk_drop_down_set_selected(data->language_dropdown, found ? matched_idx : 0);
    }
}

gboolean validate(GtkWidget *page, char **errorMessage) {
    GeneralSettingsPageData *data = get_general_page_data(page);
    if (!data || !data->language_dropdown || !data->locales_store || !data->has_languages) {
        if (errorMessage) {
            *errorMessage = g_strdup("Choose an application language.");
        }
        return FALSE;
    }

    guint selected = gtk_drop_down_get_selected(data->language_dropdown);
    guint n_items = g_list_model_get_n_items(G_LIST_MODEL(data->locales_store));
    if (selected == GTK_INVALID_LIST_POSITION || selected >= n_items) {
        if (errorMessage) {
            *errorMessage = g_strdup("Choose an application language.");
        }
        return FALSE;
    }

    const char *locale = gtk_string_list_get_string(data->locales_store, selected);
    if (!locale || locale[0] == '\0') {
        if (errorMessage) {
            *errorMessage = g_strdup("Choose an application language.");
        }
        return FALSE;
    }

    return TRUE;
}

void apply(GtkWidget *page) {
    GeneralSettingsPageData *data = get_general_page_data(page);
    if (!data || !data->language_dropdown || !data->locales_store || !data->has_languages) {
        return;
    }

    guint selected = gtk_drop_down_get_selected(data->language_dropdown);
    guint n_items = g_list_model_get_n_items(G_LIST_MODEL(data->locales_store));
    if (selected == GTK_INVALID_LIST_POSITION || selected >= n_items) {
        return;
    }

    const char *locale = gtk_string_list_get_string(data->locales_store, selected);
    if (!locale || locale[0] == '\0') {
        return;
    }

    const char *existing = AppSettings_language();
    if (existing && strcmp(locale, existing) == 0) {
        return;
    }

    AppSettings_setLanguage(locale);
    show_info_popup(
        data->root,
        "Information",
        "Restart the IDE to apply the language everywhere."
    );
}

static GtkWidget *create_general_settings_page_cb(GtkWidget *parent) {
    return GeneralSettingsPage(parent);
}

static void register_general_settings_page(void) {
    SettingsPageDescriptor desc = {
        .id = "application.general",
        .category_id = "application",
        .category_title = &categoryTitle,
        .category_order = 100,
        .page_title = &pageTitle,
        .page_order = 100,
        .scope = "application",
        .create_page = &create_general_settings_page_cb
    };
    SettingsRegistry_registerPage(&desc);
}

GtkWidget *GeneralSettingsPage(GtkWidget *parent) {
    (void)parent;

    GeneralSettingsPageData *data = g_new0(GeneralSettingsPageData, 1);
    if (!data) {
        return NULL;
    }

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    data->root = root;

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);

    GtkWidget *lang_label = gtk_label_new("Language");
    gtk_widget_set_halign(lang_label, GTK_ALIGN_END);
    gtk_widget_set_valign(lang_label, GTK_ALIGN_CENTER);

    size_t lang_count = 0;
    const char *const *locales = LanguageManager_supportedLanguages(&lang_count);

    GtkStringList *display_names = gtk_string_list_new(NULL);
    data->locales_store = gtk_string_list_new(NULL);
    data->has_languages = FALSE;

    if (locales && lang_count > 0) {
        for (size_t i = 0; i < lang_count; i++) {
            if (!locales[i] || locales[i][0] == '\0') {
                continue;
            }
            char *native_name = native_language_name_for_locale(locales[i]);
            gtk_string_list_append(display_names, native_name && native_name[0] ? native_name : locales[i]);
            gtk_string_list_append(data->locales_store, locales[i]);
            g_free(native_name);
            data->has_languages = TRUE;
        }
    }

    data->language_dropdown = GTK_DROP_DOWN(gtk_drop_down_new(G_LIST_MODEL(display_names), NULL));
    g_object_unref(display_names);
    gtk_widget_set_hexpand(GTK_WIDGET(data->language_dropdown), TRUE);

    gtk_grid_attach(GTK_GRID(grid), lang_label, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(data->language_dropdown), 1, 0, 1, 1);
    gtk_box_append(GTK_BOX(root), grid);

    GtkWidget *hint = gtk_label_new("Restart the IDE after changing the language.");
    gtk_widget_set_halign(hint, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
    gtk_widget_add_css_class(hint, "settings-hint-label");
    gtk_box_append(GTK_BOX(root), hint);

    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(root), spacer);

    g_object_set_data_full(G_OBJECT(root), "general-settings-page-data", data, g_free);

    if (data->locales_store) {
        g_object_weak_ref(G_OBJECT(root), (GWeakNotify)g_object_unref, data->locales_store);
    }

    (void)register_general_settings_page;

    return root;
}
