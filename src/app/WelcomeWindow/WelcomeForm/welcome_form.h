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

#ifndef CREMNIY_WELCOME_FORM_H
#define CREMNIY_WELCOME_FORM_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define CREM_TYPE_WELCOME_FORM (crem_welcome_form_get_type())
G_DECLARE_FINAL_TYPE(CremWelcomeForm, crem_welcome_form, CREM, WELCOME_FORM, GtkApplicationWindow)

GtkWidget *crem_welcome_form_new(GtkApplication *app);

void crem_welcome_form_open_project(CremWelcomeForm *self, const char *path, const char *language);

G_END_DECLS

#endif /* WELCOME_FORM_H */
