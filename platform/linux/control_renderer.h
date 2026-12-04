#ifndef ALLWHITHER_CONTROL_RENDERER_H
#define ALLWHITHER_CONTROL_RENDERER_H

#include <gtk/gtk.h>
#include <json-glib/json-glib.h>

#include "action_runtime.h"

void control_renderer_set_theme(const char *background, const char *foreground);
void control_renderer_style_widget(GtkWidget *widget,
                                   const char *background,
                                   const char *foreground);
void control_renderer_style_tree(GtkWidget *widget,
                                 const char *background,
                                 const char *foreground);
void control_renderer_overlay_color(GtkWidget *widget,
                                    gboolean set_background,
                                    const char *background,
                                    gboolean set_foreground,
                                    const char *foreground);
const char *control_renderer_contrast_foreground(const char *background);
void control_renderer_track_layout(GtkWidget *box, JsonObject *layout);
void control_renderer_update_layouts(int width);
void control_renderer_use_pointing_hand(GtkWidget *widget);
void control_renderer_use_pointing_hand_on_windows(void);
gboolean control_renderer_render(const char *control_id,
                                 JsonObject *spec,
                                 JsonObject *controls,
                                 GtkWidget *parent,
                                 GtkWidget *status,
                                 ActionRuntime *runtime);

#endif
