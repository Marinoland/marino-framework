#include "graphics_view.h"
#include "graphics_world.h"
#include "embedded_resources.h"

#include <json-glib/json-glib.h>
#include <math.h>
#include <stdarg.h>
#include <string.h>

/* A .scene file places component files or inline parts. Paths are relative
 * to the file that names them. Instance fields replace the component. */

static char *scene_printf(const char *format, ...) G_GNUC_PRINTF(1, 2);

static char *scene_printf(const char *format, ...)
{
    va_list args;
    char *text;
    va_start(args, format);
    text = g_strdup_vprintf(format, args);
    va_end(args);
    return text;
}

static gboolean text_blank(const char *text)
{
    const char *cursor = text;
    if (text == NULL || text[0] == '\0') return TRUE;
    while (*cursor != '\0') {
        gunichar character = g_utf8_get_char_validated(cursor, -1);
        if (character == (gunichar) -1 || character == (gunichar) -2) return FALSE;
        if (!g_unichar_isspace(character)) return FALSE;
        cursor = g_utf8_next_char(cursor);
    }
    return TRUE;
}

typedef struct {
    unsigned mask;
    GraphicsPose pose;
} PosePatch;

static char *read_number(JsonObject *object, const char *name, double *slot, gboolean *present)
{
    JsonNode *node;
    GType type;
    double value;
    *present = FALSE;
    if (!json_object_has_member(object, name)) return NULL;
    node = json_object_get_member(object, name);
    if (!JSON_NODE_HOLDS_VALUE(node)) return scene_printf("%s must be a finite number.", name);
    type = json_node_get_value_type(node);
    if (type == G_TYPE_INT64) value = (double) json_node_get_int(node);
    else if (type == G_TYPE_DOUBLE) value = json_node_get_double(node);
    else return scene_printf("%s must be a finite number.", name);
    if (!isfinite(value)) return scene_printf("%s must be a finite number.", name);
    *slot = value;
    *present = TRUE;
    return NULL;
}

static char *read_positive(JsonObject *object, const char *name, double *slot, gboolean *present)
{
    char *error = read_number(object, name, slot, present);
    if (error != NULL || !*present) return error;
    if (!(*slot > 0.0)) {
        if (g_str_equal(name, "width")) return g_strdup("width must be greater than 0.");
        if (g_str_equal(name, "height")) return g_strdup("height must be greater than 0.");
        if (g_str_equal(name, "depth")) return g_strdup("depth must be greater than 0.");
        if (g_str_equal(name, "scaleX")) return g_strdup("scaleX must be greater than 0.");
        if (g_str_equal(name, "scaleY")) return g_strdup("scaleY must be greater than 0.");
        if (g_str_equal(name, "scaleZ")) return g_strdup("scaleZ must be greater than 0.");
        return scene_printf("%s must be greater than 0.", name);
    }
    return NULL;
}

static void pose_apply(GraphicsPose *pose, const PosePatch *patch)
{
    if (patch->mask & GRAPHICS_POSE_X) pose->x = patch->pose.x;
    if (patch->mask & GRAPHICS_POSE_Y) pose->y = patch->pose.y;
    if (patch->mask & GRAPHICS_POSE_Z) pose->z = patch->pose.z;
    if (patch->mask & GRAPHICS_POSE_ROTATION) pose->rotation = patch->pose.rotation;
    if (patch->mask & GRAPHICS_POSE_ROTATION_X) pose->rotation_x = patch->pose.rotation_x;
    if (patch->mask & GRAPHICS_POSE_ROTATION_Y) pose->rotation_y = patch->pose.rotation_y;
    if (patch->mask & GRAPHICS_POSE_ROTATION_Z) pose->rotation_z = patch->pose.rotation_z;
    if (patch->mask & GRAPHICS_POSE_SCALE_X) pose->scale_x = patch->pose.scale_x;
    if (patch->mask & GRAPHICS_POSE_SCALE_Y) pose->scale_y = patch->pose.scale_y;
    if (patch->mask & GRAPHICS_POSE_SCALE_Z) pose->scale_z = patch->pose.scale_z;
}

static char *read_pose(JsonObject *object, PosePatch *patch)
{
    static const struct {
        const char *name;
        unsigned bit;
        gboolean scale;
    } fields[] = {
        { "x", GRAPHICS_POSE_X, FALSE },
        { "y", GRAPHICS_POSE_Y, FALSE },
        { "z", GRAPHICS_POSE_Z, FALSE },
        { "rotation", GRAPHICS_POSE_ROTATION, FALSE },
        { "rotationX", GRAPHICS_POSE_ROTATION_X, FALSE },
        { "rotationY", GRAPHICS_POSE_ROTATION_Y, FALSE },
        { "rotationZ", GRAPHICS_POSE_ROTATION_Z, FALSE },
        { "scaleX", GRAPHICS_POSE_SCALE_X, TRUE },
        { "scaleY", GRAPHICS_POSE_SCALE_Y, TRUE },
        { "scaleZ", GRAPHICS_POSE_SCALE_Z, TRUE }
    };
    guint index;
    memset(patch, 0, sizeof *patch);
    for (index = 0; index < G_N_ELEMENTS(fields); index++) {
        gboolean present = FALSE;
        double value = 0.0;
        char *error = fields[index].scale
            ? read_positive(object, fields[index].name, &value, &present)
            : read_number(object, fields[index].name, &value, &present);
        if (error != NULL) return error;
        if (!present) continue;
        patch->mask |= fields[index].bit;
        if (fields[index].bit == GRAPHICS_POSE_X) patch->pose.x = value;
        else if (fields[index].bit == GRAPHICS_POSE_Y) patch->pose.y = value;
        else if (fields[index].bit == GRAPHICS_POSE_Z) patch->pose.z = value;
        else if (fields[index].bit == GRAPHICS_POSE_ROTATION) patch->pose.rotation = value;
        else if (fields[index].bit == GRAPHICS_POSE_ROTATION_X) patch->pose.rotation_x = value;
        else if (fields[index].bit == GRAPHICS_POSE_ROTATION_Y) patch->pose.rotation_y = value;
        else if (fields[index].bit == GRAPHICS_POSE_ROTATION_Z) patch->pose.rotation_z = value;
        else if (fields[index].bit == GRAPHICS_POSE_SCALE_X) patch->pose.scale_x = value;
        else if (fields[index].bit == GRAPHICS_POSE_SCALE_Y) patch->pose.scale_y = value;
        else patch->pose.scale_z = value;
    }
    return NULL;
}

static char *reject_unknown(JsonObject *object, const char **allowed, int count, const char *type)
{
    GList *members = json_object_get_members(object);
    GList *item;
    for (item = members; item != NULL; item = item->next) {
        const char *key = item->data;
        int index;
        gboolean known = FALSE;
        if (g_str_equal(key, "type")) continue;
        for (index = 0; index < count; index++) {
            if (g_str_equal(key, allowed[index])) {
                known = TRUE;
                break;
            }
        }
        if (!known) {
            char *error = scene_printf("%s does not support '%s'.", type, key);
            g_list_free(members);
            return error;
        }
    }
    g_list_free(members);
    return NULL;
}

static char *read_json_object(const char *path, const char *label, JsonParser **parser_out,
                              JsonObject **object_out)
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

static const char *sprite_names[] = {
    "width", "height", "anchorX", "anchorY", "circle", "color", "image"
};
static const char *mesh_names[] = { "shape", "width", "height", "depth", "color" };
static const char *camera_names[] = { "targetX", "targetY", "targetZ", "fov" };
static const char *script_names[] = { "awake", "start", "update", "lateUpdate", "onDestroy" };

static char *fill_visual_numbers(JsonObject *object, GraphicsPart *part, gboolean mesh)
{
    gboolean present = FALSE;
    double value = 0.0;
    char *error;
    error = read_positive(object, "width", &value, &present);
    if (error == NULL && present) part->width = value;
    if (error == NULL) error = read_positive(object, "height", &value, &present);
    if (error == NULL && present) part->height = value;
    if (error == NULL && mesh) {
        error = read_positive(object, "depth", &value, &present);
        if (error == NULL && present) part->depth = value;
    }
    if (error == NULL && !mesh) {
        error = read_number(object, "anchorX", &value, &present);
        if (error == NULL && present) part->anchor_x = value;
        if (error == NULL) error = read_number(object, "anchorY", &value, &present);
        if (error == NULL && present) part->anchor_y = value;
    }
    return error;
}

static char *fill_visual_text(JsonObject *object, GraphicsPart *part, gboolean mesh)
{
    JsonNode *node;
    if (json_object_has_member(object, "color")) {
        const char *error = NULL;
        char *color;
        node = json_object_get_member(object, "color");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
            return g_strdup("color must be #RRGGBB or #RRGGBBAA.");
        }
        color = graphics_color_normalize(json_node_get_string(node), &error);
        if (color == NULL) return g_strdup(error);
        g_free(part->color);
        part->color = color;
    }
    if (!mesh && json_object_has_member(object, "image")) {
        node = json_object_get_member(object, "image");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
            return g_strdup("image must be a string.");
        }
        g_free(part->image);
        part->image = g_strdup(json_node_get_string(node) != NULL ? json_node_get_string(node) : "");
    }
    if (mesh && json_object_has_member(object, "shape")) {
        const char *shape;
        node = json_object_get_member(object, "shape");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
            return g_strdup("shape must be a string.");
        }
        shape = json_node_get_string(node);
        if (shape == NULL || !g_str_equal(shape, "box")) return g_strdup("shape must be \"box\".");
        g_free(part->shape);
        part->shape = g_strdup(shape);
    }
    if (!mesh && json_object_has_member(object, "circle")) {
        node = json_object_get_member(object, "circle");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_BOOLEAN) {
            return g_strdup("circle must be a boolean.");
        }
        part->circle = json_node_get_boolean(node);
    }
    return NULL;
}

static char *normalize_sprite(JsonObject *object, gboolean reject, GraphicsPart **out)
{
    char *error = NULL;
    GraphicsPart *part = graphics_part_new(GRAPHICS_PART_SPRITE);
    if (reject) error = reject_unknown(object, sprite_names, G_N_ELEMENTS(sprite_names), "sprite");
    if (error == NULL) error = fill_visual_numbers(object, part, FALSE);
    if (error == NULL) error = fill_visual_text(object, part, FALSE);
    if (error != NULL) {
        graphics_part_free(part);
        return error;
    }
    *out = part;
    return NULL;
}

static char *normalize_mesh(JsonObject *object, gboolean reject, GraphicsPart **out)
{
    char *error = NULL;
    GraphicsPart *part = graphics_part_new(GRAPHICS_PART_MESH);
    if (reject) error = reject_unknown(object, mesh_names, G_N_ELEMENTS(mesh_names), "mesh");
    if (error == NULL) error = fill_visual_numbers(object, part, TRUE);
    if (error == NULL) error = fill_visual_text(object, part, TRUE);
    if (error != NULL) {
        graphics_part_free(part);
        return error;
    }
    *out = part;
    return NULL;
}

static char *normalize_camera(JsonObject *object, GraphicsPart **out)
{
    GraphicsPart *part;
    char *error;
    gboolean present = FALSE;
    double value = 0.0;
    error = reject_unknown(object, camera_names, G_N_ELEMENTS(camera_names), "camera");
    if (error != NULL) return error;
    part = graphics_part_new(GRAPHICS_PART_CAMERA);
    error = read_number(object, "targetX", &value, &present);
    if (error == NULL && present) part->target_x = value;
    if (error == NULL) error = read_number(object, "targetY", &value, &present);
    if (error == NULL && present) part->target_y = value;
    if (error == NULL) error = read_number(object, "targetZ", &value, &present);
    if (error == NULL && present) part->target_z = value;
    if (error == NULL) error = read_number(object, "fov", &value, &present);
    if (error == NULL && present) part->fov = value;
    if (error == NULL && !(part->fov > 0.0 && part->fov < 180.0)) {
        error = g_strdup("fov must be between 0 and 180 degrees.");
    }
    if (error != NULL) {
        graphics_part_free(part);
        return error;
    }
    *out = part;
    return NULL;
}

static char *script_hook(JsonObject *object, const char *name, char **source, gboolean *found)
{
    JsonNode *node;
    JsonObject *action;
    JsonNode *function_node;
    const char *function;
    *source = NULL;
    if (!json_object_has_member(object, name)) return NULL;
    node = json_object_get_member(object, name);
    if (!JSON_NODE_HOLDS_OBJECT(node)) {
        return scene_printf("script %s must specify a function.", name);
    }
    action = json_node_get_object(node);
    if (!json_object_has_member(action, "function")) {
        return scene_printf("script %s.function must be a non-empty string.", name);
    }
    function_node = json_object_get_member(action, "function");
    if (!JSON_NODE_HOLDS_VALUE(function_node) ||
        json_node_get_value_type(function_node) != G_TYPE_STRING) {
        return scene_printf("script %s.function must be a non-empty string.", name);
    }
    function = json_node_get_string(function_node);
    if (text_blank(function)) {
        return scene_printf("script %s.function must be a non-empty string.", name);
    }
    *source = g_strdup(function);
    *found = TRUE;
    return NULL;
}

static char *normalize_script(JsonObject *object, GraphicsPart **out)
{
    GraphicsPart *part;
    char *error;
    gboolean found = FALSE;
    error = reject_unknown(object, script_names, G_N_ELEMENTS(script_names), "script");
    if (error != NULL) return error;
    part = graphics_part_new(GRAPHICS_PART_SCRIPT);
    error = script_hook(object, "awake", &part->awake, &found);
    if (error == NULL) error = script_hook(object, "start", &part->start, &found);
    if (error == NULL) error = script_hook(object, "update", &part->update, &found);
    if (error == NULL) error = script_hook(object, "lateUpdate", &part->late_update, &found);
    if (error == NULL) error = script_hook(object, "onDestroy", &part->on_destroy, &found);
    if (error == NULL && !found) error = g_strdup("script requires a lifecycle function.");
    if (error != NULL) {
        graphics_part_free(part);
        return error;
    }
    *out = part;
    return NULL;
}

static char *normalize_component(JsonNode *node, GraphicsPart **out)
{
    JsonObject *object;
    JsonNode *type_node;
    const char *type;
    *out = NULL;
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("A component must be an object.");
    object = json_node_get_object(node);
    if (!json_object_has_member(object, "type")) {
        return g_strdup("component.type must be a non-empty string.");
    }
    type_node = json_object_get_member(object, "type");
    if (!JSON_NODE_HOLDS_VALUE(type_node) || json_node_get_value_type(type_node) != G_TYPE_STRING) {
        return g_strdup("component.type must be a non-empty string.");
    }
    type = json_node_get_string(type_node);
    if (text_blank(type)) return g_strdup("component.type must be a non-empty string.");
    if (g_str_equal(type, "sprite")) return normalize_sprite(object, TRUE, out);
    if (g_str_equal(type, "mesh")) return normalize_mesh(object, TRUE, out);
    if (g_str_equal(type, "camera")) return normalize_camera(object, out);
    if (g_str_equal(type, "script")) return normalize_script(object, out);
    return scene_printf("Unknown component type '%s'.", type);
}

static char *components_from_array(JsonArray *array, GPtrArray **parts_out)
{
    GPtrArray *parts = g_ptr_array_new_with_free_func(graphics_part_free);
    guint index;
    *parts_out = NULL;
    if (array == NULL) {
        g_ptr_array_free(parts, TRUE);
        return g_strdup("components must be an array.");
    }
    for (index = 0; index < json_array_get_length(array); index++) {
        GraphicsPart *part = NULL;
        char *error = normalize_component(json_array_get_element(array, index), &part);
        if (error != NULL) {
            g_ptr_array_free(parts, TRUE);
            graphics_part_free(part);
            return error;
        }
        g_ptr_array_add(parts, part);
    }
    *parts_out = parts;
    return NULL;
}

static gboolean stack_has(GPtrArray *stack, const char *path)
{
    guint index;
    for (index = 0; index < stack->len; index++) {
        if (g_str_equal(g_ptr_array_index(stack, index), path)) return TRUE;
    }
    return FALSE;
}

static char *member_id(JsonObject *object, gboolean nested, const char **id)
{
    JsonNode *node;
    const char *text;
    *id = NULL;
    if (!json_object_has_member(object, "id")) {
        return g_strdup(nested
            ? "A child object requires a non-empty id."
            : "A scene object requires a non-empty id.");
    }
    node = json_object_get_member(object, "id");
    if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
        return g_strdup(nested
            ? "A child object requires a non-empty id."
            : "A scene object requires a non-empty id.");
    }
    text = json_node_get_string(node);
    if (text == NULL || text[0] == '\0') {
        return g_strdup(nested
            ? "A child object requires a non-empty id."
            : "A scene object requires a non-empty id.");
    }
    *id = text;
    return NULL;
}

static char *read_parent(JsonObject *object, char **parent)
{
    JsonNode *node;
    *parent = g_strdup("");
    if (!json_object_has_member(object, "parent")) return NULL;
    node = json_object_get_member(object, "parent");
    if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
        g_free(*parent);
        *parent = NULL;
        return g_strdup("parent must be a string.");
    }
    g_free(*parent);
    *parent = g_strdup(json_node_get_string(node) != NULL ? json_node_get_string(node) : "");
    return NULL;
}

static char *look_from_object(JsonObject *object, GraphicsChanges *changes)
{
    gboolean present = FALSE;
    double value = 0.0;
    char *error = NULL;
    JsonNode *node;
    memset(changes, 0, sizeof *changes);
    error = read_positive(object, "width", &value, &present);
    if (error == NULL && present) {
        changes->look_mask |= GRAPHICS_LOOK_WIDTH;
        changes->width = value;
    }
    if (error == NULL) error = read_positive(object, "height", &value, &present);
    if (error == NULL && present) {
        changes->look_mask |= GRAPHICS_LOOK_HEIGHT;
        changes->height = value;
    }
    if (error == NULL) error = read_positive(object, "depth", &value, &present);
    if (error == NULL && present) {
        changes->look_mask |= GRAPHICS_LOOK_DEPTH;
        changes->depth = value;
    }
    if (error == NULL) error = read_number(object, "anchorX", &value, &present);
    if (error == NULL && present) {
        changes->look_mask |= GRAPHICS_LOOK_ANCHOR_X;
        changes->anchor_x = value;
    }
    if (error == NULL) error = read_number(object, "anchorY", &value, &present);
    if (error == NULL && present) {
        changes->look_mask |= GRAPHICS_LOOK_ANCHOR_Y;
        changes->anchor_y = value;
    }
    if (error != NULL) return error;
    if (json_object_has_member(object, "color")) {
        const char *color_error = NULL;
        node = json_object_get_member(object, "color");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
            return g_strdup("color must be #RRGGBB or #RRGGBBAA.");
        }
        changes->color = graphics_color_normalize(json_node_get_string(node), &color_error);
        if (changes->color == NULL) return g_strdup(color_error);
        changes->look_mask |= GRAPHICS_LOOK_COLOR;
    }
    if (json_object_has_member(object, "circle")) {
        node = json_object_get_member(object, "circle");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_BOOLEAN) {
            g_free((char *) changes->color);
            return g_strdup("circle must be a boolean.");
        }
        changes->circle = json_node_get_boolean(node);
        changes->look_mask |= GRAPHICS_LOOK_CIRCLE;
    }
    if (json_object_has_member(object, "image")) {
        node = json_object_get_member(object, "image");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
            g_free((char *) changes->color);
            return g_strdup("image must be a string.");
        }
        changes->image = g_strdup(json_node_get_string(node) != NULL ? json_node_get_string(node) : "");
        changes->look_mask |= GRAPHICS_LOOK_IMAGE;
    }
    if (json_object_has_member(object, "shape")) {
        const char *shape;
        node = json_object_get_member(object, "shape");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
            g_free((char *) changes->color);
            g_free((char *) changes->image);
            return g_strdup("shape must be a string.");
        }
        shape = json_node_get_string(node);
        if (shape == NULL || !g_str_equal(shape, "box")) {
            g_free((char *) changes->color);
            g_free((char *) changes->image);
            return g_strdup("shape must be \"box\".");
        }
        changes->shape = g_strdup(shape);
        changes->look_mask |= GRAPHICS_LOOK_SHAPE;
    }
    return NULL;
}

static void clear_look(GraphicsChanges *changes)
{
    g_free((char *) changes->color);
    g_free((char *) changes->image);
    g_free((char *) changes->shape);
    changes->color = NULL;
    changes->image = NULL;
    changes->shape = NULL;
}

static char *child_array(JsonObject *object, JsonArray **children)
{
    JsonNode *node;
    *children = NULL;
    if (!json_object_has_member(object, "children")) return NULL;
    node = json_object_get_member(object, "children");
    if (!JSON_NODE_HOLDS_ARRAY(node)) return g_strdup("children must be an array.");
    *children = json_node_get_array(node);
    return NULL;
}

static char *realize(JsonObject *source, gboolean nested, const char *base_path,
                     GPtrArray *stack, GHashTable *seen, GraphicsWorld *world,
                     GraphicsPlacement **out);

static char *realize_list(JsonArray *children, const char *base_path, GPtrArray *stack,
                          GHashTable *seen, GraphicsWorld *world, GPtrArray *into)
{
    guint index;
    if (children == NULL) return NULL;
    for (index = 0; index < json_array_get_length(children); index++) {
        JsonNode *element = json_array_get_element(children, index);
        GraphicsPlacement *child = NULL;
        char *error;
        if (!JSON_NODE_HOLDS_OBJECT(element)) return g_strdup("A child object must be an object.");
        error = realize(json_node_get_object(element), TRUE, base_path, stack, seen, world, &child);
        if (error != NULL) {
            graphics_placement_free(child);
            return error;
        }
        g_free(child->parent);
        child->parent = g_strdup("");
        g_ptr_array_add(into, child);
    }
    return NULL;
}

static char *kind_parts(JsonObject *document, const char *path, GPtrArray **parts_out)
{
    JsonNode *kind_node;
    const char *kind;
    GraphicsPart *part = NULL;
    char *error;
    gboolean mesh;
    *parts_out = NULL;
    if (!json_object_has_member(document, "kind")) {
        return scene_printf("Component '%s' kind must be \"sprite\" or \"mesh\".", path);
    }
    kind_node = json_object_get_member(document, "kind");
    kind = JSON_NODE_HOLDS_VALUE(kind_node) && json_node_get_value_type(kind_node) == G_TYPE_STRING
        ? json_node_get_string(kind_node) : NULL;
    if (kind == NULL || (!g_str_equal(kind, "sprite") && !g_str_equal(kind, "mesh"))) {
        return scene_printf("Component '%s' kind must be \"sprite\" or \"mesh\".", path);
    }
    mesh = g_str_equal(kind, "mesh");
    error = mesh ? normalize_mesh(document, FALSE, &part) : normalize_sprite(document, FALSE, &part);
    if (error != NULL) return error;
    *parts_out = g_ptr_array_new_with_free_func(graphics_part_free);
    g_ptr_array_add(*parts_out, part);
    return NULL;
}

static char *realize(JsonObject *source, gboolean nested, const char *base_path,
                     GPtrArray *stack, GHashTable *seen, GraphicsWorld *world,
                     GraphicsPlacement **out)
{
    const char *id = NULL;
    char *error;
    gboolean has_path;
    gboolean has_inline;
    JsonArray *inline_items = NULL;
    JsonArray *instance_children = NULL;
    const char *component = NULL;
    char *component_path = NULL;
    JsonParser *parser = NULL;
    JsonObject *document = NULL;
    PosePatch defined_pose;
    PosePatch instance_pose;
    GPtrArray *parts = NULL;
    JsonArray *defined_children = NULL;
    GraphicsChanges look;
    GraphicsPlacement *placement;
    *out = NULL;
    memset(&look, 0, sizeof look);
    memset(&defined_pose, 0, sizeof defined_pose);
    if (source == NULL) {
        return g_strdup(nested ? "A child object must be an object." : "A scene object must be an object.");
    }
    error = member_id(source, nested, &id);
    if (error != NULL) return error;
    if (g_hash_table_contains(seen, id)) {
        return scene_printf("A graphics object with id '%s' already exists.", id);
    }
    g_hash_table_add(seen, g_strdup(id));
    has_path = json_object_has_member(source, "component");
    has_inline = json_object_has_member(source, "components");
    if (has_path && has_inline) {
        return scene_printf("Scene object '%s' cannot set component and components.", id);
    }
    if (!has_path && !has_inline) return scene_printf("Scene object '%s' requires a component.", id);
    if (has_inline) {
        JsonNode *node = json_object_get_member(source, "components");
        if (!JSON_NODE_HOLDS_ARRAY(node)) return g_strdup("components must be an array.");
        inline_items = json_node_get_array(node);
    } else {
        JsonNode *node = json_object_get_member(source, "component");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING ||
            json_node_get_string(node) == NULL || json_node_get_string(node)[0] == '\0') {
            return scene_printf("Scene object '%s' requires a component.", id);
        }
        component = json_node_get_string(node);
    }
    error = read_parent(source, &placement_parent_slot);
    return error;
}
