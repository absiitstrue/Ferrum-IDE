/*
 * This file is part of the Cremniy IDE source code.
 *
 * Copyright (c) 2026 Cremniy IDE
 * SPDX-License-Identifier: GPL-3.0 license
 *
 * Repository:
 * https://github.com/munirov/cremniy
 *
 * Modified by Ilya (https://github.com/kykyrudza) on 2026-05-12
 */

#ifndef CREMNIY_CREATE_PROJECT_PAGE_H
#define CREMNIY_CREATE_PROJECT_PAGE_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define CREM_TYPE_CREATE_PROJECT_PAGE (crem_create_project_page_get_type())
G_DECLARE_FINAL_TYPE(CremCreateProjectPage, crem_create_project_page, CREM, CREATE_PROJECT_PAGE, GtkBox)

GtkWidget *crem_create_project_page_new(void);

G_END_DECLS

#endif /* CREMNIY_CREATE_PROJECT_PAGE_H */
