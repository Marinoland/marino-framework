#include "graphics_world.h"
#include "embedded_resources.h"
#include "graphics_schema.h"
#include "graphics_scene.h"
#include "sound_mixer.h"

#include <json-glib/json-glib.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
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

const char *graphics_world_listed_scene(const char *path)
{
    return listed_scene_error(path);
}

void graphics_world_player_quality(int *msaa, gboolean *grade, float *contrast,
                                   float *brightness, float *saturate)
{
    const MarinoEmbeddedResource *resource;
    const char *project = NULL;
    char *text = NULL;
    JsonParser *parser;
    JsonNode *root;
    JsonObject *object;
    JsonObject *player;
    JsonObject *quality;
    JsonObject *grade_object;
    GError *error = NULL;
    if (msaa != NULL) *msaa = 1;
    if (grade != NULL) *grade = FALSE;
    if (contrast != NULL) *contrast = 1.0f;
    if (brightness != NULL) *brightness = 0.0f;
    if (saturate != NULL) *saturate = 1.0f;
    for (resource = marino_embedded_resources; resource->path != NULL; resource++) {
        if (strchr(resource->path, '/') != NULL) continue;
        if (!g_str_has_suffix(resource->path, ".mfproj")) continue;
        project = resource->path;
        break;
    }
    if (project == NULL) return;
    text = marino_resource_read(project, NULL, &error);
    if (text == NULL) {
        g_clear_error(&error);
        return;
    }
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, text, -1, NULL)) {
        g_object_unref(parser);
        g_free(text);
        return;
    }
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        g_free(text);
        return;
    }
    object = json_node_get_object(root);
    if (!json_object_has_member(object, "player") ||
        !JSON_NODE_HOLDS_OBJECT(json_object_get_member(object, "player"))) {
        g_object_unref(parser);
        g_free(text);
        return;
    }
    player = json_node_get_object(json_object_get_member(object, "player"));
    if (json_object_has_member(player, "quality") &&
        JSON_NODE_HOLDS_OBJECT(json_object_get_member(player, "quality"))) {
        quality = json_node_get_object(json_object_get_member(player, "quality"));
        if (msaa != NULL && json_object_has_member(quality, "msaa") &&
            JSON_NODE_HOLDS_VALUE(json_object_get_member(quality, "msaa")) &&
            json_node_get_value_type(json_object_get_member(quality, "msaa")) == G_TYPE_INT64) {
            gint64 value = json_node_get_int(json_object_get_member(quality, "msaa"));
            if (value == 1 || value == 2 || value == 4) *msaa = (int) value;
        }
        if (grade != NULL && json_object_has_member(quality, "grade") &&
            json_node_get_value_type(json_object_get_member(quality, "grade")) == G_TYPE_BOOLEAN) {
            *grade = json_node_get_boolean(json_object_get_member(quality, "grade")) ? TRUE : FALSE;
        }
    }
    if (json_object_has_member(player, "grade") &&
        JSON_NODE_HOLDS_OBJECT(json_object_get_member(player, "grade"))) {
        grade_object = json_node_get_object(json_object_get_member(player, "grade"));
        if (contrast != NULL && json_object_has_member(grade_object, "contrast") &&
            json_object_has_member(grade_object, "contrast") &&
            JSON_NODE_HOLDS_VALUE(json_object_get_member(grade_object, "contrast"))) {
            *contrast = (float) json_node_get_double(json_object_get_member(grade_object, "contrast"));
        }
        if (brightness != NULL && json_object_has_member(grade_object, "brightness") &&
            JSON_NODE_HOLDS_VALUE(json_object_get_member(grade_object, "brightness"))) {
            *brightness = (float) json_node_get_double(json_object_get_member(grade_object, "brightness"));
        }
        if (saturate != NULL && json_object_has_member(grade_object, "saturate") &&
            JSON_NODE_HOLDS_VALUE(json_object_get_member(grade_object, "saturate"))) {
            *saturate = (float) json_node_get_double(json_object_get_member(grade_object, "saturate"));
        }
    }
    g_object_unref(parser);
    g_free(text);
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

typedef struct {
    GraphicsPlacement *template;
    GPtrArray *members;
    int limit;
} WorldPool;

static void world_pool_free(gpointer data)
{
    WorldPool *pool = data;
    if (pool == NULL) return;
    graphics_placement_free(pool->template);
    if (pool->members != NULL) g_ptr_array_free(pool->members, TRUE);
    g_free(pool);
}

typedef struct {
    double inverse_bind[16];
} GraphicsSkinBone;

typedef struct {
    GPtrArray *bones;
    int vertex_count;
    int *joints;
    double *weights;
} GraphicsMeshSkin;

static void mesh_skin_free(gpointer data)
{
    GraphicsMeshSkin *skin = data;
    if (skin == NULL) return;
    if (skin->bones != NULL) {
        guint index;
        for (index = 0; index < skin->bones->len; index++) g_free(g_ptr_array_index(skin->bones, index));
        g_ptr_array_free(skin->bones, TRUE);
    }
    g_free(skin->joints);
    g_free(skin->weights);
    g_free(skin);
}

static void json_double_array16(JsonNode *node, double out[16])
{
    guint index;
    for (index = 0; index < 16; index++) out[index] = index % 5 == 0 ? 1.0 : 0.0;
    if (node == NULL || !JSON_NODE_HOLDS_ARRAY(node)) return;
    {
        JsonArray *array = json_node_get_array(node);
        for (index = 0; index < 16 && index < json_array_get_length(array); index++) {
            JsonNode *item = json_array_get_element(array, index);
            if (item != NULL && JSON_NODE_HOLDS_VALUE(item)) out[index] = json_node_get_double(item);
        }
    }
}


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
    int pool_serial;
    GHashTable *pools;
    GHashTable *replicated_paths;
    GHashTable *replication_interest;
    GHashTable *meshes3d;
    GHashTable *mesh_skins;
    GHashTable *materials;
    int timer_serial;
    char *error;
    GHashTable *sprites;
    GHashTable *clips;
    GHashTable *grabs;
    GHashTable *hud_grabs;
    GHashTable *fonts;
    double viewport_width;
    double viewport_height;
    double safe_left;
    double safe_top;
    double safe_right;
    double safe_bottom;
    double gravity_x;
    double gravity_y;
    gboolean has_physics_matrix;
    char physics_matrix[32][33];
    GPtrArray *contacts2d;
    GHashTable *audio_clips;
    SoundMixer *mixer;
    gboolean mixer_shared;
    gpointer pp8;
    GraphicsWorldRead pool_reader;
    gpointer pool_reader_data;
    gboolean shadows;
    gboolean has_fog;
    char *fog_color;
    char *fog_mode;
    double fog_start;
    double fog_end;
    double fog_density;
    gboolean has_sky;
    gboolean sky_is_faces;
    char *sky_color;
    char *sky_faces[6];
    gboolean light_note;
    GPtrArray *logs;
};

static const char *failf(GraphicsWorld *world, const char *format, ...);

typedef struct {
    char *node_id;
    int index;
} PointerGrab;

static void mesh3d_free(gpointer data);
static void mesh_skin_free(gpointer data);
static void material_free(gpointer data);
static gboolean part_type_is(const GraphicsPart *part, const char *type);
static const GraphicsMesh3d *mesh3d_lookup(GraphicsWorld *world, const char *path);
static void grab_free(gpointer data);
static void contact_key2d_free(gpointer data);
static const char *fill_physics_shapes2d(GraphicsWorld *world, WorldNode *node);
static const char *step_physics2d(GraphicsWorld *world, double dt);
static const char *step_physics3d(GraphicsWorld *world, double dt);
static gboolean has_dynamic_body2d(const GraphicsWorld *world);
static void start_awake_audio(GraphicsWorld *world, WorldNode *node);
static gboolean part_is_type(const GraphicsPart *part, const char *type);
static gboolean audio_flag(const GraphicsPart *part, const char *name, gboolean fallback);
static const char *start_audio(GraphicsWorld *world, WorldNode *node, GraphicsPart *part,
                                gboolean report);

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
    if (part->record != NULL) json_object_unref(part->record);
    graphics_pp8_part_free(part);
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

char *graphics_field_canonical(const GraphicsField *field)
{
    GString *out = g_string_new("");
    append_field_json(out, field);
    return g_string_free(out, FALSE);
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
    copy->physics_vx = part->physics_vx;
    copy->physics_vy = part->physics_vy;
    copy->physics_angular_velocity = part->physics_angular_velocity;
    copy->record = NULL;
    if (part->record != NULL) copy->record = graphics_schema_copy_object(part->record);
    graphics_pp8_part_copy(part, copy);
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
    world->pools = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, world_pool_free);
    world->replicated_paths = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    world->replication_interest = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    world->meshes3d = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify) mesh3d_free);
    world->mesh_skins = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify) mesh_skin_free);
    world->materials = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, material_free);
    world->sprites = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    world->clips = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, graphics_clip_free);
    world->grabs = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, grab_free);
    world->hud_grabs = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, grab_free);
    world->fonts = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify) json_object_unref);
    world->gravity_x = 0.0;
    world->gravity_y = 980.0;
    world->audio_clips = g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
                                               (GDestroyNotify) sound_clip_free);
    world->mixer = sound_mixer_new();
    world->mixer_shared = FALSE;
    world->shadows = TRUE;
    world->logs = g_ptr_array_new_with_free_func(g_free);
    return world;
}

static void release_owned_clip(gpointer key, gpointer value, gpointer data)
{
    (void) key;
    sound_mixer_release_clip(data, value);
}

void graphics_world_use_shared_mixer(GraphicsWorld *world)
{
    SoundMixer *shared;
    if (world == NULL || world->mixer_shared) return;
    shared = sound_mixer_shared();
    if (world->mixer != NULL && world->mixer != shared) sound_mixer_free(world->mixer);
    world->mixer = shared;
    world->mixer_shared = TRUE;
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
    if (world->pools != NULL) g_hash_table_destroy(world->pools);
    if (world->meshes3d != NULL) g_hash_table_destroy(world->meshes3d);
    if (world->mesh_skins != NULL) g_hash_table_destroy(world->mesh_skins);
    if (world->materials != NULL) g_hash_table_destroy(world->materials);
    if (world->sprites != NULL) g_hash_table_destroy(world->sprites);
    if (world->clips != NULL) g_hash_table_destroy(world->clips);
    if (world->grabs != NULL) g_hash_table_destroy(world->grabs);
    if (world->hud_grabs != NULL) g_hash_table_destroy(world->hud_grabs);
    if (world->fonts != NULL) g_hash_table_destroy(world->fonts);
    if (world->contacts2d != NULL) g_ptr_array_free(world->contacts2d, TRUE);
    if (world->mixer_shared && world->mixer != NULL && world->audio_clips != NULL) {
        g_hash_table_foreach(world->audio_clips, release_owned_clip, world->mixer);
    }
    if (world->audio_clips != NULL) g_hash_table_destroy(world->audio_clips);
    if (world->mixer != NULL && !world->mixer_shared) sound_mixer_free(world->mixer);
    g_free(world->fog_color);
    g_free(world->fog_mode);
    g_free(world->sky_color);
    { int face; for (face = 0; face < 6; face++) g_free(world->sky_faces[face]); }
    if (world->logs != NULL) g_ptr_array_free(world->logs, TRUE);
    if (world->replicated_paths != NULL) g_hash_table_destroy(world->replicated_paths);
    if (world->replication_interest != NULL) g_hash_table_destroy(world->replication_interest);
    graphics_pp8_world_free(world);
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
    *out_x = c * x + s * y;
    *out_y = -s * x + c * y;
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
    *out_x = x * c - y * s;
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
    error = fill_physics_shapes2d(world, node);
    if (error != NULL) {
        g_hash_table_remove(world->nodes, node->id);
        return error;
    }
    insert_order(world, node->id, node->parent_id);
    queue_scripts(world, node, "awake");
    if (node_active(world, node)) queue_scripts(world, node, "onEnable");
    start_awake_audio(world, node);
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
        if (part->record != NULL) {
            json_object_set_boolean_member(part->record, "enabled", enabled);
        }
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
    if (part_is_type(copy, "audio") && copy->enabled &&
        audio_flag(copy, "playOnAwake", FALSE) && node_active(world, node)) {
        start_audio(world, node, copy, FALSE);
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
    if (part_is_type(part, "audio")) sound_mixer_stop(world->mixer, node->id);
    g_ptr_array_remove_index(node->parts, (guint) index);
    if (disable_source != NULL) queue_call(world, disable_source, FALSE, "onDisable", node->id, fields);
    if (destroy != NULL) queue_call(world, destroy, FALSE, "onDestroy", node->id, fields);
    g_free(disable_source);
    g_free(destroy);
    g_free(fields);
    return NULL;
}

static const char *part_type_name(const GraphicsPart *part)
{
    if (part == NULL) return NULL;
    if (part->record != NULL && json_object_has_member(part->record, "type")) {
        JsonNode *node = json_object_get_member(part->record, "type");
        if (node != NULL && JSON_NODE_HOLDS_VALUE(node) &&
            json_node_get_value_type(node) == G_TYPE_STRING) {
            return json_node_get_string(node);
        }
    }
    if (part->kind == GRAPHICS_PART_SPRITE) return "sprite";
    if (part->kind == GRAPHICS_PART_MESH) return "mesh";
    if (part->kind == GRAPHICS_PART_CAMERA) return "camera";
    if (part->kind == GRAPHICS_PART_SCRIPT) return "script";
    if (part->kind == GRAPHICS_PART_STICK) return "stick";
    if (part->kind == GRAPHICS_PART_TOUCH) return "touchButton";
    if (part->kind == GRAPHICS_PART_ANIMATOR) return "animator";
    return NULL;
}

static gboolean part_is_type(const GraphicsPart *part, const char *type)
{
    const char *stored = part_type_name(part);
    return stored != NULL && g_str_equal(stored, type);
}

static GraphicsPart *first_typed_part(WorldNode *node, const char *type)
{
    guint index;
    if (node == NULL || node->parts == NULL) return NULL;
    for (index = 0; index < node->parts->len; index++) {
        GraphicsPart *part = g_ptr_array_index(node->parts, index);
        if (part_is_type(part, type)) return part;
    }
    return NULL;
}

static const char *audio_text(const GraphicsPart *part, const char *name,
                              const char *fallback)
{
    JsonNode *node;
    if (part == NULL || part->record == NULL ||
        !json_object_has_member(part->record, name)) return fallback;
    node = json_object_get_member(part->record, name);
    if (node != NULL && JSON_NODE_HOLDS_VALUE(node) &&
        json_node_get_value_type(node) == G_TYPE_STRING) {
        const char *text = json_node_get_string(node);
        return text != NULL ? text : fallback;
    }
    return fallback;
}

static double audio_number(const GraphicsPart *part, const char *name, double fallback)
{
    JsonNode *node;
    if (part == NULL || part->record == NULL ||
        !json_object_has_member(part->record, name)) return fallback;
    node = json_object_get_member(part->record, name);
    if (node != NULL && JSON_NODE_HOLDS_VALUE(node) &&
        (json_node_get_value_type(node) == G_TYPE_DOUBLE ||
         json_node_get_value_type(node) == G_TYPE_INT64)) {
        return json_node_get_double(node);
    }
    return fallback;
}

static gboolean audio_flag(const GraphicsPart *part, const char *name, gboolean fallback)
{
    JsonNode *node;
    if (part == NULL || part->record == NULL ||
        !json_object_has_member(part->record, name)) return fallback;
    node = json_object_get_member(part->record, name);
    if (node != NULL && JSON_NODE_HOLDS_VALUE(node) &&
        json_node_get_value_type(node) == G_TYPE_BOOLEAN) {
        return json_node_get_boolean(node);
    }
    return fallback;
}

static void audio_settings(GraphicsWorld *world, WorldNode *node, GraphicsPart *part,
                           SoundVoiceSettings *settings)
{
    GraphicsPose source = world_pose(world, node);
    GraphicsPose listener = { 0, 0, 0, 0, 0, 0, 0, 1, 1, 1 };
    gboolean found = FALSE;
    guint index;
    GraphicsCamera camera;
    double reference;
    memset(settings, 0, sizeof *settings);
    memset(&camera, 0, sizeof camera);
    for (index = 0; index < world->order->len; index++) {
        WorldNode *candidate = lookup_node(world, g_ptr_array_index(world->order, index));
        GraphicsPart *heard;
        if (candidate == NULL || candidate->removing || !node_active(world, candidate)) continue;
        heard = first_typed_part(candidate, "listener");
        if (heard == NULL || !heard->enabled) continue;
        listener = world_pose(world, candidate);
        found = TRUE;
        break;
    }
    if (!found && graphics_world_effective_camera(world, &camera)) {
        listener.x = camera.x;
        listener.y = camera.y;
        listener.z = camera.z;
    }
    {
        double dx = source.x - listener.x;
        double dy = source.y - listener.y;
        double dz = source.z - listener.z;
        reference = audio_number(part, "reference", 5.0);
        settings->volume = audio_number(part, "volume", 1.0);
        settings->pitch = audio_number(part, "pitch", 1.0);
        if (!(settings->pitch > 0.0)) settings->pitch = 1.0;
        settings->loop = audio_flag(part, "loop", FALSE);
        settings->group = g_strdup(audio_text(part, "group", "sfx"));
        settings->spatial = audio_number(part, "spatial", 0.0);
        settings->reference = reference > 0.0 ? reference : 5.0;
        settings->distance = sqrt(dx * dx + dy * dy + dz * dz);
        settings->pan = dx;
    }
}

static const char *start_audio(GraphicsWorld *world, WorldNode *node, GraphicsPart *part,
                                gboolean report)
{
    const char *clip_name = audio_text(part, "clip", "");
    SoundClip *clip = g_hash_table_lookup(world->audio_clips, clip_name);
    SoundVoiceSettings settings;
    if (clip == NULL) {
        if (report) return failf(world, "Unknown sound '%s'.", clip_name);
        return NULL;
    }
    audio_settings(world, node, part, &settings);
    sound_mixer_play(world->mixer, node->id, clip, &settings);
    sound_voice_settings_clear(&settings);
    return NULL;
}

static void start_awake_audio(GraphicsWorld *world, WorldNode *node)
{
    GraphicsPart *part;
    if (world == NULL || node == NULL || node->removing || !node_active(world, node)) return;
    part = first_typed_part(node, "audio");
    if (part == NULL || !part->enabled || !audio_flag(part, "playOnAwake", FALSE)) return;
    start_audio(world, node, part, FALSE);
}

const char *graphics_world_define_audio(GraphicsWorld *world, const char *clip_name,
                                        const float *samples, int frames, int channels,
                                        int rate)
{
    SoundClip *clip;
    if (world == NULL) return "Graphics is unavailable.";
    if (clip_name == NULL || clip_name[0] == '\0') return "audio clip path must be a string.";
    clip = sound_clip_new(samples, frames, channels, rate);
    if (clip == NULL) return "Invalid PCM audio.";
    g_hash_table_replace(world->audio_clips, g_strdup(clip_name), clip);
    return NULL;
}

const char *graphics_world_decode_audio_wav(GraphicsWorld *world, const char *clip_name,
                                            const guint8 *data, gsize length)
{
    GError *error = NULL;
    SoundClip *clip;
    if (world == NULL) return "Graphics is unavailable.";
    if (clip_name == NULL || clip_name[0] == '\0') return "audio clip path must be a string.";
    clip = sound_clip_from_wav(data, length, &error);
    if (clip == NULL) {
        const char *result = failf(world, "%s", error != NULL ? error->message : "Audio must be PCM WAV.");
        g_clear_error(&error);
        return result;
    }
    g_hash_table_replace(world->audio_clips, g_strdup(clip_name), clip);
    return NULL;
}

const char *graphics_world_update_audio(GraphicsWorld *world)
{
    guint index;
    if (world == NULL) return "Graphics is unavailable.";
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        GraphicsPart *part;
        SoundVoiceSettings settings;
        if (node == NULL || node->removing) continue;
        part = first_typed_part(node, "audio");
        if (part == NULL) continue;
        audio_settings(world, node, part, &settings);
        sound_mixer_update(world->mixer, node->id, &settings);
        sound_voice_settings_clear(&settings);
    }
    return NULL;
}

const char *graphics_world_audio(GraphicsWorld *world, const char *id, const char *action)
{
    WorldNode *node;
    GraphicsPart *part;
    const char *error;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "audio", &node);
    if (error != NULL) return error;
    part = first_typed_part(node, "audio");
    if (part == NULL) return failf(world, "Graphics object '%s' has no audio.", id);
    if (action == NULL) action = "";
    if (g_str_equal(action, "play")) return start_audio(world, node, part, TRUE);
    if (g_str_equal(action, "stop")) {
        sound_mixer_stop(world->mixer, id);
        return NULL;
    }
    return failf(world, "Unknown audio action '%s'.", action);
}

const char *graphics_world_mix(GraphicsWorld *world, const char *group, double volume)
{
    const char *error = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    if (!sound_mixer_mix(world->mixer, group, volume, &error)) {
        const char *result = failf(world, "%s", error != NULL ? error : "Unknown mix group.");
        g_free((gpointer) error);
        return result;
    }
    return NULL;
}

const char *graphics_world_play_legacy(GraphicsWorld *world, const char *clip_name)
{
    SoundClip *clip;
    if (world == NULL) return "Graphics is unavailable.";
    clip = g_hash_table_lookup(world->audio_clips, clip_name != NULL ? clip_name : "");
    if (clip == NULL) return failf(world, "Unknown sound '%s'.", clip_name != NULL ? clip_name : "");
    sound_mixer_play_legacy(world->mixer, clip);
    return NULL;
}

void graphics_world_stop_legacy(GraphicsWorld *world)
{
    if (world != NULL) sound_mixer_stop_legacy(world->mixer);
}

gint16 *graphics_world_render_audio(GraphicsWorld *world, int frames, gboolean *active)
{
    gint16 *output;
    gboolean any = FALSE;
    if (world == NULL || frames <= 0) return NULL;
    output = g_new0(gint16, (gsize) frames * 2);
    any = sound_mixer_render(world->mixer, frames, output);
    if (active != NULL) *active = any;
    return output;
}

const char *graphics_world_components(GraphicsWorld *world, const char *id, const char *type,
                                      GPtrArray **parts_out, GArray **indexes_out)
{
    WorldNode *node;
    const char *error;
    GPtrArray *parts;
    GArray *indexes;
    guint index;
    if (parts_out != NULL) *parts_out = NULL;
    if (indexes_out != NULL) *indexes_out = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "components", &node);
    if (error != NULL) return error;
    if (type == NULL) return "components requires a string.";
    if (!graphics_schema_known(type)) return failf(world, "Unknown component type '%s'.", type);
    parts = g_ptr_array_new_with_free_func(graphics_part_free);
    indexes = g_array_new(FALSE, FALSE, sizeof(int));
    if (node->parts != NULL) {
        for (index = 0; index < node->parts->len; index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, index);
            const char *stored_type = part_type_name(part);
            int stored = (int) index;
            if (stored_type == NULL || !g_str_equal(stored_type, type)) continue;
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

const char *graphics_world_component_field(GraphicsWorld *world, const char *id,
                                          const char *type, const char *name,
                                          char **encoded)
{
    WorldNode *node;
    const char *error;
    guint index;
    if (encoded != NULL) *encoded = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "components", &node);
    if (error != NULL) return error;
    if (type == NULL || !graphics_schema_known(type)) {
        return failf(world, "Unknown component type '%s'.", type != NULL ? type : "");
    }
    if (node->parts == NULL) return NULL;
    for (index = 0; index < node->parts->len; index++) {
        GraphicsPart *part = g_ptr_array_index(node->parts, index);
        const char *stored_type = part_type_name(part);
        JsonNode *member;
        if (stored_type == NULL || !g_str_equal(stored_type, type) || part->record == NULL) continue;
        if (name == NULL || !json_object_has_member(part->record, name)) return NULL;
        member = json_object_get_member(part->record, name);
        if (encoded != NULL) *encoded = graphics_schema_canonical(member);
        return NULL;
    }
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
    if (part->record != NULL) {
        char *json = graphics_fields_json(part->fields);
        JsonParser *parser = json_parser_new();
        if (json == NULL) json = g_strdup("{}");
        if (json_parser_load_from_data(parser, json, -1, NULL)) {
            JsonNode *root = json_parser_get_root(parser);
            if (root != NULL && JSON_NODE_HOLDS_OBJECT(root)) {
                JsonObject *fields = json_node_get_object(root);
                json_object_ref(fields);
                json_object_set_object_member(part->record, "fields", fields);
            }
        }
        g_object_unref(parser);
        g_free(json);
    }
    return NULL;
}

const char *graphics_world_field(GraphicsWorld *world, const char *id, int index,
                                 const char *name, GraphicsField **out)
{
    GraphicsPart *part;
    const char *error;
    int found;
    if (out != NULL) *out = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    error = script_at(world, id, index, "field", &part);
    if (error != NULL) return error;
    if (name == NULL || name[0] == '\0') return "script field name must be a non-empty string.";
    found = find_field(part->fields, name);
    if (found < 0) return failf(world, "script has no field '%s'.", name);
    if (out != NULL) *out = graphics_field_copy(g_ptr_array_index(part->fields, found));
    return NULL;
}

const char *graphics_world_animator(GraphicsWorld *world, const char *id,
                                   char **state, double *time)
{
    WorldNode *node;
    const char *error;
    guint index;
    if (state != NULL) *state = NULL;
    if (time != NULL) *time = 0.0;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "animator", &node);
    if (error != NULL) return error;
    if (node->parts != NULL) {
        for (index = 0; index < node->parts->len; index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, index);
            if (part->kind != GRAPHICS_PART_ANIMATOR) continue;
            if (state != NULL) *state = g_strdup(part->anim_state != NULL ? part->anim_state : "");
            if (time != NULL) *time = part->anim_time;
            return NULL;
        }
    }
    return failf(world, "Graphics object '%s' has no animator.", id != NULL ? id : "");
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
        sound_mixer_stop(world->mixer, node->id);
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

static void decorate_sprite(GraphicsWorld *world, GraphicsPart *part, const GraphicsPose *pose,
                            GraphicsVisual *visual);

typedef struct {
    int kind;
    double r, g, b;
    double intensity, range, angle;
    double x, y, z;
    double dx, dy, dz;
    gboolean shadow;
} Pp13Light;

static void pp13_light_direction(double rx, double ry, double rz,
                                 double *dx, double *dy, double *dz)
{
    double x = 0.0, y = 0.0, z = 1.0;
    double c, s, nx, ny, nz;
    c = cos(rx * G_PI / 180.0); s = sin(rx * G_PI / 180.0);
    ny = y * c - z * s; nz = y * s + z * c; y = ny; z = nz;
    c = cos(ry * G_PI / 180.0); s = sin(ry * G_PI / 180.0);
    nx = x * c + z * s; nz = -x * s + z * c; x = nx; z = nz;
    c = cos(rz * G_PI / 180.0); s = sin(rz * G_PI / 180.0);
    nx = x * c - y * s; ny = x * s + y * c;
    *dx = -nx; *dy = -ny; *dz = -z;
}

static void pp13_parse_rgb(const char *hex, double rgb[3])
{
    unsigned int value = 0;
    if (hex == NULL || hex[0] != '#' || strlen(hex) < 7) {
        rgb[0] = rgb[1] = rgb[2] = 1.0;
        return;
    }
    if (sscanf(hex + 1, "%06x", &value) != 1) {
        rgb[0] = rgb[1] = rgb[2] = 1.0;
        return;
    }
    rgb[0] = ((value >> 16) & 0xff) / 255.0;
    rgb[1] = ((value >> 8) & 0xff) / 255.0;
    rgb[2] = (value & 0xff) / 255.0;
}

static void pp13_gather_lights(GraphicsWorld *world, GArray *lights)
{
    guint index;
    if (world == NULL || lights == NULL) return;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            const char *kind_text;
            GraphicsPose pose;
            Pp13Light light;
            double rgb[3];
            if (!part->enabled || !part_is_type(part, "light")) continue;
            kind_text = audio_text(part, "kind", "directional");
            light.kind = g_str_equal(kind_text, "point") ? 1 :
                (g_str_equal(kind_text, "spot") ? 2 : 0);
            pp13_parse_rgb(audio_text(part, "color", "#ffffff"), rgb);
            light.r = rgb[0]; light.g = rgb[1]; light.b = rgb[2];
            light.intensity = audio_number(part, "intensity", 1.0);
            light.range = audio_number(part, "range", 10.0);
            light.angle = audio_number(part, "angle", 30.0);
            light.shadow = audio_flag(part, "shadow", FALSE);
            pose = world_pose(world, node);
            light.x = pose.x; light.y = pose.y; light.z = pose.z;
            pp13_light_direction(pose.rotation_x, pose.rotation_y, pose.rotation_z,
                                 &light.dx, &light.dy, &light.dz);
            g_array_append_val(lights, light);
        }
    }
}

static void pp13_lit_color(const GraphicsWorld *world, const char *hex, double x, double y, double z,
                           char *out, size_t out_size)
{
    GArray *lights = g_array_new(FALSE, FALSE, sizeof(Pp13Light));
    double base[3], sum[3] = { 0.0, 0.0, 0.0 };
    int points = 0;
    guint index;
    unsigned int bytes[3];
    pp13_parse_rgb(hex, base);
    pp13_gather_lights((GraphicsWorld *) world, lights);
    for (index = 0; index < lights->len; index++) {
        Pp13Light *light = &g_array_index(lights, Pp13Light, index);
        double intensity = light->intensity;
        double gain = 1.0;
        if (light->kind == 0) {
            sum[0] += light->r * intensity;
            sum[1] += light->g * intensity;
            sum[2] += light->b * intensity;
            continue;
        }
        if (light->kind != 1 && light->kind != 2) continue;
        if (points >= 4) continue;
        points += 1;
        {
            double dx = x - light->x, dy = y - light->y, dz = z - light->z;
            double distance = sqrt(dx * dx + dy * dy + dz * dz);
            double span = light->range > 0.0 ? light->range : 10.0;
            gain = 1.0 / (1.0 + (distance * distance) / (span * span));
            if (light->kind == 2) {
                double ldx = light->dx;
                double ldy = light->dy != 0.0 ? light->dy : -1.0;
                double ldz = light->dz;
                double reach = sqrt(ldx * ldx + ldy * ldy + ldz * ldz);
                double dot, limit;
                if (reach == 0.0) reach = 1.0;
                dot = distance == 0.0 ? 1.0 : -(dx * ldx + dy * ldy + dz * ldz) / (distance * reach);
                limit = cos((light->angle * G_PI) / 180.0);
                if (dot <= limit) gain = 0.0;
            }
        }
        sum[0] += light->r * intensity * gain;
        sum[1] += light->g * intensity * gain;
        sum[2] += light->b * intensity * gain;
    }
    g_array_free(lights, TRUE);
    bytes[0] = (unsigned int) (floor(fmin(1.0, fmax(0.0, base[0] * sum[0])) * 255.0 + 0.5));
    bytes[1] = (unsigned int) (floor(fmin(1.0, fmax(0.0, base[1] * sum[1])) * 255.0 + 0.5));
    bytes[2] = (unsigned int) (floor(fmin(1.0, fmax(0.0, base[2] * sum[2])) * 255.0 + 0.5));
    if (hex != NULL && strlen(hex) == 9) {
        g_snprintf(out, out_size, "#%02x%02x%02x%c%c", bytes[0], bytes[1], bytes[2],
                   g_ascii_tolower(hex[7]), g_ascii_tolower(hex[8]));
    } else {
        g_snprintf(out, out_size, "#%02x%02x%02x", bytes[0], bytes[1], bytes[2]);
    }
}

static void pp13_note_lights(GraphicsWorld *world)
{
    GArray *lights;
    if (world == NULL) return;
    lights = g_array_new(FALSE, FALSE, sizeof(Pp13Light));
    pp13_gather_lights(world, lights);
    if (lights->len > 4 && !world->light_note) {
        world->light_note = TRUE;
        if (world->logs != NULL) g_ptr_array_add(world->logs, g_strdup("Light limit is 4."));
    }
    g_array_free(lights, TRUE);
}

void graphics_world_set_fog(GraphicsWorld *world, gboolean present, const char *color,
                            const char *mode, double start, double end, double density)
{
    int face;
    if (world == NULL) return;
    world->has_fog = present ? TRUE : FALSE;
    g_free(world->fog_color);
    g_free(world->fog_mode);
    world->fog_color = g_strdup(color != NULL ? color : "#101418");
    world->fog_mode = g_strdup(mode != NULL ? mode : "linear");
    world->fog_start = start;
    world->fog_end = end;
    world->fog_density = density;
    (void) face;
}

void graphics_world_set_sky(GraphicsWorld *world, gboolean present, const char *color,
                            const char *const faces[6])
{
    int face;
    if (world == NULL) return;
    world->has_sky = present ? TRUE : FALSE;
    world->sky_is_faces = faces != NULL ? TRUE : FALSE;
    g_free(world->sky_color);
    world->sky_color = g_strdup(color != NULL ? color : "");
    for (face = 0; face < 6; face++) {
        g_free(world->sky_faces[face]);
        world->sky_faces[face] = faces != NULL && faces[face] != NULL ? g_strdup(faces[face]) : NULL;
    }
}

void graphics_world_set_quality(GraphicsWorld *world, gboolean shadows)
{
    if (world != NULL) world->shadows = shadows ? TRUE : FALSE;
}

gboolean graphics_world_shadows(const GraphicsWorld *world)
{
    return world != NULL ? world->shadows : TRUE;
}

gboolean graphics_world_has_fog(const GraphicsWorld *world)
{
    return world != NULL && world->has_fog;
}

gboolean graphics_world_has_sky(const GraphicsWorld *world)
{
    return world != NULL && world->has_sky;
}

typedef struct {
    char *mesh_key;
    char *material_key;
    gboolean transparent;
    gboolean skinned;
    GPtrArray *instances;
} MeshCallGroup;

static char *material_call_key(const GraphicsMaterial *material)
{
    if (material == NULL) return g_strdup("");
    return g_strdup_printf("%s\x1f%s\x1f%s\x1f%s", material->shader, material->albedo,
                           material->blend, material->color);
}

static void append_mesh_key_parts(GString *out, const char *text)
{
    const char *cursor = text != NULL ? text : "";
    gboolean first = TRUE;
    while (TRUE) {
        const char *split = strchr(cursor, '\x1f');
        if (!first) g_string_append(out, "\\u0000");
        first = FALSE;
        if (split == NULL) {
            append_json_string(out, cursor);
            break;
        }
        {
            char *part = g_strndup(cursor, (gsize) (split - cursor));
            append_json_string(out, part);
            g_free(part);
        }
        cursor = split + 1;
    }
}

char *graphics_world_mesh_calls_json(GraphicsWorld *world)
{
    GPtrArray *visuals;
    GPtrArray *groups;
    GString *out;
    guint index, group_index;
    if (world == NULL) return g_strdup("[]");
    visuals = graphics_world_visuals(world);
    groups = g_ptr_array_new();
    for (index = 0; index < visuals->len; index++) {
        GraphicsVisual *visual = g_ptr_array_index(visuals, index);
        gboolean transparent;
        gboolean shared;
        char *mesh_key;
        char *material_key;
        MeshCallGroup *last = NULL;
        MeshCallGroup *group;
        if (visual->kind != GRAPHICS_PART_MESH) continue;
        transparent = visual->material != NULL && g_str_equal(visual->material->blend, "alpha") &&
            !(visual->material->cutoff > 0.0);
        shared = !transparent && !visual->skinned;
        mesh_key = visual->mesh != NULL ? g_strdup(visual->mesh_path != NULL ? visual->mesh_path : "")
            : g_strdup(visual->shape != NULL ? visual->shape : "box");
        material_key = material_call_key(visual->material);
        if (groups->len > 0) last = g_ptr_array_index(groups, groups->len - 1);
        if (shared && last != NULL && !last->transparent && !last->skinned &&
            g_str_equal(last->mesh_key, mesh_key) && g_str_equal(last->material_key, material_key)) {
            group = last;
        } else {
            group = g_new0(MeshCallGroup, 1);
            group->mesh_key = g_strdup(mesh_key);
            group->material_key = g_strdup(material_key);
            group->transparent = transparent;
            group->skinned = visual->skinned;
            group->instances = g_ptr_array_new();
            g_ptr_array_add(groups, group);
        }
        g_ptr_array_add(group->instances, visual);
        g_free(mesh_key);
        g_free(material_key);
    }
    out = g_string_new("[");
    for (group_index = 0; group_index < groups->len; group_index++) {
        MeshCallGroup *group = g_ptr_array_index(groups, group_index);
        gboolean shared = !group->transparent && !group->skinned;
        if (group_index > 0) g_string_append_c(out, ',');
        g_string_append(out, "{\"key\":");
        if (shared) {
            g_string_append_c(out, '"');
            {
                GString *escaped = g_string_new("");
                append_json_string(escaped, group->mesh_key);
                g_string_append_len(out, escaped->str + 1, (gssize) escaped->len - 2);
                g_string_free(escaped, TRUE);
            }
            g_string_append(out, "\\u0000");
            {
                const char *cursor = group->material_key;
                gboolean first = TRUE;
                while (TRUE) {
                    const char *split = strchr(cursor, '\x1f');
                    GString *escaped;
                    if (!first) g_string_append(out, "\\u0000");
                    first = FALSE;
                    escaped = g_string_new("");
                    if (split == NULL) append_json_string(escaped, cursor);
                    else {
                        char *part = g_strndup(cursor, (gsize) (split - cursor));
                        append_json_string(escaped, part);
                        g_free(part);
                    }
                    g_string_append_len(out, escaped->str + 1, (gssize) escaped->len - 2);
                    g_string_free(escaped, TRUE);
                    if (split == NULL) break;
                    cursor = split + 1;
                }
            }
            g_string_append_c(out, '"');
        } else {
            g_string_append(out, "\"\"");
        }
        g_string_append(out, ",\"mesh\":");
        append_json_string(out, group->mesh_key);
        g_string_append(out, ",\"material\":\"");
        {
            const char *cursor = group->material_key;
            gboolean first = TRUE;
            while (TRUE) {
                const char *split = strchr(cursor, '\x1f');
                GString *escaped;
                if (!first) g_string_append(out, "\\u0000");
                first = FALSE;
                escaped = g_string_new("");
                if (split == NULL) append_json_string(escaped, cursor);
                else {
                    char *part = g_strndup(cursor, (gsize) (split - cursor));
                    append_json_string(escaped, part);
                    g_free(part);
                }
                g_string_append_len(out, escaped->str + 1, (gssize) escaped->len - 2);
                g_string_free(escaped, TRUE);
                if (split == NULL) break;
                cursor = split + 1;
            }
        }
        g_string_append(out, "\",\"blend\":");
        append_json_string(out, group->transparent ? "alpha" : "opaque");
        g_string_append(out, ",\"instances\":[");
        for (index = 0; index < group->instances->len; index++) {
            GraphicsVisual *visual = g_ptr_array_index(group->instances, index);
            if (index > 0) g_string_append_c(out, ',');
            g_string_append(out, "{\"x\":"); append_json_number(out, visual->x);
            g_string_append(out, ",\"y\":"); append_json_number(out, visual->y);
            g_string_append(out, ",\"z\":"); append_json_number(out, visual->z);
            g_string_append(out, ",\"rotationX\":"); append_json_number(out, visual->rotation_x);
            g_string_append(out, ",\"rotationY\":"); append_json_number(out, visual->rotation_y);
            g_string_append(out, ",\"rotationZ\":"); append_json_number(out, visual->rotation_z);
            g_string_append(out, ",\"width\":"); append_json_number(out, visual->width);
            g_string_append(out, ",\"height\":"); append_json_number(out, visual->height);
            g_string_append(out, ",\"depth\":"); append_json_number(out, visual->depth);
            g_string_append(out, ",\"color\":"); append_json_string(out, visual->color != NULL ? visual->color : "#ffffff");
            g_string_append_c(out, '}');
        }
        g_string_append(out, "]}");
    }
    g_string_append_c(out, ']');
    for (group_index = 0; group_index < groups->len; group_index++) {
        MeshCallGroup *group = g_ptr_array_index(groups, group_index);
        g_free(group->mesh_key);
        g_free(group->material_key);
        g_ptr_array_free(group->instances, TRUE);
        g_free(group);
    }
    g_ptr_array_free(groups, TRUE);
    g_ptr_array_free(visuals, TRUE);
    return g_string_free(out, FALSE);
}

char *graphics_world_shadow_passes_json(GraphicsWorld *world)
{
    GArray *lights = g_array_new(FALSE, FALSE, sizeof(Pp13Light));
    gboolean depth = FALSE;
    guint index;
    pp13_gather_lights(world, lights);
    if (world == NULL || world->shadows) {
        for (index = 0; index < lights->len && index < 4; index++) {
            Pp13Light *light = &g_array_index(lights, Pp13Light, index);
            if (light->kind == 0 && light->shadow) {
                depth = TRUE;
                break;
            }
        }
    }
    g_array_free(lights, TRUE);
    if (depth) {
        return g_strdup("[{\"pass\":\"depth\",\"size\":1024,\"bias\":0.005,\"clamp\":50},"
                        "{\"pass\":\"color\",\"samples\":true}]");
    }
    return g_strdup("[{\"pass\":\"color\"}]");
}

double graphics_world_fog_factor(GraphicsWorld *world, double distance)
{
    double t;
    if (world == NULL || !world->has_fog) return 0.0;
    if (world->fog_mode != NULL && g_str_equal(world->fog_mode, "exp")) {
        double density = world->fog_density;
        return 1.0 - exp(-density * distance);
    }
    if (world->fog_end == world->fog_start) {
        return distance >= world->fog_end ? 1.0 : 0.0;
    }
    t = (distance - world->fog_start) / (world->fog_end - world->fog_start);
    if (t < 0.0) return 0.0;
    if (t > 1.0) return 1.0;
    return t;
}

char *graphics_world_render_info_json(GraphicsWorld *world)
{
    GString *out = g_string_new("{\"fog\":");
    int face;
    if (world == NULL || !world->has_fog) {
        g_string_append(out, "null");
    } else {
        g_string_append(out, "{\"color\":");
        append_json_string(out, world->fog_color != NULL ? world->fog_color : "#101418");
        g_string_append(out, ",\"mode\":");
        append_json_string(out, world->fog_mode != NULL ? world->fog_mode : "linear");
        g_string_append(out, ",\"start\":");
        append_json_number(out, world->fog_start);
        g_string_append(out, ",\"end\":");
        append_json_number(out, world->fog_end);
        g_string_append(out, ",\"density\":");
        append_json_number(out, world->fog_density);
        g_string_append_c(out, '}');
    }
    g_string_append(out, ",\"sky\":");
    if (world == NULL || !world->has_sky) {
        g_string_append(out, "null");
    } else if (world->sky_is_faces) {
        g_string_append(out, "{\"faces\":[");
        for (face = 0; face < 6; face++) {
            if (face > 0) g_string_append_c(out, ',');
            append_json_string(out, world->sky_faces[face] != NULL ? world->sky_faces[face] : "");
        }
        g_string_append(out, "]}");
    } else {
        append_json_string(out, world->sky_color != NULL ? world->sky_color : "");
    }
    g_string_append(out, ",\"quality\":{\"shadows\":");
    g_string_append(out, world == NULL || world->shadows ? "true" : "false");
    g_string_append(out, "}}");
    return g_string_free(out, FALSE);
}

gboolean graphics_world_fog_rgb(GraphicsWorld *world, float rgb[3])
{
    double parsed[3];
    if (world == NULL || !world->has_fog) return FALSE;
    pp13_parse_rgb(world->fog_color != NULL ? world->fog_color : "#101418", parsed);
    rgb[0] = (float) parsed[0];
    rgb[1] = (float) parsed[1];
    rgb[2] = (float) parsed[2];
    return TRUE;
}

gboolean graphics_world_sky_rgb(GraphicsWorld *world, float rgb[3])
{
    double parsed[3];
    if (world == NULL || !world->has_sky || world->sky_is_faces) return FALSE;
    if (world->sky_color == NULL || world->sky_color[0] != '#' || strlen(world->sky_color) < 7) return FALSE;
    pp13_parse_rgb(world->sky_color, parsed);
    rgb[0] = (float) parsed[0];
    rgb[1] = (float) parsed[1];
    rgb[2] = (float) parsed[2];
    return TRUE;
}

char *graphics_world_logs_json(GraphicsWorld *world)
{
    GString *out = g_string_new("[");
    guint index;
    for (index = 0; world != NULL && world->logs != NULL && index < world->logs->len; index++) {
        if (index > 0) g_string_append_c(out, ',');
        append_json_string(out, g_ptr_array_index(world->logs, index));
    }
    g_string_append_c(out, ']');
    return g_string_free(out, FALSE);
}
static GPtrArray *slice_visuals(GraphicsWorld *world, WorldNode *node, GraphicsPart *part,
                                const char *id);

static char *lod_mesh_path(WorldNode *node, const GraphicsPose *pose, const GraphicsCamera *camera)
{
    guint part_index;
    for (part_index = 0; part_index < node->parts->len; part_index++) {
        GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
        JsonNode *levels_node;
        JsonArray *levels;
        guint index, count;
        double distance;
        char *best = NULL;
        double best_distance = 0.0;
        const char *chosen = NULL;
        if (!part->enabled || part->record == NULL || !part_type_is(part, "lod")) continue;
        if (!json_object_has_member(part->record, "levels")) continue;
        levels_node = json_object_get_member(part->record, "levels");
        if (!JSON_NODE_HOLDS_ARRAY(levels_node)) continue;
        levels = json_node_get_array(levels_node);
        count = json_array_get_length(levels);
        if (count == 0) continue;
        distance = sqrt((pose->x - camera->x) * (pose->x - camera->x) +
                        (pose->y - camera->y) * (pose->y - camera->y) +
                        (pose->z - camera->z) * (pose->z - camera->z));
        for (index = 0; index < count; index++) {
            JsonNode *level_node = json_array_get_element(levels, index);
            JsonObject *level;
            const char *mesh;
            double level_distance;
            if (level_node == NULL || !JSON_NODE_HOLDS_OBJECT(level_node)) continue;
            level = json_node_get_object(level_node);
            if (!json_object_has_member(level, "mesh")) continue;
            mesh = json_object_get_string_member_with_default(level, "mesh", "");
            if (mesh == NULL || mesh[0] == '\0') continue;
            level_distance = json_object_has_member(level, "distance")
                ? json_object_get_double_member_with_default(level, "distance", 0.0) : 0.0;
            if (best == NULL || level_distance > best_distance) {
                g_free(best);
                best = g_strdup(mesh);
                best_distance = level_distance;
            }
        }
        if (best == NULL) continue;
        chosen = NULL;
        for (index = 0; index < count; index++) {
            JsonNode *level_node = json_array_get_element(levels, index);
            JsonObject *level;
            const char *mesh;
            double level_distance;
            if (level_node == NULL || !JSON_NODE_HOLDS_OBJECT(level_node)) continue;
            level = json_node_get_object(level_node);
            if (!json_object_has_member(level, "mesh")) continue;
            mesh = json_object_get_string_member_with_default(level, "mesh", "");
            if (mesh == NULL || mesh[0] == '\0') continue;
            level_distance = json_object_has_member(level, "distance")
                ? json_object_get_double_member_with_default(level, "distance", 0.0) : 0.0;
            if (level_distance > distance) { chosen = mesh; break; }
            if (level_distance == best_distance) chosen = mesh;
        }
        if (chosen == NULL) chosen = best;
        {
            char *result = g_strdup(chosen);
            g_free(best);
            return result;
        }
    }
    return NULL;
}

static void append_lod_visual(GraphicsWorld *world, WorldNode *node, const GraphicsPose *pose,
                              const GraphicsCamera *camera, GPtrArray *meshes)
{
    char *chosen = lod_mesh_path(node, pose, camera);
    GraphicsVisual *visual;
    if (chosen == NULL) return;
    visual = g_new0(GraphicsVisual, 1);
    visual->kind = GRAPHICS_PART_MESH;
    visual->id = g_strdup_printf("%s#lod", node->id);
    visual->shape = g_strdup("box");
    visual->x = pose->x; visual->y = pose->y; visual->z = pose->z;
    visual->width = pose->scale_x; visual->height = pose->scale_y; visual->depth = pose->scale_z;
    visual->rotation = pose->rotation;
    visual->rotation_x = pose->rotation_x; visual->rotation_y = pose->rotation_y; visual->rotation_z = pose->rotation_z;
    visual->color = g_strdup("#ffffff");
    visual->space_name = g_strdup("world");
    visual->mesh_path = chosen;
    visual->material_path = g_strdup("");
    visual->mesh = mesh3d_lookup(world, chosen);
    visual->part = -1;
    g_ptr_array_add(meshes, visual);
}

static void skin_pose_matrix(const GraphicsPose *pose, double out[16])
{
    const double rad = 3.14159265358979323846 / 180.0;
    double cx = cos(pose->rotation_x * rad), sx = sin(pose->rotation_x * rad);
    double cy = cos(pose->rotation_y * rad), sy = sin(pose->rotation_y * rad);
    double cz = cos(pose->rotation_z * rad), sz = sin(pose->rotation_z * rad);
    double r00 = cz * cy, r01 = cz * sy * sx - sz * cx, r02 = cz * sy * cx + sz * sx;
    double r10 = sz * cy, r11 = sz * sy * sx + cz * cx, r12 = sz * sy * cx - cz * sx;
    double r20 = -sy, r21 = cy * sx, r22 = cy * cx;
    out[0] = r00 * pose->scale_x; out[1] = r01 * pose->scale_y; out[2] = r02 * pose->scale_z; out[3] = pose->x;
    out[4] = r10 * pose->scale_x; out[5] = r11 * pose->scale_y; out[6] = r12 * pose->scale_z; out[7] = pose->y;
    out[8] = r20 * pose->scale_x; out[9] = r21 * pose->scale_y; out[10] = r22 * pose->scale_z; out[11] = pose->z;
    out[12] = 0.0; out[13] = 0.0; out[14] = 0.0; out[15] = 1.0;
}

static void skin_multiply(const double left[16], const double right[16], double out[16])
{
    int row, col, k;
    for (row = 0; row < 4; row++) {
        for (col = 0; col < 4; col++) {
            double sum = 0.0;
            for (k = 0; k < 4; k++) sum += left[row * 4 + k] * right[k * 4 + col];
            out[row * 4 + col] = sum;
        }
    }
}

static void deform_skin_visual(GraphicsWorld *world, const GraphicsPart *part, GraphicsVisual *visual)
{
    const GraphicsMesh3d *mesh = visual->mesh;
    GraphicsMeshSkin *skin = visual->mesh_path != NULL
        ? g_hash_table_lookup(world->mesh_skins, visual->mesh_path) : NULL;
    JsonArray *bone_ids = NULL;
    double palette[64][16];
    gboolean valid[64] = { 0 };
    guint index;
    int item;
    if (part != NULL && part->record != NULL &&
        json_object_has_member(part->record, "bones") &&
        JSON_NODE_HOLDS_ARRAY(json_object_get_member(part->record, "bones"))) {
        bone_ids = json_node_get_array(json_object_get_member(part->record, "bones"));
    }
    if (mesh == NULL || skin == NULL || skin->bones == NULL) return;
    for (index = 0; index < skin->bones->len && index < 64; index++) {
        GraphicsSkinBone *bone = g_ptr_array_index(skin->bones, index);
        const char *bone_id = bone_ids != NULL && index < json_array_get_length(bone_ids)
            ? json_array_get_string_element(bone_ids, index) : NULL;
        WorldNode *bone_node;
        GraphicsPose bone_pose;
        double world_matrix[16], product[16];
        if (bone_id == NULL || bone_id[0] == '\0') continue;
        bone_node = lookup_node(world, bone_id);
        if (bone_node == NULL || bone_node->removing) continue;
        bone_pose = world_pose(world, bone_node);
        skin_pose_matrix(&bone_pose, world_matrix);
        skin_multiply(world_matrix, bone->inverse_bind, product);
        memcpy(palette[index], product, sizeof product);
        valid[index] = TRUE;
    }
    visual->skin_vertices = g_array_sized_new(FALSE, FALSE, sizeof(float),
        (guint) mesh->render_vertex_count * 6u);
    for (item = 0; item < (int) mesh->render_vertex_count; item++) {
        int source = mesh->indices != NULL && item < (int) mesh->index_count ? mesh->indices[item] : item;
        double px = mesh->render_vertices[item * 6];
        double py = mesh->render_vertices[item * 6 + 1];
        double pz = mesh->render_vertices[item * 6 + 2];
        double rx = 0.0, ry = 0.0, rz = 0.0;
        float vertex[6];
        int channel;
        for (channel = 0; channel < 4; channel++) {
            int joint = source < skin->vertex_count || (guint) source < (guint) skin->vertex_count
                ? skin->joints[source * 4 + channel] : 0;
            double weight = source < skin->vertex_count
                ? skin->weights[source * 4 + channel] : (channel == 0 ? 1.0 : 0.0);
            const double *matrix;
            if (joint < 0 || joint >= 64 || !valid[joint]) continue;
            matrix = palette[joint];
            rx += weight * (matrix[0] * px + matrix[1] * py + matrix[2] * pz + matrix[3]);
            ry += weight * (matrix[4] * px + matrix[5] * py + matrix[6] * pz + matrix[7]);
            rz += weight * (matrix[8] * px + matrix[9] * py + matrix[10] * pz + matrix[11]);
        }
        vertex[0] = (float) rx; vertex[1] = (float) ry; vertex[2] = (float) rz;
        vertex[3] = mesh->render_vertices[item * 6 + 3];
        vertex[4] = mesh->render_vertices[item * 6 + 4];
        vertex[5] = mesh->render_vertices[item * 6 + 5];
        g_array_append_vals(visual->skin_vertices, vertex, 6);
    }
}

static GraphicsVisual *visual_from(GraphicsWorld *world, WorldNode *node, GraphicsPart *part,
                                   int index, int count)
{
    GraphicsPose pose = world_pose(world, node);
    GraphicsVisual *visual = g_new0(GraphicsVisual, 1);
    visual->kind = part->kind;
    visual->id = count == 1 ? g_strdup(node->id) : g_strdup_printf("%s#%d", node->id, index);
    visual->part = -1;
    visual->u1 = 1.0;
    visual->v1 = 1.0;
    visual->x = pose.x;
    visual->y = pose.y;
    visual->z = pose.z;
    visual->rotation = pose.rotation;
    visual->rotation_x = pose.rotation_x;
    visual->rotation_y = pose.rotation_y;
    visual->rotation_z = pose.rotation_z;
    visual->space_name = g_strdup("screen");
    if (part->kind == GRAPHICS_PART_SPRITE) {
        visual->width = part->width * pose.scale_x;
        visual->height = part->height * pose.scale_y;
        visual->anchor_x = part->anchor_x;
        visual->anchor_y = part->anchor_y;
        visual->circle = part->circle;
        visual->color = g_strdup(part->color != NULL ? part->color : "#ffffff");
        visual->image = g_strdup(part->image != NULL ? part->image : "");
        decorate_sprite(world, part, &pose, visual);
        if (audio_flag(part, "lit", FALSE) &&
            !g_str_equal(audio_text(part, "space", "screen"), "screen")) {
            char tinted[16];
            pp13_lit_color(world, part->color != NULL ? part->color : "#ffffff",
                           pose.x, pose.y, pose.z, tinted, sizeof tinted);
            g_free(visual->color);
            visual->color = g_strdup(tinted);
        }
    } else {
        const char *mesh_path = audio_text(part, "mesh", "");
        const char *material_path = audio_text(part, "material", "");
        visual->shape = g_strdup(part->shape != NULL ? part->shape : "box");
        visual->width = part->width * pose.scale_x;
        visual->height = part->height * pose.scale_y;
        visual->depth = part->depth * pose.scale_z;
        visual->color = g_strdup(part->color != NULL ? part->color : "#ffffff");
        visual->mesh_path = g_strdup(mesh_path != NULL ? mesh_path : "");
        visual->material_path = g_strdup(material_path != NULL ? material_path : "");
        /* Borrowed pointers stay valid while the world owns the assets. */
        visual->mesh = mesh3d_lookup(world, mesh_path);
        visual->material = graphics_world_material(world, material_path);
        if (part_is_type(part, "skin")) {
            visual->skinned = TRUE;
            deform_skin_visual(world, part, visual);
        }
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
    g_free(visual->mesh_path);
    g_free(visual->material_path);
    g_free(visual->shape);
    g_free(visual->tag);
    g_free(visual->space_name);
    if (visual->skin_vertices != NULL) g_array_free(visual->skin_vertices, TRUE);
    g_free(visual);
}

typedef struct {
    double u0, v0, u1, v1;
} SpriteWindow;

static SpriteWindow sprite_window(GraphicsWorld *world, const char *image, const char *frame,
                                  gboolean *from_catalog)
{
    SpriteWindow window = { 0.0, 0.0, 1.0, 1.0 };
    const char *raw = image != NULL ? image : "";
    const char *hash = strchr(raw, '#');
    const char *named = "";
    char *path = NULL;
    char *key = NULL;
    GraphicsSpriteRect *rect = NULL;
    *from_catalog = FALSE;
    if (frame != NULL && frame[0] != '\0') named = frame;
    else if (hash != NULL) named = hash + 1;
    if (named[0] == '\0') return window;
    if (hash != NULL) path = g_strndup(raw, (gsize) (hash - raw));
    else path = g_strdup(raw);
    key = g_strdup_printf("%s#%s", path, named);
    rect = g_hash_table_lookup(world->sprites, key);
    if (rect == NULL) rect = g_hash_table_lookup(world->sprites, raw);
    if (rect != NULL) {
        window.u0 = rect->u0;
        window.v0 = rect->v0;
        window.u1 = rect->u1;
        window.v1 = rect->v1;
        *from_catalog = TRUE;
    }
    g_free(path);
    g_free(key);
    return window;
}

static GraphicsSpriteRect *texture_pixels(GraphicsWorld *world, const char *image)
{
    const char *raw = image != NULL ? image : "";
    const char *hash = strchr(raw, '#');
    char *path;
    GraphicsSpriteRect *rect;
    if (hash != NULL) path = g_strndup(raw, (gsize) (hash - raw));
    else path = g_strdup(raw);
    rect = g_hash_table_lookup(world->sprites, path);
    if (rect == NULL || !rect->has_size || !(rect->tex_width > 0.0) || !(rect->tex_height > 0.0)) {
        rect = g_hash_table_lookup(world->sprites, raw);
    }
    g_free(path);
    if (rect == NULL || !rect->has_size || !(rect->tex_width > 0.0) || !(rect->tex_height > 0.0)) {
        return NULL;
    }
    return rect;
}

static SpriteWindow flip_window(SpriteWindow window, gboolean flip_x, gboolean flip_y)
{
    if (flip_x) {
        double u0 = window.u0;
        window.u0 = window.u1;
        window.u1 = u0;
    }
    if (flip_y) {
        double v0 = window.v0;
        window.v0 = window.v1;
        window.v1 = v0;
    }
    return window;
}

static SpriteWindow tile_window(SpriteWindow window, double width, double height,
                                const GraphicsSpriteRect *pixels)
{
    double span_u = fabs(window.u1 - window.u0);
    double span_v = fabs(window.v1 - window.v0);
    double frame_w = span_u * pixels->tex_width;
    double frame_h = span_v * pixels->tex_height;
    double u0;
    double v0;
    if (!(frame_w > 0.0) || !(frame_h > 0.0)) return window;
    u0 = window.u0 < window.u1 ? window.u0 : window.u1;
    v0 = window.v0 < window.v1 ? window.v0 : window.v1;
    window.u0 = u0;
    window.v0 = v0;
    window.u1 = u0 + span_u * (width / frame_w);
    window.v1 = v0 + span_v * (height / frame_h);
    return window;
}

static void apply_window(GraphicsVisual *visual, SpriteWindow window)
{
    visual->u0 = window.u0;
    visual->v0 = window.v0;
    visual->u1 = window.u1;
    visual->v1 = window.v1;
    visual->has_uv = TRUE;
}

static gboolean world_space_name(const char *space)
{
    return space != NULL && g_str_equal(space, "world");
}

static void decorate_sprite(GraphicsWorld *world, GraphicsPart *part, const GraphicsPose *pose,
                            GraphicsVisual *visual)
{
    gboolean catalog = FALSE;
    SpriteWindow window = sprite_window(world, part->image, part->frame, &catalog);
    gboolean named = (part->frame != NULL && part->frame[0] != '\0') ||
        (part->image != NULL && strchr(part->image, '#') != NULL);
    GraphicsSpriteRect *pixels = texture_pixels(world, part->image);
    gboolean world_space = world_space_name(part->space_name);
    gboolean computed = catalog;
    g_free(visual->space_name);
    visual->space_name = g_strdup(world_space ? "world" : "screen");
    visual->tile = part->tile;
    visual->rotation = world_space ? pose->rotation_z : pose->rotation;
    visual->part = -1;
    if (part->tile && pixels != NULL) {
        window = tile_window(window, visual->width, visual->height, pixels);
        computed = TRUE;
    }
    if (!computed && named) {
        visual->has_uv = FALSE;
        visual->flip_x = part->flip_x;
        visual->flip_y = part->flip_y;
        visual->u0 = 0.0;
        visual->v0 = 0.0;
        visual->u1 = 1.0;
        visual->v1 = 1.0;
        return;
    }
    apply_window(visual, flip_window(window, part->flip_x, part->flip_y));
    visual->flip_x = FALSE;
    visual->flip_y = FALSE;
}

static GraphicsVisual *slice_part(GraphicsWorld *world, WorldNode *node, GraphicsPart *part,
                                  const char *id, const GraphicsPose *pose, int row, int column,
                                  double x, double y, double width, double height, double spin,
                                  SpriteWindow uv)
{
    GraphicsVisual *visual = g_new0(GraphicsVisual, 1);
    gboolean world_space = world_space_name(part->space_name);
    visual->kind = GRAPHICS_PART_SPRITE;
    visual->id = g_strdup(id);
    visual->x = x;
    visual->y = y;
    visual->z = pose->z;
    visual->width = width;
    visual->height = height;
    visual->rotation = spin;
    visual->anchor_x = 0.5;
    visual->anchor_y = 0.5;
    visual->circle = part->circle;
    visual->color = g_strdup(part->color != NULL ? part->color : "#ffffff");
    visual->image = g_strdup(part->image != NULL ? part->image : "");
    visual->tag = g_strdup(node->tag != NULL ? node->tag : "");
    visual->layer = node->layer;
    visual->space_name = g_strdup(world_space ? "world" : "screen");
    visual->tile = FALSE;
    visual->sliced = TRUE;
    visual->part = row * 3 + column;
    apply_window(visual, flip_window(uv, part->flip_x, part->flip_y));
    return visual;
}

/* Nine quads, or NULL when the texture size is not known yet. */
static GPtrArray *slice_visuals(GraphicsWorld *world, WorldNode *node, GraphicsPart *part,
                                const char *id)
{
    GraphicsPose pose = world_pose(world, node);
    GraphicsSpriteRect *pixels = texture_pixels(world, part->image);
    gboolean catalog = FALSE;
    SpriteWindow raw;
    gboolean world_space;
    double width;
    double height;
    double left, right, top, bottom, mid_w, mid_h, edge_x, edge_y, spin;
    double columns[3], rows[3], column_width[3], row_height[3];
    double u_span, v_span, u_left, u_right, v_top, v_bottom;
    double u_cols[3][2], v_rows[3][2];
    GPtrArray *records;
    int row, column;
    if (!part->has_slice || pixels == NULL) return NULL;
    raw = sprite_window(world, part->image, part->frame, &catalog);
    world_space = world_space_name(part->space_name);
    width = part->width * pose.scale_x;
    height = part->height * pose.scale_y;
    left = part->slice_left;
    right = part->slice_right;
    top = part->slice_top;
    bottom = part->slice_bottom;
    if (left + right > width && left + right > 0.0) {
        double fit = width / (left + right);
        left *= fit;
        right *= fit;
    }
    if (top + bottom > height && top + bottom > 0.0) {
        double fit = height / (top + bottom);
        top *= fit;
        bottom *= fit;
    }
    mid_w = width - left - right;
    if (mid_w < 0.0) mid_w = 0.0;
    mid_h = height - top - bottom;
    if (mid_h < 0.0) mid_h = 0.0;
    edge_x = pose.x - part->anchor_x * width;
    edge_y = world_space ? pose.y + part->anchor_y * height : pose.y - part->anchor_y * height;
    columns[0] = left / 2.0;
    columns[1] = left + mid_w / 2.0;
    columns[2] = left + mid_w + right / 2.0;
    rows[0] = top / 2.0;
    rows[1] = top + mid_h / 2.0;
    rows[2] = top + mid_h + bottom / 2.0;
    column_width[0] = left;
    column_width[1] = mid_w;
    column_width[2] = right;
    row_height[0] = top;
    row_height[1] = mid_h;
    row_height[2] = bottom;
    u_span = raw.u1 - raw.u0;
    v_span = raw.v1 - raw.v0;
    u_left = raw.u0 + (part->slice_left / pixels->tex_width) * u_span;
    u_right = raw.u1 - (part->slice_right / pixels->tex_width) * u_span;
    v_top = raw.v0 + (part->slice_top / pixels->tex_height) * v_span;
    v_bottom = raw.v1 - (part->slice_bottom / pixels->tex_height) * v_span;
    u_cols[0][0] = raw.u0;
    u_cols[0][1] = u_left;
    u_cols[1][0] = u_left;
    u_cols[1][1] = u_right;
    u_cols[2][0] = u_right;
    u_cols[2][1] = raw.u1;
    v_rows[0][0] = raw.v0;
    v_rows[0][1] = v_top;
    v_rows[1][0] = v_top;
    v_rows[1][1] = v_bottom;
    v_rows[2][0] = v_bottom;
    v_rows[2][1] = raw.v1;
    spin = world_space ? pose.rotation_z : pose.rotation;
    records = g_ptr_array_new();
    for (row = 0; row < 3; row++) {
        for (column = 0; column < 3; column++) {
            double local_x = edge_x + columns[column];
            double local_y = world_space ? edge_y - rows[row] : edge_y + rows[row];
            double turned_x = 0.0;
            double turned_y = 0.0;
            SpriteWindow uv;
            rotate2(local_x - pose.x, local_y - pose.y, spin, &turned_x, &turned_y);
            uv.u0 = u_cols[column][0];
            uv.v0 = v_rows[row][0];
            uv.u1 = u_cols[column][1];
            uv.v1 = v_rows[row][1];
            g_ptr_array_add(records, slice_part(world, node, part, id, &pose, row, column,
                                                pose.x + turned_x, pose.y + turned_y,
                                                column_width[column], row_height[row], spin, uv));
        }
    }
    return records;
}

void graphics_world_note_texture_size(GraphicsWorld *world, const char *key,
                                     double width, double height)
{
    GraphicsSpriteRect *rect;
    if (world == NULL || key == NULL || key[0] == '\0') return;
    if (!(width > 0.0) || !(height > 0.0)) return;
    rect = g_hash_table_lookup(world->sprites, key);
    if (rect == NULL) {
        rect = g_new0(GraphicsSpriteRect, 1);
        rect->u1 = 1.0;
        rect->v1 = 1.0;
        rect->tex_width = width;
        rect->tex_height = height;
        rect->has_size = TRUE;
        g_hash_table_insert(world->sprites, g_strdup(key), rect);
        return;
    }
    if (!rect->has_size || !(rect->tex_width > 0.0) || !(rect->tex_height > 0.0)) {
        rect->tex_width = width;
        rect->tex_height = height;
        rect->has_size = TRUE;
    }
}

void graphics_world_visit_sprite_images(GraphicsWorld *world,
                                       void (*visit)(const char *image, gpointer user),
                                       gpointer user)
{
    guint index;
    if (world == NULL || visit == NULL) return;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            if (part->kind != GRAPHICS_PART_SPRITE || part->image == NULL || part->image[0] == '\0') {
                continue;
            }
            visit(part->image, user);
        }
    }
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

typedef struct {
    double x, y, width, height;
    gboolean y_down;
} HudRect;

typedef struct {
    double x, y, width, height;
    double u0, v0, u1, v1;
} HudGlyph;

static gboolean hud_number(JsonObject *record, const char *name, double *out)
{
    JsonNode *node = json_object_get_member(record, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return FALSE;
    if (json_node_get_value_type(node) == G_TYPE_INT64) {
        *out = (double) json_node_get_int(node);
        return TRUE;
    }
    if (json_node_get_value_type(node) == G_TYPE_DOUBLE) {
        *out = json_node_get_double(node);
        return TRUE;
    }
    return FALSE;
}

static double hud_number_or(JsonObject *record, const char *name, double fallback)
{
    double value = fallback;
    return hud_number(record, name, &value) ? value : fallback;
}

static gboolean hud_bool(JsonObject *record, const char *name, gboolean *out)
{
    JsonNode *node = json_object_get_member(record, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return FALSE;
    if (json_node_get_value_type(node) != G_TYPE_BOOLEAN) return FALSE;
    *out = json_node_get_boolean(node);
    return TRUE;
}

static gboolean hud_bool_or(JsonObject *record, const char *name, gboolean fallback)
{
    gboolean value = fallback;
    return hud_bool(record, name, &value) ? value : fallback;
}

static const char *hud_string(JsonObject *record, const char *name, const char *fallback)
{
    JsonNode *node = json_object_get_member(record, name);
    const char *text;
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_STRING) return fallback;
    text = json_node_get_string(node);
    return text != NULL ? text : fallback;
}

static void hud_point(JsonObject *record, const char *name, double *x, double *y,
                      double default_x, double default_y)
{
    JsonNode *node = json_object_get_member(record, name);
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) {
        *x = default_x;
        *y = default_y;
        return;
    }
    *x = hud_number_or(json_node_get_object(node), "x", default_x);
    *y = hud_number_or(json_node_get_object(node), "y", default_y);
}

static gboolean hud_size(JsonObject *record, double *width, double *height)
{
    JsonNode *node = json_object_get_member(record, "size");
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) return FALSE;
    *width = hud_number_or(json_node_get_object(node), "width", 0.0);
    *height = hud_number_or(json_node_get_object(node), "height", 0.0);
    return *width > 0.0 && *height > 0.0;
}

static HudRect hud_layout_rect(const HudRect *parent, const GraphicsPart *part, gboolean y_down)
{
    JsonObject *record = part->record;
    double min_x, min_y, max_x, max_y, pivot_x, pivot_y;
    double left, right, top, bottom, width, height;
    HudRect result;
    hud_point(record, "anchorMin", &min_x, &min_y, 0.0, 0.0);
    hud_point(record, "anchorMax", &max_x, &max_y, 0.0, 0.0);
    hud_point(record, "pivot", &pivot_x, &pivot_y, 0.5, 0.5);
    left = hud_number_or(record, "left", 0.0);
    right = hud_number_or(record, "right", 0.0);
    top = hud_number_or(record, "top", 0.0);
    bottom = hud_number_or(record, "bottom", 0.0);
    width = hud_number_or(record, "width", 100.0);
    height = hud_number_or(record, "height", 100.0);
    if (min_x == max_x && min_y == max_y) {
        double anchor_x = parent->x + min_x * parent->width;
        double anchor_y = parent->y + min_y * parent->height;
        double pivot_x_pos = anchor_x + left;
        double pivot_y_pos = anchor_y + (y_down ? -bottom : bottom);
        result.x = pivot_x_pos - pivot_x * width;
        result.y = y_down ? pivot_y_pos - pivot_y * height
                          : pivot_y_pos - (1.0 - pivot_y) * height;
        result.width = width;
        result.height = height;
    } else {
        double x0 = parent->x + min_x * parent->width + left;
        double x1 = parent->x + max_x * parent->width - right;
        double y0 = parent->y + min_y * parent->height + (y_down ? top : bottom);
        double y1 = parent->y + max_y * parent->height - (y_down ? bottom : top);
        result.x = x0;
        result.y = y0;
        result.width = x1 - x0;
        result.height = y1 - y0;
    }
    result.y_down = y_down;
    return result;
}

static HudRect hud_canvas_frame(GraphicsWorld *world, const GraphicsPart *canvas)
{
    HudRect rect;
    gboolean safe = FALSE;
    const char *mode = hud_string(canvas->record, "mode", "overlay");
    rect.x = 0.0;
    rect.y = 0.0;
    if (!hud_size(canvas->record, &rect.width, &rect.height)) {
        rect.width = world->viewport_width;
        rect.height = world->viewport_height;
    }
    hud_bool(canvas->record, "safe", &safe);
    if (safe && !g_str_equal(mode, "world")) {
        rect.x += world->safe_left;
        rect.y += world->safe_top;
        rect.width -= world->safe_left + world->safe_right;
        rect.height -= world->safe_top + world->safe_bottom;
    }
    rect.y_down = !g_str_equal(mode, "world");
    return rect;
}

static gboolean part_type_is(const GraphicsPart *part, const char *type)
{
    return part->record != NULL && g_str_equal(hud_string(part->record, "type", ""), type);
}

static gboolean part_is_widget(const GraphicsPart *part)
{
    return part_type_is(part, "button") || part_type_is(part, "slider") ||
        part_type_is(part, "toggle");
}

static char *hud_action_source(JsonObject *record, const char *name)
{
    JsonNode *node;
    if (record == NULL || name == NULL || !json_object_has_member(record, name)) return NULL;
    node = json_object_get_member(record, name);
    if (node == NULL || json_node_is_null(node)) return NULL;
    if (JSON_NODE_HOLDS_VALUE(node) && json_node_get_value_type(node) == G_TYPE_STRING) {
        const char *text = json_node_get_string(node);
        return text != NULL && text[0] != '\0' ? g_strdup(text) : NULL;
    }
    if (JSON_NODE_HOLDS_OBJECT(node)) {
        JsonObject *obj = json_node_get_object(node);
        if (json_object_has_member(obj, "function")) {
            const char *fn = hud_string(obj, "function", "");
            if (fn[0] != '\0') return g_strdup_printf("%s()", fn);
        }
    }
    return NULL;
}

static HudRect *hud_layout_node(GraphicsWorld *world, const char *node_id)
{
    WorldNode *node = lookup_node(world, node_id);
    WorldNode *owner = NULL;
    const GraphicsPart *canvas = NULL;
    GPtrArray *chain = g_ptr_array_new_with_free_func(g_free);
    HudRect parent;
    HudRect result;
    guint index;
    gboolean has_rect = FALSE;
    if (node == NULL) {
        g_ptr_array_free(chain, TRUE);
        return NULL;
    }
    for (WorldNode *current = node; current != NULL;
         current = current->parent_id != NULL && current->parent_id[0] != '\0'
         ? lookup_node(world, current->parent_id) : NULL) {
        guint part_index;
        for (part_index = 0; current->parts != NULL && part_index < current->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(current->parts, part_index);
            if (part->enabled && part_type_is(part, "canvas")) {
                owner = current;
                canvas = part;
                break;
            }
        }
        if (canvas != NULL) break;
    }
    if (canvas == NULL) {
        g_ptr_array_free(chain, TRUE);
        return NULL;
    }
    for (WorldNode *current = node; current != NULL;
         current = current->parent_id != NULL && current->parent_id[0] != '\0'
         ? lookup_node(world, current->parent_id) : NULL) {
        g_ptr_array_insert(chain, 0, g_strdup(current->id));
        if (current == owner) break;
    }
    parent = hud_canvas_frame(world, canvas);
    result = parent;
    for (index = 0; index < chain->len; index++) {
        WorldNode *item = lookup_node(world, g_ptr_array_index(chain, index));
        guint part_index;
        for (part_index = 0; item != NULL && item->parts != NULL && part_index < item->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(item->parts, part_index);
            if (part->enabled && part_type_is(part, "rect")) {
                result = hud_layout_rect(&parent, part, parent.y_down);
                parent = result;
                has_rect = TRUE;
                break;
            }
        }
    }
    g_ptr_array_free(chain, TRUE);
    if (!has_rect) return NULL;
    {
        HudRect *out = g_new(HudRect, 1);
        *out = result;
        return out;
    }
}

static gboolean hud_point_in(const HudRect *rect, double x, double y)
{
    return x >= rect->x && x <= rect->x + rect->width &&
        y >= rect->y && y <= rect->y + rect->height;
}

static GraphicsPart *hud_widget_on(WorldNode *node, int *index_out)
{
    guint part_index;
    if (node == NULL || node->parts == NULL) return NULL;
    for (part_index = 0; part_index < node->parts->len; part_index++) {
        GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
        if (part->enabled && part_is_widget(part)) {
            if (index_out != NULL) *index_out = (int) part_index;
            return part;
        }
    }
    return NULL;
}

static WorldNode *hud_front_widget(GraphicsWorld *world, double x, double y,
                                   GraphicsPart **part_out, int *index_out, HudRect *rect_out)
{
    WorldNode *found_node = NULL;
    GraphicsPart *found_part = NULL;
    int found_index = -1;
    HudRect found_rect;
    guint index;
    memset(&found_rect, 0, sizeof found_rect);
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        int widget_index = -1;
        GraphicsPart *widget;
        HudRect *rect;
        if (node == NULL || node->removing || !node_active(world, node)) continue;
        widget = hud_widget_on(node, &widget_index);
        if (widget == NULL) continue;
        rect = hud_layout_node(world, node->id);
        if (rect == NULL) continue;
        if (hud_point_in(rect, x, y)) {
            found_node = node;
            found_part = widget;
            found_index = widget_index;
            found_rect = *rect;
        }
        g_free(rect);
    }
    if (found_node == NULL) return NULL;
    *part_out = found_part;
    if (index_out != NULL) *index_out = found_index;
    *rect_out = found_rect;
    return found_node;
}

static char *hud_js_number(double value)
{
    char buffer[64];
    if (isnan(value)) return g_strdup("NaN");
    if (isinf(value)) return g_strdup(value > 0.0 ? "Infinity" : "-Infinity");
    if (value == 0.0) return g_strdup("0");
    if (value == floor(value) && fabs(value) < 1e15) {
        g_snprintf(buffer, sizeof buffer, "%lld", (long long) value);
        return g_strdup(buffer);
    }
    return g_strdup(g_ascii_formatd(buffer, sizeof buffer, "%.15g", value));
}

static void queue_call_extra(GraphicsWorld *world, const char *source, gboolean drops,
                             const char *type, const char *target_id, const char *extra_json)
{
    WorldCall *call = g_new0(WorldCall, 1);
    call->source = g_strdup(source != NULL ? source : "");
    call->drops = drops;
    call->type = g_strdup(type != NULL ? type : "");
    call->target_id = g_strdup(target_id != NULL ? target_id : "");
    call->time = world->time;
    call->dt = event_dt(world, type);
    if (extra_json != NULL && extra_json[0] != '\0') call->extra_json = g_strdup(extra_json);
    g_queue_push_tail(world->calls, call);
}

static void hud_write_slider(GraphicsWorld *world, WorldNode *node, GraphicsPart *part,
                             const HudRect *rect, double x)
{
    double span = rect->width;
    double ratio = span == 0.0 ? 0.0 : (x - rect->x) / span;
    double clamped = ratio < 0.0 ? 0.0 : ratio > 1.0 ? 1.0 : ratio;
    double min = hud_number_or(part->record, "min", 0.0);
    double max = hud_number_or(part->record, "max", 1.0);
    double value = min + (max - min) * clamped;
    char *source;
    json_object_set_double_member(part->record, "value", value);
    source = hud_action_source(part->record, "change");
    if (source != NULL) {
        char *num = hud_js_number(value);
        char *extra = g_strdup_printf("{\"value\":%s}", num);
        queue_call_extra(world, source, FALSE, "change", node->id, extra);
        g_free(extra);
        g_free(num);
        g_free(source);
    }
}

static void hud_press(GraphicsWorld *world, WorldNode *node, GraphicsPart *part,
                      const HudRect *rect, double x)
{
    const char *type = hud_string(part->record, "type", "");
    if (g_str_equal(type, "button")) {
        char *source = hud_action_source(part->record, "click");
        if (source != NULL) {
            queue_call(world, source, FALSE, "click", node->id, NULL);
            g_free(source);
        }
    } else if (g_str_equal(type, "slider")) {
        hud_write_slider(world, node, part, rect, x);
    }
}

static gboolean hud_offer_pointer(GraphicsWorld *world, const char *type,
                                  double x, double y, int pointer_id, gboolean *consumed_out)
{
    gpointer key = GINT_TO_POINTER(pointer_id + 1);
    *consumed_out = FALSE;
    if (g_str_equal(type, "down")) {
        GraphicsPart *widget = NULL;
        int widget_index = -1;
        HudRect rect;
        WorldNode *node = hud_front_widget(world, x, y, &widget, &widget_index, &rect);
        if (node == NULL || widget == NULL) return FALSE;
        hud_press(world, node, widget, &rect, x);
        if (hud_bool_or(widget->record, "blocks", TRUE)) {
            PointerGrab *grab = g_new0(PointerGrab, 1);
            grab->node_id = g_strdup(node->id);
            grab->index = widget_index;
            g_hash_table_insert(world->hud_grabs, key, grab);
            *consumed_out = TRUE;
        }
        return TRUE;
    }
    {
        PointerGrab *grab = g_hash_table_lookup(world->hud_grabs, key);
        WorldNode *node;
        GraphicsPart *widget;
        HudRect *rect;
        const char *wtype;
        if (grab == NULL) return FALSE;
        *consumed_out = TRUE;
        node = lookup_node(world, grab->node_id);
        widget = node != NULL && node->parts != NULL && grab->index >= 0 &&
            (guint) grab->index < node->parts->len
            ? g_ptr_array_index(node->parts, grab->index) : NULL;
        if (node == NULL || node->removing || !node_active(world, node) ||
            widget == NULL || !widget->enabled) {
            g_hash_table_remove(world->hud_grabs, key);
            return TRUE;
        }
        wtype = hud_string(widget->record, "type", "");
        rect = hud_layout_node(world, node->id);
        if (rect != NULL && g_str_equal(type, "move") && g_str_equal(wtype, "slider")) {
            hud_write_slider(world, node, widget, rect, x);
        }
        if (rect != NULL && g_str_equal(type, "up") && g_str_equal(wtype, "toggle") &&
            hud_point_in(rect, x, y)) {
            gboolean checked = !hud_bool_or(widget->record, "checked", FALSE);
            char *source;
            json_object_set_boolean_member(widget->record, "checked", checked);
            source = hud_action_source(widget->record, "change");
            if (source != NULL) {
                char *extra = g_strdup_printf("{\"value\":%s}", checked ? "true" : "false");
                queue_call_extra(world, source, FALSE, "change", node->id, extra);
                g_free(extra);
                g_free(source);
            }
        }
        g_free(rect);
        if (g_str_equal(type, "up") || g_str_equal(type, "cancel")) {
            g_hash_table_remove(world->hud_grabs, key);
        }
        return TRUE;
    }
}

static gboolean hud_utf8_next(const char *text, int *index, char *buffer, size_t length)
{
    unsigned char byte;
    size_t size;
    if (text[*index] == '\0') return FALSE;
    byte = (unsigned char) text[*index];
    if (byte < 0x80) size = 1;
    else if ((byte & 0xE0) == 0xC0) size = 2;
    else if ((byte & 0xF0) == 0xE0) size = 3;
    else size = 4;
    for (size_t offset = 1; offset < size; offset++) {
        if (text[*index + offset] == '\0') return FALSE;
    }
    if (length <= size) return FALSE;
    memcpy(buffer, text + *index, size);
    buffer[size] = '\0';
    *index += (int) size;
    return TRUE;
}

static void hud_layout_text(const JsonObject *font, const char *text, double size,
                            const char *align, gboolean has_anchor_x, double anchor_x,
                            double anchor_y, GArray *out)
{
    double font_size = hud_number_or((JsonObject *) font, "size", 16.0);
    double scale;
    double line_height;
    JsonObject *glyphs = NULL;
    char *copy = g_strdup(text != NULL ? text : "");
    char *line = copy;
    int line_count = 1;
    double *widths = NULL;
    double block_width = 0.0;
    double block_height;
    double ax, origin_x, origin_y;
    int index = 0;
    if (!(font_size > 0.0)) font_size = 16.0;
    scale = (size > 0.0 ? size : font_size) / font_size;
    line_height = hud_number_or((JsonObject *) font, "lineHeight", font_size);
    if (!(line_height > 0.0)) line_height = font_size;
    line_height *= scale;
    if (font != NULL && json_object_has_member((JsonObject *) font, "glyphs")) {
        JsonNode *glyphs_node = json_object_get_member((JsonObject *) font, "glyphs");
        if (glyphs_node != NULL && JSON_NODE_HOLDS_OBJECT(glyphs_node)) {
            glyphs = json_node_get_object(glyphs_node);
        }
    }
    while (copy[index] != '\0') {
        if (copy[index] == '\n') line_count++;
        index++;
    }
    widths = g_new0(double, (guint) line_count);
    line = copy;
    for (index = 0; index < line_count; index++) {
        double width = 0.0;
        char char_buffer[8];
        int offset = 0;
        while (line[offset] != '\0' && line[offset] != '\n') {
            double advance = font_size * 0.5;
            if (!hud_utf8_next(line, &offset, char_buffer, sizeof char_buffer)) break;
            if (glyphs != NULL && json_object_has_member(glyphs, char_buffer)) {
                JsonNode *glyph = json_object_get_member(glyphs, char_buffer);
                if (glyph != NULL && JSON_NODE_HOLDS_OBJECT(glyph)) {
                    double stored = hud_number_or(json_node_get_object(glyph), "advance", 0.0);
                    if (stored != 0.0) advance = stored;
                }
            }
            width += advance * scale;
        }
        widths[index] = width;
        if (width > block_width) block_width = width;
        line = strchr(line, '\n');
        if (line == NULL) break;
        line++;
    }
    block_height = line_count * line_height;
    ax = has_anchor_x ? anchor_x : (g_str_equal(align, "center") ? 0.5 : (g_str_equal(align, "right") ? 1.0 : 0.0));
    origin_x = ax == 0.0 ? 0.0 : -ax * block_width;
    origin_y = anchor_y == 0.0 ? 0.0 : -anchor_y * block_height;
    line = copy;
    for (index = 0; index < line_count; index++) {
        double x = origin_x;
        double y = origin_y + index * line_height;
        char char_buffer[8];
        int offset = 0;
        if (g_str_equal(align, "center")) x += (block_width - widths[index]) / 2.0;
        else if (g_str_equal(align, "right")) x += block_width - widths[index];
        while (line[offset] != '\0' && line[offset] != '\n') {
            double advance = font_size * 0.5;
            if (!hud_utf8_next(line, &offset, char_buffer, sizeof char_buffer)) break;
            if (glyphs != NULL && json_object_has_member(glyphs, char_buffer)) {
                JsonNode *glyph_node = json_object_get_member(glyphs, char_buffer);
                if (glyph_node != NULL && JSON_NODE_HOLDS_OBJECT(glyph_node)) {
                    JsonObject *glyph_object = json_node_get_object(glyph_node);
                    double stored = hud_number_or(glyph_object, "advance", 0.0);
                    double u0 = hud_number_or(glyph_object, "u0", 0.0);
                    double v0 = hud_number_or(glyph_object, "v0", 0.0);
                    double u1 = hud_number_or(glyph_object, "u1", 0.0);
                    double v1 = hud_number_or(glyph_object, "v1", 0.0);
                    if (stored != 0.0) advance = stored;
                    if (u1 > u0) {
                        HudGlyph glyph;
                        glyph.x = x;
                        glyph.y = y;
                        glyph.width = hud_number_or(glyph_object, "width", 0.0) * scale;
                        glyph.height = hud_number_or(glyph_object, "height", 0.0) * scale;
                        glyph.u0 = u0;
                        glyph.v0 = v0;
                        glyph.u1 = u1;
                        glyph.v1 = v1;
                        g_array_append_val(out, glyph);
                    }
                }
            }
            x += advance * scale;
        }
        line = strchr(line, '\n');
        if (line == NULL) break;
        line++;
    }
    g_free(widths);
    g_free(copy);
}

static void hud_append_glyphs(GArray *sprites, int *scene, const GArray *glyphs,
                             double base_x, double base_y, double z, const char *color,
                             const char *image, const char *space, int layer, double order,
                             const char *id_prefix)
{
    guint index;
    for (index = 0; index < glyphs->len; index++) {
        HudGlyph *glyph = &g_array_index(glyphs, HudGlyph, index);
        GraphicsVisual *visual = g_new0(GraphicsVisual, 1);
        SpriteDraw draw;
        visual->id = g_strdup_printf("%s%u", id_prefix, index);
        visual->kind = GRAPHICS_PART_SPRITE;
        visual->x = base_x + glyph->x;
        visual->y = base_y + glyph->y;
        visual->z = z;
        visual->width = glyph->width;
        visual->height = glyph->height;
        visual->anchor_x = 0.0;
        visual->anchor_y = 0.0;
        visual->color = g_strdup(color);
        visual->image = g_strdup(image);
        visual->shape = g_strdup("box");
        visual->space_name = g_strdup(space);
        visual->u0 = glyph->u0;
        visual->v0 = glyph->v0;
        visual->u1 = glyph->u1;
        visual->v1 = glyph->v1;
        visual->has_uv = TRUE;
        visual->tile = FALSE;
        visual->part = -1;
        draw.visual = visual;
        draw.layer = layer;
        draw.order = order;
        draw.scene = *scene;
        g_array_append_val(sprites, draw);
        *scene += 1;
    }
}

static void hud_append_rect(GArray *sprites, int *scene, double x, double y, double width,
                            double height, const char *color, int layer, double order,
                            const char *id, double z)
{
    GraphicsVisual *visual = g_new0(GraphicsVisual, 1);
    SpriteDraw draw;
    visual->id = g_strdup(id);
    visual->kind = GRAPHICS_PART_SPRITE;
    visual->x = x;
    visual->y = y;
    visual->z = z;
    visual->width = width;
    visual->height = height;
    visual->anchor_x = 0.0;
    visual->anchor_y = 0.0;
    visual->color = g_strdup(color);
    visual->image = g_strdup("");
    visual->shape = g_strdup("box");
    visual->space_name = g_strdup("screen");
    visual->u0 = 0.0;
    visual->v0 = 0.0;
    visual->u1 = 1.0;
    visual->v1 = 1.0;
    visual->has_uv = TRUE;
    visual->tile = FALSE;
    visual->part = -1;
    draw.visual = visual;
    draw.layer = layer;
    draw.order = order;
    draw.scene = *scene;
    g_array_append_val(sprites, draw);
    *scene += 1;
}

static gboolean hud_suffix(const char *text, const char *suffix)
{
    size_t length = strlen(text);
    size_t tail = strlen(suffix);
    return length >= tail && g_ascii_strcasecmp(text + length - tail, suffix) == 0;
}

static char *hud_font_metadata(const char *path)
{
    size_t length = strlen(path);
    if (hud_suffix(path, ".json")) return g_strdup(path);
    if (hud_suffix(path, ".png")) return g_strdup_printf("%.*s.json", (int) (length - 4), path);
    if (g_str_has_prefix(path, "imported/")) return g_strdup_printf("%s.json", path);
    return g_strdup_printf("imported/%s.json", path);
}

char *graphics_world_font_image(const char *path)
{
    size_t length;
    if (path == NULL || path[0] == '\0') return NULL;
    length = strlen(path);
    if (hud_suffix(path, ".json")) return g_strdup_printf("%.*s.png", (int) (length - 5), path);
    if (hud_suffix(path, ".png")) return g_strdup(path);
    if (g_str_has_prefix(path, "imported/")) return g_strdup_printf("%s.png", path);
    return g_strdup_printf("imported/%s.png", path);
}

/* Loads a cooked font JSON from embedded resources once. A missing or bad
 * font is remembered so the draw list does not read it again each frame. */
static JsonObject *hud_font(GraphicsWorld *world, const char *path)
{
    char *metadata;
    const char *candidates[2];
    int index;
    if (world == NULL || path == NULL || path[0] == '\0') return NULL;
    if (g_hash_table_contains(world->fonts, path)) return g_hash_table_lookup(world->fonts, path);
    metadata = hud_font_metadata(path);
    candidates[0] = path;
    candidates[1] = g_str_equal(metadata, path) ? NULL : metadata;
    for (index = 0; index < 2; index++) {
        GError *gerror = NULL;
        gsize length = 0;
        char *text;
        const char *error;
        if (candidates[index] == NULL) continue;
        text = marino_resource_read(candidates[index], &length, &gerror);
        if (text == NULL) {
            g_clear_error(&gerror);
            continue;
        }
        error = graphics_world_define_font(world, path, text);
        g_free(text);
        if (error == NULL) {
            g_free(metadata);
            return g_hash_table_lookup(world->fonts, path);
        }
    }
    g_free(metadata);
    g_hash_table_insert(world->fonts, g_strdup(path), NULL);
    return NULL;
}

static void hud_add_widget(GraphicsWorld *world, WorldNode *node, GraphicsPart *part,
                           const HudRect *rect, GraphicsPose pose, GArray *sprites, int *scene)
{
    const char *type = hud_string(part->record, "type", "");
    const char *font_path = hud_string(part->record, "font", "");
    const char *text = hud_string(part->record, "text", "");
    const char *color = hud_string(part->record, "color", "#ffffff");
    const char *background = hud_string(part->record, "background", "#3d4856");
    const JsonObject *font = hud_font(world, font_path);
    char *id_buf;
    if (rect->width <= 0.0 || rect->height <= 0.0) return;
    if (g_str_equal(type, "button")) {
        id_buf = g_strdup_printf("%s#widget-background", node->id);
        hud_append_rect(sprites, scene, rect->x, rect->y, rect->width, rect->height,
                        background, 0, 0.0, id_buf, pose.z);
        g_free(id_buf);
        if (text[0] != '\0' && font != NULL) {
            GArray *glyphs = g_array_new(FALSE, FALSE, sizeof(HudGlyph));
            char *prefix = g_strdup_printf("%s#widget-label#glyph", node->id);
            hud_layout_text(font, text, 0.0, "center", FALSE, 0.5, 0.5, glyphs);
            hud_append_glyphs(sprites, scene, glyphs, rect->x, rect->y, pose.z,
                              color, font_path, "screen", 0, 0.0, prefix);
            g_free(prefix);
            g_array_free(glyphs, TRUE);
        }
    } else if (g_str_equal(type, "slider")) {
        double min = hud_number_or(part->record, "min", 0.0);
        double max = hud_number_or(part->record, "max", 1.0);
        double value = hud_number_or(part->record, "value", 0.0);
        double fraction = max == min ? 0.0 : (value - min) / (max - min);
        double fill_width;
        double track_height = MIN(8.0, rect->height * 0.25);
        double thumb_width = MIN(rect->width, MAX(1.0, MIN(rect->height * 0.35, 12.0)));
        double thumb_x;
        if (fraction < 0.0) fraction = 0.0;
        if (fraction > 1.0) fraction = 1.0;
        fill_width = rect->width * fraction;
        thumb_x = fill_width - thumb_width / 2.0;
        if (thumb_x < 0.0) thumb_x = 0.0;
        if (thumb_x > rect->width - thumb_width) thumb_x = rect->width - thumb_width;
        id_buf = g_strdup_printf("%s#widget-track", node->id);
        hud_append_rect(sprites, scene, rect->x, rect->y + (rect->height - track_height) / 2.0,
                        rect->width, track_height, "#3d4856", 0, 0.0, id_buf, pose.z);
        g_free(id_buf);
        if (fraction > 0.0) {
            id_buf = g_strdup_printf("%s#widget-fill", node->id);
            hud_append_rect(sprites, scene, rect->x, rect->y + (rect->height - track_height) / 2.0,
                            fill_width, track_height, "#3ddc97", 0, 0.0, id_buf, pose.z);
            g_free(id_buf);
        }
        id_buf = g_strdup_printf("%s#widget-thumb", node->id);
        hud_append_rect(sprites, scene, rect->x + thumb_x, rect->y, thumb_width, rect->height,
                        "#ffffff", 0, 0.0, id_buf, pose.z);
        g_free(id_buf);
    } else if (g_str_equal(type, "toggle")) {
        gboolean checked = hud_bool_or(part->record, "checked", FALSE);
        id_buf = g_strdup_printf("%s#widget-background", node->id);
        hud_append_rect(sprites, scene, rect->x, rect->y, rect->width, rect->height,
                        "#3d4856", 0, 0.0, id_buf, pose.z);
        g_free(id_buf);
        if (checked) {
            id_buf = g_strdup_printf("%s#widget-check", node->id);
            hud_append_rect(sprites, scene, rect->x + rect->width * 0.2,
                            rect->y + rect->height * 0.2,
                            rect->width * 0.6, rect->height * 0.6, "#3ddc97", 0, 0.0,
                            id_buf, pose.z);
            g_free(id_buf);
        }
    }
}

static int hud_node_glyphs(GraphicsWorld *world, WorldNode *node, GraphicsPart *text_part,
                           GraphicsPose pose, GArray *sprites, int *scene)
{
    const char *font_path = hud_string(text_part->record, "font", "");
    const JsonObject *font = hud_font(world, font_path);
    GArray *glyphs;
    double anchor_x = 0.0;
    gboolean has_anchor_x;
    char *prefix;
    if (font == NULL) return *scene;
    has_anchor_x = hud_number(text_part->record, "anchorX", &anchor_x);
    glyphs = g_array_new(FALSE, FALSE, sizeof(HudGlyph));
    hud_layout_text(font, hud_string(text_part->record, "text", ""),
                    hud_number_or(text_part->record, "size", 0.0),
                    hud_string(text_part->record, "align", "left"),
                    has_anchor_x, anchor_x,
                    hud_number_or(text_part->record, "anchorY", 0.0), glyphs);
    prefix = g_strdup_printf("%s#glyph", node->id);
    hud_append_glyphs(sprites, scene, glyphs, pose.x, pose.y, pose.z,
                      hud_string(text_part->record, "color", "#ffffff"), font_path,
                      g_str_equal(hud_string(text_part->record, "space", "screen"), "world")
                      ? "world" : "screen",
                      (int) hud_number_or(text_part->record, "sortingLayer", 0.0),
                      hud_number_or(text_part->record, "order", 0.0),
                      prefix);
    g_free(prefix);
    g_array_free(glyphs, TRUE);
    return *scene;
}

void graphics_world_set_viewport(GraphicsWorld *world, double width, double height)
{
    if (world == NULL) return;
    world->viewport_width = width > 0.0 ? width : 0.0;
    world->viewport_height = height > 0.0 ? height : 0.0;
}

void graphics_world_set_safe_insets(GraphicsWorld *world, double left, double top,
                                    double right, double bottom)
{
    if (world == NULL) return;
    world->safe_left = isfinite(left) ? left : 0.0;
    world->safe_top = isfinite(top) ? top : 0.0;
    world->safe_right = isfinite(right) ? right : 0.0;
    world->safe_bottom = isfinite(bottom) ? bottom : 0.0;
}

GraphicsSafeArea graphics_world_safe_area(const GraphicsWorld *world)
{
    GraphicsSafeArea area = { 0.0, 0.0, 0.0, 0.0 };
    if (world == NULL) return area;
    area.left = world->safe_left;
    area.top = world->safe_top;
    area.right = world->safe_right;
    area.bottom = world->safe_bottom;
    return area;
}

gboolean graphics_world_layout(GraphicsWorld *world, const char *id, GraphicsLayoutRect *out)
{
    HudRect *rect;
    if (world == NULL || id == NULL || out == NULL) return FALSE;
    rect = hud_layout_node(world, id);
    if (rect == NULL) return FALSE;
    out->x = rect->x;
    out->y = rect->y;
    out->width = rect->width;
    out->height = rect->height;
    g_free(rect);
    return TRUE;
}

const char *graphics_world_define_font(GraphicsWorld *world, const char *path, const char *json_text)
{
    JsonParser *parser;
    JsonNode *root;
    if (world == NULL || path == NULL || path[0] == '\0') return "a font requires a path.";
    if (json_text == NULL) return "a font must be an object.";
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, json_text, -1, NULL)) {
        g_object_unref(parser);
        return failf(world, "Font '%s' is not valid JSON.", path);
    }
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return "a font must be an object.";
    }
    g_hash_table_insert(world->fonts, g_strdup(path), json_object_ref(json_node_get_object(root)));
    g_object_unref(parser);
    return NULL;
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
    pp13_note_lights(world);
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        GPtrArray *pictures;
        guint picture;
        gboolean has_sprite = FALSE;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        pictures = g_ptr_array_new();
        for (picture = 0; picture < node->parts->len; picture++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, picture);
            if (part->kind == GRAPHICS_PART_SPRITE || part->kind == GRAPHICS_PART_MESH) {
                g_ptr_array_add(pictures, part);
                if (part->enabled && part->kind == GRAPHICS_PART_SPRITE) has_sprite = TRUE;
            }
        }
        for (picture = 0; picture < pictures->len; picture++) {
            GraphicsPart *part = g_ptr_array_index(pictures, picture);
            const char *visual_id;
            GPtrArray *slices = NULL;
            if (!part->enabled) continue;
            visual_id = pictures->len == 1 ? node->id : NULL;
            if (part->kind == GRAPHICS_PART_SPRITE && part->has_slice) {
                char *owned = NULL;
                const char *id = visual_id;
                if (id == NULL) {
                    owned = g_strdup_printf("%s#%u", node->id, picture);
                    id = owned;
                }
                slices = slice_visuals(world, node, part, id);
                g_free(owned);
            }
            if (slices != NULL) {
                guint slice_index;
                for (slice_index = 0; slice_index < slices->len; slice_index++) {
                    SpriteDraw draw;
                    draw.visual = g_ptr_array_index(slices, slice_index);
                    draw.layer = part->sorting_layer;
                    draw.order = part->order;
                    draw.scene = scene;
                    g_array_append_val(sprites, draw);
                    scene += 1;
                }
                g_ptr_array_free(slices, FALSE);
            } else {
                GraphicsVisual *visual = visual_from(world, node, part, (int) picture, (int) pictures->len);
                if (part->kind == GRAPHICS_PART_SPRITE) {
                    HudRect *laid = hud_layout_node(world, node->id);
                    if (laid != NULL) {
                        visual->x = laid->x;
                        visual->y = laid->y;
                        visual->width = laid->width;
                        visual->height = laid->height;
                        visual->anchor_x = 0.0;
                        visual->anchor_y = 0.0;
                        g_free(laid);
                    }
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
        }
        {
            GraphicsPose pose = world_pose(world, node);
            guint part_index;
            for (part_index = 0; part_index < node->parts->len; part_index++) {
                GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
                if (part->enabled && part_type_is(part, "text")) {
                    hud_node_glyphs(world, node, part, pose, sprites, &scene);
                    break;
                }
            }
            {
                GraphicsCamera active;
                if (!graphics_world_effective_camera(world, &active)) {
                    memset(&active, 0, sizeof active);
                    active.y = 1.2; active.z = 3.4; active.fov = 45.0; active.size = 5.0;
                }
                append_lod_visual(world, node, &pose, &active, meshes);
            }
            if (!has_sprite) {
                for (part_index = 0; part_index < node->parts->len; part_index++) {
                    GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
                    HudRect *rect;
                    if (!part->enabled || !part_is_widget(part)) continue;
                    rect = hud_layout_node(world, node->id);
                    if (rect == NULL) continue;
                    hud_add_widget(world, node, part, rect, pose, sprites, &scene);
                    g_free(rect);
                }
            }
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
    graphics_pp8_append_visuals(world, visuals);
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
        error = step_physics2d(world, slice);
        if (error != NULL) return error;
        error = step_physics3d(world, slice);
        if (error != NULL) return error;
        error = graphics_pp8_step_particles(world, slice);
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
    if (has_dynamic_body2d(world)) return TRUE;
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
        camera->projection = part->projection;
        camera->size = part->camera_size > 0.0 ? part->camera_size : 5.0;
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
    graphics_world_update_audio(world);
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
                   call->fields_json, call->extra_json, call->timer_id);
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
    if (world->contacts2d != NULL) {
        g_ptr_array_free(world->contacts2d, TRUE);
        world->contacts2d = NULL;
    }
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

#if defined __has_include
#  if __has_include("marino_capabilities.h")
#    include "marino_capabilities.h"
#  endif
#endif
#ifndef MARINO_CAP_GRAPHICS_PHYSICS2D
#define MARINO_CAP_GRAPHICS_PHYSICS2D 1
#endif
#ifndef MARINO_CAP_GRAPHICS_PHYSICS3D
#define MARINO_CAP_GRAPHICS_PHYSICS3D 1
#endif
#ifndef MARINO_CAP_GRAPHICS_TILEMAP
#define MARINO_CAP_GRAPHICS_TILEMAP 1
#endif
#ifndef MARINO_CAP_GRAPHICS_FX
#define MARINO_CAP_GRAPHICS_FX 1
#endif
#ifndef MARINO_CAP_GRAPHICS_MOTION
#define MARINO_CAP_GRAPHICS_MOTION 1
#endif

#ifndef MARINO_CAP_GRAPHICS_ASSETS
#define MARINO_CAP_GRAPHICS_ASSETS 1
#endif
#ifndef MARINO_CAP_GRAPHICS_SNAPSHOT
#define MARINO_CAP_GRAPHICS_SNAPSHOT 1
#endif

#include "graphics_motion.inc"
#include "graphics_pp8.inc"
#include "graphics_mesh_assets.inc"

/* Component field readers stay with the world. The 3D solver uses them when
 * the 2D unit is left out of the build. */
static gboolean record_has(const GraphicsPart *part, const char *name)
{
    if (part == NULL || part->record == NULL || name == NULL) return FALSE;
    return json_object_has_member((JsonObject *) part->record, name) &&
        !json_object_get_null_member((JsonObject *) part->record, name);
}

static gboolean record_double(const GraphicsPart *part, const char *name, double *out)
{
    JsonNode *node;
    GType type;
    if (!record_has(part, name)) return FALSE;
    node = json_object_get_member((JsonObject *) part->record, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return FALSE;
    type = json_node_get_value_type(node);
    if (type != G_TYPE_DOUBLE && type != G_TYPE_INT64) return FALSE;
    *out = json_node_get_double(node);
    return isfinite(*out);
}

static gboolean record_bool(const GraphicsPart *part, const char *name, gboolean fallback)
{
    JsonNode *node;
    if (!record_has(part, name)) return fallback;
    node = json_object_get_member((JsonObject *) part->record, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_BOOLEAN) return fallback;
    return json_node_get_boolean(node);
}

static const char *record_string(const GraphicsPart *part, const char *name, const char *fallback)
{
    JsonNode *node;
    const char *value;
    if (!record_has(part, name)) return fallback;
    node = json_object_get_member((JsonObject *) part->record, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_STRING) return fallback;
    value = json_node_get_string(node);
    return value != NULL ? value : fallback;
}

static GraphicsPart *find_part_by_type(const WorldNode *node, const char *type, gboolean require_enabled)
{
    guint index;
    if (node == NULL || node->parts == NULL || type == NULL) return NULL;
    for (index = 0; index < node->parts->len; index++) {
        GraphicsPart *part = g_ptr_array_index(node->parts, index);
        const char *name;
        if (require_enabled && !part->enabled) continue;
        name = part_type_name(part);
        if (name != NULL && g_str_equal(name, type)) return part;
    }
    return NULL;
}

#if MARINO_CAP_GRAPHICS_PHYSICS2D
#include "graphics_physics2d.inc"
#else
static GraphicsPart *physics_part(const WorldNode *node, const char *type)
{
    guint index;
    if (node == NULL || node->parts == NULL || type == NULL) return NULL;
    for (index = 0; index < node->parts->len; index++) {
        GraphicsPart *part = g_ptr_array_index(node->parts, index);
        const char *name = part_type_name(part);
        if (name != NULL && g_str_equal(name, type)) return part;
    }
    return NULL;
}

static const char *physics_record_text(const GraphicsPart *part, const char *name, const char *fallback)
{
    JsonNode *node;
    const char *value;
    if (part == NULL || part->record == NULL || name == NULL) return fallback;
    if (!json_object_has_member((JsonObject *) part->record, name)) return fallback;
    node = json_object_get_member((JsonObject *) part->record, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_STRING) return fallback;
    value = json_node_get_string(node);
    return value != NULL ? value : fallback;
}

static gboolean physics_record_number(const GraphicsPart *part, const char *name, double *out)
{
    JsonNode *node;
    GType type;
    if (part == NULL || part->record == NULL || name == NULL) return FALSE;
    if (!json_object_has_member((JsonObject *) part->record, name)) return FALSE;
    node = json_object_get_member((JsonObject *) part->record, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return FALSE;
    type = json_node_get_value_type(node);
    if (type != G_TYPE_DOUBLE && type != G_TYPE_INT64) return FALSE;
    *out = json_node_get_double(node);
    return isfinite(*out);
}

/* Load-time shape checks stay when the 2D solver is omitted. A 3D scene still
 * rejects a dynamic mesh3d and a node that has both body kinds. */
static const char *fill_physics_shapes2d(GraphicsWorld *world, WorldNode *node)
{
    GraphicsPart *body;
    GraphicsPart *body3;
    GraphicsPart *mesh3;
    GraphicsPart *box;
    GraphicsPart *circle;
    GraphicsPart *sprite;
    double value;
    if (node == NULL) return NULL;
    body3 = physics_part(node, "body3d");
    mesh3 = physics_part(node, "mesh3d");
    body = physics_part(node, "body2d");
    if (body != NULL && body3 != NULL) {
        return failf(world, "Node '%s' has both body2d and body3d.", node->id);
    }
    if (mesh3 != NULL &&
        (body3 == NULL || !g_str_equal(physics_record_text(body3, "motion", "dynamic"), "static"))) {
        return failf(world, "mesh3d requires a static body.");
    }
    if (body == NULL) return NULL;
    box = physics_part(node, "box2d");
    circle = physics_part(node, "circle2d");
    if (box == NULL && circle == NULL) {
        return failf(world, "body2d '%s' requires a box2d or circle2d.", node->id);
    }
    sprite = physics_part(node, "sprite");
    if (box != NULL) {
        if (box->record == NULL) box->record = json_object_new();
        if (!physics_record_number(box, "width", &value)) {
            json_object_set_double_member((JsonObject *) box->record, "width",
                                          sprite != NULL ? sprite->width : 1.0);
        }
        if (!physics_record_number(box, "height", &value)) {
            json_object_set_double_member((JsonObject *) box->record, "height",
                                          sprite != NULL ? sprite->height : 1.0);
        }
    }
    if (circle != NULL) {
        if (circle->record == NULL) circle->record = json_object_new();
        if (!physics_record_number(circle, "radius", &value)) {
            double radius = 0.5;
            if (sprite != NULL) {
                radius = sprite->width > sprite->height ? sprite->width : sprite->height;
                radius *= 0.5;
            }
            json_object_set_double_member((JsonObject *) circle->record, "radius", radius);
        }
    }
    return NULL;
}

static const char *step_physics2d(GraphicsWorld *world, double dt)
{
    (void) world;
    (void) dt;
    return NULL;
}

static gboolean has_dynamic_body2d(const GraphicsWorld *world)
{
    (void) world;
    return FALSE;
}

const char *graphics_world_set_gravity(GraphicsWorld *world, double x, double y)
{
    (void) world;
    (void) x;
    (void) y;
    return "2D physics is not in this build.";
}

const char *graphics_world_set_physics_matrix(GraphicsWorld *world, const char *const rows[32])
{
    (void) world;
    (void) rows;
    return "2D physics is not in this build.";
}

const char *graphics_world_set_velocity(GraphicsWorld *world, const char *id, double vx, double vy)
{
    (void) world;
    (void) id;
    (void) vx;
    (void) vy;
    return "2D physics is not in this build.";
}

const char *graphics_world_body_state(GraphicsWorld *world, const char *id, GraphicsBodyState2d *out)
{
    (void) world;
    (void) id;
    (void) out;
    return "2D physics is not in this build.";
}

const char *graphics_world_raycast2d(GraphicsWorld *world, double x, double y,
                                     double dx, double dy, guint32 mask,
                                     gboolean *hit_out, GraphicsRaycastHit2d *out)
{
    (void) world;
    (void) x;
    (void) y;
    (void) dx;
    (void) dy;
    (void) mask;
    (void) hit_out;
    (void) out;
    return "2D physics is not in this build.";
}

const char *graphics_world_overlap2d(GraphicsWorld *world, double x, double y,
                                     double radius, guint32 mask, GPtrArray **ids_out)
{
    (void) world;
    (void) x;
    (void) y;
    (void) radius;
    (void) mask;
    (void) ids_out;
    return "2D physics is not in this build.";
}

const char *graphics_world_move2d(GraphicsWorld *world, const char *id,
                                  double dx, double dy, GraphicsMoveResult2d *out)
{
    (void) world;
    (void) id;
    (void) dx;
    (void) dy;
    (void) out;
    return "2D physics is not in this build.";
}
#endif

#if MARINO_CAP_GRAPHICS_PHYSICS3D
#include "graphics_physics3d.inc"
#else
static const char *step_physics3d(GraphicsWorld *world, double dt)
{
    (void) world;
    (void) dt;
    return NULL;
}

const char *graphics_world_move3d(GraphicsWorld *world, const char *id, double dx, double dy, double dz,
                                  gboolean *grounded)
{
    (void) world;
    (void) id;
    (void) dx;
    (void) dy;
    (void) dz;
    (void) grounded;
    return "3D physics is not in this build.";
}

const char *graphics_world_raycast3d(GraphicsWorld *world, double ox, double oy, double oz,
                                     double dx, double dy, double dz, guint32 mask,
                                     GraphicsRaycastHit3d *out)
{
    (void) world;
    (void) ox;
    (void) oy;
    (void) oz;
    (void) dx;
    (void) dy;
    (void) dz;
    (void) mask;
    (void) out;
    return "3D physics is not in this build.";
}

const char *graphics_world_set_velocity3d(GraphicsWorld *world, const char *id, double vx, double vy, double vz)
{
    (void) world;
    (void) id;
    (void) vx;
    (void) vy;
    (void) vz;
    return "3D physics is not in this build.";
}

const char *graphics_world_body_state3d(GraphicsWorld *world, const char *id, GraphicsBodyState3d *out)
{
    (void) world;
    (void) id;
    (void) out;
    return "3D physics is not in this build.";
}
#endif

#include "graphics_snapshot.inc"

void graphics_world_replicate(GraphicsWorld *world, const char *path)
{
    if (world == NULL || world->replicated_paths == NULL || path == NULL) return;
    g_hash_table_add(world->replicated_paths, g_strdup(path));
}

void graphics_world_interest(GraphicsWorld *world, const char *id, double radius)
{
    double *value;
    if (world == NULL || world->replication_interest == NULL || id == NULL) return;
    value = g_new(double, 1);
    *value = radius;
    g_hash_table_replace(world->replication_interest, g_strdup(id), value);
}

gboolean graphics_world_remote(GraphicsWorld *world, const char *id, const char *name)
{
    (void) name;
    return world != NULL && id != NULL && lookup_node(world, id) != NULL;
}
