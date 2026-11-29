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

#ifndef CREMNIY_RECENT_PROJECTS_PAGE_H
#define CREMNIY_RECENT_PROJECTS_PAGE_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define CREM_TYPE_RECENT_PROJECTS_PAGE (crem_recent_projects_page_get_type())
G_DECLARE_FINAL_TYPE(CremRecentProjectsPage, crem_recent_projects_page, CREM, RECENT_PROJECTS_PAGE, GtkBox)

GtkWidget *crem_recent_projects_page_new(void);

void crem_recent_projects_page_reload(CremRecentProjectsPage *self);

G_END_DECLS

#endif /* RECENT_PROJECTS_PAGE_H */
