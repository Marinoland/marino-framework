#include "control_renderer.h"
#include "action_runtime.h"
#include "menu_renderer.h"
#include "ui_config.h"
#include "marino_icon.h"
#include "application_desktop.h"
#include "embedded_resources.h"
#include "input_snapshot.h"
#include "window_icon.h"
#include "window_geometry.h"

#include <stdlib.h>
#include <string.h>

#ifndef MARINO_PROJECT_NAME
#error MARINO_PROJECT_NAME is set from -DMARINO_PROJECT.
#endif

static void
splash_clear_timer(GtkWidget *splash)
{
    gpointer timer = g_object_steal_data(G_OBJECT(splash), "marino-splash-timer");
    if (timer != NULL) {
        g_source_remove(GPOINTER_TO_UINT(timer));
    }
}

static void
on_splash_destroy(GtkWidget *splash, gpointer user_data)
{
    (void)user_data;
    splash_clear_timer(splash);
}

static gboolean
dismiss_splash(gpointer user_data)
{
    GtkWidget *splash = user_data;
    g_object_set_data(G_OBJECT(splash), "marino-splash-timer", NULL);
    GtkWidget *overlay = gtk_widget_get_parent(splash);
    if (GTK_IS_OVERLAY(overlay)) {
        GtkWidget *content = gtk_overlay_get_child(GTK_OVERLAY(overlay));
        gboolean other_cover = FALSE;
        if (content != NULL) {
            for (GtkWidget *child = gtk_widget_get_first_child(overlay);
                 child != NULL;
                 child = gtk_widget_get_next_sibling(child)) {
                if (child == content || child == splash) continue;
                if (gtk_widget_get_visible(child)) {
                    other_cover = TRUE;
                    break;
                }
            }
            if (!other_cover) {
                gtk_widget_set_sensitive(content, TRUE);
            }
        }
        gtk_overlay_remove_overlay(GTK_OVERLAY(overlay), splash);
    }
    return G_SOURCE_REMOVE;
}

static gboolean
install_splash(GtkWindow *window, GtkWidget *content, JsonObject *root,
               const char *window_background)
{
    JsonObject *ui = json_object_get_object_member(root, "ui");
    if (!json_object_has_member(ui, "splash")) {
        gtk_window_set_child(window, content);
        return TRUE;
    }

    JsonObject *splash = json_object_get_object_member(ui, "splash");
    const char *image = NULL;
    ui_read_string(splash, "image", &image);
    int duration = 2000;
    if (json_object_has_member(splash, "duration")) {
        ui_read_integer(splash, "duration", &duration);
    }
    const char *splash_background = NULL;
    ui_read_string(splash, "backgroundColor", &splash_background);
    const char *background = splash_background != NULL
        ? splash_background
        : window_background;
    if (background == NULL) {
        background = "#000000";
    }

    char *trimmed = g_strstrip(g_strdup(image));
    GError *error = NULL;
    gsize length = 0;
    char *bytes = marino_resource_read(trimmed, &length, &error);
    g_free(trimmed);
    if (bytes == NULL) {
        g_printerr("Could not load the splash image: %s\n", error->message);
        g_clear_error(&error);
        return FALSE;
    }

    GBytes *encoded = g_bytes_new_take(bytes, length);
    GdkTexture *texture = gdk_texture_new_from_bytes(encoded, &error);
    g_bytes_unref(encoded);
    if (texture == NULL) {
        g_printerr("Could not decode the splash image: %s\n", error->message);
        g_clear_error(&error);
        return FALSE;
    }

    GtkWidget *overlay = gtk_overlay_new();
    gtk_widget_set_sensitive(content, FALSE);
    gtk_overlay_set_child(GTK_OVERLAY(overlay), content);
    GtkWidget *cover = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(cover, TRUE);
    gtk_widget_set_vexpand(cover, TRUE);
    gtk_widget_set_halign(cover, GTK_ALIGN_FILL);
    gtk_widget_set_valign(cover, GTK_ALIGN_FILL);
    GtkWidget *picture = gtk_picture_new_for_paintable(GDK_PAINTABLE(texture));
    g_object_unref(texture);
    gtk_picture_set_content_fit(GTK_PICTURE(picture), GTK_CONTENT_FIT_CONTAIN);
    gtk_widget_set_hexpand(picture, TRUE);
    gtk_widget_set_vexpand(picture, TRUE);
    gtk_widget_set_margin_top(picture, 24);
    gtk_widget_set_margin_bottom(picture, 24);
    gtk_widget_set_margin_start(picture, 24);
    gtk_widget_set_margin_end(picture, 24);
    gtk_box_append(GTK_BOX(cover), picture);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), cover);
    gtk_window_set_child(window, overlay);
    control_renderer_style_widget(cover, background, NULL);
    control_renderer_style_widget(picture, background, NULL);

    guint timer = g_timeout_add(duration, dismiss_splash, cover);
    g_object_set_data(G_OBJECT(cover), "marino-splash-timer", GUINT_TO_POINTER(timer));
    g_signal_connect(cover, "destroy", G_CALLBACK(on_splash_destroy), NULL);
    return TRUE;
}

static gboolean
on_window_tick(GtkWidget *window, GdkFrameClock *clock, gpointer user_data)
{
    (void)clock;
    (void)user_data;
    int width = gtk_widget_get_width(window);
    control_renderer_update_layouts(width);
    return G_SOURCE_CONTINUE;
}

static void
on_activate(GtkApplication *application, gpointer user_data)
{
    (void)user_data;
    const char *config_path = MARINO_PROJECT_NAME ".mfproj";
    GError *error = NULL;
    JsonObject *root = ui_config_load(config_path, &error);
    if (root == NULL) {
        g_printerr("Could not load %s: %s\n", config_path, error->message);
        g_clear_error(&error);
        g_application_quit(G_APPLICATION(application));
        return;
    }

    const char *title;
    int width;
    int height;
    JsonArray *menus;
    JsonObject *controls;
    JsonArray *order;
    if (!ui_config_validate(root, &title, &width, &height, &menus, &controls, &order)) {
        g_printerr("Invalid UI definition in %s\n", config_path);
        json_object_unref(root);
        g_application_quit(G_APPLICATION(application));
        return;
    }

    GtkWidget *window = gtk_application_window_new(application);
    gtk_window_set_title(GTK_WINDOW(window), title);
    gtk_window_set_default_size(GTK_WINDOW(window), width, height);
    JsonObject *ui = json_object_get_object_member(root, "ui");
    JsonObject *window_definition = json_object_get_object_member(ui, "window");
    JsonObject *layout = json_object_get_object_member(window_definition, "layout");
    const char *layout_type = json_object_get_string_member(layout, "type");
    gboolean fullscreen = FALSE;
    if (json_object_has_member(window_definition, "fullscreen")) {
        ui_read_boolean(window_definition, "fullscreen", &fullscreen);
    }
    gboolean show_status = TRUE;
    if (json_object_has_member(window_definition, "status")) {
        ui_read_boolean(window_definition, "status", &show_status);
    }
    gboolean fullscreen_center = fullscreen && g_str_equal(layout_type, "center");
    const char *theme_background = NULL;
    const char *theme_foreground = NULL;
    if (json_object_has_member(ui, "theme") &&
        JSON_NODE_HOLDS_OBJECT(json_object_get_member(ui, "theme"))) {
        JsonObject *theme = json_object_get_object_member(ui, "theme");
        ui_read_string(theme, "backgroundColor", &theme_background);
        ui_read_string(theme, "foregroundColor", &theme_foreground);
    }
    control_renderer_set_theme(theme_background, theme_foreground);
    const char *window_background = NULL;
    const char *window_foreground = NULL;
    ui_read_string(window_definition, "backgroundColor", &window_background);
    ui_read_string(window_definition, "foregroundColor", &window_foreground);
    if (window_foreground == NULL && window_background != NULL) {
        window_foreground = control_renderer_contrast_foreground(window_background);
    }
    if (window_background != NULL &&
        g_str_equal(control_renderer_contrast_foreground(window_background), "#FFFFFF")) {
        GtkSettings *settings = gtk_settings_get_default();
        if (settings != NULL) {
            g_object_set(settings, "gtk-interface-color-scheme",
                         GTK_INTERFACE_COLOR_SCHEME_DARK, NULL);
        }
    }
    if (fullscreen) {
        gtk_window_fullscreen(GTK_WINDOW(window));
    }
    GtkWidget *root_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);

    GtkWidget *status = NULL;
    if (show_status) {
        status = gtk_label_new("Ready");
        gtk_widget_set_halign(status, GTK_ALIGN_START);
        gtk_label_set_ellipsize(GTK_LABEL(status), PANGO_ELLIPSIZE_END);
    }
    ActionRuntime *runtime = action_runtime_new(controls, menus, status, &error);
    if (runtime == NULL) {
        g_printerr("Could not load JavaScript actions: %s\n", error->message);
        g_clear_error(&error);
        json_object_unref(root);
        g_application_quit(G_APPLICATION(application));
        return;
    }
    {
        const char *input_path = NULL;
        if (ui_read_string(root, "input", &input_path)) {
            char *text = marino_resource_read(input_path, NULL, &error);
            char *load_error = NULL;
            if (text == NULL || !input_snapshot_load_json(text, &load_error)) {
                const char *message = load_error != NULL ? load_error
                    : (error != NULL ? error->message : "input must be an object.");
                g_printerr("Could not load JavaScript actions: %s\n", message);
                g_free(load_error);
                g_free(text);
                g_clear_error(&error);
                action_runtime_free(runtime);
                json_object_unref(root);
                g_application_quit(G_APPLICATION(application));
                return;
            }
            g_free(text);
        }
    }
    g_object_set_data_full(G_OBJECT(window), "marino-action-runtime",
                           runtime, action_runtime_free);
    action_runtime_set_window(runtime, GTK_WINDOW(window));
    GtkWidget *menu_bar = NULL;
    if (!fullscreen_center && json_array_get_length(menus) > 0) {
        menu_bar = menu_renderer_create(application, menus, status, runtime);
        gtk_box_append(GTK_BOX(root_box), menu_bar);
    }
    if (window_background != NULL || window_foreground != NULL) {
        control_renderer_style_widget(window, window_background, window_foreground);
        control_renderer_style_widget(root_box, window_background, window_foreground);
        if (status != NULL) {
            control_renderer_style_widget(status, NULL, window_foreground);
        }
        if (menu_bar != NULL) {
            control_renderer_style_tree(menu_bar, window_background, window_foreground);
        }
    }

    GtkWidget *control_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gboolean centered_layout = g_str_equal(layout_type, "center");
    if (centered_layout) {
        gtk_widget_set_vexpand(control_box, TRUE);
    }
    action_runtime_set_container(runtime, control_box, centered_layout);
    control_renderer_update_layouts(width);
    if (!centered_layout) {
        control_renderer_track_layout(control_box, layout);
    }
    for (guint index = 0; index < json_array_get_length(order); index++) {
        const char *id = json_node_get_string(json_array_get_element(order, index));
        JsonNode *control = json_object_get_member(controls, id);
        if (control_renderer_render(id, json_node_get_object(control), controls,
                                    control_box, status, runtime) && centered_layout) {
            GtkWidget *rendered = gtk_widget_get_last_child(control_box);
            gtk_widget_set_halign(rendered, GTK_ALIGN_CENTER);
            gtk_widget_set_valign(rendered, GTK_ALIGN_CENTER);
            gtk_widget_set_vexpand(
                rendered, !json_object_has_member(
                    json_node_get_object(control), "height"));
        }
    }
    action_runtime_notify_ready(runtime);
    if (fullscreen_center) {
        gtk_box_append(GTK_BOX(root_box), control_box);
    } else {
        GtkWidget *main_scroll = gtk_scrolled_window_new();
        gtk_widget_set_vexpand(main_scroll, TRUE);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(main_scroll),
                                       GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(main_scroll), control_box);
        gtk_box_append(GTK_BOX(root_box), main_scroll);
        if (status != NULL) {
            gtk_box_append(GTK_BOX(root_box), status);
        }
    }
    if (!install_splash(GTK_WINDOW(window), root_box, root, window_background)) {
        json_object_unref(root);
        g_application_quit(G_APPLICATION(application));
        return;
    }
    control_renderer_update_layouts(width);
    gtk_widget_add_tick_callback(window, on_window_tick, NULL, NULL);
    window_icon_install(GTK_WINDOW(window));
    if (!fullscreen) {
        window_geometry_attach(GTK_WINDOW(window), MARINO_PROJECT_NAME, width, height);
    }
    gtk_window_present(GTK_WINDOW(window));
    control_renderer_use_pointing_hand_on_windows();
    json_object_unref(root);
}

static int
on_command_line(GApplication *application, GApplicationCommandLine *command_line,
                gpointer user_data)
{
    (void) user_data;
    int argc = 0;
    char **argv = g_application_command_line_get_arguments(command_line, &argc);
    const char *oauth_uri = NULL;
    for (int index = 1; index < argc; index++) {
        if (strstr(argv[index], ":/oauth2redirect") != NULL) {
            oauth_uri = argv[index];
            break;
        }
    }
    GList *windows = gtk_application_get_windows(GTK_APPLICATION(application));
    if (windows == NULL) {
        g_application_activate(application);
        windows = gtk_application_get_windows(GTK_APPLICATION(application));
    }
    if (oauth_uri != NULL && windows != NULL) {
        ActionRuntime *runtime = g_object_get_data(
            G_OBJECT(windows->data), "marino-action-runtime");
        action_runtime_deliver_oauth(runtime, oauth_uri);
    }
    g_strfreev(argv);
    return 0;
}

/* The VS Code snap exports GIO_MODULE_DIR at its own libgiognutls.so.
   That module links the snap's GnuTLS, so a host app reports
   "Error reading data from TLS socket: The specified session has been
   invalidated for some reason." Drop it and use the system TLS backend. */
static void
use_host_tls_backend(void)
{
    const char *dir = g_getenv("GIO_MODULE_DIR");
    if (dir == NULL || dir[0] == '\0') return;
    char *module = g_build_filename(dir, "libgiognutls.so", NULL);
    char *target = realpath(module, NULL);
    g_free(module);
    if (target != NULL && strstr(target, "/snap/") != NULL) {
        g_unsetenv("GIO_MODULE_DIR");
    }
    free(target);
}

int
main(int argc, char **argv)
{
    use_host_tls_backend();
    g_set_application_name(marino_application_description);
    application_desktop_publish();
    GtkApplication *application = gtk_application_new(
        marino_application_id,
        G_APPLICATION_DEFAULT_FLAGS | G_APPLICATION_HANDLES_COMMAND_LINE);
    g_signal_connect(application, "activate", G_CALLBACK(on_activate), NULL);
    g_signal_connect(application, "command-line", G_CALLBACK(on_command_line), NULL);
    int status = g_application_run(G_APPLICATION(application), argc, argv);
    g_object_unref(application);
    return status;
}
