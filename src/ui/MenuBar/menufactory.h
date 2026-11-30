#ifndef MENUFACTORY_H
#define MENUFACTORY_H

#include <glib.h>
#include <stddef.h>

#include "ui/MenuBar/basemenu.h"

typedef BaseMenu *(*MenuFactoryCreator)(void *user_data);

void *MenuFactory_instance(void);
void MenuFactory_registerMenu(const char *id, MenuFactoryCreator creator, void *user_data);
BaseMenu *MenuFactory_create(const char *id);
const char *const *MenuFactory_availableMenus(size_t *out_count);

#endif /* MENUFACTORY_H */
