#include "action_runtime.h"

#include "marino_capabilities.h"
#include "button_icons.h"
#include "control_renderer.h"
#include "javascript_highlight.h"
#include "embedded_resources.h"
#include "input_snapshot.h"
#if MARINO_CAP_GRAPHICS
#include "graphics_view.h"
#endif
#if MARINO_CAP_CRYPTO
#include "crypto_client.h"
#endif
#if MARINO_CAP_FILE
#include "file_client.h"
#endif
#if MARINO_CAP_HTTP
#include "http_client.h"
#endif
#if MARINO_CAP_OAUTH
#include "oauth_client.h"
#endif
#if MARINO_CAP_SOUND
#include "sound_player.h"
#endif
#if MARINO_CAP_NET
#include "net_client.h"
#endif
#if MARINO_CAP_GRAPHICS
#include "graphics_api.h"
#include "graphics_scene.h"
#endif
#if MARINO_CAP_WORKSPACE
#include "workspace_client.h"
#endif

#include <JavaScriptCore/JavaScript.h>
#include <gdk/gdkkeysyms.h>
#include <limits.h>
#include <math.h>
#include <string.h>

#ifndef MARINO_PROJECT_NAME
#error MARINO_PROJECT_NAME is set from -DMARINO_PROJECT.
#endif

struct _ActionRuntime {
    JSGlobalContextRef context;
    JSObjectRef dom;
#if MARINO_CAP_HTTP
    HttpClient *http;
#endif
#if MARINO_CAP_FILE
    FileClient *file;
#endif
#if MARINO_CAP_WORKSPACE
    WorkspaceClient *workspace;
#endif
#if MARINO_CAP_CRYPTO
    CryptoClient *crypto;
#endif
#if MARINO_CAP_OAUTH
    OauthClient *oauth;
#endif
    JsonObject *controls;
    GtkWidget *status;
    GtkWidget *container;
    GtkWindow *window;
    gboolean centered;
    GHashTable *elements;
    GHashTable *loaded_files;
    GHashTable *menu_groups;
    GHashTable *menu_items;
    GPtrArray *ready_handlers;
    GPtrArray *key_handlers;
    GHashTable *mutated_text;
    GHashTable *pending_visibility;
    gboolean keys_attached;
    gboolean ready_notified;
    gboolean invoking;
    int layout_suspended;
    int updating;
    GtkWidget *busy_cover;
    GtkWidget *busy_label;
    char *busy_message;
    guint busy_idle;
    GSList *confirm_requests;
    GSList *color_requests;
    int reorder_from;
    int reorder_index;
    char *reorder_place;
    int context_index;
    gboolean vi_keys;
    GHashTable *plain_keys;
    GHashTable *intervals;
    guint next_interval;
    GSList *clipboard_requests;
};

#define DOM_CALLBACK(name) \
    static JSValueRef name(JSContextRef, JSObjectRef, JSObjectRef, size_t, \
                           const JSValueRef[], JSValueRef *)
DOM_CALLBACK(dom_get_text);
DOM_CALLBACK(dom_set_text);
DOM_CALLBACK(dom_set_image);
DOM_CALLBACK(dom_set_icon);
DOM_CALLBACK(dom_set_wireframe);
DOM_CALLBACK(dom_set_background);
DOM_CALLBACK(dom_set_foreground);
DOM_CALLBACK(dom_set_visible);
DOM_CALLBACK(dom_get_value);
DOM_CALLBACK(dom_set_value);
DOM_CALLBACK(dom_revise_text);
DOM_CALLBACK(dom_get_checked);
DOM_CALLBACK(dom_set_checked);
DOM_CALLBACK(dom_get_secure);
DOM_CALLBACK(dom_set_secure);
DOM_CALLBACK(dom_set_status);
DOM_CALLBACK(dom_set_title);
DOM_CALLBACK(dom_set_script_indent);
DOM_CALLBACK(dom_set_highlight);
DOM_CALLBACK(dom_set_menu_choice);
DOM_CALLBACK(dom_set_menu_enabled);
DOM_CALLBACK(dom_add_panel);
DOM_CALLBACK(dom_remove_panel);
DOM_CALLBACK(dom_set_options);
DOM_CALLBACK(dom_get_selected_index);
DOM_CALLBACK(dom_set_selected_index);
DOM_CALLBACK(dom_focused);
DOM_CALLBACK(dom_get_selection);
DOM_CALLBACK(dom_set_selection);
DOM_CALLBACK(dom_selection_range);
DOM_CALLBACK(dom_editor_page);
DOM_CALLBACK(dom_set_vi_keys);
DOM_CALLBACK(dom_set_plain_keys);
DOM_CALLBACK(dom_set_drop_mark);
DOM_CALLBACK(dom_set_drag_source);
DOM_CALLBACK(dom_set_context_menu);
#undef DOM_CALLBACK

static JSValueRef api_set_interval(JSContextRef context, JSObjectRef function,
                                   JSObjectRef this_object, size_t argument_count,
                                   const JSValueRef arguments[], JSValueRef *exception);
static JSValueRef api_clear_interval(JSContextRef context, JSObjectRef function,
                                     JSObjectRef this_object, size_t argument_count,
                                     const JSValueRef arguments[], JSValueRef *exception);
static JSValueRef clipboard_write(JSContextRef context, JSObjectRef function,
                                  JSObjectRef this_object, size_t argument_count,
                                  const JSValueRef arguments[], JSValueRef *exception);
static JSValueRef clipboard_read(JSContextRef context, JSObjectRef function,
                                 JSObjectRef this_object, size_t argument_count,
                                 const JSValueRef arguments[], JSValueRef *exception);

static JSValueRef
api_platform(JSContextRef context,
             JSObjectRef function,
             JSObjectRef this_object,
             size_t argument_count,
             const JSValueRef arguments[],
             JSValueRef *exception)
{
    (void) function;
    (void) this_object;
    (void) argument_count;
    (void) arguments;
    (void) exception;
    JSStringRef value = JSStringCreateWithUTF8CString("linux");
    JSValueRef result = JSValueMakeString(context, value);
    JSStringRelease(value);
    return result;
}

static char *js_string(JSContextRef context, JSValueRef value);

/* An alert opened from a modal dialog has to sit on that dialog. Parenting
   it to the main window leaves it behind the modal grab. */
static GtkWindow *
alert_parent(GtkWindow *window)
{
    GtkWindow *current = window;
    int depth;
    if (window == NULL) {
        return NULL;
    }
    for (depth = 0; depth < 8; depth++) {
        GListModel *toplevels = gtk_window_get_toplevels();
        guint count = g_list_model_get_n_items(toplevels);
        GtkWindow *next = NULL;
        guint index;
        for (index = 0; index < count; index++) {
            GtkWidget *widget = g_list_model_get_item(toplevels, index);
            if (GTK_IS_WINDOW(widget) &&
                gtk_widget_get_visible(widget) &&
                gtk_window_get_modal(GTK_WINDOW(widget)) &&
                gtk_window_get_transient_for(GTK_WINDOW(widget)) == current) {
                next = GTK_WINDOW(widget);
            }
            g_object_unref(widget);
        }
        if (next == NULL) {
            break;
        }
        current = next;
    }
    return current;
}

static void
show_message_box(GtkWindow *window, const char *title, const char *detail)
{
    GtkWindow *parent = alert_parent(window);
    const char *caption = title != NULL && title[0] != '\0' ? title : "Message";
    GtkAlertDialog *dialog = gtk_alert_dialog_new("%s", caption);
    gtk_alert_dialog_set_detail(dialog, detail != NULL ? detail : "");
    gtk_alert_dialog_set_modal(dialog, TRUE);
    const char *buttons[] = { "OK", NULL };
    gtk_alert_dialog_set_buttons(dialog, buttons);
    gtk_alert_dialog_set_default_button(dialog, 0);
    gtk_alert_dialog_set_cancel_button(dialog, 0);
    gtk_alert_dialog_show(dialog, parent);
    control_renderer_use_pointing_hand_on_windows();
    g_object_unref(dialog);
}

static JSValueRef
api_message_box(JSContextRef context,
                JSObjectRef function,
                JSObjectRef this_object,
                size_t argument_count,
                const JSValueRef arguments[],
                JSValueRef *exception)
{
    (void) function;
    (void) exception;
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    gboolean has_message = argument_count > 1 &&
        !JSValueIsUndefined(context, arguments[1]);
    char *first = argument_count > 0 ? js_string(context, arguments[0]) : g_strdup("");
    char *second = has_message ? js_string(context, arguments[1]) : NULL;
    const char *title = has_message && first[0] != '\0' ? first : "Message";
    const char *detail = has_message ? second : first;
    show_message_box(runtime != NULL ? runtime->window : NULL, title, detail);
    g_free(first);
    g_free(second);
    return JSValueMakeUndefined(context);
}

static gboolean
close_window_idle(gpointer user_data)
{
    GtkWindow *window = user_data;
    gtk_window_close(window);
    g_object_unref(window);
    return G_SOURCE_REMOVE;
}

static gboolean
quit_application_idle(gpointer user_data)
{
    g_application_quit(G_APPLICATION(user_data));
    g_object_unref(user_data);
    return G_SOURCE_REMOVE;
}

static JSValueRef
api_quit(JSContextRef context,
         JSObjectRef function,
         JSObjectRef this_object,
         size_t argument_count,
         const JSValueRef arguments[],
         JSValueRef *exception)
{
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    (void) function;
    (void) argument_count;
    (void) arguments;
    (void) exception;
    if (runtime != NULL && runtime->window != NULL) {
        g_idle_add(close_window_idle, g_object_ref(runtime->window));
    } else {
        GApplication *application = g_application_get_default();
        if (application != NULL) {
            g_idle_add(quit_application_idle, g_object_ref(application));
        }
    }
    return JSValueMakeUndefined(context);
}

typedef struct {
    ActionRuntime *runtime;
    JSObjectRef resolve;
    JSObjectRef reject;
} ConfirmRequest;

static void
confirm_request_clear(ConfirmRequest *request)
{
    if (request == NULL || request->runtime == NULL) return;
    ActionRuntime *runtime = request->runtime;
    if (request->resolve != NULL) {
        JSValueUnprotect(runtime->context, request->resolve);
    }
    if (request->reject != NULL) {
        JSValueUnprotect(runtime->context, request->reject);
    }
    request->resolve = NULL;
    request->reject = NULL;
    request->runtime = NULL;
    runtime->confirm_requests = g_slist_remove(runtime->confirm_requests, request);
}

static void
confirm_choose_done(GObject *source, GAsyncResult *result, gpointer user_data)
{
    ConfirmRequest *request = user_data;
    GError *error = NULL;
    int response = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(source), result, &error);
    gboolean accepted = error == NULL && response == 0;
    g_clear_error(&error);
    if (request->runtime != NULL && request->resolve != NULL) {
        JSValueRef argument = JSValueMakeBoolean(request->runtime->context, accepted);
        JSValueRef exception = NULL;
        JSObjectCallAsFunction(request->runtime->context, request->resolve, NULL,
                               1, &argument, &exception);
    }
    confirm_request_clear(request);
    g_free(request);
}

static JSValueRef
api_confirm(JSContextRef context,
            JSObjectRef function,
            JSObjectRef this_object,
            size_t argument_count,
            const JSValueRef arguments[],
            JSValueRef *exception)
{
    (void) function;
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    gboolean has_message = argument_count > 1 &&
        !JSValueIsUndefined(context, arguments[1]);
    char *first = argument_count > 0 ? js_string(context, arguments[0]) : g_strdup("");
    char *second = has_message ? js_string(context, arguments[1]) : NULL;
    char *positive = argument_count > 2 ? js_string(context, arguments[2]) : g_strdup("");
    char *negative = argument_count > 3 ? js_string(context, arguments[3]) : g_strdup("");
    const char *title = has_message && first[0] != '\0' ? first : "Confirm";
    const char *detail = has_message ? second : first;
    if (positive[0] == '\0') {
        g_free(positive);
        positive = g_strdup("OK");
    }
    if (negative[0] == '\0') {
        g_free(negative);
        negative = g_strdup("Cancel");
    }
    JSObjectRef resolve = NULL;
    JSObjectRef reject = NULL;
    JSObjectRef promise = JSObjectMakeDeferredPromise(context, &resolve, &reject, exception);
    if (promise == NULL || resolve == NULL || reject == NULL || runtime == NULL) {
        g_free(first);
        g_free(second);
        g_free(positive);
        g_free(negative);
        return JSValueMakeUndefined(context);
    }
    ConfirmRequest *request = g_new0(ConfirmRequest, 1);
    request->runtime = runtime;
    request->resolve = resolve;
    request->reject = reject;
    JSValueProtect(context, resolve);
    JSValueProtect(context, reject);
    runtime->confirm_requests = g_slist_prepend(runtime->confirm_requests, request);
    GtkAlertDialog *dialog = gtk_alert_dialog_new("%s", title);
    gtk_alert_dialog_set_detail(dialog, detail != NULL ? detail : "");
    gtk_alert_dialog_set_modal(dialog, TRUE);
    const char *buttons[] = { positive, negative, NULL };
    gtk_alert_dialog_set_buttons(dialog, buttons);
    gtk_alert_dialog_set_default_button(dialog, 1);
    gtk_alert_dialog_set_cancel_button(dialog, 1);
    g_free(first);
    g_free(second);
    g_free(positive);
    g_free(negative);
    gtk_alert_dialog_choose(dialog, alert_parent(runtime->window), NULL, confirm_choose_done, request);
    control_renderer_use_pointing_hand_on_windows();
    g_object_unref(dialog);
    return promise;
}

typedef struct {
    ActionRuntime *runtime;
    JSObjectRef resolve;
    JSObjectRef reject;
} ColorRequest;

static void
color_request_clear(ColorRequest *request)
{
    if (request == NULL || request->runtime == NULL) return;
    ActionRuntime *runtime = request->runtime;
    if (request->resolve != NULL) {
        JSValueUnprotect(runtime->context, request->resolve);
    }
    if (request->reject != NULL) {
        JSValueUnprotect(runtime->context, request->reject);
    }
    request->resolve = NULL;
    request->reject = NULL;
    request->runtime = NULL;
    runtime->color_requests = g_slist_remove(runtime->color_requests, request);
}

static int
color_channel(double channel)
{
    int value = (int) (channel * 255.0 + 0.5);
    if (value < 0) return 0;
    if (value > 255) return 255;
    return value;
}

static void
read_pick_color(const char *text, GdkRGBA *color)
{
    unsigned int red = 0;
    unsigned int green = 0;
    unsigned int blue = 0;
    color->alpha = 1;
    if (text != NULL && strlen(text) == 7 && text[0] == '#' &&
        sscanf(text + 1, "%02x%02x%02x", &red, &green, &blue) == 3) {
        color->red = red / 255.0;
        color->green = green / 255.0;
        color->blue = blue / 255.0;
        return;
    }
    color->red = 0;
    color->green = 0;
    color->blue = 0;
}

static void
color_choose_done(GObject *source, GAsyncResult *result, gpointer user_data)
{
    ColorRequest *request = user_data;
    GError *error = NULL;
    GdkRGBA *rgba = gtk_color_dialog_choose_rgba_finish(
        GTK_COLOR_DIALOG(source), result, &error);
    if (request->runtime != NULL && request->resolve != NULL) {
        JSContextRef context = request->runtime->context;
        JSValueRef argument;
        JSValueRef exception = NULL;
        if (rgba != NULL) {
            char hex[8];
            JSStringRef string;
            g_snprintf(hex, sizeof hex, "#%02x%02x%02x",
                       color_channel(rgba->red),
                       color_channel(rgba->green),
                       color_channel(rgba->blue));
            string = JSStringCreateWithUTF8CString(hex);
            argument = JSValueMakeString(context, string);
            JSStringRelease(string);
            gdk_rgba_free(rgba);
        } else if (error == NULL ||
                   g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
            argument = JSValueMakeNull(context);
        } else {
            JSValueRef message_args[1];
            JSStringRef message = JSStringCreateWithUTF8CString(error->message);
            if (request->reject != NULL) {
                message_args[0] = JSValueMakeString(context, message);
                JSObjectCallAsFunction(context, request->reject, NULL, 1,
                                       message_args, &exception);
            }
            JSStringRelease(message);
            g_clear_error(&error);
            color_request_clear(request);
            g_free(request);
            return;
        }
        g_clear_error(&error);
        JSObjectCallAsFunction(context, request->resolve, NULL, 1, &argument, &exception);
    } else {
        gdk_rgba_free(rgba);
        g_clear_error(&error);
    }
    color_request_clear(request);
    g_free(request);
}

static void set_exception(JSContextRef context, JSValueRef *exception, const char *message);

static JSValueRef
api_pick_color(JSContextRef context,
               JSObjectRef function,
               JSObjectRef this_object,
               size_t argument_count,
               const JSValueRef arguments[],
               JSValueRef *exception)
{
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *text = NULL;
    GdkRGBA color;
    JSObjectRef resolve = NULL;
    JSObjectRef reject = NULL;
    JSObjectRef promise;
    ColorRequest *request;
    GtkColorDialog *dialog;
    (void) function;
    if (argument_count > 0 &&
        !JSValueIsUndefined(context, arguments[0]) &&
        !JSValueIsNull(context, arguments[0])) {
        if (!JSValueIsString(context, arguments[0])) {
            set_exception(context, exception, "pickColor requires a color.");
            return JSValueMakeUndefined(context);
        }
        text = js_string(context, arguments[0]);
    }
    promise = JSObjectMakeDeferredPromise(context, &resolve, &reject, exception);
    if (promise == NULL || resolve == NULL || reject == NULL || runtime == NULL) {
        g_free(text);
        return JSValueMakeUndefined(context);
    }
    read_pick_color(text, &color);
    g_free(text);
    request = g_new0(ColorRequest, 1);
    request->runtime = runtime;
    request->resolve = resolve;
    request->reject = reject;
    JSValueProtect(context, resolve);
    JSValueProtect(context, reject);
    runtime->color_requests = g_slist_prepend(runtime->color_requests, request);
    dialog = gtk_color_dialog_new();
    gtk_color_dialog_set_title(dialog, "Pick a Color");
    gtk_color_dialog_set_modal(dialog, TRUE);
    gtk_color_dialog_set_with_alpha(dialog, FALSE);
    gtk_color_dialog_choose_rgba(
        dialog, alert_parent(runtime->window), &color, NULL, color_choose_done, request);
    control_renderer_use_pointing_hand_on_windows();
    g_object_unref(dialog);
    return promise;
}

static void set_exception(JSContextRef context, JSValueRef *exception, const char *message);
static void call_ready_handler(ActionRuntime *runtime, JSObjectRef handler);

static JSValueRef
api_on_ready(JSContextRef context,
             JSObjectRef function,
             JSObjectRef this_object,
             size_t argument_count,
             const JSValueRef arguments[],
             JSValueRef *exception)
{
    (void) function;
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    if (runtime == NULL || argument_count < 1 ||
        !JSValueIsObject(context, arguments[0])) {
        set_exception(context, exception, "onReady requires a function.");
        return JSValueMakeUndefined(context);
    }
    JSObjectRef handler = JSValueToObject(context, arguments[0], exception);
    if (handler == NULL || !JSObjectIsFunction(context, handler)) {
        set_exception(context, exception, "onReady requires a function.");
        return JSValueMakeUndefined(context);
    }
    if (runtime->ready_notified) {
        call_ready_handler(runtime, handler);
        return JSValueMakeUndefined(context);
    }
    JSValueProtect(context, handler);
    g_ptr_array_add(runtime->ready_handlers, handler);
    return JSValueMakeUndefined(context);
}

static void apply_server_busy(ActionRuntime *runtime);

static gboolean
apply_server_busy_idle(gpointer data)
{
    ActionRuntime *runtime = data;
    runtime->busy_idle = 0;
    apply_server_busy(runtime);
    return G_SOURCE_REMOVE;
}

static void
set_busy_content_sensitive(GtkWidget *cover, gboolean sensitive)
{
    GtkWidget *overlay = gtk_widget_get_parent(cover);
    if (!GTK_IS_OVERLAY(overlay)) return;
    GtkWidget *content = gtk_overlay_get_child(GTK_OVERLAY(overlay));
    if (content == NULL) return;
    if (sensitive) {
        for (GtkWidget *child = gtk_widget_get_first_child(overlay);
             child != NULL;
             child = gtk_widget_get_next_sibling(child)) {
            if (child == content || child == cover) continue;
            if (gtk_widget_get_visible(child)) return;
        }
    }
    gtk_widget_set_sensitive(content, sensitive);
}

static void
apply_server_busy(ActionRuntime *runtime)
{
    if (runtime == NULL || runtime->window == NULL) return;
    GtkWidget *child = gtk_window_get_child(runtime->window);
    if (child == NULL) return;
    if (runtime->busy_cover == NULL) {
        GtkWidget *overlay_widget;
        if (GTK_IS_OVERLAY(child)) {
            overlay_widget = child;
        } else {
            overlay_widget = gtk_overlay_new();
            g_object_ref(child);
            gtk_window_set_child(runtime->window, NULL);
            gtk_overlay_set_child(GTK_OVERLAY(overlay_widget), child);
            g_object_unref(child);
            gtk_window_set_child(runtime->window, overlay_widget);
        }
        GtkWidget *cover = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_set_hexpand(cover, TRUE);
        gtk_widget_set_vexpand(cover, TRUE);
        gtk_widget_set_halign(cover, GTK_ALIGN_FILL);
        gtk_widget_set_valign(cover, GTK_ALIGN_FILL);
        gtk_widget_set_can_target(cover, TRUE);
        gtk_widget_set_focusable(cover, TRUE);
        GtkWidget *label = gtk_label_new("");
        gtk_label_set_wrap(GTK_LABEL(label), TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_justify(GTK_LABEL(label), GTK_JUSTIFY_CENTER);
        gtk_widget_set_halign(label, GTK_ALIGN_FILL);
        gtk_widget_set_valign(label, GTK_ALIGN_FILL);
        gtk_widget_set_hexpand(label, TRUE);
        gtk_widget_set_vexpand(label, TRUE);
        gtk_label_set_xalign(GTK_LABEL(label), 0.5f);
        gtk_label_set_yalign(GTK_LABEL(label), 0.5f);
        gtk_widget_set_margin_start(label, 32);
        gtk_widget_set_margin_end(label, 32);
        gtk_box_append(GTK_BOX(cover), label);
        control_renderer_style_tree(cover, "#0c121e", "#ffffff");
        PangoAttrList *attributes = pango_attr_list_new();
        pango_attr_list_insert(attributes, pango_attr_scale_new(1.4));
        gtk_label_set_attributes(GTK_LABEL(label), attributes);
        pango_attr_list_unref(attributes);
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay_widget), cover);
        gtk_widget_set_visible(cover, FALSE);
        runtime->busy_cover = cover;
        runtime->busy_label = label;
    }
    if (runtime->busy_message != NULL && runtime->busy_message[0] != '\0') {
        gtk_label_set_text(GTK_LABEL(runtime->busy_label), runtime->busy_message);
        gtk_widget_set_visible(runtime->busy_cover, TRUE);
        set_busy_content_sensitive(runtime->busy_cover, FALSE);
        gtk_widget_grab_focus(runtime->busy_cover);
    } else {
        gtk_widget_set_visible(runtime->busy_cover, FALSE);
        set_busy_content_sensitive(runtime->busy_cover, TRUE);
    }
}

static JSValueRef
api_set_busy(JSContextRef context,
             JSObjectRef function,
             JSObjectRef this_object,
             size_t argument_count,
             const JSValueRef arguments[],
             JSValueRef *exception)
{
    (void) function;
    (void) exception;
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    if (runtime == NULL) return JSValueMakeUndefined(context);
    char *message = argument_count > 0 ? js_string(context, arguments[0]) : g_strdup("");
    g_free(runtime->busy_message);
    if (message != NULL && message[0] != '\0') {
        runtime->busy_message = message;
    } else {
        g_free(message);
        runtime->busy_message = NULL;
    }
    apply_server_busy(runtime);
    if (runtime->busy_cover == NULL && runtime->busy_message != NULL && runtime->busy_idle == 0) {
        runtime->busy_idle = g_idle_add(apply_server_busy_idle, runtime);
    }
    return JSValueMakeUndefined(context);
}

static JSValueRef
api_on_key(JSContextRef context,
           JSObjectRef function,
           JSObjectRef this_object,
           size_t argument_count,
           const JSValueRef arguments[],
           JSValueRef *exception)
{
    ActionRuntime *runtime;
    JSObjectRef handler;
    (void) function;
    runtime = JSObjectGetPrivate(this_object);
    if (runtime == NULL || runtime->key_handlers == NULL || argument_count < 1 ||
        !JSValueIsObject(context, arguments[0])) {
        set_exception(context, exception, "onKey requires a function.");
        return JSValueMakeUndefined(context);
    }
    handler = JSValueToObject(context, arguments[0], exception);
    if (handler == NULL || !JSObjectIsFunction(context, handler)) {
        if (exception == NULL || *exception == NULL) {
            set_exception(context, exception, "onKey requires a function.");
        }
        return JSValueMakeUndefined(context);
    }
    JSValueProtect(context, handler);
    g_ptr_array_add(runtime->key_handlers, handler);
    return JSValueMakeUndefined(context);
}

#if MARINO_CAP_SOUND
static JSValueRef
sound_play(JSContextRef context,
           JSObjectRef function,
           JSObjectRef this_object,
           size_t argument_count,
           const JSValueRef arguments[],
           JSValueRef *exception)
{
    char *name;
    GError *error = NULL;
    (void) function;
    (void) this_object;
    if (argument_count < 1 || JSValueIsUndefined(context, arguments[0])) {
        set_exception(context, exception, "sound.play requires a sound name.");
        return JSValueMakeUndefined(context);
    }
    name = js_string(context, arguments[0]);
    if (!marino_sound_play(name, &error)) {
        set_exception(context, exception,
                      error != NULL ? error->message : "Unknown sound.");
    }
    g_clear_error(&error);
    g_free(name);
    return JSValueMakeUndefined(context);
}

static JSValueRef
sound_stop(JSContextRef context,
           JSObjectRef function,
           JSObjectRef this_object,
           size_t argument_count,
           const JSValueRef arguments[],
           JSValueRef *exception)
{
    (void) context;
    (void) function;
    (void) this_object;
    (void) argument_count;
    (void) arguments;
    (void) exception;
    marino_sound_stop();
    return JSValueMakeUndefined(context);
}
#endif

static JSValueRef
api_log(JSContextRef context,
        JSObjectRef function,
        JSObjectRef this_object,
        size_t argument_count,
        const JSValueRef arguments[],
        JSValueRef *exception)
{
    char *text;
    char *cursor;
    (void) function;
    (void) this_object;
    (void) exception;
    if (argument_count < 1 || JSValueIsUndefined(context, arguments[0])) {
        g_message("%s", "");
        return JSValueMakeUndefined(context);
    }
    text = js_string(context, arguments[0]);
    if (text == NULL) text = g_strdup("");
    for (cursor = text; *cursor != '\0'; cursor++) {
        if (*cursor == '\n' || *cursor == '\r') *cursor = ' ';
    }
    g_message("%s", text);
    g_free(text);
    return JSValueMakeUndefined(context);
}

static JSStaticFunction api_functions[] = {
    { "platform", api_platform, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "log", api_log, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "messageBox", api_message_box, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "quit", api_quit, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "confirm", api_confirm, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "pickColor", api_pick_color, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setBusy", api_set_busy, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "onReady", api_on_ready, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "onKey", api_on_key, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setInterval", api_set_interval, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "clearInterval", api_clear_interval, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

static JSStaticFunction clipboard_functions[] = {
    { "write", clipboard_write, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "read", clipboard_read, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

#if MARINO_CAP_SOUND
static JSStaticFunction sound_functions[] = {
    { "play", sound_play, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "stop", sound_stop, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};
#endif

#if MARINO_CAP_NET
static JSValueRef
net_host(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
         size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    (void) this_object;
    (void) argument_count;
    (void) arguments;
    (void) exception;
    return JSValueMakeUndefined(context);
}

static JSValueRef
net_join(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
         size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    (void) this_object;
    (void) argument_count;
    (void) arguments;
    (void) exception;
    return JSValueMakeUndefined(context);
}

static JSValueRef
net_send(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
         size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    char *text;
    GError *error = NULL;
    (void) function;
    (void) this_object;
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, "Net message must be a string.");
        return JSValueMakeUndefined(context);
    }
    text = js_string(context, arguments[0]);
    if (!marino_net_send(text, &error)) {
        set_exception(context, exception, error != NULL ? error->message : "Net message exceeds 64 KB.");
    }
    g_clear_error(&error);
    g_free(text);
    return JSValueMakeUndefined(context);
}

static JSValueRef
net_on_message(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
               size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    (void) this_object;
    (void) argument_count;
    (void) arguments;
    (void) exception;
    return JSValueMakeUndefined(context);
}

static JSValueRef
net_on_close(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    (void) this_object;
    (void) argument_count;
    (void) arguments;
    (void) exception;
    return JSValueMakeUndefined(context);
}

static JSStaticFunction net_functions[] = {
    { "host", net_host, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "join", net_join, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "send", net_send, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "onMessage", net_on_message, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "onClose", net_on_close, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};
#endif

static JSValueRef dom_set_visible(JSContextRef, JSObjectRef, JSObjectRef, size_t,
                                  const JSValueRef[], JSValueRef *);
static JSValueRef dom_suspend_layout(JSContextRef, JSObjectRef, JSObjectRef, size_t,
                                     const JSValueRef[], JSValueRef *);
static JSValueRef dom_resume_layout(JSContextRef, JSObjectRef, JSObjectRef, size_t,
                                    const JSValueRef[], JSValueRef *);

static JSStaticFunction dom_functions[] = {
    { "getText", dom_get_text, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setText", dom_set_text, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setImage", dom_set_image, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setIcon", dom_set_icon, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setWireframe", dom_set_wireframe, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setBackground", dom_set_background, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setForeground", dom_set_foreground, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setVisible", dom_set_visible, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "suspendLayout", dom_suspend_layout, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "resumeLayout", dom_resume_layout, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "getValue", dom_get_value, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setValue", dom_set_value, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "reviseText", dom_revise_text, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "getChecked", dom_get_checked, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setChecked", dom_set_checked, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "getSecure", dom_get_secure, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setSecure", dom_set_secure, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setStatus", dom_set_status, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setTitle", dom_set_title, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setScriptIndent", dom_set_script_indent, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setHighlight", dom_set_highlight, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setMenuChoice", dom_set_menu_choice, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setMenuEnabled", dom_set_menu_enabled, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "addPanel", dom_add_panel, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "removePanel", dom_remove_panel, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setOptions", dom_set_options, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "getSelectedIndex", dom_get_selected_index, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setSelectedIndex", dom_set_selected_index, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "focused", dom_focused, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "getSelection", dom_get_selection, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setSelection", dom_set_selection, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "selectionRange", dom_selection_range, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "editorPage", dom_editor_page, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setViKeys", dom_set_vi_keys, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setPlainKeys", dom_set_plain_keys, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setDropMark", dom_set_drop_mark, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setDragSource", dom_set_drag_source, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setContextMenu", dom_set_context_menu, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

static char *
js_string(JSContextRef context, JSValueRef value)
{
    JSStringRef string = JSValueToStringCopy(context, value, NULL);
    if (string == NULL) {
        return g_strdup("");
    }
    size_t size = JSStringGetMaximumUTF8CStringSize(string);
    char *result = g_malloc(size);
    JSStringGetUTF8CString(string, result, size);
    JSStringRelease(string);
    return result;
}

static void
set_exception(JSContextRef context, JSValueRef *exception, const char *message)
{
    if (exception != NULL) {
        JSStringRef string = JSStringCreateWithUTF8CString(message);
        *exception = JSValueMakeString(context, string);
        JSStringRelease(string);
    }
}

static JSValueRef
settle_promise(JSContextRef context, JSValueRef result, const char *reject_message,
               JSValueRef *exception)
{
    JSObjectRef resolve = NULL;
    JSObjectRef reject = NULL;
    JSObjectRef promise = JSObjectMakeDeferredPromise(context, &resolve, &reject, exception);
    JSValueRef argument;
    if (promise == NULL || resolve == NULL || reject == NULL) {
        return JSValueMakeUndefined(context);
    }
    if (reject_message != NULL) {
        JSStringRef message = JSStringCreateWithUTF8CString(reject_message);
        argument = JSValueMakeString(context, message);
        JSStringRelease(message);
        JSObjectCallAsFunction(context, reject, NULL, 1, &argument, NULL);
    } else {
        argument = result != NULL ? result : JSValueMakeUndefined(context);
        JSObjectCallAsFunction(context, resolve, NULL, 1, &argument, NULL);
    }
    return promise;
}

typedef struct {
    ActionRuntime *runtime;
    JSObjectRef resolve;
    JSObjectRef reject;
    GCancellable *cancellable;
} ClipboardRequest;

static void
clipboard_request_detach(ClipboardRequest *request)
{
    ActionRuntime *runtime;
    if (request == NULL || request->runtime == NULL) return;
    runtime = request->runtime;
    if (request->resolve != NULL) {
        JSValueUnprotect(runtime->context, request->resolve);
        request->resolve = NULL;
    }
    if (request->reject != NULL) {
        JSValueUnprotect(runtime->context, request->reject);
        request->reject = NULL;
    }
    runtime->clipboard_requests = g_slist_remove(runtime->clipboard_requests, request);
    request->runtime = NULL;
}

static void
clipboard_request_finish(ClipboardRequest *request)
{
    GCancellable *cancellable;
    if (request == NULL) return;
    clipboard_request_detach(request);
    cancellable = request->cancellable;
    request->cancellable = NULL;
    if (cancellable != NULL) g_object_unref(cancellable);
    g_free(request);
}

static void
drop_clipboard_requests(ActionRuntime *runtime)
{
    while (runtime->clipboard_requests != NULL) {
        ClipboardRequest *request = runtime->clipboard_requests->data;
        GCancellable *cancellable = request->cancellable;
        request->cancellable = NULL;
        clipboard_request_detach(request);
        if (cancellable != NULL) {
            g_cancellable_cancel(cancellable);
            g_object_unref(cancellable);
        }
    }
}

static void
clipboard_read_done(GObject *source, GAsyncResult *result, gpointer user_data)
{
    ClipboardRequest *request = user_data;
    GError *error = NULL;
    char *text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(source), result, &error);
    if (request->runtime != NULL) {
        JSContextRef context = request->runtime->context;
        JSValueRef argument;
        JSValueRef exception = NULL;
        gboolean no_text = text == NULL &&
            (error == NULL ||
             g_error_matches(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND) ||
             g_error_matches(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED));
        if (text == NULL && !no_text) {
            JSStringRef message = JSStringCreateWithUTF8CString("clipboard.read failed.");
            argument = JSValueMakeString(context, message);
            JSStringRelease(message);
            if (request->reject != NULL) {
                JSObjectCallAsFunction(context, request->reject, NULL, 1, &argument, &exception);
            }
        } else {
            JSStringRef message = JSStringCreateWithUTF8CString(text != NULL ? text : "");
            argument = JSValueMakeString(context, message);
            JSStringRelease(message);
            if (request->resolve != NULL) {
                JSObjectCallAsFunction(context, request->resolve, NULL, 1, &argument, &exception);
            }
        }
    }
    g_free(text);
    g_clear_error(&error);
    clipboard_request_finish(request);
}

static JSValueRef
clipboard_write(JSContextRef context,
                JSObjectRef function,
                JSObjectRef this_object,
                size_t argument_count,
                const JSValueRef arguments[],
                JSValueRef *exception)
{
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *text;
    GdkClipboard *clipboard;
    (void) function;
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        return settle_promise(context, NULL, "clipboard.write requires a string.", exception);
    }
    text = js_string(context, arguments[0]);
    if (runtime == NULL || runtime->window == NULL) {
        g_free(text);
        return settle_promise(context, NULL, "clipboard.write is unavailable.", exception);
    }
    clipboard = gtk_widget_get_clipboard(GTK_WIDGET(runtime->window));
    if (clipboard == NULL) {
        g_free(text);
        return settle_promise(context, NULL, "clipboard.write is unavailable.", exception);
    }
    gdk_clipboard_set_text(clipboard, text);
    g_free(text);
    return settle_promise(context, NULL, NULL, exception);
}

static JSValueRef
clipboard_read(JSContextRef context,
               JSObjectRef function,
               JSObjectRef this_object,
               size_t argument_count,
               const JSValueRef arguments[],
               JSValueRef *exception)
{
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    GdkClipboard *clipboard;
    JSObjectRef resolve = NULL;
    JSObjectRef reject = NULL;
    JSObjectRef promise;
    ClipboardRequest *request;
    (void) function;
    (void) argument_count;
    (void) arguments;
    if (runtime == NULL || runtime->window == NULL) {
        return settle_promise(context, NULL, "clipboard.read is unavailable.", exception);
    }
    clipboard = gtk_widget_get_clipboard(GTK_WIDGET(runtime->window));
    if (clipboard == NULL) {
        return settle_promise(context, NULL, "clipboard.read is unavailable.", exception);
    }
    promise = JSObjectMakeDeferredPromise(context, &resolve, &reject, exception);
    if (promise == NULL || resolve == NULL || reject == NULL) {
        return JSValueMakeUndefined(context);
    }
    request = g_new0(ClipboardRequest, 1);
    request->runtime = runtime;
    request->resolve = resolve;
    request->reject = reject;
    request->cancellable = g_cancellable_new();
    JSValueProtect(context, resolve);
    JSValueProtect(context, reject);
    runtime->clipboard_requests = g_slist_prepend(runtime->clipboard_requests, request);
    gdk_clipboard_read_text_async(clipboard, request->cancellable,
                                  clipboard_read_done, request);
    return promise;
}

typedef struct {
    ActionRuntime *runtime;
    JSObjectRef handler;
    guint source;
    guint id;
    gboolean firing;
    gboolean dead;
} MarinoInterval;

static void
report_script_exception(ActionRuntime *runtime, JSValueRef exception)
{
    char *message;
    char *status;
    if (runtime == NULL || exception == NULL) return;
    message = js_string(runtime->context, exception);
    status = g_strdup_printf("JavaScript action failed: %s", message);
    control_renderer_set_status(runtime->status, status);
    if (runtime->status == NULL) {
        show_message_box(runtime->window, "Script", status);
    }
    g_free(status);
    g_free(message);
}

static void
interval_release(MarinoInterval *timer, gboolean remove_source)
{
    if (timer == NULL) return;
    if (remove_source && timer->source != 0) {
        guint source = timer->source;
        timer->source = 0;
        g_source_remove(source);
    } else {
        timer->source = 0;
    }
    if (timer->handler != NULL && timer->runtime != NULL && timer->runtime->context != NULL) {
        JSValueUnprotect(timer->runtime->context, timer->handler);
        timer->handler = NULL;
    }
}

static gboolean
interval_fired(gpointer data)
{
    MarinoInterval *timer = data;
    ActionRuntime *runtime = timer->runtime;
    JSValueRef exception = NULL;
    timer->firing = TRUE;
    JSObjectCallAsFunction(runtime->context, timer->handler, NULL, 0, NULL, &exception);
    if (exception != NULL) report_script_exception(runtime, exception);
    timer->firing = FALSE;
    if (timer->dead) {
        g_free(timer);
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static void
interval_clear(ActionRuntime *runtime, guint id)
{
    MarinoInterval *timer;
    if (runtime == NULL || runtime->intervals == NULL || id == 0) return;
    timer = g_hash_table_lookup(runtime->intervals, GUINT_TO_POINTER(id));
    if (timer == NULL) return;
    g_hash_table_steal(runtime->intervals, GUINT_TO_POINTER(id));
    interval_release(timer, !timer->firing);
    if (timer->firing) timer->dead = TRUE;
    else g_free(timer);
}

static void
interval_clear_all(ActionRuntime *runtime)
{
    GHashTableIter iter;
    gpointer value;
    if (runtime == NULL || runtime->intervals == NULL) return;
    g_hash_table_iter_init(&iter, runtime->intervals);
    while (g_hash_table_iter_next(&iter, NULL, &value)) {
        MarinoInterval *timer = value;
        interval_release(timer, TRUE);
        g_free(timer);
    }
    g_hash_table_steal_all(runtime->intervals);
    g_hash_table_unref(runtime->intervals);
    runtime->intervals = NULL;
}

static gboolean
js_whole_number(JSContextRef context, JSValueRef value, double *number)
{
    double raw;
    if (value == NULL || !JSValueIsNumber(context, value)) return FALSE;
    raw = JSValueToNumber(context, value, NULL);
    if (raw != raw || raw < 0 || raw > (double) G_MAXUINT || raw != (double) (guint) raw) {
        return FALSE;
    }
    *number = raw;
    return TRUE;
}

static JSValueRef
api_set_interval(JSContextRef context,
                 JSObjectRef function,
                 JSObjectRef this_object,
                 size_t argument_count,
                 const JSValueRef arguments[],
                 JSValueRef *exception)
{
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    JSObjectRef handler;
    double milliseconds = 0;
    MarinoInterval *timer;
    guint id;
    (void) function;
    if (runtime == NULL || runtime->intervals == NULL || argument_count < 1 ||
        !JSValueIsObject(context, arguments[0])) {
        set_exception(context, exception, "setInterval requires a function.");
        return JSValueMakeUndefined(context);
    }
    handler = JSValueToObject(context, arguments[0], exception);
    if (handler == NULL || !JSObjectIsFunction(context, handler)) {
        if (exception == NULL || *exception == NULL) {
            set_exception(context, exception, "setInterval requires a function.");
        }
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 2 || !js_whole_number(context, arguments[1], &milliseconds) ||
        milliseconds < 100.0) {
        set_exception(context, exception,
                      "setInterval requires a millisecond count of 100 or more.");
        return JSValueMakeUndefined(context);
    }
    if (runtime->next_interval == 0) runtime->next_interval = 1;
    id = runtime->next_interval++;
    if (runtime->next_interval == 0) runtime->next_interval = 1;
    timer = g_new0(MarinoInterval, 1);
    timer->runtime = runtime;
    timer->handler = handler;
    timer->id = id;
    JSValueProtect(context, handler);
    timer->source = g_timeout_add((guint) milliseconds, interval_fired, timer);
    g_hash_table_insert(runtime->intervals, GUINT_TO_POINTER(id), timer);
    return JSValueMakeNumber(context, (double) id);
}

static JSValueRef
api_clear_interval(JSContextRef context,
                   JSObjectRef function,
                   JSObjectRef this_object,
                   size_t argument_count,
                   const JSValueRef arguments[],
                   JSValueRef *exception)
{
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    double id = 0;
    (void) function;
    (void) exception;
    if (runtime == NULL || argument_count < 1 ||
        !js_whole_number(context, arguments[0], &id)) {
        return JSValueMakeUndefined(context);
    }
    interval_clear(runtime, (guint) id);
    return JSValueMakeUndefined(context);
}

static GtkWidget *
get_element(ActionRuntime *runtime, const char *id)
{
    GtkWidget *widget = g_hash_table_lookup(runtime->elements, id);
    return widget;
}

/* The nearest rendered control that contains the keyboard focus, or "". */
static char *
focused_control_id(ActionRuntime *runtime)
{
    GtkWidget *widget;
    if (runtime == NULL || runtime->window == NULL) {
        return g_strdup("");
    }
    widget = gtk_window_get_focus(runtime->window);
    while (widget != NULL) {
        const char *id = g_object_get_data(G_OBJECT(widget), "marino-control-id");
        if (id != NULL && get_element(runtime, id) == widget) {
            return g_strdup(id);
        }
        widget = gtk_widget_get_parent(widget);
    }
    return g_strdup("");
}

static GtkWidget *
find_widget(GtkWidget *root, GType type)
{
    if (G_TYPE_CHECK_INSTANCE_TYPE(root, type)) {
        return root;
    }
    for (GtkWidget *child = gtk_widget_get_first_child(root);
         child != NULL;
         child = gtk_widget_get_next_sibling(child)) {
        GtkWidget *found = find_widget(child, type);
        if (found != NULL) {
            return found;
        }
    }
    return NULL;
}

static const char *
control_type(ActionRuntime *runtime, const char *id)
{
    JsonObject *spec = json_object_get_object_member(runtime->controls, id);
    return json_object_get_string_member(spec, "type");
}

static const char *
get_text(ActionRuntime *runtime, const char *id)
{
    GtkWidget *widget = get_element(runtime, id);
    const char *type = control_type(runtime, id);
    if (g_str_equal(type, "label")) {
        return gtk_label_get_text(GTK_LABEL(widget));
    }
    if (g_str_equal(type, "button")) {
        return gtk_button_get_label(GTK_BUTTON(widget));
    }
    if (g_str_equal(type, "checkbox")) {
        return gtk_check_button_get_label(GTK_CHECK_BUTTON(widget));
    }
    if (g_str_equal(type, "radioGroup") || g_str_equal(type, "scrollPanel") ||
        g_str_equal(type, "panel")) {
        GtkWidget *caption = gtk_widget_get_first_child(widget);
        return GTK_IS_LABEL(caption) ? gtk_label_get_text(GTK_LABEL(caption)) : "";
    }
    GtkWidget *caption = find_widget(widget, GTK_TYPE_LABEL);
    return caption == NULL ? "" : gtk_label_get_text(GTK_LABEL(caption));
}

static void
set_text(ActionRuntime *runtime, const char *id, const char *text)
{
    GtkWidget *widget = get_element(runtime, id);
    const char *type = control_type(runtime, id);
    if (g_str_equal(type, "label")) {
        gtk_label_set_text(GTK_LABEL(widget), text);
    } else if (g_str_equal(type, "button")) {
        if (gtk_button_get_icon_name(GTK_BUTTON(widget)) != NULL) {
            gtk_widget_set_tooltip_text(widget, text);
            gtk_accessible_update_property(
                GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_LABEL, text, -1);
        } else {
            gtk_button_set_label(GTK_BUTTON(widget), text);
        }
    } else if (g_str_equal(type, "checkbox")) {
        gtk_check_button_set_label(GTK_CHECK_BUTTON(widget), text);
    } else {
        GtkWidget *caption = find_widget(widget, GTK_TYPE_LABEL);
        if (caption == NULL) {
            g_warning("Control '%s' does not expose writable text", id);
            return;
        }
        gtk_label_set_text(GTK_LABEL(caption), text);
    }
}

static char *
get_value(ActionRuntime *runtime, const char *id)
{
    GtkWidget *root = get_element(runtime, id);
    const char *type = control_type(runtime, id);
    GtkWidget *widget;
    if (g_str_equal(type, "textField")) {
        widget = find_widget(root, GTK_TYPE_ENTRY);
        return widget == NULL ? NULL : g_strdup(gtk_editable_get_text(GTK_EDITABLE(widget)));
    }
    if (g_str_equal(type, "textArea")) {
        widget = find_widget(root, GTK_TYPE_TEXT_VIEW);
        if (widget == NULL) return NULL;
        GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(widget));
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_bounds(buffer, &start, &end);
        return gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    }
    if (g_str_equal(type, "comboBox")) {
        widget = find_widget(root, GTK_TYPE_DROP_DOWN);
        if (widget == NULL) return NULL;
        guint index = gtk_drop_down_get_selected(GTK_DROP_DOWN(widget));
        JsonArray *options = json_object_get_array_member(
            json_object_get_object_member(runtime->controls, id), "options");
        return index >= json_array_get_length(options)
            ? NULL
            : g_strdup(json_node_get_string(json_array_get_element(options, index)));
    }
    if (g_str_equal(type, "list")) {
        widget = find_widget(root, GTK_TYPE_LIST_BOX);
        if (widget == NULL) return NULL;
        GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(widget));
        if (row == NULL) return NULL;
        GtkWidget *label = gtk_list_box_row_get_child(row);
        return g_strdup(gtk_label_get_text(GTK_LABEL(label)));
    }
    if (g_str_equal(type, "slider")) {
        widget = find_widget(root, GTK_TYPE_SCALE);
        if (widget == NULL) return NULL;
        return g_strdup_printf("%d", (int) gtk_range_get_value(GTK_RANGE(widget)));
    }
    if (g_str_equal(type, "radioGroup")) {
        widget = find_widget(root, GTK_TYPE_CHECK_BUTTON);
        while (widget != NULL) {
            if (gtk_check_button_get_active(GTK_CHECK_BUTTON(widget))) {
                return g_strdup(gtk_check_button_get_label(GTK_CHECK_BUTTON(widget)));
            }
            GtkWidget *next = gtk_widget_get_next_sibling(widget);
            widget = next != NULL && GTK_IS_CHECK_BUTTON(next) ? next : NULL;
        }
    }
    return NULL;
}

static gboolean
scroll_text_view_end(gpointer data)
{
    GtkTextView *view = data;
    GtkTextIter end;
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(view);
    g_object_set_data(G_OBJECT(view), "marino-scroll-pending", NULL);
    gtk_text_buffer_get_end_iter(buffer, &end);
    gtk_text_view_scroll_to_iter(view, &end, 0.0, TRUE, 0.0, 1.0);
    g_object_unref(view);
    return G_SOURCE_REMOVE;
}

static void
follow_text_view_end(ActionRuntime *runtime, const char *id, GtkWidget *widget)
{
    JsonObject *spec = json_object_get_object_member(runtime->controls, id);
    if (spec == NULL || !json_object_has_member(spec, "followEnd") ||
        !json_object_get_boolean_member(spec, "followEnd")) {
        return;
    }
    if (g_object_get_data(G_OBJECT(widget), "marino-scroll-pending") != NULL) {
        return;
    }
    g_object_set_data(G_OBJECT(widget), "marino-scroll-pending", GINT_TO_POINTER(1));
    g_object_ref(widget);
    g_idle_add(scroll_text_view_end, widget);
}

typedef struct {
    double value;
    double last_upper;
    int stable;
    int tries;
} TextViewScroll;

static gboolean
restore_text_view_scroll(gpointer data)
{
    GtkWidget *widget = data;
    TextViewScroll *keep = g_object_get_data(G_OBJECT(widget), "marino-keep-scroll");
    GtkAdjustment *vadj;
    double upper;
    double page;
    double max_value;
    double target;
    if (!GTK_IS_TEXT_VIEW(widget) || keep == NULL) {
        g_object_unref(widget);
        return G_SOURCE_REMOVE;
    }
    vadj = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(widget));
    if (vadj == NULL) {
        g_object_set_data(G_OBJECT(widget), "marino-keep-scroll", NULL);
        g_object_unref(widget);
        return G_SOURCE_REMOVE;
    }
    upper = gtk_adjustment_get_upper(vadj);
    page = gtk_adjustment_get_page_size(vadj);
    max_value = upper - page;
    if (max_value < 0) max_value = 0;
    keep->tries++;
    if (upper != keep->last_upper) {
        keep->last_upper = upper;
        keep->stable = 0;
        if (keep->tries < 30) return G_SOURCE_CONTINUE;
    } else {
        keep->stable++;
    }
    if (keep->stable < 2 && keep->tries < 30) return G_SOURCE_CONTINUE;
    target = keep->value;
    if (target > max_value) target = max_value;
    if (target < 0) target = 0;
    if (gtk_adjustment_get_value(vadj) != target) {
        gtk_adjustment_set_value(vadj, target);
    }
    g_object_set_data(G_OBJECT(widget), "marino-keep-scroll", NULL);
    g_object_unref(widget);
    return G_SOURCE_REMOVE;
}

/* GtkTextView anchors the viewport to the first visible line. Replacing the
 * whole buffer drops that line to offset 0, so the view jumps to the top.
 * Patching only the changed span leaves the anchor alone. When the edit
 * covers it, put the previous scroll back once the new height has settled.
 * Setting the adjustment sooner clamps it, because the upper bound is still
 * just the page. */
static void
revise_text_view(GtkTextView *view, const char *next)
{
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(view);
    GtkTextIter bounds_start;
    GtkTextIter bounds_end;
    GtkTextIter insert_iter;
    GtkTextIter bound_iter;
    GtkTextIter top_iter;
    GtkAdjustment *vadj;
    TextViewScroll *keep;
    char *current;
    const char *prefix;
    const char *inserted;
    const char *current_end;
    const char *next_end;
    const char *current_tail;
    const char *next_tail;
    int line_top = 0;
    int scroll_y;
    int top_offset;
    int insert_offset;
    int bound_offset;
    glong prefix_chars;
    glong remove_end_chars;
    gboolean anchor_covered;
    gtk_text_buffer_get_bounds(buffer, &bounds_start, &bounds_end);
    current = gtk_text_buffer_get_text(buffer, &bounds_start, &bounds_end, FALSE);
    if (g_strcmp0(current, next) == 0) {
        g_free(current);
        return;
    }
    prefix = current;
    inserted = next;
    while (*prefix != '\0' && *prefix == *inserted) {
        prefix++;
        inserted++;
    }
    while (prefix > current && ((unsigned char) *prefix & 0xC0) == 0x80) {
        prefix--;
        inserted--;
    }
    current_end = current + strlen(current);
    next_end = next + strlen(next);
    current_tail = current_end;
    next_tail = next_end;
    while (current_tail > prefix && next_tail > inserted && current_tail[-1] == next_tail[-1]) {
        current_tail--;
        next_tail--;
    }
    while (current_tail < current_end && ((unsigned char) *current_tail & 0xC0) == 0x80) {
        current_tail++;
        next_tail++;
    }
    vadj = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view));
    scroll_y = vadj != NULL ? (int) gtk_adjustment_get_value(vadj) : 0;
    gtk_text_view_get_line_at_y(view, &top_iter, scroll_y, &line_top);
    top_offset = gtk_text_iter_get_offset(&top_iter);
    gtk_text_buffer_get_iter_at_mark(buffer, &insert_iter, gtk_text_buffer_get_insert(buffer));
    gtk_text_buffer_get_iter_at_mark(
        buffer, &bound_iter, gtk_text_buffer_get_selection_bound(buffer));
    insert_offset = gtk_text_iter_get_offset(&insert_iter);
    bound_offset = gtk_text_iter_get_offset(&bound_iter);
    prefix_chars = g_utf8_strlen(current, (gssize) (prefix - current));
    remove_end_chars = g_utf8_strlen(current, (gssize) (current_tail - current));
    anchor_covered = prefix_chars < top_offset && remove_end_chars > top_offset;
    gtk_text_buffer_begin_irreversible_action(buffer);
    if (current_tail > prefix) {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_iter_at_offset(buffer, &start, (int) prefix_chars);
        gtk_text_buffer_get_iter_at_offset(buffer, &end, (int) remove_end_chars);
        gtk_text_buffer_delete(buffer, &start, &end);
    }
    if (next_tail > inserted) {
        GtkTextIter start;
        gtk_text_buffer_get_iter_at_offset(buffer, &start, (int) prefix_chars);
        gtk_text_buffer_insert(buffer, &start, inserted, (int) (next_tail - inserted));
    }
    gtk_text_buffer_end_irreversible_action(buffer);
    {
        int length = gtk_text_buffer_get_char_count(buffer);
        if (insert_offset > length) insert_offset = length;
        if (insert_offset < 0) insert_offset = 0;
        if (bound_offset > length) bound_offset = length;
        if (bound_offset < 0) bound_offset = 0;
        gtk_text_buffer_get_iter_at_offset(buffer, &insert_iter, insert_offset);
        gtk_text_buffer_get_iter_at_offset(buffer, &bound_iter, bound_offset);
        gtk_text_buffer_select_range(buffer, &insert_iter, &bound_iter);
    }
    if (anchor_covered && vadj != NULL) {
        keep = g_object_get_data(G_OBJECT(view), "marino-keep-scroll");
        if (keep == NULL) {
            keep = g_new0(TextViewScroll, 1);
            keep->last_upper = -1;
            g_object_set_data_full(G_OBJECT(view), "marino-keep-scroll", keep, g_free);
            g_object_ref(view);
            g_idle_add(restore_text_view_scroll, view);
        }
        keep->value = scroll_y;
        keep->last_upper = -1;
        keep->stable = 0;
        keep->tries = 0;
    }
    g_free(current);
}

/* JavaScript indexes count UTF-16 code units. GTK counts Unicode scalars. */
static int
utf16_units_to_chars(const char *utf8, int units)
{
    const char *cursor = utf8;
    int seen = 0;
    int chars = 0;
    if (utf8 == NULL || units <= 0) return 0;
    while (*cursor != '\0' && seen < units) {
        gunichar ch = g_utf8_get_char_validated(cursor, -1);
        const char *next;
        int width;
        if (ch == (gunichar) -1 || ch == (gunichar) -2) break;
        width = ch > 0xFFFF ? 2 : 1;
        if (seen + width > units) break;
        seen += width;
        chars++;
        next = g_utf8_next_char(cursor);
        if (next == cursor) break;
        cursor = next;
    }
    return chars;
}

/* GTK offsets count Unicode scalars. JavaScript indexes count UTF-16 units. */
static int
chars_to_utf16_units(const char *utf8, int chars)
{
    const char *cursor = utf8;
    int seen = 0;
    int units = 0;
    if (utf8 == NULL || chars <= 0) return 0;
    while (*cursor != '\0' && seen < chars) {
        gunichar ch = g_utf8_get_char_validated(cursor, -1);
        const char *next;
        if (ch == (gunichar) -1 || ch == (gunichar) -2) break;
        units += ch > 0xFFFF ? 2 : 1;
        seen++;
        next = g_utf8_next_char(cursor);
        if (next == cursor) break;
        cursor = next;
    }
    return units;
}

static void
scroll_text_selection(GtkTextView *view, int offset)
{
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(view);
    GtkTextIter iter;
    GtkTextMark *mark;
    int length = gtk_text_buffer_get_char_count(buffer);
    if (offset > length) offset = length;
    if (offset < 0) offset = 0;
    gtk_text_buffer_get_iter_at_offset(buffer, &iter, offset);
    mark = gtk_text_buffer_get_mark(buffer, "marino-scroll");
    if (mark == NULL) {
        mark = gtk_text_buffer_create_mark(buffer, "marino-scroll", &iter, TRUE);
    } else {
        gtk_text_buffer_move_mark(buffer, mark, &iter);
    }
    /* Line heights are computed after the edit. scroll_to_iter with a
     * forced alignment uses the stale heights and jumps to the end of the
     * buffer; the later pass then jumps back. A mark scroll waits for the
     * real heights and leaves a caret that is already on screen alone. */
    gtk_text_view_scroll_to_mark(view, mark, 0.0, FALSE, 0.0, 0.0);
}

static GtkWidget *
text_editor(ActionRuntime *runtime, const char *id)
{
    JsonObject *spec;
    const char *type;
    GtkWidget *root;
    if (runtime == NULL || id == NULL) return NULL;
    spec = json_object_get_object_member(runtime->controls, id);
    if (spec == NULL) return NULL;
    type = json_object_get_string_member(spec, "type");
    root = get_element(runtime, id);
    if (root == NULL || type == NULL) return NULL;
    if (g_str_equal(type, "textField")) return find_widget(root, GTK_TYPE_ENTRY);
    if (g_str_equal(type, "textArea")) return find_widget(root, GTK_TYPE_TEXT_VIEW);
    return NULL;
}

static char *
selected_text(GtkWidget *widget)
{
    if (GTK_IS_TEXT_VIEW(widget)) {
        GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(widget));
        GtkTextIter start;
        GtkTextIter end;
        if (!gtk_text_buffer_get_selection_bounds(buffer, &start, &end)) return g_strdup("");
        return gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    }
    if (GTK_IS_EDITABLE(widget)) {
        int start = 0;
        int end = 0;
        if (!gtk_editable_get_selection_bounds(GTK_EDITABLE(widget), &start, &end)) {
            return g_strdup("");
        }
        if (end < start) {
            int swap = start;
            start = end;
            end = swap;
        }
        return g_utf8_substring(gtk_editable_get_text(GTK_EDITABLE(widget)), start, end);
    }
    return NULL;
}

static gboolean
select_text_range(GtkWidget *widget, int start_units, int end_units)
{
    int start_chars;
    int end_chars;
    char *text = NULL;
    if (start_units > end_units) {
        int swap = start_units;
        start_units = end_units;
        end_units = swap;
    }
    if (GTK_IS_TEXT_VIEW(widget)) {
        GtkTextView *view = GTK_TEXT_VIEW(widget);
        GtkTextBuffer *buffer = gtk_text_view_get_buffer(view);
        GtkTextIter bounds_start;
        GtkTextIter bounds_end;
        GtkTextIter start_iter;
        GtkTextIter end_iter;
        gtk_text_buffer_get_bounds(buffer, &bounds_start, &bounds_end);
        text = gtk_text_buffer_get_text(buffer, &bounds_start, &bounds_end, FALSE);
        start_chars = utf16_units_to_chars(text, start_units);
        end_chars = utf16_units_to_chars(text, end_units);
        g_free(text);
        gtk_text_buffer_get_iter_at_offset(buffer, &end_iter, end_chars);
        gtk_text_buffer_get_iter_at_offset(buffer, &start_iter, start_chars);
        gtk_text_buffer_select_range(buffer, &end_iter, &start_iter);
        gtk_widget_grab_focus(widget);
        scroll_text_selection(view, start_chars);
        return TRUE;
    }
    if (GTK_IS_EDITABLE(widget)) {
        text = g_strdup(gtk_editable_get_text(GTK_EDITABLE(widget)));
        start_chars = utf16_units_to_chars(text, start_units);
        end_chars = utf16_units_to_chars(text, end_units);
        g_free(text);
        gtk_editable_select_region(GTK_EDITABLE(widget), start_chars, end_chars);
        gtk_widget_grab_focus(widget);
        return TRUE;
    }
    return FALSE;
}

static gboolean set_value(ActionRuntime *runtime, const char *id, const char *value);

static void
revise_text_field(GtkWidget *widget, const char *value)
{
    GtkEditable *editable = GTK_EDITABLE(widget);
    int position = gtk_editable_get_position(editable);
    int length;
    gtk_editable_set_text(editable, value);
    length = (int) g_utf8_strlen(gtk_editable_get_text(editable), -1);
    if (position > length) position = length;
    if (position < 0) position = 0;
    gtk_editable_set_position(editable, position);
}

static gboolean
revise_value(ActionRuntime *runtime, const char *id, const char *value)
{
    GtkWidget *root = get_element(runtime, id);
    const char *type = control_type(runtime, id);
    GtkWidget *widget;
    if (g_str_equal(type, "textField")) {
        widget = find_widget(root, GTK_TYPE_ENTRY);
        if (widget != NULL) revise_text_field(widget, value);
        return widget != NULL;
    }
    if (g_str_equal(type, "textArea")) {
        widget = find_widget(root, GTK_TYPE_TEXT_VIEW);
        if (widget != NULL) revise_text_view(GTK_TEXT_VIEW(widget), value);
        return widget != NULL;
    }
    return set_value(runtime, id, value);
}

static gboolean
set_value(ActionRuntime *runtime, const char *id, const char *value)
{
    GtkWidget *root = get_element(runtime, id);
    const char *type = control_type(runtime, id);
    GtkWidget *widget;
    if (g_str_equal(type, "textField")) {
        widget = find_widget(root, GTK_TYPE_ENTRY);
        if (widget != NULL) gtk_editable_set_text(GTK_EDITABLE(widget), value);
        return widget != NULL;
    }
    if (g_str_equal(type, "textArea")) {
        widget = find_widget(root, GTK_TYPE_TEXT_VIEW);
        if (widget != NULL) {
            gtk_text_buffer_set_text(
                gtk_text_view_get_buffer(GTK_TEXT_VIEW(widget)), value, -1);
            follow_text_view_end(runtime, id, widget);
        }
        return widget != NULL;
    }
    if (g_str_equal(type, "comboBox")) {
        widget = find_widget(root, GTK_TYPE_DROP_DOWN);
        if (widget == NULL) return FALSE;
        JsonArray *options = json_object_get_array_member(
            json_object_get_object_member(runtime->controls, id), "options");
        for (guint index = 0; index < json_array_get_length(options); index++) {
            if (g_str_equal(json_node_get_string(json_array_get_element(options, index)),
                            value)) {
                gtk_drop_down_set_selected(GTK_DROP_DOWN(widget), index);
                return TRUE;
            }
        }
        return FALSE;
    }
    if (g_str_equal(type, "slider")) {
        char *end = NULL;
        double parsed = g_ascii_strtod(value, &end);
        widget = find_widget(root, GTK_TYPE_SCALE);
        if (widget == NULL || end == value || *end != '\0') return FALSE;
        gtk_range_set_value(GTK_RANGE(widget), parsed);
        return TRUE;
    }
    if (g_str_equal(type, "list")) {
        widget = find_widget(root, GTK_TYPE_LIST_BOX);
        if (widget == NULL) return FALSE;
        for (int index = 0; ; index++) {
            GtkListBoxRow *row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(widget), index);
            if (row == NULL) return FALSE;
            GtkWidget *label = gtk_list_box_row_get_child(row);
            if (g_str_equal(gtk_label_get_text(GTK_LABEL(label)), value)) {
                gtk_list_box_select_row(GTK_LIST_BOX(widget), row);
                return TRUE;
            }
        }
    }
    if (g_str_equal(type, "radioGroup")) {
        widget = find_widget(root, GTK_TYPE_CHECK_BUTTON);
        while (widget != NULL) {
            if (g_str_equal(gtk_check_button_get_label(GTK_CHECK_BUTTON(widget)), value)) {
                gtk_check_button_set_active(GTK_CHECK_BUTTON(widget), TRUE);
                return TRUE;
            }
            GtkWidget *next = gtk_widget_get_next_sibling(widget);
            widget = next != NULL && GTK_IS_CHECK_BUTTON(next) ? next : NULL;
        }
    }
    return FALSE;
}

static JSValueRef
dom_get_text(JSContextRef context,
             JSObjectRef function,
             JSObjectRef this_object,
             size_t count,
             const JSValueRef arguments[],
             JSValueRef *exception)
{
    (void) function;
    if (count < 1) return JSValueMakeUndefined(context);
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    if (json_object_get_member(runtime->controls, id) == NULL ||
        get_element(runtime, id) == NULL) {
        char *message = g_strdup_printf("Unknown or unrendered control id: %s", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    const char *text = get_text(runtime, id);
    JSStringRef value = JSStringCreateWithUTF8CString(text == NULL ? "" : text);
    JSValueRef result = JSValueMakeString(context, value);
    JSStringRelease(value);
    g_free(id);
    (void) exception;
    return result;
}

static JSValueRef
dom_set_text(JSContextRef context,
             JSObjectRef function,
             JSObjectRef this_object,
             size_t count,
             const JSValueRef arguments[],
             JSValueRef *exception)
{
    (void) function;
    if (count < 2) {
        set_exception(context, exception, "setText requires a control id and text.");
        return JSValueMakeUndefined(context);
    }
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    char *text = js_string(context, arguments[1]);
    if (json_object_get_member(runtime->controls, id) == NULL ||
        get_element(runtime, id) == NULL) {
        char *message = g_strdup_printf("Unknown or unrendered control id: %s", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        g_free(text);
        return JSValueMakeUndefined(context);
    }
    if (runtime->invoking && runtime->mutated_text != NULL) {
        g_hash_table_replace(runtime->mutated_text, g_strdup(id), GINT_TO_POINTER(1));
    }
    set_text(runtime, id, text);
    g_free(id);
    g_free(text);
    return JSValueMakeUndefined(context);
}

static char *
image_payload(const char *text)
{
    const char *start = text != NULL ? text : "";
    const char *marker = strstr(start, "base64,");
    GString *clean;
    const char *cursor;
    if (g_str_has_prefix(start, "data:") && marker != NULL) {
        start = marker + 7;
    }
    clean = g_string_new(NULL);
    for (cursor = start; *cursor != '\0'; cursor++) {
        if (!g_ascii_isspace(*cursor)) g_string_append_c(clean, *cursor);
    }
    return g_string_free(clean, FALSE);
}

static JSValueRef
dom_set_image(JSContextRef context,
              JSObjectRef function,
              JSObjectRef this_object,
              size_t count,
              const JSValueRef arguments[],
              JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *id = NULL;
    char *data = NULL;
    char *payload = NULL;
    GtkWidget *widget;
    guchar *bytes = NULL;
    gsize length = 0;
    GBytes *encoded = NULL;
    GError *error = NULL;
    GdkTexture *texture = NULL;
    (void) function;
    if (count < 2) {
        set_exception(context, exception, "setImage requires a control id and image data.");
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    id = js_string(context, arguments[0]);
    data = js_string(context, arguments[1]);
    widget = get_element(runtime, id);
    if (json_object_get_member(runtime->controls, id) == NULL || widget == NULL ||
        !GTK_IS_PICTURE(widget)) {
        char *message = g_strdup_printf("Control '%s' does not display an image.", id != NULL ? id : "");
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        g_free(data);
        return JSValueMakeUndefined(context);
    }
    payload = image_payload(data);
    g_free(data);
    if (payload[0] == '\0') {
        gtk_picture_set_paintable(GTK_PICTURE(widget), NULL);
        g_free(payload);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    bytes = g_base64_decode(payload, &length);
    g_free(payload);
    if (bytes == NULL) {
        set_exception(context, exception, "image must be a JPEG, PNG, or GIF file.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    encoded = g_bytes_new_take(bytes, length);
    texture = gdk_texture_new_from_bytes(encoded, &error);
    g_bytes_unref(encoded);
    if (texture == NULL) {
        set_exception(context, exception, "image must be a JPEG, PNG, or GIF file.");
        g_clear_error(&error);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    gtk_picture_set_paintable(GTK_PICTURE(widget), GDK_PAINTABLE(texture));
    g_object_unref(texture);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static const char *icon_name_message =
    "Icon must be add, apply, assets, back, delete, design, down, edit, embed, "
    "forward, import, open, preview, save, script, settings, or up.";

static JSValueRef
dom_set_icon(JSContextRef context,
             JSObjectRef function,
             JSObjectRef this_object,
             size_t count,
             const JSValueRef arguments[],
             JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *id = NULL;
    char *name = NULL;
    GtkWidget *widget;
    const char *type;
    (void) function;
    if (count < 2) {
        set_exception(context, exception, "setIcon requires a control id and an icon name.");
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    id = js_string(context, arguments[0]);
    name = js_string(context, arguments[1]);
    widget = runtime != NULL ? get_element(runtime, id) : NULL;
    if (runtime == NULL || json_object_get_member(runtime->controls, id) == NULL ||
        widget == NULL) {
        char *message = g_strdup_printf("Unknown or unrendered control id: %s",
                                        id != NULL ? id : "");
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        g_free(name);
        return JSValueMakeUndefined(context);
    }
    type = control_type(runtime, id);
    if (type != NULL && g_str_equal(type, "button")) {
        GtkWidget *button = GTK_IS_BUTTON(widget) ? widget : find_widget(widget, GTK_TYPE_BUTTON);
        const char *gtk_name = button_icon_gtk_name(name);
        if (button == NULL || gtk_name == NULL) {
            set_exception(context, exception, icon_name_message);
            g_free(id);
            g_free(name);
            return JSValueMakeUndefined(context);
        }
        gtk_button_set_icon_name(GTK_BUTTON(button), gtk_name);
        g_free(id);
        g_free(name);
        return JSValueMakeUndefined(context);
    }
    if (type == NULL || !g_str_equal(type, "group")) {
        char *message = g_strdup_printf("Control '%s' does not display an icon.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        g_free(name);
        return JSValueMakeUndefined(context);
    }
    if (name[0] != '\0' && button_icon_gtk_name(name) == NULL) {
        set_exception(context, exception, icon_name_message);
        g_free(id);
        g_free(name);
        return JSValueMakeUndefined(context);
    }
    control_renderer_set_icon(widget, name);
    g_free(id);
    g_free(name);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_set_wireframe(JSContextRef context,
                  JSObjectRef function,
                  JSObjectRef this_object,
                  size_t count,
                  const JSValueRef arguments[],
                  JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *id = NULL;
    char *json = NULL;
    GtkWidget *widget;
    JsonNode *node;
    const char *type = NULL;
    const char *error = NULL;
    (void) function;
    if (count < 2) {
        set_exception(context, exception, "setWireframe requires a control id and a JSON picture.");
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    id = js_string(context, arguments[0]);
    json = js_string(context, arguments[1]);
    widget = get_element(runtime, id);
    node = id != NULL ? json_object_get_member(runtime->controls, id) : NULL;
    if (node != NULL && JSON_NODE_HOLDS_OBJECT(node)) {
        type = json_object_get_string_member(json_node_get_object(node), "type");
    }
    if (widget == NULL || type == NULL || !g_str_equal(type, "wireframe")) {
        char *message = g_strdup_printf("Control '%s' does not display a wireframe.",
                                        id != NULL ? id : "");
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        g_free(json);
        return JSValueMakeUndefined(context);
    }
    if (!control_renderer_set_wireframe(widget, json, &error)) {
        set_exception(context, exception,
                      error != NULL ? error : "setWireframe requires a JSON picture.");
        g_free(id);
        g_free(json);
        return JSValueMakeUndefined(context);
    }
    g_free(id);
    g_free(json);
    return JSValueMakeUndefined(context);
}

static gboolean
is_hex_color(const char *color)
{
    guint index;
    if (color == NULL || color[0] != '#' || strlen(color) != 7) {
        return FALSE;
    }
    for (index = 1; index < 7; index++) {
        if (!g_ascii_isxdigit(color[index])) {
            return FALSE;
        }
    }
    return TRUE;
}

static JSValueRef
dom_set_channel(JSContextRef context,
                JSObjectRef this_object,
                size_t count,
                const JSValueRef arguments[],
                JSValueRef *exception,
                gboolean background,
                const char *usage)
{
    ActionRuntime *runtime;
    char *id;
    char *color;
    GtkWidget *widget;
    if (count < 2) {
        set_exception(context, exception, usage);
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    id = js_string(context, arguments[0]);
    color = js_string(context, arguments[1]);
    if (runtime == NULL ||
        json_object_get_member(runtime->controls, id) == NULL ||
        get_element(runtime, id) == NULL) {
        char *message = g_strdup_printf("Unknown or unrendered control id: %s", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        g_free(color);
        return JSValueMakeUndefined(context);
    }
    if (color[0] != '\0' && !is_hex_color(color)) {
        set_exception(context, exception, "Color must be #RRGGBB.");
        g_free(id);
        g_free(color);
        return JSValueMakeUndefined(context);
    }
    widget = get_element(runtime, id);
    if (background) {
        control_renderer_overlay_color(widget, TRUE, color[0] != '\0' ? color : NULL,
                                       FALSE, NULL);
    } else {
        control_renderer_overlay_color(widget, FALSE, NULL, TRUE,
                                       color[0] != '\0' ? color : NULL);
    }
    g_free(id);
    g_free(color);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_set_background(JSContextRef context,
                   JSObjectRef function,
                   JSObjectRef this_object,
                   size_t count,
                   const JSValueRef arguments[],
                   JSValueRef *exception)
{
    (void) function;
    return dom_set_channel(context, this_object, count, arguments, exception, TRUE,
                           "setBackground requires a control id and a #RRGGBB color.");
}

static JSValueRef
dom_set_foreground(JSContextRef context,
                   JSObjectRef function,
                   JSObjectRef this_object,
                   size_t count,
                   const JSValueRef arguments[],
                   JSValueRef *exception)
{
    (void) function;
    return dom_set_channel(context, this_object, count, arguments, exception, FALSE,
                           "setForeground requires a control id and a #RRGGBB color.");
}

static JSValueRef
dom_set_script_indent(JSContextRef context,
                      JSObjectRef function,
                      JSObjectRef this_object,
                      size_t count,
                      const JSValueRef arguments[],
                      JSValueRef *exception)
{
    double spaces;
    (void) function;
    (void) this_object;
    if (count < 2 || !JSValueIsBoolean(context, arguments[0]) ||
        !JSValueIsNumber(context, arguments[1])) {
        set_exception(context, exception,
                      "setScriptIndent requires a boolean and a space count from 1 to 8.");
        return JSValueMakeUndefined(context);
    }
    spaces = JSValueToNumber(context, arguments[1], exception);
    if (spaces != spaces || spaces < 1 || spaces > 8 || spaces != (int) spaces) {
        set_exception(context, exception,
                      "setScriptIndent requires a boolean and a space count from 1 to 8.");
        return JSValueMakeUndefined(context);
    }
    javascript_indent_configure(JSValueToBoolean(context, arguments[0]), (int) spaces);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_set_vi_keys(JSContextRef context,
                JSObjectRef function,
                JSObjectRef this_object,
                size_t count,
                const JSValueRef arguments[],
                JSValueRef *exception)
{
    ActionRuntime *runtime;
    (void) function;
    if (count < 1 || !JSValueIsBoolean(context, arguments[0])) {
        set_exception(context, exception, "setViKeys requires a boolean.");
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    if (runtime != NULL) runtime->vi_keys = JSValueToBoolean(context, arguments[0]);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_set_plain_keys(JSContextRef context,
                   JSObjectRef function,
                   JSObjectRef this_object,
                   size_t count,
                   const JSValueRef arguments[],
                   JSValueRef *exception)
{
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = count > 0 ? js_string(context, arguments[0]) : g_strdup("");
    JsonObject *spec = runtime != NULL
        ? json_object_get_object_member(runtime->controls, id) : NULL;
    const char *type = spec != NULL ? json_object_get_string_member(spec, "type") : NULL;
    (void) function;
    if (type == NULL ||
        (!g_str_equal(type, "textField") && !g_str_equal(type, "textArea"))) {
        char *message = g_strdup_printf("Control '%s' does not accept plain keys.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (count < 2 || !JSValueIsBoolean(context, arguments[1])) {
        set_exception(context, exception, "setPlainKeys requires a boolean.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    action_runtime_set_plain_keys(runtime, id, JSValueToBoolean(context, arguments[1]));
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_set_highlight(JSContextRef context,
                  JSObjectRef function,
                  JSObjectRef this_object,
                  size_t count,
                  const JSValueRef arguments[],
                  JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *id;
    char *language;
    GtkWidget *root;
    GtkWidget *view;
    GtkTextBuffer *buffer;
    (void) function;
    if (count < 2) {
        set_exception(context, exception,
                      "setHighlight requires a control id and a language of \"javascript\" or \"text\".");
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    id = js_string(context, arguments[0]);
    language = js_string(context, arguments[1]);
    if (!g_str_equal(language, "javascript") && !g_str_equal(language, "text")) {
        set_exception(context, exception,
                      "setHighlight language must be \"javascript\" or \"text\".");
        g_free(id);
        g_free(language);
        return JSValueMakeUndefined(context);
    }
    root = get_element(runtime, id);
    if (json_object_get_member(runtime->controls, id) == NULL || root == NULL) {
        char *message = g_strdup_printf("Unknown or unrendered control id: %s", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        g_free(language);
        return JSValueMakeUndefined(context);
    }
    view = find_widget(root, GTK_TYPE_TEXT_VIEW);
    buffer = view != NULL ? gtk_text_view_get_buffer(GTK_TEXT_VIEW(view)) : NULL;
    if (buffer == NULL ||
        g_object_get_data(G_OBJECT(buffer), "marino-javascript") == NULL) {
        char *message = g_strdup_printf("Highlight is not supported by control '%s'.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        g_free(language);
        return JSValueMakeUndefined(context);
    }
    javascript_highlight_set_language(buffer, language);
    g_free(id);
    g_free(language);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_set_visible(JSContextRef context,
                JSObjectRef function,
                JSObjectRef this_object,
                size_t count,
                const JSValueRef arguments[],
                JSValueRef *exception)
{
    (void) function;
    if (count < 2 || !JSValueIsBoolean(context, arguments[1])) {
        set_exception(context, exception, "setVisible requires a control id and boolean state.");
        return JSValueMakeUndefined(context);
    }
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    GtkWidget *widget = get_element(runtime, id);
    if (widget == NULL) {
        char *message = g_strdup_printf("Unknown or unrendered control id: %s", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    gboolean visible = JSValueToBoolean(context, arguments[1]);
    if (runtime->layout_suspended > 0) {
        g_hash_table_replace(runtime->pending_visibility, g_strdup(id),
                             GINT_TO_POINTER(visible ? 1 : 2));
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (GTK_IS_WINDOW(widget)) {
        if (visible) {
            gtk_window_present(GTK_WINDOW(widget));
        } else {
            gtk_widget_set_visible(widget, FALSE);
        }
    } else {
        gtk_widget_set_visible(widget, visible);
    }
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_suspend_layout(JSContextRef context,
                   JSObjectRef function,
                   JSObjectRef this_object,
                   size_t count,
                   const JSValueRef arguments[],
                   JSValueRef *exception)
{
    (void) context;
    (void) function;
    (void) count;
    (void) arguments;
    (void) exception;
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    runtime->layout_suspended++;
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_resume_layout(JSContextRef context,
                  JSObjectRef function,
                  JSObjectRef this_object,
                  size_t count,
                  const JSValueRef arguments[],
                  JSValueRef *exception)
{
    (void) function;
    (void) count;
    (void) arguments;
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    if (runtime->layout_suspended == 0) {
        set_exception(context, exception,
                      "resumeLayout requires a matching suspendLayout.");
        return JSValueMakeUndefined(context);
    }
    if (--runtime->layout_suspended > 0) return JSValueMakeUndefined(context);

    gboolean had_visibility_changes =
        g_hash_table_size(runtime->pending_visibility) > 0;
    GHashTableIter iter;
    gpointer key;
    gpointer value;
    g_hash_table_iter_init(&iter, runtime->pending_visibility);
    while (g_hash_table_iter_next(&iter, &key, &value)) {
        GtkWidget *widget = get_element(runtime, key);
        if (widget == NULL) continue;
        gboolean visible = GPOINTER_TO_INT(value) == 1;
        if (GTK_IS_WINDOW(widget)) {
            if (visible) gtk_window_present(GTK_WINDOW(widget));
            else gtk_widget_set_visible(widget, FALSE);
        } else {
            gtk_widget_set_visible(widget, visible);
        }
    }
    g_hash_table_remove_all(runtime->pending_visibility);
    if (had_visibility_changes && runtime->window != NULL) {
        gtk_widget_queue_resize(GTK_WIDGET(runtime->window));
        gtk_widget_queue_draw(GTK_WIDGET(runtime->window));
    }
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_get_value(JSContextRef context,
              JSObjectRef function,
              JSObjectRef this_object,
              size_t count,
              const JSValueRef arguments[],
              JSValueRef *exception)
{
    (void) function;
    (void) exception;
    if (count < 1) return JSValueMakeUndefined(context);
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    if (json_object_get_member(runtime->controls, id) == NULL ||
        get_element(runtime, id) == NULL) {
        char *message = g_strdup_printf("Unknown or unrendered control id: %s", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    char *value = get_value(runtime, id);
    g_free(id);
    if (value == NULL) return JSValueMakeNull(context);
    JSStringRef string = JSStringCreateWithUTF8CString(value);
    JSValueRef result = JSValueMakeString(context, string);
    JSStringRelease(string);
    g_free(value);
    return result;
}

static JSValueRef
dom_set_value(JSContextRef context,
              JSObjectRef function,
              JSObjectRef this_object,
              size_t count,
              const JSValueRef arguments[],
              JSValueRef *exception)
{
    (void) function;
    if (count < 2) {
        set_exception(context, exception, "setValue requires a control id and value.");
        return JSValueMakeUndefined(context);
    }
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    char *value = js_string(context, arguments[1]);
    if (json_object_get_member(runtime->controls, id) == NULL ||
        get_element(runtime, id) == NULL || !set_value(runtime, id, value)) {
        char *message = g_strdup_printf("Value is not supported by control '%s'.", id);
        set_exception(context, exception, message);
        g_free(message);
    }
    g_free(id);
    g_free(value);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_revise_text(JSContextRef context,
                JSObjectRef function,
                JSObjectRef this_object,
                size_t count,
                const JSValueRef arguments[],
                JSValueRef *exception)
{
    (void) function;
    if (count < 2) {
        set_exception(context, exception, "reviseText requires a control id and value.");
        return JSValueMakeUndefined(context);
    }
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    char *value = js_string(context, arguments[1]);
    if (json_object_get_member(runtime->controls, id) == NULL ||
        get_element(runtime, id) == NULL || !revise_value(runtime, id, value)) {
        char *message = g_strdup_printf("Value is not supported by control '%s'.", id);
        set_exception(context, exception, message);
        g_free(message);
    }
    g_free(id);
    g_free(value);
    return JSValueMakeUndefined(context);
}

static gboolean
js_selection_index(JSContextRef context, JSValueRef value, int *index, JSValueRef *exception)
{
    double number;
    if (!JSValueIsNumber(context, value)) {
        set_exception(context, exception, "Selection indexes must be zero or greater.");
        return FALSE;
    }
    number = JSValueToNumber(context, value, exception);
    if (*exception != NULL) return FALSE;
    if (!(number >= 0) || number > 2000000000.0 || number != (double) (int) number) {
        set_exception(context, exception, "Selection indexes must be zero or greater.");
        return FALSE;
    }
    *index = (int) number;
    return TRUE;
}

static JSValueRef
dom_get_selection(JSContextRef context,
                  JSObjectRef function,
                  JSObjectRef this_object,
                  size_t count,
                  const JSValueRef arguments[],
                  JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *id;
    GtkWidget *widget;
    char *text;
    JSStringRef string;
    JSValueRef result;
    (void) function;
    if (count < 1 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, "getSelection requires a control id.");
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    id = js_string(context, arguments[0]);
    widget = text_editor(runtime, id);
    if (widget == NULL) {
        char *message = g_strdup_printf("Control '%s' does not expose a selection.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    g_free(id);
    text = selected_text(widget);
    if (text == NULL) text = g_strdup("");
    string = JSStringCreateWithUTF8CString(text);
    result = JSValueMakeString(context, string);
    JSStringRelease(string);
    g_free(text);
    return result;
}

static JSValueRef
dom_set_selection(JSContextRef context,
                  JSObjectRef function,
                  JSObjectRef this_object,
                  size_t count,
                  const JSValueRef arguments[],
                  JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *id;
    GtkWidget *widget;
    int start = 0;
    int end = 0;
    (void) function;
    if (count < 3 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, "setSelection requires a control id, start, and end.");
        return JSValueMakeUndefined(context);
    }
    if (!js_selection_index(context, arguments[1], &start, exception) ||
        !js_selection_index(context, arguments[2], &end, exception)) {
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    id = js_string(context, arguments[0]);
    widget = text_editor(runtime, id);
    if (widget == NULL || !select_text_range(widget, start, end)) {
        char *message = g_strdup_printf("Control '%s' does not expose a selection.", id);
        set_exception(context, exception, message);
        g_free(message);
    }
    g_free(id);
    return JSValueMakeUndefined(context);
}

static gboolean
editor_utf16_offsets(GtkWidget *widget, int *caret_units, int *anchor_units)
{
    char *text = NULL;
    int caret_chars = 0;
    int anchor_chars = 0;
    if (GTK_IS_TEXT_VIEW(widget)) {
        GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(widget));
        GtkTextIter caret;
        GtkTextIter anchor;
        GtkTextIter bounds_start;
        GtkTextIter bounds_end;
        gtk_text_buffer_get_iter_at_mark(buffer, &caret,
                                         gtk_text_buffer_get_insert(buffer));
        gtk_text_buffer_get_iter_at_mark(buffer, &anchor,
                                         gtk_text_buffer_get_selection_bound(buffer));
        caret_chars = gtk_text_iter_get_offset(&caret);
        anchor_chars = gtk_text_iter_get_offset(&anchor);
        gtk_text_buffer_get_bounds(buffer, &bounds_start, &bounds_end);
        text = gtk_text_buffer_get_text(buffer, &bounds_start, &bounds_end, FALSE);
    } else if (GTK_IS_EDITABLE(widget)) {
        GtkEditable *editable = GTK_EDITABLE(widget);
        int start = 0;
        int end = 0;
        caret_chars = gtk_editable_get_position(editable);
        if (gtk_editable_get_selection_bounds(editable, &start, &end)) {
            anchor_chars = caret_chars == start ? end : start;
        } else {
            anchor_chars = caret_chars;
        }
        text = g_strdup(gtk_editable_get_text(editable));
    } else {
        return FALSE;
    }
    *caret_units = chars_to_utf16_units(text, caret_chars);
    *anchor_units = chars_to_utf16_units(text, anchor_chars);
    g_free(text);
    return TRUE;
}

static JSValueRef
dom_selection_range(JSContextRef context,
                    JSObjectRef function,
                    JSObjectRef this_object,
                    size_t count,
                    const JSValueRef arguments[],
                    JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *id;
    GtkWidget *widget;
    int caret = 0;
    int anchor = 0;
    char buffer[64];
    JSStringRef string;
    JSValueRef result;
    (void) function;
    if (count < 1 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, "selectionRange requires a control id.");
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    id = js_string(context, arguments[0]);
    widget = text_editor(runtime, id);
    if (widget == NULL || !editor_utf16_offsets(widget, &caret, &anchor)) {
        char *message = g_strdup_printf("Control '%s' does not expose a selection.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    g_free(id);
    g_snprintf(buffer, sizeof buffer, "%d %d", caret, anchor);
    string = JSStringCreateWithUTF8CString(buffer);
    result = JSValueMakeString(context, string);
    JSStringRelease(string);
    return result;
}

static int
editor_page_lines(GtkWidget *widget)
{
    GdkRectangle visible;
    PangoLayout *layout;
    int height = 0;
    int lines;
    if (!GTK_IS_TEXT_VIEW(widget)) return 1;
    gtk_text_view_get_visible_rect(GTK_TEXT_VIEW(widget), &visible);
    layout = gtk_widget_create_pango_layout(widget, "M");
    if (layout == NULL) return 1;
    pango_layout_get_pixel_size(layout, NULL, &height);
    g_object_unref(layout);
    if (height < 1) height = 1;
    lines = visible.height / height;
    if (lines < 1) return 1;
    return lines;
}

static JSValueRef
dom_editor_page(JSContextRef context,
                JSObjectRef function,
                JSObjectRef this_object,
                size_t count,
                const JSValueRef arguments[],
                JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *id;
    GtkWidget *widget;
    (void) function;
    if (count < 1 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, "editorPage requires a control id.");
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    id = js_string(context, arguments[0]);
    widget = text_editor(runtime, id);
    if (widget == NULL) {
        char *message = g_strdup_printf("Control '%s' does not expose a selection.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    g_free(id);
    return JSValueMakeNumber(context, editor_page_lines(widget));
}

static JSValueRef
dom_get_checked(JSContextRef context,
                JSObjectRef function,
                JSObjectRef this_object,
                size_t count,
                const JSValueRef arguments[],
                JSValueRef *exception)
{
    (void) function;
    if (count < 1) return JSValueMakeUndefined(context);
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    GtkWidget *widget = get_element(runtime, id);
    if (widget == NULL) {
        char *message = g_strdup_printf("Unknown or unrendered control id: %s", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    g_free(id);
    if (!GTK_IS_CHECK_BUTTON(widget)) {
        set_exception(context, exception, "Control does not expose a checked state.");
        return JSValueMakeUndefined(context);
    }
    return JSValueMakeBoolean(context, gtk_check_button_get_active(GTK_CHECK_BUTTON(widget)));
}

static JSValueRef
dom_set_checked(JSContextRef context,
                JSObjectRef function,
                JSObjectRef this_object,
                size_t count,
                const JSValueRef arguments[],
                JSValueRef *exception)
{
    (void) function;
    if (count < 2) {
        set_exception(context, exception, "setChecked requires a control id and state.");
        return JSValueMakeUndefined(context);
    }
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    GtkWidget *widget = get_element(runtime, id);
    if (widget == NULL || !GTK_IS_CHECK_BUTTON(widget)) {
        set_exception(context, exception, "Control does not expose a checked state.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    g_free(id);
    gtk_check_button_set_active(
        GTK_CHECK_BUTTON(widget), JSValueToBoolean(context, arguments[1]));
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_get_secure(JSContextRef context,
               JSObjectRef function,
               JSObjectRef this_object,
               size_t count,
               const JSValueRef arguments[],
               JSValueRef *exception)
{
    (void) function;
    if (count < 1) return JSValueMakeUndefined(context);
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    GtkWidget *root = get_element(runtime, id);
    if (root == NULL) {
        g_free(id);
        return JSValueMakeBoolean(context, false);
    }
    g_free(id);
    GtkWidget *entry = find_widget(root, GTK_TYPE_ENTRY);
    if (entry == NULL) {
        return JSValueMakeBoolean(context, false);
    }
    return JSValueMakeBoolean(context, !gtk_entry_get_visibility(GTK_ENTRY(entry)));
}

static JSValueRef
dom_set_secure(JSContextRef context,
               JSObjectRef function,
               JSObjectRef this_object,
               size_t count,
               const JSValueRef arguments[],
               JSValueRef *exception)
{
    (void) function;
    if (count < 2) {
        set_exception(context, exception, "setSecure requires a control id and boolean state.");
        return JSValueMakeUndefined(context);
    }
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    GtkWidget *root = get_element(runtime, id);
    if (root == NULL) {
        g_free(id);
        set_exception(context, exception, "Unknown control id.");
        return JSValueMakeUndefined(context);
    }
    g_free(id);
    GtkWidget *entry = find_widget(root, GTK_TYPE_ENTRY);
    if (entry == NULL) {
        set_exception(context, exception, "Control does not expose a secure state.");
        return JSValueMakeUndefined(context);
    }
    gboolean secure = JSValueToBoolean(context, arguments[1]);
    gtk_entry_set_visibility(GTK_ENTRY(entry), !secure);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_set_status(JSContextRef context,
               JSObjectRef function,
               JSObjectRef this_object,
               size_t count,
               const JSValueRef arguments[],
               JSValueRef *exception)
{
    (void) function;
    (void) exception;
    if (count < 1) return JSValueMakeUndefined(context);
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *text = js_string(context, arguments[0]);
    control_renderer_set_status(runtime->status, text);
    g_free(text);
    return JSValueMakeUndefined(context);
}

/* The title bar stays one line. A newline would break the header. */
static JSValueRef
dom_set_title(JSContextRef context,
              JSObjectRef function,
              JSObjectRef this_object,
              size_t count,
              const JSValueRef arguments[],
              JSValueRef *exception)
{
    ActionRuntime *runtime;
    GtkWindow *window;
    char *text;
    char *cursor;
    (void) function;
    (void) exception;
    if (count < 1) return JSValueMakeUndefined(context);
    runtime = JSObjectGetPrivate(this_object);
    window = action_runtime_window(runtime);
    text = js_string(context, arguments[0]);
    if (window != NULL && text != NULL) {
        for (cursor = text; *cursor != '\0'; cursor++) {
            if (*cursor == '\n' || *cursor == '\r' || *cursor == '\t') {
                *cursor = ' ';
            }
        }
        gtk_window_set_title(window, text);
    }
    g_free(text);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_set_menu_choice(JSContextRef context,
                    JSObjectRef function,
                    JSObjectRef this_object,
                    size_t count,
                    const JSValueRef arguments[],
                    JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *group;
    char *text;
    (void) function;
    if (count < 2) {
        set_exception(context, exception, "setMenuChoice requires a group and text.");
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    group = js_string(context, arguments[0]);
    text = js_string(context, arguments[1]);
    action_runtime_set_menu_choice(runtime, group, text);
    g_free(group);
    g_free(text);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_set_menu_enabled(JSContextRef context,
                     JSObjectRef function,
                     JSObjectRef this_object,
                     size_t count,
                     const JSValueRef arguments[],
                     JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *text;
    (void) function;
    if (count < 2 || !JSValueIsString(context, arguments[0]) ||
        !JSValueIsBoolean(context, arguments[1])) {
        set_exception(context, exception, "setMenuEnabled requires item text and a boolean.");
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    text = js_string(context, arguments[0]);
    action_runtime_set_menu_enabled(runtime, text, JSValueToBoolean(context, arguments[1]));
    g_free(text);
    return JSValueMakeUndefined(context);
}

static gboolean
control_is_rendered(ActionRuntime *runtime, const char *id)
{
    return json_object_get_member(runtime->controls, id) != NULL &&
        get_element(runtime, id) != NULL;
}

static void
unregister_tree(ActionRuntime *runtime, const char *id)
{
    JsonObject *spec = json_object_get_object_member(runtime->controls, id);
    if (spec != NULL) {
        const char *type = json_object_get_string_member(spec, "type");
        if (type != NULL &&
            (g_str_equal(type, "panel") || g_str_equal(type, "scrollPanel") ||
             g_str_equal(type, "tabs"))) {
            JsonArray *children = json_object_get_array_member(spec, "children");
            guint index;
            for (index = 0; index < json_array_get_length(children); index++) {
                unregister_tree(runtime, json_node_get_string(
                    json_array_get_element(children, index)));
            }
            if (g_str_equal(type, "tabs") &&
                json_object_has_member(spec, "leading")) {
                JsonArray *leading = json_object_get_array_member(spec, "leading");
                for (index = 0; index < json_array_get_length(leading); index++) {
                    unregister_tree(runtime, json_node_get_string(
                        json_array_get_element(leading, index)));
                }
            }
        }
    }
    g_hash_table_remove(runtime->elements, id);
}

static void
replace_json_options(JsonObject *spec, GPtrArray *items)
{
    JsonArray *array = json_array_new();
    for (guint index = 0; index < items->len; index++) {
        json_array_add_string_element(array, g_ptr_array_index(items, index));
    }
    /* set_array_member takes ownership of the new array. */
    json_object_set_array_member(spec, "options", array);
}

static gboolean
read_option_list(JSContextRef context,
                 JSValueRef value,
                 GPtrArray **items,
                 JSValueRef *exception)
{
    if (!JSValueIsObject(context, value)) {
        set_exception(context, exception, "options must be an array of strings.");
        return FALSE;
    }
    JSObjectRef array = JSValueToObject(context, value, exception);
    JSStringRef length_name = JSStringCreateWithUTF8CString("length");
    if (!JSObjectHasProperty(context, array, length_name)) {
        JSStringRelease(length_name);
        set_exception(context, exception, "options must be an array of strings.");
        return FALSE;
    }
    JSValueRef length_value = JSObjectGetProperty(context, array, length_name, exception);
    JSStringRelease(length_name);
    double length_number = JSValueToNumber(context, length_value, exception);
    if (!(length_number >= 0) || length_number > 100000 ||
        length_number != (double) (int) length_number) {
        set_exception(context, exception, "options must be an array of strings.");
        return FALSE;
    }
    GPtrArray *parsed = g_ptr_array_new_with_free_func(g_free);
    for (int index = 0; index < (int) length_number; index++) {
        JSValueRef item = JSObjectGetPropertyAtIndex(context, array, (unsigned) index, exception);
        if (!JSValueIsString(context, item)) {
            g_ptr_array_free(parsed, TRUE);
            set_exception(context, exception, "options must be non-empty strings.");
            return FALSE;
        }
        char *text = js_string(context, item);
        char *trimmed = g_strstrip(g_strdup(text));
        gboolean blank = trimmed[0] == '\0';
        g_free(trimmed);
        if (blank) {
            g_free(text);
            g_ptr_array_free(parsed, TRUE);
            set_exception(context, exception, "options must be non-empty strings.");
            return FALSE;
        }
        g_ptr_array_add(parsed, text);
    }
    *items = parsed;
    return TRUE;
}

static gboolean
selection_index(ActionRuntime *runtime, const char *id, int *index)
{
    const char *type = control_type(runtime, id);
    GtkWidget *root = get_element(runtime, id);
    if (type != NULL && g_str_equal(type, "tabs")) {
        int tab = control_renderer_tab_index(root);
        if (tab < 0) return FALSE;
        *index = tab;
        return TRUE;
    }
    if (g_str_equal(type, "list")) {
        GtkWidget *list = find_widget(root, GTK_TYPE_LIST_BOX);
        if (list == NULL) return FALSE;
        GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(list));
        *index = row == NULL ? -1 : gtk_list_box_row_get_index(row);
        return TRUE;
    }
    if (g_str_equal(type, "comboBox")) {
        GtkWidget *combo = find_widget(root, GTK_TYPE_DROP_DOWN);
        if (combo == NULL) return FALSE;
        guint selected = gtk_drop_down_get_selected(GTK_DROP_DOWN(combo));
        *index = selected == GTK_INVALID_LIST_POSITION ? -1 : (int) selected;
        return TRUE;
    }
    return FALSE;
}

gboolean
action_runtime_is_updating(const ActionRuntime *runtime)
{
    return runtime != NULL && runtime->updating > 0;
}

void
action_runtime_set_quiet(ActionRuntime *runtime, gboolean quiet)
{
    if (runtime == NULL) return;
    if (quiet) {
        runtime->updating++;
        return;
    }
    if (runtime->updating > 0) runtime->updating--;
}

static void
apply_options(ActionRuntime *runtime, const char *id, GPtrArray *items, int selected)
{
    const char *type = control_type(runtime, id);
    GtkWidget *root = get_element(runtime, id);
    JsonObject *spec = json_object_get_object_member(runtime->controls, id);
    replace_json_options(spec, items);
    /* GtkDropDown notifies the selection as soon as its model is replaced,
       before the requested index is applied. Ignore that intermediate change. */
    runtime->updating++;
    if (g_str_equal(type, "list")) {
        GtkWidget *list = find_widget(root, GTK_TYPE_LIST_BOX);
        gtk_list_box_remove_all(GTK_LIST_BOX(list));
        for (guint index = 0; index < items->len; index++) {
            GtkWidget *row_label = gtk_label_new(g_ptr_array_index(items, index));
            gtk_widget_set_halign(row_label, GTK_ALIGN_START);
            gtk_list_box_append(GTK_LIST_BOX(list), row_label);
            const char *row_background = g_object_get_data(G_OBJECT(list), "marino-bg");
            const char *row_foreground = g_object_get_data(G_OBJECT(list), "marino-fg");
            GtkWidget *row = gtk_widget_get_parent(row_label);
            if (row != NULL) {
                control_renderer_style_widget(row, row_background, row_foreground);
            }
            control_renderer_style_widget(row_label, NULL, row_foreground);
        }
        if (selected >= 0) {
            gtk_list_box_select_row(GTK_LIST_BOX(list),
                gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), selected));
        }
        runtime->updating--;
        return;
    }
    GtkWidget *combo = find_widget(root, GTK_TYPE_DROP_DOWN);
    GtkStringList *model = gtk_string_list_new(NULL);
    for (guint index = 0; index < items->len; index++) {
        gtk_string_list_append(model, g_ptr_array_index(items, index));
    }
    gtk_drop_down_set_model(GTK_DROP_DOWN(combo), G_LIST_MODEL(model));
    gtk_drop_down_set_selected(GTK_DROP_DOWN(combo),
        selected < 0 ? GTK_INVALID_LIST_POSITION : (guint) selected);
    control_renderer_ellipsize_combo(combo);
    g_object_unref(model);
    runtime->updating--;
}

static JSValueRef
dom_add_panel(JSContextRef context,
              JSObjectRef function,
              JSObjectRef this_object,
              size_t count,
              const JSValueRef arguments[],
              JSValueRef *exception)
{
    (void) function;
    if (count < 1) {
        set_exception(context, exception, "addPanel requires a panel id.");
        return JSValueMakeUndefined(context);
    }
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    JsonNode *node = json_object_get_member(runtime->controls, id);
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) {
        char *message = g_strdup_printf("Unknown control id: %s", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    const char *type = json_object_get_string_member(json_node_get_object(node), "type");
    if (type == NULL || !g_str_equal(type, "panel")) {
        char *message = g_strdup_printf("Control '%s' is not a panel.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (get_element(runtime, id) != NULL) {
        char *message = g_strdup_printf("Panel '%s' is already shown.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (runtime->container == NULL ||
        !control_renderer_render(id, json_node_get_object(node), runtime->controls,
                                 runtime->container, runtime->status, runtime)) {
        set_exception(context, exception, "The window is not ready to add a panel.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (runtime->centered) {
        GtkWidget *rendered = gtk_widget_get_last_child(runtime->container);
        if (rendered != NULL) {
            gtk_widget_set_halign(rendered, GTK_ALIGN_CENTER);
            gtk_widget_set_valign(rendered, GTK_ALIGN_CENTER);
            gtk_widget_set_vexpand(rendered, TRUE);
        }
    }
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_remove_panel(JSContextRef context,
                 JSObjectRef function,
                 JSObjectRef this_object,
                 size_t count,
                 const JSValueRef arguments[],
                 JSValueRef *exception)
{
    (void) function;
    if (count < 1) {
        set_exception(context, exception, "removePanel requires a panel id.");
        return JSValueMakeUndefined(context);
    }
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    JsonNode *node = json_object_get_member(runtime->controls, id);
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) {
        char *message = g_strdup_printf("Unknown control id: %s", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    const char *type = json_object_get_string_member(json_node_get_object(node), "type");
    if (type == NULL || !g_str_equal(type, "panel")) {
        char *message = g_strdup_printf("Control '%s' is not a panel.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    GtkWidget *widget = get_element(runtime, id);
    if (widget == NULL || runtime->container == NULL) {
        char *message = g_strdup_printf("Panel '%s' is not shown.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    GtkWidget *container_child = widget;
    while (gtk_widget_get_parent(container_child) != runtime->container) {
        container_child = gtk_widget_get_parent(container_child);
        if (container_child == NULL) {
            char *message = g_strdup_printf("Panel '%s' is not attached to the window.", id);
            set_exception(context, exception, message);
            g_free(message);
            g_free(id);
            return JSValueMakeUndefined(context);
        }
    }
    unregister_tree(runtime, id);
    gtk_box_remove(GTK_BOX(runtime->container), container_child);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_set_options(JSContextRef context,
                JSObjectRef function,
                JSObjectRef this_object,
                size_t count,
                const JSValueRef arguments[],
                JSValueRef *exception)
{
    (void) function;
    if (count < 2) {
        set_exception(context, exception, "setOptions requires a control id and options.");
        return JSValueMakeUndefined(context);
    }
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    if (!control_is_rendered(runtime, id)) {
        char *message = g_strdup_printf("Unknown or unrendered control id: %s", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    const char *type = control_type(runtime, id);
    if (!g_str_equal(type, "list") && !g_str_equal(type, "comboBox")) {
        char *message = g_strdup_printf("Control '%s' does not expose options.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    GPtrArray *items = NULL;
    if (!read_option_list(context, arguments[1], &items, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    gboolean provided = count >= 3 && !JSValueIsUndefined(context, arguments[2]);
    int selected = 0;
    if (provided) {
        double number = JSValueToNumber(context, arguments[2], exception);
        if (!(number >= -1) || number > 100000 || number != (double) (int) number) {
            g_ptr_array_free(items, TRUE);
            g_free(id);
            set_exception(context, exception, "selectedIndex is out of range.");
            return JSValueMakeUndefined(context);
        }
        selected = (int) number;
    }
    if (items->len == 0) {
        if (provided && selected != -1) {
            g_ptr_array_free(items, TRUE);
            g_free(id);
            set_exception(context, exception, "selectedIndex is out of range.");
            return JSValueMakeUndefined(context);
        }
        selected = -1;
    } else if (selected < 0 || (guint) selected >= items->len) {
        g_ptr_array_free(items, TRUE);
        g_free(id);
        set_exception(context, exception, "selectedIndex is out of range.");
        return JSValueMakeUndefined(context);
    }
    apply_options(runtime, id, items, selected);
    g_ptr_array_free(items, TRUE);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_get_selected_index(JSContextRef context,
                       JSObjectRef function,
                       JSObjectRef this_object,
                       size_t count,
                       const JSValueRef arguments[],
                       JSValueRef *exception)
{
    (void) function;
    if (count < 1) {
        set_exception(context, exception, "getSelectedIndex requires a control id.");
        return JSValueMakeUndefined(context);
    }
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id = js_string(context, arguments[0]);
    int index = -1;
    if (!control_is_rendered(runtime, id) || !selection_index(runtime, id, &index)) {
        char *message = g_strdup_printf(
            "Control '%s' does not expose a selection index.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    g_free(id);
    return JSValueMakeNumber(context, index);
}

static JSValueRef
dom_set_selected_index(JSContextRef context,
                       JSObjectRef function,
                       JSObjectRef this_object,
                       size_t count,
                       const JSValueRef arguments[],
                       JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *id;
    double number;
    const char *type;
    GtkWidget *widget;
    (void) function;
    if (count < 2) {
        set_exception(context, exception,
                      "setSelectedIndex requires a control id and an index.");
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    id = js_string(context, arguments[0]);
    number = JSValueToNumber(context, arguments[1], exception);
    if ((exception != NULL && *exception != NULL) ||
        !(number >= 0) || number > 100000 || number != (double) (int) number) {
        g_free(id);
        if (exception == NULL || *exception == NULL) {
            set_exception(context, exception, "selectedIndex is out of range.");
        }
        return JSValueMakeUndefined(context);
    }
    if (!control_is_rendered(runtime, id) ||
        (type = control_type(runtime, id)) == NULL ||
        !g_str_equal(type, "tabs")) {
        char *message = g_strdup_printf("Control '%s' is not a tabs control.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    widget = get_element(runtime, id);
    if (!control_renderer_select_tab(widget, (int) number, FALSE)) {
        set_exception(context, exception, "selectedIndex is out of range.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
dom_focused(JSContextRef context,
            JSObjectRef function,
            JSObjectRef this_object,
            size_t count,
            const JSValueRef arguments[],
            JSValueRef *exception)
{
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    char *id;
    JSStringRef string;
    JSValueRef value;
    (void) function;
    (void) count;
    (void) arguments;
    (void) exception;
    id = focused_control_id(runtime);
    string = JSStringCreateWithUTF8CString(id);
    value = JSValueMakeString(context, string);
    JSStringRelease(string);
    g_free(id);
    return value;
}

static JSValueRef
dom_set_drop_mark(JSContextRef context,
                  JSObjectRef function,
                  JSObjectRef this_object,
                  size_t count,
                  const JSValueRef arguments[],
                  JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *id = NULL;
    char *place = NULL;
    double raw;
    int index;
    GtkWidget *root;
    GtkWidget *list;
    (void) function;
    if (count < 3 || !JSValueIsString(context, arguments[0]) ||
        !JSValueIsNumber(context, arguments[1]) ||
        !JSValueIsString(context, arguments[2])) {
        set_exception(context, exception,
                      "setDropMark requires a list, an index, and a place.");
        return JSValueMakeUndefined(context);
    }
    runtime = JSObjectGetPrivate(this_object);
    id = js_string(context, arguments[0]);
    place = js_string(context, arguments[2]);
    raw = JSValueToNumber(context, arguments[1], exception);
    if ((exception != NULL && *exception != NULL) || raw != raw) {
        g_free(id);
        g_free(place);
        return JSValueMakeUndefined(context);
    }
    index = (int) raw;
    if (!control_is_rendered(runtime, id) || control_type(runtime, id) == NULL ||
        !g_str_equal(control_type(runtime, id), "list")) {
        char *message = g_strdup_printf("Control '%s' is not a list.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        g_free(place);
        return JSValueMakeUndefined(context);
    }
    root = get_element(runtime, id);
    list = find_widget(root, GTK_TYPE_LIST_BOX);
    if (list == NULL) {
        char *message = g_strdup_printf("Control '%s' is not a list.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        g_free(place);
        return JSValueMakeUndefined(context);
    }
    if (index < 0 || place[0] == '\0') {
        control_renderer_set_drop_mark(list, -1, "");
        g_free(id);
        g_free(place);
        return JSValueMakeUndefined(context);
    }
    if (!g_str_equal(place, "before") && !g_str_equal(place, "after") &&
        !g_str_equal(place, "into")) {
        set_exception(context, exception,
                      "setDropMark place must be before, after, or into.");
        g_free(id);
        g_free(place);
        return JSValueMakeUndefined(context);
    }
    if (gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), index) == NULL) {
        set_exception(context, exception, "Drop mark index is out of range.");
        g_free(id);
        g_free(place);
        return JSValueMakeUndefined(context);
    }
    control_renderer_set_drop_mark(list, index, place);
    g_free(id);
    g_free(place);
    return JSValueMakeUndefined(context);
}

static int
list_row_count(GtkWidget *list)
{
    int count = 0;
    if (list == NULL || !GTK_IS_LIST_BOX(list)) return 0;
    while (gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), count) != NULL) count++;
    return count;
}

static JSValueRef
dom_set_drag_source(JSContextRef context,
                    JSObjectRef function,
                    JSObjectRef this_object,
                    size_t count,
                    const JSValueRef arguments[],
                    JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *id;
    GtkWidget *root;
    GtkWidget *list;
    double raw;
    int rows;
    char *message;
    (void) function;
    runtime = JSObjectGetPrivate(this_object);
    id = count > 0 ? js_string(context, arguments[0]) : g_strdup("");
    if (runtime == NULL || !control_is_rendered(runtime, id) ||
        control_type(runtime, id) == NULL ||
        !g_str_equal(control_type(runtime, id), "list")) {
        message = g_strdup_printf("Control '%s' is not a list.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    root = get_element(runtime, id);
    list = find_widget(root, GTK_TYPE_LIST_BOX);
    if (list == NULL) {
        message = g_strdup_printf("Control '%s' is not a list.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (g_object_get_data(G_OBJECT(list), "marino-reorder") == NULL) {
        message = g_strdup_printf("Control '%s' does not expose a drag source.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    rows = list_row_count(list);
    raw = count > 1 ? JSValueToNumber(context, arguments[1], exception) : -1;
    if (count < 2 || !JSValueIsNumber(context, arguments[1]) ||
        (exception != NULL && *exception != NULL) ||
        raw != raw || !(raw >= 0) || raw >= (double) rows ||
        raw != (double) (int) raw) {
        set_exception(context, exception, "Drag source index is out of range.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (!control_renderer_assign_drag_source(list, (int) raw)) {
        message = g_strdup_printf("Control '%s' does not expose a drag source.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    g_free(id);
    return JSValueMakeUndefined(context);
}

static void
menu_error(char **error, const char *message)
{
    if (error != NULL && *error == NULL && message != NULL) {
        *error = g_strdup(message);
    }
}

static gboolean
js_is_array(JSContextRef context, JSValueRef value)
{
    JSStringRef name;
    JSValueRef ctor;
    if (value == NULL || !JSValueIsObject(context, value)) return FALSE;
    name = JSStringCreateWithUTF8CString("Array");
    ctor = JSObjectGetProperty(context, JSContextGetGlobalObject(context), name, NULL);
    JSStringRelease(name);
    if (ctor == NULL || !JSValueIsObject(context, ctor)) return FALSE;
    return JSValueIsInstanceOfConstructor(context, value, (JSObjectRef) ctor, NULL);
}

static JSValueRef
js_property(JSContextRef context, JSObjectRef object, const char *name, gboolean *present)
{
    JSStringRef property = JSStringCreateWithUTF8CString(name);
    gboolean has = JSObjectHasProperty(context, object, property);
    JSValueRef value = NULL;
    if (has) value = JSObjectGetProperty(context, object, property, NULL);
    JSStringRelease(property);
    if (present != NULL) {
        *present = has && value != NULL && !JSValueIsUndefined(context, value);
    }
    return value;
}

static gboolean
js_object_length(JSContextRef context, JSObjectRef object, guint *length)
{
    JSValueRef value = js_property(context, object, "length", NULL);
    double raw;
    if (!JSValueIsNumber(context, value)) return FALSE;
    raw = JSValueToNumber(context, value, NULL);
    if (raw != raw || raw < 0 || raw > 100000 || raw != (double) (guint) raw) return FALSE;
    *length = (guint) raw;
    return TRUE;
}

static gboolean
copy_nonempty_string(JSContextRef context, JSValueRef value, char **owned)
{
    char *text;
    char *trimmed;
    if (owned != NULL) *owned = NULL;
    if (value == NULL || !JSValueIsString(context, value)) return FALSE;
    text = js_string(context, value);
    trimmed = g_strdup(text);
    g_strstrip(trimmed);
    if (trimmed[0] == '\0') {
        g_free(trimmed);
        g_free(text);
        return FALSE;
    }
    g_free(trimmed);
    if (owned != NULL) *owned = text;
    else g_free(text);
    return TRUE;
}

static gboolean
remember_menu_group(GHashTable *groups, const char *group, const char *text, char **error)
{
    GHashTable *seen = g_hash_table_lookup(groups, group);
    if (seen == NULL) {
        seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
        g_hash_table_insert(groups, g_strdup(group), seen);
    }
    if (g_hash_table_contains(seen, text)) {
        if (error != NULL && *error == NULL) {
            *error = g_strdup_printf("Menu group '%s' repeats '%s'.", group, text);
        }
        return FALSE;
    }
    g_hash_table_insert(seen, g_strdup(text), GINT_TO_POINTER(1));
    return TRUE;
}

static void
unref_json_array(gpointer data)
{
    if (data != NULL) json_array_unref(data);
}

static JsonArray *
context_items_from_js(JSContextRef context, JSValueRef value, gboolean nested,
                      GHashTable *groups, char **error)
{
    JSObjectRef array_object;
    JsonArray *array;
    guint length = 0;
    guint index;
    if (error != NULL && *error != NULL) return NULL;
    if (!js_is_array(context, value)) {
        menu_error(error, nested
            ? "menu.items must contain at least one item."
            : "setContextMenu requires an array of menu items.");
        return NULL;
    }
    array_object = (JSObjectRef) value;
    if (!js_object_length(context, array_object, &length)) {
        menu_error(error, nested
            ? "menu.items must contain at least one item."
            : "setContextMenu requires an array of menu items.");
        return NULL;
    }
    if (nested && length == 0) {
        menu_error(error, "menu.items must contain at least one item.");
        return NULL;
    }
    array = json_array_new();
    for (index = 0; index < length; index++) {
        JSValueRef element = JSObjectGetPropertyAtIndex(context, array_object, index, NULL);
        JSObjectRef item;
        JsonObject *object;
        char *text = NULL;
        gboolean has_items = FALSE;
        gboolean has_action = FALSE;
        gboolean has_group = FALSE;
        gboolean has_message = FALSE;
        JSValueRef items_value;
        JSValueRef action_value;
        JSValueRef group_value;
        JSValueRef message_value;
        if (element == NULL || JSValueIsNull(context, element) ||
            !JSValueIsObject(context, element) || js_is_array(context, element)) {
            menu_error(error, "menu item must be an object.");
            json_array_unref(array);
            return NULL;
        }
        item = (JSObjectRef) element;
        if (!copy_nonempty_string(context, js_property(context, item, "text", NULL), &text)) {
            menu_error(error, "menu item.text must be a non-empty string.");
            json_array_unref(array);
            return NULL;
        }
        items_value = js_property(context, item, "items", &has_items);
        action_value = js_property(context, item, "action", &has_action);
        group_value = js_property(context, item, "group", &has_group);
        message_value = js_property(context, item, "message", &has_message);
        object = json_object_new();
        json_object_set_string_member(object, "text", text);
        if (has_items) {
            JsonArray *children;
            char *message = NULL;
            if (has_action || has_group) {
                menu_error(error, "A submenu cannot have an action or a group.");
                g_free(text);
                json_object_unref(object);
                json_array_unref(array);
                return NULL;
            }
            if (has_message) {
                if (!copy_nonempty_string(context, message_value, &message)) {
                    menu_error(error, "menu item.message must be a non-empty string.");
                    g_free(text);
                    json_object_unref(object);
                    json_array_unref(array);
                    return NULL;
                }
                json_object_set_string_member(object, "message", message);
                g_free(message);
            }
            children = context_items_from_js(context, items_value, TRUE, groups, error);
            if (children == NULL) {
                g_free(text);
                json_object_unref(object);
                json_array_unref(array);
                return NULL;
            }
            json_object_set_array_member(object, "items", children);
        } else {
            char *message = NULL;
            if (!copy_nonempty_string(context, message_value, &message)) {
                menu_error(error, "menu item.message must be a non-empty string.");
                g_free(text);
                json_object_unref(object);
                json_array_unref(array);
                return NULL;
            }
            json_object_set_string_member(object, "message", message);
            g_free(message);
            if (has_action) {
                JSObjectRef action;
                char *function = NULL;
                JsonObject *action_object;
                if (action_value == NULL || JSValueIsNull(context, action_value) ||
                    !JSValueIsObject(context, action_value) ||
                    js_is_array(context, action_value)) {
                    menu_error(error, "menu action must specify a function.");
                    g_free(text);
                    json_object_unref(object);
                    json_array_unref(array);
                    return NULL;
                }
                action = (JSObjectRef) action_value;
                if (!copy_nonempty_string(context,
                                          js_property(context, action, "function", NULL),
                                          &function)) {
                    menu_error(error, "menu action.function must be a non-empty string.");
                    g_free(text);
                    json_object_unref(object);
                    json_array_unref(array);
                    return NULL;
                }
                action_object = json_object_new();
                json_object_set_string_member(action_object, "function", function);
                json_object_set_object_member(object, "action", action_object);
                g_free(function);
            }
            if (has_group) {
                char *group = NULL;
                if (!copy_nonempty_string(context, group_value, &group) ||
                    !remember_menu_group(groups, group, text, error)) {
                    if (error == NULL || *error == NULL) {
                        menu_error(error, "menu item.group must be a non-empty string.");
                    }
                    g_free(group);
                    g_free(text);
                    json_object_unref(object);
                    json_array_unref(array);
                    return NULL;
                }
                json_object_set_string_member(object, "group", group);
                g_free(group);
            }
        }
        json_array_add_object_element(array, object);
        g_free(text);
    }
    return array;
}

static JSValueRef
dom_set_context_menu(JSContextRef context,
                     JSObjectRef function,
                     JSObjectRef this_object,
                     size_t count,
                     const JSValueRef arguments[],
                     JSValueRef *exception)
{
    ActionRuntime *runtime;
    char *id;
    GtkWidget *root;
    GtkWidget *list;
    GHashTable *groups;
    JsonArray *items;
    char *error = NULL;
    char *message;
    (void) function;
    runtime = JSObjectGetPrivate(this_object);
    id = count > 0 ? js_string(context, arguments[0]) : g_strdup("");
    if (runtime == NULL || !control_is_rendered(runtime, id) ||
        control_type(runtime, id) == NULL ||
        !g_str_equal(control_type(runtime, id), "list")) {
        message = g_strdup_printf("Control '%s' is not a list.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    root = get_element(runtime, id);
    list = find_widget(root, GTK_TYPE_LIST_BOX);
    if (list == NULL) {
        message = g_strdup_printf("Control '%s' is not a list.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (g_object_get_data(G_OBJECT(list), "marino-context-items") == NULL) {
        message = g_strdup_printf("Control '%s' does not show a context menu.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (count < 2 || !js_is_array(context, arguments[1])) {
        set_exception(context, exception, "setContextMenu requires an array of menu items.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    groups = g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
                                   (GDestroyNotify) g_hash_table_unref);
    items = context_items_from_js(context, arguments[1], FALSE, groups, &error);
    g_hash_table_unref(groups);
    if (items == NULL) {
        set_exception(context, exception,
                      error != NULL ? error : "setContextMenu requires an array of menu items.");
        g_free(error);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    g_object_set_data_full(G_OBJECT(list), "marino-context-items", items, unref_json_array);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static void
set_property(JSContextRef context, JSObjectRef object, const char *name, JSValueRef value)
{
    JSStringRef property = JSStringCreateWithUTF8CString(name);
    JSObjectSetProperty(context, object, property, value,
                        kJSPropertyAttributeNone, NULL);
    JSStringRelease(property);
}

static JSObjectRef
new_event(ActionRuntime *runtime, const char *id, const char *event_type)
{
    JSContextRef context = runtime->context;
    JSObjectRef event = JSObjectMake(context, NULL, NULL);
    JSStringRef string = JSStringCreateWithUTF8CString(event_type);
    set_property(context, event, "type", JSValueMakeString(context, string));
    JSStringRelease(string);
    string = JSStringCreateWithUTF8CString(id);
    set_property(context, event, "targetId", JSValueMakeString(context, string));
    JSStringRelease(string);
    string = JSStringCreateWithUTF8CString(get_text(runtime, id));
    set_property(context, event, "text", JSValueMakeString(context, string));
    JSStringRelease(string);
    char *value = get_value(runtime, id);
    if (value == NULL) {
        set_property(context, event, "value", JSValueMakeNull(context));
    } else {
        string = JSStringCreateWithUTF8CString(value);
        set_property(context, event, "value", JSValueMakeString(context, string));
        JSStringRelease(string);
        g_free(value);
    }
    const char *type = control_type(runtime, id);
    if (g_str_equal(type, "checkbox")) {
        GtkWidget *widget = get_element(runtime, id);
        set_property(context, event, "checked", JSValueMakeBoolean(
            context, gtk_check_button_get_active(GTK_CHECK_BUTTON(widget))));
    } else {
        set_property(context, event, "checked", JSValueMakeNull(context));
    }
    if (g_str_equal(event_type, "reorder")) {
        set_property(context, event, "from",
                     JSValueMakeNumber(context, runtime->reorder_from));
        set_property(context, event, "index",
                     JSValueMakeNumber(context, runtime->reorder_index));
        string = JSStringCreateWithUTF8CString(
            runtime->reorder_place != NULL ? runtime->reorder_place : "");
    } else if (g_str_equal(event_type, "context")) {
        set_property(context, event, "from", JSValueMakeNumber(context, -1));
        set_property(context, event, "index",
                     JSValueMakeNumber(context, runtime->context_index));
        string = JSStringCreateWithUTF8CString("");
    } else {
        set_property(context, event, "from", JSValueMakeNumber(context, -1));
        set_property(context, event, "index", JSValueMakeNumber(context, -1));
        string = JSStringCreateWithUTF8CString("");
    }
    set_property(context, event, "place", JSValueMakeString(context, string));
    JSStringRelease(string);
    return event;
}

static JSObjectRef
new_menu_event(ActionRuntime *runtime)
{
    JSContextRef context = runtime->context;
    JSObjectRef event = JSObjectMake(context, NULL, NULL);
    JSStringRef string = JSStringCreateWithUTF8CString("menu");
    set_property(context, event, "type", JSValueMakeString(context, string));
    JSStringRelease(string);
    string = JSStringCreateWithUTF8CString("");
    set_property(context, event, "targetId", JSValueMakeString(context, string));
    set_property(context, event, "text", JSValueMakeString(context, string));
    JSStringRelease(string);
    set_property(context, event, "value", JSValueMakeNull(context));
    set_property(context, event, "checked", JSValueMakeNull(context));
    set_property(context, event, "from", JSValueMakeNumber(context, -1));
    set_property(context, event, "index", JSValueMakeNumber(context, -1));
    string = JSStringCreateWithUTF8CString("");
    set_property(context, event, "place", JSValueMakeString(context, string));
    JSStringRelease(string);
    return event;
}

static gboolean
is_excluded_script(const char *path)
{
    if (path == NULL) return TRUE;
    char **parts = g_strsplit(path, "/", -1);
    gboolean excluded = FALSE;
    guint count = g_strv_length(parts);
    for (guint index = 0; count > 0 && index < count - 1; index++) {
        if (g_ascii_strcasecmp(parts[index], "build") == 0 ||
            g_ascii_strcasecmp(parts[index], "tests") == 0 ||
            g_ascii_strcasecmp(parts[index], "test") == 0) {
            excluded = TRUE;
            break;
        }
    }
    if (!excluded && count > 0) {
        char *lower = g_ascii_strdown(parts[count - 1], -1);
        excluded = g_str_has_suffix(lower, ".test.js") ||
                   g_str_has_suffix(lower, ".spec.js");
        g_free(lower);
    }
    g_strfreev(parts);
    return excluded;
}

static gboolean
evaluate_script(ActionRuntime *runtime,
                const char *file,
                gboolean action,
                GError **error)
{
    char *normalized = marino_resource_normalize(file, error);
    if (normalized == NULL) {
        return FALSE;
    }
    const char *extension = strrchr(normalized, '.');
    if (extension == NULL || g_ascii_strcasecmp(extension, ".js") != 0) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME,
                    action
                        ? "Action files must be relative .js paths without parent segments."
                        : "Script files must be relative .js paths without parent segments.");
        g_free(normalized);
        return FALSE;
    }
    if (!g_hash_table_contains(runtime->loaded_files, normalized)) {
        gsize length = 0;
        char *source = marino_resource_read(normalized, &length, error);
        if (source == NULL) {
            g_free(normalized);
            return FALSE;
        }
        JSStringRef script = JSStringCreateWithUTF8CString(source);
        JSStringRef source_url = JSStringCreateWithUTF8CString(normalized);
        JSValueRef exception = NULL;
        JSEvaluateScript(runtime->context, script, NULL, source_url, 1, &exception);
        JSStringRelease(script);
        JSStringRelease(source_url);
        g_free(source);
        if (exception != NULL) {
            char *message = js_string(runtime->context, exception);
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                        "Could not evaluate %s %s: %s",
                        action ? "action file" : "script file", file, message);
            g_free(message);
            g_free(normalized);
            return FALSE;
        }
        g_hash_table_add(runtime->loaded_files, g_strdup(normalized));
    }
    g_free(normalized);
    return TRUE;
}

static char *
wrap_action_source(const char *source)
{
    return g_strdup_printf("(function(event){\n%s\n})", source);
}

static gboolean
check_action_syntax(ActionRuntime *runtime,
                    const char *source,
                    GError **error)
{
    char *program = wrap_action_source(source);
    JSStringRef script = JSStringCreateWithUTF8CString(program);
    JSValueRef exception = NULL;
    gboolean ok = JSCheckScriptSyntax(runtime->context, script, NULL, 1, &exception);
    JSStringRelease(script);
    g_free(program);
    if (ok) {
        return TRUE;
    }
    char *message = exception != NULL
        ? js_string(runtime->context, exception)
        : g_strdup("invalid syntax");
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                "Action script is not valid JavaScript: %s", message);
    g_free(message);
    return FALSE;
}

static JSValueRef
call_action_source(ActionRuntime *runtime,
                   const char *source,
                   JSObjectRef event,
                   JSValueRef *exception)
{
    char *program = wrap_action_source(source);
    JSStringRef script = JSStringCreateWithUTF8CString(program);
    JSValueRef value = JSEvaluateScript(runtime->context, script, NULL, NULL, 1, exception);
    JSValueRef result = NULL;
    JSStringRelease(script);
    g_free(program);
    if (*exception != NULL || value == NULL) {
        return NULL;
    }
    JSObjectRef handler = JSValueToObject(runtime->context, value, exception);
    if (*exception != NULL || handler == NULL ||
        !JSObjectIsFunction(runtime->context, handler)) {
        if (*exception == NULL) {
            JSStringRef message = JSStringCreateWithUTF8CString(
                "Action script did not produce a function.");
            *exception = JSValueMakeString(runtime->context, message);
            JSStringRelease(message);
        }
        return NULL;
    }
    JSValueProtect(runtime->context, handler);
    JSValueRef arguments[] = { event };
    result = JSObjectCallAsFunction(runtime->context, handler, NULL, 1, arguments, exception);
    JSValueUnprotect(runtime->context, handler);
    return result;
}

static JSValueRef
input_down(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
           size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    char *code;
    gboolean down;
    (void) function;
    (void) this_object;
    (void) exception;
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        return JSValueMakeBoolean(context, FALSE);
    }
    code = js_string(context, arguments[0]);
    down = input_snapshot_down(code);
    g_free(code);
    return JSValueMakeBoolean(context, down);
}

static JSValueRef
input_pressed(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
              size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    char *name;
    gboolean pressed;
    (void) function;
    (void) this_object;
    (void) exception;
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        return JSValueMakeBoolean(context, FALSE);
    }
    name = js_string(context, arguments[0]);
    pressed = input_snapshot_pressed(name);
    g_free(name);
    return JSValueMakeBoolean(context, pressed);
}

static JSValueRef
input_released(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
               size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    char *name;
    gboolean released;
    (void) function;
    (void) this_object;
    (void) exception;
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        return JSValueMakeBoolean(context, FALSE);
    }
    name = js_string(context, arguments[0]);
    released = input_snapshot_released(name);
    g_free(name);
    return JSValueMakeBoolean(context, released);
}

static JSObjectRef
input_point_object(JSContextRef context, double x, double y, gboolean down)
{
    JSObjectRef object = JSObjectMake(context, NULL, NULL);
    set_property(context, object, "x", JSValueMakeNumber(context, x));
    set_property(context, object, "y", JSValueMakeNumber(context, y));
    set_property(context, object, "down", JSValueMakeBoolean(context, down));
    return object;
}

static JSValueRef
input_pointer(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
              size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    InputSnapshotPointer point = { 0, 0, FALSE };
    (void) function;
    (void) this_object;
    (void) exception;
    if (argument_count >= 1 && JSValueIsNumber(context, arguments[0])) {
        double number = JSValueToNumber(context, arguments[0], NULL);
        if (isfinite(number) && number >= 0.0 && number == floor(number) && number <= INT_MAX) {
            point = input_snapshot_pointer((int) number);
        }
    }
    return input_point_object(context, point.x, point.y, point.down);
}

static JSValueRef
input_wheel(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
            size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    InputSnapshotWheel wheel;
    JSObjectRef object;
    (void) function;
    (void) this_object;
    (void) argument_count;
    (void) arguments;
    (void) exception;
    wheel = input_snapshot_wheel();
    object = JSObjectMake(context, NULL, NULL);
    set_property(context, object, "x", JSValueMakeNumber(context, wheel.x));
    set_property(context, object, "y", JSValueMakeNumber(context, wheel.y));
    return object;
}

static JSValueRef
input_action(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    char *name;
    char *error = NULL;
    InputSnapshotAction reading;
    JSObjectRef object;
    (void) function;
    (void) this_object;
    name = argument_count > 0 ? js_string(context, arguments[0]) : g_strdup("undefined");
    if (!input_snapshot_action(name, &reading, &error)) {
        set_exception(context, exception, error != NULL ? error : "Unknown action ''.");
        g_free(error);
        g_free(name);
        return JSValueMakeUndefined(context);
    }
    g_free(name);
    object = JSObjectMake(context, NULL, NULL);
    if (reading.axis) {
        set_property(context, object, "x", JSValueMakeNumber(context, reading.x));
        set_property(context, object, "y", JSValueMakeNumber(context, reading.y));
    } else {
        set_property(context, object, "value", JSValueMakeNumber(context, reading.value));
    }
    return object;
}

static JSValueRef
input_gamepad(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
              size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    gboolean connected = FALSE;
    const char *name = "";
    JSObjectRef object;
    JSStringRef text;
    (void) function;
    (void) this_object;
    (void) argument_count;
    (void) arguments;
    (void) exception;
    input_snapshot_gamepad(&connected, &name);
    object = JSObjectMake(context, NULL, NULL);
    set_property(context, object, "connected", JSValueMakeBoolean(context, connected));
    text = JSStringCreateWithUTF8CString(name != NULL ? name : "");
    set_property(context, object, "name", JSValueMakeString(context, text));
    JSStringRelease(text);
    return object;
}

static JSValueRef
input_map(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
          size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    char *name;
    char *error = NULL;
    (void) function;
    (void) this_object;
    name = argument_count > 0 ? js_string(context, arguments[0]) : g_strdup("undefined");
    if (!input_snapshot_map(name, &error)) {
        set_exception(context, exception, error != NULL ? error : "Unknown map ''.");
        g_free(error);
        g_free(name);
        return JSValueMakeUndefined(context);
    }
    g_free(name);
    return JSValueMakeUndefined(context);
}

static JSStaticFunction input_functions[] = {
    { "down", input_down, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "pressed", input_pressed, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "released", input_released, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "pointer", input_pointer, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "wheel", input_wheel, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "action", input_action, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "gamepad", input_gamepad, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "map", input_map, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

static gboolean
load_menu_actions(ActionRuntime *runtime, JsonArray *items, GError **error)
{
    guint index;
    if (items == NULL) return TRUE;
    for (index = 0; index < json_array_get_length(items); index++) {
        JsonObject *item = json_node_get_object(json_array_get_element(items, index));
        JsonObject *action;
        const char *function;
        if (item == NULL) continue;
        if (json_object_has_member(item, "items")) {
            if (!load_menu_actions(runtime,
                                   json_object_get_array_member(item, "items"),
                                   error)) {
                return FALSE;
            }
            continue;
        }
        if (!json_object_has_member(item, "action")) continue;
        action = json_object_get_object_member(item, "action");
        function = json_object_get_string_member(action, "function");
        if (!check_action_syntax(runtime, function, error)) return FALSE;
    }
    return TRUE;
}

#if MARINO_CAP_WORKSPACE && MARINO_CAP_GRAPHICS
typedef struct _PlayRealm {
    ActionRuntime *runtime;
    JSGlobalContextRef context;
    JSObjectRef stage;
} PlayRealm;

typedef struct {
    PlayRealm *realm;
} PlayRealmHandle;

static JSValueRef
play_child_platform(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                    size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    JSStringRef value;
    JSValueRef result;
    (void) function; (void) this_object; (void) argument_count; (void) arguments; (void) exception;
    value = JSStringCreateWithUTF8CString("linux");
    result = JSValueMakeString(context, value);
    JSStringRelease(value);
    return result;
}

static JSValueRef
play_child_log(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
               size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    char *text;
    (void) function; (void) this_object; (void) exception;
    if (argument_count < 1 || JSValueIsUndefined(context, arguments[0])) return JSValueMakeUndefined(context);
    text = js_string(context, arguments[0]);
    g_message("%s", text != NULL ? text : "");
    g_free(text);
    return JSValueMakeUndefined(context);
}

static JSValueRef
play_child_on_ready(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                    size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    JSObjectRef handler;
    (void) function; (void) this_object;
    if (argument_count < 1 || !JSValueIsObject(context, arguments[0])) {
        set_exception(context, exception, "onReady requires a function.");
        return JSValueMakeUndefined(context);
    }
    handler = JSValueToObject(context, arguments[0], exception);
    if (handler == NULL || !JSObjectIsFunction(context, handler)) {
        if (exception == NULL || *exception == NULL) {
            set_exception(context, exception, "onReady requires a function.");
        }
        return JSValueMakeUndefined(context);
    }
    JSObjectCallAsFunction(context, handler, NULL, 0, NULL, exception);
    return JSValueMakeUndefined(context);
}

static JSStaticFunction play_child_api_functions[] = {
    { "platform", play_child_platform, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "log", play_child_log, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "onReady", play_child_on_ready, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

static void
play_realm_destroy(PlayRealm *realm)
{
    if (realm == NULL) return;
    if (realm->stage != NULL && realm->context != NULL) {
        graphics_api_dispose_play_stage(realm->stage);
        JSValueUnprotect(realm->context, realm->stage);
        realm->stage = NULL;
    }
    if (realm->context != NULL) {
        JSGlobalContextRelease(realm->context);
        realm->context = NULL;
    }
    g_free(realm);
}

static void
play_handle_finalize(JSObjectRef object)
{
    PlayRealmHandle *handle = JSObjectGetPrivate(object);
    if (handle == NULL) return;
    play_realm_destroy(handle->realm);
    handle->realm = NULL;
    g_free(handle);
    JSObjectSetPrivate(object, NULL);
}

static JSValueRef
play_handle_eval(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    PlayRealmHandle *handle = JSObjectGetPrivate(this_object);
    PlayRealm *realm = handle != NULL ? handle->realm : NULL;
    char *source;
    JSStringRef script;
    JSValueRef child_exception = NULL;
    JSStringRef empty;
    (void) function; (void) exception;
    if (realm == NULL || realm->context == NULL) return JSValueMakeString(context, JSStringCreateWithUTF8CString("Play realm is not active."));
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        empty = JSStringCreateWithUTF8CString("Script must be a string.");
        JSValueRef error = JSValueMakeString(context, empty);
        JSStringRelease(empty);
        return error;
    }
    source = js_string(context, arguments[0]);
    script = JSStringCreateWithUTF8CString(source != NULL ? source : "");
    g_free(source);
    JSEvaluateScript(realm->context, script, NULL, NULL, 1, &child_exception);
    JSStringRelease(script);
    if (child_exception != NULL) {
        char *message = js_string(realm->context, child_exception);
        JSStringRef text = JSStringCreateWithUTF8CString(message != NULL ? message : "Unknown error.");
        JSValueRef result = JSValueMakeString(context, text);
        JSStringRelease(text);
        g_free(message);
        return result;
    }
    empty = JSStringCreateWithUTF8CString("");
    {
        JSValueRef result = JSValueMakeString(context, empty);
        JSStringRelease(empty);
        return result;
    }
}

static JSValueRef
play_handle_pause(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    PlayRealmHandle *handle = JSObjectGetPrivate(this_object);
    GraphicsView *view = handle != NULL && handle->realm != NULL && handle->realm->stage != NULL
        ? graphics_api_play_stage_view(handle->realm->stage) : NULL;
    (void) function; (void) exception;
    if (view != NULL && graphics_view_world(view) != NULL) {
        graphics_world_set_pause(graphics_view_world(view),
                                 argument_count > 0 && JSValueIsBoolean(context, arguments[0])
                                     ? JSValueToBoolean(context, arguments[0]) : FALSE);
    }
    return JSValueMakeUndefined(context);
}

static JSValueRef
play_handle_time_scale(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                       size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    PlayRealmHandle *handle = JSObjectGetPrivate(this_object);
    GraphicsView *view = handle != NULL && handle->realm != NULL && handle->realm->stage != NULL
        ? graphics_api_play_stage_view(handle->realm->stage) : NULL;
    double scale;
    (void) function; (void) exception;
    if (view == NULL || graphics_view_world(view) == NULL || argument_count < 1 ||
        !JSValueIsNumber(context, arguments[0])) return JSValueMakeUndefined(context);
    scale = JSValueToNumber(context, arguments[0], NULL);
    if (isfinite(scale) && scale >= 0.0) {
        graphics_world_set_time_scale(graphics_view_world(view), scale);
    }
    return JSValueMakeUndefined(context);
}

static JSValueRef
play_handle_query(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    PlayRealmHandle *handle = JSObjectGetPrivate(this_object);
    GraphicsView *view = handle != NULL && handle->realm != NULL && handle->realm->stage != NULL
        ? graphics_api_play_stage_view(handle->realm->stage) : NULL;
    GraphicsVisual *visual = NULL;
    char *id;
    char *json;
    JSStringRef text;
    JSValueRef result;
    (void) function; (void) exception;
    if (view == NULL || graphics_view_world(view) == NULL || argument_count < 1 ||
        !JSValueIsString(context, arguments[0])) return JSValueMakeNull(context);
    id = js_string(context, arguments[0]);
    if (graphics_world_visual(graphics_view_world(view), id, &visual) != NULL) {
        g_free(id);
        return JSValueMakeNull(context);
    }
    json = g_strdup_printf(
        "{\"id\":\"%s\",\"x\":%.17g,\"y\":%.17g,\"z\":%.17g,\"width\":%.17g,\"height\":%.17g,\"rotation\":%.17g}",
        id, visual->x, visual->y, visual->z, visual->width, visual->height, visual->rotation);
    graphics_visual_free(visual);
    g_free(id);
    text = JSStringCreateWithUTF8CString(json);
    result = JSValueMakeString(context, text);
    JSStringRelease(text);
    g_free(json);
    return result;
}

static JSValueRef
play_handle_set(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    PlayRealmHandle *handle = JSObjectGetPrivate(this_object);
    GraphicsView *view = handle != NULL && handle->realm != NULL && handle->realm->stage != NULL
        ? graphics_api_play_stage_view(handle->realm->stage) : NULL;
    char *id;
    char *fields_text;
    JsonParser *parser;
    JsonNode *root;
    JsonObject *fields;
    GraphicsChanges changes;
    char *error = NULL;
    const char *world_error = NULL;
    JSStringRef empty;
    JSValueRef result;
    (void) function; (void) exception;
    if (view == NULL || graphics_view_world(view) == NULL || argument_count < 2 ||
        !JSValueIsString(context, arguments[0]) || !JSValueIsString(context, arguments[1])) {
        return JSValueMakeUndefined(context);
    }
    id = js_string(context, arguments[0]);
    fields_text = js_string(context, arguments[1]);
    parser = json_parser_new();
    if (fields_text != NULL && json_parser_load_from_data(parser, fields_text, -1, NULL) &&
        (root = json_parser_get_root(parser)) != NULL && JSON_NODE_HOLDS_OBJECT(root)) {
        memset(&changes, 0, sizeof changes);
        fields = json_node_get_object(root);
        error = graphics_scene_changes(fields, &changes);
        if (error == NULL) {
            world_error = graphics_world_set(graphics_view_world(view), id, &changes);
        }
        graphics_scene_changes_clear(&changes);
        if (error == NULL && world_error == NULL) {
            world_error = graphics_view_drain(view);
            if (world_error == NULL) world_error = graphics_view_sync(view);
        }
        if (error != NULL) g_free(error);
        if (world_error != NULL) {
            g_object_unref(parser);
            g_free(id);
            g_free(fields_text);
            empty = JSStringCreateWithUTF8CString(world_error);
            result = JSValueMakeString(context, empty);
            JSStringRelease(empty);
            return result;
        }
    }
    g_object_unref(parser);
    g_free(id);
    g_free(fields_text);
    empty = JSStringCreateWithUTF8CString("");
    result = JSValueMakeString(context, empty);
    JSStringRelease(empty);
    return result;
}

static JSValueRef
play_handle_stats(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    PlayRealmHandle *handle = JSObjectGetPrivate(this_object);
    GraphicsView *view = handle != NULL && handle->realm != NULL && handle->realm->stage != NULL
        ? graphics_api_play_stage_view(handle->realm->stage) : NULL;
    char *json;
    JSStringRef text;
    JSValueRef result;
    (void) function; (void) argument_count; (void) arguments; (void) exception;
    if (view == NULL || graphics_view_world(view) == NULL) return JSValueMakeNull(context);
    json = graphics_world_stats_json(graphics_view_world(view));
    text = JSStringCreateWithUTF8CString(json != NULL ? json : "{}");
    result = JSValueMakeString(context, text);
    JSStringRelease(text);
    g_free(json);
    return result;
}

static JSValueRef
play_handle_advance(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                    size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) context; (void) function; (void) this_object; (void) argument_count;
    (void) arguments; (void) exception;
    return JSValueMakeUndefined(context);
}

static JSValueRef
play_handle_destroy(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                    size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    PlayRealmHandle *handle = JSObjectGetPrivate(this_object);
    (void) function; (void) argument_count; (void) arguments; (void) exception;
    if (handle != NULL && handle->realm != NULL) {
        play_realm_destroy(handle->realm);
        handle->realm = NULL;
    }
    return JSValueMakeUndefined(context);
}

static JSStaticFunction play_handle_functions[] = {
    { "eval", play_handle_eval, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "advance", play_handle_advance, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "pause", play_handle_pause, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "timeScale", play_handle_time_scale, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "query", play_handle_query, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "set", play_handle_set, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "stats", play_handle_stats, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "destroy", play_handle_destroy, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

static void
play_set_child_object(JSContextRef context, JSObjectRef target, const char *name, JSObjectRef value)
{
    JSStringRef key = JSStringCreateWithUTF8CString(name);
    JSObjectSetProperty(context, target, key, value, kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(key);
}

static JSValueRef
play_realm_create(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    ActionRuntime *runtime = JSObjectGetPrivate(this_object);
    PlayRealm *realm;
    PlayRealmHandle *handle;
    JSClassDefinition definition;
    JSClassRef api_class;
    JSClassRef handle_class;
    JSObjectRef child_api;
    JSObjectRef global;
    JSObjectRef sound;
    JSObjectRef empty;
    JSObjectRef handle_object;
    JSGlobalContextRef child;
    char *view_id = NULL;
    char *scene_text = NULL;
    JSStringRef name;
    JSValueRef exception_value = NULL;
    JSStringRef bootstrap;
    JSObjectRef extras;
    int index;
    (void) function;
    if (runtime == NULL) return JSValueMakeUndefined(context);
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, "playRealm requires scene text.");
        return JSValueMakeUndefined(context);
    }
    scene_text = js_string(context, arguments[0]);
    (void) scene_text;
    g_free(scene_text);
    if (argument_count > 1 && JSValueIsString(context, arguments[1])) {
        view_id = js_string(context, arguments[1]);
    }
    realm = g_new0(PlayRealm, 1);
    realm->runtime = runtime;
    realm->context = JSGlobalContextCreate(NULL);
    child = realm->context;
    definition = kJSClassDefinitionEmpty;
    definition.className = "MarinoPlayAPI";
    definition.staticFunctions = play_child_api_functions;
    api_class = JSClassCreate(&definition);
    child_api = JSObjectMake(child, api_class, realm);
    JSClassRelease(api_class);
    realm->stage = graphics_api_create_play_stage(child, view_id != NULL && view_id[0] != '\0' ? view_id : "scene-stage");
    g_free(view_id);
    if (realm->stage == NULL) {
        play_realm_destroy(realm);
        set_exception(context, exception, "No graphics control with id 'scene-stage'.");
        return JSValueMakeUndefined(context);
    }
    graphics_api_install_play(child, child_api, realm->stage);
    sound = JSObjectMake(child, NULL, NULL);
    play_set_child_object(child, child_api, "sound", sound);
    empty = JSObjectMake(child, NULL, NULL);
    play_set_child_object(child, child_api, "input", empty);
    play_set_child_object(child, child_api, "file", empty);
    if (argument_count > 2 && JSValueIsArray(context, arguments[2])) {
        extras = JSValueToObject(context, arguments[2], NULL);
        if (extras != NULL) {
            JSStringRef length_name = JSStringCreateWithUTF8CString("length");
            JSValueRef length_value = JSObjectGetProperty(context, extras, length_name, NULL);
            JSStringRelease(length_name);
            double length = length_value != NULL ? JSValueToNumber(context, length_value, NULL) : 0;
            for (index = 0; index < (int) length && index < 16; index++) {
                char index_text[16];
                JSStringRef index_name;
                JSValueRef item;
                char *component;
                g_snprintf(index_text, sizeof index_text, "%d", index);
                index_name = JSStringCreateWithUTF8CString(index_text);
                item = JSObjectGetProperty(context, extras, index_name, NULL);
                JSStringRelease(index_name);
                if (item == NULL || !JSValueIsString(context, item)) continue;
                component = js_string(context, item);
                if (component != NULL && (g_str_equal(component, "accelerometer") ||
                                          g_str_equal(component, "http") ||
                                          g_str_equal(component, "net"))) {
                    JSObjectRef extra = JSObjectMake(child, NULL, NULL);
                    play_set_child_object(child, child_api, component, extra);
                }
                g_free(component);
            }
        }
    }
    global = JSContextGetGlobalObject(child);
    name = JSStringCreateWithUTF8CString("api");
    JSObjectSetProperty(child, global, name, child_api, kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(name);
    bootstrap = JSStringCreateWithUTF8CString(
        "var dom = { setText: function(){}, setStatus: function(){} };");
    JSEvaluateScript(child, bootstrap, NULL, NULL, 1, &exception_value);
    JSStringRelease(bootstrap);
    if (exception_value != NULL) {
        char *message = js_string(child, exception_value);
        play_realm_destroy(realm);
        set_exception(context, exception, message != NULL ? message : "Play realm failed to start.");
        g_free(message);
        return JSValueMakeUndefined(context);
    }
    handle = g_new0(PlayRealmHandle, 1);
    handle->realm = realm;
    definition = kJSClassDefinitionEmpty;
    definition.className = "MarinoPlayRealmHandle";
    definition.staticFunctions = play_handle_functions;
    definition.finalize = play_handle_finalize;
    handle_class = JSClassCreate(&definition);
    handle_object = JSObjectMake(context, handle_class, handle);
    JSClassRelease(handle_class);
    return handle_object;
}

static JSStaticFunction play_realm_host_functions[] = {
    { "create", play_realm_create, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

static void
play_realm_install(ActionRuntime *runtime, JSObjectRef api)
{
    JSClassDefinition definition = kJSClassDefinitionEmpty;
    JSClassRef host_class;
    JSObjectRef host;
    JSStringRef name;
    definition.className = "MarinoPlayRealm";
    definition.staticFunctions = play_realm_host_functions;
    host_class = JSClassCreate(&definition);
    host = JSObjectMake(runtime->context, host_class, runtime);
    JSClassRelease(host_class);
    name = JSStringCreateWithUTF8CString("playRealm");
    JSObjectSetProperty(runtime->context, api, name, host, kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(name);
}
#endif

ActionRuntime *
action_runtime_new(JsonObject *controls,
                   JsonArray *menus,
                   GtkWidget *status,
                   GError **error)
{
    ActionRuntime *runtime = g_new0(ActionRuntime, 1);
    runtime->ready_handlers = g_ptr_array_new();
    runtime->key_handlers = g_ptr_array_new();
    runtime->mutated_text = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    runtime->pending_visibility = g_hash_table_new_full(
        g_str_hash, g_str_equal, g_free, NULL);
    runtime->plain_keys = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    runtime->intervals = g_hash_table_new(g_direct_hash, g_direct_equal);
    runtime->next_interval = 1;
    runtime->context = JSGlobalContextCreate(NULL);
    runtime->controls = json_object_ref(controls);
    runtime->status = status;
    runtime->elements = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    runtime->loaded_files = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    runtime->menu_groups = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_object_unref);
    runtime->menu_items = g_hash_table_new_full(
        g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_ptr_array_unref);
    runtime->reorder_from = -1;
    runtime->reorder_index = -1;
    runtime->reorder_place = g_strdup("");
    runtime->context_index = -1;

    JSClassDefinition definition = kJSClassDefinitionEmpty;
    definition.staticFunctions = dom_functions;
    definition.className = "MarinoDOM";
    JSClassRef dom_class = JSClassCreate(&definition);
    runtime->dom = JSObjectMake(runtime->context, dom_class, runtime);
    JSStringRef dom_name = JSStringCreateWithUTF8CString("dom");
    JSObjectSetProperty(runtime->context,
        JSContextGetGlobalObject(runtime->context),
        dom_name, runtime->dom,
        kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(dom_name);
    JSClassRelease(dom_class);

    JSClassDefinition api_definition = kJSClassDefinitionEmpty;
    api_definition.className = "MarinoAPI";
    api_definition.staticFunctions = api_functions;
    JSClassRef api_class = JSClassCreate(&api_definition);
    JSObjectRef api = JSObjectMake(runtime->context, api_class, runtime);
    JSStringRef api_name = JSStringCreateWithUTF8CString("api");
    JSObjectSetProperty(runtime->context,
        JSContextGetGlobalObject(runtime->context),
        api_name, api,
        kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(api_name);
    JSClassRelease(api_class);

#if MARINO_CAP_HTTP
    runtime->http = http_client_new(runtime->context);
    JSStringRef http_name = JSStringCreateWithUTF8CString("http");
    JSObjectSetProperty(runtime->context, api, http_name,
                        http_client_js_object(runtime->http),
                        kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(http_name);
#endif

#if MARINO_CAP_OAUTH
    runtime->oauth = oauth_client_new(runtime->context);
    JSStringRef oauth_name = JSStringCreateWithUTF8CString("oauth");
    JSObjectSetProperty(runtime->context, api, oauth_name,
                        oauth_client_js_object(runtime->oauth),
                        kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(oauth_name);
#endif

#if MARINO_CAP_FILE
    runtime->file = file_client_new(runtime->context, MARINO_PROJECT_NAME);
    JSStringRef file_name = JSStringCreateWithUTF8CString("file");
    JSObjectSetProperty(runtime->context, api, file_name,
                        file_client_js_object(runtime->file),
                        kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(file_name);
#endif

#if MARINO_CAP_WORKSPACE
    runtime->workspace = workspace_client_new(runtime->context);
    JSStringRef workspace_name = JSStringCreateWithUTF8CString("workspace");
    JSObjectSetProperty(runtime->context, api, workspace_name,
                        workspace_client_js_object(runtime->workspace),
                        kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(workspace_name);
#endif

#if MARINO_CAP_CRYPTO
    runtime->crypto = crypto_client_new(runtime->context);
    JSObjectRef crypto_obj = crypto_client_js_object(runtime->crypto);
    JSStringRef crypto_name = JSStringCreateWithUTF8CString("crypto");
    JSObjectSetProperty(runtime->context, api, crypto_name, crypto_obj,
                        kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(crypto_name);

    JSStringRef enc_name = JSStringCreateWithUTF8CString("encrypt");
    JSValueRef enc_fn = JSObjectGetProperty(runtime->context, crypto_obj, enc_name, NULL);
    JSObjectSetProperty(runtime->context, api, enc_name, enc_fn,
                        kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(enc_name);

    JSStringRef dec_name = JSStringCreateWithUTF8CString("decrypt");
    JSValueRef dec_fn = JSObjectGetProperty(runtime->context, crypto_obj, dec_name, NULL);
    JSObjectSetProperty(runtime->context, api, dec_name, dec_fn,
                        kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(dec_name);
#endif

#if MARINO_CAP_SOUND
    JSClassDefinition sound_definition = kJSClassDefinitionEmpty;
    sound_definition.className = "MarinoSound";
    sound_definition.staticFunctions = sound_functions;
    JSClassRef sound_class = JSClassCreate(&sound_definition);
    JSObjectRef sound = JSObjectMake(runtime->context, sound_class, runtime);
    JSStringRef sound_name = JSStringCreateWithUTF8CString("sound");
    JSObjectSetProperty(runtime->context, api, sound_name, sound,
                        kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(sound_name);
    JSClassRelease(sound_class);
#endif

#if MARINO_CAP_NET
    {
        JSClassDefinition net_definition = kJSClassDefinitionEmpty;
        JSClassRef net_class;
        JSObjectRef net;
        JSStringRef net_name;
        net_definition.className = "MarinoNet";
        net_definition.staticFunctions = net_functions;
        net_class = JSClassCreate(&net_definition);
        net = JSObjectMake(runtime->context, net_class, runtime);
        net_name = JSStringCreateWithUTF8CString("net");
        JSObjectSetProperty(runtime->context, api, net_name, net,
                            kJSPropertyAttributeReadOnly, NULL);
        JSStringRelease(net_name);
        JSClassRelease(net_class);
    }
#endif

    {
        JSClassDefinition clipboard_definition = kJSClassDefinitionEmpty;
        JSClassRef clipboard_class;
        JSObjectRef clipboard;
        JSStringRef clipboard_name;
        clipboard_definition.className = "MarinoClipboard";
        clipboard_definition.staticFunctions = clipboard_functions;
        clipboard_class = JSClassCreate(&clipboard_definition);
        clipboard = JSObjectMake(runtime->context, clipboard_class, runtime);
        clipboard_name = JSStringCreateWithUTF8CString("clipboard");
        JSObjectSetProperty(runtime->context, api, clipboard_name, clipboard,
                            kJSPropertyAttributeReadOnly, NULL);
        JSStringRelease(clipboard_name);
        JSClassRelease(clipboard_class);
    }

    {
        JSClassDefinition input_definition = kJSClassDefinitionEmpty;
        JSClassRef input_class;
        JSObjectRef input;
        JSStringRef input_name;
        input_definition.className = "MarinoInput";
        input_definition.staticFunctions = input_functions;
        input_class = JSClassCreate(&input_definition);
        input = JSObjectMake(runtime->context, input_class, runtime);
        input_name = JSStringCreateWithUTF8CString("input");
        JSObjectSetProperty(runtime->context, api, input_name, input,
                            kJSPropertyAttributeReadOnly, NULL);
        JSStringRelease(input_name);
        JSClassRelease(input_class);
    }

#if MARINO_CAP_GRAPHICS
    graphics_api_install(runtime->context, api);
#endif
#if MARINO_CAP_WORKSPACE && MARINO_CAP_GRAPHICS
    play_realm_install(runtime, api);
#endif

    for (const MarinoEmbeddedResource *resource = marino_embedded_resources;
         resource->path != NULL;
         resource++) {
        const char *extension = strrchr(resource->path, '.');
        if (extension == NULL || g_ascii_strcasecmp(extension, ".js") != 0 ||
            is_excluded_script(resource->path)) {
            continue;
        }
        if (!evaluate_script(runtime, resource->path, FALSE, error)) {
            action_runtime_free(runtime);
            return NULL;
        }
    }

    GList *ids = json_object_get_members(controls);
    for (GList *item = ids; item != NULL; item = item->next) {
        JsonObject *control = json_object_get_object_member(controls, item->data);
        if (!json_object_has_member(control, "actions")) continue;
        JsonObject *actions = json_object_get_object_member(control, "actions");
        GList *events = json_object_get_members(actions);
        for (GList *event = events; event != NULL; event = event->next) {
            JsonObject *action = json_object_get_object_member(actions, event->data);
            const char *function = json_object_get_string_member(action, "function");
            if (!check_action_syntax(runtime, function, error)) {
                g_list_free(events);
                g_list_free(ids);
                action_runtime_free(runtime);
                return NULL;
            }
        }
        g_list_free(events);
    }
    g_list_free(ids);
    if (menus != NULL) {
        guint index;
        for (index = 0; index < json_array_get_length(menus); index++) {
            JsonObject *menu = json_node_get_object(json_array_get_element(menus, index));
            JsonArray *items = menu == NULL ? NULL : json_object_get_array_member(menu, "items");
            if (!load_menu_actions(runtime, items, error)) {
                action_runtime_free(runtime);
                return NULL;
            }
        }
    }
    return runtime;
}

void
action_runtime_register(ActionRuntime *runtime, const char *control_id, GtkWidget *widget)
{
    g_hash_table_replace(runtime->elements, g_strdup(control_id), widget);
    if (widget != NULL && control_id != NULL) {
        g_object_set_data_full(G_OBJECT(widget), "marino-control-id",
                               g_strdup(control_id), g_free);
    }
}

void
action_runtime_register_menu_group(ActionRuntime *runtime,
                                   const char *group,
                                   GSimpleAction *action)
{
    if (runtime == NULL || group == NULL || action == NULL) return;
    g_hash_table_insert(runtime->menu_groups, g_strdup(group), g_object_ref(action));
}

void
action_runtime_set_menu_choice(ActionRuntime *runtime,
                               const char *group,
                               const char *text)
{
    GSimpleAction *action;
    if (runtime == NULL || group == NULL || text == NULL) return;
    action = g_hash_table_lookup(runtime->menu_groups, group);
    if (action == NULL) return;
    g_simple_action_set_state(action, g_variant_new_string(text));
}

void
action_runtime_register_menu_item(ActionRuntime *runtime,
                                  const char *text,
                                  GSimpleAction *action)
{
    GPtrArray *items;
    if (runtime == NULL || runtime->menu_items == NULL || text == NULL ||
        text[0] == '\0' || action == NULL) {
        return;
    }
    items = g_hash_table_lookup(runtime->menu_items, text);
    if (items == NULL) {
        items = g_ptr_array_new_with_free_func(g_object_unref);
        g_hash_table_insert(runtime->menu_items, g_strdup(text), items);
    }
    g_ptr_array_add(items, g_object_ref(action));
}

void
action_runtime_set_menu_enabled(ActionRuntime *runtime,
                                const char *text,
                                gboolean enabled)
{
    GPtrArray *items;
    guint index;
    if (runtime == NULL || runtime->menu_items == NULL || text == NULL) return;
    items = g_hash_table_lookup(runtime->menu_items, text);
    if (items == NULL) return;
    for (index = 0; index < items->len; index++) {
        g_simple_action_set_enabled(g_ptr_array_index(items, index), enabled);
    }
}

static void
apply_clicked_text(ActionRuntime *runtime, const char *id)
{
    JsonObject *control;
    const char *type;
    const char *icon;
    const char *clicked;
    GtkWidget *widget;
    if (runtime->mutated_text != NULL &&
        g_hash_table_contains(runtime->mutated_text, id)) {
        return;
    }
    control = json_object_get_object_member(runtime->controls, id);
    if (control == NULL) return;
    type = json_object_get_string_member(control, "type");
    if (type == NULL || !g_str_equal(type, "button")) {
        return;
    }
    if (json_object_has_member(control, "icon")) {
        icon = json_object_get_string_member(control, "icon");
        if (icon != NULL && icon[0] != '\0') {
            return;
        }
    }
    clicked = json_object_has_member(control, "clickedText")
        ? json_object_get_string_member(control, "clickedText")
        : NULL;
    widget = get_element(runtime, id);
    if (clicked == NULL || widget == NULL || !GTK_IS_BUTTON(widget)) {
        return;
    }
    gtk_button_set_label(GTK_BUTTON(widget), clicked);
}

void
action_runtime_invoke(ActionRuntime *runtime,
                      const char *control_id,
                      const char *event_type)
{
    if (runtime == NULL || runtime->invoking) return;
    JsonObject *control = json_object_get_object_member(runtime->controls, control_id);
    if (!json_object_has_member(control, "actions")) return;
    JsonObject *actions = json_object_get_object_member(control, "actions");
    if (!json_object_has_member(actions, event_type)) return;
    JsonObject *action = json_object_get_object_member(actions, event_type);
    const char *source = json_object_get_string_member(action, "function");
    JSObjectRef event = new_event(runtime, control_id, event_type);
    JSValueRef exception = NULL;
    if (runtime->mutated_text != NULL) {
        g_hash_table_remove_all(runtime->mutated_text);
    }
    runtime->invoking = TRUE;
    call_action_source(runtime, source, event, &exception);
    runtime->invoking = FALSE;
    if (exception != NULL) {
        char *message = js_string(runtime->context, exception);
        char *status = g_strdup_printf("JavaScript action failed: %s", message);
        control_renderer_set_status(runtime->status, status);
        if (runtime->status == NULL) {
            show_message_box(runtime->window, "Script", status);
        }
        g_free(status);
        g_free(message);
        return;
    }
    if (g_str_equal(event_type, "click")) {
        apply_clicked_text(runtime, control_id);
    }
}

gboolean
action_runtime_reorder(ActionRuntime *runtime,
                       const char *control_id,
                       int from_index,
                       int index,
                       const char *place)
{
    JsonObject *control;
    JsonObject *actions;
    JsonObject *action;
    const char *source;
    JSObjectRef event;
    JSValueRef exception = NULL;
    JSValueRef result;
    gboolean accepted = FALSE;
    if (runtime == NULL || runtime->invoking || control_id == NULL) return FALSE;
    control = json_object_get_object_member(runtime->controls, control_id);
    if (control == NULL || !json_object_has_member(control, "actions")) return FALSE;
    actions = json_object_get_object_member(control, "actions");
    if (actions == NULL || !json_object_has_member(actions, "reorder")) return FALSE;
    action = json_object_get_object_member(actions, "reorder");
    source = action != NULL ? json_object_get_string_member(action, "function") : NULL;
    if (source == NULL) return FALSE;
    runtime->reorder_from = from_index;
    runtime->reorder_index = index;
    g_free(runtime->reorder_place);
    runtime->reorder_place = g_strdup(place != NULL ? place : "");
    event = new_event(runtime, control_id, "reorder");
    if (runtime->mutated_text != NULL) {
        g_hash_table_remove_all(runtime->mutated_text);
    }
    runtime->invoking = TRUE;
    result = call_action_source(runtime, source, event, &exception);
    runtime->invoking = FALSE;
    if (exception != NULL) {
        char *message = js_string(runtime->context, exception);
        char *status = g_strdup_printf("JavaScript action failed: %s", message);
        control_renderer_set_status(runtime->status, status);
        if (runtime->status == NULL) {
            show_message_box(runtime->window, "Script", status);
        }
        g_free(status);
        g_free(message);
        return FALSE;
    }
    if (result != NULL && !JSValueIsUndefined(runtime->context, result)) {
        accepted = JSValueToBoolean(runtime->context, result);
    }
    return accepted;
}

void
action_runtime_context(ActionRuntime *runtime,
                       const char *control_id,
                       int index)
{
    if (runtime == NULL || control_id == NULL) return;
    runtime->context_index = index;
    action_runtime_invoke(runtime, control_id, "context");
}

void
action_runtime_invoke_action(ActionRuntime *runtime, const char *function)
{
    JSObjectRef event;
    JSValueRef exception = NULL;
    char *message;
    char *status;
    if (runtime == NULL || runtime->invoking || function == NULL || function[0] == '\0') {
        return;
    }
    event = new_menu_event(runtime);
    if (runtime->mutated_text != NULL) {
        g_hash_table_remove_all(runtime->mutated_text);
    }
    runtime->invoking = TRUE;
    call_action_source(runtime, function, event, &exception);
    runtime->invoking = FALSE;
    if (exception == NULL) return;
    message = js_string(runtime->context, exception);
    status = g_strdup_printf("JavaScript action failed: %s", message);
    control_renderer_set_status(runtime->status, status);
    if (runtime->status == NULL) {
        show_message_box(runtime->window, "Script", status);
    }
    g_free(status);
    g_free(message);
}

static void
call_ready_handler(ActionRuntime *runtime, JSObjectRef handler)
{
    JSValueRef exception = NULL;
    JSObjectCallAsFunction(runtime->context, handler, NULL, 0, NULL, &exception);
    if (exception == NULL) return;
    char *message = js_string(runtime->context, exception);
    char *status = g_strdup_printf("JavaScript startup failed: %s", message);
    control_renderer_set_status(runtime->status, status);
    if (runtime->status == NULL) {
        show_message_box(runtime->window, "Script", status);
    }
    g_free(status);
    g_free(message);
}

void
action_runtime_notify_ready(ActionRuntime *runtime)
{
    guint index;
    if (runtime == NULL || runtime->ready_notified) return;
    runtime->ready_notified = TRUE;
    for (index = 0; index < runtime->ready_handlers->len; index++) {
        JSObjectRef handler = g_ptr_array_index(runtime->ready_handlers, index);
        call_ready_handler(runtime, handler);
        JSValueUnprotect(runtime->context, handler);
    }
    g_ptr_array_set_size(runtime->ready_handlers, 0);
}

static const char *
mapped_key_name(guint keyval)
{
    static char digit[2];
    static char letter[2];
    if (keyval >= GDK_KEY_0 && keyval <= GDK_KEY_9) {
        digit[0] = (char) ('0' + (int) (keyval - GDK_KEY_0));
        digit[1] = '\0';
        return digit;
    }
    if (keyval >= GDK_KEY_KP_0 && keyval <= GDK_KEY_KP_9) {
        digit[0] = (char) ('0' + (int) (keyval - GDK_KEY_KP_0));
        digit[1] = '\0';
        return digit;
    }
    if (keyval >= GDK_KEY_a && keyval <= GDK_KEY_z) {
        letter[0] = (char) ('a' + (int) (keyval - GDK_KEY_a));
        letter[1] = '\0';
        return letter;
    }
    if (keyval >= GDK_KEY_A && keyval <= GDK_KEY_Z) {
        letter[0] = (char) ('a' + (int) (keyval - GDK_KEY_A));
        letter[1] = '\0';
        return letter;
    }
    switch (keyval) {
    case GDK_KEY_Left: return "ArrowLeft";
    case GDK_KEY_Right: return "ArrowRight";
    case GDK_KEY_Up: return "ArrowUp";
    case GDK_KEY_Down: return "ArrowDown";
    case GDK_KEY_BackSpace: return "Backspace";
    case GDK_KEY_Delete: return "Delete";
    case GDK_KEY_Escape: return "Escape";
    default: return NULL;
    }
}

static const char *
snapshot_key_name(guint keyval)
{
    const char *mapped = mapped_key_name(keyval);
    if (mapped != NULL) return mapped;
    switch (keyval) {
    case GDK_KEY_space:
    case GDK_KEY_KP_Space: return "Space";
    case GDK_KEY_Return:
    case GDK_KEY_KP_Enter:
    case GDK_KEY_ISO_Enter: return "Enter";
    case GDK_KEY_Tab:
    case GDK_KEY_KP_Tab:
    case GDK_KEY_ISO_Left_Tab: return "Tab";
    case GDK_KEY_Shift_L:
    case GDK_KEY_Shift_R: return "Shift";
    case GDK_KEY_Control_L:
    case GDK_KEY_Control_R: return "Control";
    case GDK_KEY_Alt_L:
    case GDK_KEY_Alt_R: return "Alt";
    default: return NULL;
    }
}

static gboolean
focus_accepts_text(GtkWidget *widget)
{
    while (widget != NULL) {
        if (GTK_IS_EDITABLE(widget) || GTK_IS_TEXT_VIEW(widget) ||
            GTK_IS_DROP_DOWN(widget)) {
            return TRUE;
        }
        widget = gtk_widget_get_parent(widget);
    }
    return FALSE;
}

static gboolean
deliver_key(ActionRuntime *runtime, const char *key)
{
    gboolean consumed = FALSE;
    guint index;
    for (index = 0; index < runtime->key_handlers->len; index++) {
        JSObjectRef handler = g_ptr_array_index(runtime->key_handlers, index);
        JSObjectRef event = JSObjectMake(runtime->context, NULL, NULL);
        JSStringRef type_value = JSStringCreateWithUTF8CString("key");
        JSStringRef key_value = JSStringCreateWithUTF8CString(key);
        JSValueRef arguments[1];
        JSValueRef exception = NULL;
        JSValueRef result;
        set_property(runtime->context, event, "type",
                     JSValueMakeString(runtime->context, type_value));
        set_property(runtime->context, event, "key",
                     JSValueMakeString(runtime->context, key_value));
        JSStringRelease(type_value);
        JSStringRelease(key_value);
        arguments[0] = event;
        result = JSObjectCallAsFunction(runtime->context, handler, NULL, 1,
                                       arguments, &exception);
        if (exception != NULL) {
            char *message = js_string(runtime->context, exception);
            char *status = g_strdup_printf("JavaScript action failed: %s", message);
            control_renderer_set_status(runtime->status, status);
            if (runtime->status == NULL) {
                show_message_box(runtime->window, "Script", status);
            }
            g_free(status);
            g_free(message);
            continue;
        }
        if (JSValueIsBoolean(runtime->context, result) &&
            JSValueToBoolean(runtime->context, result)) {
            consumed = TRUE;
        }
    }
    return consumed;
}

static const char *
event_key_name(guint keyval, GdkModifierType state, char *buffer, size_t buffer_size)
{
    const char *base;
    gboolean alt = (state & GDK_ALT_MASK) != 0;
    gboolean ctrl = (state & GDK_CONTROL_MASK) != 0;
    if ((state & (GDK_SUPER_MASK | GDK_META_MASK)) != 0 || (alt && ctrl)) {
        return NULL;
    }
    base = mapped_key_name(keyval);
    if (base == NULL) return NULL;
    if (alt) {
        if ((state & GDK_SHIFT_MASK) != 0) {
            g_snprintf(buffer, buffer_size, "alt+shift+%s", base);
        } else {
            g_snprintf(buffer, buffer_size, "alt+%s", base);
        }
        return buffer;
    }
    if (!ctrl) return base;
    if ((state & GDK_SHIFT_MASK) != 0) {
        g_snprintf(buffer, buffer_size, "ctrl+shift+%s", base);
    } else {
        g_snprintf(buffer, buffer_size, "ctrl+%s", base);
    }
    return buffer;
}

static const char *
mouse_button_code(guint button)
{
    switch (button) {
    case 1: return "MouseLeft";
    case 2: return "MouseMiddle";
    case 3: return "MouseRight";
    case 8: return "MouseBack";
    case 9: return "MouseForward";
    default: return NULL;
    }
}

static void
note_snapshot_pointer(ActionRuntime *runtime, GdkEvent *event, gboolean down)
{
    double x = 0;
    double y = 0;
    if (runtime == NULL) return;
    if (!gdk_event_get_position(event, &x, &y)) {
        x = 0;
        y = 0;
    }
#if MARINO_CAP_GRAPHICS
    if (runtime->window != NULL) {
        graphics_view_control_point(GTK_WIDGET(runtime->window), x, y, &x, &y);
    }
#endif
    input_snapshot_note_pointer(0, x, y, down);
}

static gboolean
pointer_buttons_down(GdkEvent *event)
{
    GdkModifierType state = gdk_event_get_modifier_state(event);
    return (state & (GDK_BUTTON1_MASK | GDK_BUTTON2_MASK | GDK_BUTTON3_MASK |
                     GDK_BUTTON4_MASK | GDK_BUTTON5_MASK)) != 0;
}

static void
note_snapshot_wheel(GdkEvent *event)
{
    double dx = 0;
    double dy = 0;
    gdk_scroll_event_get_deltas(event, &dx, &dy);
    if (dx == 0.0 && dy == 0.0) {
        switch (gdk_scroll_event_get_direction(event)) {
        case GDK_SCROLL_UP:
            input_snapshot_note_wheel(0, 1);
            return;
        case GDK_SCROLL_DOWN:
            input_snapshot_note_wheel(0, -1);
            return;
        case GDK_SCROLL_LEFT:
            input_snapshot_note_wheel(-1, 0);
            return;
        case GDK_SCROLL_RIGHT:
            input_snapshot_note_wheel(1, 0);
            return;
        default:
            return;
        }
    }
    input_snapshot_note_wheel(dx, -dy);
}

static gboolean
on_pointer_event(GtkEventControllerLegacy *controller,
                 GdkEvent *event,
                 gpointer user_data)
{
    ActionRuntime *runtime = user_data;
    GdkEventType type;
    (void) controller;
    if (runtime == NULL || event == NULL) return GDK_EVENT_PROPAGATE;
    type = gdk_event_get_event_type(event);
    if (type == GDK_BUTTON_PRESS || type == GDK_BUTTON_RELEASE) {
        guint button = gdk_button_event_get_button(event);
        const char *name = mouse_button_code(button);
        gboolean down = type == GDK_BUTTON_PRESS;
        if (name != NULL) input_snapshot_note_key(name, down, TRUE);
        note_snapshot_pointer(runtime, event, down);
        /* Thumb buttons still reach api.onKey. Other buttons stay in the snapshot. */
        if (down && (button == 8 || button == 9)) {
            return deliver_key(runtime, name) ? GDK_EVENT_STOP : GDK_EVENT_PROPAGATE;
        }
        return GDK_EVENT_PROPAGATE;
    }
    if (type == GDK_MOTION_NOTIFY) {
        note_snapshot_pointer(runtime, event, pointer_buttons_down(event));
        return GDK_EVENT_PROPAGATE;
    }
    if (type == GDK_SCROLL) {
        note_snapshot_wheel(event);
        return GDK_EVENT_PROPAGATE;
    }
    return GDK_EVENT_PROPAGATE;
}

/* Shifted characters are not in the shortcut names. Vi needs the typed
 * character, and the editor still receives the key when no handler takes it. */
static const char *
editor_key_name(guint keyval, char *buffer, size_t buffer_size)
{
    gunichar ch;
    int bytes;
    switch (keyval) {
    case GDK_KEY_Escape: return "Escape";
    case GDK_KEY_BackSpace: return "Backspace";
    case GDK_KEY_Delete:
    case GDK_KEY_KP_Delete: return "Delete";
    case GDK_KEY_Return:
    case GDK_KEY_KP_Enter:
    case GDK_KEY_ISO_Enter: return "Enter";
    case GDK_KEY_Tab:
    case GDK_KEY_KP_Tab:
    case GDK_KEY_ISO_Left_Tab: return "Tab";
    case GDK_KEY_Left:
    case GDK_KEY_KP_Left: return "ArrowLeft";
    case GDK_KEY_Right:
    case GDK_KEY_KP_Right: return "ArrowRight";
    case GDK_KEY_Up:
    case GDK_KEY_KP_Up: return "ArrowUp";
    case GDK_KEY_Down:
    case GDK_KEY_KP_Down: return "ArrowDown";
    default:
        break;
    }
    ch = gdk_keyval_to_unicode(keyval);
    if (ch < 32 || ch == 127 || buffer_size < 8) return NULL;
    bytes = g_unichar_to_utf8(ch, buffer);
    if (bytes <= 0 || (size_t) bytes >= buffer_size) return NULL;
    buffer[bytes] = '\0';
    return buffer;
}

void
action_runtime_set_plain_keys(ActionRuntime *runtime,
                              const char *control_id,
                              gboolean enabled)
{
    if (runtime == NULL || runtime->plain_keys == NULL || control_id == NULL) return;
    if (enabled) {
        g_hash_table_replace(runtime->plain_keys, g_strdup(control_id), GINT_TO_POINTER(1));
    } else {
        g_hash_table_remove(runtime->plain_keys, control_id);
    }
}

static gboolean
focused_has_plain_keys(ActionRuntime *runtime)
{
    char *id;
    gboolean enabled;
    if (runtime == NULL || runtime->plain_keys == NULL) return FALSE;
    id = focused_control_id(runtime);
    enabled = id != NULL && id[0] != '\0' &&
        g_hash_table_contains(runtime->plain_keys, id);
    g_free(id);
    return enabled;
}

static gboolean
snapshot_key_visible(ActionRuntime *runtime, GdkModifierType state)
{
    gboolean modified =
        (state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK | GDK_META_MASK)) != 0;
    gboolean typing = runtime->window != NULL &&
        focus_accepts_text(gtk_window_get_focus(runtime->window));
    if (typing && !modified && !(runtime->vi_keys || focused_has_plain_keys(runtime))) {
        return FALSE;
    }
    return TRUE;
}

static void
note_snapshot_key(ActionRuntime *runtime, guint keyval, GdkModifierType state, gboolean down)
{
    const char *code = snapshot_key_name(keyval);
    char copy[64];
    if (runtime == NULL || code == NULL) return;
    g_strlcpy(copy, code, sizeof copy);
    input_snapshot_note_key(copy, down, snapshot_key_visible(runtime, state));
}

static gboolean
on_key_pressed(GtkEventControllerKey *controller,
               guint keyval,
               guint keycode,
               GdkModifierType state,
               gpointer user_data)
{
    ActionRuntime *runtime = user_data;
    char shortcut[64];
    const char *name;
    (void) controller;
    (void) keycode;
    if (runtime == NULL) return FALSE;
    note_snapshot_key(runtime, keyval, state, TRUE);
    if ((state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK | GDK_META_MASK)) == 0 &&
        runtime->window != NULL &&
        focus_accepts_text(gtk_window_get_focus(runtime->window)) &&
        (runtime->vi_keys || focused_has_plain_keys(runtime))) {
        const char *editor = editor_key_name(keyval, shortcut, sizeof shortcut);
        if (editor != NULL && runtime->key_handlers != NULL &&
            runtime->key_handlers->len > 0 &&
            deliver_key(runtime, editor)) {
            return TRUE;
        }
        return FALSE;
    }
    if (runtime->key_handlers == NULL || runtime->key_handlers->len == 0) return FALSE;
    name = event_key_name(keyval, state, shortcut, sizeof shortcut);
    if (name == NULL) return FALSE;
    if ((state & (GDK_CONTROL_MASK | GDK_ALT_MASK)) == 0 &&
        runtime->window != NULL &&
        focus_accepts_text(gtk_window_get_focus(runtime->window))) {
        return FALSE;
    }
    return deliver_key(runtime, name);
}

static gboolean
on_key_released(GtkEventControllerKey *controller,
                guint keyval,
                guint keycode,
                GdkModifierType state,
                gpointer user_data)
{
    (void) controller;
    (void) keycode;
    note_snapshot_key(user_data, keyval, state, FALSE);
    return GDK_EVENT_PROPAGATE;
}

GtkWindow *
action_runtime_window(const ActionRuntime *runtime)
{
    return runtime == NULL ? NULL : runtime->window;
}

void
action_runtime_set_window(ActionRuntime *runtime, GtkWindow *window)
{
    if (runtime == NULL) return;
    runtime->window = window;
#if MARINO_CAP_FILE
    file_client_set_window(runtime->file, window);
#endif
#if MARINO_CAP_WORKSPACE
    workspace_client_set_window(runtime->workspace, window);
#endif
    if (window != NULL && !runtime->keys_attached) {
        GtkEventController *keys = gtk_event_controller_key_new();
        GtkEventController *pointer = gtk_event_controller_legacy_new();
        gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
        gtk_event_controller_set_propagation_phase(pointer, GTK_PHASE_CAPTURE);
        g_signal_connect(keys, "key-pressed", G_CALLBACK(on_key_pressed), runtime);
        g_signal_connect(keys, "key-released", G_CALLBACK(on_key_released), runtime);
        g_signal_connect(pointer, "event", G_CALLBACK(on_pointer_event), runtime);
        gtk_widget_add_controller(GTK_WIDGET(window), keys);
        gtk_widget_add_controller(GTK_WIDGET(window), pointer);
        runtime->keys_attached = TRUE;
    }
}

void
action_runtime_set_container(ActionRuntime *runtime,
                             GtkWidget *container,
                             gboolean centered)
{
    if (runtime == NULL) return;
    runtime->container = container;
    runtime->centered = centered;
}

void
action_runtime_deliver_oauth(ActionRuntime *runtime, const char *uri)
{
#if MARINO_CAP_OAUTH
    if (runtime == NULL || runtime->oauth == NULL || uri == NULL) return;
    oauth_client_deliver(runtime->oauth, uri);
#else
    (void) runtime;
    (void) uri;
#endif
}

void
action_runtime_free(gpointer data)
{
    ActionRuntime *runtime = data;
    if (runtime == NULL) return;
    if (runtime->busy_idle != 0) {
        g_source_remove(runtime->busy_idle);
        runtime->busy_idle = 0;
    }
    g_free(runtime->busy_message);
    while (runtime->confirm_requests != NULL) {
        ConfirmRequest *request = runtime->confirm_requests->data;
        confirm_request_clear(request);
    }
    while (runtime->color_requests != NULL) {
        ColorRequest *request = runtime->color_requests->data;
        color_request_clear(request);
    }
#if MARINO_CAP_CRYPTO
    crypto_client_free(runtime->crypto);
#endif
#if MARINO_CAP_FILE
    file_client_free(runtime->file);
#endif
#if MARINO_CAP_WORKSPACE
    workspace_client_free(runtime->workspace);
#endif
#if MARINO_CAP_HTTP
    http_client_free(runtime->http);
#endif
#if MARINO_CAP_OAUTH
    oauth_client_free(runtime->oauth);
#endif
    if (runtime->ready_handlers != NULL) {
        guint index;
        for (index = 0; index < runtime->ready_handlers->len; index++) {
            JSValueUnprotect(runtime->context,
                             g_ptr_array_index(runtime->ready_handlers, index));
        }
        g_ptr_array_free(runtime->ready_handlers, TRUE);
    }
    if (runtime->key_handlers != NULL) {
        guint index;
        for (index = 0; index < runtime->key_handlers->len; index++) {
            JSValueUnprotect(runtime->context,
                             g_ptr_array_index(runtime->key_handlers, index));
        }
        g_ptr_array_free(runtime->key_handlers, TRUE);
    }
    interval_clear_all(runtime);
    drop_clipboard_requests(runtime);
    if (runtime->plain_keys != NULL) {
        g_hash_table_unref(runtime->plain_keys);
    }
    if (runtime->mutated_text != NULL) {
        g_hash_table_unref(runtime->mutated_text);
    }
    if (runtime->pending_visibility != NULL) {
        g_hash_table_unref(runtime->pending_visibility);
    }
    if (runtime->menu_groups != NULL) {
        g_hash_table_unref(runtime->menu_groups);
    }
    if (runtime->menu_items != NULL) {
        g_hash_table_unref(runtime->menu_items);
    }
    JSGlobalContextRelease(runtime->context);
    json_object_unref(runtime->controls);
    g_hash_table_unref(runtime->elements);
    g_hash_table_unref(runtime->loaded_files);
    g_free(runtime->reorder_place);
    g_free(runtime);
}
