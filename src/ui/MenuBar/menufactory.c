#include "menufactory.h"

#include <glib.h>
#include <string.h>

#include "basemenu.h"

typedef struct {
    char *id;
    MenuFactoryCreator creator;
    void *user_data;
} MenuFactoryEntry;

typedef struct {
    GPtrArray *entries;
} MenuFactoryState;

static MenuFactoryState *g_menu_factory_state = NULL;

static void free_factory_entry(gpointer ptr) {
    MenuFactoryEntry *entry = (MenuFactoryEntry *)ptr;
    if (!entry) {
        return;
    }
    g_free(entry->id);
    g_free(entry);
}

static MenuFactoryState *get_factory_state(void) {
    if (!g_menu_factory_state) {
        MenuFactoryState *state = g_new0(MenuFactoryState, 1);
        if (!state) {
            return NULL;
        }
        state->entries = g_ptr_array_new_with_free_func(free_factory_entry);
        g_menu_factory_state = state;
    }
    return g_menu_factory_state;
}

static int find_entry_index(const GPtrArray *entries, const char *id) {
    if (!entries || !id) {
        return -1;
    }
    for (guint i = 0; i < entries->len; i++) {
        const MenuFactoryEntry *entry = g_ptr_array_index(entries, i);
        if (entry && entry->id && strcmp(entry->id, id) == 0) {
            return (int)i;
        }
    }
    return -1;
}

void *MenuFactory_instance(void) {
    return get_factory_state();
}

void MenuFactory_registerMenu(const char *id, MenuFactoryCreator creator, void *user_data) {
    if (!id || id[0] == '\0' || !creator) {
        return;
    }
    MenuFactoryState *state = get_factory_state();
    if (!state || !state->entries) {
        return;
    }

    int existing_idx = find_entry_index(state->entries, id);
    if (existing_idx >= 0) {
        MenuFactoryEntry *existing = g_ptr_array_index(state->entries, (guint)existing_idx);
        existing->creator = creator;
        existing->user_data = user_data;
        return;
    }

    MenuFactoryEntry *entry = g_new0(MenuFactoryEntry, 1);
    if (!entry) {
        return;
    }
    entry->id = g_strdup(id);
    entry->creator = creator;
    entry->user_data = user_data;
    g_ptr_array_add(state->entries, entry);
}

BaseMenu *MenuFactory_create(const char *id) {
    if (!id || id[0] == '\0') {
        return NULL;
    }
    MenuFactoryState *state = get_factory_state();
    if (!state || !state->entries) {
        return NULL;
    }

    int idx = find_entry_index(state->entries, id);
    if (idx < 0) {
        return NULL;
    }

    const MenuFactoryEntry *entry = g_ptr_array_index(state->entries, (guint)idx);
    if (!entry || !entry->creator) {
        return NULL;
    }
    return entry->creator(entry->user_data);
}

const char *const *MenuFactory_availableMenus(size_t *out_count) {
    static char **cached_keys = NULL;
    static size_t cached_count = 0;

    if (out_count) {
        *out_count = 0;
    }

    if (cached_keys) {
        g_strfreev(cached_keys);
        cached_keys = NULL;
        cached_count = 0;
    }

    MenuFactoryState *state = get_factory_state();
    if (!state || !state->entries || state->entries->len == 0) {
        return NULL;
    }

    size_t n = state->entries->len;
    char **keys = g_new0(char *, n + 1);
    if (!keys) {
        return NULL;
    }

    size_t actual = 0;
    for (size_t i = 0; i < n; i++) {
        const MenuFactoryEntry *entry = g_ptr_array_index(state->entries, (guint)i);
        if (entry && entry->id) {
            keys[actual++] = g_strdup(entry->id);
        }
    }
    keys[actual] = NULL;

    cached_keys = keys;
    cached_count = actual;
    if (out_count) {
        *out_count = actual;
    }
    return (const char *const *)cached_keys;
}
