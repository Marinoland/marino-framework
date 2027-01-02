#include "graphics_api.h"

#include "control_renderer.h"
#include "embedded_resources.h"
#include "graphics_scene.h"
#include "graphics_schema.h"
#include "graphics_view.h"

#include <limits.h>
#include <math.h>
#include <string.h>

/* Camera fields reuse the shared descriptor: X/Y/Z are the eye, ROTATION_X/Y/Z
 * are the target, and ROTATION is the vertical field of view in degrees. */

typedef struct {
    JSContextRef context;
    JSObjectRef stage;
    JSObjectRef frame;
    JSObjectRef pointer;
    GraphicsView *view;
    char *id;
    gboolean dead;
    gboolean script_reported;
    gboolean play_stage;
    GraphicsViewHandlers saved_handlers;
    GHashTable *behaviors;
} GraphicsBinding;

static JSClassRef stage_class = NULL;

static char *js_string(JSContextRef context, JSValueRef value);
static void set_exception(JSContextRef context, JSValueRef *exception, const char *message);
static void format_color(const float color[4], char *out, size_t out_size);
static const char *commit_world(GraphicsView *view);
static const char *place_runtime(GraphicsView *view, gboolean mesh, const GraphicsDesc *desc,
                                 const char *shape);

static void
release_callback(GraphicsBinding *binding, JSObjectRef *slot)
{
    if (binding == NULL || slot == NULL || *slot == NULL || binding->context == NULL) {
        if (slot != NULL) *slot = NULL;
        return;
    }
    JSValueUnprotect(binding->context, *slot);
    *slot = NULL;
}

static void
release_behaviors(GraphicsBinding *binding)
{
    GHashTableIter iter;
    gpointer value;
    if (binding == NULL || binding->behaviors == NULL) return;
    g_hash_table_iter_init(&iter, binding->behaviors);
    while (g_hash_table_iter_next(&iter, NULL, &value)) {
        if (binding->context != NULL && value != NULL) {
            JSValueUnprotect(binding->context, (JSObjectRef) value);
        }
    }
    g_hash_table_destroy(binding->behaviors);
    binding->behaviors = NULL;
}

static void
binding_detach(gpointer data)
{
    GraphicsBinding *binding = data;
    if (binding == NULL) return;
    binding->dead = TRUE;
    if (binding->view != NULL) {
        if (binding->play_stage) {
            graphics_view_restore_handlers(binding->view, &binding->saved_handlers);
        } else {
            graphics_view_set_script_invoke(binding->view, NULL, NULL);
        }
    }
    binding->view = NULL;
    release_callback(binding, &binding->frame);
    release_callback(binding, &binding->pointer);
}

static void
stage_finalize(JSObjectRef object)
{
    GraphicsBinding *binding = JSObjectGetPrivate(object);
    GraphicsView *view;
    if (binding == NULL) return;
    view = binding->view;
    binding->dead = TRUE;
    if (view != NULL) {
        if (binding->play_stage) {
            graphics_view_restore_handlers(view, &binding->saved_handlers);
        } else {
            graphics_view_set_script_invoke(view, NULL, NULL);
            graphics_view_set_handlers(view, NULL, NULL, NULL, NULL, NULL);
        }
    }
    binding->view = NULL;
    release_callback(binding, &binding->frame);
    release_callback(binding, &binding->pointer);
    release_behaviors(binding);
    g_free(binding->id);
    g_free(binding);
    JSObjectSetPrivate(object, NULL);
}

static GtkWindow *
front_window(void)
{
    GList *list = gtk_window_list_toplevels();
    GtkWindow *window = NULL;
    for (GList *item = list; item != NULL; item = item->next) {
        if (GTK_IS_WINDOW(item->data)) {
            window = GTK_WINDOW(item->data);
            break;
        }
    }
    g_list_free(list);
    return window;
}

static void
show_script_dialog(const char *detail)
{
    GtkWindow *window = front_window();
    GtkAlertDialog *dialog = gtk_alert_dialog_new("%s", "Script");
    const char *buttons[] = { "OK", NULL };
    gtk_alert_dialog_set_detail(dialog, detail != NULL ? detail : "");
    gtk_alert_dialog_set_modal(dialog, TRUE);
    gtk_alert_dialog_set_buttons(dialog, buttons);
    gtk_alert_dialog_set_default_button(dialog, 0);
    gtk_alert_dialog_set_cancel_button(dialog, 0);
    gtk_alert_dialog_show(dialog, window);
    control_renderer_use_pointing_hand_on_windows();
    g_object_unref(dialog);
}

static void
report_script(GraphicsBinding *binding, const char *message)
{
    if (binding == NULL || binding->script_reported) return;
    binding->script_reported = TRUE;
    show_script_dialog(message);
}

static void
on_report(gpointer data, const char *message)
{
    (void) data;
    show_script_dialog(message);
}

static JSObjectRef
make_object(JSContextRef context)
{
    return JSObjectMake(context, NULL, NULL);
}

static void
set_property(JSContextRef context, JSObjectRef object, const char *name, JSValueRef value)
{
    JSStringRef property = JSStringCreateWithUTF8CString(name);
    JSObjectSetProperty(context, object, property, value, kJSPropertyAttributeNone, NULL);
    JSStringRelease(property);
}

static void
set_number(JSContextRef context, JSObjectRef object, const char *name, double value)
{
    set_property(context, object, name, JSValueMakeNumber(context, value));
}

static void
on_frame(gpointer data, double time, int width, int height)
{
    GraphicsBinding *binding = data;
    JSObjectRef frame;
    JSValueRef argument;
    JSValueRef exception = NULL;
    if (binding == NULL || binding->dead || binding->frame == NULL) return;
    frame = make_object(binding->context);
    set_number(binding->context, frame, "time", time);
    set_number(binding->context, frame, "width", width);
    set_number(binding->context, frame, "height", height);
    argument = frame;
    JSObjectCallAsFunction(binding->context, binding->frame, NULL, 1, &argument, &exception);
    if (exception != NULL) {
        char *message = js_string(binding->context, exception);
        release_callback(binding, &binding->frame);
        if (binding->view != NULL) graphics_view_set_animating(binding->view, FALSE);
        report_script(binding, message);
        g_free(message);
    }
}

static void
on_pointer(gpointer data, const char *type, double x, double y)
{
    GraphicsBinding *binding = data;
    JSObjectRef event;
    JSStringRef type_string;
    JSValueRef argument;
    JSValueRef exception = NULL;
    if (binding == NULL || binding->dead || binding->pointer == NULL) return;
    event = make_object(binding->context);
    type_string = JSStringCreateWithUTF8CString(type != NULL ? type : "");
    set_property(binding->context, event, "type", JSValueMakeString(binding->context, type_string));
    JSStringRelease(type_string);
    set_number(binding->context, event, "x", x);
    set_number(binding->context, event, "y", y);
    set_number(binding->context, event, "pointerId", 0);
    argument = event;
    JSObjectCallAsFunction(binding->context, binding->pointer, NULL, 1, &argument, &exception);
    if (exception != NULL) {
        char *message = js_string(binding->context, exception);
        release_callback(binding, &binding->pointer);
        report_script(binding, message);
        g_free(message);
    }
}

static char *
js_string(JSContextRef context, JSValueRef value)
{
    JSStringRef string = JSValueToStringCopy(context, value, NULL);
    size_t size;
    char *result;
    if (string == NULL) return g_strdup("");
    size = JSStringGetMaximumUTF8CStringSize(string);
    result = g_malloc(size);
    JSStringGetUTF8CString(string, result, size);
    JSStringRelease(string);
    return result;
}

static void
set_exception(JSContextRef context, JSValueRef *exception, const char *message)
{
    JSStringRef string;
    if (exception == NULL) return;
    string = JSStringCreateWithUTF8CString(message != NULL ? message : "");
    *exception = JSValueMakeString(context, string);
    JSStringRelease(string);
}

static gboolean
throw_status(JSContextRef context, JSValueRef *exception, const char *error, const char *id)
{
    char *message;
    if (error == NULL) return TRUE;
    if (id != NULL && g_str_equal(error, "A graphics object with that id already exists.")) {
        message = g_strdup_printf("A graphics object with id '%s' already exists.", id);
    } else if (id != NULL && g_str_equal(error, "No graphics object with that id.")) {
        message = g_strdup_printf("No graphics object with id '%s'.", id);
    } else {
        message = g_strdup(error);
    }
    set_exception(context, exception, message);
    g_free(message);
    return FALSE;
}

static gboolean
require_live(JSContextRef context, JSObjectRef object, GraphicsBinding **binding,
             JSValueRef *exception)
{
    *binding = JSObjectGetPrivate(object);
    if (*binding == NULL || (*binding)->dead || (*binding)->view == NULL ||
        graphics_view_failed((*binding)->view)) {
        set_exception(context, exception, "Graphics is unavailable.");
        return FALSE;
    }
    return TRUE;
}

static gboolean
value_is_object(JSContextRef context, JSValueRef value)
{
    return value != NULL && !JSValueIsNull(context, value) &&
        !JSValueIsUndefined(context, value) && JSValueIsObject(context, value) &&
        !JSValueIsArray(context, value);
}

typedef enum {
    FIELD_ABSENT,
    FIELD_OK,
    FIELD_BAD
} FieldStatus;

static gboolean
has_property(JSContextRef context, JSObjectRef object, const char *name)
{
    JSStringRef property = JSStringCreateWithUTF8CString(name);
    gboolean present = JSObjectHasProperty(context, object, property);
    JSStringRelease(property);
    return present;
}

static JSValueRef
get_property(JSContextRef context, JSObjectRef object, const char *name)
{
    JSStringRef property = JSStringCreateWithUTF8CString(name);
    JSValueRef value = JSObjectGetProperty(context, object, property, NULL);
    JSStringRelease(property);
    return value;
}

static FieldStatus
read_number(JSContextRef context, JSObjectRef object, const char *name,
            double *out, JSValueRef *exception)
{
    JSValueRef value;
    double number;
    char *message;
    if (!has_property(context, object, name)) return FIELD_ABSENT;
    value = get_property(context, object, name);
    if (JSValueIsUndefined(context, value)) return FIELD_ABSENT;
    if (!JSValueIsNumber(context, value)) {
        message = g_strdup_printf("%s must be a finite number.", name);
        set_exception(context, exception, message);
        g_free(message);
        return FIELD_BAD;
    }
    number = JSValueToNumber(context, value, NULL);
    if (!isfinite(number)) {
        message = g_strdup_printf("%s must be a finite number.", name);
        set_exception(context, exception, message);
        g_free(message);
        return FIELD_BAD;
    }
    *out = number;
    return FIELD_OK;
}

static FieldStatus
read_boolean(JSContextRef context, JSObjectRef object, const char *name,
             gboolean *out, JSValueRef *exception)
{
    JSValueRef value;
    char *message;
    if (!has_property(context, object, name)) return FIELD_ABSENT;
    value = get_property(context, object, name);
    if (JSValueIsUndefined(context, value)) return FIELD_ABSENT;
    if (!JSValueIsBoolean(context, value)) {
        message = g_strdup_printf("%s must be a boolean.", name);
        set_exception(context, exception, message);
        g_free(message);
        return FIELD_BAD;
    }
    *out = JSValueToBoolean(context, value);
    return FIELD_OK;
}

static gboolean
parse_color(const char *text, float color[4])
{
    size_t length;
    unsigned long value;
    char *end = NULL;
    if (text == NULL || text[0] != '#') return FALSE;
    length = strlen(text);
    if (length != 7 && length != 9) return FALSE;
    for (size_t index = 1; index < length; index++) {
        if (!g_ascii_isxdigit(text[index])) return FALSE;
    }
    value = strtoul(text + 1, &end, 16);
    if (end == NULL || *end != '\0') return FALSE;
    if (length == 7) {
        color[0] = ((value >> 16) & 255) / 255.0f;
        color[1] = ((value >> 8) & 255) / 255.0f;
        color[2] = (value & 255) / 255.0f;
        color[3] = 1.0f;
    } else {
        color[0] = ((value >> 24) & 255) / 255.0f;
        color[1] = ((value >> 16) & 255) / 255.0f;
        color[2] = ((value >> 8) & 255) / 255.0f;
        color[3] = (value & 255) / 255.0f;
    }
    return TRUE;
}

static FieldStatus
read_color(JSContextRef context, JSObjectRef object, float color[4], JSValueRef *exception)
{
    JSValueRef value;
    char *text;
    gboolean parsed;
    if (!has_property(context, object, "color")) return FIELD_ABSENT;
    value = get_property(context, object, "color");
    if (JSValueIsUndefined(context, value)) return FIELD_ABSENT;
    if (!JSValueIsString(context, value)) {
        set_exception(context, exception, "color must be #RRGGBB or #RRGGBBAA.");
        return FIELD_BAD;
    }
    text = js_string(context, value);
    parsed = parse_color(text, color);
    g_free(text);
    if (!parsed) {
        set_exception(context, exception, "color must be #RRGGBB or #RRGGBBAA.");
        return FIELD_BAD;
    }
    return FIELD_OK;
}

static FieldStatus
read_image(JSContextRef context, JSObjectRef object, char **image, JSValueRef *exception)
{
    JSValueRef value;
    *image = NULL;
    if (!has_property(context, object, "image")) return FIELD_ABSENT;
    value = get_property(context, object, "image");
    if (JSValueIsUndefined(context, value)) return FIELD_ABSENT;
    if (!JSValueIsString(context, value)) {
        set_exception(context, exception, "image must be a string.");
        return FIELD_BAD;
    }
    *image = js_string(context, value);
    if (*image == NULL) {
        set_exception(context, exception, "image must be a string.");
        return FIELD_BAD;
    }
    return FIELD_OK;
}

static gboolean
read_id(JSContextRef context, JSObjectRef object, char **id, JSValueRef *exception)
{
    JSValueRef value;
    if (!has_property(context, object, "id")) {
        set_exception(context, exception, "A graphics object requires a non-empty id.");
        return FALSE;
    }
    value = get_property(context, object, "id");
    if (!JSValueIsString(context, value)) {
        set_exception(context, exception, "A graphics object requires a non-empty id.");
        return FALSE;
    }
    *id = js_string(context, value);
    if (*id == NULL || (*id)[0] == '\0') {
        set_exception(context, exception, "A graphics object requires a non-empty id.");
        g_free(*id);
        *id = NULL;
        return FALSE;
    }
    return TRUE;
}

static gboolean
fill_number(JSContextRef context, JSObjectRef object, const char *name, unsigned bit,
            double fallback, double *slot, unsigned *fields, JSValueRef *exception)
{
    FieldStatus status = read_number(context, object, name, slot, exception);
    if (status == FIELD_BAD) return FALSE;
    if (status == FIELD_ABSENT) {
        *slot = fallback;
        return TRUE;
    }
    *fields |= bit;
    return TRUE;
}

static void
white(float color[4])
{
    color[0] = color[1] = color[2] = color[3] = 1.0f;
}

static FieldStatus
read_tag_field(JSContextRef context, JSObjectRef source, char **tag, JSValueRef *exception)
{
    JSValueRef value;
    *tag = NULL;
    if (!has_property(context, source, "tag")) return FIELD_ABSENT;
    value = get_property(context, source, "tag");
    if (JSValueIsUndefined(context, value)) return FIELD_ABSENT;
    if (!JSValueIsString(context, value)) {
        set_exception(context, exception, "tag must be a string.");
        return FIELD_BAD;
    }
    *tag = js_string(context, value);
    if (*tag == NULL) {
        set_exception(context, exception, "tag must be a string.");
        return FIELD_BAD;
    }
    return FIELD_OK;
}

static FieldStatus
read_layer_field(JSContextRef context, JSObjectRef source, int *layer, JSValueRef *exception)
{
    JSValueRef value;
    double number;
    if (!has_property(context, source, "layer")) return FIELD_ABSENT;
    value = get_property(context, source, "layer");
    if (JSValueIsUndefined(context, value)) return FIELD_ABSENT;
    if (!JSValueIsNumber(context, value)) {
        set_exception(context, exception, "layer must be an integer from 0 through 31.");
        return FIELD_BAD;
    }
    number = JSValueToNumber(context, value, NULL);
    if (!isfinite(number) || number != floor(number) || number < 0.0 || number > 31.0) {
        set_exception(context, exception, "layer must be an integer from 0 through 31.");
        return FIELD_BAD;
    }
    *layer = (int) number;
    return FIELD_OK;
}

static gboolean
read_identity_fields(JSContextRef context, JSObjectRef source, GraphicsDesc *desc,
                     char **tag, JSValueRef *exception)
{
    FieldStatus status;
    int layer = 0;
    status = read_tag_field(context, source, tag, exception);
    if (status == FIELD_BAD) return FALSE;
    if (status == FIELD_OK) {
        desc->tag = *tag;
        desc->fields |= GRAPHICS_TAG;
    }
    status = read_layer_field(context, source, &layer, exception);
    if (status == FIELD_BAD) return FALSE;
    if (status == FIELD_OK) {
        desc->layer = layer;
        desc->fields |= GRAPHICS_LAYER;
    }
    return TRUE;
}

static gboolean
read_enabled_field(JSContextRef context, JSObjectRef source, GraphicsDesc *desc, JSValueRef *exception)
{
    gboolean enabled = TRUE;
    FieldStatus status = read_boolean(context, source, "enabled", &enabled, exception);
    if (status == FIELD_BAD) return FALSE;
    if (status == FIELD_OK) {
        desc->enabled = enabled;
        desc->fields |= GRAPHICS_ENABLED;
    }
    return TRUE;
}

static JSValueRef
stage_sprite(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    JSObjectRef source;
    GraphicsDesc desc;
    char *id = NULL;
    FieldStatus color_status;
    FieldStatus circle_status;
    FieldStatus image_status;
    gboolean circle = FALSE;
    char *image = NULL;
    char *tag = NULL;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 1 || !value_is_object(context, arguments[0])) {
        set_exception(context, exception, "sprite requires an object.");
        return JSValueMakeUndefined(context);
    }
    source = JSValueToObject(context, arguments[0], NULL);
    memset(&desc, 0, sizeof desc);
    white(desc.color);
    if (!read_id(context, source, &id, exception)) return JSValueMakeUndefined(context);
    desc.id = id;
    if (!fill_number(context, source, "x", GRAPHICS_X, 0, &desc.x, &desc.fields, exception) ||
        !fill_number(context, source, "y", GRAPHICS_Y, 0, &desc.y, &desc.fields, exception) ||
        !fill_number(context, source, "width", GRAPHICS_WIDTH, 32, &desc.width, &desc.fields, exception) ||
        !fill_number(context, source, "height", GRAPHICS_HEIGHT, 32, &desc.height, &desc.fields, exception) ||
        !fill_number(context, source, "rotation", GRAPHICS_ROTATION, 0, &desc.rotation, &desc.fields, exception) ||
        !fill_number(context, source, "anchorX", GRAPHICS_ANCHOR_X, 0.5, &desc.anchor_x, &desc.fields, exception) ||
        !fill_number(context, source, "anchorY", GRAPHICS_ANCHOR_Y, 0.5, &desc.anchor_y, &desc.fields, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    circle_status = read_boolean(context, source, "circle", &circle, exception);
    if (circle_status == FIELD_BAD) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    desc.circle = circle_status == FIELD_OK ? circle : FALSE;
    if (!read_enabled_field(context, source, &desc, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    color_status = read_color(context, source, desc.color, exception);
    if (color_status == FIELD_BAD) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    image_status = read_image(context, source, &image, exception);
    if (image_status == FIELD_BAD) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    desc.image = image;
    if (image_status == FIELD_OK) desc.fields |= GRAPHICS_IMAGE;
    if (!read_identity_fields(context, source, &desc, &tag, exception)) {
        g_free(tag);
        g_free(image);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    error = place_runtime(binding->view, FALSE, &desc, NULL);
    if (error == NULL) error = commit_world(binding->view);
    throw_status(context, exception, error, id);
    g_free(tag);
    g_free(image);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_mesh(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
           size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    JSObjectRef source;
    GraphicsDesc desc;
    char *id = NULL;
    char *shape = NULL;
    char *tag = NULL;
    FieldStatus color_status;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 1 || !value_is_object(context, arguments[0])) {
        set_exception(context, exception, "mesh requires an object.");
        return JSValueMakeUndefined(context);
    }
    source = JSValueToObject(context, arguments[0], NULL);
    memset(&desc, 0, sizeof desc);
    white(desc.color);
    if (!read_id(context, source, &id, exception)) return JSValueMakeUndefined(context);
    desc.id = id;
    desc.shape = "box";
    if (has_property(context, source, "shape")) {
        JSValueRef value = get_property(context, source, "shape");
        if (!JSValueIsUndefined(context, value)) {
            if (!JSValueIsString(context, value)) {
                set_exception(context, exception, "shape must be a string.");
                g_free(id);
                return JSValueMakeUndefined(context);
            }
            shape = js_string(context, value);
            if (shape == NULL ||
                (!g_str_equal(shape, "box") && !g_str_equal(shape, "sphere") &&
                 !g_str_equal(shape, "plane") && !g_str_equal(shape, "quad") &&
                 !g_str_equal(shape, "capsule") && !g_str_equal(shape, "cylinder"))) {
                set_exception(context, exception, "shape must be box, sphere, plane, quad, capsule, or cylinder.");
                g_free(shape);
                g_free(id);
                return JSValueMakeUndefined(context);
            }
            desc.shape = shape;
        }
    }
    if (!fill_number(context, source, "x", GRAPHICS_X, 0, &desc.x, &desc.fields, exception) ||
        !fill_number(context, source, "y", GRAPHICS_Y, 0, &desc.y, &desc.fields, exception) ||
        !fill_number(context, source, "z", GRAPHICS_Z, 0, &desc.z, &desc.fields, exception) ||
        !fill_number(context, source, "width", GRAPHICS_WIDTH, 1, &desc.width, &desc.fields, exception) ||
        !fill_number(context, source, "height", GRAPHICS_HEIGHT, 1, &desc.height, &desc.fields, exception) ||
        !fill_number(context, source, "depth", GRAPHICS_DEPTH, 1, &desc.depth, &desc.fields, exception) ||
        !fill_number(context, source, "rotationX", GRAPHICS_ROTATION_X, 0, &desc.rotation_x, &desc.fields, exception) ||
        !fill_number(context, source, "rotationY", GRAPHICS_ROTATION_Y, 0, &desc.rotation_y, &desc.fields, exception) ||
        !fill_number(context, source, "rotationZ", GRAPHICS_ROTATION_Z, 0, &desc.rotation_z, &desc.fields, exception)) {
        g_free(shape);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (!read_enabled_field(context, source, &desc, exception)) {
        g_free(shape);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    color_status = read_color(context, source, desc.color, exception);
    if (color_status == FIELD_BAD) {
        g_free(shape);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (!read_identity_fields(context, source, &desc, &tag, exception)) {
        g_free(tag);
        g_free(shape);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    error = place_runtime(binding->view, TRUE, &desc, desc.shape);
    if (error == NULL) error = commit_world(binding->view);
    throw_status(context, exception, error, id);
    g_free(tag);
    g_free(shape);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_camera(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    JSObjectRef source;
    GraphicsDesc desc;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 1 || !value_is_object(context, arguments[0])) {
        set_exception(context, exception, "camera requires an object.");
        return JSValueMakeUndefined(context);
    }
    source = JSValueToObject(context, arguments[0], NULL);
    memset(&desc, 0, sizeof desc);
    if (!fill_number(context, source, "x", GRAPHICS_X, 0, &desc.x, &desc.fields, exception) ||
        !fill_number(context, source, "y", GRAPHICS_Y, 0, &desc.y, &desc.fields, exception) ||
        !fill_number(context, source, "z", GRAPHICS_Z, 0, &desc.z, &desc.fields, exception) ||
        !fill_number(context, source, "targetX", GRAPHICS_ROTATION_X, 0, &desc.rotation_x, &desc.fields, exception) ||
        !fill_number(context, source, "targetY", GRAPHICS_ROTATION_Y, 0, &desc.rotation_y, &desc.fields, exception) ||
        !fill_number(context, source, "targetZ", GRAPHICS_ROTATION_Z, 0, &desc.rotation_z, &desc.fields, exception) ||
        !fill_number(context, source, "fov", GRAPHICS_ROTATION, 45, &desc.rotation, &desc.fields, exception)) {
        return JSValueMakeUndefined(context);
    }
    error = graphics_view_camera(binding->view, &desc);
    if (error == NULL) {
        GraphicsWorld *world = graphics_view_world(binding->view);
        GraphicsCamera camera;
        double size = 5.0;
        unsigned extra_fields = 0;
        memset(&camera, 0, sizeof camera);
        camera.y = 1.2;
        camera.z = 3.4;
        camera.fov = 45.0;
        camera.size = 5.0;
        if (world != NULL) graphics_world_effective_camera(world, &camera);
        if (desc.fields & GRAPHICS_X) camera.x = desc.x;
        if (desc.fields & GRAPHICS_Y) camera.y = desc.y;
        if (desc.fields & GRAPHICS_Z) camera.z = desc.z;
        if (desc.fields & GRAPHICS_ROTATION_X) camera.target_x = desc.rotation_x;
        if (desc.fields & GRAPHICS_ROTATION_Y) camera.target_y = desc.rotation_y;
        if (desc.fields & GRAPHICS_ROTATION_Z) camera.target_z = desc.rotation_z;
        if (desc.fields & GRAPHICS_ROTATION) camera.fov = desc.rotation;
        if (has_property(context, source, "projection")) {
            JSValueRef prop = get_property(context, source, "projection");
            char *projection = NULL;
            if (!JSValueIsString(context, prop)) {
                set_exception(context, exception, "projection must be \"perspective\" or \"orthographic\".");
                return JSValueMakeUndefined(context);
            }
            projection = js_string(context, prop);
            if (g_str_equal(projection, "orthographic")) camera.projection = 1;
            else if (g_str_equal(projection, "perspective")) camera.projection = 0;
            else {
                g_free(projection);
                set_exception(context, exception, "projection must be \"perspective\" or \"orthographic\".");
                return JSValueMakeUndefined(context);
            }
            g_free(projection);
        }
        if (!fill_number(context, source, "size", 1u, 5.0, &size, &extra_fields, exception)) {
            return JSValueMakeUndefined(context);
        }
        if (extra_fields) {
            if (!(size > 0.0)) {
                set_exception(context, exception, "size must be greater than 0.");
                return JSValueMakeUndefined(context);
            }
            camera.size = size;
        }
        if (camera.size <= 0.0) camera.size = 5.0;
        error = graphics_world_set_camera(world, &camera);
        if (error == NULL) error = graphics_view_sync(binding->view);
    }
    throw_status(context, exception, error, NULL);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_set(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
          size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    JSObjectRef source;
    GraphicsDesc desc;
    char *id = NULL;
    char *image = NULL;
    char *tag = NULL;
    char *parent = NULL;
    gboolean circle = FALSE;
    gboolean keep_world = FALSE;
    gboolean has_parent = FALSE;
    double scale_x = 1.0;
    double scale_y = 1.0;
    double scale_z = 1.0;
    unsigned scale_mask = 0;
    FieldStatus status;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, "set requires a graphics object id.");
        return JSValueMakeUndefined(context);
    }
    id = js_string(context, arguments[0]);
    if (id[0] == '\0') {
        set_exception(context, exception, "set requires a graphics object id.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 2 || !value_is_object(context, arguments[1])) {
        set_exception(context, exception, "set requires an object.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    source = JSValueToObject(context, arguments[1], NULL);
    memset(&desc, 0, sizeof desc);
    if (!fill_number(context, source, "x", GRAPHICS_X, 0, &desc.x, &desc.fields, exception) ||
        !fill_number(context, source, "y", GRAPHICS_Y, 0, &desc.y, &desc.fields, exception) ||
        !fill_number(context, source, "z", GRAPHICS_Z, 0, &desc.z, &desc.fields, exception) ||
        !fill_number(context, source, "width", GRAPHICS_WIDTH, 1, &desc.width, &desc.fields, exception) ||
        !fill_number(context, source, "height", GRAPHICS_HEIGHT, 1, &desc.height, &desc.fields, exception) ||
        !fill_number(context, source, "depth", GRAPHICS_DEPTH, 1, &desc.depth, &desc.fields, exception) ||
        !fill_number(context, source, "rotation", GRAPHICS_ROTATION, 0, &desc.rotation, &desc.fields, exception) ||
        !fill_number(context, source, "rotationX", GRAPHICS_ROTATION_X, 0, &desc.rotation_x, &desc.fields, exception) ||
        !fill_number(context, source, "rotationY", GRAPHICS_ROTATION_Y, 0, &desc.rotation_y, &desc.fields, exception) ||
        !fill_number(context, source, "rotationZ", GRAPHICS_ROTATION_Z, 0, &desc.rotation_z, &desc.fields, exception) ||
        !fill_number(context, source, "anchorX", GRAPHICS_ANCHOR_X, 0.5, &desc.anchor_x, &desc.fields, exception) ||
        !fill_number(context, source, "anchorY", GRAPHICS_ANCHOR_Y, 0.5, &desc.anchor_y, &desc.fields, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    status = read_boolean(context, source, "circle", &circle, exception);
    if (status == FIELD_BAD) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (status == FIELD_OK) {
        desc.circle = circle;
        desc.fields |= GRAPHICS_CIRCLE;
    }
    status = read_color(context, source, desc.color, exception);
    if (status == FIELD_BAD) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (status == FIELD_OK) desc.fields |= GRAPHICS_COLOR;
    status = read_image(context, source, &image, exception);
    if (status == FIELD_BAD) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (status == FIELD_OK) {
        desc.image = image;
        desc.fields |= GRAPHICS_IMAGE;
    }
    if (!read_enabled_field(context, source, &desc, exception)) {
        g_free(image);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (!read_identity_fields(context, source, &desc, &tag, exception)) {
        g_free(tag);
        g_free(image);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (!fill_number(context, source, "scaleX", 1u, 1.0, &scale_x, &scale_mask, exception) ||
        !fill_number(context, source, "scaleY", 2u, 1.0, &scale_y, &scale_mask, exception) ||
        !fill_number(context, source, "scaleZ", 4u, 1.0, &scale_z, &scale_mask, exception)) {
        g_free(tag);
        g_free(image);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (has_property(context, source, "parent")) {
        JSValueRef parent_value = get_property(context, source, "parent");
        if (!JSValueIsUndefined(context, parent_value)) {
            if (!JSValueIsString(context, parent_value)) {
                set_exception(context, exception, "parent must be a string.");
                g_free(tag);
                g_free(image);
                g_free(id);
                return JSValueMakeUndefined(context);
            }
            parent = js_string(context, parent_value);
            has_parent = TRUE;
        }
    }
    status = read_boolean(context, source, "keepWorld", &keep_world, exception);
    if (status == FIELD_BAD) {
        g_free(parent);
        g_free(tag);
        g_free(image);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (status != FIELD_OK) keep_world = FALSE;
    {
        GraphicsChanges changes;
        char color[16];
        GraphicsWorld *world = graphics_view_world(binding->view);
        memset(&changes, 0, sizeof changes);
        if (desc.fields & GRAPHICS_X) { changes.pose_mask |= GRAPHICS_POSE_X; changes.pose.x = desc.x; }
        if (desc.fields & GRAPHICS_Y) { changes.pose_mask |= GRAPHICS_POSE_Y; changes.pose.y = desc.y; }
        if (desc.fields & GRAPHICS_Z) { changes.pose_mask |= GRAPHICS_POSE_Z; changes.pose.z = desc.z; }
        if (desc.fields & GRAPHICS_ROTATION) {
            changes.pose_mask |= GRAPHICS_POSE_ROTATION;
            changes.pose.rotation = desc.rotation;
        }
        if (desc.fields & GRAPHICS_ROTATION_X) {
            changes.pose_mask |= GRAPHICS_POSE_ROTATION_X;
            changes.pose.rotation_x = desc.rotation_x;
        }
        if (desc.fields & GRAPHICS_ROTATION_Y) {
            changes.pose_mask |= GRAPHICS_POSE_ROTATION_Y;
            changes.pose.rotation_y = desc.rotation_y;
        }
        if (desc.fields & GRAPHICS_ROTATION_Z) {
            changes.pose_mask |= GRAPHICS_POSE_ROTATION_Z;
            changes.pose.rotation_z = desc.rotation_z;
        }
        if (scale_mask & 1u) { changes.pose_mask |= GRAPHICS_POSE_SCALE_X; changes.pose.scale_x = scale_x; }
        if (scale_mask & 2u) { changes.pose_mask |= GRAPHICS_POSE_SCALE_Y; changes.pose.scale_y = scale_y; }
        if (scale_mask & 4u) { changes.pose_mask |= GRAPHICS_POSE_SCALE_Z; changes.pose.scale_z = scale_z; }
        if (desc.fields & GRAPHICS_WIDTH) { changes.look_mask |= GRAPHICS_LOOK_WIDTH; changes.width = desc.width; }
        if (desc.fields & GRAPHICS_HEIGHT) { changes.look_mask |= GRAPHICS_LOOK_HEIGHT; changes.height = desc.height; }
        if (desc.fields & GRAPHICS_DEPTH) { changes.look_mask |= GRAPHICS_LOOK_DEPTH; changes.depth = desc.depth; }
        if (desc.fields & GRAPHICS_ANCHOR_X) {
            changes.look_mask |= GRAPHICS_LOOK_ANCHOR_X;
            changes.anchor_x = desc.anchor_x;
        }
        if (desc.fields & GRAPHICS_ANCHOR_Y) {
            changes.look_mask |= GRAPHICS_LOOK_ANCHOR_Y;
            changes.anchor_y = desc.anchor_y;
        }
        if (desc.fields & GRAPHICS_CIRCLE) { changes.look_mask |= GRAPHICS_LOOK_CIRCLE; changes.circle = desc.circle; }
        if (desc.fields & GRAPHICS_COLOR) {
            format_color(desc.color, color, sizeof color);
            changes.look_mask |= GRAPHICS_LOOK_COLOR;
            changes.color = color;
        }
        if (desc.fields & GRAPHICS_IMAGE) {
            changes.look_mask |= GRAPHICS_LOOK_IMAGE;
            changes.image = image;
        }
        if (desc.fields & GRAPHICS_ENABLED) {
            changes.has_enabled = TRUE;
            changes.enabled = desc.enabled;
        }
        if (desc.fields & GRAPHICS_TAG) {
            changes.has_tag = TRUE;
            changes.tag = tag != NULL ? tag : "";
        }
        if (desc.fields & GRAPHICS_LAYER) {
            changes.has_layer = TRUE;
            changes.layer = desc.layer;
        }
        changes.has_parent = has_parent;
        changes.parent = parent != NULL ? parent : "";
        changes.keep_world = keep_world;
        error = graphics_world_set(world, id, &changes);
    }
    if (error == NULL) error = commit_world(binding->view);
    throw_status(context, exception, error, id);
    g_free(parent);
    g_free(tag);
    g_free(image);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static void
set_prop(JSContextRef context, JSObjectRef object, const char *name, JSValueRef value)
{
    JSStringRef property = JSStringCreateWithUTF8CString(name);
    JSObjectSetProperty(context, object, property, value, kJSPropertyAttributeNone, NULL);
    JSStringRelease(property);
}

static void
format_color(const float color[4], char *out, size_t out_size)
{
    int red = (int) lroundf(color[0] * 255.0f);
    int green = (int) lroundf(color[1] * 255.0f);
    int blue = (int) lroundf(color[2] * 255.0f);
    int alpha = (int) lroundf(color[3] * 255.0f);
    if (red < 0) red = 0;
    if (red > 255) red = 255;
    if (green < 0) green = 0;
    if (green > 255) green = 255;
    if (blue < 0) blue = 0;
    if (blue > 255) blue = 255;
    if (alpha < 0) alpha = 0;
    if (alpha > 255) alpha = 255;
    if (alpha == 255) g_snprintf(out, out_size, "#%02x%02x%02x", red, green, blue);
    else g_snprintf(out, out_size, "#%02x%02x%02x%02x", red, green, blue, alpha);
}

static const char *
commit_world(GraphicsView *view)
{
    const char *error = graphics_view_drain(view);
    if (error == NULL) error = graphics_view_sync(view);
    return error;
}

static const char *
place_runtime(GraphicsView *view, gboolean mesh, const GraphicsDesc *desc, const char *shape)
{
    GraphicsWorld *world = graphics_view_world(view);
    GraphicsPlacement *placement;
    GraphicsPart *part;
    GraphicsPose pose;
    char color[16];
    const char *error;
    if (world == NULL || desc == NULL) return "Graphics is unavailable.";
    if (!(desc->width > 0.0)) return "width must be greater than 0.";
    if (!(desc->height > 0.0)) return "height must be greater than 0.";
    if (mesh && !(desc->depth > 0.0)) return "depth must be greater than 0.";
    placement = graphics_placement_new(desc->id);
    pose = graphics_pose_identity();
    pose.x = desc->x;
    pose.y = desc->y;
    pose.z = desc->z;
    pose.rotation = desc->rotation;
    pose.rotation_x = desc->rotation_x;
    pose.rotation_y = desc->rotation_y;
    pose.rotation_z = desc->rotation_z;
    placement->pose = pose;
    if (desc->fields & GRAPHICS_TAG) {
        g_free(placement->tag);
        placement->tag = g_strdup(desc->tag != NULL ? desc->tag : "");
    }
    if (desc->fields & GRAPHICS_LAYER) placement->layer = desc->layer;
    if (desc->fields & GRAPHICS_ENABLED) placement->enabled = desc->enabled;
    part = graphics_part_new(mesh ? GRAPHICS_PART_MESH : GRAPHICS_PART_SPRITE);
    part->width = desc->width;
    part->height = desc->height;
    part->depth = desc->depth;
    part->anchor_x = desc->anchor_x;
    part->anchor_y = desc->anchor_y;
    part->circle = desc->circle;
    format_color(desc->color, color, sizeof color);
    g_free(part->color);
    part->color = g_strdup(color);
    if (mesh) {
        g_free(part->shape);
        part->shape = g_strdup(shape != NULL && shape[0] != '\0' ? shape : "box");
    } else {
        g_free(part->image);
        part->image = g_strdup(desc->image != NULL ? desc->image : "");
    }
    g_ptr_array_add(placement->parts, part);
    error = graphics_world_place(world, placement);
    graphics_placement_free(placement);
    return error;
}

static void
set_string(JSContextRef context, JSObjectRef object, const char *name, const char *text)
{
    JSStringRef string = JSStringCreateWithUTF8CString(text != NULL ? text : "");
    set_property(context, object, name, JSValueMakeString(context, string));
    JSStringRelease(string);
}

static void
set_bool(JSContextRef context, JSObjectRef object, const char *name, gboolean value)
{
    set_property(context, object, name, JSValueMakeBoolean(context, value));
}

static gboolean
read_js_finite(JSContextRef context, JSValueRef value, const char *name,
               double *out, JSValueRef *exception);

static gboolean
read_object_id(JSContextRef context, size_t argument_count, const JSValueRef arguments[],
               const char *label, char **id, JSValueRef *exception)
{
    char *message;
    *id = NULL;
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        message = g_strdup_printf("%s requires a graphics object id.", label);
        set_exception(context, exception, message);
        g_free(message);
        return FALSE;
    }
    *id = js_string(context, arguments[0]);
    if (*id == NULL || (*id)[0] == '\0') {
        message = g_strdup_printf("%s requires a graphics object id.", label);
        set_exception(context, exception, message);
        g_free(message);
        g_free(*id);
        *id = NULL;
        return FALSE;
    }
    return TRUE;
}

static gboolean
read_component_index(JSContextRef context, size_t argument_count, const JSValueRef arguments[],
                     int slot, const char *label, int *index, JSValueRef *exception)
{
    double number;
    char *message;
    if (argument_count <= (size_t) slot || !JSValueIsNumber(context, arguments[slot])) {
        message = g_strdup_printf("%s requires a component index.", label);
        set_exception(context, exception, message);
        g_free(message);
        return FALSE;
    }
    number = JSValueToNumber(context, arguments[slot], NULL);
    if (!isfinite(number) || number != floor(number) ||
        number > (double) INT_MAX || number < (double) INT_MIN) {
        message = g_strdup_printf("%s requires a component index.", label);
        set_exception(context, exception, message);
        g_free(message);
        return FALSE;
    }
    *index = (int) number;
    return TRUE;
}

static gboolean
read_scene_path(JSContextRef context, size_t argument_count, const JSValueRef arguments[],
                const char *empty_message, char **path, JSValueRef *exception)
{
    *path = NULL;
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, empty_message);
        return FALSE;
    }
    *path = js_string(context, arguments[0]);
    if (*path == NULL || (*path)[0] == '\0') {
        set_exception(context, exception, empty_message);
        g_free(*path);
        *path = NULL;
        return FALSE;
    }
    return TRUE;
}

static char *
js_json(JSContextRef context, JSValueRef value, JSValueRef *exception)
{
    JSValueRef local = NULL;
    JSStringRef text;
    size_t size;
    char *result;
    text = JSValueCreateJSONString(context, value, 0, exception != NULL ? exception : &local);
    if (text == NULL) return NULL;
    size = JSStringGetMaximumUTF8CStringSize(text);
    result = g_malloc(size);
    JSStringGetUTF8CString(text, result, size);
    JSStringRelease(text);
    return result;
}

static JsonNode *
parse_json_text(const char *text)
{
    JsonParser *parser;
    JsonNode *root;
    JsonNode *copy;
    if (text == NULL) return NULL;
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, text, -1, NULL)) {
        g_object_unref(parser);
        return NULL;
    }
    root = json_parser_get_root(parser);
    copy = root != NULL ? json_node_copy(root) : NULL;
    g_object_unref(parser);
    return copy;
}

static JSValueRef
value_from_json(JSContextRef context, const char *json)
{
    JSStringRef text;
    JSValueRef value;
    if (json == NULL) return NULL;
    text = JSStringCreateWithUTF8CString(json);
    value = JSValueMakeFromJSONString(context, text);
    JSStringRelease(text);
    return value;
}

static char *
exception_text(JSContextRef context, JSValueRef exception)
{
    if (exception != NULL && JSValueIsObject(context, exception)) {
        JSStringRef name = JSStringCreateWithUTF8CString("message");
        JSObjectRef object = JSValueToObject(context, exception, NULL);
        JSValueRef message = object != NULL ? JSObjectGetProperty(context, object, name, NULL) : NULL;
        JSStringRelease(name);
        if (message != NULL && JSValueIsString(context, message)) return js_string(context, message);
    }
    return js_string(context, exception);
}

static void
report_action(GraphicsBinding *binding, const char *label, JSValueRef exception)
{
    char *message;
    char *line;
    if (binding == NULL || exception == NULL) return;
    message = exception_text(binding->context, exception);
    line = g_strdup_printf("JavaScript action failed (%s): %s",
                           label != NULL ? label : "",
                           message != NULL ? message : "");
    show_script_dialog(line);
    g_free(line);
    g_free(message);
}

static JSObjectRef
compiled_behavior(GraphicsBinding *binding, const char *source, const char *label)
{
    gpointer cached = NULL;
    char *wrapped;
    JSStringRef script;
    JSValueRef exception = NULL;
    JSValueRef value;
    if (binding == NULL || binding->context == NULL) return NULL;
    if (binding->behaviors != NULL &&
        g_hash_table_lookup_extended(binding->behaviors, source != NULL ? source : "", NULL, &cached)) {
        return (JSObjectRef) cached;
    }
    wrapped = g_strdup_printf("(function(event) {\n%s\n})", source != NULL ? source : "");
    script = JSStringCreateWithUTF8CString(wrapped);
    value = JSEvaluateScript(binding->context, script, NULL, NULL, 1, &exception);
    JSStringRelease(script);
    g_free(wrapped);
    if (exception != NULL || value == NULL || !JSValueIsObject(binding->context, value) ||
        !JSObjectIsFunction(binding->context, (JSObjectRef) value)) {
        if (exception == NULL) {
            set_exception(binding->context, &exception, "The script could not be compiled.");
        }
        report_action(binding, label, exception);
        return NULL;
    }
    JSValueProtect(binding->context, value);
    if (binding->behaviors == NULL) {
        binding->behaviors = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    }
    g_hash_table_insert(binding->behaviors, g_strdup(source != NULL ? source : ""), (gpointer) value);
    return (JSObjectRef) value;
}

static void
overlay_json(JSContextRef context, JSObjectRef target, const char *json)
{
    JSValueRef parsed;
    JSObjectRef object;
    JSPropertyNameArrayRef names;
    size_t count;
    size_t index;
    if (json == NULL || json[0] == '\0' || target == NULL) return;
    parsed = value_from_json(context, json);
    if (parsed == NULL || !JSValueIsObject(context, parsed) || JSValueIsArray(context, parsed)) return;
    object = (JSObjectRef) parsed;
    names = JSObjectCopyPropertyNames(context, object);
    count = JSPropertyNameArrayGetCount(names);
    for (index = 0; index < count; index++) {
        JSStringRef name = JSPropertyNameArrayGetNameAtIndex(names, index);
        JSValueRef property = JSObjectGetProperty(context, object, name, NULL);
        JSObjectSetProperty(context, target, name, property, kJSPropertyAttributeNone, NULL);
    }
    JSPropertyNameArrayRelease(names);
}

static void
invoke_world_script(gpointer data, const char *source, const char *type, const char *target_id,
                    double time, double dt, const char *fields_json, const char *extra_json,
                    int timer_id)
{
    GraphicsBinding *binding = data;
    char *label;
    JSObjectRef function;
    JSObjectRef event;
    JSValueRef fields;
    JSValueRef argument;
    JSValueRef exception = NULL;
    if (binding == NULL || binding->dead || binding->context == NULL) return;
    label = timer_id > 0
        ? g_strdup_printf("timer %d", timer_id)
        : g_strdup(target_id != NULL ? target_id : "");
    function = compiled_behavior(binding, source, label);
    if (function == NULL) {
        g_free(label);
        return;
    }
    event = make_object(binding->context);
    set_string(binding->context, event, "type", type != NULL ? type : "");
    set_string(binding->context, event, "targetId", target_id != NULL ? target_id : "");
    set_string(binding->context, event, "view", binding->id != NULL ? binding->id : "");
    set_number(binding->context, event, "time", time);
    set_number(binding->context, event, "dt", dt);
    set_string(binding->context, event, "text", "");
    set_property(binding->context, event, "value", JSValueMakeNull(binding->context));
    set_property(binding->context, event, "checked", JSValueMakeNull(binding->context));
    set_number(binding->context, event, "from", -1);
    set_number(binding->context, event, "index", -1);
    set_string(binding->context, event, "place", "");
    fields = value_from_json(binding->context, fields_json);
    if (fields == NULL || !JSValueIsObject(binding->context, fields) ||
        JSValueIsArray(binding->context, fields)) {
        fields = make_object(binding->context);
    }
    set_property(binding->context, event, "fields", fields);
    overlay_json(binding->context, event, extra_json);
    argument = event;
    JSObjectCallAsFunction(binding->context, function, NULL, 1, &argument, &exception);
    if (exception != NULL) report_action(binding, label, exception);
    g_free(label);
}

static void
set_action(JSContextRef context, JSObjectRef object, const char *name, const char *source)
{
    JSObjectRef action;
    if (source == NULL) return;
    action = make_object(context);
    set_string(context, action, "function", source);
    set_property(context, object, name, action);
}

static JSObjectRef
export_part(JSContextRef context, const GraphicsPart *part, int index)
{
    JSObjectRef object;
    const char *type = "sprite";
    if (part != NULL && part->record != NULL) {
        char *json = graphics_schema_canonical_object(part->record);
        JSValueRef parsed = value_from_json(context, json);
        g_free(json);
        if (parsed != NULL && JSValueIsObject(context, parsed) &&
            !JSValueIsArray(context, parsed)) {
            set_number(context, (JSObjectRef) parsed, "index", index);
            return (JSObjectRef) parsed;
        }
    }
    object = make_object(context);
    set_number(context, object, "index", index);
    set_bool(context, object, "enabled", part != NULL && part->enabled);
    if (part == NULL) {
        set_string(context, object, "type", type);
        return object;
    }
    if (part->kind == GRAPHICS_PART_MESH) type = "mesh";
    else if (part->kind == GRAPHICS_PART_CAMERA) type = "camera";
    else if (part->kind == GRAPHICS_PART_SCRIPT) type = "script";
    set_string(context, object, "type", type);
    if (part->kind == GRAPHICS_PART_SPRITE) {
        set_number(context, object, "width", part->width);
        set_number(context, object, "height", part->height);
        set_number(context, object, "anchorX", part->anchor_x);
        set_number(context, object, "anchorY", part->anchor_y);
        set_bool(context, object, "circle", part->circle);
        set_string(context, object, "color", part->color != NULL ? part->color : "#ffffff");
        set_string(context, object, "image", part->image != NULL ? part->image : "");
        set_number(context, object, "sortingLayer", part->sorting_layer);
        set_number(context, object, "order", part->order);
    } else if (part->kind == GRAPHICS_PART_MESH) {
        set_string(context, object, "shape", part->shape != NULL ? part->shape : "box");
        set_number(context, object, "width", part->width);
        set_number(context, object, "height", part->height);
        set_number(context, object, "depth", part->depth);
        set_string(context, object, "color", part->color != NULL ? part->color : "#ffffff");
    } else if (part->kind == GRAPHICS_PART_CAMERA) {
        set_number(context, object, "targetX", part->target_x);
        set_number(context, object, "targetY", part->target_y);
        set_number(context, object, "targetZ", part->target_z);
        set_number(context, object, "fov", part->fov);
        set_string(context, object, "projection",
                   part->projection == 1 ? "orthographic" : "perspective");
        set_number(context, object, "size", part->camera_size);
    } else if (part->kind == GRAPHICS_PART_SCRIPT) {
        guint action_index;
        set_number(context, object, "order", part->order);
        set_action(context, object, "awake", part->awake);
        set_action(context, object, "start", part->start);
        set_action(context, object, "update", part->update);
        set_action(context, object, "fixedUpdate", part->fixed_update);
        set_action(context, object, "lateUpdate", part->late_update);
        set_action(context, object, "onEnable", part->on_enable);
        set_action(context, object, "onDisable", part->on_disable);
        set_action(context, object, "onDestroy", part->on_destroy);
        if (part->actions != NULL) {
            for (action_index = 0; action_index < part->actions->len; action_index++) {
                GraphicsScriptAction *action = g_ptr_array_index(part->actions, action_index);
                if (action == NULL || action->source == NULL) continue;
                set_action(context, object, action->name, action->source);
            }
        }
        if (part->fields != NULL && part->fields->len > 0) {
            char *json = graphics_fields_json(part->fields);
            JSValueRef fields = value_from_json(context, json);
            g_free(json);
            if (fields != NULL) set_property(context, object, "fields", fields);
        }
    }
    return object;
}

static JSValueRef
field_to_js(JSContextRef context, const GraphicsField *field)
{
    GPtrArray *one;
    char *json;
    JSValueRef parsed;
    JSObjectRef object;
    if (field == NULL) return JSValueMakeNull(context);
    one = g_ptr_array_new();
    g_ptr_array_add(one, (gpointer) field);
    json = graphics_fields_json(one);
    g_ptr_array_free(one, FALSE);
    parsed = value_from_json(context, json);
    g_free(json);
    if (parsed == NULL || !JSValueIsObject(context, parsed)) return JSValueMakeNull(context);
    object = (JSObjectRef) parsed;
    return get_property(context, object, field->name != NULL ? field->name : "");
}

static JSObjectRef
strings_to_array(JSContextRef context, GPtrArray *ids)
{
    guint count = ids != NULL ? ids->len : 0;
    JSValueRef *values = g_new(JSValueRef, count > 0 ? count : 1);
    JSObjectRef array;
    guint index;
    for (index = 0; index < count; index++) {
        JSStringRef text = JSStringCreateWithUTF8CString(g_ptr_array_index(ids, index));
        values[index] = JSValueMakeString(context, text);
        JSStringRelease(text);
    }
    array = JSObjectMakeArray(context, count, count > 0 ? values : NULL, NULL);
    g_free(values);
    return array;
}

static void
clear_broadcast_extra(GraphicsBroadcastExtra *extra)
{
    if (extra == NULL) return;
    g_free(extra->text);
    g_free(extra->value_text);
    g_free(extra->place);
    extra->text = NULL;
    extra->value_text = NULL;
    extra->place = NULL;
}

static char *
read_broadcast_value(JSContextRef context, JSValueRef value, GraphicsBroadcastExtra *extra,
                     const char *key)
{
    if (g_str_equal(key, "text") || g_str_equal(key, "place")) {
        char *text;
        if (!JSValueIsString(context, value)) return g_strdup_printf("%s must be a string.", key);
        text = js_string(context, value);
        if (g_str_equal(key, "text")) {
            extra->has_text = TRUE;
            g_free(extra->text);
            extra->text = text;
        } else {
            extra->has_place = TRUE;
            g_free(extra->place);
            extra->place = text;
        }
        return NULL;
    }
    if (g_str_equal(key, "checked")) {
        if (JSValueIsNull(context, value)) {
            extra->has_checked = TRUE;
            extra->checked_null = TRUE;
            extra->checked = FALSE;
            return NULL;
        }
        if (!JSValueIsBoolean(context, value)) return g_strdup("checked must be a boolean.");
        extra->has_checked = TRUE;
        extra->checked_null = FALSE;
        extra->checked = JSValueToBoolean(context, value);
        return NULL;
    }
    if (g_str_equal(key, "from") || g_str_equal(key, "index")) {
        double number;
        if (!JSValueIsNumber(context, value)) return g_strdup_printf("%s must be an integer.", key);
        number = JSValueToNumber(context, value, NULL);
        if (!isfinite(number) || number != floor(number)) {
            return g_strdup_printf("%s must be an integer.", key);
        }
        if (g_str_equal(key, "from")) {
            extra->has_from = TRUE;
            extra->from = number;
        } else {
            extra->has_index = TRUE;
            extra->index = number;
        }
        return NULL;
    }
    if (JSValueIsNull(context, value)) {
        extra->has_value = TRUE;
        extra->value_kind = GRAPHICS_BROADCAST_NULL;
        return NULL;
    }
    if (JSValueIsNumber(context, value)) {
        double number = JSValueToNumber(context, value, NULL);
        if (!isfinite(number)) return g_strdup("value must be a number, string, boolean, or null.");
        extra->has_value = TRUE;
        extra->value_kind = GRAPHICS_BROADCAST_NUMBER;
        extra->value_number = number;
        return NULL;
    }
    if (JSValueIsString(context, value)) {
        extra->has_value = TRUE;
        extra->value_kind = GRAPHICS_BROADCAST_STRING;
        g_free(extra->value_text);
        extra->value_text = js_string(context, value);
        return NULL;
    }
    if (JSValueIsBoolean(context, value)) {
        extra->has_value = TRUE;
        extra->value_kind = GRAPHICS_BROADCAST_BOOL;
        extra->value_bool = JSValueToBoolean(context, value);
        return NULL;
    }
    return g_strdup("value must be a number, string, boolean, or null.");
}

static char *
read_js_broadcast(JSContextRef context, JSValueRef value, GraphicsBroadcastExtra *extra)
{
    JSObjectRef object;
    JSPropertyNameArrayRef names;
    size_t count;
    size_t index;
    memset(extra, 0, sizeof *extra);
    if (value == NULL || JSValueIsUndefined(context, value) || JSValueIsNull(context, value)) return NULL;
    if (!value_is_object(context, value)) return g_strdup("broadcast extra must be an object.");
    object = JSValueToObject(context, value, NULL);
    names = JSObjectCopyPropertyNames(context, object);
    count = JSPropertyNameArrayGetCount(names);
    for (index = 0; index < count; index++) {
        JSStringRef name = JSPropertyNameArrayGetNameAtIndex(names, index);
        size_t size = JSStringGetMaximumUTF8CStringSize(name);
        char *key = g_malloc(size);
        JSValueRef property;
        char *error;
        JSStringGetUTF8CString(name, key, size);
        property = JSObjectGetProperty(context, object, name, NULL);
        if (!g_str_equal(key, "text") && !g_str_equal(key, "value") && !g_str_equal(key, "checked") &&
            !g_str_equal(key, "from") && !g_str_equal(key, "index") && !g_str_equal(key, "place")) {
            error = g_strdup_printf("broadcast field '%s' is not an event field.", key);
        } else {
            error = read_broadcast_value(context, property, extra, key);
        }
        g_free(key);
        if (error != NULL) {
            JSPropertyNameArrayRelease(names);
            return error;
        }
    }
    JSPropertyNameArrayRelease(names);
    return NULL;
}

static char *
read_scene_text(const char *path, gpointer user_data, char **error)
{
    GError *gerror = NULL;
    char *text;
    (void) user_data;
    text = marino_resource_read(path, NULL, &gerror);
    if (text == NULL) {
        if (error != NULL) {
            *error = g_strdup(gerror != NULL ? gerror->message : "Embedded resource was not found.");
        }
        g_clear_error(&gerror);
        return NULL;
    }
    return text;
}

static char *
component_type_name(JsonObject *object)
{
    JsonNode *node;
    if (object == NULL || !json_object_has_member(object, "type")) return g_strdup("");
    node = json_object_get_member(object, "type");
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_STRING || json_node_get_string(node) == NULL) {
        return g_strdup("");
    }
    return g_strdup(json_node_get_string(node));
}

static JSValueRef
stage_get(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
          size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id;
    GraphicsVisual *visual = NULL;
    const char *error;
    JSObjectRef object;
    JSStringRef kind;
    JSStringRef image;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, "get requires a graphics object id.");
        return JSValueMakeUndefined(context);
    }
    id = js_string(context, arguments[0]);
    error = graphics_world_visual(graphics_view_world(binding->view), id, &visual);
    if (error != NULL) {
        throw_status(context, exception, error, id);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    object = JSObjectMake(context, NULL, NULL);
    kind = JSStringCreateWithUTF8CString(visual->kind == GRAPHICS_PART_MESH ? "mesh" : "sprite");
    set_prop(context, object, "kind", JSValueMakeString(context, kind));
    JSStringRelease(kind);
    set_prop(context, object, "x", JSValueMakeNumber(context, visual->x));
    set_prop(context, object, "y", JSValueMakeNumber(context, visual->y));
    set_prop(context, object, "z", JSValueMakeNumber(context, visual->z));
    set_prop(context, object, "width", JSValueMakeNumber(context, visual->width));
    set_prop(context, object, "height", JSValueMakeNumber(context, visual->height));
    kind = JSStringCreateWithUTF8CString(visual->color != NULL ? visual->color : "#ffffff");
    set_prop(context, object, "color", JSValueMakeString(context, kind));
    JSStringRelease(kind);
    if (visual->kind == GRAPHICS_PART_MESH) {
        kind = JSStringCreateWithUTF8CString(visual->shape != NULL ? visual->shape : "box");
        set_prop(context, object, "shape", JSValueMakeString(context, kind));
        JSStringRelease(kind);
        set_prop(context, object, "depth", JSValueMakeNumber(context, visual->depth));
        set_prop(context, object, "rotationX", JSValueMakeNumber(context, visual->rotation_x));
        set_prop(context, object, "rotationY", JSValueMakeNumber(context, visual->rotation_y));
        set_prop(context, object, "rotationZ", JSValueMakeNumber(context, visual->rotation_z));
    } else {
        set_prop(context, object, "rotation", JSValueMakeNumber(context, visual->rotation));
        set_prop(context, object, "anchorX", JSValueMakeNumber(context, visual->anchor_x));
        set_prop(context, object, "anchorY", JSValueMakeNumber(context, visual->anchor_y));
        set_prop(context, object, "circle", JSValueMakeBoolean(context, visual->circle));
        image = JSStringCreateWithUTF8CString(visual->image != NULL ? visual->image : "");
        set_prop(context, object, "image", JSValueMakeString(context, image));
        JSStringRelease(image);
    }
    graphics_visual_free(visual);
    g_free(id);
    return object;
}

static JSValueRef
stage_remove(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id;
    char *message;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) {
        return JSValueMakeUndefined(context);
    }
    id = argument_count > 0 ? js_string(context, arguments[0]) : g_strdup("");
    if (!JSValueIsString(context, argument_count > 0 ? arguments[0] : JSValueMakeUndefined(context)) ||
        id[0] == '\0') {
        message = g_strdup_printf("No graphics object with id '%s'.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_remove(graphics_view_world(binding->view), id);
    if (error == NULL) error = commit_world(binding->view);
    throw_status(context, exception, error, id);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_on_frame(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
               size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    JSObjectRef handler;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 1 || JSValueIsNull(context, arguments[0]) ||
        JSValueIsUndefined(context, arguments[0])) {
        release_callback(binding, &binding->frame);
        graphics_view_set_animating(binding->view, FALSE);
        return JSValueMakeUndefined(context);
    }
    if (!JSValueIsObject(context, arguments[0])) {
        set_exception(context, exception, "onFrame requires a function.");
        return JSValueMakeUndefined(context);
    }
    handler = JSValueToObject(context, arguments[0], NULL);
    if (handler == NULL || !JSObjectIsFunction(context, handler)) {
        set_exception(context, exception, "onFrame requires a function.");
        return JSValueMakeUndefined(context);
    }
    release_callback(binding, &binding->frame);
    JSValueProtect(context, handler);
    binding->frame = handler;
    graphics_view_set_animating(binding->view, TRUE);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_on_pointer(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    JSObjectRef handler;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 1 || JSValueIsNull(context, arguments[0]) ||
        JSValueIsUndefined(context, arguments[0])) {
        release_callback(binding, &binding->pointer);
        return JSValueMakeUndefined(context);
    }
    if (!JSValueIsObject(context, arguments[0])) {
        set_exception(context, exception, "onPointer requires a function.");
        return JSValueMakeUndefined(context);
    }
    handler = JSValueToObject(context, arguments[0], NULL);
    if (handler == NULL || !JSObjectIsFunction(context, handler)) {
        set_exception(context, exception, "onPointer requires a function.");
        return JSValueMakeUndefined(context);
    }
    release_callback(binding, &binding->pointer);
    JSValueProtect(context, handler);
    binding->pointer = handler;
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_set_component_enabled(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                            size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    double index_number;
    int index;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, "setComponentEnabled requires a graphics object id.");
        return JSValueMakeUndefined(context);
    }
    id = js_string(context, arguments[0]);
    if (id[0] == '\0') {
        set_exception(context, exception, "setComponentEnabled requires a graphics object id.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 2 || !JSValueIsNumber(context, arguments[1])) {
        set_exception(context, exception, "setComponentEnabled requires a component index.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    index_number = JSValueToNumber(context, arguments[1], NULL);
    if (!isfinite(index_number) || index_number != floor(index_number)) {
        set_exception(context, exception, "setComponentEnabled requires a component index.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 3 || !JSValueIsBoolean(context, arguments[2])) {
        set_exception(context, exception, "setComponentEnabled requires a boolean.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (index_number > (double) INT_MAX || index_number < (double) INT_MIN) {
        set_exception(context, exception, "setComponentEnabled requires a component index.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    index = (int) index_number;
    error = graphics_world_set_component_enabled(graphics_view_world(binding->view), id, index,
                                                 JSValueToBoolean(context, arguments[2]));
    if (error == NULL) error = commit_world(binding->view);
    throw_status(context, exception, error, id);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_add_component(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                    size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    char *json = NULL;
    JsonNode *node = NULL;
    JsonObject *object;
    GraphicsPart *part = NULL;
    char *owned = NULL;
    int index = -1;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "addComponent", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 2 || !value_is_object(context, arguments[1])) {
        set_exception(context, exception, "A component must be an object.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    json = js_json(context, arguments[1], exception);
    if (json == NULL) {
        if (exception == NULL || *exception == NULL) {
            set_exception(context, exception, "A component must be an object.");
        }
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    node = parse_json_text(json);
    g_free(json);
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) {
        set_exception(context, exception, "A component must be an object.");
        if (node != NULL) json_node_free(node);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    object = json_node_get_object(node);
    owned = graphics_scene_read_component(object, &part);
    if (owned == NULL && part == NULL) {
        char *type_name = component_type_name(object);
        owned = g_strdup_printf("Unknown component type '%s'.", type_name);
        g_free(type_name);
    }
    json_node_free(node);
    if (owned != NULL) {
        set_exception(context, exception, owned);
        g_free(owned);
        graphics_part_free(part);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_add_component(graphics_view_world(binding->view), id, part, &index);
    graphics_part_free(part);
    if (error == NULL) error = commit_world(binding->view);
    g_free(id);
    if (!throw_status(context, exception, error, NULL)) return JSValueMakeUndefined(context);
    return JSValueMakeNumber(context, index);
}

static JSValueRef
stage_remove_component(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                       size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    int index = 0;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "removeComponent", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (!read_component_index(context, argument_count, arguments, 1, "removeComponent", &index, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_remove_component(graphics_view_world(binding->view), id, index);
    if (error == NULL) error = commit_world(binding->view);
    throw_status(context, exception, error, NULL);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_components(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    char *type = NULL;
    GPtrArray *parts = NULL;
    GArray *indexes = NULL;
    const char *error;
    JSValueRef *values;
    JSObjectRef array;
    guint count;
    guint index;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "components", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (argument_count < 2 || !JSValueIsString(context, arguments[1])) {
        set_exception(context, exception, "components requires a string.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    type = js_string(context, arguments[1]);
    error = graphics_world_components(graphics_view_world(binding->view), id, type, &parts, &indexes);
    g_free(type);
    g_free(id);
    if (!throw_status(context, exception, error, NULL)) {
        if (parts != NULL) g_ptr_array_free(parts, TRUE);
        if (indexes != NULL) g_array_free(indexes, TRUE);
        return JSValueMakeUndefined(context);
    }
    count = parts != NULL ? parts->len : 0;
    values = g_new(JSValueRef, count > 0 ? count : 1);
    for (index = 0; index < count; index++) {
        int stored = g_array_index(indexes, int, index);
        values[index] = export_part(context, g_ptr_array_index(parts, index), stored);
    }
    array = JSObjectMakeArray(context, count, count > 0 ? values : NULL, NULL);
    g_free(values);
    if (parts != NULL) g_ptr_array_free(parts, TRUE);
    if (indexes != NULL) g_array_free(indexes, TRUE);
    return array;
}

static JSValueRef
stage_field(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
            size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    char *name = NULL;
    int index = 0;
    GraphicsField *field = NULL;
    const char *error;
    JSValueRef value;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "field", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (!read_component_index(context, argument_count, arguments, 1, "field", &index, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    name = argument_count > 2 && JSValueIsString(context, arguments[2])
        ? js_string(context, arguments[2]) : g_strdup("");
    error = graphics_world_field(graphics_view_world(binding->view), id, index, name, &field);
    g_free(name);
    g_free(id);
    if (!throw_status(context, exception, error, NULL)) return JSValueMakeUndefined(context);
    value = field_to_js(context, field);
    graphics_field_free(field);
    return value;
}

static JSValueRef
stage_set_field(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    char *name = NULL;
    char *json = NULL;
    JsonNode *node = NULL;
    GraphicsField *field = NULL;
    char *owned = NULL;
    int index = 0;
    const char *error = NULL;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "setField", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (!read_component_index(context, argument_count, arguments, 1, "setField", &index, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    name = argument_count > 2 && JSValueIsString(context, arguments[2])
        ? js_string(context, arguments[2]) : g_strdup("");
    if (argument_count > 3) json = js_json(context, arguments[3], NULL);
    if (json != NULL) node = parse_json_text(json);
    g_free(json);
    owned = graphics_scene_read_field_value(node, name, &field);
    if (node != NULL) json_node_free(node);
    if (owned == NULL) {
        error = graphics_world_set_field(graphics_view_world(binding->view), id, index, name, field);
    }
    graphics_field_free(field);
    if (owned != NULL) set_exception(context, exception, owned);
    else throw_status(context, exception, error, NULL);
    g_free(owned);
    g_free(name);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_find(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
           size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id;
    char *found;
    JSStringRef text;
    JSValueRef value;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        text = JSStringCreateWithUTF8CString("");
        value = JSValueMakeString(context, text);
        JSStringRelease(text);
        return value;
    }
    id = js_string(context, arguments[0]);
    found = graphics_world_find(graphics_view_world(binding->view), id);
    g_free(id);
    text = JSStringCreateWithUTF8CString(found != NULL ? found : "");
    value = JSValueMakeString(context, text);
    JSStringRelease(text);
    g_free(found);
    return value;
}

static JSValueRef
stage_find_tag(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
               size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *tag;
    GPtrArray *ids = NULL;
    const char *error;
    JSObjectRef array;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, "tag must be a string.");
        return JSValueMakeUndefined(context);
    }
    tag = js_string(context, arguments[0]);
    error = graphics_world_find_tag(graphics_view_world(binding->view), tag, &ids);
    g_free(tag);
    if (!throw_status(context, exception, error, NULL)) {
        if (ids != NULL) g_ptr_array_free(ids, TRUE);
        return JSValueMakeUndefined(context);
    }
    array = strings_to_array(context, ids);
    if (ids != NULL) g_ptr_array_free(ids, TRUE);
    return array;
}

static JSValueRef
stage_find_layer(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    double number;
    GPtrArray *ids = NULL;
    const char *error;
    JSObjectRef array;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count < 1 || !JSValueIsNumber(context, arguments[0])) {
        set_exception(context, exception, "layer must be an integer from 0 through 31.");
        return JSValueMakeUndefined(context);
    }
    number = JSValueToNumber(context, arguments[0], NULL);
    if (!isfinite(number) || number != floor(number) || number < 0.0 || number > 31.0) {
        set_exception(context, exception, "layer must be an integer from 0 through 31.");
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_find_layer(graphics_view_world(binding->view), (int) number, &ids);
    if (!throw_status(context, exception, error, NULL)) {
        if (ids != NULL) g_ptr_array_free(ids, TRUE);
        return JSValueMakeUndefined(context);
    }
    array = strings_to_array(context, ids);
    if (ids != NULL) g_ptr_array_free(ids, TRUE);
    return array;
}

static JSValueRef
stage_broadcast(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *name = NULL;
    GraphicsBroadcastExtra extra;
    char *owned = NULL;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    memset(&extra, 0, sizeof extra);
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        name = argument_count < 1 || JSValueIsUndefined(context, arguments[0])
            ? g_strdup("undefined")
            : js_string(context, arguments[0]);
        owned = g_strdup_printf("Unknown broadcast '%s'.", name != NULL ? name : "");
        set_exception(context, exception, owned);
        g_free(owned);
        g_free(name);
        return JSValueMakeUndefined(context);
    }
    name = js_string(context, arguments[0]);
    if (argument_count > 1) owned = read_js_broadcast(context, arguments[1], &extra);
    if (owned == NULL) {
        error = graphics_world_broadcast(graphics_view_world(binding->view), name, &extra);
        if (error == NULL) error = commit_world(binding->view);
        throw_status(context, exception, error, NULL);
    } else {
        set_exception(context, exception, owned);
    }
    clear_broadcast_extra(&extra);
    g_free(owned);
    g_free(name);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_schedule(JSContextRef context, JSObjectRef this_object, size_t argument_count,
               const JSValueRef arguments[], JSValueRef *exception, gboolean every)
{
    GraphicsBinding *binding;
    double seconds;
    char *source = NULL;
    int id = 0;
    const char *error;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count < 1 || !JSValueIsNumber(context, arguments[0])) {
        set_exception(context, exception, "seconds must be a finite number.");
        return JSValueMakeUndefined(context);
    }
    seconds = JSValueToNumber(context, arguments[0], NULL);
    if (argument_count < 2 || !JSValueIsString(context, arguments[1])) {
        set_exception(context, exception, "source must be a non-empty string.");
        return JSValueMakeUndefined(context);
    }
    source = js_string(context, arguments[1]);
    error = every
        ? graphics_world_every(graphics_view_world(binding->view), seconds, source, &id)
        : graphics_world_after(graphics_view_world(binding->view), seconds, source, &id);
    g_free(source);
    if (!throw_status(context, exception, error, NULL)) return JSValueMakeUndefined(context);
    graphics_view_set_animating(binding->view, TRUE);
    return JSValueMakeNumber(context, id);
}

static JSValueRef
stage_after(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
            size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    return stage_schedule(context, this_object, argument_count, arguments, exception, FALSE);
}

static JSValueRef
stage_every(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
            size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    return stage_schedule(context, this_object, argument_count, arguments, exception, TRUE);
}

static JSValueRef
stage_cancel(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    double number;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count < 1 || !JSValueIsNumber(context, arguments[0])) return JSValueMakeUndefined(context);
    number = JSValueToNumber(context, arguments[0], NULL);
    if (!isfinite(number) || number != floor(number) ||
        number > (double) INT_MAX || number < (double) INT_MIN) {
        return JSValueMakeUndefined(context);
    }
    graphics_world_cancel(graphics_view_world(binding->view), (int) number);
    graphics_view_set_animating(binding->view, TRUE);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_replace_scene(JSContextRef context, JSObjectRef this_object, size_t argument_count,
                    const JSValueRef arguments[], JSValueRef *exception, gboolean replace,
                    const char *empty_message)
{
    GraphicsBinding *binding;
    char *path = NULL;
    const char *listed;
    char *file_error;
    GraphicsLoadedScene loaded;
    const char *world_error = NULL;
    const char *sync_error;
    GraphicsWorld *world;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_scene_path(context, argument_count, arguments, empty_message, &path, exception)) {
        return JSValueMakeUndefined(context);
    }
    listed = graphics_world_listed_scene(path);
    if (listed != NULL) {
        throw_status(context, exception, listed, NULL);
        g_free(path);
        return JSValueMakeUndefined(context);
    }
    memset(&loaded, 0, sizeof loaded);
    file_error = graphics_scene_load_path(path, read_scene_text, NULL, &loaded);
    if (file_error != NULL) {
        set_exception(context, exception, file_error);
        g_free(file_error);
        graphics_loaded_scene_clear(&loaded);
        g_free(path);
        return JSValueMakeUndefined(context);
    }
    world = graphics_view_world(binding->view);
    if (replace) {
        world_error = graphics_world_load_scene(world, loaded.placements, &loaded.camera, path,
                                                invoke_world_script, binding);
        if (world_error == NULL) graphics_loaded_apply_environment(&loaded, world, TRUE);
    } else {
        world_error = graphics_world_add_scene(world, loaded.placements, &loaded.camera, path);
        if (world_error == NULL) world_error = graphics_view_drain(binding->view);
        if (world_error == NULL) graphics_loaded_apply_environment(&loaded, world, FALSE);
    }
    graphics_loaded_scene_clear(&loaded);
    sync_error = graphics_view_sync(binding->view);
    if (world_error == NULL) world_error = sync_error;
    throw_status(context, exception, world_error, NULL);
    g_free(path);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_load(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
           size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    return stage_replace_scene(context, this_object, argument_count, arguments, exception, TRUE,
                               "load requires a scene path.");
}

static JSValueRef
stage_load_additive(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                    size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    return stage_replace_scene(context, this_object, argument_count, arguments, exception, FALSE,
                               "loadAdditive requires a scene path.");
}

static JSValueRef
stage_unload(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *path = NULL;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_scene_path(context, argument_count, arguments, "unload requires a scene path.", &path, exception)) {
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_unload(graphics_view_world(binding->view), path);
    if (error == NULL) error = commit_world(binding->view);
    throw_status(context, exception, error, NULL);
    g_free(path);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_set_parameter(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                    size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    char *name = NULL;
    int index = 0;
    gboolean boolean = FALSE;
    gboolean flag = FALSE;
    double number = NAN;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "setParameter", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (!read_component_index(context, argument_count, arguments, 1, "setParameter", &index, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    name = argument_count > 2 && JSValueIsString(context, arguments[2])
        ? js_string(context, arguments[2]) : g_strdup("");
    if (argument_count > 3 && JSValueIsBoolean(context, arguments[3])) {
        boolean = TRUE;
        flag = JSValueToBoolean(context, arguments[3]);
    } else if (argument_count > 3 && JSValueIsNumber(context, arguments[3])) {
        number = JSValueToNumber(context, arguments[3], NULL);
    }
    error = graphics_world_set_parameter(graphics_view_world(binding->view), id, index, name,
                                        boolean, flag, number);
    throw_status(context, exception, error, NULL);
    g_free(name);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_set_trigger(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    char *name = NULL;
    int index = 0;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "setTrigger", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (!read_component_index(context, argument_count, arguments, 1, "setTrigger", &index, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    name = argument_count > 2 && JSValueIsString(context, arguments[2])
        ? js_string(context, arguments[2]) : g_strdup("");
    error = graphics_world_set_trigger(graphics_view_world(binding->view), id, index, name);
    throw_status(context, exception, error, NULL);
    g_free(name);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_animator(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
               size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    char *state = NULL;
    double time = 0.0;
    const char *error;
    JSObjectRef object;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "animator", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_animator(graphics_view_world(binding->view), id, &state, &time);
    g_free(id);
    if (!throw_status(context, exception, error, NULL)) return JSValueMakeUndefined(context);
    object = make_object(context);
    set_string(context, object, "state", state != NULL ? state : "");
    set_number(context, object, "time", time);
    g_free(state);
    return object;
}

static JSValueRef
stage_set_pause(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count < 1 || !JSValueIsBoolean(context, arguments[0])) {
        set_exception(context, exception, "setPause requires a boolean.");
        return JSValueMakeUndefined(context);
    }
    graphics_world_set_pause(graphics_view_world(binding->view), JSValueToBoolean(context, arguments[0]));
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_set_time_scale(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                     size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count < 1 || !JSValueIsNumber(context, arguments[0])) {
        set_exception(context, exception, "timeScale must be a finite number.");
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_set_time_scale(graphics_view_world(binding->view),
                                          JSValueToNumber(context, arguments[0], NULL));
    throw_status(context, exception, error, NULL);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_set_fixed_step(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                     size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count < 1 || !JSValueIsNumber(context, arguments[0])) {
        set_exception(context, exception, "fixed step must be a finite number.");
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_set_fixed_step(graphics_view_world(binding->view),
                                          JSValueToNumber(context, arguments[0], NULL));
    throw_status(context, exception, error, NULL);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_alpha(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
            size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    (void) function;
    (void) argument_count;
    (void) arguments;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    return JSValueMakeNumber(context, graphics_world_alpha(graphics_view_world(binding->view)));
}

static JSValueRef
stage_time(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
           size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    (void) function;
    (void) argument_count;
    (void) arguments;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    return JSValueMakeNumber(context, graphics_world_time(graphics_view_world(binding->view)));
}

static JSValueRef
stage_safe_area(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    GraphicsSafeArea area;
    JSObjectRef result;
    (void) function;
    (void) argument_count;
    (void) arguments;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    area = graphics_world_safe_area(graphics_view_world(binding->view));
    result = make_object(context);
    set_number(context, result, "left", area.left);
    set_number(context, result, "top", area.top);
    set_number(context, result, "right", area.right);
    set_number(context, result, "bottom", area.bottom);
    return result;
}

static JSValueRef
stage_audio(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
            size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    char *action = NULL;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "audio", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    action = argument_count > 1 && JSValueIsString(context, arguments[1])
        ? js_string(context, arguments[1]) : g_strdup("");
    error = graphics_world_audio(graphics_view_world(binding->view), id, action);
    throw_status(context, exception, error, NULL);
    g_free(action);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_mix(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
          size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *group = NULL;
    double volume;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    group = argument_count > 0 && JSValueIsString(context, arguments[0])
        ? js_string(context, arguments[0]) : g_strdup("");
    if (!read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "volume",
                        &volume, exception)) {
        g_free(group);
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_mix(graphics_view_world(binding->view), group, volume);
    throw_status(context, exception, error, NULL);
    g_free(group);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_reject_component_list(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                            size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    (void) function;
    (void) argument_count;
    (void) arguments;
    if (!require_live(context, this_object, &binding, exception)) {
        return JSValueMakeUndefined(context);
    }
    (void) binding;
    set_exception(context, exception, "The Linux stage keeps one drawable per id.");
    return JSValueMakeUndefined(context);
}

static gboolean
read_js_finite(JSContextRef context, JSValueRef value, const char *name,
               double *out, JSValueRef *exception)
{
    double number = NAN;
    char *message;
    if (value != NULL && JSValueIsNumber(context, value)) {
        number = JSValueToNumber(context, value, NULL);
    }
    if (!isfinite(number)) {
        message = g_strdup_printf("%s must be a finite number.", name);
        set_exception(context, exception, message);
        g_free(message);
        return FALSE;
    }
    *out = number;
    return TRUE;
}

static gboolean
read_js_mask(JSContextRef context, size_t argument_count, const JSValueRef arguments[],
             size_t index, guint32 *out, JSValueRef *exception)
{
    double number;
    if (argument_count <= index || JSValueIsUndefined(context, arguments[index])) {
        *out = 0xffffffffu;
        return TRUE;
    }
    if (!JSValueIsNumber(context, arguments[index])) {
        set_exception(context, exception, "mask must be a finite number.");
        return FALSE;
    }
    number = JSValueToNumber(context, arguments[index], NULL);
    if (!isfinite(number)) {
        set_exception(context, exception, "mask must be a finite number.");
        return FALSE;
    }
    *out = (guint32) ((guint64) number & 0xffffffffu);
    return TRUE;
}

static JSValueRef
stage_set_gravity(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    JSObjectRef object;
    JSStringRef x_key;
    JSStringRef y_key;
    double x = 0.0, y = 0.0;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count < 1 || !JSValueIsObject(context, arguments[0]) ||
        JSValueIsNull(context, arguments[0])) {
        set_exception(context, exception, "gravity must be an object.");
        return JSValueMakeUndefined(context);
    }
    object = JSValueToObject(context, arguments[0], exception);
    if (object == NULL) return JSValueMakeUndefined(context);
    x_key = JSStringCreateWithUTF8CString("x");
    y_key = JSStringCreateWithUTF8CString("y");
    {
        JSValueRef x_val = JSObjectGetProperty(context, object, x_key, NULL);
        JSValueRef y_val = JSObjectGetProperty(context, object, y_key, NULL);
        JSStringRelease(x_key);
        JSStringRelease(y_key);
        if (!read_js_finite(context, x_val, "gravity.x", &x, exception) ||
            !read_js_finite(context, y_val, "gravity.y", &y, exception)) {
            return JSValueMakeUndefined(context);
        }
    }
    error = graphics_world_set_gravity(graphics_view_world(binding->view), x, y);
    throw_status(context, exception, error, NULL);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_set_physics_matrix(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                         size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    JSObjectRef array;
    JSStringRef length_key;
    JSValueRef length_val;
    char *owned[32];
    const char *rows[32];
    const char *error;
    int i;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count < 1 || !JSValueIsArray(context, arguments[0])) {
        set_exception(context, exception, "physics matrix must be 32 strings.");
        return JSValueMakeUndefined(context);
    }
    array = JSValueToObject(context, arguments[0], exception);
    if (array == NULL) return JSValueMakeUndefined(context);
    length_key = JSStringCreateWithUTF8CString("length");
    length_val = JSObjectGetProperty(context, array, length_key, NULL);
    JSStringRelease(length_key);
    if (JSValueToNumber(context, length_val, NULL) != 32.0) {
        set_exception(context, exception, "physics matrix must be 32 strings.");
        return JSValueMakeUndefined(context);
    }
    memset(owned, 0, sizeof owned);
    for (i = 0; i < 32; i++) {
        JSValueRef item = JSObjectGetPropertyAtIndex(context, array, (unsigned) i, NULL);
        if (!JSValueIsString(context, item)) {
            int j;
            for (j = 0; j < i; j++) g_free(owned[j]);
            set_exception(context, exception, "physics matrix must be 32 strings.");
            return JSValueMakeUndefined(context);
        }
        owned[i] = js_string(context, item);
        rows[i] = owned[i];
    }
    error = graphics_world_set_physics_matrix(graphics_view_world(binding->view), rows);
    for (i = 0; i < 32; i++) g_free(owned[i]);
    throw_status(context, exception, error, NULL);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_set_velocity(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                   size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    double vx = 0.0, vy = 0.0;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "velocity", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (!read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "vx", &vx, exception) ||
        !read_js_finite(context, argument_count > 2 ? arguments[2] : NULL, "vy", &vy, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_set_velocity(graphics_view_world(binding->view), id, vx, vy);
    g_free(id);
    throw_status(context, exception, error, NULL);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_body_state(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    GraphicsBodyState2d state;
    JSObjectRef result;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "body", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    memset(&state, 0, sizeof state);
    error = graphics_world_body_state(graphics_view_world(binding->view), id, &state);
    g_free(id);
    if (!throw_status(context, exception, error, NULL)) return JSValueMakeUndefined(context);
    result = make_object(context);
    set_number(context, result, "x", state.x);
    set_number(context, result, "y", state.y);
    set_number(context, result, "vx", state.vx);
    set_number(context, result, "vy", state.vy);
    set_number(context, result, "rotation", state.rotation);
    return result;
}

static JSValueRef
stage_raycast2d(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    double x = 0.0, y = 0.0, dx = 0.0, dy = 0.0;
    guint32 mask = 0xffffffffu;
    gboolean has_hit = FALSE;
    GraphicsRaycastHit2d hit;
    JSObjectRef result;
    JSStringRef id_text;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_js_finite(context, argument_count > 0 ? arguments[0] : NULL, "x", &x, exception) ||
        !read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "y", &y, exception) ||
        !read_js_finite(context, argument_count > 2 ? arguments[2] : NULL, "dx", &dx, exception) ||
        !read_js_finite(context, argument_count > 3 ? arguments[3] : NULL, "dy", &dy, exception) ||
        !read_js_mask(context, argument_count, arguments, 4, &mask, exception)) {
        return JSValueMakeUndefined(context);
    }
    memset(&hit, 0, sizeof hit);
    error = graphics_world_raycast2d(graphics_view_world(binding->view), x, y, dx, dy, mask,
                                     &has_hit, &hit);
    if (!throw_status(context, exception, error, NULL)) {
        g_free(hit.id);
        return JSValueMakeUndefined(context);
    }
    if (!has_hit) {
        g_free(hit.id);
        return JSValueMakeNull(context);
    }
    result = make_object(context);
    id_text = JSStringCreateWithUTF8CString(hit.id != NULL ? hit.id : "");
    set_property(context, result, "id", JSValueMakeString(context, id_text));
    JSStringRelease(id_text);
    set_number(context, result, "x", hit.x);
    set_number(context, result, "y", hit.y);
    set_number(context, result, "nx", hit.nx);
    set_number(context, result, "ny", hit.ny);
    set_number(context, result, "distance", hit.distance);
    g_free(hit.id);
    return result;
}

static JSValueRef
stage_overlap2d(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    double x = 0.0, y = 0.0, radius = 0.0;
    guint32 mask = 0xffffffffu;
    GPtrArray *ids = NULL;
    JSValueRef *items = NULL;
    JSObjectRef result;
    const char *error;
    guint i;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_js_finite(context, argument_count > 0 ? arguments[0] : NULL, "x", &x, exception) ||
        !read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "y", &y, exception) ||
        !read_js_finite(context, argument_count > 2 ? arguments[2] : NULL, "radius", &radius, exception) ||
        !read_js_mask(context, argument_count, arguments, 3, &mask, exception)) {
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_overlap2d(graphics_view_world(binding->view), x, y, radius, mask, &ids);
    if (!throw_status(context, exception, error, NULL)) {
        if (ids != NULL) g_ptr_array_free(ids, TRUE);
        return JSValueMakeUndefined(context);
    }
    if (ids != NULL && ids->len > 0) {
        items = g_new(JSValueRef, ids->len);
        for (i = 0; i < ids->len; i++) {
            JSStringRef text = JSStringCreateWithUTF8CString(g_ptr_array_index(ids, i));
            items[i] = JSValueMakeString(context, text);
            JSStringRelease(text);
        }
    }
    result = JSObjectMakeArray(context, ids != NULL ? ids->len : 0, items, NULL);
    g_free(items);
    if (ids != NULL) g_ptr_array_free(ids, TRUE);
    return result;
}

static JSValueRef
stage_move2d(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    double dx = 0.0, dy = 0.0;
    GraphicsMoveResult2d moved;
    JSObjectRef result;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "move2d", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (!read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "dx", &dx, exception) ||
        !read_js_finite(context, argument_count > 2 ? arguments[2] : NULL, "dy", &dy, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    memset(&moved, 0, sizeof moved);
    error = graphics_world_move2d(graphics_view_world(binding->view), id, dx, dy, &moved);
    g_free(id);
    if (!throw_status(context, exception, error, NULL)) return JSValueMakeUndefined(context);
    graphics_view_sync(binding->view);
    result = make_object(context);
    set_number(context, result, "x", moved.x);
    set_number(context, result, "y", moved.y);
    set_property(context, result, "grounded", JSValueMakeBoolean(context, moved.grounded));
    return result;
}

static gboolean read_js_nav_point(JSContextRef context, JSValueRef value, const char *name,
                                  double *x, double *y, double *z, JSValueRef *exception)
{
    const char *keys[3] = {"x", "y", "z"};
    double *out[3] = {x, y, z};
    int i;
    if (value == NULL || !JSValueIsObject(context, value) || JSValueIsArray(context, value)) {
        char *message = g_strdup_printf("%s must be an object.", name);
        set_exception(context, exception, message);
        g_free(message);
        return FALSE;
    }
    for (i = 0; i < 3; i++) {
        JSStringRef key = JSStringCreateWithUTF8CString(keys[i]);
        JSValueRef prop = JSObjectGetProperty(context, JSValueToObject(context, value, NULL), key, NULL);
        JSStringRelease(key);
        *out[i] = JSValueToNumber(context, prop, NULL);
        if (!isfinite(*out[i])) {
            char *message = g_strdup_printf("%s.%s must be a finite number.", name, keys[i]);
            set_exception(context, exception, message);
            g_free(message);
            return FALSE;
        }
    }
    return TRUE;
}

static JSValueRef
stage_set_velocity3d(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                     size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    double vx = 0.0, vy = 0.0, vz = 0.0;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "velocity3d", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (!read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "vx", &vx, exception) ||
        !read_js_finite(context, argument_count > 2 ? arguments[2] : NULL, "vy", &vy, exception) ||
        !read_js_finite(context, argument_count > 3 ? arguments[3] : NULL, "vz", &vz, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_set_velocity3d(graphics_view_world(binding->view), id, vx, vy, vz);
    g_free(id);
    throw_status(context, exception, error, NULL);
    return JSValueMakeUndefined(context);
}

static JSValueRef
stage_body_state3d(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                   size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    GraphicsBodyState3d state;
    JSObjectRef result;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "body3d", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    memset(&state, 0, sizeof state);
    error = graphics_world_body_state3d(graphics_view_world(binding->view), id, &state);
    g_free(id);
    if (!throw_status(context, exception, error, NULL)) return JSValueMakeUndefined(context);
    result = make_object(context);
    set_number(context, result, "x", state.x);
    set_number(context, result, "y", state.y);
    set_number(context, result, "z", state.z);
    set_number(context, result, "vx", state.vx);
    set_number(context, result, "vy", state.vy);
    set_number(context, result, "vz", state.vz);
    return result;
}

static JSValueRef
stage_move3d(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    double dx = 0.0, dy = 0.0, dz = 0.0;
    gboolean grounded = FALSE;
    JSObjectRef result;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "move3d", &id, exception)) {
        return JSValueMakeUndefined(context);
    }
    if (!read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "dx", &dx, exception) ||
        !read_js_finite(context, argument_count > 2 ? arguments[2] : NULL, "dy", &dy, exception) ||
        !read_js_finite(context, argument_count > 3 ? arguments[3] : NULL, "dz", &dz, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_move3d(graphics_view_world(binding->view), id, dx, dy, dz, &grounded);
    g_free(id);
    if (!throw_status(context, exception, error, NULL)) return JSValueMakeUndefined(context);
    graphics_view_sync(binding->view);
    result = make_object(context);
    set_property(context, result, "grounded", JSValueMakeBoolean(context, grounded));
    return result;
}

static JSValueRef
stage_raycast3d(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    double ox = 0.0, oy = 0.0, oz = 0.0, dx = 0.0, dy = 0.0, dz = 0.0;
    guint32 mask = 0xffffffffu;
    GraphicsRaycastHit3d hit;
    JSObjectRef result;
    JSStringRef id_text;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_js_nav_point(context, argument_count > 0 ? arguments[0] : NULL, "origin", &ox, &oy, &oz, exception) ||
        !read_js_nav_point(context, argument_count > 1 ? arguments[1] : NULL, "direction", &dx, &dy, &dz, exception) ||
        !read_js_mask(context, argument_count, arguments, 2, &mask, exception)) {
        return JSValueMakeUndefined(context);
    }
    memset(&hit, 0, sizeof hit);
    error = graphics_world_raycast3d(graphics_view_world(binding->view), ox, oy, oz, dx, dy, dz, mask, &hit);
    if (!throw_status(context, exception, error, NULL)) {
        g_free(hit.id);
        return JSValueMakeUndefined(context);
    }
    if (!hit.hit) {
        g_free(hit.id);
        return JSValueMakeNull(context);
    }
    result = make_object(context);
    id_text = JSStringCreateWithUTF8CString(hit.id != NULL ? hit.id : "");
    set_property(context, result, "id", JSValueMakeString(context, id_text));
    JSStringRelease(id_text);
    set_number(context, result, "x", hit.x);
    set_number(context, result, "y", hit.y);
    set_number(context, result, "z", hit.z);
    set_number(context, result, "nx", hit.nx);
    set_number(context, result, "ny", hit.ny);
    set_number(context, result, "nz", hit.nz);
    set_number(context, result, "distance", hit.distance);
    g_free(hit.id);
    return result;
}

static JSValueRef stage_tile(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    double column = 0.0, row = 0.0, tile = 0.0;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "tile", &id, exception)) return JSValueMakeUndefined(context);
    if (!read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "column", &column, exception) ||
        !read_js_finite(context, argument_count > 2 ? arguments[2] : NULL, "row", &row, exception)) {
        g_free(id); return JSValueMakeUndefined(context);
    }
    error = graphics_world_tile(graphics_view_world(binding->view), id, column, row, &tile);
    g_free(id);
    if (!throw_status(context, exception, error, NULL)) return JSValueMakeUndefined(context);
    return JSValueMakeNumber(context, tile);
}

static JSValueRef stage_set_tile(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    double column = 0.0, row = 0.0, tile = 0.0;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "setTile", &id, exception)) return JSValueMakeUndefined(context);
    if (!read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "column", &column, exception) ||
        !read_js_finite(context, argument_count > 2 ? arguments[2] : NULL, "row", &row, exception) ||
        !read_js_finite(context, argument_count > 3 ? arguments[3] : NULL, "tile", &tile, exception)) {
        g_free(id); return JSValueMakeUndefined(context);
    }
    error = graphics_world_set_tile(graphics_view_world(binding->view), id, column, row, tile);
    g_free(id);
    if (!throw_status(context, exception, error, NULL)) return JSValueMakeUndefined(context);
    graphics_view_sync(binding->view);
    return JSValueMakeUndefined(context);
}

static JSValueRef stage_path(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL, *json = NULL;
    double fc = 0.0, fr = 0.0, tc = 0.0, tr = 0.0;
    const char *error;
    JSValueRef result;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "path", &id, exception)) return JSValueMakeUndefined(context);
    if (!read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "fromColumn", &fc, exception) ||
        !read_js_finite(context, argument_count > 2 ? arguments[2] : NULL, "fromRow", &fr, exception) ||
        !read_js_finite(context, argument_count > 3 ? arguments[3] : NULL, "toColumn", &tc, exception) ||
        !read_js_finite(context, argument_count > 4 ? arguments[4] : NULL, "toRow", &tr, exception)) {
        g_free(id); return JSValueMakeUndefined(context);
    }
    error = graphics_world_tile_path(graphics_view_world(binding->view), id, fc, fr, tc, tr, &json);
    g_free(id);
    if (!throw_status(context, exception, error, NULL)) { g_free(json); return JSValueMakeUndefined(context); }
    if (json == NULL || g_str_equal(json, "null")) { g_free(json); return JSValueMakeNull(context); }
    {
        GPtrArray *items = g_ptr_array_new_with_free_func((GDestroyNotify) JSValueUnprotect);
        const char *cursor = json;
        while ((cursor = strstr(cursor, "\"column\":")) != NULL) {
            int column = (int) strtol(cursor + 9, NULL, 10);
            const char *row_at = strstr(cursor, "\"row\":");
            JSObjectRef cell = make_object(context);
            if (row_at == NULL) break;
            set_number(context, cell, "column", column);
            set_number(context, cell, "row", (double) strtol(row_at + 6, NULL, 10));
            JSValueProtect(context, cell);
            g_ptr_array_add(items, (gpointer) cell);
            cursor = row_at + 6;
        }
        result = JSObjectMakeArray(context, items->len, items->len > 0 ? (JSValueRef *) items->pdata : NULL, NULL);
        g_ptr_array_free(items, TRUE);
    }
    g_free(json);
    return result;
}

static JSValueRef stage_nav_path(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL, *json = NULL;
    double fx = 0.0, fy = 0.0, fz = 0.0, tx = 0.0, ty = 0.0, tz = 0.0;
    const char *error;
    JSValueRef result;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "navPath", &id, exception)) return JSValueMakeUndefined(context);
    if (!read_js_nav_point(context, argument_count > 1 ? arguments[1] : NULL, "from", &fx, &fy, &fz, exception) ||
        !read_js_nav_point(context, argument_count > 2 ? arguments[2] : NULL, "to", &tx, &ty, &tz, exception)) {
        g_free(id); return JSValueMakeUndefined(context);
    }
    error = graphics_world_nav_path(graphics_view_world(binding->view), id, fx, fz, tx, tz, &json);
    g_free(id);
    if (!throw_status(context, exception, error, NULL)) { g_free(json); return JSValueMakeUndefined(context); }
    if (json == NULL || g_str_equal(json, "null")) { g_free(json); return JSValueMakeNull(context); }
    {
        GPtrArray *items = g_ptr_array_new_with_free_func((GDestroyNotify) JSValueUnprotect);
        const char *cursor = json;
        while ((cursor = strstr(cursor, "\"x\":")) != NULL) {
            const char *y_at = strstr(cursor, "\"y\":");
            const char *z_at = y_at != NULL ? strstr(y_at, "\"z\":") : NULL;
            JSObjectRef point = make_object(context);
            if (y_at == NULL || z_at == NULL) break;
            set_number(context, point, "x", strtod(cursor + 4, NULL));
            set_number(context, point, "y", strtod(y_at + 4, NULL));
            set_number(context, point, "z", strtod(z_at + 4, NULL));
            JSValueProtect(context, point);
            g_ptr_array_add(items, (gpointer) point);
            cursor = z_at + 4;
        }
        result = JSObjectMakeArray(context, items->len, items->len > 0 ? (JSValueRef *) items->pdata : NULL, NULL);
        g_ptr_array_free(items, TRUE);
    }
    g_free(json);
    return result;
}

static JSValueRef stage_nav_block(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    double x = 0.0, z = 0.0, radius = 0.0;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "navBlock", &id, exception)) return JSValueMakeUndefined(context);
    if (!read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "x", &x, exception) ||
        !read_js_finite(context, argument_count > 2 ? arguments[2] : NULL, "z", &z, exception) ||
        !read_js_finite(context, argument_count > 3 ? arguments[3] : NULL, "radius", &radius, exception) || radius < 0.0) {
        g_free(id);
        if (exception != NULL && *exception == NULL) set_exception(context, exception, "navBlock requires finite coordinates and a non-negative radius.");
        return JSValueMakeUndefined(context);
    }
    graphics_world_nav_block(graphics_view_world(binding->view), id, x, z, radius);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef stage_nav_clear(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "navClear", &id, exception)) return JSValueMakeUndefined(context);
    graphics_world_nav_clear(graphics_view_world(binding->view), id);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSValueRef stage_pool(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *path = NULL;
    char *id = NULL;
    double count = 0.0;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count > 0 && JSValueIsString(context, arguments[0])) path = js_string(context, arguments[0]);
    if (path == NULL || path[0] == '\0') {
        g_free(path);
        set_exception(context, exception, "pool requires a component path.");
        return JSValueMakeUndefined(context);
    }
    if (!read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "count", &count, exception) ||
        count != floor(count) || count < 1 || count > 200) {
        g_free(path);
        if (exception != NULL && *exception == NULL) set_exception(context, exception, "count must be from 1 through 200.");
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_pool(graphics_view_world(binding->view), path, (int) count, &id);
    g_free(path);
    if (error != NULL) {
        set_exception(context, exception, error);
        return JSValueMakeUndefined(context);
    }
    error = graphics_view_drain(binding->view);
    if (error != NULL) {
        g_free(id);
        set_exception(context, exception, error);
        return JSValueMakeUndefined(context);
    }
    {
        JSStringRef text = JSStringCreateWithUTF8CString(id != NULL ? id : "");
        JSValueRef result = JSValueMakeString(context, text);
        JSStringRelease(text);
        g_free(id);
        return result;
    }
}

static JSValueRef stage_acquire(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *pool_id = NULL;
    char *id = NULL;
    double x = 0.0, y = 0.0, z = 0.0;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count > 0 && JSValueIsString(context, arguments[0])) pool_id = js_string(context, arguments[0]);
    if (pool_id == NULL || pool_id[0] == '\0') {
        g_free(pool_id);
        set_exception(context, exception, "acquire requires a pool id.");
        return JSValueMakeUndefined(context);
    }
    if (!read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "x", &x, exception) ||
        !read_js_finite(context, argument_count > 2 ? arguments[2] : NULL, "y", &y, exception) ||
        !read_js_finite(context, argument_count > 3 ? arguments[3] : NULL, "z", &z, exception)) {
        g_free(pool_id);
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_acquire(graphics_view_world(binding->view), pool_id, x, y, z, &id);
    g_free(pool_id);
    if (error != NULL) {
        set_exception(context, exception, error);
        return JSValueMakeUndefined(context);
    }
    error = graphics_view_drain(binding->view);
    if (error != NULL) {
        g_free(id);
        set_exception(context, exception, error);
        return JSValueMakeUndefined(context);
    }
    {
        JSStringRef text = JSStringCreateWithUTF8CString(id != NULL ? id : "");
        JSValueRef result = JSValueMakeString(context, text);
        JSStringRelease(text);
        g_free(id);
        return result;
    }
}

static JSValueRef stage_release(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count > 0 && JSValueIsString(context, arguments[0])) id = js_string(context, arguments[0]);
    if (id == NULL) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    error = graphics_world_release(graphics_view_world(binding->view), id);
    g_free(id);
    if (error != NULL) {
        set_exception(context, exception, error);
        return JSValueMakeUndefined(context);
    }
    error = graphics_view_drain(binding->view);
    if (error != NULL) set_exception(context, exception, error);
    return JSValueMakeUndefined(context);
}

static JSValueRef stage_stats(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                              size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *json, *script;
    JSStringRef string;
    JSValueRef result;
    (void) function; (void) argument_count; (void) arguments;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    json = graphics_world_stats_json(graphics_view_world(binding->view));
    string = JSStringCreateWithUTF8CString(json);
    g_free(json);
    result = JSValueMakeFromJSONString(context, string);
    JSStringRelease(string);
    return result;
}

static char *stage_json_text(JSContextRef context, JSValueRef value, JSValueRef *exception)
{
    JSObjectRef global;
    JSStringRef name;
    JSValueRef json_value;
    JSValueRef stringify;
    JSValueRef result;
    JSStringRef text;
    char *copy;
    size_t size;
    if (value == NULL || JSValueIsUndefined(context, value) || JSValueIsNull(context, value)) {
        return g_strdup("null");
    }
    if (JSValueIsString(context, value)) {
        text = JSValueToStringCopy(context, value, exception);
        if (text == NULL) return NULL;
        size = JSStringGetMaximumUTF8CStringSize(text);
        copy = g_malloc(size);
        JSStringGetUTF8CString(text, copy, size);
        JSStringRelease(text);
        return copy;
    }
    global = JSContextGetGlobalObject(context);
    name = JSStringCreateWithUTF8CString("JSON");
    json_value = JSObjectGetProperty(context, global, name, exception);
    JSStringRelease(name);
    if (json_value == NULL || (exception != NULL && *exception != NULL)) return NULL;
    name = JSStringCreateWithUTF8CString("stringify");
    stringify = JSObjectGetProperty(context, JSValueToObject(context, json_value, NULL), name, exception);
    JSStringRelease(name);
    if (stringify == NULL || (exception != NULL && *exception != NULL)) return NULL;
    {
        JSValueRef args[1];
        args[0] = value;
        result = JSObjectCallAsFunction(context, JSValueToObject(context, stringify, NULL),
                                        JSValueToObject(context, json_value, NULL), 1, args, exception);
    }
    if (result == NULL || (exception != NULL && *exception != NULL)) return NULL;
    text = JSValueToStringCopy(context, result, exception);
    if (text == NULL) return NULL;
    size = JSStringGetMaximumUTF8CStringSize(text);
    copy = g_malloc(size);
    JSStringGetUTF8CString(text, copy, size);
    JSStringRelease(text);
    return copy;
}

static JSValueRef stage_capture(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *json;
    JSStringRef string;
    JSValueRef result;
    (void) function; (void) argument_count; (void) arguments;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    json = graphics_world_capture_json(graphics_view_world(binding->view));
    string = JSStringCreateWithUTF8CString(json);
    g_free(json);
    result = JSValueMakeFromJSONString(context, string);
    JSStringRelease(string);
    return result;
}

static JSValueRef stage_apply(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                              size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *text;
    const char *error;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    text = stage_json_text(context, argument_count > 0 ? arguments[0] : NULL, exception);
    if (text == NULL) return JSValueMakeUndefined(context);
    error = graphics_world_apply_capture(graphics_view_world(binding->view), text);
    g_free(text);
    if (error != NULL) set_exception(context, exception, error);
    return JSValueMakeUndefined(context);
}


static JSValueRef stage_replicate(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *path;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, "replicate requires a path.");
        return JSValueMakeUndefined(context);
    }
    path = js_string(context, arguments[0]);
    if (path == NULL || path[0] == '\0') {
        g_free(path);
        set_exception(context, exception, "replicate requires a path.");
        return JSValueMakeUndefined(context);
    }
    graphics_world_replicate(graphics_view_world(binding->view), path);
    g_free(path);
    return JSValueMakeUndefined(context);
}

static JSValueRef stage_remote(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                               size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL, *name = NULL;
    JSValueRef value;
    gboolean result;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "remote", &id, exception)) return JSValueMakeUndefined(context);
    if (argument_count < 2 || !JSValueIsString(context, arguments[1])) {
        g_free(id);
        set_exception(context, exception, "remote requires a name.");
        return JSValueMakeUndefined(context);
    }
    name = js_string(context, arguments[1]);
    if (name == NULL || name[0] == '\0') {
        g_free(id); g_free(name);
        set_exception(context, exception, "remote requires a name.");
        return JSValueMakeUndefined(context);
    }
    value = argument_count > 2 ? arguments[2] : NULL;
    if (value == NULL || !(JSValueIsNull(context, value) || JSValueIsBoolean(context, value) ||
                           JSValueIsNumber(context, value) || JSValueIsString(context, value))) {
        g_free(id); g_free(name);
        set_exception(context, exception, "remote value must be a number, string, boolean, or null.");
        return JSValueMakeUndefined(context);
    }
    result = graphics_world_remote(graphics_view_world(binding->view), id, name);
    g_free(id); g_free(name);
    return JSValueMakeBoolean(context, result);
}

static JSValueRef stage_interest(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id = NULL;
    double radius = 0.0;
    (void) function;
    if (!require_live(context, this_object, &binding, exception)) return JSValueMakeUndefined(context);
    if (!read_object_id(context, argument_count, arguments, "interest", &id, exception)) return JSValueMakeUndefined(context);
    if (!read_js_finite(context, argument_count > 1 ? arguments[1] : NULL, "radius", &radius, exception)) {
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    graphics_world_interest(graphics_view_world(binding->view), id, radius);
    g_free(id);
    return JSValueMakeUndefined(context);
}

static JSStaticFunction stage_functions[] = {
    { "sprite", stage_sprite, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "mesh", stage_mesh, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "camera", stage_camera, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "set", stage_set, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "addComponent", stage_add_component, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "removeComponent", stage_remove_component, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "components", stage_components, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "field", stage_field, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setField", stage_set_field, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "find", stage_find, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "findTag", stage_find_tag, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "findLayer", stage_find_layer, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "broadcast", stage_broadcast, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "after", stage_after, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "every", stage_every, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "cancel", stage_cancel, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "load", stage_load, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "loadAdditive", stage_load_additive, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "unload", stage_unload, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setParameter", stage_set_parameter, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setTrigger", stage_set_trigger, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "animator", stage_animator, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setPause", stage_set_pause, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setTimeScale", stage_set_time_scale, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setFixedStep", stage_set_fixed_step, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "alpha", stage_alpha, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "time", stage_time, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "audio", stage_audio, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "mix", stage_mix, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setGravity", stage_set_gravity, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setPhysicsMatrix", stage_set_physics_matrix, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setVelocity", stage_set_velocity, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "bodyState", stage_body_state, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "raycast2d", stage_raycast2d, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "overlap2d", stage_overlap2d, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "move2d", stage_move2d, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "safeArea", stage_safe_area, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "tile", stage_tile, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setTile", stage_set_tile, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "path", stage_path, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setTile", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "emit", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "timeline", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "path", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "navPath", stage_nav_path, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "navBlock", stage_nav_block, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "navClear", stage_nav_clear, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "capture", stage_capture, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "apply", stage_apply, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "stats", stage_stats, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "pool", stage_pool, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "acquire", stage_acquire, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "release", stage_release, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setVelocity3d", stage_set_velocity3d, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "bodyState3d", stage_body_state3d, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "move3d", stage_move3d, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "raycast3d", stage_raycast3d, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "replicate", stage_replicate, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "remote", stage_remote, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "interest", stage_interest, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setComponentEnabled", stage_set_component_enabled, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "get", stage_get, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "remove", stage_remove, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "onFrame", stage_on_frame, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "onPointer", stage_on_pointer, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

static JSValueRef
graphics_view_call(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                   size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    char *id = NULL;
    char *message;
    GraphicsView *view;
    GraphicsBinding *existing;
    GraphicsBinding *binding;
    JSObjectRef stage;
    (void) function;
    (void) this_object;
    if (argument_count < 1 || !JSValueIsString(context, arguments[0])) {
        set_exception(context, exception, "view requires a graphics control id.");
        return JSValueMakeUndefined(context);
    }
    id = js_string(context, arguments[0]);
    if (id[0] == '\0') {
        set_exception(context, exception, "view requires a graphics control id.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    view = graphics_view_lookup(id);
    if (view == NULL) {
        message = g_strdup_printf(
            "No graphics control with id '%s'. Call api.graphics.view from onReady.", id);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    if (graphics_view_failed(view)) {
        set_exception(context, exception, "Graphics is unavailable.");
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    existing = graphics_view_handler_data(view);
    if (existing != NULL && !existing->dead && existing->stage != NULL &&
        graphics_view_scene_loaded(view)) {
        g_free(id);
        return existing->stage;
    }
    binding = g_new0(GraphicsBinding, 1);
    binding->context = context;
    binding->view = view;
    binding->id = id;
    binding->behaviors = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    stage = JSObjectMake(context, stage_class, binding);
    binding->stage = stage;
    /* Keep the stage alive while awake runs. The caller roots the return value. */
    JSValueProtect(context, stage);
    graphics_view_set_handlers(view, on_frame, on_pointer, on_report, binding, binding_detach);
    graphics_view_set_script_invoke(view, invoke_world_script, binding);
    if (!graphics_view_scene_loaded(view)) {
        char *scene_error = graphics_view_apply_scene(view);
        if (scene_error != NULL) {
            graphics_view_set_script_invoke(view, NULL, NULL);
            JSObjectSetPrivate(stage, NULL);
            JSValueUnprotect(context, stage);
            graphics_view_set_handlers(view, NULL, NULL, NULL, NULL, NULL);
            release_behaviors(binding);
            g_free(binding->id);
            g_free(binding);
            set_exception(context, exception, scene_error);
            g_free(scene_error);
            return JSValueMakeUndefined(context);
        }
    }
    JSValueUnprotect(context, stage);
    return stage;
}

typedef struct {
    JSContextRef context;
    JSObjectRef stage;
    JSObjectRef reader;
} SceneReadContext;

static char *
read_stage_text(const char *path, gpointer user_data, char **error)
{
    SceneReadContext *read = user_data;
    JSStringRef path_string;
    JSValueRef argument;
    JSValueRef result;
    JSValueRef exception = NULL;
    char *text;
    if (read == NULL || read->reader == NULL) {
        return read_scene_text(path, NULL, error);
    }
    path_string = JSStringCreateWithUTF8CString(path != NULL ? path : "");
    argument = JSValueMakeString(read->context, path_string);
    JSStringRelease(path_string);
    result = JSObjectCallAsFunction(read->context, read->reader, read->stage, 1, &argument, &exception);
    if (exception != NULL || result == NULL) {
        if (error != NULL) {
            *error = exception != NULL ? js_string(read->context, exception)
                                       : g_strdup("Embedded resource was not found.");
        }
        return NULL;
    }
    text = js_string(read->context, result);
    return text;
}

static JSValueRef
graphics_apply_scene_call(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                          size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *path = NULL;
    JSObjectRef stage;
    JSValueRef reader_value;
    SceneReadContext read;
    char *text;
    char *file_error;
    GraphicsLoadedScene loaded;
    const char *world_error = NULL;
    const char *sync_error;
    GraphicsView *view;
    (void) function;
    (void) this_object;
    if (argument_count < 2 || !JSValueIsObject(context, arguments[0]) ||
        !JSValueIsString(context, arguments[1])) {
        set_exception(context, exception, "applyScene requires a stage and a scene path.");
        return JSValueMakeUndefined(context);
    }
    stage = JSValueToObject(context, arguments[0], NULL);
    binding = stage != NULL ? JSObjectGetPrivate(stage) : NULL;
    if (binding == NULL || binding->dead || binding->view == NULL ||
        graphics_view_failed(binding->view)) {
        set_exception(context, exception, "Graphics is unavailable.");
        return JSValueMakeUndefined(context);
    }
    path = js_string(context, arguments[1]);
    if (path == NULL || path[0] == '\0') {
        g_free(path);
        set_exception(context, exception, "applyScene requires a scene path.");
        return JSValueMakeUndefined(context);
    }
    reader_value = get_property(context, stage, "readResource");
    read.context = context;
    read.stage = stage;
    read.reader = (reader_value != NULL && JSValueIsObject(context, reader_value) &&
                   JSObjectIsFunction(context, (JSObjectRef) reader_value))
        ? (JSObjectRef) reader_value : NULL;
    text = read_stage_text(path, &read, &file_error);
    if (text == NULL) {
        set_exception(context, exception, file_error != NULL ? file_error : "Scene was not found.");
        g_free(file_error);
        g_free(path);
        return JSValueMakeUndefined(context);
    }
    memset(&loaded, 0, sizeof loaded);
    file_error = graphics_scene_load_text(text, -1, path, read_stage_text, &read, &loaded);
    g_free(text);
    if (file_error != NULL) {
        set_exception(context, exception, file_error);
        g_free(file_error);
        graphics_loaded_scene_clear(&loaded);
        g_free(path);
        return JSValueMakeUndefined(context);
    }
    view = binding->view;
    world_error = graphics_world_load_scene(graphics_view_world(view), loaded.placements,
                                            &loaded.camera, path, invoke_world_script, binding);
    if (world_error == NULL) graphics_loaded_apply_environment(&loaded, graphics_view_world(view), TRUE);
    graphics_loaded_scene_clear(&loaded);
    sync_error = graphics_view_sync(view);
    if (world_error == NULL) world_error = sync_error;
    graphics_view_set_scene_loaded(view, TRUE);
    throw_status(context, exception, world_error, NULL);
    g_free(path);
    return JSValueMakeUndefined(context);
}

static JSStaticFunction graphics_functions[] = {
    { "view", graphics_view_call, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "applyScene", graphics_apply_scene_call, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

JSObjectRef
graphics_api_create_play_stage(JSContextRef context, const char *view_id)
{
    GraphicsView *view;
    GraphicsBinding *binding;
    JSObjectRef stage;
    if (context == NULL) return NULL;
    view = graphics_view_lookup(view_id != NULL && view_id[0] != '\0' ? view_id : "scene-stage");
    if (view == NULL || graphics_view_failed(view)) return NULL;
    if (stage_class == NULL) {
        JSClassDefinition definition = kJSClassDefinitionEmpty;
        definition.className = "GraphicsStage";
        definition.staticFunctions = stage_functions;
        definition.finalize = stage_finalize;
        stage_class = JSClassCreate(&definition);
    }
    binding = g_new0(GraphicsBinding, 1);
    binding->context = context;
    binding->view = view;
    binding->id = g_strdup(view_id != NULL && view_id[0] != '\0' ? view_id : "scene-stage");
    binding->behaviors = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    binding->play_stage = TRUE;
    graphics_view_get_handlers(view, &binding->saved_handlers);
    stage = JSObjectMake(context, stage_class, binding);
    binding->stage = stage;
    JSValueProtect(context, stage);
    graphics_view_replace_handlers(view, on_frame, on_pointer, on_report, binding, binding_detach);
    return stage;
}

void
graphics_api_dispose_play_stage(JSObjectRef stage)
{
    GraphicsBinding *binding;
    if (stage == NULL) return;
    binding = JSObjectGetPrivate(stage);
    if (binding == NULL) return;
    binding->dead = TRUE;
    if (binding->view != NULL) {
        graphics_view_restore_handlers(binding->view, &binding->saved_handlers);
        binding->view = NULL;
    }
    release_callback(binding, &binding->frame);
    release_callback(binding, &binding->pointer);
    release_behaviors(binding);
    g_free(binding->id);
    g_free(binding);
    JSObjectSetPrivate(stage, NULL);
}

struct _GraphicsView *
graphics_api_play_stage_view(JSObjectRef stage)
{
    GraphicsBinding *binding = stage != NULL ? JSObjectGetPrivate(stage) : NULL;
    return binding != NULL && !binding->dead ? binding->view : NULL;
}

typedef struct {
    JSObjectRef stage;
} PlayGraphics;

static JSValueRef
play_graphics_view(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                   size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    PlayGraphics *graphics = JSObjectGetPrivate(this_object);
    (void) function;
    (void) argument_count;
    (void) arguments;
    if (graphics == NULL || graphics->stage == NULL) {
        set_exception(context, exception, "Graphics is unavailable.");
        return JSValueMakeUndefined(context);
    }
    return graphics->stage;
}

static void
play_graphics_finalize(JSObjectRef object)
{
    g_free(JSObjectGetPrivate(object));
    JSObjectSetPrivate(object, NULL);
}

static JSStaticFunction play_graphics_functions[] = {
    { "view", play_graphics_view, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

void
graphics_api_install_play(JSContextRef context, JSObjectRef api, JSObjectRef stage)
{
    JSClassDefinition definition = kJSClassDefinitionEmpty;
    JSClassRef graphics_class;
    JSObjectRef graphics;
    PlayGraphics *state;
    JSStringRef name;
    definition.className = "MarinoPlayGraphics";
    definition.staticFunctions = play_graphics_functions;
    definition.finalize = play_graphics_finalize;
    graphics_class = JSClassCreate(&definition);
    state = g_new0(PlayGraphics, 1);
    state->stage = stage;
    graphics = JSObjectMake(context, graphics_class, state);
    name = JSStringCreateWithUTF8CString("graphics");
    JSObjectSetProperty(context, api, name, graphics, kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(name);
    JSClassRelease(graphics_class);
}

void
graphics_api_install(JSContextRef context, JSObjectRef api)
{
    JSClassDefinition stage_definition = kJSClassDefinitionEmpty;
    JSClassDefinition graphics_definition = kJSClassDefinitionEmpty;
    JSClassRef graphics_class;
    JSObjectRef graphics;
    JSStringRef name;
    stage_definition.className = "GraphicsStage";
    stage_definition.staticFunctions = stage_functions;
    stage_definition.finalize = stage_finalize;
    if (stage_class == NULL) stage_class = JSClassCreate(&stage_definition);
    graphics_definition.className = "MarinoGraphics";
    graphics_definition.staticFunctions = graphics_functions;
    graphics_class = JSClassCreate(&graphics_definition);
    graphics = JSObjectMake(context, graphics_class, NULL);
    name = JSStringCreateWithUTF8CString("graphics");
    JSObjectSetProperty(context, api, name, graphics, kJSPropertyAttributeReadOnly, NULL);
    JSStringRelease(name);
    JSClassRelease(graphics_class);
}
