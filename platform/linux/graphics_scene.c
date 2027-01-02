#include "graphics_scene.h"
#include "graphics_schema.h"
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

static gboolean shape_known(const char *shape)
{
    return shape != NULL && (
        g_str_equal(shape, "box") ||
        g_str_equal(shape, "sphere") ||
        g_str_equal(shape, "plane") ||
        g_str_equal(shape, "quad") ||
        g_str_equal(shape, "capsule") ||
        g_str_equal(shape, "cylinder"));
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

static char *read_integer(JsonObject *object, const char *name, double *slot, gboolean *present)
{
    char *error = read_number(object, name, slot, present);
    if (error != NULL || !*present) return error;
    if (*slot != floor(*slot)) return scene_printf("%s must be an integer.", name);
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

/* Field names match framework/graphics-components.json. */
static const char *sprite_names[] = {
    "width", "height", "anchorX", "anchorY", "circle", "color", "image",
    "frame", "space", "flipX", "flipY", "tile", "slice",
    "sortingLayer", "order", "camera", "lit", "enabled"
};
static const char *mesh_names[] = {
    "shape", "width", "height", "depth", "color", "mesh", "material", "enabled"
};
static const char *camera_names[] = {
    "targetX", "targetY", "targetZ", "fov", "projection", "size",
    "near", "far", "rect", "clear", "mask", "depth", "enabled"
};
static const char *stick_names[] = {
    "action", "radius", "space", "base", "knob", "enabled"
};
static const char *touch_names[] = { "action", "radius", "base", "knob", "enabled" };
static const char *animator_names[] = {
    "clips", "states", "default", "transitions", "parameters", "enabled"
};
static const char *script_names[] = {
    "awake", "start", "update", "fixedUpdate", "lateUpdate", "onEnable", "onDisable",
    "onDestroy", "fields", "order", "enabled"
};

static char *read_enabled_flag(JsonObject *object, gboolean *enabled)
{
    JsonNode *node;
    if (object == NULL || !json_object_has_member(object, "enabled")) return NULL;
    node = json_object_get_member(object, "enabled");
    if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_BOOLEAN) {
        return g_strdup("enabled must be a boolean.");
    }
    *enabled = json_node_get_boolean(node);
    return NULL;
}

static char *read_tag(JsonObject *object, const char **tag, gboolean *present)
{
    JsonNode *node;
    *present = FALSE;
    *tag = "";
    if (object == NULL || !json_object_has_member(object, "tag")) return NULL;
    node = json_object_get_member(object, "tag");
    *present = TRUE;
    if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
        return g_strdup("tag must be a string.");
    }
    *tag = json_node_get_string(node);
    if (*tag == NULL) *tag = "";
    return NULL;
}

static char *read_layer(JsonObject *object, int *layer, gboolean *present)
{
    JsonNode *node;
    *present = FALSE;
    *layer = 0;
    if (object == NULL || !json_object_has_member(object, "layer")) return NULL;
    node = json_object_get_member(object, "layer");
    *present = TRUE;
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) {
        return g_strdup("layer must be an integer from 0 through 31.");
    }
    if (json_node_get_value_type(node) == G_TYPE_INT64) {
        gint64 value = json_node_get_int(node);
        if (value < 0 || value > 31) return g_strdup("layer must be an integer from 0 through 31.");
        *layer = (int) value;
        return NULL;
    }
    if (json_node_get_value_type(node) == G_TYPE_DOUBLE) {
        double value = json_node_get_double(node);
        if (!isfinite(value) || value != floor(value) || value < 0.0 || value > 31.0) {
            return g_strdup("layer must be an integer from 0 through 31.");
        }
        *layer = (int) value;
        return NULL;
    }
    return g_strdup("layer must be an integer from 0 through 31.");
}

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
        if (error == NULL) error = read_integer(object, "sortingLayer", &value, &present);
        if (error == NULL && present) part->sorting_layer = (int) value;
        if (error == NULL) error = read_integer(object, "order", &value, &present);
        if (error == NULL && present) part->order = value;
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
        if (!shape_known(shape)) return g_strdup("shape must be box, sphere, plane, quad, capsule, or cylinder.");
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

static char *read_json_string(JsonObject *object, const char *name, char **slot, gboolean *present)
{
    JsonNode *node;
    const char *text;
    *present = FALSE;
    if (!json_object_has_member(object, name)) return NULL;
    node = json_object_get_member(object, name);
    if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
        return scene_printf("%s must be a string.", name);
    }
    text = json_node_get_string(node);
    g_free(*slot);
    *slot = g_strdup(text != NULL ? text : "");
    *present = TRUE;
    return NULL;
}

static char *read_json_bool(JsonObject *object, const char *name, gboolean *slot, gboolean *present)
{
    JsonNode *node;
    *present = FALSE;
    if (!json_object_has_member(object, name)) return NULL;
    node = json_object_get_member(object, name);
    if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_BOOLEAN) {
        return scene_printf("%s must be a boolean.", name);
    }
    *slot = json_node_get_boolean(node);
    *present = TRUE;
    return NULL;
}

static char *read_enum_string(JsonObject *object, const char *name, const char *first,
                              const char *second, char **slot)
{
    gboolean present = FALSE;
    char *error = read_json_string(object, name, slot, &present);
    if (error != NULL || !present) return error;
    if (!g_str_equal(*slot, first) && !g_str_equal(*slot, second)) {
        return scene_printf("%s must be \"%s\" or \"%s\".", name, first, second);
    }
    return NULL;
}

static char *read_slice(JsonObject *object, GraphicsPart *part)
{
    JsonNode *node;
    JsonObject *slice;
    static const char *names[] = { "left", "right", "top", "bottom" };
    double values[4];
    guint index;
    if (!json_object_has_member(object, "slice")) return NULL;
    node = json_object_get_member(object, "slice");
    if (!JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("slice must be an object.");
    slice = json_node_get_object(node);
    for (index = 0; index < G_N_ELEMENTS(names); index++) {
        JsonNode *member;
        char *label = g_strdup_printf("slice.%s", names[index]);
        char *error = NULL;
        if (!json_object_has_member(slice, names[index])) {
            error = scene_printf("slice needs %s.", names[index]);
            g_free(label);
            return error;
        }
        member = json_object_get_member(slice, names[index]);
        if (member != NULL && JSON_NODE_HOLDS_VALUE(member)) {
            GType type = json_node_get_value_type(member);
            if (type == G_TYPE_INT64) values[index] = (double) json_node_get_int(member);
            else if (type == G_TYPE_DOUBLE) values[index] = json_node_get_double(member);
            else error = scene_printf("%s must be a finite number.", label);
        } else {
            error = scene_printf("%s must be a finite number.", label);
        }
        if (error == NULL && !isfinite(values[index])) {
            error = scene_printf("%s must be a finite number.", label);
        }
        if (error == NULL && values[index] < 0.0) error = scene_printf("%s must be 0 or more.", label);
        g_free(label);
        if (error != NULL) return error;
    }
    part->slice_left = values[0];
    part->slice_right = values[1];
    part->slice_top = values[2];
    part->slice_bottom = values[3];
    part->has_slice = TRUE;
    return NULL;
}

static char *read_color_member(JsonObject *object, const char *name, char **slot)
{
    JsonNode *node;
    const char *error = NULL;
    char *color;
    if (!json_object_has_member(object, name)) return NULL;
    node = json_object_get_member(object, name);
    if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
        return g_strdup("color must be #RRGGBB or #RRGGBBAA.");
    }
    color = graphics_color_normalize(json_node_get_string(node), &error);
    if (color == NULL) return g_strdup(error);
    g_free(*slot);
    *slot = color;
    return NULL;
}

static char *normalize_sprite(JsonObject *object, gboolean reject, GraphicsPart **out)
{
    char *error = NULL;
    GraphicsPart *part = graphics_part_new(GRAPHICS_PART_SPRITE);
    if (reject) error = reject_unknown(object, sprite_names, G_N_ELEMENTS(sprite_names), "sprite");
    if (error == NULL) error = fill_visual_numbers(object, part, FALSE);
    if (error == NULL) error = fill_visual_text(object, part, FALSE);
    if (error == NULL) {
        gboolean present = FALSE;
        error = read_json_string(object, "frame", &part->frame, &present);
    }
    if (error == NULL) error = read_enum_string(object, "space", "screen", "world", &part->space_name);
    if (error == NULL) {
        gboolean present = FALSE;
        error = read_json_bool(object, "flipX", &part->flip_x, &present);
    }
    if (error == NULL) {
        gboolean present = FALSE;
        error = read_json_bool(object, "flipY", &part->flip_y, &present);
    }
    if (error == NULL) {
        gboolean present = FALSE;
        error = read_json_bool(object, "tile", &part->tile, &present);
    }
    if (error == NULL) error = read_slice(object, part);
    if (error == NULL && part->tile && part->has_slice) {
        error = g_strdup("sprite does not support tile and slice together.");
    }
    if (error == NULL) error = read_enabled_flag(object, &part->enabled);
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
    if (error == NULL) error = read_enabled_flag(object, &part->enabled);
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
    if (error == NULL) error = read_positive(object, "size", &value, &present);
    if (error == NULL && present) part->camera_size = value;
    if (error == NULL) {
        char *projection = g_strdup(part->projection == 1 ? "orthographic" : "perspective");
        error = read_enum_string(object, "projection", "perspective", "orthographic", &projection);
        if (error == NULL && projection != NULL) {
            part->projection = g_str_equal(projection, "orthographic") ? 1 : 0;
        }
        g_free(projection);
    }
    if (error == NULL && !(part->fov > 0.0 && part->fov < 180.0)) {
        error = g_strdup("fov must be between 0 and 180 degrees.");
    }
    if (error == NULL) error = read_enabled_flag(object, &part->enabled);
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
    if (JSON_NODE_HOLDS_VALUE(node) && json_node_get_value_type(node) == G_TYPE_STRING) {
        function = json_node_get_string(node);
        if (text_blank(function)) {
            return scene_printf("script %s.function must be a non-empty string.", name);
        }
        *source = g_strdup(function);
        *found = TRUE;
        return NULL;
    }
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

static char *field_message(const char *name)
{
    return g_strdup_printf(
        "script field '%s' must be a number, string, boolean, or an array of those.",
        name != NULL ? name : "");
}

static char *read_field_value(JsonNode *node, const char *name, GraphicsField **out)
{
    GraphicsField *field = g_new0(GraphicsField, 1);
    *out = NULL;
    if (node != NULL && JSON_NODE_HOLDS_VALUE(node)) {
        GType type = json_node_get_value_type(node);
        if (type == G_TYPE_INT64) {
            field->kind = GRAPHICS_FIELD_NUMBER;
            field->number = (double) json_node_get_int(node);
            *out = field;
            return NULL;
        }
        if (type == G_TYPE_DOUBLE) {
            double value = json_node_get_double(node);
            if (!isfinite(value)) {
                graphics_field_free(field);
                return field_message(name);
            }
            field->kind = GRAPHICS_FIELD_NUMBER;
            field->number = value;
            *out = field;
            return NULL;
        }
        if (type == G_TYPE_BOOLEAN) {
            field->kind = GRAPHICS_FIELD_BOOL;
            field->flag = json_node_get_boolean(node);
            *out = field;
            return NULL;
        }
        if (type == G_TYPE_STRING) {
            const char *text = json_node_get_string(node);
            field->kind = GRAPHICS_FIELD_STRING;
            field->text = g_strdup(text != NULL ? text : "");
            *out = field;
            return NULL;
        }
    }
    if (node != NULL && JSON_NODE_HOLDS_ARRAY(node)) {
        JsonArray *array = json_node_get_array(node);
        guint length = json_array_get_length(array);
        guint index;
        field->kind = GRAPHICS_FIELD_LIST;
        field->items = g_ptr_array_new_with_free_func(graphics_field_free);
        for (index = 0; index < length; index++) {
            GraphicsField *item = NULL;
            char *error = read_field_value(json_array_get_element(array, index), name, &item);
            if (error != NULL || item == NULL || item->kind == GRAPHICS_FIELD_LIST) {
                graphics_field_free(item);
                graphics_field_free(field);
                if (error != NULL) return error;
                return field_message(name);
            }
            g_ptr_array_add(field->items, item);
        }
        *out = field;
        return NULL;
    }
    graphics_field_free(field);
    return field_message(name);
}

char *graphics_scene_read_field_value(JsonNode *node, const char *name, GraphicsField **out)
{
    return read_field_value(node, name, out);
}

char *graphics_scene_read_fields(JsonNode *node, GPtrArray **out)
{
    JsonObject *object;
    GList *members;
    GList *link;
    GPtrArray *fields;
    *out = NULL;
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("fields must be an object.");
    object = json_node_get_object(node);
    fields = g_ptr_array_new_with_free_func(graphics_field_free);
    members = json_object_get_members(object);
    for (link = members; link != NULL; link = link->next) {
        const char *key = link->data;
        GraphicsField *value = NULL;
        char *error;
        if (key == NULL || key[0] == '\0') {
            g_list_free(members);
            g_ptr_array_free(fields, TRUE);
            return g_strdup("script field name must be a non-empty string.");
        }
        error = read_field_value(json_object_get_member(object, key), key, &value);
        if (error != NULL || value == NULL) {
            graphics_field_free(value);
            g_list_free(members);
            g_ptr_array_free(fields, TRUE);
            return error != NULL ? error : field_message(key);
        }
        value->name = g_strdup(key);
        g_ptr_array_add(fields, value);
    }
    g_list_free(members);
    *out = fields;
    return NULL;
}

static gboolean script_name_known(const char *key)
{
    int index;
    if (key == NULL) return FALSE;
    for (index = 0; index < (int) G_N_ELEMENTS(script_names); index++) {
        if (g_str_equal(key, script_names[index])) return TRUE;
    }
    return FALSE;
}

static char *normalize_script(JsonObject *object, GraphicsPart **out)
{
    GraphicsPart *part;
    char *error;
    gboolean found = FALSE;
    GList *members;
    GList *link;
    part = graphics_part_new(GRAPHICS_PART_SCRIPT);
    error = script_hook(object, "awake", &part->awake, &found);
    if (error == NULL) error = script_hook(object, "start", &part->start, &found);
    if (error == NULL) error = script_hook(object, "update", &part->update, &found);
    if (error == NULL) error = script_hook(object, "fixedUpdate", &part->fixed_update, &found);
    if (error == NULL) error = script_hook(object, "lateUpdate", &part->late_update, &found);
    if (error == NULL) error = script_hook(object, "onEnable", &part->on_enable, &found);
    if (error == NULL) error = script_hook(object, "onDisable", &part->on_disable, &found);
    if (error == NULL) error = script_hook(object, "onDestroy", &part->on_destroy, &found);
    if (error == NULL) {
        gboolean present = FALSE;
        double value = 0.0;
        error = read_number(object, "order", &value, &present);
        if (error == NULL && present) part->order = value;
    }
    if (error == NULL && json_object_has_member(object, "fields")) {
        error = graphics_scene_read_fields(json_object_get_member(object, "fields"), &part->fields);
    }
    members = error == NULL ? json_object_get_members(object) : NULL;
    for (link = members; error == NULL && link != NULL; link = link->next) {
        const char *key = link->data;
        char *source = NULL;
        GraphicsScriptAction *action;
        if (key == NULL || g_str_equal(key, "type") || script_name_known(key)) continue;
        if (!graphics_custom_event_name(key)) {
            error = scene_printf("script does not support '%s'.", key);
            break;
        }
        error = script_hook(object, key, &source, &found);
        if (error != NULL) {
            g_free(source);
            break;
        }
        action = g_new0(GraphicsScriptAction, 1);
        action->name = g_strdup(key);
        action->source = source;
        if (part->actions == NULL) {
            part->actions = g_ptr_array_new_with_free_func(graphics_script_action_free);
        }
        g_ptr_array_add(part->actions, action);
    }
    g_list_free(members);
    if (error == NULL) error = read_enabled_flag(object, &part->enabled);
    if (error == NULL && !found) error = g_strdup("script requires a lifecycle function.");
    if (error != NULL) {
        graphics_part_free(part);
        return error;
    }
    *out = part;
    return NULL;
}

static gboolean json_finite(JsonNode *node, double *value)
{
    GType type;
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return FALSE;
    type = json_node_get_value_type(node);
    if (type == G_TYPE_INT64) {
        *value = (double) json_node_get_int(node);
        return TRUE;
    }
    if (type == G_TYPE_DOUBLE) {
        *value = json_node_get_double(node);
        return isfinite(*value);
    }
    return FALSE;
}

static char *read_control(JsonObject *object, GraphicsPart *part, gboolean stick)
{
    gboolean present = FALSE;
    double radius = 0.0;
    char *error = read_json_string(object, "action", &part->control_action, &present);
    if (error == NULL) error = read_positive(object, "radius", &radius, &present);
    if (error == NULL && present) part->radius = radius;
    if (error == NULL && stick) error = read_enum_string(object, "space", "screen", "world", &part->space_name);
    if (error == NULL) error = read_color_member(object, "base", &part->base_color);
    if (error == NULL) error = read_color_member(object, "knob", &part->knob_color);
    if (error == NULL) error = read_enabled_flag(object, &part->enabled);
    return error;
}

static char *normalize_stick(JsonObject *object, gboolean touch, GraphicsPart **out)
{
    GraphicsPart *part = graphics_part_new(touch ? GRAPHICS_PART_TOUCH : GRAPHICS_PART_STICK);
    char *error = reject_unknown(object, touch ? touch_names : stick_names,
                                 touch ? (int) G_N_ELEMENTS(touch_names) : (int) G_N_ELEMENTS(stick_names),
                                 touch ? "touchButton" : "stick");
    if (error == NULL) error = read_control(object, part, !touch);
    if (error != NULL) {
        graphics_part_free(part);
        return error;
    }
    *out = part;
    return NULL;
}

static char *read_clip_map(JsonObject *object, GraphicsPart *part)
{
    JsonNode *node;
    JsonObject *clips;
    GList *members;
    GList *link;
    if (!json_object_has_member(object, "clips")) return NULL;
    node = json_object_get_member(object, "clips");
    if (!JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("clips must be an object.");
    clips = json_node_get_object(node);
    members = json_object_get_members(clips);
    for (link = members; link != NULL; link = link->next) {
        JsonNode *value = json_object_get_member(clips, link->data);
        const char *text;
        if (value == NULL || !JSON_NODE_HOLDS_VALUE(value) ||
            json_node_get_value_type(value) != G_TYPE_STRING ||
            (text = json_node_get_string(value)) == NULL || text[0] == '\0') {
            g_list_free(members);
            return g_strdup("a clip path must be a string.");
        }
        g_hash_table_insert(part->anim_clips, g_strdup(link->data), g_strdup(text));
    }
    g_list_free(members);
    return NULL;
}

static char *read_anim_states(JsonObject *object, GraphicsPart *part)
{
    JsonNode *node;
    JsonArray *array;
    guint index;
    if (!json_object_has_member(object, "states")) return NULL;
    node = json_object_get_member(object, "states");
    if (!JSON_NODE_HOLDS_ARRAY(node)) return g_strdup("states must be an array.");
    array = json_node_get_array(node);
    for (index = 0; index < json_array_get_length(array); index++) {
        JsonNode *item = json_array_get_element(array, index);
        JsonObject *state;
        JsonNode *name_node;
        JsonNode *clip_node;
        const char *name;
        const char *clip;
        GraphicsAnimState *stored;
        double speed = 1.0;
        gboolean loop = TRUE;
        if (item == NULL || !JSON_NODE_HOLDS_OBJECT(item)) return g_strdup("a state must be an object.");
        state = json_node_get_object(item);
        name_node = json_object_get_member(state, "name");
        clip_node = json_object_get_member(state, "clip");
        name = name_node != NULL && JSON_NODE_HOLDS_VALUE(name_node) &&
            json_node_get_value_type(name_node) == G_TYPE_STRING ? json_node_get_string(name_node) : NULL;
        clip = clip_node != NULL && JSON_NODE_HOLDS_VALUE(clip_node) &&
            json_node_get_value_type(clip_node) == G_TYPE_STRING ? json_node_get_string(clip_node) : NULL;
        if (name == NULL || name[0] == '\0') return g_strdup("a state needs a name.");
        if (clip == NULL || clip[0] == '\0') return g_strdup("a state needs a clip.");
        if (json_object_has_member(state, "speed")) {
            if (!json_finite(json_object_get_member(state, "speed"), &speed)) {
                return g_strdup("speed must be a finite number.");
            }
        }
        if (json_object_has_member(state, "loop")) {
            JsonNode *loop_node = json_object_get_member(state, "loop");
            if (loop_node == NULL || !JSON_NODE_HOLDS_VALUE(loop_node) ||
                json_node_get_value_type(loop_node) != G_TYPE_BOOLEAN) {
                return g_strdup("loop must be a boolean.");
            }
            loop = json_node_get_boolean(loop_node);
        }
        stored = g_new0(GraphicsAnimState, 1);
        stored->name = g_strdup(name);
        stored->clip = g_strdup(clip);
        stored->speed = speed;
        stored->loop = loop;
        g_ptr_array_add(part->anim_states, stored);
    }
    return NULL;
}

static char *read_anim_parameters(JsonObject *object, GraphicsPart *part)
{
    JsonNode *node;
    JsonObject *parameters;
    GList *members;
    GList *link;
    if (!json_object_has_member(object, "parameters")) return NULL;
    node = json_object_get_member(object, "parameters");
    if (!JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("parameters must be an object.");
    parameters = json_node_get_object(node);
    members = json_object_get_members(parameters);
    for (link = members; link != NULL; link = link->next) {
        JsonNode *item = json_object_get_member(parameters, link->data);
        JsonObject *parameter;
        JsonNode *kind_node;
        const char *kind;
        GraphicsAnimParameter *stored;
        if (item == NULL || !JSON_NODE_HOLDS_OBJECT(item)) {
            g_list_free(members);
            return g_strdup("a parameter must be an object.");
        }
        parameter = json_node_get_object(item);
        kind_node = json_object_get_member(parameter, "kind");
        kind = kind_node != NULL && JSON_NODE_HOLDS_VALUE(kind_node) &&
            json_node_get_value_type(kind_node) == G_TYPE_STRING ? json_node_get_string(kind_node) : "";
        stored = g_new0(GraphicsAnimParameter, 1);
        stored->name = g_strdup(link->data);
        if (g_str_equal(kind, "number")) {
            double value = 0.0;
            stored->kind = 0;
            if (json_object_has_member(parameter, "value") &&
                !json_finite(json_object_get_member(parameter, "value"), &value)) {
                graphics_anim_parameter_free(stored);
                g_list_free(members);
                return scene_printf("%s must be a finite number.", (const char *) link->data);
            }
            if (json_object_has_member(parameter, "value")) {
                json_finite(json_object_get_member(parameter, "value"), &value);
            }
            stored->number = value;
        } else if (g_str_equal(kind, "boolean") || g_str_equal(kind, "trigger")) {
            JsonNode *value = json_object_get_member(parameter, "value");
            stored->kind = g_str_equal(kind, "trigger") ? 2 : 1;
            if (value != NULL && JSON_NODE_HOLDS_VALUE(value) &&
                json_node_get_value_type(value) == G_TYPE_BOOLEAN) {
                stored->flag = json_node_get_boolean(value);
            }
        } else {
            graphics_anim_parameter_free(stored);
            g_list_free(members);
            return g_strdup("a parameter kind must be boolean, number, or trigger.");
        }
        g_hash_table_insert(part->anim_parameters, g_strdup(link->data), stored);
    }
    g_list_free(members);
    return NULL;
}

static char *read_anim_transitions(JsonObject *object, GraphicsPart *part)
{
    JsonNode *node;
    JsonArray *array;
    guint index;
    if (!json_object_has_member(object, "transitions")) return NULL;
    node = json_object_get_member(object, "transitions");
    if (!JSON_NODE_HOLDS_ARRAY(node)) return g_strdup("transitions must be an array.");
    array = json_node_get_array(node);
    for (index = 0; index < json_array_get_length(array); index++) {
        JsonNode *item = json_array_get_element(array, index);
        JsonObject *transition;
        const char *names[] = { "from", "to", "parameter" };
        const char *texts[3];
        const char *op;
        GraphicsAnimTransition *stored;
        double duration = 0.0;
        guint name_index;
        JsonNode *op_node;
        if (item == NULL || !JSON_NODE_HOLDS_OBJECT(item)) return g_strdup("a transition must be an object.");
        transition = json_node_get_object(item);
        for (name_index = 0; name_index < 3; name_index++) {
            JsonNode *text_node = json_object_get_member(transition, names[name_index]);
            texts[name_index] = text_node != NULL && JSON_NODE_HOLDS_VALUE(text_node) &&
                json_node_get_value_type(text_node) == G_TYPE_STRING
                ? json_node_get_string(text_node) : NULL;
            if (texts[name_index] == NULL || texts[name_index][0] == '\0') {
                return scene_printf("a transition needs %s.", names[name_index]);
            }
        }
        op_node = json_object_get_member(transition, "op");
        op = op_node != NULL && JSON_NODE_HOLDS_VALUE(op_node) &&
            json_node_get_value_type(op_node) == G_TYPE_STRING ? json_node_get_string(op_node) : "";
        if (!g_str_equal(op, "true") && !g_str_equal(op, "false") &&
            !g_str_equal(op, "greater") && !g_str_equal(op, "less")) {
            return g_strdup("a transition op must be \"true\", \"false\", \"greater\", or \"less\".");
        }
        if (json_object_has_member(transition, "duration")) {
            if (!json_finite(json_object_get_member(transition, "duration"), &duration)) {
                return g_strdup("duration must be a finite number.");
            }
            if (duration < 0.0) return g_strdup("duration must be 0 or more.");
        }
        stored = g_new0(GraphicsAnimTransition, 1);
        stored->from_state = g_strdup(texts[0]);
        stored->to_state = g_strdup(texts[1]);
        stored->parameter = g_strdup(texts[2]);
        stored->op = g_strdup(op);
        stored->duration = duration;
        if (g_str_equal(op, "greater") || g_str_equal(op, "less")) {
            if (!json_finite(json_object_get_member(transition, "value"), &stored->number)) {
                graphics_anim_transition_free(stored);
                return g_strdup("value must be a finite number.");
            }
            stored->numeric = TRUE;
        }
        g_ptr_array_add(part->anim_transitions, stored);
    }
    return NULL;
}

static char *normalize_animator(JsonObject *object, GraphicsPart **out)
{
    GraphicsPart *part = graphics_part_new(GRAPHICS_PART_ANIMATOR);
    gboolean present = FALSE;
    char *error = reject_unknown(object, animator_names, (int) G_N_ELEMENTS(animator_names), "animator");
    if (error == NULL) error = read_clip_map(object, part);
    if (error == NULL) error = read_anim_states(object, part);
    if (error == NULL) error = read_json_string(object, "default", &part->anim_default, &present);
    if (error == NULL) error = read_anim_transitions(object, part);
    if (error == NULL) error = read_anim_parameters(object, part);
    if (error == NULL) error = read_enabled_flag(object, &part->enabled);
    if (error != NULL) {
        graphics_part_free(part);
        return error;
    }
    *out = part;
    return NULL;
}

static void bind_record(GraphicsPart *part, JsonObject *record)
{
    JsonNode *enabled;
    part->record = record;
    if (record == NULL || !json_object_has_member(record, "enabled")) return;
    enabled = json_object_get_member(record, "enabled");
    if (enabled != NULL && JSON_NODE_HOLDS_VALUE(enabled) &&
        json_node_get_value_type(enabled) == G_TYPE_BOOLEAN) {
        part->enabled = json_node_get_boolean(enabled);
    }
}

static char *normalize_component(JsonNode *node, GraphicsPart **out)
{
    JsonObject *object;
    JsonObject *record = NULL;
    JsonNode *type_node;
    const char *type;
    char *error;
    *out = NULL;
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("A component must be an object.");
    object = json_node_get_object(node);
    /* Schema storage runs first so an unknown key keeps the web sentence.
     * Types with a stepper keep that stepper. The other schema types are
     * stored and are not stepped. */
    error = graphics_schema_store(object, &record);
    if (error != NULL) return error;
    type_node = json_object_get_member(object, "type");
    type = json_node_get_string(type_node);
    if (g_str_equal(type, "sprite")) error = normalize_sprite(object, TRUE, out);
    else if (g_str_equal(type, "mesh")) error = normalize_mesh(object, TRUE, out);
    else if (g_str_equal(type, "skin")) *out = graphics_part_new(GRAPHICS_PART_MESH);
    else if (g_str_equal(type, "camera")) error = normalize_camera(object, out);
    else if (g_str_equal(type, "script")) error = normalize_script(object, out);
    else if (g_str_equal(type, "stick")) error = normalize_stick(object, FALSE, out);
    else if (g_str_equal(type, "touchButton")) error = normalize_stick(object, TRUE, out);
    else if (g_str_equal(type, "animator")) error = normalize_animator(object, out);
    else *out = graphics_part_new(GRAPHICS_PART_RECORD);
    if (error != NULL) {
        json_object_unref(record);
        return error;
    }
    bind_record(*out, record);
    return NULL;
}

char *graphics_scene_read_component(JsonObject *object, GraphicsPart **out)
{
    JsonNode *node;
    char *error;
    if (out != NULL) *out = NULL;
    if (object == NULL) return g_strdup("A component must be an object.");
    node = json_node_new(JSON_NODE_OBJECT);
    json_node_set_object(node, object);
    error = normalize_component(node, out);
    json_node_free(node);
    return error;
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
        if (part != NULL) g_ptr_array_add(parts, part);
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

static char *read_persist(JsonObject *object, gboolean *persist)
{
    JsonNode *node;
    *persist = FALSE;
    if (object == NULL || !json_object_has_member(object, "persist")) return NULL;
    node = json_object_get_member(object, "persist");
    if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_BOOLEAN) {
        return g_strdup("persist must be a boolean.");
    }
    *persist = json_node_get_boolean(node);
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
        if (!shape_known(shape)) {
            g_free((char *) changes->color);
            g_free((char *) changes->image);
            return g_strdup("shape must be box, sphere, plane, quad, capsule, or cylinder.");
        }
        changes->shape = g_strdup(shape);
        changes->look_mask |= GRAPHICS_LOOK_SHAPE;
    }
    if (error == NULL) error = read_integer(object, "sortingLayer", &value, &present);
    if (error != NULL) {
        g_free((char *) changes->color);
        g_free((char *) changes->image);
        g_free((char *) changes->shape);
        return error;
    }
    if (present) {
        changes->sorting_layer = (int) value;
        changes->look_mask |= GRAPHICS_LOOK_SORTING_LAYER;
    }
    if (error == NULL) error = read_integer(object, "order", &value, &present);
    if (error != NULL) {
        g_free((char *) changes->color);
        g_free((char *) changes->image);
        g_free((char *) changes->shape);
        return error;
    }
    if (present) {
        changes->draw_order = value;
        changes->look_mask |= GRAPHICS_LOOK_ORDER;
    }
    if (json_object_has_member(object, "frame")) {
        gboolean frame_present = FALSE;
        char *frame = NULL;
        error = read_json_string(object, "frame", &frame, &frame_present);
        if (error != NULL) {
            g_free((char *) changes->color);
            g_free((char *) changes->image);
            g_free((char *) changes->shape);
            return error;
        }
        changes->frame = frame;
        changes->look_mask |= GRAPHICS_LOOK_FRAME;
    }
    if (json_object_has_member(object, "space")) {
        char *space = NULL;
        error = read_enum_string(object, "space", "screen", "world", &space);
        if (error != NULL) {
            g_free((char *) changes->color);
            g_free((char *) changes->image);
            g_free((char *) changes->shape);
            g_free((char *) changes->frame);
            return error;
        }
        if (space != NULL) {
            changes->space_name = space;
            changes->look_mask |= GRAPHICS_LOOK_SPACE;
        }
    }
    if (json_object_has_member(object, "flipX") || json_object_has_member(object, "flipY") ||
        json_object_has_member(object, "tile")) {
        gboolean flag = FALSE;
        gboolean flag_present = FALSE;
        error = read_json_bool(object, "flipX", &flag, &flag_present);
        if (error == NULL && flag_present) {
            changes->flip_x = flag;
            changes->look_mask |= GRAPHICS_LOOK_FLIP_X;
        }
        if (error == NULL) error = read_json_bool(object, "flipY", &flag, &flag_present);
        if (error == NULL && flag_present) {
            changes->flip_y = flag;
            changes->look_mask |= GRAPHICS_LOOK_FLIP_Y;
        }
        if (error == NULL) error = read_json_bool(object, "tile", &flag, &flag_present);
        if (error == NULL && flag_present) {
            changes->tile = flag;
            changes->look_mask |= GRAPHICS_LOOK_TILE;
        }
        if (error != NULL) {
            g_free((char *) changes->color);
            g_free((char *) changes->image);
            g_free((char *) changes->shape);
            g_free((char *) changes->frame);
            g_free((char *) changes->space_name);
            return error;
        }
    }
    return NULL;
}

static void clear_look(GraphicsChanges *changes)
{
    g_free((char *) changes->color);
    g_free((char *) changes->image);
    g_free((char *) changes->shape);
    g_free((char *) changes->frame);
    g_free((char *) changes->space_name);
    changes->color = NULL;
    changes->image = NULL;
    changes->shape = NULL;
    changes->frame = NULL;
    changes->space_name = NULL;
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
                     const char *scene_path, GPtrArray *stack, GHashTable *seen,
                     GraphicsWorld *errors, GraphicsSceneRead read_text, gpointer user_data,
                     GraphicsPlacement **out);

static char *realize_list(JsonArray *children, const char *base_path, const char *scene_path,
                          GPtrArray *stack, GHashTable *seen, GraphicsWorld *errors,
                          GraphicsSceneRead read_text, gpointer user_data, GPtrArray *into,
                          JsonArray *removed)
{
    guint index, removed_index;
    if (children == NULL) return NULL;
    for (index = 0; index < json_array_get_length(children); index++) {
        JsonNode *element = json_array_get_element(children, index);
        GraphicsPlacement *child = NULL;
        char *error;
        if (!JSON_NODE_HOLDS_OBJECT(element)) return g_strdup("A child object must be an object.");
        if (removed != NULL) {
            JsonObject *child_source = json_node_get_object(element);
            JsonNode *id_node = json_object_get_member(child_source, "id");
            if (id_node != NULL && JSON_NODE_HOLDS_VALUE(id_node) &&
                json_node_get_value_type(id_node) == G_TYPE_STRING) {
                const char *child_id = json_node_get_string(id_node);
                gboolean skip = FALSE;
                for (removed_index = 0; removed_index < json_array_get_length(removed); removed_index++) {
                    if (g_strcmp0(child_id, json_array_get_string_element(removed, removed_index)) == 0) {
                        skip = TRUE;
                        break;
                    }
                }
                if (skip) continue;
            }
        }
        error = realize(json_node_get_object(element), TRUE, base_path, scene_path, stack, seen,
                        errors, read_text, user_data, &child);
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

static char *define_file(JsonObject *document, const char *path, PosePatch *pose,
                        GPtrArray **parts_out, JsonArray **children)
{
    gboolean has_kind;
    gboolean has_list;
    char *error;
    *parts_out = NULL;
    *children = NULL;
    memset(pose, 0, sizeof *pose);
    if (document == NULL) return scene_printf("Component file '%s' must be an object.", path);
    has_kind = json_object_has_member(document, "kind");
    has_list = json_object_has_member(document, "components");
    if (has_kind && has_list) return g_strdup("A component file cannot set kind and components.");
    if (!has_kind && !has_list) {
        return scene_printf("Component '%s' kind must be \"sprite\" or \"mesh\".", path);
    }
    error = read_pose(document, pose);
    if (error == NULL) error = child_array(document, children);
    if (error != NULL) return error;
    if (has_kind) return kind_parts(document, path, parts_out);
    if (!json_object_has_member(document, "components") ||
        !JSON_NODE_HOLDS_ARRAY(json_object_get_member(document, "components"))) {
        return g_strdup("components must be an array.");
    }
    return components_from_array(json_node_get_array(json_object_get_member(document, "components")),
                                 parts_out);
}

static char *read_component_text(const char *path, GraphicsSceneRead read_text, gpointer user_data,
                                 JsonParser **parser_out, JsonObject **object_out)
{
    char *error = NULL;
    char *text;
    JsonParser *parser;
    GError *gerror = NULL;
    JsonNode *root;
    *parser_out = NULL;
    *object_out = NULL;
    if (read_text == NULL) return g_strdup_printf("Embedded resource '%s' was not found.", path);
    text = read_text(path, user_data, &error);
    if (text == NULL) {
        if (error == NULL) error = g_strdup_printf("Embedded resource '%s' was not found.", path);
        return error;
    }
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, text, -1, &gerror)) {
        g_free(text);
        g_clear_error(&gerror);
        g_object_unref(parser);
        return scene_printf("Component file '%s' is not valid JSON.", path);
    }
    g_free(text);
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return scene_printf("Component file '%s' must be an object.", path);
    }
    *parser_out = parser;
    *object_out = json_node_get_object(root);
    return NULL;
}

static GPtrArray *stack_with(GPtrArray *stack, const char *extra)
{
    GPtrArray *copy = g_ptr_array_new();
    guint index;
    if (stack != NULL) {
        for (index = 0; index < stack->len; index++) {
            g_ptr_array_add(copy, g_ptr_array_index(stack, index));
        }
    }
    if (extra != NULL) g_ptr_array_add(copy, (gpointer) extra);
    return copy;
}

static char *realize(JsonObject *source, gboolean nested, const char *base_path,
                     const char *scene_path, GPtrArray *stack, GHashTable *seen,
                     GraphicsWorld *errors, GraphicsSceneRead read_text, gpointer user_data,
                     GraphicsPlacement **out)
{
    const char *id = NULL;
    char *error = NULL;
    gboolean has_path;
    gboolean has_inline;
    JsonArray *inline_items = NULL;
    JsonArray *instance_children = NULL;
    JsonArray *defined_children = NULL;
    JsonArray *removed = NULL;
    const char *component = NULL;
    const char *child_base;
    char *component_path = NULL;
    char *parent = NULL;
    JsonParser *parser = NULL;
    JsonObject *document = NULL;
    PosePatch defined_pose;
    PosePatch instance_pose;
    GPtrArray *parts = NULL;
    GPtrArray *children = NULL;
    GPtrArray *nested_stack = NULL;
    gboolean free_nested = FALSE;
    GraphicsChanges look;
    GraphicsPlacement *placement = NULL;
    gboolean node_enabled = TRUE;
    gboolean node_persist = FALSE;
    const char *node_tag = "";
    int node_layer = 0;
    gboolean tag_present = FALSE;
    gboolean layer_present = FALSE;
    *out = NULL;
    memset(&look, 0, sizeof look);
    memset(&defined_pose, 0, sizeof defined_pose);
    memset(&instance_pose, 0, sizeof instance_pose);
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
    error = read_parent(source, &parent);
    if (error == NULL) error = read_pose(source, &instance_pose);
    if (error == NULL) error = look_from_object(source, &look);
    if (error == NULL) error = read_enabled_flag(source, &node_enabled);
    if (error == NULL) error = read_tag(source, &node_tag, &tag_present);
    if (error == NULL) error = read_layer(source, &node_layer, &layer_present);
    if (error == NULL) error = read_persist(source, &node_persist);
    if (error == NULL && json_object_has_member(source, "removed")) {
        JsonNode *removed_node = json_object_get_member(source, "removed");
        guint removed_index;
        if (!JSON_NODE_HOLDS_ARRAY(removed_node)) {
            error = g_strdup("removed must be an array of ids.");
        } else {
            removed = json_node_get_array(removed_node);
            for (removed_index = 0; removed_index < json_array_get_length(removed); removed_index++) {
                JsonNode *item = json_array_get_element(removed, removed_index);
                if (!JSON_NODE_HOLDS_VALUE(item) || json_node_get_value_type(item) != G_TYPE_STRING) {
                    error = g_strdup("removed must be an array of ids.");
                    break;
                }
            }
        }
    }
    (void) tag_present;
    (void) layer_present;
    if (error == NULL) error = child_array(source, &instance_children);
    if (error != NULL) goto cleanup;
    if (has_inline) {
        error = components_from_array(inline_items, &parts);
        child_base = base_path;
        nested_stack = stack;
    } else {
        GError *gerror = NULL;
        component_path = marino_resource_resolve(base_path, component, &gerror);
        if (component_path == NULL) {
            error = g_strdup(gerror != NULL ? gerror->message : "Embedded resource was not found.");
            g_clear_error(&gerror);
            goto cleanup;
        }
        if (stack_has(stack, component_path)) {
            error = scene_printf("Component '%s' includes itself.", component_path);
            goto cleanup;
        }
        error = read_component_text(component_path, read_text, user_data, &parser, &document);
        if (error == NULL) {
            error = define_file(document, component_path, &defined_pose, &parts, &defined_children);
        }
        child_base = component_path;
        nested_stack = stack_with(stack, component_path);
        free_nested = TRUE;
    }
    if (error != NULL) goto cleanup;
    children = g_ptr_array_new_with_free_func(graphics_placement_free);
    error = realize_list(defined_children, child_base, scene_path, nested_stack, seen, errors,
                         read_text, user_data, children, removed);
    if (error == NULL) {
        error = realize_list(instance_children, base_path, scene_path, stack, seen, errors,
                             read_text, user_data, children, NULL);
    }
    if (error == NULL && look.look_mask != 0) {
        const char *look_error = graphics_world_apply_look(errors, parts, &look, TRUE);
        if (look_error != NULL) error = g_strdup(look_error);
    }
    if (error != NULL) goto cleanup;
    placement = graphics_placement_new(id);
    g_free(placement->parent);
    placement->parent = parent;
    placement->enabled = node_enabled;
    g_free(placement->tag);
    placement->tag = g_strdup(node_tag != NULL ? node_tag : "");
    placement->layer = node_layer;
    placement->persist = node_persist;
    g_free(placement->scene);
    placement->scene = g_strdup(scene_path != NULL ? scene_path : "");
    placement->base = TRUE;
    parent = NULL;
    pose_apply(&placement->pose, &defined_pose);
    pose_apply(&placement->pose, &instance_pose);
    if (placement->parts != NULL) g_ptr_array_free(placement->parts, TRUE);
    placement->parts = parts;
    parts = NULL;
    if (placement->children != NULL) g_ptr_array_free(placement->children, TRUE);
    placement->children = children;
    children = NULL;
    *out = placement;
    placement = NULL;

cleanup:
    clear_look(&look);
    g_free(parent);
    g_free(component_path);
    if (parser != NULL) g_object_unref(parser);
    if (parts != NULL) g_ptr_array_free(parts, TRUE);
    if (children != NULL) g_ptr_array_free(children, TRUE);
    graphics_placement_free(placement);
    if (free_nested && nested_stack != NULL) g_ptr_array_free(nested_stack, TRUE);
    return error;
}

static char *read_scene_camera(JsonObject *camera_object, GraphicsSceneCamera *camera)
{
    gboolean present = FALSE;
    double value = 0.0;
    char *error;
    memset(camera, 0, sizeof *camera);
    camera->camera.y = 1.2;
    camera->camera.z = 3.4;
    camera->camera.fov = 45.0;
    error = read_number(camera_object, "x", &value, &present);
    if (error == NULL && present) {
        camera->camera.x = value;
        camera->fields |= GRAPHICS_CAMERA_X;
    }
    if (error == NULL) error = read_number(camera_object, "y", &value, &present);
    if (error == NULL && present) {
        camera->camera.y = value;
        camera->fields |= GRAPHICS_CAMERA_Y;
    }
    if (error == NULL) error = read_number(camera_object, "z", &value, &present);
    if (error == NULL && present) {
        camera->camera.z = value;
        camera->fields |= GRAPHICS_CAMERA_Z;
    }
    if (error == NULL) error = read_number(camera_object, "targetX", &value, &present);
    if (error == NULL && present) {
        camera->camera.target_x = value;
        camera->fields |= GRAPHICS_CAMERA_TARGET_X;
    }
    if (error == NULL) error = read_number(camera_object, "targetY", &value, &present);
    if (error == NULL && present) {
        camera->camera.target_y = value;
        camera->fields |= GRAPHICS_CAMERA_TARGET_Y;
    }
    if (error == NULL) error = read_number(camera_object, "targetZ", &value, &present);
    if (error == NULL && present) {
        camera->camera.target_z = value;
        camera->fields |= GRAPHICS_CAMERA_TARGET_Z;
    }
    if (error == NULL) error = read_number(camera_object, "fov", &value, &present);
    if (error == NULL && present) {
        camera->camera.fov = value;
        camera->fields |= GRAPHICS_CAMERA_FOV;
    }
    if (error == NULL && (camera->fields & GRAPHICS_CAMERA_FOV) &&
        !(camera->camera.fov > 0.0 && camera->camera.fov < 180.0)) {
        error = g_strdup("fov must be between 0 and 180 degrees.");
    }
    if (error == NULL) error = read_positive(camera_object, "size", &value, &present);
    if (error == NULL && present) {
        camera->camera.size = value;
        camera->fields |= GRAPHICS_CAMERA_SIZE;
    }
    if (error == NULL && json_object_has_member(camera_object, "projection")) {
        char *projection = g_strdup("perspective");
        error = read_enum_string(camera_object, "projection", "perspective", "orthographic", &projection);
        if (error == NULL && projection != NULL && g_str_equal(projection, "orthographic")) {
            camera->camera.projection = 1;
            camera->fields |= GRAPHICS_CAMERA_ORTHOGRAPHIC;
        }
        g_free(projection);
    }
    if (error == NULL && camera->camera.size <= 0.0) camera->camera.size = 5.0;
    if (error == NULL) camera->present = TRUE;
    return error;
}

static void loaded_reset(GraphicsLoadedScene *loaded)
{
    int face;
    if (loaded == NULL) return;
    if (loaded->placements != NULL) g_ptr_array_free(loaded->placements, TRUE);
    g_free(loaded->fog.color);
    g_free(loaded->fog.mode);
    g_free(loaded->sky.color);
    for (face = 0; face < 6; face++) g_free(loaded->sky.face[face]);
    memset(loaded, 0, sizeof *loaded);
}

void graphics_loaded_scene_clear(GraphicsLoadedScene *loaded)
{
    loaded_reset(loaded);
}

void graphics_loaded_apply_environment(GraphicsLoadedScene *loaded, GraphicsWorld *world, gboolean base)
{
    if (loaded == NULL || world == NULL) return;
    if (base || !graphics_world_has_fog(world)) {
        graphics_world_set_fog(world, loaded->fog.present, loaded->fog.color,
                               loaded->fog.mode, loaded->fog.start, loaded->fog.end,
                               loaded->fog.density);
    }
    if (base || !graphics_world_has_sky(world)) {
        const char *faces[6];
        int index;
        for (index = 0; index < 6; index++) faces[index] = loaded->sky.face[index];
        graphics_world_set_sky(world, loaded->sky.present, loaded->sky.color,
                               loaded->sky.present && loaded->sky.faces ? faces : NULL);
    }
}

char *graphics_scene_changes(JsonObject *fields, GraphicsChanges *changes)
{
    PosePatch pose;
    char *error;
    if (changes == NULL) return g_strdup("set fields must be an object.");
    memset(changes, 0, sizeof *changes);
    if (fields == NULL) return g_strdup("set fields must be an object.");
    error = look_from_object(fields, changes);
    if (error != NULL) return error;
    error = read_pose(fields, &pose);
    if (error != NULL) {
        clear_look(changes);
        return error;
    }
    changes->pose_mask = pose.mask;
    changes->pose = pose.pose;
    if (json_object_has_member(fields, "parent")) {
        JsonNode *node = json_object_get_member(fields, "parent");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
            clear_look(changes);
            memset(changes, 0, sizeof *changes);
            return g_strdup("parent must be a string.");
        }
        changes->has_parent = TRUE;
        changes->parent = json_node_get_string(node) != NULL ? json_node_get_string(node) : "";
    }
    if (json_object_has_member(fields, "keepWorld")) {
        JsonNode *keep_node = json_object_get_member(fields, "keepWorld");
        if (!JSON_NODE_HOLDS_VALUE(keep_node) || json_node_get_value_type(keep_node) != G_TYPE_BOOLEAN) {
            clear_look(changes);
            memset(changes, 0, sizeof *changes);
            return g_strdup("keepWorld must be a boolean.");
        }
        changes->keep_world = json_node_get_boolean(keep_node);
    }
    {
        gboolean enabled = TRUE;
        error = read_enabled_flag(fields, &enabled);
        if (error != NULL) {
            clear_look(changes);
            memset(changes, 0, sizeof *changes);
            return error;
        }
        if (json_object_has_member(fields, "enabled")) {
            changes->has_enabled = TRUE;
            changes->enabled = enabled;
        }
    }
    {
        const char *tag = "";
        gboolean present = FALSE;
        error = read_tag(fields, &tag, &present);
        if (error != NULL) {
            clear_look(changes);
            memset(changes, 0, sizeof *changes);
            return error;
        }
        if (present) {
            changes->has_tag = TRUE;
            changes->tag = tag;
        }
    }
    {
        int layer = 0;
        gboolean present = FALSE;
        error = read_layer(fields, &layer, &present);
        if (error != NULL) {
            clear_look(changes);
            memset(changes, 0, sizeof *changes);
            return error;
        }
        if (present) {
            changes->has_layer = TRUE;
            changes->layer = layer;
        }
    }
    return NULL;
}

void graphics_scene_changes_clear(GraphicsChanges *changes)
{
    if (changes == NULL) return;
    clear_look(changes);
    changes->has_parent = FALSE;
    changes->parent = NULL;
    changes->has_tag = FALSE;
    changes->tag = NULL;
    changes->has_layer = FALSE;
    changes->layer = 0;
}

char *graphics_layer_names(JsonNode *node, char *names[32])
{
    int index;
    JsonArray *array;
    guint length;
    for (index = 0; index < 32; index++) names[index] = NULL;
    if (node == NULL) {
        for (index = 0; index < 32; index++) names[index] = g_strdup_printf("Layer%d", index);
        return NULL;
    }
    if (!JSON_NODE_HOLDS_ARRAY(node)) return g_strdup("layers must be an array.");
    array = json_node_get_array(node);
    length = json_array_get_length(array);
    if (length > 32) return g_strdup("layers accepts at most 32 names.");
    for (index = 0; index < 32; index++) {
        if ((guint) index < length) {
            JsonNode *item = json_array_get_element(array, (guint) index);
            const char *text;
            if (item == NULL || !JSON_NODE_HOLDS_VALUE(item) ||
                json_node_get_value_type(item) != G_TYPE_STRING) {
                int done;
                for (done = 0; done < index; done++) g_free(names[done]);
                for (done = 0; done < 32; done++) names[done] = NULL;
                return g_strdup_printf("layers[%d] must be a string.", index);
            }
            text = json_node_get_string(item);
            names[index] = g_strdup(text != NULL ? text : "");
        } else {
            names[index] = g_strdup_printf("Layer%d", index);
        }
    }
    return NULL;
}

static char *read_scene_fog(JsonObject *object, GraphicsSceneFog *fog)
{
    JsonNode *node;
    const char *mode;
    double value;
    gboolean finite = FALSE;
    memset(fog, 0, sizeof *fog);
    fog->color = g_strdup("#101418");
    fog->mode = g_strdup("linear");
    if (json_object_has_member(object, "mode")) {
        node = json_object_get_member(object, "mode");
        if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
            json_node_get_value_type(node) != G_TYPE_STRING) {
            return g_strdup("fog mode must be \"linear\" or \"exp\".");
        }
        mode = json_node_get_string(node);
        if (mode == NULL || (!g_str_equal(mode, "linear") && !g_str_equal(mode, "exp"))) {
            return g_strdup("fog mode must be \"linear\" or \"exp\".");
        }
        g_free(fog->mode);
        fog->mode = g_strdup(mode);
    }
    if (json_object_has_member(object, "color")) {
        const char *color_error = NULL;
        char *color;
        node = json_object_get_member(object, "color");
        if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
            json_node_get_value_type(node) != G_TYPE_STRING) {
            return g_strdup("color must be #RRGGBB or #RRGGBBAA.");
        }
        color = graphics_color_normalize(json_node_get_string(node), &color_error);
        if (color == NULL) return g_strdup(color_error);
        g_free(fog->color);
        fog->color = color;
    }
    if (json_object_has_member(object, "start")) {
        node = json_object_get_member(object, "start");
        finite = json_finite(node, &value);
        if (!finite) return g_strdup("start must be a finite number.");
        fog->start = value;
    }
    if (json_object_has_member(object, "end")) {
        node = json_object_get_member(object, "end");
        finite = json_finite(node, &value);
        if (!finite) return g_strdup("end must be a finite number.");
        fog->end = value;
    }
    if (json_object_has_member(object, "density")) {
        node = json_object_get_member(object, "density");
        finite = json_finite(node, &value);
        if (!finite) return g_strdup("density must be a finite number.");
        fog->density = value;
    }
    fog->present = TRUE;
    return NULL;
}

static char *read_scene_sky(JsonNode *node, GraphicsSceneSky *sky)
{
    JsonNode *faces_node;
    JsonArray *faces;
    guint index;
    memset(sky, 0, sizeof *sky);
    if (node != NULL && JSON_NODE_HOLDS_VALUE(node) &&
        json_node_get_value_type(node) == G_TYPE_STRING) {
        const char *color_error = NULL;
        char *color = graphics_color_normalize(json_node_get_string(node), &color_error);
        if (color == NULL) return g_strdup(color_error);
        sky->present = TRUE;
        sky->color = color;
        return NULL;
    }
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) {
        return g_strdup("sky must be a color or an object.");
    }
    faces_node = json_object_get_member(json_node_get_object(node), "faces");
    if (faces_node == NULL || !JSON_NODE_HOLDS_ARRAY(faces_node)) {
        return g_strdup("sky faces need six paths.");
    }
    faces = json_node_get_array(faces_node);
    if (json_array_get_length(faces) != 6) return g_strdup("sky faces need six paths.");
    for (index = 0; index < 6; index++) {
        JsonNode *face = json_array_get_element(faces, index);
        const char *text;
        if (face == NULL || !JSON_NODE_HOLDS_VALUE(face) ||
            json_node_get_value_type(face) != G_TYPE_STRING) {
            return g_strdup("sky faces need six paths.");
        }
        text = json_node_get_string(face);
        if (text == NULL || text[0] == '\0') return g_strdup("sky faces need six paths.");
        sky->face[index] = g_strdup(text);
    }
    sky->faces = TRUE;
    sky->present = TRUE;
    return NULL;
}

char *graphics_scene_load(JsonObject *document, const char *scene_path,
                          GraphicsSceneRead read_text, gpointer user_data,
                          GraphicsLoadedScene *loaded)
{
    GraphicsWorld *errors;
    GHashTable *seen;
    GPtrArray *stack;
    JsonArray *objects = NULL;
    char *error = NULL;
    guint index;
    if (loaded == NULL) return g_strdup("Scene file must be an object.");
    memset(loaded, 0, sizeof *loaded);
    if (document == NULL) return g_strdup("Scene file must be an object.");
    if (scene_path == NULL) scene_path = "";
    if (json_object_has_member(document, "camera")) {
        JsonNode *node = json_object_get_member(document, "camera");
        if (!JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("Scene camera must be an object.");
        error = read_scene_camera(json_node_get_object(node), &loaded->camera);
        if (error != NULL) {
            loaded_reset(loaded);
            return error;
        }
    }
    if (json_object_has_member(document, "fog")) {
        JsonNode *node = json_object_get_member(document, "fog");
        if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) {
            loaded_reset(loaded);
            return g_strdup("fog must be an object.");
        }
        error = read_scene_fog(json_node_get_object(node), &loaded->fog);
        if (error != NULL) {
            loaded_reset(loaded);
            return error;
        }
    }
    if (json_object_has_member(document, "sky")) {
        error = read_scene_sky(json_object_get_member(document, "sky"), &loaded->sky);
        if (error != NULL) {
            loaded_reset(loaded);
            return error;
        }
    }
    if (json_object_has_member(document, "objects")) {
        JsonNode *node = json_object_get_member(document, "objects");
        if (!JSON_NODE_HOLDS_ARRAY(node)) {
            loaded_reset(loaded);
            return g_strdup("Scene objects must be an array.");
        }
        objects = json_node_get_array(node);
    }
    errors = graphics_world_new("scene");
    seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    stack = g_ptr_array_new();
    loaded->placements = g_ptr_array_new_with_free_func(graphics_placement_free);
    for (index = 0; objects != NULL && index < json_array_get_length(objects); index++) {
        JsonNode *element = json_array_get_element(objects, index);
        GraphicsPlacement *placement = NULL;
        if (!JSON_NODE_HOLDS_OBJECT(element)) {
            error = g_strdup("A scene object must be an object.");
            break;
        }
        error = realize(json_node_get_object(element), FALSE, scene_path, scene_path, stack, seen,
                        errors, read_text, user_data, &placement);
        if (error != NULL) {
            graphics_placement_free(placement);
            break;
        }
        g_ptr_array_add(loaded->placements, placement);
    }
    g_ptr_array_free(stack, TRUE);
    g_hash_table_destroy(seen);
    graphics_world_free(errors);
    if (error != NULL) loaded_reset(loaded);
    return error;
}

char *graphics_scene_load_text(const char *text, gssize length, const char *scene_path,
                               GraphicsSceneRead read_text, gpointer user_data,
                               GraphicsLoadedScene *loaded)
{
    JsonParser *parser;
    GError *gerror = NULL;
    JsonNode *root;
    char *error;
    if (loaded != NULL) memset(loaded, 0, sizeof *loaded);
    parser = json_parser_new();
    if (text == NULL || !json_parser_load_from_data(parser, text, length, &gerror)) {
        g_clear_error(&gerror);
        g_object_unref(parser);
        return scene_printf("Scene file '%s' is not valid JSON.",
                            scene_path != NULL ? scene_path : "");
    }
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return scene_printf("Scene file '%s' must be an object.",
                            scene_path != NULL ? scene_path : "");
    }
    error = graphics_scene_load(json_node_get_object(root), scene_path, read_text, user_data, loaded);
    g_object_unref(parser);
    return error;
}

char *graphics_scene_load_path(const char *scene_path, GraphicsSceneRead read_text,
                               gpointer user_data, GraphicsLoadedScene *loaded)
{
    char *error = NULL;
    char *text;
    if (loaded != NULL) memset(loaded, 0, sizeof *loaded);
    if (read_text == NULL) return g_strdup_printf("Embedded resource '%s' was not found.", scene_path);
    text = read_text(scene_path, user_data, &error);
    if (text == NULL) {
        if (error == NULL) {
            error = g_strdup_printf("Embedded resource '%s' was not found.",
                                    scene_path != NULL ? scene_path : "");
        }
        return error;
    }
    error = graphics_scene_load_text(text, -1, scene_path, read_text, user_data, loaded);
    g_free(text);
    return error;
}

static gint clip_event_order(gconstpointer left, gconstpointer right)
{
    const GraphicsClipEvent *first = *(const GraphicsClipEvent * const *) left;
    const GraphicsClipEvent *second = *(const GraphicsClipEvent * const *) right;
    if (first->time < second->time) return -1;
    if (first->time > second->time) return 1;
    return 0;
}

static gint clip_key_order(gconstpointer left, gconstpointer right)
{
    const GraphicsClipKey *first = left;
    const GraphicsClipKey *second = right;
    if (first->time < second->time) return -1;
    if (first->time > second->time) return 1;
    return 0;
}

static char *read_clip_value(JsonObject *object, const char *name, GraphicsClipKey *key)
{
    JsonNode *node;
    if (!json_object_has_member(object, name)) return g_strdup("a clip key needs a value.");
    node = json_object_get_member(object, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return g_strdup("a clip key needs a value.");
    if (json_node_get_value_type(node) == G_TYPE_BOOLEAN) {
        key->kind = GRAPHICS_VALUE_BOOL;
        key->flag = json_node_get_boolean(node);
        return NULL;
    }
    if (json_node_get_value_type(node) == G_TYPE_STRING) {
        const char *text = json_node_get_string(node);
        key->kind = GRAPHICS_VALUE_STRING;
        key->text = g_strdup(text != NULL ? text : "");
        return NULL;
    }
    if (!json_finite(node, &key->number)) return g_strdup("a clip key needs a value.");
    key->kind = GRAPHICS_VALUE_NUMBER;
    return NULL;
}

char *graphics_scene_load_clip(JsonNode *node, GraphicsClip **out)
{
    JsonObject *object;
    JsonNode *tracks_node;
    JsonArray *tracks;
    GraphicsClip *clip;
    double length = 0.0;
    guint index;
    *out = NULL;
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("a clip must be an object.");
    object = json_node_get_object(node);
    if (!json_object_has_member(object, "length") ||
        !json_finite(json_object_get_member(object, "length"), &length)) {
        return g_strdup("length must be a finite number.");
    }
    if (!(length > 0.0)) return g_strdup("clip length must be greater than 0.");
    tracks_node = json_object_get_member(object, "tracks");
    if (tracks_node == NULL || !JSON_NODE_HOLDS_ARRAY(tracks_node)) {
        return g_strdup("clip tracks must be an array.");
    }
    clip = g_new0(GraphicsClip, 1);
    clip->length = length;
    clip->tracks = g_ptr_array_new_with_free_func(NULL);
    clip->events = g_ptr_array_new_with_free_func(NULL);
    tracks = json_node_get_array(tracks_node);
    for (index = 0; index < json_array_get_length(tracks); index++) {
        JsonNode *track_node = json_array_get_element(tracks, index);
        JsonObject *track;
        JsonNode *path_node;
        JsonNode *keys_node;
        JsonArray *keys;
        const char *path;
        GraphicsClipTrack *stored;
        guint key_index;
        if (track_node == NULL || !JSON_NODE_HOLDS_OBJECT(track_node)) {
            graphics_clip_free(clip);
            return g_strdup("a clip track must be an object.");
        }
        track = json_node_get_object(track_node);
        path_node = json_object_get_member(track, "path");
        path = path_node != NULL && JSON_NODE_HOLDS_VALUE(path_node) &&
            json_node_get_value_type(path_node) == G_TYPE_STRING
            ? json_node_get_string(path_node) : NULL;
        if (path == NULL || path[0] == '\0') {
            graphics_clip_free(clip);
            return g_strdup("a clip track needs a path.");
        }
        keys_node = json_object_get_member(track, "keys");
        if (keys_node == NULL || !JSON_NODE_HOLDS_ARRAY(keys_node)) {
            graphics_clip_free(clip);
            return g_strdup("clip keys must be an array.");
        }
        stored = g_new0(GraphicsClipTrack, 1);
        stored->path = g_strdup(path);
        stored->keys = g_array_new(FALSE, TRUE, sizeof(GraphicsClipKey));
        keys = json_node_get_array(keys_node);
        for (key_index = 0; key_index < json_array_get_length(keys); key_index++) {
            JsonNode *key_node = json_array_get_element(keys, key_index);
            JsonObject *key_object;
            GraphicsClipKey key;
            char *error;
            memset(&key, 0, sizeof key);
            if (key_node == NULL || !JSON_NODE_HOLDS_OBJECT(key_node)) {
                g_free(stored->path);
                g_array_free(stored->keys, TRUE);
                g_free(stored);
                graphics_clip_free(clip);
                return g_strdup("a clip key must be an object.");
            }
            key_object = json_node_get_object(key_node);
            if (!json_object_has_member(key_object, "time") ||
                !json_finite(json_object_get_member(key_object, "time"), &key.time)) {
                g_free(stored->path);
                g_array_free(stored->keys, TRUE);
                g_free(stored);
                graphics_clip_free(clip);
                return g_strdup("time must be a finite number.");
            }
            if (key.time < 0.0 || key.time > length) {
                g_free(stored->path);
                g_array_free(stored->keys, TRUE);
                g_free(stored);
                graphics_clip_free(clip);
                return g_strdup("a clip key is outside 0 through the length.");
            }
            error = read_clip_value(key_object, "value", &key);
            if (error != NULL) {
                g_free(key.text);
                g_free(stored->path);
                g_array_free(stored->keys, TRUE);
                g_free(stored);
                graphics_clip_free(clip);
                return error;
            }
            g_array_append_val(stored->keys, key);
        }
        g_array_sort(stored->keys, clip_key_order);
        g_ptr_array_add(clip->tracks, stored);
    }
    if (json_object_has_member(object, "events")) {
        JsonNode *events_node = json_object_get_member(object, "events");
        JsonArray *events;
        if (!JSON_NODE_HOLDS_ARRAY(events_node)) {
            graphics_clip_free(clip);
            return g_strdup("clip events must be an array.");
        }
        events = json_node_get_array(events_node);
        for (index = 0; index < json_array_get_length(events); index++) {
            JsonNode *event_node = json_array_get_element(events, index);
            JsonObject *event_object;
            JsonNode *function_node;
            const char *function;
            GraphicsClipEvent *event;
            double time = 0.0;
            if (event_node == NULL || !JSON_NODE_HOLDS_OBJECT(event_node)) {
                graphics_clip_free(clip);
                return g_strdup("a clip event must be an object.");
            }
            event_object = json_node_get_object(event_node);
            if (!json_object_has_member(event_object, "time") ||
                !json_finite(json_object_get_member(event_object, "time"), &time)) {
                graphics_clip_free(clip);
                return g_strdup("time must be a finite number.");
            }
            if (time < 0.0 || time > length) {
                graphics_clip_free(clip);
                return g_strdup("a clip key is outside 0 through the length.");
            }
            function_node = json_object_get_member(event_object, "function");
            function = function_node != NULL && JSON_NODE_HOLDS_VALUE(function_node) &&
                json_node_get_value_type(function_node) == G_TYPE_STRING
                ? json_node_get_string(function_node) : NULL;
            if (function == NULL || text_blank(function)) {
                graphics_clip_free(clip);
                return g_strdup("a clip event needs a function.");
            }
            event = g_new0(GraphicsClipEvent, 1);
            event->time = time;
            event->function = g_strdup(function);
            g_ptr_array_add(clip->events, event);
        }
        g_ptr_array_sort(clip->events, clip_event_order);
    }
    *out = clip;
    return NULL;
}
