#include "action_runtime.h"

#include "marino_capabilities.h"
#include "control_renderer.h"
#include "javascript_highlight.h"
#include "embedded_resources.h"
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
#if MARINO_CAP_GRAPHICS
#include "graphics_api.h"
#endif
#if MARINO_CAP_WORKSPACE
#include "workspace_client.h"
#endif

#include <JavaScriptCore/JavaScript.h>
#include <gdk/gdkkeysyms.h>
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
    GPtrArray *ready_handlers;
    GPtrArray *key_handlers;
    GHashTable *mutated_text;
    gboolean keys_attached;
    gboolean ready_notified;
    gboolean invoking;
    int updating;
    GtkWidget *busy_cover;
    GtkWidget *busy_label;
    char *busy_message;
    guint busy_idle;
    GSList *confirm_requests;
};

#define DOM_CALLBACK(name) \
    static JSValueRef name(JSContextRef, JSObjectRef, JSObjectRef, size_t, \
                           const JSValueRef[], JSValueRef *)
DOM_CALLBACK(dom_get_text);
DOM_CALLBACK(dom_set_text);
DOM_CALLBACK(dom_set_image);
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
DOM_CALLBACK(dom_set_script_indent);
DOM_CALLBACK(dom_set_menu_choice);
DOM_CALLBACK(dom_add_panel);
DOM_CALLBACK(dom_remove_panel);
DOM_CALLBACK(dom_set_options);
DOM_CALLBACK(dom_get_selected_index);
#undef DOM_CALLBACK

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
#endif

static JSStaticFunction api_functions[] = {
    { "platform", api_platform, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "messageBox", api_message_box, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "quit", api_quit, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "confirm", api_confirm, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setBusy", api_set_busy, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "onReady", api_on_ready, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "onKey", api_on_key, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

#if MARINO_CAP_SOUND
static JSStaticFunction sound_functions[] = {
    { "play", sound_play, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};
#endif

static JSStaticFunction dom_functions[] = {
    { "getText", dom_get_text, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setText", dom_set_text, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setImage", dom_set_image, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setWireframe", dom_set_wireframe, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setBackground", dom_set_background, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setForeground", dom_set_foreground, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setVisible", dom_set_visible, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "getValue", dom_get_value, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setValue", dom_set_value, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "reviseText", dom_revise_text, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "getChecked", dom_get_checked, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setChecked", dom_set_checked, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "getSecure", dom_get_secure, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setSecure", dom_set_secure, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setStatus", dom_set_status, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setScriptIndent", dom_set_script_indent, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setMenuChoice", dom_set_menu_choice, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "addPanel", dom_add_panel, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "removePanel", dom_remove_panel, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setOptions", dom_set_options, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "getSelectedIndex", dom_get_selected_index, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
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

static GtkWidget *
get_element(ActionRuntime *runtime, const char *id)
{
    GtkWidget *widget = g_hash_table_lookup(runtime->elements, id);
    return widget;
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
    if (GTK_IS_WINDOW(widget)) {
        if (JSValueToBoolean(context, arguments[1])) {
            gtk_window_present(GTK_WINDOW(widget));
        } else {
            gtk_widget_set_visible(widget, FALSE);
        }
    } else {
        gtk_widget_set_visible(widget, JSValueToBoolean(context, arguments[1]));
    }
    g_free(id);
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
            (g_str_equal(type, "panel") || g_str_equal(type, "scrollPanel"))) {
            JsonArray *children = json_object_get_array_member(spec, "children");
            for (guint index = 0; index < json_array_get_length(children); index++) {
                unregister_tree(runtime, json_node_get_string(
                    json_array_get_element(children, index)));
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
    return event;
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
                    const char *file,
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
                "Action script in %s is not valid JavaScript: %s", file, message);
    g_free(message);
    return FALSE;
}

static void
call_action_source(ActionRuntime *runtime,
                   const char *source,
                   JSObjectRef event,
                   JSValueRef *exception)
{
    char *program = wrap_action_source(source);
    JSStringRef script = JSStringCreateWithUTF8CString(program);
    JSValueRef value = JSEvaluateScript(runtime->context, script, NULL, NULL, 1, exception);
    JSStringRelease(script);
    g_free(program);
    if (*exception != NULL || value == NULL) {
        return;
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
        return;
    }
    JSValueProtect(runtime->context, handler);
    JSValueRef arguments[] = { event };
    JSObjectCallAsFunction(runtime->context, handler, NULL, 1, arguments, exception);
    JSValueUnprotect(runtime->context, handler);
}

static gboolean
load_action_file(ActionRuntime *runtime,
                 const char *file,
                 const char *source,
                 GError **error)
{
    if (!evaluate_script(runtime, file, TRUE, error)) {
        return FALSE;
    }
    return check_action_syntax(runtime, file, source, error);
}

static gboolean
load_menu_actions(ActionRuntime *runtime, JsonArray *items, GError **error)
{
    guint index;
    if (items == NULL) return TRUE;
    for (index = 0; index < json_array_get_length(items); index++) {
        JsonObject *item = json_node_get_object(json_array_get_element(items, index));
        JsonObject *action;
        const char *file;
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
        file = json_object_get_string_member(action, "file");
        function = json_object_get_string_member(action, "function");
        if (!load_action_file(runtime, file, function, error)) return FALSE;
    }
    return TRUE;
}

ActionRuntime *
action_runtime_new(JsonObject *controls,
                   JsonArray *scripts,
                   JsonArray *menus,
                   GtkWidget *status,
                   GError **error)
{
    ActionRuntime *runtime = g_new0(ActionRuntime, 1);
    runtime->ready_handlers = g_ptr_array_new();
    runtime->key_handlers = g_ptr_array_new();
    runtime->mutated_text = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    runtime->context = JSGlobalContextCreate(NULL);
    runtime->controls = json_object_ref(controls);
    runtime->status = status;
    runtime->elements = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    runtime->loaded_files = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    runtime->menu_groups = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_object_unref);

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

#if MARINO_CAP_GRAPHICS
    graphics_api_install(runtime->context, api);
#endif

    if (scripts != NULL) {
        for (guint index = 0; index < json_array_get_length(scripts); index++) {
            const char *file = json_array_get_string_element(scripts, index);
            if (file == NULL || *file == '\0' ||
                !evaluate_script(runtime, file, FALSE, error)) {
                if (error != NULL && *error == NULL) {
                    g_set_error(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT,
                                "scripts must contain non-empty paths");
                }
                action_runtime_free(runtime);
                return NULL;
            }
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
            const char *file = json_object_get_string_member(action, "file");
            const char *function = json_object_get_string_member(action, "function");
            if (!load_action_file(runtime, file, function, error)) {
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
    if ((state & (GDK_ALT_MASK | GDK_SUPER_MASK | GDK_META_MASK)) != 0) {
        return NULL;
    }
    base = mapped_key_name(keyval);
    if (base == NULL) return NULL;
    if ((state & GDK_CONTROL_MASK) == 0) return base;
    if ((state & GDK_SHIFT_MASK) != 0) {
        g_snprintf(buffer, buffer_size, "ctrl+shift+%s", base);
    } else {
        g_snprintf(buffer, buffer_size, "ctrl+%s", base);
    }
    return buffer;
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
    if (runtime == NULL || runtime->key_handlers == NULL ||
        runtime->key_handlers->len == 0) {
        return FALSE;
    }
    name = event_key_name(keyval, state, shortcut, sizeof shortcut);
    if (name == NULL) return FALSE;
    if ((state & GDK_CONTROL_MASK) == 0 &&
        runtime->window != NULL &&
        focus_accepts_text(gtk_window_get_focus(runtime->window))) {
        return FALSE;
    }
    return deliver_key(runtime, name);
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
        GtkEventController *controller = gtk_event_controller_key_new();
        gtk_event_controller_set_propagation_phase(controller, GTK_PHASE_CAPTURE);
        g_signal_connect(controller, "key-pressed", G_CALLBACK(on_key_pressed), runtime);
        gtk_widget_add_controller(GTK_WIDGET(window), controller);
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
    if (runtime->mutated_text != NULL) {
        g_hash_table_unref(runtime->mutated_text);
    }
    if (runtime->menu_groups != NULL) {
        g_hash_table_unref(runtime->menu_groups);
    }
    JSGlobalContextRelease(runtime->context);
    json_object_unref(runtime->controls);
    g_hash_table_unref(runtime->elements);
    g_hash_table_unref(runtime->loaded_files);
    g_free(runtime);
}
