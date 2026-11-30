#ifndef TOOLTABWIDGET_H
#define TOOLTABWIDGET_H

#include <gtk/gtk.h>
#include <stdbool.h>
#include <stddef.h>

#include "core/modules/ModuleManager.h"

typedef struct _FileDataBuffer FileDataBuffer;
typedef struct _TabBase TabBase;
typedef struct _CodeEditorTab CodeEditorTab;
typedef struct _ToolsTabWidget ToolsTabWidget;

ToolsTabWidget *ToolsTabWidget_new(GtkWidget *parent, const char *path);
void ToolsTabWidget_free(ToolsTabWidget *tw);
GtkWidget *ToolsTabWidget_getWidget(ToolsTabWidget *tw);

TabBase *ToolsTabWidget_openToolTab(ToolsTabWidget *tw, const char *toolId, bool activate);
int ToolsTabWidget_saveToFileCurrentTab(ToolsTabWidget *tw, const char *path);
void ToolsTabWidget_setDataInTabs(ToolsTabWidget *tw,
                                  const unsigned char *data,
                                  size_t size,
                                  int index,
                                  int excluded_index);
FileDataBuffer *ToolsTabWidget_sharedBuffer(const ToolsTabWidget *tw);
bool ToolsTabWidget_gitBlameEnabled(const ToolsTabWidget *tw);
CodeEditorTab *ToolsTabWidget_codeEditorTab(ToolsTabWidget *tw, bool activate);
bool ToolsTabWidget_revealSearchMatch(ToolsTabWidget *tw,
                                      int oneBasedLine,
                                      int zeroBasedColumn,
                                      int length);

void ToolsTabWidget_createAlwaysTabs(ToolsTabWidget *tw);
void ToolsTabWidget_updateCloseButtons(ToolsTabWidget *tw);
void ToolsTabWidget_createTab(ToolsTabWidget *tw,
                              const ModuleDescriptionTab *desc,
                              bool isAlways,
                              bool tabClosable);

void ToolsTabWidget_closeToolTab(ToolsTabWidget *tw, int index);
void ToolsTabWidget_saveCurrentTabData(ToolsTabWidget *tw);
void ToolsTabWidget_refreshDataAllTabs(ToolsTabWidget *tw);

void ToolsTabWidget_removeStar(ToolsTabWidget *tw);
void ToolsTabWidget_setupStar(ToolsTabWidget *tw);

void ToolsTabWidget_setWordWrapSlot(ToolsTabWidget *tw, bool checked);
void ToolsTabWidget_setTabReplaceSlot(ToolsTabWidget *tw, bool checked);
void ToolsTabWidget_setTabWidthSlot(ToolsTabWidget *tw, int width);
void ToolsTabWidget_setGitBlameSlot(ToolsTabWidget *tw, bool checked);

void ToolsTabWidget_openTabModule(ToolsTabWidget *tw, const ModuleDescriptionTab *desc);

void ToolsTabWidget_emitRemoveStarSignal(ToolsTabWidget *tw);
void ToolsTabWidget_emitSetupStarSignal(ToolsTabWidget *tw);
void ToolsTabWidget_emitSaveFileSignal(ToolsTabWidget *tw);
void ToolsTabWidget_emitStatusBarInfoChanged(ToolsTabWidget *tw, const char *info);
void ToolsTabWidget_emitGitBlameEnabledChanged(ToolsTabWidget *tw, bool enabled);

#endif /* TOOLTABWIDGET_H */
