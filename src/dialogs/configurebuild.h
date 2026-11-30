#ifndef CONFIGUREBUILD_H
#define CONFIGUREBUILD_H

#include <gtk/gtk.h>
#include "project_info_manager.h"

typedef struct _ProjectInfo ProjectInfo;

gboolean ConfigureBuild(ProjectInfo *projInfo, GtkWindow *parent);
void saveConfigureClicked(GtkButton *button, gpointer user_data);
void cancelClicked(GtkButton *button, gpointer user_data);

#endif /* CONFIGUREBUILD_H */
