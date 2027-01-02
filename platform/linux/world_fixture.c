/* One JSON fixture drives the Linux world and prints { calls, nodes }.
 * The web runner in platform/web/world-fixture.js is the oracle. */

#include "graphics_scene.h"
#include "graphics_world.h"

#include <json-glib/json-glib.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *js_number(double value)
{
    char buffer[64];
    if (isnan(value)) return g_strdup("NaN");
    if (isinf(value)) return g_strdup(value > 0.0 ? "Infinity" : "-Infinity");
    if (value == 0.0) return g_strdup("0");
    {
        int precision;
        for (precision = 15; precision <= 17; precision++) {
            char format[8];
            char *end = NULL;
            g_snprintf(format, sizeof format, "%%.%dg", precision);
            g_ascii_formatd(buffer, sizeof buffer, format, value);
            if (strtod(buffer, &end) == value && end != NULL && *end == '\0') {
                return g_strdup(buffer);
            }
        }
    }
    g_ascii_formatd(buffer, sizeof buffer, "%.17g", value);
    return g_strdup(buffer);
}

static char *own(const char *text)
{
    return text != NULL ? g_strdup(text) : NULL;
}

static char *json_text(JsonNode *node)
{
    JsonGenerator *generator = json_generator_new();
    char *text;
    json_generator_set_pretty(generator, FALSE);
    json_generator_set_root(generator, node);
    text = json_generator_to_data(generator, NULL);
    g_object_unref(generator);
    return text;
}

static gboolean json_number(JsonNode *node, double *value)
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
        return TRUE;
    }
    return FALSE;
}

static char *member_text(JsonObject *files, const char *path, char **error)
{
    JsonNode *node;
    *error = NULL;
    if (files == NULL || path == NULL || !json_object_has_member(files, path)) {
        return NULL;
    }
    node = json_object_get_member(files, path);
    if (JSON_NODE_HOLDS_VALUE(node) && json_node_get_value_type(node) == G_TYPE_STRING) {
        const char *text = json_node_get_string(node);
        return g_strdup(text != NULL ? text : "");
    }
    return json_text(node);
}

static char *read_files(const char *path, gpointer user_data, char **error)
{
    char *text = member_text(user_data, path, error);
    if (text == NULL && *error == NULL) {
        *error = g_strdup_printf("Embedded resource '%s' was not found.", path != NULL ? path : "");
    }
    return text;
}

static void record_call(gpointer data, const char *source, const char *type,
                        const char *target_id, double time, double dt,
                        const char *fields_json, const char *extra_json,
                        int timer_id)
{
    GPtrArray *calls = data;
    char *number = js_number(dt);
    GString *line = g_string_new("");
    (void) source;
    (void) time;
    (void) timer_id;
    g_string_printf(line, "%s:%s:%s",
                    type != NULL ? type : "",
                    target_id != NULL ? target_id : "",
                    number);
    if (fields_json != NULL && fields_json[0] != '\0') {
        g_string_append_c(line, ':');
        g_string_append(line, fields_json);
    }
    if (extra_json != NULL && extra_json[0] != '\0') {
        g_string_append_c(line, ':');
        g_string_append(line, extra_json);
    }
    g_ptr_array_add(calls, g_string_free(line, FALSE));
    g_free(number);
}

static char *drain_calls(GraphicsWorld *world, GPtrArray *calls)
{
    return own(graphics_world_drain(world, record_call, calls));
}

static GHashTable *known_ids(GraphicsWorld *world)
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

static char *place_loaded(GraphicsWorld *world, const GraphicsLoadedScene *loaded, GPtrArray *calls)
{
    guint index;
    char *error = NULL;
    GHashTable *before = known_ids(world);
    for (index = 0; loaded->placements != NULL && index < loaded->placements->len; index++) {
        error = own(graphics_world_place(world, g_ptr_array_index(loaded->placements, index)));
        if (error != NULL) break;
    }
    if (error == NULL) error = drain_calls(world, calls);
    if (error == NULL && loaded->camera.present) {
        GraphicsCamera camera;
        memset(&camera, 0, sizeof camera);
        camera.y = 1.2;
        camera.z = 3.4;
        camera.fov = 45.0;
        if (loaded->camera.fields & GRAPHICS_CAMERA_X) camera.x = loaded->camera.camera.x;
        if (loaded->camera.fields & GRAPHICS_CAMERA_Y) camera.y = loaded->camera.camera.y;
        if (loaded->camera.fields & GRAPHICS_CAMERA_Z) camera.z = loaded->camera.camera.z;
        if (loaded->camera.fields & GRAPHICS_CAMERA_TARGET_X) {
            camera.target_x = loaded->camera.camera.target_x;
        }
        if (loaded->camera.fields & GRAPHICS_CAMERA_TARGET_Y) {
            camera.target_y = loaded->camera.camera.target_y;
        }
        if (loaded->camera.fields & GRAPHICS_CAMERA_TARGET_Z) {
            camera.target_z = loaded->camera.camera.target_z;
        }
        if (loaded->camera.fields & GRAPHICS_CAMERA_FOV) camera.fov = loaded->camera.camera.fov;
        if (loaded->camera.fields & GRAPHICS_CAMERA_SIZE) camera.size = loaded->camera.camera.size;
        if (loaded->camera.fields & GRAPHICS_CAMERA_ORTHOGRAPHIC) {
            camera.projection = loaded->camera.camera.projection;
        }
        error = own(graphics_world_set_camera(world, &camera));
    }
    if (error == NULL) graphics_loaded_apply_environment((GraphicsLoadedScene *) loaded, world, TRUE);
    if (error != NULL) graphics_world_discard_added(world, before);
    g_hash_table_destroy(before);
    return error;
}

static char *step_frame(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    JsonNode *node = json_object_get_member(step, "dt");
    double dt = 0.0;
    char *error;
    if (!json_number(node, &dt)) return g_strdup("dt must be a finite number.");
    error = own(graphics_world_begin_frame(world, dt));
    if (error == NULL) error = drain_calls(world, calls);
    if (error == NULL) error = own(graphics_world_step_fixed(world, record_call, calls));
    if (error == NULL) error = own(graphics_world_queue_phase(world, "update"));
    if (error == NULL) error = drain_calls(world, calls);
    if (error == NULL) error = own(graphics_world_sample_animation(world));
    if (error == NULL) error = drain_calls(world, calls);
    if (error == NULL) error = own(graphics_world_queue_phase(world, "lateUpdate"));
    if (error == NULL) error = drain_calls(world, calls);
    if (error == NULL) error = own(graphics_world_finish_frame(world));
    if (error == NULL) error = own(graphics_world_step_timers(world, record_call, calls));
    return error;
}

static char *step_phase(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    JsonNode *node = json_object_get_member(step, "type");
    const char *type = "";
    char *error;
    if (node != NULL && JSON_NODE_HOLDS_VALUE(node) &&
        json_node_get_value_type(node) == G_TYPE_STRING &&
        json_node_get_string(node) != NULL) {
        type = json_node_get_string(node);
    }
    error = own(graphics_world_queue_phase(world, type));
    if (error == NULL) error = drain_calls(world, calls);
    return error;
}

static char *step_set(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    JsonNode *id_node = json_object_get_member(step, "id");
    JsonNode *fields_node = json_object_get_member(step, "fields");
    const char *id;
    GraphicsChanges changes;
    char *error;
    const char *world_error;
    memset(&changes, 0, sizeof changes);
    if (id_node == NULL || !JSON_NODE_HOLDS_VALUE(id_node) ||
        json_node_get_value_type(id_node) != G_TYPE_STRING) {
        return own(graphics_world_set(world, "", &changes));
    }
    if (fields_node == NULL || !JSON_NODE_HOLDS_OBJECT(fields_node)) {
        return g_strdup("set fields must be an object.");
    }
    id = json_node_get_string(id_node);
    error = graphics_scene_changes(json_node_get_object(fields_node), &changes);
    if (error != NULL) return error;
    world_error = graphics_world_set(world, id != NULL ? id : "", &changes);
    error = own(world_error);
    graphics_scene_changes_clear(&changes);
    if (error == NULL) error = drain_calls(world, calls);
    return error;
}

static char *step_pause(GraphicsWorld *world, JsonObject *step)
{
    JsonNode *node = json_object_get_member(step, "paused");
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_BOOLEAN) {
        return g_strdup("setPause requires a boolean.");
    }
    graphics_world_set_pause(world, json_node_get_boolean(node));
    return NULL;
}

static char *step_time_scale(GraphicsWorld *world, JsonObject *step)
{
    JsonNode *node = json_object_get_member(step, "scale");
    double scale = 0.0;
    if (!json_number(node, &scale)) return g_strdup("timeScale must be a finite number.");
    return own(graphics_world_set_time_scale(world, scale));
}

static const char *step_id(JsonObject *step)
{
    JsonNode *node = json_object_get_member(step, "id");
    if (node != NULL && JSON_NODE_HOLDS_VALUE(node) &&
        json_node_get_value_type(node) == G_TYPE_STRING &&
        json_node_get_string(node) != NULL) {
        return json_node_get_string(node);
    }
    return "";
}

static gboolean json_index(JsonNode *node, int *index)
{
    double value = 0.0;
    if (!json_number(node, &value) || !isfinite(value) || value != floor(value)) return FALSE;
    *index = (int) value;
    return TRUE;
}

static char *step_add_component(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    JsonNode *component = json_object_get_member(step, "component");
    GraphicsPart *part = NULL;
    char *error;
    int index = -1;
    if (component == NULL || !JSON_NODE_HOLDS_OBJECT(component)) {
        return g_strdup("A component must be an object.");
    }
    error = graphics_scene_read_component(json_node_get_object(component), &part);
    if (error == NULL) error = own(graphics_world_add_component(world, step_id(step), part, &index));
    graphics_part_free(part);
    if (error == NULL) error = drain_calls(world, calls);
    return error;
}

static char *step_set_field(GraphicsWorld *world, JsonObject *step)
{
    JsonNode *name_node = json_object_get_member(step, "name");
    JsonNode *index_node = json_object_get_member(step, "index");
    JsonNode *value_node = json_object_get_member(step, "value");
    const char *name = "";
    GraphicsField *field = NULL;
    int index = 0;
    char *error;
    if (name_node != NULL && JSON_NODE_HOLDS_VALUE(name_node) &&
        json_node_get_value_type(name_node) == G_TYPE_STRING &&
        json_node_get_string(name_node) != NULL) {
        name = json_node_get_string(name_node);
    }
    if (!json_index(index_node, &index)) return g_strdup("setField requires a component index.");
    error = graphics_scene_read_field_value(value_node, name, &field);
    if (error == NULL) error = own(graphics_world_set_field(world, step_id(step), index, name, field));
    graphics_field_free(field);
    return error;
}

static char *step_remove_component(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    JsonNode *node = json_object_get_member(step, "index");
    int index = 0;
    char *error;
    if (!json_index(node, &index)) return g_strdup("removeComponent requires a component index.");
    error = own(graphics_world_remove_component(world, step_id(step), index));
    if (error == NULL) error = drain_calls(world, calls);
    return error;
}

static char *step_remove(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    JsonNode *node = json_object_get_member(step, "id");
    const char *id = "";
    char *error;
    if (node != NULL && JSON_NODE_HOLDS_VALUE(node) &&
        json_node_get_value_type(node) == G_TYPE_STRING &&
        json_node_get_string(node) != NULL) {
        id = json_node_get_string(node);
    }
    error = own(graphics_world_remove(world, id));
    if (error == NULL) error = drain_calls(world, calls);
    return error;
}

static char *step_instantiate(GraphicsWorld *world, JsonObject *files, const char *scene_path,
                              JsonObject *step, GPtrArray *calls)
{
    JsonNode *description = json_object_get_member(step, "description");
    JsonNode *copy;
    JsonObject *object;
    JsonNode *id_node;
    char *body;
    char *scene_text;
    char *error;
    GraphicsLoadedScene loaded;
    if (description == NULL || !JSON_NODE_HOLDS_OBJECT(description)) {
        return g_strdup("instantiate description must be an object.");
    }
    copy = json_node_copy(description);
    object = json_node_get_object(copy);
    id_node = json_object_has_member(object, "id") ? json_object_get_member(object, "id") : NULL;
    if (id_node == NULL || !JSON_NODE_HOLDS_VALUE(id_node) ||
        json_node_get_value_type(id_node) != G_TYPE_STRING ||
        json_node_get_string(id_node) == NULL || json_node_get_string(id_node)[0] == '\0') {
        char *id = graphics_world_unique_id(world);
        json_object_set_string_member(object, "id", id);
        g_free(id);
    }
    body = json_text(copy);
    json_node_unref(copy);
    scene_text = g_strdup_printf("{\"objects\":[%s]}", body);
    g_free(body);
    memset(&loaded, 0, sizeof loaded);
    error = graphics_scene_load_text(scene_text, -1, scene_path, read_files, files, &loaded);
    g_free(scene_text);
    if (error == NULL) {
        if (loaded.placements == NULL || loaded.placements->len != 1) {
            error = g_strdup("instantiate description must be an object.");
        } else {
            GraphicsPlacement *placement = g_ptr_array_index(loaded.placements, 0);
            GHashTable *before = known_ids(world);
            error = own(graphics_world_place(world, placement));
            if (error == NULL) error = drain_calls(world, calls);
            if (error != NULL) graphics_world_discard_added(world, before);
            g_hash_table_destroy(before);
        }
    }
    graphics_loaded_scene_clear(&loaded);
    return error;
}

static void clear_broadcast_extra(GraphicsBroadcastExtra *extra)
{
    if (extra == NULL) return;
    g_free(extra->text);
    g_free(extra->value_text);
    g_free(extra->place);
    extra->text = NULL;
    extra->value_text = NULL;
    extra->place = NULL;
}

static gboolean json_whole(JsonNode *node, double *value)
{
    if (!json_number(node, value) || !isfinite(*value) || *value != floor(*value)) return FALSE;
    return TRUE;
}

static char *read_broadcast_field(GraphicsBroadcastExtra *extra, const char *key, JsonNode *value)
{
    if (key == NULL || (!g_str_equal(key, "text") && !g_str_equal(key, "value") &&
                        !g_str_equal(key, "checked") && !g_str_equal(key, "from") &&
                        !g_str_equal(key, "index") && !g_str_equal(key, "place"))) {
        return g_strdup_printf("broadcast field '%s' is not an event field.", key != NULL ? key : "");
    }
    if (g_str_equal(key, "text") || g_str_equal(key, "place")) {
        const char *text;
        if (value == NULL || !JSON_NODE_HOLDS_VALUE(value) ||
            json_node_get_value_type(value) != G_TYPE_STRING) {
            return g_strdup_printf("%s must be a string.", key);
        }
        text = json_node_get_string(value);
        if (g_str_equal(key, "text")) {
            extra->has_text = TRUE;
            g_free(extra->text);
            extra->text = g_strdup(text != NULL ? text : "");
        } else {
            extra->has_place = TRUE;
            g_free(extra->place);
            extra->place = g_strdup(text != NULL ? text : "");
        }
        return NULL;
    }
    if (g_str_equal(key, "checked")) {
        if (value != NULL && json_node_get_node_type(value) == JSON_NODE_NULL) {
            extra->has_checked = TRUE;
            extra->checked_null = TRUE;
            extra->checked = FALSE;
            return NULL;
        }
        if (value == NULL || !JSON_NODE_HOLDS_VALUE(value) ||
            json_node_get_value_type(value) != G_TYPE_BOOLEAN) {
            return g_strdup("checked must be a boolean.");
        }
        extra->has_checked = TRUE;
        extra->checked_null = FALSE;
        extra->checked = json_node_get_boolean(value);
        return NULL;
    }
    if (g_str_equal(key, "from") || g_str_equal(key, "index")) {
        double number = 0.0;
        if (!json_whole(value, &number)) return g_strdup_printf("%s must be an integer.", key);
        if (g_str_equal(key, "from")) {
            extra->has_from = TRUE;
            extra->from = number;
        } else {
            extra->has_index = TRUE;
            extra->index = number;
        }
        return NULL;
    }
    if (value != NULL && json_node_get_node_type(value) == JSON_NODE_NULL) {
        extra->has_value = TRUE;
        extra->value_kind = GRAPHICS_BROADCAST_NULL;
        return NULL;
    }
    if (value != NULL && JSON_NODE_HOLDS_VALUE(value)) {
        GType type = json_node_get_value_type(value);
        if (type == G_TYPE_INT64 || type == G_TYPE_DOUBLE) {
            double number = 0.0;
            if (!json_number(value, &number) || !isfinite(number)) {
                return g_strdup("value must be a number, string, boolean, or null.");
            }
            extra->has_value = TRUE;
            extra->value_kind = GRAPHICS_BROADCAST_NUMBER;
            extra->value_number = number;
            return NULL;
        }
        if (type == G_TYPE_STRING) {
            const char *text = json_node_get_string(value);
            extra->has_value = TRUE;
            extra->value_kind = GRAPHICS_BROADCAST_STRING;
            g_free(extra->value_text);
            extra->value_text = g_strdup(text != NULL ? text : "");
            return NULL;
        }
        if (type == G_TYPE_BOOLEAN) {
            extra->has_value = TRUE;
            extra->value_kind = GRAPHICS_BROADCAST_BOOL;
            extra->value_bool = json_node_get_boolean(value);
            return NULL;
        }
    }
    return g_strdup("value must be a number, string, boolean, or null.");
}

static char *read_broadcast_extra(JsonNode *node, GraphicsBroadcastExtra *extra)
{
    JsonObject *object;
    GList *members;
    GList *link;
    memset(extra, 0, sizeof *extra);
    if (node == NULL || json_node_get_node_type(node) == JSON_NODE_NULL) return NULL;
    if (!JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("broadcast extra must be an object.");
    object = json_node_get_object(node);
    members = json_object_get_members(object);
    for (link = members; link != NULL; link = link->next) {
        char *error = read_broadcast_field(extra, link->data, json_object_get_member(object, link->data));
        if (error != NULL) {
            g_list_free(members);
            return error;
        }
    }
    g_list_free(members);
    return NULL;
}

static const char *step_string(JsonObject *step, const char *key)
{
    JsonNode *node = json_object_get_member(step, key);
    if (node != NULL && JSON_NODE_HOLDS_VALUE(node) &&
        json_node_get_value_type(node) == G_TYPE_STRING &&
        json_node_get_string(node) != NULL) {
        return json_node_get_string(node);
    }
    return NULL;
}

static char *step_broadcast(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    const char *name = step_string(step, "name");
    GraphicsBroadcastExtra extra;
    char *error;
    if (name == NULL) name = "";
    memset(&extra, 0, sizeof extra);
    if (graphics_broadcast_name_ok(name)) {
        error = read_broadcast_extra(json_object_get_member(step, "extra"), &extra);
        if (error != NULL) {
            clear_broadcast_extra(&extra);
            return error;
        }
    }
    error = own(graphics_world_broadcast(world, name, &extra));
    clear_broadcast_extra(&extra);
    if (error == NULL) error = drain_calls(world, calls);
    return error;
}

static char *step_timer(GraphicsWorld *world, JsonObject *step, gboolean every)
{
    JsonNode *seconds_node = json_object_get_member(step, "seconds");
    JsonNode *source_node = json_object_get_member(step, "source");
    double seconds = 0.0;
    const char *source = NULL;
    if (!json_number(seconds_node, &seconds)) return g_strdup("seconds must be a finite number.");
    if (source_node != NULL && JSON_NODE_HOLDS_VALUE(source_node) &&
        json_node_get_value_type(source_node) == G_TYPE_STRING) {
        source = json_node_get_string(source_node);
    }
    if (every) return own(graphics_world_every(world, seconds, source, NULL));
    return own(graphics_world_after(world, seconds, source, NULL));
}

static char *step_cancel(GraphicsWorld *world, JsonObject *step)
{
    JsonNode *node = json_object_get_member(step, "id");
    int id = 0;
    if (!json_index(node, &id)) return NULL;
    graphics_world_cancel(world, id);
    return NULL;
}

static char *step_scene_path(JsonObject *step, const char **path, const char *empty_message)
{
    const char *text = step_string(step, "path");
    if (text == NULL || text[0] == '\0') return g_strdup(empty_message);
    *path = text;
    return NULL;
}

static char *load_step_scene(JsonObject *files, const char *path, GraphicsLoadedScene *loaded)
{
    char *read_error = NULL;
    char *text = member_text(files, path, &read_error);
    char *error;
    if (text == NULL) {
        if (read_error != NULL) return read_error;
        return g_strdup_printf("Embedded resource '%s' was not found.", path);
    }
    memset(loaded, 0, sizeof *loaded);
    error = graphics_scene_load_text(text, -1, path, read_files, files, loaded);
    g_free(text);
    return error;
}

static char *step_load(GraphicsWorld *world, JsonObject *files, JsonObject *step,
                       GPtrArray *calls, gboolean additive)
{
    const char *path = NULL;
    GraphicsLoadedScene loaded;
    char *error = step_scene_path(step, &path, additive
        ? "loadAdditive requires a scene path."
        : "load requires a scene path.");
    if (error != NULL) return error;
    error = load_step_scene(files, path, &loaded);
    if (error != NULL) return error;
    if (additive) {
        error = own(graphics_world_add_scene(world, loaded.placements, &loaded.camera, path));
        if (error == NULL) error = drain_calls(world, calls);
        if (error == NULL) graphics_loaded_apply_environment(&loaded, world, FALSE);
    } else {
        error = own(graphics_world_load_scene(world, loaded.placements, &loaded.camera, path,
                                             record_call, calls));
        if (error == NULL) graphics_loaded_apply_environment(&loaded, world, TRUE);
    }
    graphics_loaded_scene_clear(&loaded);
    return error;
}

static char *step_unload(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    const char *path = NULL;
    char *error = step_scene_path(step, &path, "unload requires a scene path.");
    if (error != NULL) return error;
    error = own(graphics_world_unload(world, path));
    if (error == NULL) error = drain_calls(world, calls);
    return error;
}

static gboolean json_integer(JsonNode *node, int *value)
{
    double number;
    if (!json_number(node, &number) || !isfinite(number) || number != trunc(number)) return FALSE;
    if (number < -2147483648.0 || number > 2147483647.0) return FALSE;
    *value = (int) number;
    return TRUE;
}

static char *step_sample(GraphicsWorld *world, JsonObject *step)
{
    GraphicsClip *clip = NULL;
    char *error = graphics_scene_load_clip(json_object_get_member(step, "clip"), &clip);
    const char *id = step_string(step, "id");
    double time = 0.0;
    if (error != NULL) return error;
    if (id == NULL) id = "";
    if (!json_number(json_object_get_member(step, "time"), &time) || !isfinite(time)) {
        graphics_clip_free(clip);
        return g_strdup("time must be a finite number.");
    }
    error = own(graphics_world_apply_clip(world, id, clip, time));
    graphics_clip_free(clip);
    return error;
}

static char *step_component_index(JsonObject *step, const char *label, int *index)
{
    if (!json_integer(json_object_get_member(step, "index"), index)) {
        return g_strdup_printf("%s requires a component index.", label);
    }
    return NULL;
}

static char *step_set_parameter(GraphicsWorld *world, JsonObject *step)
{
    int index = 0;
    char *error = step_component_index(step, "setParameter", &index);
    const char *id = step_string(step, "id");
    const char *name = step_string(step, "name");
    JsonNode *value = json_object_get_member(step, "value");
    gboolean is_boolean = FALSE;
    gboolean flag = FALSE;
    double number = NAN;
    if (error != NULL) return error;
    if (id == NULL) id = "";
    if (name == NULL) name = "";
    if (value != NULL && JSON_NODE_HOLDS_VALUE(value) &&
        json_node_get_value_type(value) == G_TYPE_BOOLEAN) {
        is_boolean = TRUE;
        flag = json_node_get_boolean(value);
    } else if (!json_number(value, &number)) {
        number = NAN;
    }
    return own(graphics_world_set_parameter(world, id, index, name, is_boolean, flag, number));
}

static char *step_set_trigger(GraphicsWorld *world, JsonObject *step)
{
    int index = 0;
    char *error = step_component_index(step, "setTrigger", &index);
    const char *id = step_string(step, "id");
    const char *name = step_string(step, "name");
    if (error != NULL) return error;
    if (id == NULL) id = "";
    if (name == NULL) name = "";
    return own(graphics_world_set_trigger(world, id, index, name));
}

static char *step_pointer(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    const char *type = step_string(step, "type");
    double x = 0.0;
    double y = 0.0;
    int pointer_id = 0;
    if (!json_integer(json_object_get_member(step, "pointerId"), &pointer_id)) return NULL;
    if (type == NULL) type = "";
    json_number(json_object_get_member(step, "x"), &x);
    json_number(json_object_get_member(step, "y"), &y);
    graphics_world_offer_pointer(world, type, x, y, pointer_id);
    return drain_calls(world, calls);
}

static char *define_fonts(GraphicsWorld *world, JsonObject *fixture)
{
    JsonNode *node;
    JsonObject *table;
    GList *members;
    GList *link;
    char *error = NULL;
    if (!json_object_has_member(fixture, "fonts")) return NULL;
    node = json_object_get_member(fixture, "fonts");
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("fonts must be an object.");
    table = json_node_get_object(node);
    members = json_object_get_members(table);
    for (link = members; error == NULL && link != NULL; link = link->next) {
        const char *key = link->data;
        char *text = json_text(json_object_get_member(table, key));
        error = own(graphics_world_define_font(world, key, text));
        g_free(text);
    }
    g_list_free(members);
    return error;
}

static char *step_viewport(GraphicsWorld *world, JsonObject *step)
{
    double width = 0.0, height = 0.0;
    if (!json_number(json_object_get_member(step, "width"), &width)) return g_strdup("width must be a finite number.");
    if (!json_number(json_object_get_member(step, "height"), &height)) return g_strdup("height must be a finite number.");
    graphics_world_set_viewport(world, width, height);
    return NULL;
}

static char *step_safe_insets(GraphicsWorld *world, JsonObject *step)
{
    double left = 0.0, top = 0.0, right = 0.0, bottom = 0.0;
    json_number(json_object_get_member(step, "left"), &left);
    json_number(json_object_get_member(step, "top"), &top);
    json_number(json_object_get_member(step, "right"), &right);
    json_number(json_object_get_member(step, "bottom"), &bottom);
    graphics_world_set_safe_insets(world, left, top, right, bottom);
    return NULL;
}

static char *step_layout(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    const char *id = step_id(step);
    GraphicsLayoutRect rect;
    if (!graphics_world_layout(world, id, &rect)) {
        g_ptr_array_add(calls, g_strdup_printf("layout:%s:null", id));
        return NULL;
    }
    {
        char *xs = js_number(rect.x);
        char *ys = js_number(rect.y);
        char *ws = js_number(rect.width);
        char *hs = js_number(rect.height);
        g_ptr_array_add(calls, g_strdup_printf("layout:%s:%s:%s:%s:%s", id, xs, ys, ws, hs));
        g_free(xs); g_free(ys); g_free(ws); g_free(hs);
    }
    return NULL;
}

static char *define_sprites(GraphicsWorld *world, JsonObject *fixture)
{
    JsonNode *node;
    JsonObject *table;
    GList *members;
    GList *link;
    static const char *names[] = { "u0", "v0", "u1", "v1" };
    if (!json_object_has_member(fixture, "sprites")) return NULL;
    node = json_object_get_member(fixture, "sprites");
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("sprites must be an object.");
    table = json_node_get_object(node);
    members = json_object_get_members(table);
    for (link = members; link != NULL; link = link->next) {
        JsonNode *rect_node = json_object_get_member(table, link->data);
        JsonObject *rect;
        GraphicsSpriteRect stored;
        int name_index;
        double values[4];
        memset(&stored, 0, sizeof stored);
        if (rect_node == NULL || !JSON_NODE_HOLDS_OBJECT(rect_node)) {
            g_list_free(members);
            return g_strdup("a sprite rect must be an object.");
        }
        rect = json_node_get_object(rect_node);
        for (name_index = 0; name_index < 4; name_index++) {
            if (!json_number(json_object_get_member(rect, names[name_index]), &values[name_index]) ||
                !isfinite(values[name_index])) {
                g_list_free(members);
                return g_strdup("a sprite rect needs u0, v0, u1, and v1.");
            }
        }
        stored.u0 = values[0];
        stored.v0 = values[1];
        stored.u1 = values[2];
        stored.v1 = values[3];
        if (json_number(json_object_get_member(rect, "texWidth"), &stored.tex_width) &&
            isfinite(stored.tex_width) &&
            json_number(json_object_get_member(rect, "texHeight"), &stored.tex_height) &&
            isfinite(stored.tex_height)) {
            stored.has_size = TRUE;
        }
        graphics_world_define_sprite(world, link->data, &stored);
    }
    g_list_free(members);
    return NULL;
}

static char *define_file_clips(GraphicsWorld *world, JsonObject *files)
{
    GList *members = json_object_get_members(files);
    GList *link;
    char *error = NULL;
    for (link = members; error == NULL && link != NULL; link = link->next) {
        const char *key = link->data;
        size_t length;
        JsonNode *node;
        JsonParser *parser = NULL;
        GraphicsClip *clip = NULL;
        if (key == NULL) continue;
        length = strlen(key);
        if (length < 10 || strcmp(key + length - 10, ".clip.json") != 0) continue;
        node = json_object_get_member(files, key);
        if (node != NULL && JSON_NODE_HOLDS_VALUE(node) &&
            json_node_get_value_type(node) == G_TYPE_STRING) {
            const char *text = json_node_get_string(node);
            parser = json_parser_new();
            if (text == NULL || !json_parser_load_from_data(parser, text, -1, NULL)) {
                error = g_strdup_printf("Clip '%s' is not valid JSON.", key);
            } else {
                error = graphics_scene_load_clip(json_parser_get_root(parser), &clip);
            }
        } else {
            error = graphics_scene_load_clip(node, &clip);
        }
        if (error == NULL) {
            error = own(graphics_world_define_clip(world, key, clip));
            clip = NULL;
        }
        graphics_clip_free(clip);
        if (parser != NULL) g_object_unref(parser);
    }
    g_list_free(members);
    return error;
}

static void timeline_log_callback(const char *message, gpointer data)
{
    GPtrArray *calls = data;
    g_ptr_array_add(calls, g_strdup_printf("timelineLog:%s", message != NULL ? message : ""));
}

static void timeline_audio_callback(const char *path, gpointer data)
{
    GPtrArray *calls = data;
    g_ptr_array_add(calls, g_strdup_printf("timelineAudio:%s", path != NULL ? path : ""));
}

static void timeline_scene_callback(const char *path, gpointer data)
{
    GPtrArray *calls = data;
    g_ptr_array_add(calls, g_strdup_printf("timelineLoad:%s", path != NULL ? path : ""));
}

static char *define_file_tilesets(GraphicsWorld *world, JsonObject *files)
{
    GList *members = json_object_get_members(files);
    GList *link;
    char *error = NULL;
    for (link = members; link != NULL; link = link->next) {
        const char *key = link->data;
        size_t length = strlen(key);
        JsonNode *node;
        char *text;
        if (length < 13 || strcmp(key + length - 13, ".tileset.json") != 0) continue;
        node = json_object_get_member(files, key);
        if (node == NULL) continue;
        text = json_text(node);
        if (text == NULL) continue;
        error = own(graphics_world_define_tileset(world, key, text));
        g_free(text);
        if (error != NULL) break;
    }
    g_list_free(members);
    return error;
}

static char *fixture_tile_reader(const char *path, gpointer user_data)
{
    JsonObject *files = user_data;
    JsonNode *node = files != NULL && path != NULL ? json_object_get_member(files, path) : NULL;
    if (node == NULL) return NULL;
    return json_text(node);
}

static char *define_file_navs(GraphicsWorld *world, JsonObject *files)
{
    GList *members = json_object_get_members(files);
    GList *link;
    char *error = NULL;
    for (link = members; error == NULL && link != NULL; link = link->next) {
        const char *key = link->data;
        size_t length;
        char *text;
        JsonNode *node;
        if (key == NULL) continue;
        length = strlen(key);
        if (length < 4 || strcmp(key + length - 4, ".nav") != 0) continue;
        node = json_object_get_member(files, key);
        if (node != NULL && JSON_NODE_HOLDS_VALUE(node) &&
            json_node_get_value_type(node) == G_TYPE_STRING) {
            text = g_strdup(json_node_get_string(node));
        } else {
            text = json_text(node);
        }
        if (text == NULL) {
            error = g_strdup_printf("Navmesh '%s' is not valid JSON.", key);
            break;
        }
        error = own(graphics_world_define_nav(world, key, text));
        g_free(text);
    }
    g_list_free(members);
    return error;
}

static char *define_file_mesh_meta(GraphicsWorld *world, JsonObject *files)
{
    GList *members = json_object_get_members(files);
    GList *link;
    char *error = NULL;
    for (link = members; link != NULL && error == NULL; link = link->next) {
        const char *key = link->data;
        size_t length;
        JsonNode *node;
        char *text;
        char *mesh_path;
        JsonObject *root;
        JsonParser *parser;
        gboolean has_skin = FALSE;
        if (key == NULL) continue;
        length = strlen(key);
        if (length < 6 || strcmp(key + length - 5, ".json") != 0) continue;
        if ((length >= 14 && strcmp(key + length - 14, ".timeline.json") == 0) ||
            (length >= 14 && strcmp(key + length - 14, ".material.json") == 0) ||
            (length >= 13 && strcmp(key + length - 13, ".tileset.json") == 0) ||
            (length >= 10 && strcmp(key + length - 10, ".clip.json") == 0)) continue;
        node = json_object_get_member(files, key);
        if (node == NULL) continue;
        text = json_text(node);
        if (text == NULL) continue;
        parser = json_parser_new();
        if (json_parser_load_from_data(parser, text, -1, NULL)) {
            JsonNode *top = json_parser_get_root(parser);
            root = top != NULL && JSON_NODE_HOLDS_OBJECT(top) ? json_node_get_object(top) : NULL;
            has_skin = root != NULL && json_object_has_member(root, "skin") &&
                JSON_NODE_HOLDS_OBJECT(json_object_get_member(root, "skin"));
        }
        g_object_unref(parser);
        if (has_skin) {
            mesh_path = g_strndup(key, length - 5);
            {
                char *mesh_key = g_strconcat(mesh_path, ".mesh", NULL);
                error = own(graphics_world_define_mesh_meta(world, mesh_key, text));
                g_free(mesh_key);
            }
            g_free(mesh_path);
        }
        g_free(text);
    }
    g_list_free(members);
    return error;
}

static char *define_file_materials(GraphicsWorld *world, JsonObject *files)
{
    GList *members = json_object_get_members(files);
    GList *link;
    char *error = NULL;
    for (link = members; link != NULL && error == NULL; link = link->next) {
        const char *key = link->data;
        size_t length;
        JsonNode *node;
        char *text;
        if (key == NULL) continue;
        length = strlen(key);
        if (length < 14 || strcmp(key + length - 14, ".material.json") != 0) continue;
        node = json_object_get_member(files, key);
        if (node == NULL) continue;
        text = json_text(node);
        if (text == NULL) continue;
        error = own(graphics_world_define_material(world, key, text));
        g_free(text);
    }
    g_list_free(members);
    return error;
}

static char *define_file_timelines(GraphicsWorld *world, JsonObject *files)
{
    GList *members = json_object_get_members(files);
    GList *link;
    char *error = NULL;
    for (link = members; error == NULL && link != NULL; link = link->next) {
        const char *key = link->data;
        size_t length;
        char *text;
        char *read_error = NULL;
        JsonNode *node;
        if (key == NULL) continue;
        length = strlen(key);
        if (length < 14 || strcmp(key + length - 14, ".timeline.json") != 0) continue;
        node = json_object_get_member(files, key);
        if (node != NULL && JSON_NODE_HOLDS_VALUE(node) &&
            json_node_get_value_type(node) == G_TYPE_STRING) {
            text = g_strdup(json_node_get_string(node));
        } else {
            text = json_text(node);
        }
        if (text == NULL) {
            error = g_strdup_printf("Timeline '%s' is not valid JSON.", key);
            break;
        }
        error = own(graphics_world_define_timeline(world, key, text));
        g_free(text);
        (void) read_error;
    }
    g_list_free(members);
    return error;
}

static char *step_field(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    JsonNode *index_node = json_object_get_member(step, "index");
    const char *name = step_string(step, "name");
    GraphicsField *field = NULL;
    char *encoded;
    char *error;
    int index = 0;
    if (name == NULL) name = "";
    if (!json_index(index_node, &index)) return g_strdup("field requires a component index.");
    error = own(graphics_world_field(world, step_id(step), index, name, &field));
    if (error != NULL) return error;
    encoded = graphics_field_canonical(field);
    g_ptr_array_add(calls, g_strdup_printf("field:%s:%s", name, encoded != NULL ? encoded : "null"));
    g_free(encoded);
    graphics_field_free(field);
    return NULL;
}

static char *step_component_field(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    const char *type = step_string(step, "type");
    const char *name = step_string(step, "name");
    if (type == NULL) type = "";
    if (name == NULL) name = "";
    char *encoded = NULL;
    char *error = own(graphics_world_component_field(world, step_id(step), type, name, &encoded));
    if (error != NULL) {
        g_free(encoded);
        return error;
    }
    g_ptr_array_add(calls, g_strdup_printf("componentField:%s:%s:%s",
                                           type, name, encoded != NULL ? encoded : "missing"));
    g_free(encoded);
    return NULL;
}

static char *step_set_gravity(GraphicsWorld *world, JsonObject *step)
{
    double x = 0.0, y = 0.0;
    if (!json_number(json_object_get_member(step, "x"), &x)) return g_strdup("gravity.x must be a finite number.");
    if (!json_number(json_object_get_member(step, "y"), &y)) return g_strdup("gravity.y must be a finite number.");
    return own(graphics_world_set_gravity(world, x, y));
}

static char *step_set_velocity(GraphicsWorld *world, JsonObject *step)
{
    double vx = 0.0, vy = 0.0;
    if (!json_number(json_object_get_member(step, "vx"), &vx)) return g_strdup("vx must be a finite number.");
    if (!json_number(json_object_get_member(step, "vy"), &vy)) return g_strdup("vy must be a finite number.");
    return own(graphics_world_set_velocity(world, step_id(step), vx, vy));
}

static char *step_set_physics_matrix(GraphicsWorld *world, JsonObject *step)
{
    JsonNode *node = json_object_get_member(step, "matrix");
    JsonArray *array;
    const char *rows[32];
    guint i;
    if (node == NULL || !JSON_NODE_HOLDS_ARRAY(node)) {
        return g_strdup("physics matrix must be 32 strings.");
    }
    array = json_node_get_array(node);
    if (json_array_get_length(array) != 32) {
        return g_strdup("physics matrix must be 32 strings.");
    }
    for (i = 0; i < 32; i++) {
        JsonNode *item = json_array_get_element(array, i);
        if (item == NULL || !JSON_NODE_HOLDS_VALUE(item) ||
            json_node_get_value_type(item) != G_TYPE_STRING) {
            return g_strdup("physics matrix must be 32 strings.");
        }
        rows[i] = json_node_get_string(item);
    }
    return own(graphics_world_set_physics_matrix(world, rows));
}

static char *step_body_state(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    const char *id = step_id(step);
    GraphicsBodyState2d state;
    JsonObject *object;
    JsonNode *node;
    char *encoded;
    char *error;
    memset(&state, 0, sizeof state);
    error = own(graphics_world_body_state(world, id, &state));
    if (error != NULL) return error;
    object = json_object_new();
    json_object_set_double_member(object, "x", state.x);
    json_object_set_double_member(object, "y", state.y);
    json_object_set_double_member(object, "vx", state.vx);
    json_object_set_double_member(object, "vy", state.vy);
    json_object_set_double_member(object, "rotation", state.rotation);
    node = json_node_new(JSON_NODE_OBJECT);
    json_node_set_object(node, object);
    json_object_unref(object);
    encoded = json_text(node);
    json_node_unref(node);
    g_ptr_array_add(calls, g_strdup_printf("bodyState:%s:%s", id, encoded));
    g_free(encoded);
    return NULL;
}

static char *step_move2d(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    const char *id = step_id(step);
    double dx = 0.0, dy = 0.0;
    GraphicsMoveResult2d moved;
    char *xs, *ys;
    char *error;
    if (!json_number(json_object_get_member(step, "dx"), &dx)) return g_strdup("dx must be a finite number.");
    if (!json_number(json_object_get_member(step, "dy"), &dy)) return g_strdup("dy must be a finite number.");
    memset(&moved, 0, sizeof moved);
    error = own(graphics_world_move2d(world, id, dx, dy, &moved));
    if (error != NULL) return error;
    xs = js_number(moved.x);
    ys = js_number(moved.y);
    g_ptr_array_add(calls, g_strdup_printf("move2d:%s:%s:%s:%s", id, xs, ys,
                                           moved.grounded ? "true" : "false"));
    g_free(xs);
    g_free(ys);
    return NULL;
}

static char *step_raycast2d(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    double x = 0.0, y = 0.0, dx = 0.0, dy = 0.0, mask_num = 0.0;
    guint32 mask = 0xffffffffu;
    gboolean has_hit = FALSE;
    GraphicsRaycastHit2d hit;
    char *error;
    if (!json_number(json_object_get_member(step, "x"), &x)) return g_strdup("x must be a finite number.");
    if (!json_number(json_object_get_member(step, "y"), &y)) return g_strdup("y must be a finite number.");
    if (!json_number(json_object_get_member(step, "dx"), &dx)) return g_strdup("dx must be a finite number.");
    if (!json_number(json_object_get_member(step, "dy"), &dy)) return g_strdup("dy must be a finite number.");
    if (json_object_has_member(step, "mask") &&
        json_number(json_object_get_member(step, "mask"), &mask_num)) {
        mask = (guint32) ((guint64) mask_num & 0xffffffffu);
    }
    memset(&hit, 0, sizeof hit);
    error = own(graphics_world_raycast2d(world, x, y, dx, dy, mask, &has_hit, &hit));
    if (error != NULL) {
        g_free(hit.id);
        return error;
    }
    if (!has_hit) {
        g_free(hit.id);
        g_ptr_array_add(calls, g_strdup("raycast2d:null"));
        return NULL;
    }
    {
        JsonObject *object = json_object_new();
        JsonNode *node;
        char *encoded;
        json_object_set_string_member(object, "id", hit.id != NULL ? hit.id : "");
        json_object_set_double_member(object, "x", hit.x);
        json_object_set_double_member(object, "y", hit.y);
        json_object_set_double_member(object, "nx", hit.nx);
        json_object_set_double_member(object, "ny", hit.ny);
        json_object_set_double_member(object, "distance", hit.distance);
        node = json_node_new(JSON_NODE_OBJECT);
        json_node_set_object(node, object);
        json_object_unref(object);
        encoded = json_text(node);
        json_node_unref(node);
        g_ptr_array_add(calls, g_strdup_printf("raycast2d:%s", encoded));
        g_free(encoded);
        g_free(hit.id);
    }
    return NULL;
}

static char *step_overlap2d(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    double x = 0.0, y = 0.0, radius = 0.0, mask_num = 0.0;
    guint32 mask = 0xffffffffu;
    GPtrArray *ids = NULL;
    JsonArray *array;
    JsonNode *node;
    char *encoded;
    char *error;
    guint i;
    if (!json_number(json_object_get_member(step, "x"), &x)) return g_strdup("x must be a finite number.");
    if (!json_number(json_object_get_member(step, "y"), &y)) return g_strdup("y must be a finite number.");
    if (!json_number(json_object_get_member(step, "radius"), &radius)) return g_strdup("radius must be a finite number.");
    if (json_object_has_member(step, "mask") &&
        json_number(json_object_get_member(step, "mask"), &mask_num)) {
        mask = (guint32) ((guint64) mask_num & 0xffffffffu);
    }
    error = own(graphics_world_overlap2d(world, x, y, radius, mask, &ids));
    if (error != NULL) {
        if (ids != NULL) g_ptr_array_free(ids, TRUE);
        return error;
    }
    array = json_array_new();
    for (i = 0; ids != NULL && i < ids->len; i++) {
        json_array_add_string_element(array, g_ptr_array_index(ids, i));
    }
    if (ids != NULL) g_ptr_array_free(ids, TRUE);
    node = json_node_new(JSON_NODE_ARRAY);
    json_node_set_array(node, array);
    json_array_unref(array);
    encoded = json_text(node);
    json_node_unref(node);
    g_ptr_array_add(calls, g_strdup_printf("overlap2d:%s", encoded));
    g_free(encoded);
    return NULL;
}

static char *define_audio_clips(GraphicsWorld *world, JsonObject *fixture)
{
    JsonNode *node;
    JsonObject *table;
    GList *members;
    GList *link;
    char *error = NULL;
    if (!json_object_has_member(fixture, "audioClips")) return NULL;
    node = json_object_get_member(fixture, "audioClips");
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("audioClips must be an object.");
    table = json_node_get_object(node);
    members = json_object_get_members(table);
    for (link = members; error == NULL && link != NULL; link = link->next) {
        const char *key = link->data;
        JsonObject *definition = json_node_get_object(json_object_get_member(table, key));
        JsonArray *sample_nodes;
        float *samples;
        int count, index;
        double rate = 44100.0, channels = 1.0;
        if (definition == NULL) { error = g_strdup("an audio clip must be an object."); break; }
        sample_nodes = json_object_has_member(definition, "samples")
            ? json_node_get_array(json_object_get_member(definition, "samples")) : NULL;
        count = sample_nodes != NULL ? (int) json_array_get_length(sample_nodes) : 0;
        samples = g_new0(float, count > 0 ? count : 1);
        for (index = 0; index < count; index++) {
            double value = 0.0;
            if (!json_number(json_array_get_element(sample_nodes, index), &value)) value = 0.0;
            samples[index] = (float) value;
        }
        json_number(json_object_get_member(definition, "rate"), &rate);
        if (!json_object_has_member(definition, "rate")) rate = 44100.0;
        if (json_object_has_member(definition, "channels")) {
            json_number(json_object_get_member(definition, "channels"), &channels);
        }
        if (channels != 1.0 && channels != 2.0) channels = 1.0;
        error = own(graphics_world_define_audio(world, key, samples, count / (int) channels,
                                                (int) channels, (int) rate));
        g_free(samples);
    }
    g_list_free(members);
    return error;
}

static char *step_capture(GraphicsWorld *world, GPtrArray *calls)
{
    GPtrArray *ids = graphics_world_live_order(world);
    JsonArray *nodes = json_array_new();
    char *encoded;
    guint index;
    JsonObject *root = json_object_new();
    for (index = 0; ids != NULL && index < ids->len; index++) {
        const char *id = g_ptr_array_index(ids, index);
        GraphicsNodeDetail *detail = NULL;
        JsonObject *item = json_object_new();
        JsonArray *parts = json_array_new();
        guint part_index;
        if (graphics_world_node(world, id, &detail) != NULL || detail == NULL) continue;
        json_object_set_string_member(item, "id", detail->id);
        json_object_set_string_member(item, "scene", detail->scene != NULL ? detail->scene : "");
        json_object_set_double_member(item, "x", detail->local.x);
        json_object_set_double_member(item, "y", detail->local.y);
        json_object_set_double_member(item, "z", detail->local.z);
        json_object_set_double_member(item, "rotation", detail->local.rotation);
        json_object_set_double_member(item, "rotationX", detail->local.rotation_x);
        json_object_set_double_member(item, "rotationY", detail->local.rotation_y);
        json_object_set_double_member(item, "rotationZ", detail->local.rotation_z);
        for (part_index = 0; detail->parts != NULL && part_index < detail->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(detail->parts, part_index);
            JsonObject *entry = json_object_new();
            JsonObject *fields = json_object_new();
            GList *members;
            GList *link;
            json_object_set_int_member(entry, "index", (gint64) part_index);
            members = part->record != NULL ? json_object_get_members(part->record) : NULL;
            for (link = members; link != NULL; link = link->next) {
                const char *name = link->data;
                if (g_str_equal(name, "type")) continue;
                json_object_set_member(fields, name,
                    json_node_copy(json_object_get_member(part->record, name)));
            }
            g_list_free(members);
            json_object_set_object_member(entry, "fields", fields);
            json_array_add_object_element(parts, entry);
        }
        json_object_set_array_member(item, "components", parts);
        json_array_add_object_element(nodes, item);
        graphics_node_detail_free(detail);
    }
    g_ptr_array_free(ids, TRUE);
    json_object_set_array_member(root, "nodes", nodes);
    {
        JsonNode *node = json_node_new(JSON_NODE_OBJECT);
        json_node_set_object(node, root);
        encoded = json_text(node);
        json_node_unref(node);
    }
    json_object_unref(root);
    g_ptr_array_add(calls, g_strdup_printf("capture:%s", encoded));
    g_free(encoded);
    return NULL;
}

static char *step_audio(GraphicsWorld *world, JsonObject *step)
{
    const char *id = step_id(step);
    const char *action = step_string(step, "action");
    return own(graphics_world_audio(world, id, action != NULL ? action : ""));
}

static char *step_mix(GraphicsWorld *world, JsonObject *step)
{
    const char *group = step_string(step, "group");
    double volume = 0.0;
    if (!json_number(json_object_get_member(step, "volume"), &volume)) {
        return g_strdup("volume must be a finite number.");
    }
    return own(graphics_world_mix(world, group != NULL ? group : "", volume));
}

static char *step_legacy_play(GraphicsWorld *world, JsonObject *step)
{
    const char *clip = step_string(step, "clip");
    return own(graphics_world_play_legacy(world, clip != NULL ? clip : ""));
}

static char *step_decode_wav(GraphicsWorld *world, JsonObject *step)
{
    const char *clip = step_string(step, "clip");
    const char *data = step_string(step, "data");
    gsize length = 0;
    guint8 *bytes;
    char *error;
    if (clip == NULL) clip = "";
    if (data == NULL) data = "";
    bytes = g_base64_decode(data, &length);
    error = own(graphics_world_decode_audio_wav(world, clip, bytes, length));
    g_free(bytes);
    return error;
}

static char *step_render_audio(GraphicsWorld *world, JsonObject *step, GPtrArray *calls)
{
    int frames = 0;
    gint16 *output;
    JsonArray *values;
    JsonNode *node;
    char *encoded;
    int index;
    if (!json_integer(json_object_get_member(step, "frames"), &frames) || frames < 1) {
        return g_strdup("frames must be an integer.");
    }
    output = graphics_world_render_audio(world, frames, NULL);
    values = json_array_new();
    for (index = 0; index < frames * 2; index++) {
        json_array_add_int_element(values, output != NULL ? output[index] : 0);
    }
    g_free(output);
    node = json_node_new(JSON_NODE_ARRAY);
    json_node_set_array(node, values);
    json_array_unref(values);
    encoded = json_text(node);
    json_node_unref(node);
    g_ptr_array_add(calls, g_strdup_printf("renderAudio:%s", encoded));
    g_free(encoded);
    return NULL;
}

static void fixture_json_string(GString *out, const char *text)
{
    const unsigned char *cursor = (const unsigned char *) (text != NULL ? text : "");
    g_string_append_c(out, '"');
    while (*cursor != '\0') {
        if (*cursor == '"' || *cursor == '\\') {
            g_string_append_c(out, '\\');
            g_string_append_c(out, (char) *cursor);
        } else if (*cursor < 0x20) {
            g_string_append_printf(out, "\\u%04x", *cursor);
        } else {
            g_string_append_c(out, (char) *cursor);
        }
        cursor++;
    }
    g_string_append_c(out, '"');
}

static char *fixture_mesh_draw(GraphicsWorld *world, const char *id, GPtrArray *calls)
{
    GPtrArray *visuals = graphics_world_visuals(world);
    GraphicsVisual *visual = NULL;
    guint index;
    GString *out;
    for (index = 0; index < visuals->len; index++) {
        GraphicsVisual *candidate = g_ptr_array_index(visuals, index);
        if (candidate->id != NULL && g_str_equal(candidate->id, id)) { visual = candidate; break; }
    }
    if (visual == NULL) {
        g_ptr_array_free(visuals, TRUE);
        return g_strdup_printf("Graphics object '%s' has no sprite or mesh.", id);
    }
    out = g_string_new("meshDraw:{\"mesh\":");
    fixture_json_string(out, visual->mesh != NULL && visual->mesh_path != NULL ? visual->mesh_path : "");
    g_string_append(out, ",\"shape\":");
    fixture_json_string(out, visual->shape != NULL ? visual->shape : "box");
    g_string_append(out, ",\"vertices\":");
    {
        const float *render_vertices = visual->skinned && visual->skin_vertices != NULL
            ? (const float *) visual->skin_vertices->data
            : (visual->mesh != NULL ? visual->mesh->render_vertices : NULL);
        guint render_count = visual->mesh != NULL
            ? visual->mesh->render_vertex_count * 6u : 0u;
        if (render_vertices != NULL) {
            guint vertex;
            g_string_append_c(out, '[');
            for (vertex = 0; vertex < render_count; vertex++) {
                char *number = js_number((double) render_vertices[vertex]);
                if (vertex > 0) g_string_append_c(out, ',');
                g_string_append(out, number);
                g_free(number);
            }
            g_string_append_c(out, ']');
        } else out = g_string_append(out, "null");
    }
    g_string_append(out, ",\"uvs\":");
    if (visual->mesh != NULL && visual->mesh->render_uvs != NULL) {
        guint vertex;
        g_string_append_c(out, '[');
        for (vertex = 0; vertex < visual->mesh->render_vertex_count * 2u; vertex++) {
            char *number = js_number((double) visual->mesh->render_uvs[vertex]);
            if (vertex > 0) g_string_append_c(out, ',');
            g_string_append(out, number);
            g_free(number);
        }
        g_string_append_c(out, ']');
    } else out = g_string_append(out, "null");
    g_string_append(out, ",\"materialPath\":");
    fixture_json_string(out, visual->material_path != NULL ? visual->material_path : "");
    g_string_append(out, ",\"material\":");
    if (visual->material == NULL) out = g_string_append(out, "null");
    else {
        char *cutoff = js_number(visual->material->cutoff);
        g_string_append(out, "{\"shader\":");
        fixture_json_string(out, visual->material->shader);
        g_string_append(out, ",\"color\":");
        fixture_json_string(out, visual->material->color);
        g_string_append(out, ",\"albedo\":");
        fixture_json_string(out, visual->material->albedo);
        g_string_append(out, ",\"cutoff\":");
        g_string_append(out, cutoff);
        g_string_append(out, ",\"blend\":");
        fixture_json_string(out, visual->material->blend);
        g_string_append_c(out, '}');
        g_free(cutoff);
    }
    g_string_append_c(out, '}');
    g_ptr_array_add(calls, g_string_free(out, FALSE));
    g_ptr_array_free(visuals, TRUE);
    return NULL;
}


#define REPL_NODES 32
#define REPL_PEERS 8
#define REPL_FIELDS 16
#define REPL_KINDS 128

typedef struct {
    char key[64];
    char *value;
} ReplField;

typedef struct {
    char id[64];
    char path[128];
    char owner[64];
    double x, y, z, rotation, rotation_x, rotation_y, rotation_z;
    gboolean dirty;
    ReplField fields[REPL_FIELDS];
    int field_count;
} ReplNode;

typedef struct {
    char id[64];
    double x, y, z;
    ReplNode nodes[REPL_NODES];
    int node_count;
    const char *kinds[REPL_KINDS];
    int kind_count;
    int calls;
} ReplPeer;

typedef struct {
    char id[64];
    double radius;
} ReplInterest;

static ReplNode repl_nodes[REPL_NODES];
static int repl_node_count;
static ReplPeer repl_peers[REPL_PEERS];
static int repl_peer_count;
static ReplInterest repl_interest[REPL_NODES];
static int repl_interest_count;

static void repl_reset(void)
{
    repl_node_count = 0;
    repl_peer_count = 0;
    repl_interest_count = 0;
}

static double repl_number(JsonObject *step, const char *name, double fallback)
{
    double value = 0.0;
    if (json_number(json_object_get_member(step, name), &value)) return value;
    return fallback;
}

static ReplNode *repl_find_node(ReplNode *nodes, int *count, const char *id)
{
    int index;
    for (index = 0; index < *count; index++) {
        if (g_str_equal(nodes[index].id, id)) return &nodes[index];
    }
    return NULL;
}

static ReplPeer *repl_find_peer(const char *id)
{
    int index;
    for (index = 0; index < repl_peer_count; index++) {
        if (g_str_equal(repl_peers[index].id, id)) return &repl_peers[index];
    }
    return NULL;
}

static void repl_copy_node(ReplNode *target, const ReplNode *source)
{
    int index;
    *target = *source;
    target->field_count = source->field_count;
    for (index = 0; index < source->field_count; index++) {
        g_strlcpy(target->fields[index].key, source->fields[index].key, sizeof target->fields[index].key);
        target->fields[index].value = g_strdup(source->fields[index].value);
    }
}

static void repl_set_field(ReplNode *node, const char *key, const char *raw)
{
    int index;
    for (index = 0; index < node->field_count; index++) {
        if (g_str_equal(node->fields[index].key, key)) {
            g_free(node->fields[index].value);
            node->fields[index].value = g_strdup(raw);
            return;
        }
    }
    if (node->field_count >= REPL_FIELDS) return;
    g_strlcpy(node->fields[node->field_count].key, key, sizeof node->fields[node->field_count].key);
    node->fields[node->field_count].value = g_strdup(raw);
    node->field_count += 1;
}

static void repl_merge_fields(ReplNode *node, JsonObject *fields)
{
    GList *members;
    GList *link;
    if (fields == NULL) return;
    members = json_object_get_members(fields);
    for (link = members; link != NULL; link = link->next) {
        const char *name = link->data;
        JsonNode *value = json_object_get_member(fields, name);
        if (value != NULL) {
            char *raw = json_text(value);
            repl_set_field(node, name, raw);
            g_free(raw);
        }
    }
    g_list_free(members);
}

static void repl_append_kind(ReplPeer *peer, const char *kind)
{
    if (peer->kind_count < REPL_KINDS) peer->kinds[peer->kind_count++] = kind;
}

static void repl_peer_spawn(ReplPeer *peer, const ReplNode *node)
{
    ReplNode *target;
    if (repl_find_node(peer->nodes, &peer->node_count, node->id) != NULL) return;
    if (peer->node_count >= REPL_NODES) return;
    target = &peer->nodes[peer->node_count++];
    memset(target, 0, sizeof *target);
    g_strlcpy(target->id, node->id, sizeof target->id);
    g_strlcpy(target->path, node->path, sizeof target->path);
    target->x = node->x;
    target->y = node->y;
    target->z = node->z;
}

static void repl_peer_remove(ReplPeer *peer, const char *id)
{
    int index;
    for (index = 0; index < peer->node_count; index++) {
        if (!g_str_equal(peer->nodes[index].id, id)) continue;
        peer->nodes[index] = peer->nodes[peer->node_count - 1];
        peer->node_count -= 1;
        return;
    }
}

static char *repl_step(JsonObject *step, const char *op, GPtrArray *calls, gboolean *handled)
{
    JsonNode *fields_node;
    *handled = TRUE;
    if (g_str_equal(op, "replicate")) {
        return NULL;
    }
    if (g_str_equal(op, "replPeer")) {
        ReplPeer *peer;
        if (repl_peer_count >= REPL_PEERS) return NULL;
        peer = &repl_peers[repl_peer_count++];
        memset(peer, 0, sizeof *peer);
        g_strlcpy(peer->id, step_string(step, "id") != NULL ? step_string(step, "id") : "", sizeof peer->id);
        peer->x = repl_number(step, "x", 0.0);
        peer->y = repl_number(step, "y", 0.0);
        peer->z = repl_number(step, "z", 0.0);
        return NULL;
    }
    if (g_str_equal(op, "replMovePeer")) {
        ReplPeer *peer = repl_find_peer(step_string(step, "id") != NULL ? step_string(step, "id") : "");
        if (peer != NULL) {
            peer->x = repl_number(step, "x", 0.0);
            peer->y = repl_number(step, "y", 0.0);
            peer->z = repl_number(step, "z", 0.0);
        }
        return NULL;
    }
    if (g_str_equal(op, "replSpawn")) {
        ReplNode *node;
        int index;
        if (repl_node_count >= REPL_NODES) return NULL;
        node = &repl_nodes[repl_node_count++];
        memset(node, 0, sizeof *node);
        g_strlcpy(node->id, step_string(step, "id") != NULL ? step_string(step, "id") : "", sizeof node->id);
        g_strlcpy(node->path, step_string(step, "path") != NULL ? step_string(step, "path") : "", sizeof node->path);
        g_strlcpy(node->owner, step_string(step, "owner") != NULL ? step_string(step, "owner") : "host", sizeof node->owner);
        node->x = repl_number(step, "x", 0.0);
        node->y = repl_number(step, "y", 0.0);
        node->z = repl_number(step, "z", 0.0);
        for (index = 0; index < repl_peer_count; index++) {
            repl_append_kind(&repl_peers[index], "spawn");
            repl_peer_spawn(&repl_peers[index], node);
        }
        return NULL;
    }
    if (g_str_equal(op, "replMutate")) {
        ReplNode *node = repl_find_node(repl_nodes, &repl_node_count,
            step_string(step, "id") != NULL ? step_string(step, "id") : "");
        if (node == NULL) return NULL;
        fields_node = json_object_get_member(step, "fields");
        if (fields_node != NULL && JSON_NODE_HOLDS_OBJECT(fields_node)) {
            repl_merge_fields(node, json_node_get_object(fields_node));
        }
        if (json_object_has_member(step, "x")) node->x = repl_number(step, "x", node->x);
        if (json_object_has_member(step, "y")) node->y = repl_number(step, "y", node->y);
        if (json_object_has_member(step, "z")) node->z = repl_number(step, "z", node->z);
        if (json_object_has_member(step, "rotation")) node->rotation = repl_number(step, "rotation", node->rotation);
        if (json_object_has_member(step, "rotationX")) node->rotation_x = repl_number(step, "rotationX", node->rotation_x);
        if (json_object_has_member(step, "rotationY")) node->rotation_y = repl_number(step, "rotationY", node->rotation_y);
        if (json_object_has_member(step, "rotationZ")) node->rotation_z = repl_number(step, "rotationZ", node->rotation_z);
        node->dirty = TRUE;
        return NULL;
    }
    if (g_str_equal(op, "replPublish")) {
        ReplNode changed[REPL_NODES];
        int changed_count = 0;
        int index;
        for (index = 0; index < repl_node_count; index++) {
            if (!repl_nodes[index].dirty) continue;
            repl_copy_node(&changed[changed_count++], &repl_nodes[index]);
            repl_nodes[index].dirty = FALSE;
        }
        if (changed_count == 0) return NULL;
        for (index = 0; index < repl_peer_count; index++) {
            ReplPeer *peer = &repl_peers[index];
            ReplNode visible[REPL_NODES];
            int visible_count = 0;
            int item;
            for (item = 0; item < changed_count; item++) {
                ReplNode *node = &changed[item];
                double radius = 0.0;
                int interest_index;
                gboolean inside = TRUE;
                for (interest_index = 0; interest_index < repl_interest_count; interest_index++) {
                    if (g_str_equal(repl_interest[interest_index].id, node->id)) {
                        radius = repl_interest[interest_index].radius;
                        break;
                    }
                }
                if (radius > 0.0) {
                    double dx = peer->x - node->x;
                    double dy = peer->y - node->y;
                    double dz = peer->z - node->z;
                    inside = sqrt(dx * dx + dy * dy + dz * dz) <= radius;
                }
                if (inside) repl_copy_node(&visible[visible_count++], node);
            }
            if (visible_count == 0) continue;
            repl_append_kind(peer, "state");
            for (item = 0; item < visible_count; item++) {
                ReplNode *node = &visible[item];
                ReplNode *target = repl_find_node(peer->nodes, &peer->node_count, node->id);
                if (target == NULL) {
                    if (peer->node_count >= REPL_NODES) continue;
                    target = &peer->nodes[peer->node_count++];
                    memset(target, 0, sizeof *target);
                    g_strlcpy(target->id, node->id, sizeof target->id);
                }
                target->x = node->x;
                target->y = node->y;
                target->z = node->z;
                target->rotation = node->rotation;
                target->rotation_x = node->rotation_x;
                target->rotation_y = node->rotation_y;
                target->rotation_z = node->rotation_z;
                {
                    int field_index;
                    for (field_index = 0; field_index < node->field_count; field_index++) {
                        repl_set_field(target, node->fields[field_index].key, node->fields[field_index].value);
                    }
                }
            }
        }
        return NULL;
    }
    if (g_str_equal(op, "replInterest")) {
        const char *id = step_string(step, "id") != NULL ? step_string(step, "id") : "";
        if (repl_interest_count < REPL_NODES) {
            ReplInterest *entry = &repl_interest[repl_interest_count++];
            g_strlcpy(entry->id, id, sizeof entry->id);
            entry->radius = repl_number(step, "radius", 0.0);
        }
        return NULL;
    }
    if (g_str_equal(op, "replRemote")) {
        const char *caller = step_string(step, "caller") != NULL ? step_string(step, "caller") : "host";
        const char *id = step_string(step, "id") != NULL ? step_string(step, "id") : "";
        ReplNode *node = repl_find_node(repl_nodes, &repl_node_count, id);
        gboolean ok = node != NULL && (g_str_equal(caller, "host") || g_str_equal(caller, node->owner));
        int index;
        if (ok) {
            for (index = 0; index < repl_peer_count; index++) {
                repl_append_kind(&repl_peers[index], "call");
                if (repl_find_node(repl_peers[index].nodes, &repl_peers[index].node_count, id) != NULL) {
                    repl_peers[index].calls += 1;
                }
            }
        }
        g_ptr_array_add(calls, g_strdup_printf("replRemote:%s:%s:%s", caller, id, ok ? "true" : "false"));
        return NULL;
    }
    if (g_str_equal(op, "replRemove")) {
        const char *id = step_string(step, "id") != NULL ? step_string(step, "id") : "";
        int index;
        for (index = 0; index < repl_node_count; index++) {
            if (!g_str_equal(repl_nodes[index].id, id)) continue;
            repl_nodes[index] = repl_nodes[repl_node_count - 1];
            repl_node_count -= 1;
            break;
        }
        for (index = 0; index < repl_peer_count; index++) {
            repl_append_kind(&repl_peers[index], "remove");
            repl_peer_remove(&repl_peers[index], id);
        }
        return NULL;
    }
    if (g_str_equal(op, "replNode")) {
        const char *peer_id = step_string(step, "peer") != NULL ? step_string(step, "peer") : "";
        const char *id = step_string(step, "id") != NULL ? step_string(step, "id") : "";
        ReplPeer *peer = repl_find_peer(peer_id);
        ReplNode *node = peer != NULL ? repl_find_node(peer->nodes, &peer->node_count, id) : NULL;
        GString *line = g_string_new("replNode:");
        g_string_append_printf(line, "%s:%s:", peer_id, id);
        if (node == NULL) {
            g_string_append(line, "null");
        } else {
            char *nx = js_number(node->x);
            char *ny = js_number(node->y);
            char *nz = js_number(node->z);
            int index;
            g_string_append_printf(line, "{\"x\":%s,\"y\":%s,\"z\":%s,\"fields\":{", nx, ny, nz);
            for (index = 0; index < node->field_count; index++) {
                if (index > 0) g_string_append_c(line, ',');
                g_string_append_printf(line, "\"%s\":%s", node->fields[index].key, node->fields[index].value);
            }
            g_string_append(line, "}}");
            g_free(nx);
            g_free(ny);
            g_free(nz);
        }
        g_ptr_array_add(calls, g_string_free(line, FALSE));
        return NULL;
    }
    if (g_str_equal(op, "replKinds")) {
        const char *peer_id = step_string(step, "peer") != NULL ? step_string(step, "peer") : "";
        ReplPeer *peer = repl_find_peer(peer_id);
        GString *line = g_string_new("replKinds:");
        int index;
        g_string_append_printf(line, "%s:[", peer_id);
        for (index = 0; peer != NULL && index < peer->kind_count; index++) {
            if (index > 0) g_string_append_c(line, ',');
            g_string_append_printf(line, "\"%s\"", peer->kinds[index]);
        }
        g_string_append_c(line, ']');
        g_ptr_array_add(calls, g_string_free(line, FALSE));
        return NULL;
    }
    if (g_str_equal(op, "replCalls")) {
        const char *peer_id = step_string(step, "peer") != NULL ? step_string(step, "peer") : "";
        ReplPeer *peer = repl_find_peer(peer_id);
        g_ptr_array_add(calls, g_strdup_printf("replCalls:%s:%d", peer_id, peer != NULL ? peer->calls : 0));
        return NULL;
    }
    *handled = FALSE;
    return NULL;
}

static char *apply_step(GraphicsWorld *world, JsonObject *files, const char *scene_path,
                        JsonObject *step, GPtrArray *calls)
{
    JsonNode *op_node = json_object_get_member(step, "op");
    const char *op;
    if (op_node == NULL || !JSON_NODE_HOLDS_VALUE(op_node) ||
        json_node_get_value_type(op_node) != G_TYPE_STRING ||
        json_node_get_string(op_node) == NULL) {
        return g_strdup("Unknown fixture op ''.");
    }
    op = json_node_get_string(op_node);
    {
        gboolean handled = FALSE;
        char *repl_error = repl_step(step, op, calls, &handled);
        if (repl_error != NULL || handled) return repl_error;
    }
    if (g_str_equal(op, "setQuality")) {
        JsonNode *shadows_node = json_object_get_member(step, "shadows");
        if (shadows_node == NULL || !JSON_NODE_HOLDS_VALUE(shadows_node) ||
            json_node_get_value_type(shadows_node) != G_TYPE_BOOLEAN) {
            return g_strdup("quality.shadows must be a boolean.");
        }
        graphics_world_set_quality(world, json_node_get_boolean(shadows_node));
        return NULL;
    }
    if (g_str_equal(op, "meshDraw")) {
        return fixture_mesh_draw(world, json_object_get_string_member_with_default(step, "id", ""), calls);
    }
    if (g_str_equal(op, "meshCalls")) {
        char *json = graphics_world_mesh_calls_json(world);
        g_ptr_array_add(calls, g_strdup_printf("meshCalls:%s", json != NULL ? json : "[]"));
        g_free(json);
        return NULL;
    }
    if (g_str_equal(op, "shadowPasses")) {
        char *json;
        GPtrArray *visuals = graphics_world_visuals(world);
        if (visuals != NULL) g_ptr_array_free(visuals, TRUE);
        json = graphics_world_shadow_passes_json(world);
        g_ptr_array_add(calls, g_strdup_printf("shadowPasses:%s", json != NULL ? json : "[]"));
        g_free(json);
        return NULL;
    }
    if (g_str_equal(op, "fogFactor")) {
        double distance = 0.0;
        char *num;
        char *value;
        if (!json_number(json_object_get_member(step, "distance"), &distance)) {
            return g_strdup("distance must be a finite number.");
        }
        num = js_number(distance);
        value = js_number(graphics_world_fog_factor(world, distance));
        g_ptr_array_add(calls, g_strdup_printf("fogFactor:%s:%s", num, value));
        g_free(num);
        g_free(value);
        return NULL;
    }
    if (g_str_equal(op, "logs")) {
        char *json;
        GPtrArray *visuals = graphics_world_visuals(world);
        if (visuals != NULL) g_ptr_array_free(visuals, TRUE);
        json = graphics_world_logs_json(world);
        g_ptr_array_add(calls, g_strdup_printf("logs:%s", json != NULL ? json : "[]"));
        g_free(json);
        return NULL;
    }
    if (g_str_equal(op, "renderInfo")) {
        char *json = graphics_world_render_info_json(world);
        g_ptr_array_add(calls, g_strdup_printf("renderInfo:%s", json != NULL ? json : "{}"));
        g_free(json);
        return NULL;
    }
    if (g_str_equal(op, "frame")) return step_frame(world, step, calls);
    if (g_str_equal(op, "phase")) return step_phase(world, step, calls);
    if (g_str_equal(op, "set")) return step_set(world, step, calls);
    if (g_str_equal(op, "pause")) return step_pause(world, step);
    if (g_str_equal(op, "timeScale")) return step_time_scale(world, step);
    if (g_str_equal(op, "remove")) return step_remove(world, step, calls);
    if (g_str_equal(op, "addComponent")) return step_add_component(world, step, calls);
    if (g_str_equal(op, "removeComponent")) return step_remove_component(world, step, calls);
    if (g_str_equal(op, "setField")) return step_set_field(world, step);
    if (g_str_equal(op, "instantiate")) return step_instantiate(world, files, scene_path, step, calls);
    if (g_str_equal(op, "broadcast")) return step_broadcast(world, step, calls);
    if (g_str_equal(op, "after")) return step_timer(world, step, FALSE);
    if (g_str_equal(op, "every")) return step_timer(world, step, TRUE);
    if (g_str_equal(op, "cancel")) return step_cancel(world, step);
    if (g_str_equal(op, "load")) return step_load(world, files, step, calls, FALSE);
    if (g_str_equal(op, "loadAdditive")) return step_load(world, files, step, calls, TRUE);
    if (g_str_equal(op, "unload")) return step_unload(world, step, calls);
    if (g_str_equal(op, "sample")) return step_sample(world, step);
    if (g_str_equal(op, "setParameter")) return step_set_parameter(world, step);
    if (g_str_equal(op, "setTrigger")) return step_set_trigger(world, step);
    if (g_str_equal(op, "pointer")) return step_pointer(world, step, calls);
    if (g_str_equal(op, "field")) return step_field(world, step, calls);
    if (g_str_equal(op, "componentField")) return step_component_field(world, step, calls);
    if (g_str_equal(op, "setGravity")) return step_set_gravity(world, step);
    if (g_str_equal(op, "setVelocity3d")) {
        double vx = 0.0, vy = 0.0, vz = 0.0;
        if (!json_number(json_object_get_member(step, "vx"), &vx)) return g_strdup("vx must be a finite number.");
        if (!json_number(json_object_get_member(step, "vy"), &vy)) return g_strdup("vy must be a finite number.");
        if (!json_number(json_object_get_member(step, "vz"), &vz)) return g_strdup("vz must be a finite number.");
        return own(graphics_world_set_velocity3d(world, step_id(step), vx, vy, vz));
    }
    if (g_str_equal(op, "bodyState3d")) {
        const char *id = step_id(step);
        GraphicsBodyState3d state;
        char *xs, *ys, *zs, *vxs, *vys, *vzs;
        char *error;
        memset(&state, 0, sizeof state);
        error = own(graphics_world_body_state3d(world, id, &state));
        if (error != NULL) return error;
        xs = js_number(state.x); ys = js_number(state.y); zs = js_number(state.z);
        vxs = js_number(state.vx); vys = js_number(state.vy); vzs = js_number(state.vz);
        g_ptr_array_add(calls, g_strdup_printf(
            "bodyState3d:%s:{\"x\":%s,\"y\":%s,\"z\":%s,\"vx\":%s,\"vy\":%s,\"vz\":%s}",
            id, xs, ys, zs, vxs, vys, vzs));
        g_free(xs); g_free(ys); g_free(zs); g_free(vxs); g_free(vys); g_free(vzs);
        return NULL;
    }
    if (g_str_equal(op, "move3d")) {
        const char *id = step_id(step);
        double dx = 0.0, dy = 0.0, dz = 0.0;
        gboolean grounded = FALSE;
        const char *error;
        if (!json_number(json_object_get_member(step, "dx"), &dx)) return g_strdup("dx must be a finite number.");
        if (!json_number(json_object_get_member(step, "dy"), &dy)) return g_strdup("dy must be a finite number.");
        if (!json_number(json_object_get_member(step, "dz"), &dz)) return g_strdup("dz must be a finite number.");
        error = graphics_world_move3d(world, id, dx, dy, dz, &grounded);
        if (error != NULL) return g_strdup(error);
        g_ptr_array_add(calls, g_strdup_printf("move3d:%s:%s", id, grounded ? "true" : "false"));
        return NULL;
    }
    if (g_str_equal(op, "raycast3d")) {
        JsonObject *origin = NULL, *direction = NULL;
        JsonNode *onode = json_object_get_member(step, "origin");
        JsonNode *dnode = json_object_get_member(step, "direction");
        double ox = 0.0, oy = 0.0, oz = 0.0, dx = 0.0, dy = 0.0, dz = 0.0, mask_num = 0.0;
        guint32 mask = 0xffffffffu;
        GraphicsRaycastHit3d hit;
        const char *error;
        if (onode == NULL || !JSON_NODE_HOLDS_OBJECT(onode) ||
            dnode == NULL || !JSON_NODE_HOLDS_OBJECT(dnode)) {
            return g_strdup("origin must be an object.");
        }
        origin = json_node_get_object(onode);
        direction = json_node_get_object(dnode);
        if (!json_number(json_object_get_member(origin, "x"), &ox)) return g_strdup("origin.x must be a finite number.");
        if (!json_number(json_object_get_member(origin, "y"), &oy)) return g_strdup("origin.y must be a finite number.");
        if (!json_number(json_object_get_member(origin, "z"), &oz)) return g_strdup("origin.z must be a finite number.");
        if (!json_number(json_object_get_member(direction, "x"), &dx)) return g_strdup("direction.x must be a finite number.");
        if (!json_number(json_object_get_member(direction, "y"), &dy)) return g_strdup("direction.y must be a finite number.");
        if (!json_number(json_object_get_member(direction, "z"), &dz)) return g_strdup("direction.z must be a finite number.");
        if (json_object_has_member(step, "mask") && json_number(json_object_get_member(step, "mask"), &mask_num)) {
            mask = (guint32) ((guint64) mask_num & 0xffffffffu);
        }
        memset(&hit, 0, sizeof hit);
        error = graphics_world_raycast3d(world, ox, oy, oz, dx, dy, dz, mask, &hit);
        if (error != NULL) {
            g_free(hit.id);
            return g_strdup(error);
        }
        if (!hit.hit) {
            g_free(hit.id);
            g_ptr_array_add(calls, g_strdup("raycast3d:null"));
            return NULL;
        }
        {
            char *xs = js_number(hit.x), *ys = js_number(hit.y), *zs = js_number(hit.z);
            char *nxs = js_number(hit.nx), *nys = js_number(hit.ny), *nzs = js_number(hit.nz);
            char *ds = js_number(hit.distance);
            g_ptr_array_add(calls, g_strdup_printf(
                "raycast3d:{\"id\":\"%s\",\"x\":%s,\"y\":%s,\"z\":%s,"
                "\"nx\":%s,\"ny\":%s,\"nz\":%s,\"distance\":%s}",
                hit.id != NULL ? hit.id : "", xs, ys, zs, nxs, nys, nzs, ds));
            g_free(xs); g_free(ys); g_free(zs); g_free(nxs); g_free(nys); g_free(nzs); g_free(ds);
        }
        g_free(hit.id);
        return NULL;
    }
    if (g_str_equal(op, "setVelocity")) return step_set_velocity(world, step);
    if (g_str_equal(op, "setPhysicsMatrix")) return step_set_physics_matrix(world, step);
    if (g_str_equal(op, "bodyState")) return step_body_state(world, step, calls);
    if (g_str_equal(op, "move2d")) return step_move2d(world, step, calls);
    if (g_str_equal(op, "raycast2d")) return step_raycast2d(world, step, calls);
    if (g_str_equal(op, "overlap2d")) return step_overlap2d(world, step, calls);
    if (g_str_equal(op, "viewport")) return step_viewport(world, step);
    if (g_str_equal(op, "safeInsets")) return step_safe_insets(world, step);
    if (g_str_equal(op, "layout")) return step_layout(world, step, calls);
    if (g_str_equal(op, "stats")) {
        char *stats = graphics_world_stats_json(world);
        g_ptr_array_add(calls, g_strdup_printf("stats:%s", stats));
        g_free(stats);
        return NULL;
    }
    if (g_str_equal(op, "capture")) return step_capture(world, calls);
    if (g_str_equal(op, "apply")) {
        JsonNode *value = json_object_get_member(step, "value");
        char *text = NULL;
        const char *world_error = NULL;
        if (value != NULL && JSON_NODE_HOLDS_VALUE(value) &&
            json_node_get_value_type(value) == G_TYPE_STRING) {
            text = g_strdup(json_node_get_string(value));
        } else if (value != NULL) {
            text = json_text(value);
        } else {
            text = g_strdup("null");
        }
        world_error = graphics_world_apply_capture(world, text);
        g_free(text);
        if (world_error != NULL) return g_strdup(world_error);
        return NULL;
    }
    if (g_str_equal(op, "tryApply")) {
        JsonNode *value = json_object_get_member(step, "value");
        char *text = NULL;
        const char *world_error = NULL;
        if (value != NULL && JSON_NODE_HOLDS_VALUE(value) &&
            json_node_get_value_type(value) == G_TYPE_STRING) {
            text = g_strdup(json_node_get_string(value));
        } else if (value != NULL) {
            text = json_text(value);
        } else {
            text = g_strdup("null");
        }
        world_error = graphics_world_apply_capture(world, text);
        g_free(text);
        if (world_error != NULL) {
            g_ptr_array_add(calls, g_strdup_printf("applyError:%s", world_error));
        }
        return NULL;
    }
    if (g_str_equal(op, "audio")) return step_audio(world, step);
    if (g_str_equal(op, "mix")) return step_mix(world, step);
    if (g_str_equal(op, "legacyPlay")) return step_legacy_play(world, step);
    if (g_str_equal(op, "legacyStop")) { graphics_world_stop_legacy(world); return NULL; }
    if (g_str_equal(op, "decodeWav")) return step_decode_wav(world, step);
    if (g_str_equal(op, "renderAudio")) return step_render_audio(world, step, calls);
    if (g_str_equal(op, "tile")) {
        const char *id = step_string(step, "id");
        double column = 0.0, row = 0.0, tile = 0.0;
        if (!json_number(json_object_get_member(step, "column"), &column) ||
            !json_number(json_object_get_member(step, "row"), &row)) {
            return g_strdup("tile requires finite coordinates.");
        }
        graphics_world_tile(world, id != NULL ? id : "", column, row, &tile);
        g_ptr_array_add(calls, g_strdup_printf("tile:%s:%g", id != NULL ? id : "", tile));
        return NULL;
    }
    if (g_str_equal(op, "setTile")) {
        const char *id = step_string(step, "id");
        double column = 0.0, row = 0.0, tile = 0.0;
        if (!json_number(json_object_get_member(step, "column"), &column) ||
            !json_number(json_object_get_member(step, "row"), &row) ||
            !json_number(json_object_get_member(step, "tile"), &tile)) {
            return g_strdup("setTile requires finite numbers.");
        }
        return own(graphics_world_set_tile(world, id != NULL ? id : "", column, row, tile));
    }
    if (g_str_equal(op, "tileDraw")) {
        const char *id = step_string(step, "id");
        GPtrArray *visuals = graphics_world_visuals(world);
        guint i;
        for (i = 0; visuals != NULL && i < visuals->len; i++) {
            GraphicsVisual *visual = g_ptr_array_index(visuals, i);
            if (!visual->tile || !g_str_has_prefix(visual->id, id != NULL ? id : "")) continue;
            g_ptr_array_add(calls, g_strdup_printf("tileDraw:%s:%g:%g:%g:%g", visual->id,
                visual->x, visual->y, visual->width, visual->height));
        }
        return NULL;
    }
    if (g_str_equal(op, "path")) {
        const char *id = step_string(step, "id");
        double fc = 0.0, fr = 0.0, tc = 0.0, tr = 0.0;
        char *json = NULL;
        if (!json_number(json_object_get_member(step, "fromColumn"), &fc) ||
            !json_number(json_object_get_member(step, "fromRow"), &fr) ||
            !json_number(json_object_get_member(step, "toColumn"), &tc) ||
            !json_number(json_object_get_member(step, "toRow"), &tr)) {
            return g_strdup("path requires finite tile coordinates.");
        }
        graphics_world_tile_path(world, id != NULL ? id : "", fc, fr, tc, tr, &json);
        g_ptr_array_add(calls, g_strdup_printf("path:%s:%s", id != NULL ? id : "", json != NULL ? json : "null"));
        g_free(json);
        return NULL;
    }
    if (g_str_equal(op, "navPath")) {
        const char *path = step_string(step, "path");
        JsonNode *from = json_object_get_member(step, "from");
        JsonNode *to = json_object_get_member(step, "to");
        JsonObject *fo = from != NULL && JSON_NODE_HOLDS_OBJECT(from) ? json_node_get_object(from) : NULL;
        JsonObject *to_obj = to != NULL && JSON_NODE_HOLDS_OBJECT(to) ? json_node_get_object(to) : NULL;
        double fx = fo != NULL ? json_object_get_double_member(fo, "x") : 0.0;
        double fz = fo != NULL ? json_object_get_double_member(fo, "z") : 0.0;
        double tx = to_obj != NULL ? json_object_get_double_member(to_obj, "x") : 0.0;
        double tz = to_obj != NULL ? json_object_get_double_member(to_obj, "z") : 0.0;
        char *json = NULL;
        char *err = own(graphics_world_nav_path(world, path != NULL ? path : "", fx, fz, tx, tz, &json));
        if (err != NULL) return err;
        g_ptr_array_add(calls, g_strdup_printf("navPath:%s", json != NULL ? json : "null"));
        g_free(json);
        return NULL;
    }
    if (g_str_equal(op, "navBlock")) {
        const char *path = step_string(step, "path");
        double x = 0.0, z = 0.0, radius = 0.0;
        if (!json_number(json_object_get_member(step, "x"), &x) ||
            !json_number(json_object_get_member(step, "z"), &z) ||
            !json_number(json_object_get_member(step, "radius"), &radius) || radius < 0.0) {
            return g_strdup("navBlock requires finite coordinates and a non-negative radius.");
        }
        graphics_world_nav_block(world, path != NULL ? path : "", x, z, radius);
        return NULL;
    }
    if (g_str_equal(op, "navClear")) {
        const char *path = step_string(step, "path");
        graphics_world_nav_clear(world, path != NULL ? path : "");
        return NULL;
    }
    if (g_str_equal(op, "pool")) {
        const char *path = step_string(step, "path");
        double count = 0.0;
        char *id = NULL;
        const char *error;
        if (!json_number(json_object_get_member(step, "count"), &count)) return g_strdup("count must be from 1 through 200.");
        if (count != floor(count) || count < 1 || count > 200) return g_strdup("count must be from 1 through 200.");
        error = graphics_world_pool(world, path != NULL ? path : "", (int) count, &id);
        if (error != NULL) return g_strdup(error);
        { char *drain = drain_calls(world, calls); if (drain != NULL) { g_free(id); return drain; } }
        g_ptr_array_add(calls, g_strdup_printf("pool:%s", id != NULL ? id : ""));
        g_free(id);
        return NULL;
    }
    if (g_str_equal(op, "acquire")) {
        const char *pool_id = step_string(step, "pool");
        double x = 0.0, y = 0.0, z = 0.0;
        char *id = NULL;
        const char *error;
        if (!json_number(json_object_get_member(step, "x"), &x)) return g_strdup("x must be a finite number.");
        if (!json_number(json_object_get_member(step, "y"), &y)) return g_strdup("y must be a finite number.");
        if (!json_number(json_object_get_member(step, "z"), &z)) return g_strdup("z must be a finite number.");
        error = graphics_world_acquire(world, pool_id != NULL ? pool_id : "", x, y, z, &id);
        if (error != NULL) return g_strdup(error);
        { char *drain = drain_calls(world, calls); if (drain != NULL) { g_free(id); return drain; } }
        g_ptr_array_add(calls, g_strdup_printf("acquire:%s", id != NULL ? id : ""));
        g_free(id);
        return NULL;
    }
    if (g_str_equal(op, "release")) {
        const char *id = step_string(step, "id");
        const char *error = graphics_world_release(world, id);
        if (error != NULL) return g_strdup(error);
        return drain_calls(world, calls);
    }
    if (g_str_equal(op, "emit")) {
        const char *id = step_string(step, "id");
        double count = 0.0;
        JsonNode *count_node = json_object_get_member(step, "count");
        if (!json_number(count_node, &count)) return g_strdup("count must be a finite number.");
        return own(graphics_world_emit_particles(world, id != NULL ? id : "", count));
    }
    if (g_str_equal(op, "particles")) {
        const char *id = step_string(step, "id");
        GPtrArray *visuals = graphics_world_visuals(world);
        char *prefix = g_strdup_printf("%s#particle", id != NULL ? id : "");
        guint index;
        for (index = 0; visuals != NULL && index < visuals->len; index++) {
            GraphicsVisual *visual = g_ptr_array_index(visuals, index);
            char *xs, *ys, *ws;
            if (visual->id == NULL || !g_str_has_prefix(visual->id, prefix) ||
                (visual->kind != GRAPHICS_PART_SPRITE && visual->kind != GRAPHICS_PART_MESH)) continue;
            xs = js_number(visual->x); ys = js_number(visual->y); ws = js_number(visual->width);
            g_ptr_array_add(calls, g_strdup_printf("particle:%s:%s:%s:%s",
                                                   id != NULL ? id : "", xs, ys, ws));
            g_free(xs); g_free(ys); g_free(ws);
        }
        g_free(prefix);
        if (visuals != NULL) g_ptr_array_free(visuals, TRUE);
        return NULL;
    }
    if (g_str_equal(op, "timeline")) {
        const char *id = step_string(step, "id");
        const char *action = step_string(step, "action");
        return own(graphics_world_timeline(world, id != NULL ? id : "", action != NULL ? action : ""));
    }
    if (g_str_equal(op, "trailSamples")) {
        const char *id = step_string(step, "id");
        char *json = NULL;
        char *err = own(graphics_world_trail_samples(world, id != NULL ? id : "", &json));
        if (err != NULL) return err;
        g_ptr_array_add(calls, g_strdup_printf("trailSamples:%s", json != NULL ? json : "[]"));
        g_free(json);
        return NULL;
    }
    if (g_str_equal(op, "ribbonDraw")) {
        const char *id = step_string(step, "id");
        char *json = NULL;
        char *err = own(graphics_world_ribbon(world, id != NULL ? id : "", &json));
        if (err != NULL) return err;
        g_ptr_array_add(calls, g_strdup_printf("ribbonDraw:%s", json != NULL ? json : "[]"));
        g_free(json);
        return NULL;
    }
    return g_strdup_printf("Unknown fixture op '%s'.", op);
}

static char *append_node(JsonArray *nodes, GraphicsWorld *world, const char *id)
{
    GraphicsNodeDetail *detail = NULL;
    char *error = own(graphics_world_node(world, id, &detail));
    JsonObject *object;
    guint index;
    if (error != NULL) return error;
    object = json_object_new();
    json_object_set_string_member(object, "id", detail->id);
    json_object_set_double_member(object, "x", detail->world.x);
    json_object_set_double_member(object, "y", detail->world.y);
    json_object_set_double_member(object, "z", detail->world.z);
    json_object_set_string_member(object, "parent", detail->parent != NULL ? detail->parent : "");
    json_object_set_string_member(object, "tag", detail->tag != NULL ? detail->tag : "");
    json_object_set_int_member(object, "layer", detail->layer);
    json_object_set_string_member(object, "scene", detail->scene != NULL ? detail->scene : "");
    json_array_add_object_element(nodes, object);
    for (index = 0; error == NULL && detail->children != NULL && index < detail->children->len; index++) {
        error = append_node(nodes, world, g_ptr_array_index(detail->children, index));
    }
    graphics_node_detail_free(detail);
    return error;
}

static char *snapshot_nodes(GraphicsWorld *world, JsonArray **nodes_out)
{
    GPtrArray *ids = graphics_world_live_order(world);
    GPtrArray *roots = g_ptr_array_new_with_free_func(g_free);
    JsonArray *nodes = json_array_new();
    char *error = NULL;
    guint index;
    for (index = 0; index < ids->len; index++) {
        GraphicsNodeDetail *detail = NULL;
        const char *id = g_ptr_array_index(ids, index);
        error = own(graphics_world_node(world, id, &detail));
        if (error != NULL) break;
        if (detail->parent == NULL || detail->parent[0] == '\0') {
            g_ptr_array_add(roots, g_strdup(id));
        }
        graphics_node_detail_free(detail);
    }
    for (index = 0; error == NULL && index < roots->len; index++) {
        error = append_node(nodes, world, g_ptr_array_index(roots, index));
    }
    g_ptr_array_free(roots, TRUE);
    g_ptr_array_free(ids, TRUE);
    if (error != NULL) {
        json_array_unref(nodes);
        *nodes_out = NULL;
        return error;
    }
    *nodes_out = nodes;
    return NULL;
}

static JsonArray *snapshot_draw(GraphicsWorld *world)
{
    GPtrArray *visuals = graphics_world_visuals(world);
    JsonArray *draw = json_array_new();
    guint index;
    for (index = 0; visuals != NULL && index < visuals->len; index++) {
        GraphicsVisual *visual = g_ptr_array_index(visuals, index);
        JsonObject *item = json_object_new();
        json_object_set_string_member(item, "kind",
                                      visual->kind == GRAPHICS_PART_MESH ? "mesh" : "sprite");
        json_object_set_string_member(item, "id", visual->id != NULL ? visual->id : "");
        json_object_set_double_member(item, "x", visual->x);
        json_object_set_double_member(item, "y", visual->y);
        json_object_set_double_member(item, "z", visual->z);
        json_object_set_double_member(item, "width", visual->width);
        json_object_set_double_member(item, "height", visual->height);
        json_object_set_string_member(item, "color", visual->color != NULL ? visual->color : "#ffffff");
        json_object_set_string_member(item, "image", visual->image != NULL ? visual->image : "");
        if (visual->kind == GRAPHICS_PART_MESH) {
            json_object_set_double_member(item, "depth", visual->depth);
            json_object_set_double_member(item, "rotationX", visual->rotation_x);
            json_object_set_double_member(item, "rotationY", visual->rotation_y);
            json_object_set_double_member(item, "rotationZ", visual->rotation_z);
            json_object_set_string_member(item, "shape", visual->shape != NULL ? visual->shape : "box");
        } else {
            json_object_set_double_member(item, "rotation", visual->rotation);
            json_object_set_double_member(item, "anchorX", visual->anchor_x);
            json_object_set_double_member(item, "anchorY", visual->anchor_y);
            json_object_set_boolean_member(item, "circle", visual->circle);
            json_object_set_string_member(item, "space",
                                          visual->space_name != NULL && visual->space_name[0] != '\0'
                                          ? visual->space_name : "screen");
            json_object_set_boolean_member(item, "tile", visual->tile);
            json_object_set_double_member(item, "u0", visual->u0);
            json_object_set_double_member(item, "v0", visual->v0);
            json_object_set_double_member(item, "u1", visual->u1);
            json_object_set_double_member(item, "v1", visual->v1);
            if (visual->part >= 0) json_object_set_int_member(item, "part", visual->part);
            if (visual->sliced) json_object_set_boolean_member(item, "sliced", TRUE);
        }
        json_array_add_object_element(draw, item);
    }
    if (visuals != NULL) g_ptr_array_free(visuals, TRUE);
    return draw;
}

static char *define_binary_meshes(GraphicsWorld *world, JsonObject *fixture)
{
    JsonNode *node = json_object_get_member(fixture, "binaryFiles");
    JsonObject *files;
    GList *members;
    GList *link;
    if (node == NULL) return NULL;
    if (!JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("binaryFiles must be an object.");
    files = json_node_get_object(node);
    members = json_object_get_members(files);
    for (link = members; link != NULL; link = link->next) {
        const char *key = link->data;
        JsonNode *value = json_object_get_member(files, key);
        const char *encoded;
        gsize length = 0;
        guint8 *bytes;
        const char *error;
        if (value == NULL || !JSON_NODE_HOLDS_VALUE(value) ||
            json_node_get_value_type(value) != G_TYPE_STRING) {
            g_list_free(members);
            return g_strdup("binaryFiles must be strings.");
        }
        encoded = json_node_get_string(value);
        bytes = g_base64_decode(encoded != NULL ? encoded : "", &length);
        error = graphics_world_define_mesh3d_bytes(world, key, bytes, length);
        g_free(bytes);
        if (error != NULL) {
            g_list_free(members);
            return g_strdup(error);
        }
    }
    g_list_free(members);
    return NULL;
}

static char *run_fixture(JsonObject *fixture, char **json_out)
{
    JsonNode *files_node;
    JsonNode *scene_node;
    JsonNode *steps_node = NULL;
    JsonObject *files;
    JsonArray *steps = NULL;
    const char *scene_path;
    char *scene_text = NULL;
    char *read_error = NULL;
    char *error = NULL;
    GraphicsLoadedScene loaded;
    GraphicsWorld *world;
    GPtrArray *calls;
    JsonArray *nodes = NULL;
    JsonObject *root;
    JsonNode *root_node;
    JsonArray *call_array;
    guint index;
    *json_out = NULL;
    if (fixture == NULL) return g_strdup("A fixture must be an object.");
    files_node = json_object_get_member(fixture, "files");
    if (files_node == NULL || !JSON_NODE_HOLDS_OBJECT(files_node)) {
        return g_strdup("Fixture files must be an object.");
    }
    files = json_node_get_object(files_node);
    scene_node = json_object_get_member(fixture, "scene");
    if (scene_node == NULL || !JSON_NODE_HOLDS_VALUE(scene_node) ||
        json_node_get_value_type(scene_node) != G_TYPE_STRING ||
        json_node_get_string(scene_node) == NULL || json_node_get_string(scene_node)[0] == '\0') {
        return g_strdup("Fixture scene must be a non-empty path.");
    }
    scene_path = json_node_get_string(scene_node);
    if (json_object_has_member(fixture, "steps")) {
        steps_node = json_object_get_member(fixture, "steps");
        if (!JSON_NODE_HOLDS_ARRAY(steps_node)) return g_strdup("Fixture steps must be an array.");
        steps = json_node_get_array(steps_node);
    }
    scene_text = member_text(files, scene_path, &read_error);
    if (scene_text == NULL) {
        if (read_error != NULL) return read_error;
        return g_strdup_printf("Embedded resource '%s' was not found.", scene_path);
    }
    memset(&loaded, 0, sizeof loaded);
    error = graphics_scene_load_text(scene_text, -1, scene_path, read_files, files, &loaded);
    g_free(scene_text);
    if (error != NULL) return error;
    world = graphics_world_new("fixture");
    calls = g_ptr_array_new_with_free_func(g_free);
    error = define_binary_meshes(world, fixture);
    if (error == NULL) error = define_file_materials(world, files);
    if (error == NULL) error = define_file_mesh_meta(world, files);
    if (error == NULL) error = define_sprites(world, fixture);
    if (error == NULL) error = define_fonts(world, fixture);
    if (error == NULL) error = define_audio_clips(world, fixture);
    if (error == NULL) error = define_file_clips(world, files);
    if (error == NULL) error = define_file_timelines(world, files);
    if (error == NULL) error = define_file_navs(world, files);
    if (error == NULL) error = define_file_tilesets(world, files);
    graphics_world_set_tile_reader(world, fixture_tile_reader, files);
    graphics_world_set_pool_reader(world, read_files, files);
    {
        JsonNode *audio_node = json_object_get_member(fixture, "timelineAudio");
        gboolean audio_on = audio_node == NULL || json_node_get_boolean(audio_node);
        graphics_world_set_timeline_callbacks(world, timeline_log_callback,
                                              audio_on ? timeline_audio_callback : NULL,
                                              timeline_scene_callback, calls);
    }
    if (error == NULL) error = place_loaded(world, &loaded, calls);
    graphics_loaded_scene_clear(&loaded);
    repl_reset();
    for (index = 0; error == NULL && steps != NULL && index < json_array_get_length(steps); index++) {
        JsonNode *step = json_array_get_element(steps, index);
        if (!JSON_NODE_HOLDS_OBJECT(step)) {
            error = g_strdup("A fixture step must be an object.");
            break;
        }
        error = apply_step(world, files, scene_path, json_node_get_object(step), calls);
        if (error == NULL) error = own(graphics_world_update_audio(world));
        if (error == NULL) error = own(graphics_world_check_sprites(world));
    }
    if (error == NULL) error = own(graphics_world_check_sprites(world));
    if (error == NULL) error = snapshot_nodes(world, &nodes);
    if (error != NULL) {
        g_ptr_array_free(calls, TRUE);
        graphics_world_free(world);
        return error;
    }
    root = json_object_new();
    call_array = json_array_new();
    for (index = 0; index < calls->len; index++) {
        json_array_add_string_element(call_array, g_ptr_array_index(calls, index));
    }
    json_object_set_array_member(root, "calls", call_array);
    json_object_set_array_member(root, "nodes", nodes);
    json_object_set_array_member(root, "draw", snapshot_draw(world));
    json_object_set_double_member(root, "alpha", graphics_world_alpha(world));
    if (json_object_has_member(fixture, "recordActions")) {
        JsonNode *record = json_object_get_member(fixture, "recordActions");
        if (record != NULL && JSON_NODE_HOLDS_VALUE(record) &&
            json_node_get_value_type(record) == G_TYPE_BOOLEAN &&
            json_node_get_boolean(record)) {
            GPtrArray *names = graphics_world_action_names(world);
            JsonObject *actions = json_object_new();
            for (index = 0; index < names->len; index++) {
                const char *name = g_ptr_array_index(names, index);
                GraphicsActionReading reading;
                JsonObject *item;
                if (!graphics_world_action_reading(world, name, &reading)) continue;
                item = json_object_new();
                if (reading.button) json_object_set_double_member(item, "value", reading.value);
                else {
                    json_object_set_double_member(item, "x", reading.x);
                    json_object_set_double_member(item, "y", reading.y);
                }
                json_object_set_object_member(actions, name, item);
            }
            json_object_set_object_member(root, "actions", actions);
            g_ptr_array_free(names, TRUE);
        }
    }
    root_node = json_node_new(JSON_NODE_OBJECT);
    json_node_set_object(root_node, root);
    json_object_unref(root);
    *json_out = json_text(root_node);
    json_node_unref(root_node);
    g_ptr_array_free(calls, TRUE);
    graphics_world_free(world);
    return NULL;
}

int main(int argc, char **argv)
{
    JsonParser *parser;
    GError *gerror = NULL;
    JsonNode *root;
    char *error;
    char *json = NULL;
    if (argc != 2 || argv[1] == NULL || argv[1][0] == '\0') {
        fprintf(stderr, "Usage: world-fixture <fixture.json>\n");
        return 2;
    }
    parser = json_parser_new();
    if (!json_parser_load_from_file(parser, argv[1], &gerror)) {
        fprintf(stderr, "%s\n", gerror != NULL ? gerror->message : "Fixture file is not valid JSON.");
        g_clear_error(&gerror);
        g_object_unref(parser);
        return 1;
    }
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        fprintf(stderr, "A fixture must be an object.\n");
        g_object_unref(parser);
        return 1;
    }
    error = run_fixture(json_node_get_object(root), &json);
    g_object_unref(parser);
    if (error != NULL) {
        fprintf(stderr, "%s\n", error);
        g_free(error);
        g_free(json);
        return 1;
    }
    printf("%s\n", json != NULL ? json : "{}");
    g_free(json);
    return 0;
}
