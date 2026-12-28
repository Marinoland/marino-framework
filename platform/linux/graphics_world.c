#include "graphics_world.h"
#include "embedded_resources.h"

#include <json-glib/json-glib.h>
#include <math.h>
#include <stdarg.h>
#include <string.h>

static const char *listed_scene_error(const char *path)
{
    static char message[768];
    const MarinoEmbeddedResource *resource;
    const char *project = NULL;
    char *text = NULL;
    JsonParser *parser;
    JsonNode *root;
    JsonObject *object;
    JsonObject *player;
    JsonArray *scenes;
    guint index;
    GError *error = NULL;
    for (resource = marino_embedded_resources; resource->path != NULL; resource++) {
        if (strchr(resource->path, '/') != NULL) continue;
        if (!g_str_has_suffix(resource->path, ".mfproj")) continue;
        project = resource->path;
        break;
    }
    if (project == NULL) return NULL;
    text = marino_resource_read(project, NULL, &error);
    if (text == NULL) {
        g_clear_error(&error);
        return NULL;
    }
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, text, -1, NULL)) {
        g_object_unref(parser);
        g_free(text);
        return NULL;
    }
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        g_free(text);
        return NULL;
    }
    object = json_node_get_object(root);
    if (!json_object_has_member(object, "player") ||
        !JSON_NODE_HOLDS_OBJECT(json_object_get_member(object, "player"))) {
        g_object_unref(parser);
        g_free(text);
        return NULL;
    }
    player = json_node_get_object(json_object_get_member(object, "player"));
    if (!json_object_has_member(player, "scenes") ||
        !JSON_NODE_HOLDS_ARRAY(json_object_get_member(player, "scenes"))) {
        g_object_unref(parser);
        g_free(text);
        return NULL;
    }
    scenes = json_node_get_array(json_object_get_member(player, "scenes"));
    for (index = 0; index < json_array_get_length(scenes); index++) {
        const char *item = json_array_get_string_element(scenes, index);
        if (item != NULL && g_str_equal(item, path)) {
            g_object_unref(parser);
            g_free(text);
            return NULL;
        }
    }
    g_snprintf(message, sizeof message, "Scene '%s' is not in the build.", path);
    g_object_unref(parser);
    g_free(text);
    return message;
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

#define WORLD_MAX_FRAME_DT 0.1
#define WORLD_CALL_LIMIT 10000

typedef struct {
    char *id;
    char *parent_id;
    gboolean enabled;
    char *tag;
    int layer;
    char *scene;
    gboolean persist;
    gboolean base;
    GraphicsPose pose;
    GPtrArray *parts;
    gboolean started;
    gboolean removing;
} WorldNode;

typedef struct {
    char *source;
    gboolean drops;
    char *type;
    char *target_id;
    double time;
    double dt;
    char *fields_json;
    char *extra_json;
    int timer_id;
} WorldCall;

typedef struct {
    int id;
    gboolean every;
    char *source;
    double remaining;
    double interval;
} WorldTimer;

struct _GraphicsWorld {
    char *view_id;
    GHashTable *nodes;
    GPtrArray *order;
    GQueue *calls;
    GPtrArray *timers;
    gboolean draining;
    double time;
    double frame_dt;
    gboolean paused;
    double time_scale;
    double fixed_step;
    double accumulator;
    double alpha;
    gboolean has_override;
    GraphicsCamera override;
    int serial;
    int timer_serial;
    char *error;
    GHashTable *sprites;
    GHashTable *clips;
    GHashTable *grabs;
};

typedef struct {
    char *node_id;
    int index;
} PointerGrab;

static void grab_free(gpointer data);

static const char *failf(GraphicsWorld *world, const char *format, ...) G_GNUC_PRINTF(2, 3);

static GraphicsPart *part_copy(const GraphicsPart *part);
static void node_free(gpointer data);
static WorldNode *lookup_node(GraphicsWorld *world, const char *id);
static GraphicsPose world_pose(GraphicsWorld *world, const WorldNode *node);
static const char *failf(GraphicsWorld *world, const char *format, ...)
{
    va_list args;
    g_free(world->error);
    va_start(args, format);
    world->error = g_strdup_vprintf(format, args);
    va_end(args);
    return world->error;
}

GraphicsPose graphics_pose_identity(void)
{
    GraphicsPose pose;
    memset(&pose, 0, sizeof pose);
    pose.scale_x = 1.0;
    pose.scale_y = 1.0;
    pose.scale_z = 1.0;
    return pose;
}

GraphicsPart *graphics_part_new(int kind)
{
    GraphicsPart *part = g_new0(GraphicsPart, 1);
    part->kind = kind;
    part->enabled = TRUE;
    part->started = FALSE;
    if (kind == GRAPHICS_PART_SPRITE) {
        part->width = 32.0;
        part->height = 32.0;
        part->anchor_x = 0.5;
        part->anchor_y = 0.5;
        part->color = g_strdup("#ffffff");
        part->image = g_strdup("");
        part->frame = g_strdup("");
        part->space_name = g_strdup("screen");
    } else if (kind == GRAPHICS_PART_MESH) {
        part->shape = g_strdup("box");
        part->width = 1.0;
        part->height = 1.0;
        part->depth = 1.0;
        part->color = g_strdup("#ffffff");
    } else if (kind == GRAPHICS_PART_CAMERA) {
        part->fov = 45.0;
        part->camera_size = 5.0;
        part->projection = 0;
    } else if (kind == GRAPHICS_PART_STICK || kind == GRAPHICS_PART_TOUCH) {
        part->control_action = g_strdup("");
        part->radius = kind == GRAPHICS_PART_STICK ? 64.0 : 48.0;
        part->space_name = g_strdup(kind == GRAPHICS_PART_STICK ? "screen" : "");
        part->base_color = g_strdup("#ffffff");
        part->knob_color = g_strdup("#222222");
    } else if (kind == GRAPHICS_PART_ANIMATOR) {
        part->anim_default = g_strdup("");
        part->anim_state = g_strdup("");
        part->anim_clips = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
        part->anim_states = g_ptr_array_new_with_free_func(graphics_anim_state_free);
        part->anim_transitions = g_ptr_array_new_with_free_func(graphics_anim_transition_free);
        part->anim_parameters = g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
                                                     graphics_anim_parameter_free);
    }
    return part;
}

void graphics_part_free(gpointer data)
{
    GraphicsPart *part = data;
    if (part == NULL) return;
    g_free(part->color);
    g_free(part->image);
    g_free(part->shape);
    g_free(part->awake);
    g_free(part->start);
    g_free(part->update);
    g_free(part->fixed_update);
    g_free(part->late_update);
    g_free(part->on_enable);
    g_free(part->on_disable);
    g_free(part->on_destroy);
    if (part->fields != NULL) g_ptr_array_free(part->fields, TRUE);
    if (part->actions != NULL) g_ptr_array_free(part->actions, TRUE);
    g_free(part->frame);
    g_free(part->space_name);
    g_free(part->control_action);
    g_free(part->base_color);
    g_free(part->knob_color);
    g_free(part->anim_default);
    g_free(part->anim_state);
    if (part->anim_clips != NULL) g_hash_table_destroy(part->anim_clips);
    if (part->anim_states != NULL) g_ptr_array_free(part->anim_states, TRUE);
    if (part->anim_transitions != NULL) g_ptr_array_free(part->anim_transitions, TRUE);
    if (part->anim_parameters != NULL) g_hash_table_destroy(part->anim_parameters);
    g_free(part);
}

void graphics_script_action_free(gpointer data)
{
    GraphicsScriptAction *action = data;
    if (action == NULL) return;
    g_free(action->name);
    g_free(action->source);
    g_free(action);
}

gboolean graphics_custom_event_name(const char *name)
{
    const char *cursor;
    if (name == NULL || name[0] != 'o' || name[1] != 'n' || !g_ascii_isalpha(name[2])) return FALSE;
    for (cursor = name + 3; *cursor != '\0'; cursor++) {
        if (!g_ascii_isalnum(*cursor)) return FALSE;
    }
    return TRUE;
}

gboolean graphics_broadcast_name_ok(const char *name)
{
    if (name != NULL && (g_str_equal(name, "update") || g_str_equal(name, "lateUpdate") ||
                         g_str_equal(name, "fixedUpdate"))) {
        return TRUE;
    }
    return graphics_custom_event_name(name);
}

static void append_json_string(GString *out, const char *text)
{
    const unsigned char *cursor = (const unsigned char *) (text != NULL ? text : "");
    g_string_append_c(out, '"');
    while (*cursor != '\0') {
        unsigned char byte = *cursor;
        if (byte == '"' || byte == '\\') {
            g_string_append_c(out, '\\');
            g_string_append_c(out, (char) byte);
        } else if (byte == '\b') {
            g_string_append(out, "\\b");
        } else if (byte == '\f') {
            g_string_append(out, "\\f");
        } else if (byte == '\n') {
            g_string_append(out, "\\n");
        } else if (byte == '\r') {
            g_string_append(out, "\\r");
        } else if (byte == '\t') {
            g_string_append(out, "\\t");
        } else if (byte < 0x20) {
            g_string_append_printf(out, "\\u%04x", byte);
        } else {
            g_string_append_c(out, (char) byte);
        }
        cursor++;
    }
    g_string_append_c(out, '"');
}

static void append_json_number(GString *out, double value)
{
    char buffer[64];
    if (value == 0.0) {
        g_string_append(out, "0");
        return;
    }
    if (isfinite(value) && value == floor(value) && fabs(value) < 1e15) {
        g_ascii_formatd(buffer, sizeof buffer, "%.0f", value);
        g_string_append(out, buffer);
        return;
    }
    g_ascii_formatd(buffer, sizeof buffer, "%.15g", value);
    g_string_append(out, buffer);
}

static void append_field_json(GString *out, const GraphicsField *field)
{
    guint index;
    if (field == NULL) {
        g_string_append(out, "null");
        return;
    }
    if (field->kind == GRAPHICS_FIELD_NUMBER) {
        append_json_number(out, field->number);
        return;
    }
    if (field->kind == GRAPHICS_FIELD_STRING) {
        append_json_string(out, field->text);
        return;
    }
    if (field->kind == GRAPHICS_FIELD_BOOL) {
        g_string_append(out, field->flag ? "true" : "false");
        return;
    }
    g_string_append_c(out, '[');
    if (field->items != NULL) {
        for (index = 0; index < field->items->len; index++) {
            if (index > 0) g_string_append_c(out, ',');
            append_field_json(out, g_ptr_array_index(field->items, index));
        }
    }
    g_string_append_c(out, ']');
}

void graphics_field_free(gpointer data)
{
    GraphicsField *field = data;
    if (field == NULL) return;
    g_free(field->name);
    g_free(field->text);
    if (field->items != NULL) g_ptr_array_free(field->items, TRUE);
    g_free(field);
}

GraphicsField *graphics_field_copy(const GraphicsField *field)
{
    GraphicsField *copy = g_new0(GraphicsField, 1);
    guint index;
    if (field == NULL) return copy;
    copy->name = g_strdup(field->name);
    copy->kind = field->kind;
    copy->number = field->number;
    copy->text = g_strdup(field->text);
    copy->flag = field->flag;
    if (field->items != NULL) {
        copy->items = g_ptr_array_new_with_free_func(graphics_field_free);
        for (index = 0; index < field->items->len; index++) {
            g_ptr_array_add(copy->items, graphics_field_copy(g_ptr_array_index(field->items, index)));
        }
    }
    return copy;
}

GPtrArray *graphics_fields_copy(GPtrArray *fields)
{
    GPtrArray *copy;
    guint index;
    if (fields == NULL) return NULL;
    copy = g_ptr_array_new_with_free_func(graphics_field_free);
    for (index = 0; index < fields->len; index++) {
        g_ptr_array_add(copy, graphics_field_copy(g_ptr_array_index(fields, index)));
    }
    return copy;
}

char *graphics_fields_json(GPtrArray *fields)
{
    GString *out;
    guint index;
    if (fields == NULL || fields->len == 0) return NULL;
    out = g_string_new("{");
    for (index = 0; index < fields->len; index++) {
        GraphicsField *field = g_ptr_array_index(fields, index);
        if (index > 0) g_string_append_c(out, ',');
        append_json_string(out, field->name != NULL ? field->name : "");
        g_string_append_c(out, ':');
        append_field_json(out, field);
    }
    g_string_append_c(out, '}');
    return g_string_free(out, FALSE);
}

static GraphicsPart *part_copy(const GraphicsPart *part)
{
    GraphicsPart *copy = g_new0(GraphicsPart, 1);
    if (part == NULL) return copy;
    *copy = *part;
    copy->color = g_strdup(part->color);
    copy->image = g_strdup(part->image);
    copy->shape = g_strdup(part->shape);
    copy->awake = g_strdup(part->awake);
    copy->start = g_strdup(part->start);
    copy->update = g_strdup(part->update);
    copy->fixed_update = g_strdup(part->fixed_update);
    copy->late_update = g_strdup(part->late_update);
    copy->on_enable = g_strdup(part->on_enable);
    copy->on_disable = g_strdup(part->on_disable);
    copy->on_destroy = g_strdup(part->on_destroy);
    copy->fields = graphics_fields_copy(part->fields);
    copy->actions = NULL;
    if (part->actions != NULL) {
        guint index;
        copy->actions = g_ptr_array_new_with_free_func(graphics_script_action_free);
        for (index = 0; index < part->actions->len; index++) {
            GraphicsScriptAction *action = g_ptr_array_index(part->actions, index);
            GraphicsScriptAction *cloned = g_new0(GraphicsScriptAction, 1);
            cloned->name = g_strdup(action->name);
            cloned->source = g_strdup(action->source);
            g_ptr_array_add(copy->actions, cloned);
        }
    }
    copy->frame = g_strdup(part->frame);
    copy->space_name = g_strdup(part->space_name);
    copy->control_action = g_strdup(part->control_action);
    copy->base_color = g_strdup(part->base_color);
    copy->knob_color = g_strdup(part->knob_color);
    copy->anim_default = g_strdup(part->anim_default);
    copy->anim_state = g_strdup(part->anim_state);
    copy->anim_clips = NULL;
    copy->anim_states = NULL;
    copy->anim_transitions = NULL;
    copy->anim_parameters = NULL;
    if (part->anim_clips != NULL) {
        GHashTableIter iter;
        gpointer key;
        gpointer value;
        copy->anim_clips = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
        g_hash_table_iter_init(&iter, part->anim_clips);
        while (g_hash_table_iter_next(&iter, &key, &value)) {
            g_hash_table_insert(copy->anim_clips, g_strdup(key), g_strdup(value));
        }
    }
    if (part->anim_states != NULL) {
        guint index;
        copy->anim_states = g_ptr_array_new_with_free_func(graphics_anim_state_free);
        for (index = 0; index < part->anim_states->len; index++) {
            GraphicsAnimState *state = g_ptr_array_index(part->anim_states, index);
            GraphicsAnimState *cloned = g_new0(GraphicsAnimState, 1);
            cloned->name = g_strdup(state->name);
            cloned->clip = g_strdup(state->clip);
            cloned->speed = state->speed;
            cloned->loop = state->loop;
            g_ptr_array_add(copy->anim_states, cloned);
        }
    }
    if (part->anim_transitions != NULL) {
        guint index;
        copy->anim_transitions = g_ptr_array_new_with_free_func(graphics_anim_transition_free);
        for (index = 0; index < part->anim_transitions->len; index++) {
            GraphicsAnimTransition *transition = g_ptr_array_index(part->anim_transitions, index);
            GraphicsAnimTransition *cloned = g_new0(GraphicsAnimTransition, 1);
            *cloned = *transition;
            cloned->from_state = g_strdup(transition->from_state);
            cloned->to_state = g_strdup(transition->to_state);
            cloned->parameter = g_strdup(transition->parameter);
            cloned->op = g_strdup(transition->op);
            g_ptr_array_add(copy->anim_transitions, cloned);
        }
    }
    if (part->anim_parameters != NULL) {
        GHashTableIter iter;
        gpointer key;
        gpointer value;
        copy->anim_parameters = g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
                                                     graphics_anim_parameter_free);
        g_hash_table_iter_init(&iter, part->anim_parameters);
        while (g_hash_table_iter_next(&iter, &key, &value)) {
            GraphicsAnimParameter *parameter = value;
            GraphicsAnimParameter *cloned = g_new0(GraphicsAnimParameter, 1);
            cloned->name = g_strdup(parameter->name);
            cloned->kind = parameter->kind;
            cloned->number = parameter->number;
            cloned->flag = parameter->flag;
            g_hash_table_insert(copy->anim_parameters, g_strdup(key), cloned);
        }
    }
    return copy;
}

GraphicsPlacement *graphics_placement_new(const char *id)
{
    GraphicsPlacement *placement = g_new0(GraphicsPlacement, 1);
    placement->id = g_strdup(id != NULL ? id : "");
    placement->parent = g_strdup("");
    placement->enabled = TRUE;
    placement->tag = g_strdup("");
    placement->layer = 0;
    placement->persist = FALSE;
    placement->scene = g_strdup("");
    placement->base = TRUE;
    placement->pose = graphics_pose_identity();
    placement->parts = g_ptr_array_new_with_free_func(graphics_part_free);
    placement->children = g_ptr_array_new_with_free_func(graphics_placement_free);
    return placement;
}

void graphics_placement_free(gpointer data)
{
    GraphicsPlacement *placement = data;
    if (placement == NULL) return;
    g_free(placement->id);
    g_free(placement->parent);
    g_free(placement->tag);
    g_free(placement->scene);
    if (placement->parts != NULL) g_ptr_array_free(placement->parts, TRUE);
    if (placement->children != NULL) g_ptr_array_free(placement->children, TRUE);
    g_free(placement);
}

char *graphics_color_normalize(const char *text, const char **error)
{
    size_t length;
    size_t index;
    if (text == NULL || text[0] != '#') {
        *error = "color must be #RRGGBB or #RRGGBBAA.";
        return NULL;
    }
    length = strlen(text);
    if (length != 7 && length != 9) {
        *error = "color must be #RRGGBB or #RRGGBBAA.";
        return NULL;
    }
    for (index = 1; index < length; index++) {
        if (!g_ascii_isxdigit(text[index])) {
            *error = "color must be #RRGGBB or #RRGGBBAA.";
            return NULL;
        }
    }
    return g_ascii_strdown(text, -1);
}

static void node_free(gpointer data)
{
    WorldNode *node = data;
    if (node == NULL) return;
    g_free(node->id);
    g_free(node->parent_id);
    g_free(node->tag);
    g_free(node->scene);
    if (node->parts != NULL) g_ptr_array_free(node->parts, TRUE);
    g_free(node);
}

static void timer_free(gpointer data)
{
    WorldTimer *timer = data;
    if (timer == NULL) return;
    g_free(timer->source);
    g_free(timer);
}

static void call_free(gpointer data)
{
    WorldCall *call = data;
    if (call == NULL) return;
    g_free(call->source);
    g_free(call->type);
    g_free(call->target_id);
    g_free(call->fields_json);
    g_free(call->extra_json);
    g_free(call);
}

static void grab_free(gpointer data)
{
    PointerGrab *grab = data;
    if (grab == NULL) return;
    g_free(grab->node_id);
    g_free(grab);
}

GraphicsWorld *graphics_world_new(const char *view_id)
{
    GraphicsWorld *world = g_new0(GraphicsWorld, 1);
    world->view_id = g_strdup(view_id != NULL ? view_id : "");
    world->nodes = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, node_free);
    world->order = g_ptr_array_new();
    world->calls = g_queue_new();
    world->timers = g_ptr_array_new_with_free_func(timer_free);
    world->time_scale = 1.0;
    world->fixed_step = 0.02;
    world->override.y = 1.2;
    world->override.z = 3.4;
    world->override.fov = 45.0;
    world->override.size = 5.0;
    world->sprites = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    world->clips = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, graphics_clip_free);
    world->grabs = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, grab_free);
    return world;
}

void graphics_world_free(GraphicsWorld *world)
{
    if (world == NULL) return;
    g_hash_table_destroy(world->nodes);
    g_ptr_array_free(world->order, TRUE);
    g_queue_free_full(world->calls, call_free);
    if (world->timers != NULL) g_ptr_array_free(world->timers, TRUE);
    g_free(world->view_id);
    g_free(world->error);
    if (world->sprites != NULL) g_hash_table_destroy(world->sprites);
    if (world->clips != NULL) g_hash_table_destroy(world->clips);
    if (world->grabs != NULL) g_hash_table_destroy(world->grabs);
    g_free(world);
}

static WorldNode *lookup_node(GraphicsWorld *world, const char *id)
{
    if (world == NULL || id == NULL) return NULL;
    return g_hash_table_lookup(world->nodes, id);
}

static const char *require_node(GraphicsWorld *world, const char *id, const char *label,
                                WorldNode **out)
{
    WorldNode *node;
    *out = NULL;
    if (id == NULL || id[0] == '\0') {
        return failf(world, "%s requires a graphics object id.", label);
    }
    node = lookup_node(world, id);
    if (node == NULL || node->removing) {
        return failf(world, "No graphics object with id '%s'.", id);
    }
    *out = node;
    return NULL;
}

static gboolean part_is_mesh(const GraphicsPart *part)
{
    return part != NULL && part->kind == GRAPHICS_PART_MESH;
}

static gboolean node_has_mesh(const WorldNode *node)
{
    guint index;
    if (node == NULL || node->parts == NULL) return FALSE;
    for (index = 0; index < node->parts->len; index++) {
        if (part_is_mesh(g_ptr_array_index(node->parts, index))) return TRUE;
    }
    return FALSE;
}

static gboolean is_space3d(GraphicsWorld *world, const WorldNode *node)
{
    const WorldNode *current = node;
    int guard = 0;
    while (current != NULL && guard++ < 10000) {
        if (node_has_mesh(current)) return TRUE;
        if (current->parent_id == NULL || current->parent_id[0] == '\0') return FALSE;
        current = lookup_node(world, current->parent_id);
    }
    return FALSE;
}

static const char *inverse_rotate2(double x, double y, double degrees, double *out_x, double *out_y)
{
    double angle = degrees * G_PI / 180.0;
    double c = cos(angle);
    double s = sin(angle);
    double det = c * c - s * s;
    if (det < 1e-12 && det > -1e-12) return "keepWorld cannot undo that parent rotation.";
    *out_x = (c * x - s * y) / det;
    *out_y = (-s * x + c * y) / det;
    return NULL;
}

static void inverse_euler(double x, double y, double z, double rx, double ry, double rz,
                          double *out_x, double *out_y, double *out_z)
{
    if (rx != 0.0) {
        double angle = -rx * G_PI / 180.0;
        double c = cos(angle);
        double s = sin(angle);
        double next_y = y * c - z * s;
        double next_z = y * s + z * c;
        y = next_y;
        z = next_z;
    }
    if (ry != 0.0) {
        double angle = -ry * G_PI / 180.0;
        double c = cos(angle);
        double s = sin(angle);
        double next_x = x * c + z * s;
        double next_z = -x * s + z * c;
        x = next_x;
        z = next_z;
    }
    if (rz != 0.0) {
        double angle = -rz * G_PI / 180.0;
        double c = cos(angle);
        double s = sin(angle);
        double next_x = x * c - y * s;
        double next_y = x * s + y * c;
        x = next_x;
        y = next_y;
    }
    *out_x = x;
    *out_y = y;
    *out_z = z;
}

static const char *apply_kept_pose(GraphicsWorld *world, WorldNode *node, const GraphicsPose *held)
{
    WorldNode *parent;
    GraphicsPose parent_pose;
    GraphicsPose local;
    double undone_x;
    double undone_y;
    double undone_z;
    const char *error;
    if (node->parent_id == NULL || node->parent_id[0] == '\0') {
        node->pose = *held;
        return NULL;
    }
    parent = lookup_node(world, node->parent_id);
    if (parent == NULL) {
        node->pose = *held;
        return NULL;
    }
    parent_pose = world_pose(world, parent);
    local.scale_x = held->scale_x / parent_pose.scale_x;
    local.scale_y = held->scale_y / parent_pose.scale_y;
    local.scale_z = held->scale_z / parent_pose.scale_z;
    if (!(local.scale_x > 0.0)) return "scaleX must be greater than 0.";
    if (!(local.scale_y > 0.0)) return "scaleY must be greater than 0.";
    if (!(local.scale_z > 0.0)) return "scaleZ must be greater than 0.";
    if (is_space3d(world, parent)) {
        inverse_euler(held->x - parent_pose.x, held->y - parent_pose.y, held->z - parent_pose.z,
                      parent_pose.rotation_x, parent_pose.rotation_y, parent_pose.rotation_z,
                      &undone_x, &undone_y, &undone_z);
    } else {
        error = inverse_rotate2(held->x - parent_pose.x, held->y - parent_pose.y, parent_pose.rotation,
                                &undone_x, &undone_y);
        if (error != NULL) return error;
        undone_z = held->z - parent_pose.z;
    }
    local.x = undone_x / parent_pose.scale_x;
    local.y = undone_y / parent_pose.scale_y;
    local.z = undone_z / parent_pose.scale_z;
    local.rotation = held->rotation - parent_pose.rotation;
    local.rotation_x = held->rotation_x - parent_pose.rotation_x;
    local.rotation_y = held->rotation_y - parent_pose.rotation_y;
    local.rotation_z = held->rotation_z - parent_pose.rotation_z;
    node->pose = local;
    return NULL;
}

static void rotate2(double x, double y, double degrees, double *out_x, double *out_y)
{
    double angle = degrees * G_PI / 180.0;
    double c = cos(angle);
    double s = sin(angle);
    *out_x = x * c + y * s;
    *out_y = x * s + y * c;
}

static void rotate_euler(double x, double y, double z, double rx, double ry, double rz,
                         double *out_x, double *out_y, double *out_z)
{
    if (rz != 0.0) {
        double angle = rz * G_PI / 180.0;
        double c = cos(angle);
        double s = sin(angle);
        double next_x = x * c - y * s;
        double next_y = x * s + y * c;
        x = next_x;
        y = next_y;
    }
    if (ry != 0.0) {
        double angle = ry * G_PI / 180.0;
        double c = cos(angle);
        double s = sin(angle);
        double next_x = x * c + z * s;
        double next_z = -x * s + z * c;
        x = next_x;
        z = next_z;
    }
    if (rx != 0.0) {
        double angle = rx * G_PI / 180.0;
        double c = cos(angle);
        double s = sin(angle);
        double next_y = y * c - z * s;
        double next_z = y * s + z * c;
        y = next_y;
        z = next_z;
    }
    *out_x = x;
    *out_y = y;
    *out_z = z;
}

static GraphicsPose world_pose(GraphicsWorld *world, const WorldNode *node)
{
    GraphicsPose local;
    WorldNode *parent;
    GraphicsPose pose;
    double scaled_x;
    double scaled_y;
    double scaled_z;
    double turned_x;
    double turned_y;
    double turned_z;
    if (node == NULL) return graphics_pose_identity();
    local = node->pose;
    if (node->parent_id == NULL || node->parent_id[0] == '\0') return local;
    parent = lookup_node(world, node->parent_id);
    if (parent == NULL) return local;
    pose = world_pose(world, parent);
    scaled_x = local.x * pose.scale_x;
    scaled_y = local.y * pose.scale_y;
    scaled_z = local.z * pose.scale_z;
    if (is_space3d(world, parent)) {
        rotate_euler(scaled_x, scaled_y, scaled_z,
                     pose.rotation_x, pose.rotation_y, pose.rotation_z,
                     &turned_x, &turned_y, &turned_z);
    } else {
        rotate2(scaled_x, scaled_y, pose.rotation, &turned_x, &turned_y);
        turned_z = scaled_z;
    }
    pose.x += turned_x;
    pose.y += turned_y;
    pose.z += turned_z;
    pose.rotation += local.rotation;
    pose.rotation_x += local.rotation_x;
    pose.rotation_y += local.rotation_y;
    pose.rotation_z += local.rotation_z;
    pose.scale_x *= local.scale_x;
    pose.scale_y *= local.scale_y;
    pose.scale_z *= local.scale_z;
    return pose;
}

static GPtrArray *descendant_ids(GraphicsWorld *world, const char *id)
{
    GPtrArray *found = g_ptr_array_new();
    guint index;
    for (index = 0; index < world->order->len; index++) {
        const char *candidate = g_ptr_array_index(world->order, index);
        WorldNode *node = lookup_node(world, candidate);
        int guard = 0;
        while (node != NULL && node->parent_id != NULL && node->parent_id[0] != '\0' &&
               guard++ < 10000) {
            if (g_str_equal(node->parent_id, id)) {
                g_ptr_array_add(found, (gpointer) candidate);
                break;
            }
            node = lookup_node(world, node->parent_id);
        }
    }
    return found;
}

static gboolean is_descendant(GraphicsWorld *world, const char *ancestor, const char *id)
{
    GPtrArray *found = descendant_ids(world, ancestor);
    guint index;
    gboolean match = FALSE;
    for (index = 0; index < found->len; index++) {
        if (g_str_equal(g_ptr_array_index(found, index), id)) {
            match = TRUE;
            break;
        }
    }
    g_ptr_array_free(found, TRUE);
    return match;
}

static void insert_order(GraphicsWorld *world, const char *id, const char *parent_id)
{
    GPtrArray *descendants;
    const char *after;
    guint index;
    if (parent_id == NULL || parent_id[0] == '\0') {
        g_ptr_array_add(world->order, (gpointer) id);
        return;
    }
    descendants = descendant_ids(world, parent_id);
    after = descendants->len > 0
        ? g_ptr_array_index(descendants, descendants->len - 1)
        : parent_id;
    for (index = 0; index < world->order->len; index++) {
        const char *candidate = g_ptr_array_index(world->order, index);
        if (candidate == after || g_str_equal(candidate, after)) break;
    }
    if (index >= world->order->len) g_ptr_array_add(world->order, (gpointer) id);
    else g_ptr_array_insert(world->order, index + 1, (gpointer) id);
    g_ptr_array_free(descendants, TRUE);
}

static void order_remove(GraphicsWorld *world, GHashTable *ids)
{
    guint index = 0;
    while (index < world->order->len) {
        const char *id = g_ptr_array_index(world->order, index);
        if (g_hash_table_contains(ids, id)) g_ptr_array_remove_index(world->order, index);
        else index++;
    }
}

static const char *check_parent(GraphicsWorld *world, const char *node_id, const char *parent_id)
{
    WorldNode *parent;
    if (parent_id == NULL || parent_id[0] == '\0') return NULL;
    parent = lookup_node(world, parent_id);
    if (parent == NULL || parent->removing) {
        return failf(world, "No graphics object with id '%s'.", parent_id);
    }
    if (node_id != NULL && g_str_equal(parent->id, node_id)) {
        return "A graphics object cannot parent itself.";
    }
    if (node_id != NULL && is_descendant(world, node_id, parent->id)) {
        return "A graphics object cannot parent one of its descendants.";
    }
    return NULL;
}

static char *script_source(const GraphicsPart *part, const char *type)
{
    if (part == NULL || part->kind != GRAPHICS_PART_SCRIPT || type == NULL) return NULL;
    if (g_str_equal(type, "awake")) return part->awake;
    if (g_str_equal(type, "start")) return part->start;
    if (g_str_equal(type, "update")) return part->update;
    if (g_str_equal(type, "fixedUpdate")) return part->fixed_update;
    if (g_str_equal(type, "lateUpdate")) return part->late_update;
    if (g_str_equal(type, "onEnable")) return part->on_enable;
    if (g_str_equal(type, "onDisable")) return part->on_disable;
    if (g_str_equal(type, "onDestroy")) return part->on_destroy;
    if (part->actions != NULL) {
        guint index;
        for (index = 0; index < part->actions->len; index++) {
            GraphicsScriptAction *action = g_ptr_array_index(part->actions, index);
            if (action->name != NULL && g_str_equal(action->name, type)) return action->source;
        }
    }
    return NULL;
}

static double event_dt(const GraphicsWorld *world, const char *type)
{
    if (type != NULL && g_str_equal(type, "fixedUpdate")) {
        return world->fixed_step * world->time_scale;
    }
    if (type != NULL && (g_str_equal(type, "update") || g_str_equal(type, "lateUpdate"))) {
        return world->frame_dt;
    }
    return 0.0;
}

static char *script_fields_json(const GraphicsPart *part)
{
    if (part == NULL) return NULL;
    return graphics_fields_json(part->fields);
}

static void queue_call(GraphicsWorld *world, const char *source, gboolean drops,
                       const char *type, const char *target_id, const char *fields_json)
{
    WorldCall *call = g_new0(WorldCall, 1);
    call->source = g_strdup(source != NULL ? source : "");
    call->drops = drops;
    call->type = g_strdup(type != NULL ? type : "");
    call->target_id = g_strdup(target_id != NULL ? target_id : "");
    call->time = world->time;
    call->dt = event_dt(world, type);
    if (fields_json != NULL && fields_json[0] != '\0') call->fields_json = g_strdup(fields_json);
    g_queue_push_tail(world->calls, call);
}

static gboolean node_active(GraphicsWorld *world, const WorldNode *node)
{
    const WorldNode *current = node;
    while (current != NULL) {
        if (!current->enabled) return FALSE;
        if (current->parent_id == NULL || current->parent_id[0] == '\0') return TRUE;
        current = lookup_node(world, current->parent_id);
    }
    return TRUE;
}

static int script_slot_compare(gconstpointer left_data, gconstpointer right_data, gpointer user)
{
    const guint *left = left_data;
    const guint *right = right_data;
    GPtrArray *parts = user;
    GraphicsPart *first = g_ptr_array_index(parts, *left);
    GraphicsPart *second = g_ptr_array_index(parts, *right);
    if (first->order < second->order) return -1;
    if (first->order > second->order) return 1;
    if (*left < *right) return -1;
    if (*left > *right) return 1;
    return 0;
}

static GArray *ordered_script_indexes(WorldNode *node)
{
    GArray *slots = g_array_new(FALSE, FALSE, sizeof(guint));
    guint index;
    if (node == NULL || node->parts == NULL) return slots;
    for (index = 0; index < node->parts->len; index++) {
        GraphicsPart *part = g_ptr_array_index(node->parts, index);
        if (part->kind == GRAPHICS_PART_SCRIPT) g_array_append_val(slots, index);
    }
    g_sort_array(slots->data, (gssize) slots->len, sizeof(guint), script_slot_compare, node->parts);
    return slots;
}

static void queue_scripts(GraphicsWorld *world, WorldNode *node, const char *type)
{
    GArray *slots;
    guint index;
    if (node == NULL || node->parts == NULL || type == NULL) return;
    slots = ordered_script_indexes(node);
    for (index = 0; index < slots->len; index++) {
        guint part_index = g_array_index(slots, guint, index);
        GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
        char *source;
        char *fields;
        if (!part->enabled) continue;
        if (g_str_equal(type, "start") && part->started) continue;
        if ((g_str_equal(type, "update") || g_str_equal(type, "lateUpdate") ||
             g_str_equal(type, "fixedUpdate")) && !part->started) continue;
        source = script_source(part, type);
        if (source == NULL) continue;
        fields = script_fields_json(part);
        queue_call(world, source, FALSE, type, node->id, fields);
        g_free(fields);
    }
    g_array_free(slots, TRUE);
}

static void collect_subtree(GraphicsWorld *world, const char *id, GPtrArray *ids)
{
    guint index;
    g_ptr_array_add(ids, (gpointer) id);
    for (index = 0; index < world->order->len; index++) {
        const char *candidate = g_ptr_array_index(world->order, index);
        WorldNode *child = lookup_node(world, candidate);
        if (child != NULL && !child->removing && child->parent_id != NULL &&
            g_str_equal(child->parent_id, id)) {
            collect_subtree(world, candidate, ids);
        }
    }
}

static const char *attach(GraphicsWorld *world, const GraphicsPlacement *spec, const char *parent_override)
{
    const char *parent_id;
    WorldNode *node;
    const char *error;
    guint index;
    if (spec == NULL || spec->id == NULL || spec->id[0] == '\0') {
        return "A graphics object requires a non-empty id.";
    }
    if (g_hash_table_contains(world->nodes, spec->id)) {
        return failf(world, "A graphics object with id '%s' already exists.", spec->id);
    }
    parent_id = parent_override != NULL ? parent_override : (spec->parent != NULL ? spec->parent : "");
    node = g_new0(WorldNode, 1);
    node->id = g_strdup(spec->id);
    node->parent_id = g_strdup("");
    node->enabled = spec->enabled;
    node->tag = g_strdup(spec->tag != NULL ? spec->tag : "");
    node->layer = spec->layer;
    node->pose = spec->pose;
    if (!isfinite(node->pose.scale_x) || !isfinite(node->pose.scale_y) || !isfinite(node->pose.scale_z) ||
        !(node->pose.scale_x > 0.0) || !(node->pose.scale_y > 0.0) || !(node->pose.scale_z > 0.0)) {
        gboolean finite_x = isfinite(spec->pose.scale_x);
        gboolean finite_y = isfinite(spec->pose.scale_y);
        gboolean finite_z = isfinite(spec->pose.scale_z);
        g_free(node->id);
        g_free(node->parent_id);
        g_free(node);
        if (!finite_x) return "scaleX must be a finite number.";
        if (!(spec->pose.scale_x > 0.0)) return "scaleX must be greater than 0.";
        if (!finite_y) return "scaleY must be a finite number.";
        if (!(spec->pose.scale_y > 0.0)) return "scaleY must be greater than 0.";
        if (!finite_z) return "scaleZ must be a finite number.";
        return "scaleZ must be greater than 0.";
    }
    node->persist = spec->persist;
    node->base = spec->base;
    node->scene = g_strdup(spec->scene != NULL ? spec->scene : "");
    node->parts = g_ptr_array_new_with_free_func(graphics_part_free);
    if (spec->parts != NULL) {
        for (index = 0; index < spec->parts->len; index++) {
            g_ptr_array_add(node->parts, part_copy(g_ptr_array_index(spec->parts, index)));
        }
    }
    g_hash_table_insert(world->nodes, node->id, node);
    error = check_parent(world, node->id, parent_id);
    if (error != NULL) {
        g_hash_table_remove(world->nodes, node->id);
        return error;
    }
    g_free(node->parent_id);
    node->parent_id = g_strdup(parent_id != NULL ? parent_id : "");
    insert_order(world, node->id, node->parent_id);
    queue_scripts(world, node, "awake");
    if (node_active(world, node)) queue_scripts(world, node, "onEnable");
    if (spec->children != NULL) {
        for (index = 0; index < spec->children->len; index++) {
            error = attach(world, g_ptr_array_index(spec->children, index), node->id);
            if (error != NULL) return error;
        }
    }
    return NULL;
}

const char *graphics_world_place(GraphicsWorld *world, const GraphicsPlacement *placement)
{
    if (world == NULL) return "Graphics is unavailable.";
    return attach(world, placement, NULL);
}

char *graphics_world_unique_id(GraphicsWorld *world)
{
    char *id = NULL;
    do {
        g_free(id);
        world->serial += 1;
        id = g_strdup_printf("node-%d", world->serial);
    } while (g_hash_table_contains(world->nodes, id));
    return id;
}

static gboolean sprite_key(const char *name)
{
    return g_str_equal(name, "width") || g_str_equal(name, "height") ||
        g_str_equal(name, "anchorX") || g_str_equal(name, "anchorY") ||
        g_str_equal(name, "circle") || g_str_equal(name, "color") ||
        g_str_equal(name, "image") || g_str_equal(name, "frame") ||
        g_str_equal(name, "space") || g_str_equal(name, "flipX") ||
        g_str_equal(name, "flipY") || g_str_equal(name, "tile") ||
        g_str_equal(name, "sortingLayer") || g_str_equal(name, "order");
}

static gboolean mesh_key(const char *name)
{
    return g_str_equal(name, "shape") || g_str_equal(name, "width") ||
        g_str_equal(name, "height") || g_str_equal(name, "depth") ||
        g_str_equal(name, "color");
}

static const char *look_target_name(const char *name)
{
    gboolean sprite = sprite_key(name);
    gboolean mesh = mesh_key(name);
    if (sprite && mesh) return "sprite or mesh";
    if (sprite) return "sprite";
    return "mesh";
}

static GraphicsPart *first_part(GPtrArray *parts, int kind)
{
    guint index;
    if (parts == NULL) return NULL;
    for (index = 0; index < parts->len; index++) {
        GraphicsPart *part = g_ptr_array_index(parts, index);
        if (part->kind == kind) return part;
    }
    return NULL;
}

static const char *positive_message(const char *name)
{
    if (g_str_equal(name, "width")) return "width must be greater than 0.";
    if (g_str_equal(name, "height")) return "height must be greater than 0.";
    if (g_str_equal(name, "depth")) return "depth must be greater than 0.";
    if (g_str_equal(name, "scaleX")) return "scaleX must be greater than 0.";
    if (g_str_equal(name, "scaleY")) return "scaleY must be greater than 0.";
    if (g_str_equal(name, "scaleZ")) return "scaleZ must be greater than 0.";
    return "value must be greater than 0.";
}

static const char *set_parent(GraphicsWorld *world, WorldNode *node, const char *next)
{
    GPtrArray *moving;
    GHashTable *moving_set;
    const char *error;
    guint index;
    const char *parent = next != NULL ? next : "";
    if (g_str_equal(node->parent_id, parent)) return NULL;
    error = check_parent(world, node->id, parent);
    if (error != NULL) return error;
    moving = g_ptr_array_new();
    g_ptr_array_add(moving, node->id);
    {
        GPtrArray *descendants = descendant_ids(world, node->id);
        for (index = 0; index < descendants->len; index++) {
            g_ptr_array_add(moving, g_ptr_array_index(descendants, index));
        }
        g_ptr_array_free(descendants, TRUE);
    }
    moving_set = g_hash_table_new(g_str_hash, g_str_equal);
    for (index = 0; index < moving->len; index++) {
        g_hash_table_add(moving_set, g_ptr_array_index(moving, index));
    }
    order_remove(world, moving_set);
    g_hash_table_destroy(moving_set);
    g_free(node->parent_id);
    node->parent_id = g_strdup(parent);
    for (index = 0; index < moving->len; index++) {
        const char *id = g_ptr_array_index(moving, index);
        WorldNode *item = lookup_node(world, id);
        if (item != NULL) insert_order(world, item->id, item->parent_id);
    }
    g_ptr_array_free(moving, TRUE);
    return NULL;
}

static const char *apply_pose_value(GraphicsWorld *world, WorldNode *node, const char *name,
                                    double value)
{
    if (!isfinite(value)) return failf(world, "%s must be a finite number.", name);
    if (g_str_equal(name, "scaleX") || g_str_equal(name, "scaleY") || g_str_equal(name, "scaleZ")) {
        if (!(value > 0.0)) return positive_message(name);
    }
    if (g_str_equal(name, "x")) node->pose.x = value;
    else if (g_str_equal(name, "y")) node->pose.y = value;
    else if (g_str_equal(name, "z")) node->pose.z = value;
    else if (g_str_equal(name, "rotation")) node->pose.rotation = value;
    else if (g_str_equal(name, "rotationX")) node->pose.rotation_x = value;
    else if (g_str_equal(name, "rotationY")) node->pose.rotation_y = value;
    else if (g_str_equal(name, "rotationZ")) node->pose.rotation_z = value;
    else if (g_str_equal(name, "scaleX")) node->pose.scale_x = value;
    else if (g_str_equal(name, "scaleY")) node->pose.scale_y = value;
    else if (g_str_equal(name, "scaleZ")) node->pose.scale_z = value;
    return NULL;
}

static const char *finite_number(GraphicsWorld *world, double value, const char *name)
{
    if (!isfinite(value)) return failf(world, "%s must be a finite number.", name);
    return NULL;
}

const char *graphics_world_apply_look(GraphicsWorld *world, GPtrArray *parts,
                                      const GraphicsChanges *changes, gboolean strict)
{
    GraphicsPart *sprite;
    GraphicsPart *mesh;
    char *color = NULL;
    const char *error = NULL;
    static const struct {
        unsigned bit;
        const char *name;
    } fields[] = {
        { GRAPHICS_LOOK_WIDTH, "width" },
        { GRAPHICS_LOOK_HEIGHT, "height" },
        { GRAPHICS_LOOK_DEPTH, "depth" },
        { GRAPHICS_LOOK_ANCHOR_X, "anchorX" },
        { GRAPHICS_LOOK_ANCHOR_Y, "anchorY" },
        { GRAPHICS_LOOK_COLOR, "color" },
        { GRAPHICS_LOOK_CIRCLE, "circle" },
        { GRAPHICS_LOOK_IMAGE, "image" },
        { GRAPHICS_LOOK_SHAPE, "shape" },
        { GRAPHICS_LOOK_SORTING_LAYER, "sortingLayer" },
        { GRAPHICS_LOOK_ORDER, "order" },
        { GRAPHICS_LOOK_FRAME, "frame" },
        { GRAPHICS_LOOK_SPACE, "space" },
        { GRAPHICS_LOOK_FLIP_X, "flipX" },
        { GRAPHICS_LOOK_FLIP_Y, "flipY" },
        { GRAPHICS_LOOK_TILE, "tile" }
    };
    guint index;
    if (world == NULL || changes == NULL) return "Graphics is unavailable.";
    sprite = first_part(parts, GRAPHICS_PART_SPRITE);
    mesh = first_part(parts, GRAPHICS_PART_MESH);
    if (changes->look_mask & GRAPHICS_LOOK_WIDTH) {
        error = finite_number(world, changes->width, "width");
        if (error == NULL && !(changes->width > 0.0)) error = positive_message("width");
        if (error != NULL) return error;
    }
    if (changes->look_mask & GRAPHICS_LOOK_HEIGHT) {
        error = finite_number(world, changes->height, "height");
        if (error == NULL && !(changes->height > 0.0)) error = positive_message("height");
        if (error != NULL) return error;
    }
    if (changes->look_mask & GRAPHICS_LOOK_DEPTH) {
        error = finite_number(world, changes->depth, "depth");
        if (error == NULL && !(changes->depth > 0.0)) error = positive_message("depth");
        if (error != NULL) return error;
    }
    if (changes->look_mask & GRAPHICS_LOOK_ANCHOR_X) {
        error = finite_number(world, changes->anchor_x, "anchorX");
        if (error != NULL) return error;
    }
    if (changes->look_mask & GRAPHICS_LOOK_ANCHOR_Y) {
        error = finite_number(world, changes->anchor_y, "anchorY");
        if (error != NULL) return error;
    }
    if (changes->look_mask & GRAPHICS_LOOK_COLOR) {
        color = graphics_color_normalize(changes->color, &error);
        if (color == NULL) return error;
    }
    if (changes->look_mask & GRAPHICS_LOOK_SHAPE) {
        if (changes->shape == NULL) {
            g_free(color);
            return "shape must be a string.";
        }
        if (!shape_known(changes->shape)) {
            g_free(color);
            return "shape must be box, sphere, plane, quad, capsule, or cylinder.";
        }
    }
    for (index = 0; index < G_N_ELEMENTS(fields); index++) {
        gboolean sprite_field;
        gboolean mesh_field;
        if ((changes->look_mask & fields[index].bit) == 0) continue;
        sprite_field = sprite != NULL && sprite_key(fields[index].name);
        mesh_field = mesh != NULL && mesh_key(fields[index].name);
        if (!sprite_field && !mesh_field) {
            if (!strict) continue;
            g_free(color);
            return failf(world, "Component has no %s to receive '%s'.",
                         look_target_name(fields[index].name), fields[index].name);
        }
    }
    if (changes->look_mask & GRAPHICS_LOOK_WIDTH) {
        if (sprite != NULL) sprite->width = changes->width;
        if (mesh != NULL) mesh->width = changes->width;
    }
    if (changes->look_mask & GRAPHICS_LOOK_HEIGHT) {
        if (sprite != NULL) sprite->height = changes->height;
        if (mesh != NULL) mesh->height = changes->height;
    }
    if ((changes->look_mask & GRAPHICS_LOOK_DEPTH) && mesh != NULL) mesh->depth = changes->depth;
    if ((changes->look_mask & GRAPHICS_LOOK_ANCHOR_X) && sprite != NULL) sprite->anchor_x = changes->anchor_x;
    if ((changes->look_mask & GRAPHICS_LOOK_ANCHOR_Y) && sprite != NULL) sprite->anchor_y = changes->anchor_y;
    if ((changes->look_mask & GRAPHICS_LOOK_CIRCLE) && sprite != NULL) sprite->circle = changes->circle;
    if ((changes->look_mask & GRAPHICS_LOOK_COLOR) && color != NULL) {
        if (sprite != NULL) {
            g_free(sprite->color);
            sprite->color = g_strdup(color);
        }
        if (mesh != NULL) {
            g_free(mesh->color);
            mesh->color = g_strdup(color);
        }
    }
    if ((changes->look_mask & GRAPHICS_LOOK_IMAGE) && sprite != NULL) {
        g_free(sprite->image);
        sprite->image = g_strdup(changes->image != NULL ? changes->image : "");
    }
    if ((changes->look_mask & GRAPHICS_LOOK_SORTING_LAYER) && sprite != NULL) {
        sprite->sorting_layer = changes->sorting_layer;
    }
    if ((changes->look_mask & GRAPHICS_LOOK_ORDER) && sprite != NULL) sprite->order = changes->draw_order;
    if ((changes->look_mask & GRAPHICS_LOOK_SHAPE) && mesh != NULL) {
        g_free(mesh->shape);
        mesh->shape = g_strdup(changes->shape);
    }
    if ((changes->look_mask & GRAPHICS_LOOK_FRAME) && sprite != NULL) {
        g_free(sprite->frame);
        sprite->frame = g_strdup(changes->frame != NULL ? changes->frame : "");
    }
    if ((changes->look_mask & GRAPHICS_LOOK_SPACE) && sprite != NULL) {
        g_free(sprite->space_name);
        sprite->space_name = g_strdup(changes->space_name != NULL ? changes->space_name : "screen");
    }
    if ((changes->look_mask & GRAPHICS_LOOK_FLIP_X) && sprite != NULL) sprite->flip_x = changes->flip_x;
    if ((changes->look_mask & GRAPHICS_LOOK_FLIP_Y) && sprite != NULL) sprite->flip_y = changes->flip_y;
    if ((changes->look_mask & GRAPHICS_LOOK_TILE) && sprite != NULL) {
        sprite->tile = changes->tile;
        if (sprite->tile && sprite->has_slice) {
            g_free(color);
            return "sprite does not support tile and slice together.";
        }
    }
    g_free(color);
    return NULL;
}

const char *graphics_world_set(GraphicsWorld *world, const char *id, const GraphicsChanges *changes)
{
    WorldNode *node;
    const char *error;
    GraphicsPose held;
    gboolean keep;
    if (world == NULL || changes == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "set", &node);
    if (error != NULL) return error;
    keep = changes->keep_world;
    if (keep && !changes->has_parent) return "keepWorld requires parent.";
    if (keep) held = world_pose(world, node);
    if (changes->has_parent) {
        if (changes->parent == NULL) return "parent must be a string.";
        error = set_parent(world, node, changes->parent);
        if (error != NULL) return error;
    }
    if (keep) {
        error = apply_kept_pose(world, node, &held);
        if (error != NULL) return error;
    }
    if (changes->pose_mask & GRAPHICS_POSE_X) {
        error = apply_pose_value(world, node, "x", changes->pose.x);
        if (error != NULL) return error;
    }
    if (changes->pose_mask & GRAPHICS_POSE_Y) {
        error = apply_pose_value(world, node, "y", changes->pose.y);
        if (error != NULL) return error;
    }
    if (changes->pose_mask & GRAPHICS_POSE_Z) {
        error = apply_pose_value(world, node, "z", changes->pose.z);
        if (error != NULL) return error;
    }
    if (changes->pose_mask & GRAPHICS_POSE_ROTATION) {
        error = apply_pose_value(world, node, "rotation", changes->pose.rotation);
        if (error != NULL) return error;
    }
    if (changes->pose_mask & GRAPHICS_POSE_ROTATION_X) {
        error = apply_pose_value(world, node, "rotationX", changes->pose.rotation_x);
        if (error != NULL) return error;
    }
    if (changes->pose_mask & GRAPHICS_POSE_ROTATION_Y) {
        error = apply_pose_value(world, node, "rotationY", changes->pose.rotation_y);
        if (error != NULL) return error;
    }
    if (changes->pose_mask & GRAPHICS_POSE_ROTATION_Z) {
        error = apply_pose_value(world, node, "rotationZ", changes->pose.rotation_z);
        if (error != NULL) return error;
    }
    if (changes->pose_mask & GRAPHICS_POSE_SCALE_X) {
        error = apply_pose_value(world, node, "scaleX", changes->pose.scale_x);
        if (error != NULL) return error;
    }
    if (changes->pose_mask & GRAPHICS_POSE_SCALE_Y) {
        error = apply_pose_value(world, node, "scaleY", changes->pose.scale_y);
        if (error != NULL) return error;
    }
    if (changes->pose_mask & GRAPHICS_POSE_SCALE_Z) {
        error = apply_pose_value(world, node, "scaleZ", changes->pose.scale_z);
        if (error != NULL) return error;
    }
    if (changes->has_enabled && changes->enabled != node->enabled) {
        GPtrArray *ids = g_ptr_array_new();
        guint index;
        if (node->enabled && !changes->enabled) {
            GPtrArray *active_ids = g_ptr_array_new();
            collect_subtree(world, node->id, ids);
            for (index = 0; index < ids->len; index++) {
                WorldNode *current = lookup_node(world, g_ptr_array_index(ids, index));
                if (current != NULL && node_active(world, current)) {
                    g_ptr_array_add(active_ids, current);
                }
            }
            node->enabled = FALSE;
            for (index = 0; index < active_ids->len; index++) {
                queue_scripts(world, g_ptr_array_index(active_ids, index), "onDisable");
            }
            g_ptr_array_free(active_ids, TRUE);
        } else {
            node->enabled = TRUE;
            collect_subtree(world, node->id, ids);
            for (index = 0; index < ids->len; index++) {
                WorldNode *current = lookup_node(world, g_ptr_array_index(ids, index));
                if (current != NULL && node_active(world, current)) {
                    queue_scripts(world, current, "onEnable");
                }
            }
        }
        g_ptr_array_free(ids, TRUE);
    } else if (changes->has_enabled) {
        node->enabled = changes->enabled;
    }
    if (changes->has_tag) {
        g_free(node->tag);
        node->tag = g_strdup(changes->tag != NULL ? changes->tag : "");
    }
    if (changes->has_layer) node->layer = changes->layer;
    return graphics_world_apply_look(world, node->parts, changes, FALSE);
}

const char *graphics_world_set_component_enabled(GraphicsWorld *world, const char *id,
                                                 int index, gboolean enabled)
{
    WorldNode *node;
    const char *error;
    GraphicsPart *part;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "setComponentEnabled", &node);
    if (error != NULL) return error;
    if (index < 0 || node->parts == NULL || (guint) index >= node->parts->len) {
        return failf(world, "Component index %d is out of range.", index);
    }
    part = g_ptr_array_index(node->parts, index);
    {
        gboolean was = part->enabled;
        char *fields = NULL;
        part->enabled = enabled;
        if (was != enabled && part->kind == GRAPHICS_PART_SCRIPT && node_active(world, node)) {
            const char *source = NULL;
            const char *type = NULL;
            if (was && part->on_disable != NULL) {
                source = part->on_disable;
                type = "onDisable";
            } else if (!was && part->on_enable != NULL) {
                source = part->on_enable;
                type = "onEnable";
            }
            if (source != NULL) {
                fields = script_fields_json(part);
                queue_call(world, source, FALSE, type, node->id, fields);
                g_free(fields);
            }
        }
    }
    return NULL;
}

const char *graphics_world_add_component(GraphicsWorld *world, const char *id,
                                         const GraphicsPart *part, int *index)
{
    WorldNode *node;
    const char *error;
    GraphicsPart *copy;
    if (index != NULL) *index = -1;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "addComponent", &node);
    if (error != NULL) return error;
    if (part == NULL) return "A component must be an object.";
    if (node->parts == NULL) node->parts = g_ptr_array_new_with_free_func(graphics_part_free);
    copy = part_copy(part);
    copy->started = FALSE;
    g_ptr_array_add(node->parts, copy);
    if (index != NULL) *index = (int) node->parts->len - 1;
    if (copy->kind == GRAPHICS_PART_SCRIPT && copy->enabled && copy->awake != NULL) {
        char *fields = script_fields_json(copy);
        queue_call(world, copy->awake, FALSE, "awake", node->id, fields);
        g_free(fields);
    }
    if (copy->kind == GRAPHICS_PART_SCRIPT && copy->enabled && copy->on_enable != NULL &&
        node_active(world, node)) {
        char *fields = script_fields_json(copy);
        queue_call(world, copy->on_enable, FALSE, "onEnable", node->id, fields);
        g_free(fields);
    }
    return NULL;
}

const char *graphics_world_remove_component(GraphicsWorld *world, const char *id, int index)
{
    WorldNode *node;
    const char *error;
    GraphicsPart *part;
    char *disable_source = NULL;
    char *destroy = NULL;
    char *fields = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "removeComponent", &node);
    if (error != NULL) return error;
    if (node->parts == NULL || index < 0 || (guint) index >= node->parts->len) {
        return failf(world, "Component index %d is out of range.", index);
    }
    part = g_ptr_array_index(node->parts, index);
    if (part->kind == GRAPHICS_PART_SCRIPT && part->enabled) {
        fields = script_fields_json(part);
        if (node_active(world, node) && part->on_disable != NULL) disable_source = g_strdup(part->on_disable);
        if (part->on_destroy != NULL) destroy = g_strdup(part->on_destroy);
    }
    g_ptr_array_remove_index(node->parts, (guint) index);
    if (disable_source != NULL) queue_call(world, disable_source, FALSE, "onDisable", node->id, fields);
    if (destroy != NULL) queue_call(world, destroy, FALSE, "onDestroy", node->id, fields);
    g_free(disable_source);
    g_free(destroy);
    g_free(fields);
    return NULL;
}

const char *graphics_world_components(GraphicsWorld *world, const char *id, const char *type,
                                      GPtrArray **parts_out, GArray **indexes_out)
{
    WorldNode *node;
    const char *error;
    int kind = -1;
    GPtrArray *parts;
    GArray *indexes;
    guint index;
    if (parts_out != NULL) *parts_out = NULL;
    if (indexes_out != NULL) *indexes_out = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "components", &node);
    if (error != NULL) return error;
    if (type == NULL) return "components requires a string.";
    if (g_str_equal(type, "sprite")) kind = GRAPHICS_PART_SPRITE;
    else if (g_str_equal(type, "mesh")) kind = GRAPHICS_PART_MESH;
    else if (g_str_equal(type, "camera")) kind = GRAPHICS_PART_CAMERA;
    else if (g_str_equal(type, "script")) kind = GRAPHICS_PART_SCRIPT;
    else return failf(world, "Unknown component type '%s'.", type);
    parts = g_ptr_array_new_with_free_func(graphics_part_free);
    indexes = g_array_new(FALSE, FALSE, sizeof(int));
    if (node->parts != NULL) {
        for (index = 0; index < node->parts->len; index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, index);
            int stored = (int) index;
            if (part->kind != kind) continue;
            g_ptr_array_add(parts, part_copy(part));
            g_array_append_val(indexes, stored);
        }
    }
    if (parts_out != NULL) *parts_out = parts;
    else g_ptr_array_free(parts, TRUE);
    if (indexes_out != NULL) *indexes_out = indexes;
    else g_array_free(indexes, TRUE);
    return NULL;
}

static const char *script_at(GraphicsWorld *world, const char *id, int index, const char *label,
                             GraphicsPart **part_out)
{
    WorldNode *node;
    const char *error;
    GraphicsPart *part;
    *part_out = NULL;
    error = require_node(world, id, label, &node);
    if (error != NULL) return error;
    if (node->parts == NULL || index < 0 || (guint) index >= node->parts->len) {
        return failf(world, "Component index %d is out of range.", index);
    }
    part = g_ptr_array_index(node->parts, index);
    if (part->kind != GRAPHICS_PART_SCRIPT) return "component is not a script.";
    *part_out = part;
    return NULL;
}

static int find_field(GPtrArray *fields, const char *name)
{
    guint index;
    if (fields == NULL || name == NULL) return -1;
    for (index = 0; index < fields->len; index++) {
        GraphicsField *field = g_ptr_array_index(fields, index);
        if (field->name != NULL && g_str_equal(field->name, name)) return (int) index;
    }
    return -1;
}

const char *graphics_world_set_field(GraphicsWorld *world, const char *id, int index,
                                     const char *name, const GraphicsField *value)
{
    GraphicsPart *part;
    const char *error;
    int found;
    GraphicsField *next;
    if (world == NULL) return "Graphics is unavailable.";
    error = script_at(world, id, index, "setField", &part);
    if (error != NULL) return error;
    if (name == NULL || name[0] == '\0') return "script field name must be a non-empty string.";
    found = find_field(part->fields, name);
    if (found < 0) return failf(world, "script has no field '%s'.", name);
    if (value == NULL) {
        return failf(world, "script field '%s' must be a number, string, boolean, or an array of those.", name);
    }
    next = graphics_field_copy(value);
    g_free(next->name);
    next->name = g_strdup(name);
    graphics_field_free(g_ptr_array_index(part->fields, found));
    g_ptr_array_index(part->fields, found) = next;
    return NULL;
}

static void forget_node(GraphicsWorld *world, const char *id)
{
    WorldNode *node;
    GHashTableIter iter;
    gpointer value;
    guint index;
    if (id == NULL || !g_hash_table_contains(world->nodes, id)) return;
    node = lookup_node(world, id);
    for (index = 0; index < world->order->len;) {
        const char *candidate = g_ptr_array_index(world->order, index);
        if (g_str_equal(candidate, id)) g_ptr_array_remove_index(world->order, index);
        else index++;
    }
    g_hash_table_iter_init(&iter, world->nodes);
    while (g_hash_table_iter_next(&iter, NULL, &value)) {
        WorldNode *candidate = value;
        if (candidate != node && candidate->parent_id != NULL && g_str_equal(candidate->parent_id, id)) {
            g_free(candidate->parent_id);
            candidate->parent_id = g_strdup("");
        }
    }
    g_hash_table_remove(world->nodes, id);
}

static GPtrArray *postorder_ids(GraphicsWorld *world, const char *id)
{
    GPtrArray *children = g_ptr_array_new();
    GPtrArray *ids = g_ptr_array_new();
    guint index;
    for (index = 0; index < world->order->len; index++) {
        const char *candidate = g_ptr_array_index(world->order, index);
        WorldNode *node = lookup_node(world, candidate);
        if (node != NULL && node->parent_id != NULL && g_str_equal(node->parent_id, id)) {
            g_ptr_array_add(children, (gpointer) candidate);
        }
    }
    for (index = 0; index < children->len; index++) {
        GPtrArray *nested = postorder_ids(world, g_ptr_array_index(children, index));
        guint nested_index;
        for (nested_index = 0; nested_index < nested->len; nested_index++) {
            g_ptr_array_add(ids, g_ptr_array_index(nested, nested_index));
        }
        g_ptr_array_free(nested, TRUE);
    }
    g_ptr_array_add(ids, (gpointer) id);
    g_ptr_array_free(children, TRUE);
    return ids;
}

const char *graphics_world_remove(GraphicsWorld *world, const char *id)
{
    WorldNode *node;
    const char *error;
    GPtrArray *ids;
    guint index;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "remove", &node);
    if (error != NULL) return error;
    ids = postorder_ids(world, id);
    for (index = 0; index < ids->len; index++) {
        const char *item = g_ptr_array_index(ids, index);
        GPtrArray *sources = g_ptr_array_new_with_free_func(g_free);
        GPtrArray *field_json = g_ptr_array_new_with_free_func(g_free);
        GArray *slots;
        guint part_index;
        gboolean live;
        node = lookup_node(world, item);
        if (node == NULL || node->removing) {
            g_ptr_array_free(sources, TRUE);
            g_ptr_array_free(field_json, TRUE);
            continue;
        }
        live = node_active(world, node);
        node->removing = TRUE;
        slots = ordered_script_indexes(node);
        for (part_index = 0; part_index < slots->len; part_index++) {
            guint slot = g_array_index(slots, guint, part_index);
            GraphicsPart *part = g_ptr_array_index(node->parts, slot);
            char *fields;
            if (!part->enabled) continue;
            if (live && part->on_disable != NULL) {
                fields = script_fields_json(part);
                queue_call(world, part->on_disable, FALSE, "onDisable", node->id, fields);
                g_free(fields);
            }
            if (part->on_destroy != NULL) {
                g_ptr_array_add(sources, g_strdup(part->on_destroy));
                g_ptr_array_add(field_json, script_fields_json(part));
            }
        }
        g_array_free(slots, TRUE);
        if (sources->len == 0) {
            g_ptr_array_add(sources, g_strdup(""));
            g_ptr_array_add(field_json, NULL);
        }
        for (part_index = 0; part_index < sources->len; part_index++) {
            queue_call(world, g_ptr_array_index(sources, part_index),
                       part_index + 1 == sources->len, "onDestroy", node->id,
                       g_ptr_array_index(field_json, part_index));
        }
        g_ptr_array_free(sources, TRUE);
        g_ptr_array_free(field_json, TRUE);
    }
    g_ptr_array_free(ids, TRUE);
    return NULL;
}

static GraphicsVisual *visual_from(GraphicsWorld *world, WorldNode *node, GraphicsPart *part,
                                   int index, int count)
{
    GraphicsPose pose = world_pose(world, node);
    GraphicsVisual *visual = g_new0(GraphicsVisual, 1);
    visual->kind = part->kind;
    visual->id = count == 1 ? g_strdup(node->id) : g_strdup_printf("%s#%d", node->id, index);
    visual->x = pose.x;
    visual->y = pose.y;
    visual->z = pose.z;
    visual->rotation = pose.rotation;
    visual->rotation_x = pose.rotation_x;
    visual->rotation_y = pose.rotation_y;
    visual->rotation_z = pose.rotation_z;
    if (part->kind == GRAPHICS_PART_SPRITE) {
        visual->width = part->width * pose.scale_x;
        visual->height = part->height * pose.scale_y;
        visual->anchor_x = part->anchor_x;
        visual->anchor_y = part->anchor_y;
        visual->circle = part->circle;
        visual->color = g_strdup(part->color != NULL ? part->color : "#ffffff");
        visual->image = g_strdup(part->image != NULL ? part->image : "");
    } else {
        visual->shape = g_strdup(part->shape != NULL ? part->shape : "box");
        visual->width = part->width * pose.scale_x;
        visual->height = part->height * pose.scale_y;
        visual->depth = part->depth * pose.scale_z;
        visual->color = g_strdup(part->color != NULL ? part->color : "#ffffff");
    }
    visual->tag = g_strdup(node->tag != NULL ? node->tag : "");
    visual->layer = node->layer;
    return visual;
}

const char *graphics_world_visual(GraphicsWorld *world, const char *id, GraphicsVisual **visual)
{
    WorldNode *node;
    const char *error;
    guint index;
    *visual = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "get", &node);
    if (error != NULL) return error;
    for (index = 0; node->parts != NULL && index < node->parts->len; index++) {
        GraphicsPart *part = g_ptr_array_index(node->parts, index);
        if (part->kind == GRAPHICS_PART_SPRITE || part->kind == GRAPHICS_PART_MESH) {
            *visual = visual_from(world, node, part, 0, 1);
            return NULL;
        }
    }
    return failf(world, "Graphics object '%s' has no sprite or mesh.", id);
}

void graphics_visual_free(gpointer data)
{
    GraphicsVisual *visual = data;
    if (visual == NULL) return;
    g_free(visual->id);
    g_free(visual->color);
    g_free(visual->image);
    g_free(visual->shape);
    g_free(visual->tag);
    g_free(visual);
}

typedef struct {
    GraphicsVisual *visual;
    int layer;
    double order;
    int scene;
} SpriteDraw;

static int sprite_draw_compare(const void *left_data, const void *right_data, gpointer user)
{
    const SpriteDraw *left = left_data;
    const SpriteDraw *right = right_data;
    (void) user;
    if (left->layer != right->layer) return left->layer < right->layer ? -1 : 1;
    if (left->order != right->order) return left->order < right->order ? -1 : 1;
    if (left->scene != right->scene) return left->scene < right->scene ? -1 : 1;
    return 0;
}

GPtrArray *graphics_world_visuals(GraphicsWorld *world)
{
    GPtrArray *visuals = g_ptr_array_new_with_free_func(graphics_visual_free);
    GPtrArray *meshes = g_ptr_array_new();
    GArray *sprites = g_array_new(FALSE, FALSE, sizeof(SpriteDraw));
    guint index;
    int scene = 0;
    if (world == NULL) {
        g_ptr_array_free(meshes, TRUE);
        g_array_free(sprites, TRUE);
        return visuals;
    }
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        GPtrArray *pictures;
        guint picture;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        pictures = g_ptr_array_new();
        for (picture = 0; picture < node->parts->len; picture++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, picture);
            if (part->kind == GRAPHICS_PART_SPRITE || part->kind == GRAPHICS_PART_MESH) {
                g_ptr_array_add(pictures, part);
            }
        }
        for (picture = 0; picture < pictures->len; picture++) {
            GraphicsPart *part = g_ptr_array_index(pictures, picture);
            GraphicsVisual *visual;
            if (!part->enabled) continue;
            visual = visual_from(world, node, part, (int) picture, (int) pictures->len);
            if (part->kind == GRAPHICS_PART_SPRITE) {
                SpriteDraw draw;
                draw.visual = visual;
                draw.layer = part->sorting_layer;
                draw.order = part->order;
                draw.scene = scene;
                g_array_append_val(sprites, draw);
            } else {
                g_ptr_array_add(meshes, visual);
            }
            scene += 1;
        }
        g_ptr_array_free(pictures, TRUE);
    }
    if (sprites->len > 1) {
        g_sort_array(sprites->data, (gssize) sprites->len, sizeof(SpriteDraw), sprite_draw_compare, NULL);
    }
    for (index = 0; index < meshes->len; index++) {
        g_ptr_array_add(visuals, g_ptr_array_index(meshes, index));
    }
    for (index = 0; index < sprites->len; index++) {
        SpriteDraw *draw = &g_array_index(sprites, SpriteDraw, index);
        g_ptr_array_add(visuals, draw->visual);
    }
    g_ptr_array_free(meshes, TRUE);
    g_array_free(sprites, TRUE);
    return visuals;
}

const char *graphics_world_node(GraphicsWorld *world, const char *id, GraphicsNodeDetail **detail)
{
    WorldNode *node;
    const char *error;
    GraphicsNodeDetail *info;
    guint index;
    *detail = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "node", &node);
    if (error != NULL) return error;
    info = g_new0(GraphicsNodeDetail, 1);
    info->id = g_strdup(node->id);
    info->parent = g_strdup(node->parent_id != NULL ? node->parent_id : "");
    info->children = g_ptr_array_new_with_free_func(g_free);
    info->local = node->pose;
    info->world = world_pose(world, node);
    info->enabled = node->enabled;
    info->active = node_active(world, node);
    info->tag = g_strdup(node->tag != NULL ? node->tag : "");
    info->layer = node->layer;
    info->scene = g_strdup(node->scene != NULL ? node->scene : "");
    info->parts = g_ptr_array_new_with_free_func(graphics_part_free);
    for (index = 0; index < world->order->len; index++) {
        WorldNode *candidate = lookup_node(world, g_ptr_array_index(world->order, index));
        if (candidate == NULL || candidate->removing) continue;
        if (candidate->parent_id != NULL && g_str_equal(candidate->parent_id, node->id)) {
            g_ptr_array_add(info->children, g_strdup(candidate->id));
        }
    }
    if (node->parts != NULL) {
        for (index = 0; index < node->parts->len; index++) {
            g_ptr_array_add(info->parts, part_copy(g_ptr_array_index(node->parts, index)));
        }
    }
    *detail = info;
    return NULL;
}

void graphics_node_detail_free(GraphicsNodeDetail *detail)
{
    if (detail == NULL) return;
    g_free(detail->id);
    g_free(detail->parent);
    g_free(detail->tag);
    g_free(detail->scene);
    if (detail->children != NULL) g_ptr_array_free(detail->children, TRUE);
    if (detail->parts != NULL) g_ptr_array_free(detail->parts, TRUE);
    g_free(detail);
}

void graphics_world_set_pause(GraphicsWorld *world, gboolean paused)
{
    if (world != NULL) world->paused = paused;
}

const char *graphics_world_set_time_scale(GraphicsWorld *world, double scale)
{
    if (world == NULL) return "Graphics is unavailable.";
    if (!isfinite(scale)) return "timeScale must be a finite number.";
    if (scale < 0.0) return "timeScale must be a finite number of 0 or more.";
    world->time_scale = scale;
    return NULL;
}

const char *graphics_world_set_fixed_step(GraphicsWorld *world, double step)
{
    if (world == NULL) return "Graphics is unavailable.";
    if (!isfinite(step)) return "fixed step must be a finite number.";
    if (!(step > 0.0) || step > 0.1) return "fixed step must be greater than 0 and at most 0.1.";
    world->fixed_step = step;
    return NULL;
}

double graphics_world_alpha(const GraphicsWorld *world)
{
    return world != NULL ? world->alpha : 0.0;
}

const char *graphics_world_step_fixed(GraphicsWorld *world, GraphicsWorldInvoke invoke, gpointer data)
{
    double slice;
    double saved_time;
    double saved_dt;
    double base;
    int count = 0;
    const char *error;
    if (world == NULL) return "Graphics is unavailable.";
    if (world->paused || world->time_scale == 0.0) return NULL;
    slice = world->fixed_step * world->time_scale;
    if (!(slice > 0.0)) return NULL;
    world->accumulator += world->frame_dt;
    saved_time = world->time;
    saved_dt = world->frame_dt;
    base = saved_time - saved_dt;
    while (world->accumulator + 1e-12 >= slice && count < 4) {
        world->accumulator -= slice;
        if (world->accumulator < 1e-12) world->accumulator = 0.0;
        count += 1;
        world->time = base + (double) count * slice;
        error = graphics_world_queue_phase(world, "fixedUpdate");
        if (error != NULL) return error;
        error = graphics_world_drain(world, invoke, data);
        if (error != NULL) return error;
    }
    world->time = saved_time;
    world->frame_dt = saved_dt;
    world->alpha = world->accumulator / slice;
    return NULL;
}

double graphics_world_time(const GraphicsWorld *world)
{
    return world != NULL ? world->time : 0.0;
}

gboolean graphics_world_is_paused(const GraphicsWorld *world)
{
    return world != NULL && world->paused;
}

gboolean graphics_world_has_motion(const GraphicsWorld *world)
{
    guint index;
    if (world == NULL) return FALSE;
    if (world->timers != NULL && world->timers->len > 0) return TRUE;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node((GraphicsWorld *) world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            if (part->kind == GRAPHICS_PART_ANIMATOR && part->enabled) return TRUE;
            if (part->kind != GRAPHICS_PART_SCRIPT) continue;
            if (!part->started || part->update != NULL || part->late_update != NULL ||
                part->fixed_update != NULL) return TRUE;
        }
    }
    return FALSE;
}

const char *graphics_world_set_camera(GraphicsWorld *world, const GraphicsCamera *camera)
{
    if (world == NULL || camera == NULL) return "Graphics is unavailable.";
    if (!(camera->fov > 0.0 && camera->fov < 180.0)) {
        return "fov must be between 0 and 180 degrees.";
    }
    world->override = *camera;
    if (world->override.size <= 0.0) world->override.size = 5.0;
    world->has_override = TRUE;
    return NULL;
}

gboolean graphics_world_copy_override(const GraphicsWorld *world, GraphicsCamera *camera)
{
    if (world == NULL || !world->has_override || camera == NULL) return FALSE;
    *camera = world->override;
    return TRUE;
}

gboolean graphics_world_effective_camera(GraphicsWorld *world, GraphicsCamera *camera)
{
    guint index;
    if (world == NULL || camera == NULL) return FALSE;
    if (world->has_override) {
        *camera = world->override;
        return TRUE;
    }
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        GraphicsPart *part;
        GraphicsPose pose;
        if (node == NULL || node->removing || !node_active(world, node)) continue;
        part = NULL;
        if (node->parts != NULL) {
            guint part_index;
            for (part_index = 0; part_index < node->parts->len; part_index++) {
                GraphicsPart *candidate = g_ptr_array_index(node->parts, part_index);
                if (candidate->kind == GRAPHICS_PART_CAMERA && candidate->enabled) {
                    part = candidate;
                    break;
                }
            }
        }
        if (part == NULL) continue;
        pose = world_pose(world, node);
        memset(camera, 0, sizeof *camera);
        camera->x = pose.x;
        camera->y = pose.y;
        camera->z = pose.z;
        camera->target_x = part->target_x;
        camera->target_y = part->target_y;
        camera->target_z = part->target_z;
        camera->fov = part->fov;
        return TRUE;
    }
    return FALSE;
}

const char *graphics_world_begin_frame(GraphicsWorld *world, double dt)
{
    double step;
    guint count;
    guint index;
    if (world == NULL) return "Graphics is unavailable.";
    if (!isfinite(dt)) return "dt must be a finite number.";
    if (dt < 0.0) return "dt must be a finite number of 0 or more.";
    if (world->paused) return NULL;
    step = dt;
    if (step > WORLD_MAX_FRAME_DT) step = WORLD_MAX_FRAME_DT;
    step *= world->time_scale;
    world->time += step;
    world->frame_dt = step;
    count = world->order->len;
    for (index = 0; index < count && index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || !node_active(world, node)) continue;
        queue_scripts(world, node, "start");
        if (node->parts != NULL) {
            for (part_index = 0; part_index < node->parts->len; part_index++) {
                GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
                if (part->kind == GRAPHICS_PART_SCRIPT) part->started = TRUE;
            }
        }
        node->started = TRUE;
    }
    return NULL;
}

const char *graphics_world_queue_phase(GraphicsWorld *world, const char *phase)
{
    guint count;
    guint index;
    if (world == NULL) return "Graphics is unavailable.";
    if (world->paused) return NULL;
    if (phase == NULL || (!g_str_equal(phase, "update") && !g_str_equal(phase, "lateUpdate") &&
                          !g_str_equal(phase, "fixedUpdate"))) {
        return failf(world, "Unknown world phase '%s'.", phase != NULL ? phase : "");
    }
    count = world->order->len;
    for (index = 0; index < count && index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        if (node == NULL || node->removing || !node->started || !node_active(world, node)) continue;
        queue_scripts(world, node, phase);
    }
    return NULL;
}

const char *graphics_world_drain(GraphicsWorld *world, GraphicsWorldInvoke invoke, gpointer data)
{
    int count = 0;
    if (world == NULL) return "Graphics is unavailable.";
    if (world->draining) return NULL;
    world->draining = TRUE;
    while (!g_queue_is_empty(world->calls)) {
        WorldCall *call;
        count += 1;
        if (count > WORLD_CALL_LIMIT) {
            world->draining = FALSE;
            return "A world script is still creating objects.";
        }
        call = g_queue_pop_head(world->calls);
        if (call->source != NULL && call->source[0] != '\0' && invoke != NULL) {
            invoke(data, call->source, call->type, call->target_id, call->time, call->dt,
                   call->fields_json, call->extra_json);
        }
        if (call->drops) forget_node(world, call->target_id);
        call_free(call);
    }
    world->draining = FALSE;
    return NULL;
}

GHashTable *graphics_world_id_set(const GraphicsWorld *world)
{
    GHashTable *ids = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    guint index;
    if (world == NULL) return ids;
    for (index = 0; index < world->order->len; index++) {
        const char *id = g_ptr_array_index(world->order, index);
        g_hash_table_add(ids, g_strdup(id));
    }
    return ids;
}

GPtrArray *graphics_world_live_order(const GraphicsWorld *world)
{
    GPtrArray *ids = g_ptr_array_new_with_free_func(g_free);
    guint index;
    if (world == NULL) return ids;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node((GraphicsWorld *) world, g_ptr_array_index(world->order, index));
        if (node == NULL || node->removing || node->id == NULL) continue;
        g_ptr_array_add(ids, g_strdup(node->id));
    }
    return ids;
}

static void drop_calls_for(GraphicsWorld *world, GHashTable *ids)
{
    GList *link = world->calls->head;
    while (link != NULL) {
        GList *next = link->next;
        WorldCall *call = link->data;
        if (call->target_id != NULL && g_hash_table_contains(ids, call->target_id)) {
            g_queue_delete_link(world->calls, link);
            call_free(call);
        }
        link = next;
    }
}

void graphics_world_discard_added(GraphicsWorld *world, GHashTable *before)
{
    GHashTable *drop;
    GList *ids;
    GList *link;
    guint index;
    if (world == NULL || before == NULL) return;
    drop = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (index = 0; index < world->order->len; index++) {
        const char *id = g_ptr_array_index(world->order, index);
        if (!g_hash_table_contains(before, id)) g_hash_table_add(drop, g_strdup(id));
    }
    drop_calls_for(world, drop);
    ids = g_hash_table_get_keys(drop);
    for (link = ids; link != NULL; link = link->next) forget_node(world, link->data);
    g_list_free(ids);
    g_hash_table_destroy(drop);
}

static gboolean text_blank(const char *text)
{
    const char *cursor;
    if (text == NULL || text[0] == '\0') return TRUE;
    cursor = text;
    while (*cursor != '\0') {
        gunichar character = g_utf8_get_char_validated(cursor, -1);
        if (character == (gunichar) -1 || character == (gunichar) -2) return FALSE;
        if (!g_unichar_isspace(character)) return FALSE;
        cursor = g_utf8_next_char(cursor);
    }
    return TRUE;
}

static void append_extra_key(GString *out, gboolean *any, const char *key)
{
    if (*any) g_string_append_c(out, ',');
    *any = TRUE;
    append_json_string(out, key);
    g_string_append_c(out, ':');
}

static char *broadcast_extra_json(const GraphicsBroadcastExtra *extra)
{
    GString *out;
    gboolean any = FALSE;
    if (extra == NULL) return NULL;
    out = g_string_new("{");
    if (extra->has_text && extra->text != NULL && extra->text[0] != '\0') {
        append_extra_key(out, &any, "text");
        append_json_string(out, extra->text);
    }
    if (extra->has_value && extra->value_kind != GRAPHICS_BROADCAST_NULL) {
        append_extra_key(out, &any, "value");
        if (extra->value_kind == GRAPHICS_BROADCAST_STRING) append_json_string(out, extra->value_text);
        else if (extra->value_kind == GRAPHICS_BROADCAST_BOOL) {
            g_string_append(out, extra->value_bool ? "true" : "false");
        } else append_json_number(out, extra->value_number);
    }
    if (extra->has_checked && !extra->checked_null) {
        append_extra_key(out, &any, "checked");
        g_string_append(out, extra->checked ? "true" : "false");
    }
    if (extra->has_from && extra->from != -1.0) {
        append_extra_key(out, &any, "from");
        append_json_number(out, extra->from);
    }
    if (extra->has_index && extra->index != -1.0) {
        append_extra_key(out, &any, "index");
        append_json_number(out, extra->index);
    }
    if (extra->has_place && extra->place != NULL && extra->place[0] != '\0') {
        append_extra_key(out, &any, "place");
        append_json_string(out, extra->place);
    }
    if (!any) {
        g_string_free(out, TRUE);
        return NULL;
    }
    g_string_append_c(out, '}');
    return g_string_free(out, FALSE);
}

char *graphics_world_find(GraphicsWorld *world, const char *id)
{
    WorldNode *node;
    if (world == NULL || id == NULL || id[0] == '\0') return g_strdup("");
    node = lookup_node(world, id);
    if (node == NULL || node->removing) return g_strdup("");
    return g_strdup(node->id);
}

const char *graphics_world_find_tag(GraphicsWorld *world, const char *tag, GPtrArray **ids)
{
    guint index;
    if (ids != NULL) *ids = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    if (tag == NULL) return "tag must be a string.";
    if (ids == NULL) return NULL;
    *ids = g_ptr_array_new_with_free_func(g_free);
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        if (node == NULL || node->removing || node->tag == NULL || !g_str_equal(node->tag, tag)) continue;
        g_ptr_array_add(*ids, g_strdup(node->id));
    }
    return NULL;
}

const char *graphics_world_find_layer(GraphicsWorld *world, int layer, GPtrArray **ids)
{
    guint index;
    if (ids != NULL) *ids = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    if (layer < 0 || layer > 31) return "layer must be an integer from 0 through 31.";
    if (ids == NULL) return NULL;
    *ids = g_ptr_array_new_with_free_func(g_free);
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        if (node == NULL || node->removing || node->layer != layer) continue;
        g_ptr_array_add(*ids, g_strdup(node->id));
    }
    return NULL;
}

const char *graphics_world_broadcast(GraphicsWorld *world, const char *name,
                                    const GraphicsBroadcastExtra *extra)
{
    char *extra_json;
    gboolean lifecycle;
    guint index;
    const char *error = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    if (name == NULL) name = "";
    if (!graphics_broadcast_name_ok(name)) return failf(world, "Unknown broadcast '%s'.", name);
    extra_json = broadcast_extra_json(extra);
    lifecycle = g_str_equal(name, "update") || g_str_equal(name, "lateUpdate") ||
        g_str_equal(name, "fixedUpdate");
    for (index = 0; error == NULL && index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        GArray *slots;
        guint slot_index;
        if (node == NULL || node->removing || !node_active(world, node)) continue;
        slots = ordered_script_indexes(node);
        for (slot_index = 0; error == NULL && slot_index < slots->len; slot_index++) {
            guint part_index = g_array_index(slots, guint, slot_index);
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            char *source;
            char *fields;
            WorldCall *call;
            if (!part->enabled) continue;
            if (lifecycle && !part->started) continue;
            source = script_source(part, name);
            if (source == NULL) continue;
            if (g_queue_get_length(world->calls) >= WORLD_CALL_LIMIT) {
                error = "Too many script calls.";
                break;
            }
            fields = script_fields_json(part);
            queue_call(world, source, FALSE, name, node->id, fields);
            g_free(fields);
            call = g_queue_peek_tail(world->calls);
            if (call != NULL && extra_json != NULL) call->extra_json = g_strdup(extra_json);
        }
        g_array_free(slots, TRUE);
    }
    g_free(extra_json);
    return error;
}

static const char *schedule_timer(GraphicsWorld *world, gboolean every, double seconds,
                                  const char *source, int *id_out)
{
    WorldTimer *timer;
    if (id_out != NULL) *id_out = 0;
    if (world == NULL) return "Graphics is unavailable.";
    if (!isfinite(seconds)) return "seconds must be a finite number.";
    if (!(seconds > 0.0)) return "seconds must be greater than 0.";
    if (text_blank(source)) return "source must be a non-empty string.";
    timer = g_new0(WorldTimer, 1);
    world->timer_serial += 1;
    timer->id = world->timer_serial;
    timer->every = every;
    timer->source = g_strdup(source);
    timer->remaining = seconds;
    timer->interval = every ? seconds : 0.0;
    g_ptr_array_add(world->timers, timer);
    if (id_out != NULL) *id_out = timer->id;
    return NULL;
}

const char *graphics_world_after(GraphicsWorld *world, double seconds, const char *source, int *id_out)
{
    return schedule_timer(world, FALSE, seconds, source, id_out);
}

const char *graphics_world_every(GraphicsWorld *world, double seconds, const char *source, int *id_out)
{
    return schedule_timer(world, TRUE, seconds, source, id_out);
}

void graphics_world_cancel(GraphicsWorld *world, int id)
{
    guint index;
    if (world == NULL || world->timers == NULL) return;
    for (index = 0; index < world->timers->len;) {
        WorldTimer *timer = g_ptr_array_index(world->timers, index);
        if (timer->id == id) g_ptr_array_remove_index(world->timers, index);
        else index++;
    }
}

static gboolean timer_was_fired(GArray *fired, int id)
{
    guint index;
    for (index = 0; index < fired->len; index++) {
        if (g_array_index(fired, int, index) == id) return TRUE;
    }
    return FALSE;
}

const char *graphics_world_step_timers(GraphicsWorld *world, GraphicsWorldInvoke invoke, gpointer data)
{
    GArray *fired;
    guint index;
    if (world == NULL) return "Graphics is unavailable.";
    if (world->paused) return NULL;
    fired = g_array_new(FALSE, FALSE, sizeof(int));
    for (index = 0; world->timers != NULL && index < world->timers->len; index++) {
        WorldTimer *timer = g_ptr_array_index(world->timers, index);
        int fires = 0;
        timer->remaining -= world->frame_dt;
        while (timer->remaining <= 1e-12 && fires < 4) {
            WorldCall *call;
            const char *type = timer->every ? "every" : "after";
            fires += 1;
            if (g_queue_get_length(world->calls) >= WORLD_CALL_LIMIT) {
                g_array_free(fired, TRUE);
                return "Too many script calls.";
            }
            queue_call(world, timer->source, FALSE, type, "", NULL);
            call = g_queue_peek_tail(world->calls);
            if (call != NULL) {
                call->dt = world->frame_dt;
                call->timer_id = timer->id;
            }
            if (!timer->every) {
                int fired_id = timer->id;
                g_array_append_val(fired, fired_id);
                break;
            }
            timer->remaining += timer->interval;
        }
    }
    index = 0;
    while (world->timers != NULL && index < world->timers->len) {
        WorldTimer *timer = g_ptr_array_index(world->timers, index);
        if (timer_was_fired(fired, timer->id)) g_ptr_array_remove_index(world->timers, index);
        else index++;
    }
    g_array_free(fired, TRUE);
    return graphics_world_drain(world, invoke, data);
}

static void stamp_scene(GraphicsPlacement *placement, const char *path, gboolean base)
{
    guint index;
    if (placement == NULL) return;
    g_free(placement->scene);
    placement->scene = g_strdup(path != NULL ? path : "");
    placement->base = base;
    if (placement->children == NULL) return;
    for (index = 0; index < placement->children->len; index++) {
        stamp_scene(g_ptr_array_index(placement->children, index), path, base);
    }
}

static GHashTable *live_id_set(GraphicsWorld *world)
{
    GPtrArray *ids = graphics_world_live_order(world);
    GHashTable *known = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    guint index;
    for (index = 0; index < ids->len; index++) {
        g_hash_table_add(known, g_strdup(g_ptr_array_index(ids, index)));
    }
    g_ptr_array_free(ids, TRUE);
    return known;
}

static const char *place_loaded_scene(GraphicsWorld *world, GPtrArray *placements,
                                     const GraphicsSceneCamera *camera, const char *path,
                                     gboolean base)
{
    GHashTable *before = live_id_set(world);
    GraphicsCamera ignored;
    gboolean had_camera = graphics_world_effective_camera(world, &ignored);
    const char *error = NULL;
    guint index;
    for (index = 0; error == NULL && placements != NULL && index < placements->len; index++) {
        GraphicsPlacement *placement = g_ptr_array_index(placements, index);
        stamp_scene(placement, path, base);
        error = graphics_world_place(world, placement);
    }
    if (error == NULL && camera != NULL && camera->present && (base || !had_camera)) {
        error = graphics_world_set_camera(world, &camera->camera);
    }
    if (error != NULL) graphics_world_discard_added(world, before);
    g_hash_table_destroy(before);
    return error;
}

static const char *reparent_persist(GraphicsWorld *world)
{
    GPtrArray *ids = graphics_world_live_order(world);
    GHashTable *staying = g_hash_table_new(g_str_hash, g_str_equal);
    guint index;
    const char *error = NULL;
    for (index = 0; index < ids->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(ids, index));
        if (node != NULL && node->persist) g_hash_table_add(staying, node->id);
    }
    for (index = 0; error == NULL && index < ids->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(ids, index));
        if (node == NULL || !node->persist) continue;
        if (node->parent_id != NULL && node->parent_id[0] != '\0' &&
            !g_hash_table_contains(staying, node->parent_id)) {
            error = set_parent(world, node, "");
        }
    }
    g_hash_table_destroy(staying);
    g_ptr_array_free(ids, TRUE);
    return error;
}

static const char *remove_ephemeral(GraphicsWorld *world)
{
    GPtrArray *ids;
    guint index;
    const char *error = NULL;
    ids = graphics_world_live_order(world);
    for (index = 0; error == NULL && index < ids->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(ids, index));
        if (node == NULL || node->removing || node->persist) continue;
        if (node->parent_id != NULL && node->parent_id[0] != '\0') continue;
        error = graphics_world_remove(world, node->id);
    }
    g_ptr_array_free(ids, TRUE);
    if (error != NULL) return error;
    ids = graphics_world_live_order(world);
    for (index = 0; error == NULL && index < ids->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(ids, index));
        if (node == NULL || node->persist) continue;
        error = graphics_world_remove(world, node->id);
    }
    g_ptr_array_free(ids, TRUE);
    return error;
}

static void cancel_timers(GraphicsWorld *world)
{
    if (world->timers != NULL) g_ptr_array_set_size(world->timers, 0);
}

const char *graphics_world_load_scene(GraphicsWorld *world, GPtrArray *placements,
                                     const GraphicsSceneCamera *camera, const char *path,
                                     GraphicsWorldInvoke invoke, gpointer data)
{
    const char *error;
    if (world == NULL) return "Graphics is unavailable.";
    if (path == NULL || path[0] == '\0') return "load requires a scene path.";
    error = listed_scene_error(path);
    if (error != NULL) return error;
    error = reparent_persist(world);
    if (error == NULL) error = remove_ephemeral(world);
    if (error == NULL) error = graphics_world_drain(world, invoke, data);
    if (error != NULL) return error;
    cancel_timers(world);
    error = place_loaded_scene(world, placements, camera, path, TRUE);
    if (error == NULL) error = graphics_world_drain(world, invoke, data);
    return error;
}

const char *graphics_world_add_scene(GraphicsWorld *world, GPtrArray *placements,
                                    const GraphicsSceneCamera *camera, const char *path)
{
    if (world == NULL) return "Graphics is unavailable.";
    if (path == NULL || path[0] == '\0') return "loadAdditive requires a scene path.";
    {
        const char *listed = listed_scene_error(path);
        if (listed != NULL) return listed;
    }
    return place_loaded_scene(world, placements, camera, path, FALSE);
}

const char *graphics_world_unload(GraphicsWorld *world, const char *path)
{
    GPtrArray *ids;
    GHashTable *victims;
    guint index;
    if (world == NULL) return "Graphics is unavailable.";
    if (path == NULL || path[0] == '\0') return "unload requires a scene path.";
    ids = graphics_world_live_order(world);
    victims = g_hash_table_new(g_str_hash, g_str_equal);
    for (index = 0; index < ids->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(ids, index));
        if (node == NULL || node->scene == NULL || !g_str_equal(node->scene, path)) continue;
        if (node->persist && node->base) continue;
        g_hash_table_add(victims, node->id);
    }
    for (index = 0; index < ids->len; index++) {
        const char *id = g_ptr_array_index(ids, index);
        WorldNode *node;
        const char *error;
        if (!g_hash_table_contains(victims, id)) continue;
        node = lookup_node(world, id);
        if (node == NULL || node->removing) continue;
        if (node->parent_id != NULL && node->parent_id[0] != '\0' &&
            g_hash_table_contains(victims, node->parent_id)) continue;
        error = graphics_world_remove(world, id);
        if (error != NULL) {
            g_hash_table_destroy(victims);
            g_ptr_array_free(ids, TRUE);
            return error;
        }
    }
    g_hash_table_destroy(victims);
    g_ptr_array_free(ids, TRUE);
    return NULL;
}

#include "graphics_motion.inc"
