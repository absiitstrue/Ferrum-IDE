#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "app/WelcomeWindow/WelcomeForm/welcome_form.h"
#include "core/locale/LanguageManager.h"
#include "core/update/updatechecker.h"
#include "libs/CodeEditor/include/languages/LanguageRegistration.h"

typedef struct {
    const char *org_name;
    const char *app_name;
    const char *window_icon;
    const char *font_family;
    const char *style_name;
    const char *theme_name;
    char *stylesheet;
    WelcomeForm wf;
    UpdateChecker *update_checker;
} CremniyApp;

static char *read_file_all(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }

    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }

    long sz = ftell(f);
    if (sz < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);

    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }

    size_t n = fread(buf, 1, (size_t)sz, f);
    buf[n] = '\0';
    fclose(f);

    if (out_len) {
        *out_len = n;
    }
    return buf;
}

static int dir_exists(const char *path) {
    struct stat st;
    if (!path || !*path) {
        return 0;
    }
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int file_exists(const char *path) {
    struct stat st;
    if (!path || !*path) {
        return 0;
    }
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static void open_url_external(const char *url) {
    if (!url || !*url) {
        return;
    }
    char cmd[1024];
    snprintf(cmd, sizeof(cmd), "xdg-open '%s' >/dev/null 2>&1 &", url);
    (void)system(cmd);
}

static void on_update_available(const char *latest_version, void *user_data) {
    CremniyApp *app = (CremniyApp *)user_data;
    (void)app;

    /* Update available: A new version of Cremniy is available: %s */
    printf("Update available: A new version of Cremniy is available: %s.\n",
           latest_version ? latest_version : "");
    printf("Open release page [1] / Later [2]: ");
    fflush(stdout);

    int choice = 2;
    if (scanf("%d", &choice) == 1 && choice == 1) {
        open_url_external("https://github.com/munirov/cremniy/releases/latest");
    }
}

static void on_check_failed(const char *reason, void *user_data) {
    (void)user_data;
    fprintf(stderr, "Update check failed: %s\n", reason ? reason : "");
}

int main(int argc, char *argv[])
{
    CremniyApp app;
    memset(&app, 0, sizeof(app));

    // Force-links and registers every supported syntax-highlighting
    // language. Must run before any CustomCodeEditor is constructed. See
    // LanguageRegistration.h for why this explicit call is necessary.
    registerAllLanguages();

    app.org_name = "Munirov";
    app.app_name = "Cremniy";

#if !defined(__APPLE__)
    app.window_icon = ":/icons/icon.svg";
#endif

    // - - Fonts - -
    lang_manager_load_user_default_locale();

    int jbFontRegId = font_db_add_application_font(":/fonts/JetBrainsMono-Regular.ttf");
    int jbFontBoldId = font_db_add_application_font(":/fonts/JetBrainsMono-Bold.ttf");
    int jbFontItalId = font_db_add_application_font(":/fonts/JetBrainsMono-Italic.ttf");
    (void)jbFontBoldId;
    (void)jbFontItalId;

    const char *fontFamily = font_db_application_font_family(jbFontRegId, 0);
    const char *jbFontFamily = (fontFamily && fontFamily[0] != '\0') ? fontFamily : "Sans Serif";
    app.font_family = jbFontFamily;

    printf("%s\n", jbFontFamily);

    // - - Themes - -

    // Icons
    init_resource_phoicons();
    icon_set_theme_search_paths(":/icons");
    icon_set_theme_name("phoicons");         // маленькими буквами!

    printf("=== SYSTEM DEBUG ===\n");
    printf("Supported formats: png jpg jpeg bmp gif svg\n");
    printf("=== THEME DEBUG ===\n");
    printf("Theme Search Paths: [\":/icons\"]\n");
    printf("Current Theme Name: \"%s\"\n", icon_theme_name());

    // Переименовал в checkTheme, чтобы не было конфликта
    int checkTheme = file_exists(":/icons/phoicons/index.theme");
    printf("index.theme exists in resources: %s\n", checkTheme ? "true" : "false");

    printf("=== RESOURCE TREE ===\n");
    resource_iter_icons(":/icons");
    printf("====================\n");

    // Style
    app.style_name = "Fusion";
    app.theme_name = "dark.qss";

    size_t base_len = 0;
    char *baseStyle = read_file_all(":/styles/base.qss", &base_len);
    if (!baseStyle) {
        fprintf(stderr, "Failed to open the baseStyle file: :/styles/base.qss\n");
        return 1;
    }

    // Переименовал в qssThemeFile
    size_t theme_len = 0;
    char *themeData = read_file_all(":/styles/dark.qss", &theme_len);
    if (!themeData) {
        fprintf(stderr, "Failed to open the theme file: :/styles/dark.qss\n");
        free(baseStyle);
        return 1;
    }

    app.stylesheet = (char *)malloc(base_len + 1 + theme_len + 1);
    if (!app.stylesheet) {
        free(baseStyle);
        free(themeData);
        return 1;
    }
    memcpy(app.stylesheet, baseStyle, base_len);
    app.stylesheet[base_len] = '\n';
    memcpy(app.stylesheet + base_len + 1, themeData, theme_len);
    app.stylesheet[base_len + 1 + theme_len] = '\0';

    free(baseStyle);
    free(themeData);

    welcome_form_init(&app.wf);

    //cli path selector
    if (argc > 1) {
        const char *projectPath = argv[1];
        if (dir_exists(projectPath)) {
            welcome_form_open_project(&app.wf, projectPath);
        } else {
            fprintf(stderr, "Project path does not exist: %s\n", projectPath);
            welcome_form_show(&app.wf);
        }
    } else {
        welcome_form_show(&app.wf);
    }

    /* Update check */
    app.update_checker = update_checker_create(&app.wf);
    update_checker_set_callbacks(
        app.update_checker,
        on_update_available,
        on_check_failed,
        &app
    );

    update_checker_check_for_update(app.update_checker);

    int rc = app_exec_loop(&app);

    free(app.stylesheet);
    update_checker_destroy(app.update_checker);
    welcome_form_destroy(&app.wf);

    return rc;
}
