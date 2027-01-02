#ifndef MARINO_GRAPHICS_UI_HOST_H
#define MARINO_GRAPHICS_UI_HOST_H

#include <gtk/gtk.h>
#include <json-glib/json-glib.h>

typedef GtkWidget *(*GraphicsUiFactory)(const char *control_id, JsonObject *spec);

extern GraphicsUiFactory graphics_ui_factory;

#endif
