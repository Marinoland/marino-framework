#include "graphics_ui_host.h"

#include "marino_capabilities.h"
#include "ui_config.h"
#if MARINO_CAP_GRAPHICS
#include "graphics_view.h"
#endif

static GtkWidget *graphics_ui_create(const char *control_id, JsonObject *spec)
{
#if MARINO_CAP_GRAPHICS
    const char *background = NULL;
    GtkWidget *area;
    if (json_object_has_member(spec, "backgroundColor")) {
        ui_read_string(spec, "backgroundColor", &background);
    }
    area = graphics_view_new(control_id, background);
    if (json_object_has_member(spec, "scene")) {
        const char *scene = NULL;
        GraphicsView *graphics = graphics_view_lookup(control_id);
        if (ui_read_string(spec, "scene", &scene) && graphics != NULL) {
            graphics_view_set_scene(graphics, scene);
        }
    }
    return area;
#else
    GtkWidget *area = gtk_drawing_area_new();
    (void)control_id;
    (void)spec;
    gtk_widget_set_hexpand(area, TRUE);
    gtk_widget_set_vexpand(area, TRUE);
    gtk_widget_set_halign(area, GTK_ALIGN_FILL);
    gtk_widget_set_valign(area, GTK_ALIGN_FILL);
    gtk_widget_set_size_request(area, 320, 200);
    return area;
#endif
}

static void graphics_ui_register(void) __attribute__((constructor));

static void graphics_ui_register(void)
{
    graphics_ui_factory = graphics_ui_create;
}
