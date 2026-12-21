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
/* Show a button icon inside a group, sized to the group's content box.
 * An empty name clears the glyph. name is a logical icon or "". */
void control_renderer_set_icon(GtkWidget *widget, const char *name);
/* Select a tabs page. reveal shows that page; otherwise a closed body stays
 * closed and only the highlight moves. Returns false when index is out of range. */
gboolean control_renderer_select_tab(GtkWidget *tabs, int index, gboolean reveal);
/* The selected page, or -1 when widget is not a tabs control. */
int control_renderer_tab_index(GtkWidget *tabs);
/* Marks one list row as the drag source, or clears that mark when index < 0.
 * The drop line is separate and is not cleared here. */
void control_renderer_set_drag_source(GtkWidget *list, int index);
/* Points the list's reorder drag at index. When the drag is armed, the row
 * highlight follows. Returns FALSE when the list has no reorder drag. */
gboolean control_renderer_assign_drag_source(GtkWidget *list, int index);
/* Draws a before, after, or into line on one row. index < 0 clears it. */
void control_renderer_set_drop_mark(GtkWidget *list, int index, const char *place);
gboolean control_renderer_render(const char *control_id,
                                 JsonObject *spec,
                                 JsonObject *controls,
                                 GtkWidget *parent,
                                 GtkWidget *status,
                                 ActionRuntime *runtime);

#endif
