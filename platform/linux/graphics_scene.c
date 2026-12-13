#include "graphics_view.h"
#include "embedded_resources.h"

#include <json-glib/json-glib.h>
#include <math.h>
#include <stdarg.h>
#include <string.h>

/* A .scene file places .component files. Component paths are relative to the
 * scene file. Instance fields replace the same fields from the component.
 * Motion stays in the script. */

static char *scene_printf(const char *format, ...) G_GNUC_PRINTF(1, 2);

static char *
scene_printf(const char *format, ...)
{
    va_list args;
    char *text;
    va_start(args, format);
    text = g_strdup_vprintf(format, args);
    va_end(args);
    return text;
}

static int
hex_byte(const char *text)
{
    int value = 0;
    int index;
    for (index = 0; index < 2; index++) {
        char character = text[index];
        int digit;
        if (character >= '0' && character <= '9') digit = character - '0';
        else if (character >= 'a' && character <= 'f') digit = character - 'a' + 10;
        else if (character >= 'A' && character <= 'F') digit = character - 'A' + 10;
        else return -1;
        value = (value * 16) + digit;
    }
    return value;
}

static char *
parse_color(const char *text, float color[4])
{
    size_t length;
    int red;
    int green;
    int blue;
    int alpha = 255;
    if (text == NULL) return g_strdup("color must be #RRGGBB or #RRGGBBAA.");
    length = strlen(text);
    if (text[0] != '#' || (length != 7 && length != 9)) {
        return g_strdup("color must be #RRGGBB or #RRGGBBAA.");
    }
    red = hex_byte(text + 1);
    green = hex_byte(text + 3);
    blue = hex_byte(text + 5);
    if (length == 9) alpha = hex_byte(text + 7);
    if (red < 0 || green < 0 || blue < 0 || alpha < 0) {
        return g_strdup("color must be #RRGGBB or #RRGGBBAA.");
    }
    color[0] = red / 255.0f;
    color[1] = green / 255.0f;
    color[2] = blue / 255.0f;
    color[3] = alpha / 255.0f;
    return NULL;
}

typedef enum {
    VALUE_ABSENT,
    VALUE_OK,
    VALUE_BAD
} ValueStatus;

static ValueStatus
read_number(JsonObject *object, const char *name, double *slot, char **error)
{
    JsonNode *node;
    GType type;
    double value;
    if (!json_object_has_member(object, name)) return VALUE_ABSENT;
    node = json_object_get_member(object, name);
    if (!JSON_NODE_HOLDS_VALUE(node)) {
        *error = scene_printf("%s must be a finite number.", name);
        return VALUE_BAD;
    }
    type = json_node_get_value_type(node);
    if (type == G_TYPE_INT64) value = (double) json_node_get_int(node);
    else if (type == G_TYPE_DOUBLE) value = json_node_get_double(node);
    else {
        *error = scene_printf("%s must be a finite number.", name);
        return VALUE_BAD;
    }
    if (!isfinite(value)) {
        *error = scene_printf("%s must be a finite number.", name);
        return VALUE_BAD;
    }
    *slot = value;
    return VALUE_OK;
}

static char *
apply_number(JsonObject *object, const char *name, unsigned bit,
              double *slot, unsigned *fields)
{
    char *error = NULL;
    ValueStatus status = read_number(object, name, slot, &error);
    if (status == VALUE_BAD) return error;
    if (status == VALUE_OK) *fields |= bit;
    return NULL;
}

static char *
apply_pose(JsonObject *object, GraphicsDesc *desc, gboolean mesh)
{
    char *error;
    error = apply_number(object, "x", GRAPHICS_X, &desc->x, &desc->fields);
    if (error == NULL) error = apply_number(object, "y", GRAPHICS_Y, &desc->y, &desc->fields);
    if (error == NULL && mesh) {
        error = apply_number(object, "z", GRAPHICS_Z, &desc->z, &desc->fields);
    }
    if (error == NULL) error = apply_number(object, "width", GRAPHICS_WIDTH, &desc->width, &desc->fields);
    if (error == NULL) error = apply_number(object, "height", GRAPHICS_HEIGHT, &desc->height, &desc->fields);
    if (error == NULL && mesh) {
        error = apply_number(object, "depth", GRAPHICS_DEPTH, &desc->depth, &desc->fields);
    }
    if (error == NULL && !mesh) {
        error = apply_number(object, "rotation", GRAPHICS_ROTATION, &desc->rotation, &desc->fields);
        if (error == NULL) {
            error = apply_number(object, "anchorX", GRAPHICS_ANCHOR_X, &desc->anchor_x, &desc->fields);
        }
        if (error == NULL) {
            error = apply_number(object, "anchorY", GRAPHICS_ANCHOR_Y, &desc->anchor_y, &desc->fields);
        }
    }
    if (error == NULL && mesh) {
        error = apply_number(object, "rotationX", GRAPHICS_ROTATION_X, &desc->rotation_x, &desc->fields);
        if (error == NULL) {
            error = apply_number(object, "rotationY", GRAPHICS_ROTATION_Y, &desc->rotation_y, &desc->fields);
        }
        if (error == NULL) {
            error = apply_number(object, "rotationZ", GRAPHICS_ROTATION_Z, &desc->rotation_z, &desc->fields);
        }
    }
    return error;
}

static char *
apply_look(JsonObject *object, GraphicsDesc *desc, gboolean from_instance)
{
    JsonNode *node;
    char *owned = NULL;
    const char *text;
    if (json_object_has_member(object, "color")) {
        node = json_object_get_member(object, "color");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
            return g_strdup("color must be #RRGGBB or #RRGGBBAA.");
        }
        text = json_node_get_string(node);
        owned = parse_color(text, desc->color);
        if (owned != NULL) return owned;
        desc->fields |= GRAPHICS_COLOR;
    }
    if (!from_instance && json_object_has_member(object, "shape")) {
        node = json_object_get_member(object, "shape");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
            return g_strdup("shape must be \"box\".");
        }
        text = json_node_get_string(node);
        if (text == NULL || !g_str_equal(text, "box")) return g_strdup("shape must be \"box\".");
        desc->shape = "box";
    }
    if (json_object_has_member(object, "circle")) {
        node = json_object_get_member(object, "circle");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_BOOLEAN) {
            return g_strdup("circle must be a boolean.");
        }
        desc->circle = json_node_get_boolean(node);
        desc->fields |= GRAPHICS_CIRCLE;
    }
    if (json_object_has_member(object, "image")) {
        node = json_object_get_member(object, "image");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
            return g_strdup("image must be a string.");
        }
        text = json_node_get_string(node);
        g_free((char *) desc->image);
        desc->image = g_strdup(text != NULL ? text : "");
        desc->fields |= GRAPHICS_IMAGE;
    }
    return NULL;
}

static char *
read_json_object(const char *path, const char *label, JsonParser **parser_out, JsonObject **object_out)
{
    GError *gerror = NULL;
    gsize length = 0;
    char *text;
    JsonParser *parser;
    JsonNode *root;
    text = marino_resource_read(path, &length, &gerror);
    if (text == NULL) {
        char *message = g_strdup(gerror != NULL ? gerror->message : "Embedded resource was not found.");
        g_clear_error(&gerror);
        return message;
    }
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, text, (gssize) length, &gerror)) {
        char *message = scene_printf("%s file '%s' is not valid JSON.", label, path);
        g_free(text);
        g_clear_error(&gerror);
        g_object_unref(parser);
        return message;
    }
    g_free(text);
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return scene_printf("%s file '%s' must be an object.", label, path);
    }
    *parser_out = parser;
    *object_out = json_node_get_object(root);
    return NULL;
}

static char *
member_string(JsonObject *object, const char *name, const char **value)
{
    JsonNode *node;
    if (!json_object_has_member(object, name)) return scene_printf("Missing %s.", name);
    node = json_object_get_member(object, name);
    if (!JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_STRING ||
        json_node_get_string(node) == NULL ||
        json_node_get_string(node)[0] == '\0') {
        return scene_printf("%s must be a non-empty string.", name);
    }
    *value = json_node_get_string(node);
    return NULL;
}

static void
rollback(GraphicsView *view, GPtrArray *created)
{
    guint index;
    for (index = created->len; index > 0; index--) {
        graphics_view_remove(view, g_ptr_array_index(created, index - 1));
    }
}

static char *
place_object(GraphicsView *view, const char *scene_path, JsonObject *instance, GHashTable *ids)
{
    const char *id = NULL;
    const char *component = NULL;
    char *error;
    char *component_path = NULL;
    JsonParser *parser = NULL;
    JsonObject *source = NULL;
    JsonNode *kind_node;
    const char *kind;
    gboolean mesh;
    GraphicsDesc desc;
    const char *status;
    error = member_string(instance, "id", &id);
    if (error != NULL) {
        g_free(error);
        return g_strdup("A scene object requires a non-empty id.");
    }
    if (g_hash_table_contains(ids, id)) {
        return scene_printf("A graphics object with id '%s' already exists.", id);
    }
    error = member_string(instance, "component", &component);
    if (error != NULL) {
        g_free(error);
        return scene_printf("Scene object '%s' requires a component.", id);
    }
    {
        GError *gerror = NULL;
        component_path = marino_resource_resolve(scene_path, component, &gerror);
        if (component_path == NULL) {
            error = g_strdup(gerror != NULL && gerror->message != NULL
                ? gerror->message : "The component path must stay inside the project.");
            g_clear_error(&gerror);
            return error;
        }
    }
    error = read_json_object(component_path, "Component", &parser, &source);
    if (error != NULL) {
        g_free(component_path);
        return error;
    }
    if (!json_object_has_member(source, "kind")) {
        error = scene_printf("Component '%s' kind must be \"sprite\" or \"mesh\".", component_path);
        g_object_unref(parser);
        g_free(component_path);
        return error;
    }
    kind_node = json_object_get_member(source, "kind");
    kind = JSON_NODE_HOLDS_VALUE(kind_node) && json_node_get_value_type(kind_node) == G_TYPE_STRING
        ? json_node_get_string(kind_node) : NULL;
    if (kind == NULL || (!g_str_equal(kind, "sprite") && !g_str_equal(kind, "mesh"))) {
        error = scene_printf("Component '%s' kind must be \"sprite\" or \"mesh\".", component_path);
        g_object_unref(parser);
        g_free(component_path);
        return error;
    }
    mesh = g_str_equal(kind, "mesh");
    memset(&desc, 0, sizeof desc);
    desc.color[0] = desc.color[1] = desc.color[2] = desc.color[3] = 1.0f;
    desc.shape = "box";
    if (mesh) {
        desc.width = 1;
        desc.height = 1;
        desc.depth = 1;
    } else {
        desc.width = 32;
        desc.height = 32;
        desc.anchor_x = 0.5;
        desc.anchor_y = 0.5;
    }
    desc.id = id;
    error = apply_pose(source, &desc, mesh);
    if (error == NULL) error = apply_look(source, &desc, FALSE);
    if (error == NULL) error = apply_pose(instance, &desc, mesh);
    if (error == NULL) error = apply_look(instance, &desc, TRUE);
    if (error != NULL) {
        g_free((char *) desc.image);
        g_object_unref(parser);
        g_free(component_path);
        return error;
    }
    status = mesh ? graphics_view_mesh(view, &desc) : graphics_view_sprite(view, &desc);
    if (status != NULL) error = g_strdup(status);
    g_free((char *) desc.image);
    g_object_unref(parser);
    g_free(component_path);
    if (error == NULL) g_hash_table_add(ids, g_strdup(id));
    return error;
}

static char *
apply_camera(GraphicsView *view, JsonObject *camera)
{
    GraphicsDesc desc;
    char *error = NULL;
    const char *status;
    memset(&desc, 0, sizeof desc);
    error = apply_number(camera, "x", GRAPHICS_X, &desc.x, &desc.fields);
    if (error == NULL) error = apply_number(camera, "y", GRAPHICS_Y, &desc.y, &desc.fields);
    if (error == NULL) error = apply_number(camera, "z", GRAPHICS_Z, &desc.z, &desc.fields);
    if (error == NULL) {
        error = apply_number(camera, "targetX", GRAPHICS_ROTATION_X, &desc.rotation_x, &desc.fields);
    }
    if (error == NULL) {
        error = apply_number(camera, "targetY", GRAPHICS_ROTATION_Y, &desc.rotation_y, &desc.fields);
    }
    if (error == NULL) {
        error = apply_number(camera, "targetZ", GRAPHICS_ROTATION_Z, &desc.rotation_z, &desc.fields);
    }
    if (error == NULL) error = apply_number(camera, "fov", GRAPHICS_ROTATION, &desc.rotation, &desc.fields);
    if (error != NULL) return error;
    if (desc.fields == 0) return NULL;
    status = graphics_view_camera(view, &desc);
    return status == NULL ? NULL : g_strdup(status);
}

char *
graphics_view_apply_scene(GraphicsView *view)
{
    const char *scene_path;
    JsonParser *parser = NULL;
    JsonObject *root = NULL;
    JsonNode *objects_node;
    JsonArray *objects;
    GHashTable *ids;
    GPtrArray *created;
    char *error = NULL;
    guint index;
    if (view == NULL) return g_strdup("Graphics is unavailable.");
    scene_path = graphics_view_scene_path(view);
    if (scene_path == NULL || scene_path[0] == '\0') {
        graphics_view_set_scene_loaded(view, TRUE);
        return NULL;
    }
    error = read_json_object(scene_path, "Scene", &parser, &root);
    if (error != NULL) return error;
    ids = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    created = g_ptr_array_new();
    if (json_object_has_member(root, "objects")) {
        objects_node = json_object_get_member(root, "objects");
        if (!JSON_NODE_HOLDS_ARRAY(objects_node)) {
            error = g_strdup("Scene objects must be an array.");
        } else {
            objects = json_node_get_array(objects_node);
            for (index = 0; error == NULL && index < json_array_get_length(objects); index++) {
                JsonNode *element = json_array_get_element(objects, index);
                if (!JSON_NODE_HOLDS_OBJECT(element)) {
                    error = g_strdup("A scene object must be an object.");
                } else {
                    error = place_object(view, scene_path, json_node_get_object(element), ids);
                    if (error == NULL) {
                        const char *id = NULL;
                        member_string(json_node_get_object(element), "id", &id);
                        if (id != NULL) g_ptr_array_add(created, (gpointer) id);
                    }
                }
            }
        }
    }
    if (error == NULL && json_object_has_member(root, "camera")) {
        JsonNode *camera = json_object_get_member(root, "camera");
        if (!JSON_NODE_HOLDS_OBJECT(camera)) error = g_strdup("Scene camera must be an object.");
        else error = apply_camera(view, json_node_get_object(camera));
    }
    if (error != NULL) rollback(view, created);
    else graphics_view_set_scene_loaded(view, TRUE);
    g_ptr_array_free(created, TRUE);
    g_hash_table_destroy(ids);
    g_object_unref(parser);
    return error;
}
