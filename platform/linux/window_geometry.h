#pragma once

#include <gtk/gtk.h>

/* Remember the window's position, size, and maximized state across runs.
 * A project that defines window.fullscreen does not use this. */
void window_geometry_attach(GtkWindow *window, const char *project_name,
                            int default_width, int default_height);
