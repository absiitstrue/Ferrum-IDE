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

#ifndef CREMNIY_PROJECT_CARD_H
#define CREMNIY_PROJECT_CARD_H

#include <gtk/gtk.h>

#include "projects_history_manager.h"

G_BEGIN_DECLS

#define CREM_TYPE_PROJECT_CARD (crem_project_card_get_type())
G_DECLARE_FINAL_TYPE(CremProjectCard, crem_project_card, CREM, PROJECT_CARD, GtkBox)

GtkWidget *crem_project_card_new(const CremRecentProject *project);

const char *crem_project_card_path(const CremProjectCard *self);

G_END_DECLS

#endif /* CREMNIY_PROJECT_CARD_H */
