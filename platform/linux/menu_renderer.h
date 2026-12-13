#ifndef MARINO_MENU_RENDERER_H
#define MARINO_MENU_RENDERER_H

#include "action_runtime.h"

#include <json-glib/json-glib.h>

GtkWidget *menu_renderer_create(GtkApplication *application,
                                JsonArray *menus,
                                GtkWidget *status,
                                ActionRuntime *runtime);

#endif
