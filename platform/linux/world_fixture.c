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
    g_ascii_formatd(buffer, sizeof buffer, "%.15g", value);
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
                        const char *fields_json, const char *extra_json)
{
    GPtrArray *calls = data;
    char *number = js_number(dt);
    GString *line = g_string_new("");
    (void) source;
    (void) time;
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
    } else {
        error = own(graphics_world_load_scene(world, loaded.placements, &loaded.camera, path,
                                             record_call, calls));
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

static char *step_pointer(GraphicsWorld *world, JsonObject *step)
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
    if (g_str_equal(op, "pointer")) return step_pointer(world, step);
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
    error = define_sprites(world, fixture);
    if (error == NULL) error = define_file_clips(world, files);
    if (error == NULL) error = place_loaded(world, &loaded, calls);
    graphics_loaded_scene_clear(&loaded);
    for (index = 0; error == NULL && steps != NULL && index < json_array_get_length(steps); index++) {
        JsonNode *step = json_array_get_element(steps, index);
        if (!JSON_NODE_HOLDS_OBJECT(step)) {
            error = g_strdup("A fixture step must be an object.");
            break;
        }
        error = apply_step(world, files, scene_path, json_node_get_object(step), calls);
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
