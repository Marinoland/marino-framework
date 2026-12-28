#include "graphics_api.h"

#include "control_renderer.h"
#include "graphics_view.h"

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
} GraphicsBinding;

static JSClassRef stage_class = NULL;

static char *js_string(JSContextRef context, JSValueRef value);
static void set_exception(JSContextRef context, JSValueRef *exception, const char *message);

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
binding_detach(gpointer data)
{
    GraphicsBinding *binding = data;
    if (binding == NULL) return;
    binding->dead = TRUE;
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
    binding->view = NULL;
    if (view != NULL) {
        graphics_view_set_handlers(view, NULL, NULL, NULL, NULL, NULL);
    }
    release_callback(binding, &binding->frame);
    release_callback(binding, &binding->pointer);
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
    error = graphics_view_sprite(binding->view, &desc);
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
    error = graphics_view_mesh(binding->view, &desc);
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
    gboolean circle = FALSE;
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
    error = graphics_view_set(binding->view, id, &desc);
    throw_status(context, exception, error, id);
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

static JSValueRef
stage_get(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
          size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    GraphicsBinding *binding;
    char *id;
    GraphicsNodeInfo info;
    const char *error;
    JSObjectRef object;
    char color[16];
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
    memset(&info, 0, sizeof info);
    error = graphics_view_describe(binding->view, id, &info);
    if (error != NULL) {
        throw_status(context, exception, error, id);
        g_free(info.image);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    object = JSObjectMake(context, NULL, NULL);
    kind = JSStringCreateWithUTF8CString(info.mesh ? "mesh" : "sprite");
    set_prop(context, object, "kind", JSValueMakeString(context, kind));
    JSStringRelease(kind);
    set_prop(context, object, "x", JSValueMakeNumber(context, info.x));
    set_prop(context, object, "y", JSValueMakeNumber(context, info.y));
    set_prop(context, object, "z", JSValueMakeNumber(context, info.z));
    set_prop(context, object, "width", JSValueMakeNumber(context, info.width));
    set_prop(context, object, "height", JSValueMakeNumber(context, info.height));
    format_color(info.color, color, sizeof color);
    kind = JSStringCreateWithUTF8CString(color);
    set_prop(context, object, "color", JSValueMakeString(context, kind));
    JSStringRelease(kind);
    if (info.mesh) {
        kind = JSStringCreateWithUTF8CString("box");
        set_prop(context, object, "shape", JSValueMakeString(context, kind));
        JSStringRelease(kind);
        set_prop(context, object, "depth", JSValueMakeNumber(context, info.depth));
        set_prop(context, object, "rotationX", JSValueMakeNumber(context, info.rotation_x));
        set_prop(context, object, "rotationY", JSValueMakeNumber(context, info.rotation_y));
        set_prop(context, object, "rotationZ", JSValueMakeNumber(context, info.rotation_z));
    } else {
        set_prop(context, object, "rotation", JSValueMakeNumber(context, info.rotation));
        set_prop(context, object, "anchorX", JSValueMakeNumber(context, info.anchor_x));
        set_prop(context, object, "anchorY", JSValueMakeNumber(context, info.anchor_y));
        set_prop(context, object, "circle", JSValueMakeBoolean(context, info.circle));
        image = JSStringCreateWithUTF8CString(info.image != NULL ? info.image : "");
        set_prop(context, object, "image", JSValueMakeString(context, image));
        JSStringRelease(image);
    }
    g_free(info.image);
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
    error = graphics_view_remove(binding->view, id);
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
    char *message;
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
    index = (int) index_number;
    if (index != 0) {
        message = g_strdup_printf("Component index %d is out of range.", index);
        set_exception(context, exception, message);
        g_free(message);
        g_free(id);
        return JSValueMakeUndefined(context);
    }
    error = graphics_view_set_enabled(binding->view, id, JSValueToBoolean(context, arguments[2]));
    throw_status(context, exception, error, id);
    g_free(id);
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

static JSStaticFunction stage_functions[] = {
    { "sprite", stage_sprite, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "mesh", stage_mesh, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "camera", stage_camera, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "set", stage_set, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "addComponent", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "removeComponent", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "components", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "field", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setField", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "find", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "findTag", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "findLayer", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "broadcast", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "after", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "every", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "cancel", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "load", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "loadAdditive", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "unload", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setParameter", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setTrigger", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "animator", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "audio", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "mix", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "raycast2d", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "overlap2d", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "move2d", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "safeArea", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "tile", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "setTile", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "emit", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "timeline", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "path", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "navPath", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "navBlock", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "navClear", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "capture", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "apply", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "stats", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "pool", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "acquire", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "release", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "move3d", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "raycast3d", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "replicate", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "remote", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "interest", stage_reject_component_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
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
    if (!graphics_view_scene_loaded(view)) {
        char *scene_error = graphics_view_apply_scene(view);
        if (scene_error != NULL) {
            set_exception(context, exception, scene_error);
            g_free(scene_error);
            g_free(id);
            return JSValueMakeUndefined(context);
        }
    }
    existing = graphics_view_handler_data(view);
    if (existing != NULL && !existing->dead && existing->stage != NULL) {
        g_free(id);
        return existing->stage;
    }
    binding = g_new0(GraphicsBinding, 1);
    binding->context = context;
    binding->view = view;
    binding->id = id;
    stage = JSObjectMake(context, stage_class, binding);
    binding->stage = stage;
    graphics_view_set_handlers(view, on_frame, on_pointer, on_report, binding, binding_detach);
    return stage;
}

static JSStaticFunction graphics_functions[] = {
    { "view", graphics_view_call, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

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
