#ifndef MARINO_CONTROL_RENDERER_H
#define MARINO_CONTROL_RENDERER_H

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
/* Give the closed combo an ellipsizing item factory. A long option then has
 * a small minimum width and cannot push the rest of a horizontal row off
 * screen. The popup keeps the default factory. */
void control_renderer_ellipsize_combo(GtkWidget *combo);
void control_renderer_use_pointing_hand_on_windows(void);
/* One row. Line breaks become spaces, and text past one wide line is dropped. */
void control_renderer_set_status(GtkWidget *status, const char *text);
/* Replace the picture drawn by a wireframe control. An empty string clears it.
 * On failure, *error is a static message. */
gboolean control_renderer_set_wireframe(GtkWidget *widget,
                                        const char *json,
                                        const char **error);
gboolean control_renderer_render(const char *control_id,
                                 JsonObject *spec,
                                 JsonObject *controls,
                                 GtkWidget *parent,
                                 GtkWidget *status,
                                 ActionRuntime *runtime);

#endif
