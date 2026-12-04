#include "window_icon.h"

#include "allwhither_icon.h"

static void
free_textures(gpointer data)
{
    g_ptr_array_unref(data);
}

static void
apply_window_icon(GtkWidget *widget, gpointer user_data)
{
    GtkWindow *window = GTK_WINDOW(widget);
    (void)user_data;
    if (g_object_get_data(G_OBJECT(window), "allwhither-window-icons") != NULL) {
        return;
    }
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(widget));
    if (surface == NULL || !GDK_IS_TOPLEVEL(surface)) {
        return;
    }

    GPtrArray *textures = g_ptr_array_new_with_free_func(g_object_unref);
    GList *icons = NULL;
    for (guint index = 0; allwhither_icon_images[index].bytes != NULL; index++) {
        const AllwhitherIconImage *image = &allwhither_icon_images[index];
        GBytes *bytes = g_bytes_new_static(image->bytes, image->size);
        GError *error = NULL;
        GdkTexture *texture = gdk_texture_new_from_bytes(bytes, &error);
        g_bytes_unref(bytes);
        if (texture == NULL) {
            g_warning("Could not decode the application icon: %s", error->message);
            g_clear_error(&error);
            continue;
        }
        g_ptr_array_add(textures, texture);
        icons = g_list_append(icons, texture);
    }
    if (icons != NULL) {
        gdk_toplevel_set_icon_list(GDK_TOPLEVEL(surface), icons);
        g_object_set_data_full(G_OBJECT(window), "allwhither-window-icons",
                               textures, free_textures);
    } else {
        g_ptr_array_unref(textures);
    }
    g_list_free(icons);
}

void
window_icon_install(GtkWindow *window)
{
    if (allwhither_icon_images[0].bytes == NULL) {
        return;
    }
    g_signal_connect(window, "realize", G_CALLBACK(apply_window_icon), NULL);
    if (gtk_widget_get_realized(GTK_WIDGET(window))) {
        apply_window_icon(GTK_WIDGET(window), NULL);
    }
}
