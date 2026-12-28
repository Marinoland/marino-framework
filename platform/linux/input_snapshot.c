#include "input_snapshot.h"

#include <errno.h>
#include <fcntl.h>
#include <json-glib/json-glib.h>
#include <linux/joystick.h>
#include <math.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef enum {
    PENDING_KEY,
    PENDING_POINTER,
    PENDING_WHEEL
} PendingKind;

typedef struct {
    PendingKind kind;
    char *code;
    gboolean down;
    gboolean visible;
    int index;
    double x;
    double y;
} PendingEvent;

typedef struct {
    char *code;
    gboolean global;
    char *negative_x;
    char *positive_x;
    char *negative_y;
    char *positive_y;
    char *sensor;
    char *sensor_axis;
} Binding;

typedef struct {
    char *name;
    gboolean axis;
    GArray *bindings;
} Action;

typedef struct {
    char *name;
    GArray *actions;
} InputMap;

static gboolean ready = FALSE;
static gboolean have_serial = FALSE;
static gint64 last_serial = 0;
static GArray *pending = NULL;
static GHashTable *keys_down = NULL;
static GHashTable *keys_raw = NULL;
static GHashTable *keys_pressed = NULL;
static GHashTable *keys_released = NULL;
static GHashTable *pointers = NULL;
static double wheel_x = 0;
static double wheel_y = 0;
static GPtrArray *maps = NULL;
static guint active_map = 0;
static GHashTable *action_was = NULL;
static GHashTable *action_pressed = NULL;
static GHashTable *action_released = NULL;
static int pad_fd = -1;
static gboolean pad_connected = FALSE;
static char *pad_name = NULL;
static double raw_axis[8];
static gboolean raw_button[16];
static int raw_axis_count = 0;
static int raw_button_count = 0;
static gboolean logical_down[12];
static const char *logical_axis_code[6];
static double logical_axis_value[6];
static int logical_axis_count = 0;

static const char *pad_codes[] = {
    "PadA", "PadB", "PadX", "PadY", "PadLeft", "PadRight", "PadUp", "PadDown",
    "PadStart", "PadBack", "PadLeftShoulder", "PadRightShoulder",
};

static void apply_pad(void);

static guint
pointer_hash(gconstpointer key)
{
    return (guint) *(const int *) key;
}

static gboolean
pointer_equal(gconstpointer left, gconstpointer right)
{
    return *(const int *) left == *(const int *) right;
}

static void
ensure_state(void)
{
    if (ready) return;
    ready = TRUE;
    pending = g_array_new(FALSE, FALSE, sizeof(PendingEvent));
    keys_down = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    keys_raw = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    keys_pressed = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    keys_released = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    pointers = g_hash_table_new_full(pointer_hash, pointer_equal, g_free, g_free);
    action_was = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    action_pressed = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    action_released = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
}

static void
set_add(GHashTable *set, const char *code)
{
    if (code == NULL || code[0] == '\0' || g_hash_table_contains(set, code)) return;
    g_hash_table_add(set, g_strdup(code));
}

static gboolean
held(const char *code, gboolean global)
{
    if (code == NULL || code[0] == '\0') return FALSE;
    return g_hash_table_contains(global ? keys_raw : keys_down, code);
}

static double
clamp_axis(double value)
{
    if (value > 1.0) return 1.0;
    if (value < -1.0) return -1.0;
    return value;
}

static InputMap *
active_input_map(void)
{
    if (maps == NULL || active_map >= maps->len) return NULL;
    return g_ptr_array_index(maps, active_map);
}

static Action *
find_named_action(const char *name)
{
    InputMap *map;
    guint index;
    if (name == NULL) return NULL;
    map = active_input_map();
    if (map == NULL || map->actions == NULL) return NULL;
    for (index = 0; index < map->actions->len; index++) {
        Action *action = &g_array_index(map->actions, Action, index);
        if (g_str_equal(action->name, name)) return action;
    }
    return NULL;
}

static int
button_value(const Action *action)
{
    guint index;
    int value = 0;
    for (index = 0; action->bindings != NULL && index < action->bindings->len; index++) {
        Binding *binding = &g_array_index(action->bindings, Binding, index);
        if (held(binding->code, binding->global)) value = 1;
    }
    return value;
}

static gboolean
pad_axis_lookup(const char *code, double *value)
{
    int index;
    if (code == NULL) return FALSE;
    for (index = 0; index < logical_axis_count; index++) {
        if (g_str_equal(logical_axis_code[index], code)) {
            *value = logical_axis_value[index];
            return TRUE;
        }
    }
    return FALSE;
}

static double
side_value(const char *code, int sign, gboolean global)
{
    double axis = 0;
    if (code == NULL || code[0] == '\0') return 0;
    if (pad_axis_lookup(code, &axis)) {
        return sign < 0 ? fmax(0, -axis) : fmax(0, axis);
    }
    return held(code, global) ? 1.0 : 0.0;
}

/* Linux has no accelerometer object, so a valid binding contributes 0. */
static double
sensor_value(const Binding *binding)
{
    (void) binding;
    return 0;
}

static void
axis_value(const Action *action, double *x, double *y)
{
    guint index;
    double sum_x = 0;
    double sum_y = 0;
    for (index = 0; action->bindings != NULL && index < action->bindings->len; index++) {
        Binding *binding = &g_array_index(action->bindings, Binding, index);
        double sample;
        sum_x -= side_value(binding->negative_x, -1, binding->global);
        sum_x += side_value(binding->positive_x, 1, binding->global);
        sum_y -= side_value(binding->negative_y, -1, binding->global);
        sum_y += side_value(binding->positive_y, 1, binding->global);
        sample = sensor_value(binding);
        if (binding->sensor_axis != NULL && binding->sensor_axis[0] == 'y') sum_y += sample;
        else if (binding->sensor != NULL && binding->sensor[0] != '\0') sum_x += sample;
    }
    *x = clamp_axis(sum_x);
    *y = clamp_axis(sum_y);
}

static void
note_edges(void)
{
    InputMap *map;
    guint index;
    g_hash_table_remove_all(action_pressed);
    g_hash_table_remove_all(action_released);
    map = active_input_map();
    if (map == NULL || map->actions == NULL) return;
    for (index = 0; index < map->actions->len; index++) {
        Action *action = &g_array_index(map->actions, Action, index);
        gboolean now;
        gboolean was;
        if (action->axis) continue;
        now = button_value(action) == 1;
        was = g_hash_table_lookup(action_was, action->name) == GINT_TO_POINTER(1);
        if (now && !was) set_add(action_pressed, action->name);
        if (!now && was) set_add(action_released, action->name);
        g_hash_table_replace(action_was, g_strdup(action->name), GINT_TO_POINTER(now ? 1 : 0));
    }
}

static void
pending_clear(void)
{
    guint index;
    for (index = 0; index < pending->len; index++) {
        g_free(g_array_index(pending, PendingEvent, index).code);
    }
    g_array_set_size(pending, 0);
}

static void
apply_pending(void)
{
    guint index;
    g_hash_table_remove_all(keys_pressed);
    g_hash_table_remove_all(keys_released);
    wheel_x = 0;
    wheel_y = 0;
    for (index = 0; index < pending->len; index++) {
        PendingEvent *event = &g_array_index(pending, PendingEvent, index);
        if (event->kind == PENDING_KEY) {
            if (event->down) {
                set_add(keys_raw, event->code);
                if (event->visible && !g_hash_table_contains(keys_down, event->code)) {
                    set_add(keys_pressed, event->code);
                }
                if (event->visible) set_add(keys_down, event->code);
            } else {
                if (g_hash_table_contains(keys_down, event->code)) {
                    set_add(keys_released, event->code);
                }
                g_hash_table_remove(keys_down, event->code);
                g_hash_table_remove(keys_raw, event->code);
            }
        } else if (event->kind == PENDING_WHEEL) {
            wheel_x += event->x;
            wheel_y += event->y;
        } else if (event->kind == PENDING_POINTER) {
            int *key = g_new(int, 1);
            InputSnapshotPointer *point = g_new(InputSnapshotPointer, 1);
            *key = event->index;
            point->x = event->x;
            point->y = event->y;
            point->down = event->down;
            g_hash_table_replace(pointers, key, point);
        }
    }
    pending_clear();
    apply_pad();
    note_edges();
}

void
input_snapshot_note_key(const char *code, gboolean down, gboolean visible)
{
    PendingEvent event;
    if (code == NULL || code[0] == '\0') return;
    ensure_state();
    memset(&event, 0, sizeof event);
    event.kind = PENDING_KEY;
    event.code = g_strdup(code);
    event.down = down;
    event.visible = visible;
    g_array_append_val(pending, event);
}

void
input_snapshot_note_pointer(int index, double x, double y, gboolean down)
{
    PendingEvent event;
    if (index < 0) return;
    ensure_state();
    memset(&event, 0, sizeof event);
    event.kind = PENDING_POINTER;
    event.index = index;
    event.x = isfinite(x) ? x : 0;
    event.y = isfinite(y) ? y : 0;
    event.down = down;
    g_array_append_val(pending, event);
}

void
input_snapshot_note_wheel(double x, double y)
{
    PendingEvent event;
    ensure_state();
    memset(&event, 0, sizeof event);
    event.kind = PENDING_WHEEL;
    event.x = isfinite(x) ? x : 0;
    event.y = isfinite(y) ? y : 0;
    g_array_append_val(pending, event);
}

void
input_snapshot_begin_frame(gint64 frame_serial)
{
    ensure_state();
    if (have_serial && frame_serial == last_serial) return;
    have_serial = TRUE;
    last_serial = frame_serial;
    apply_pending();
}

gboolean
input_snapshot_down(const char *code)
{
    ensure_state();
    return code != NULL && g_hash_table_contains(keys_down, code);
}

gboolean
input_snapshot_pressed(const char *name)
{
    ensure_state();
    if (name != NULL && find_named_action(name) != NULL) {
        return g_hash_table_contains(action_pressed, name);
    }
    return name != NULL && g_hash_table_contains(keys_pressed, name);
}

gboolean
input_snapshot_released(const char *name)
{
    ensure_state();
    if (name != NULL && find_named_action(name) != NULL) {
        return g_hash_table_contains(action_released, name);
    }
    return name != NULL && g_hash_table_contains(keys_released, name);
}

InputSnapshotPointer
input_snapshot_pointer(int index)
{
    InputSnapshotPointer missing = { 0, 0, FALSE };
    InputSnapshotPointer *point;
    ensure_state();
    if (index < 0) return missing;
    point = g_hash_table_lookup(pointers, &index);
    if (point == NULL) return missing;
    return *point;
}

InputSnapshotWheel
input_snapshot_wheel(void)
{
    InputSnapshotWheel wheel;
    ensure_state();
    wheel.x = wheel_x;
    wheel.y = wheel_y;
    return wheel;
}

static gboolean
fail_text(char **error, const char *message)
{
    if (error != NULL) *error = g_strdup(message);
    return FALSE;
}

static gboolean
fail_name(char **error, const char *format, const char *name)
{
    if (error != NULL) *error = g_strdup_printf(format, name != NULL ? name : "");
    return FALSE;
}

static void
binding_clear(Binding *binding)
{
    g_free(binding->code);
    g_free(binding->negative_x);
    g_free(binding->positive_x);
    g_free(binding->negative_y);
    g_free(binding->positive_y);
    g_free(binding->sensor);
    g_free(binding->sensor_axis);
    memset(binding, 0, sizeof *binding);
}

static void
action_clear(Action *action)
{
    guint index;
    if (action->bindings != NULL) {
        for (index = 0; index < action->bindings->len; index++) {
            binding_clear(&g_array_index(action->bindings, Binding, index));
        }
        g_array_free(action->bindings, TRUE);
        action->bindings = NULL;
    }
    g_free(action->name);
    action->name = NULL;
}

static void
free_map(InputMap *map)
{
    guint index;
    if (map == NULL) return;
    if (map->actions != NULL) {
        for (index = 0; index < map->actions->len; index++) {
            action_clear(&g_array_index(map->actions, Action, index));
        }
        g_array_free(map->actions, TRUE);
    }
    g_free(map->name);
    g_free(map);
}

static void
free_map_list(GPtrArray *list)
{
    guint index;
    if (list == NULL) return;
    for (index = 0; index < list->len; index++) {
        free_map(g_ptr_array_index(list, index));
    }
    g_ptr_array_free(list, TRUE);
}

static gboolean
json_is_object(JsonNode *node)
{
    return node != NULL && JSON_NODE_HOLDS_OBJECT(node);
}

static gboolean
json_string_member(JsonObject *object, const char *name, const char **value)
{
    JsonNode *node;
    if (!json_object_has_member(object, name)) return FALSE;
    node = json_object_get_member(object, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_STRING) {
        return FALSE;
    }
    *value = json_node_get_string(node);
    return *value != NULL;
}

static gboolean
json_true(JsonObject *object, const char *name)
{
    JsonNode *node;
    if (!json_object_has_member(object, name)) return FALSE;
    node = json_object_get_member(object, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_BOOLEAN) {
        return FALSE;
    }
    return json_node_get_boolean(node);
}

static gboolean
copy_binding(JsonNode *node, gboolean axis, Binding *out, char **error)
{
    JsonObject *binding;
    memset(out, 0, sizeof *out);
    if (!json_is_object(node)) return fail_text(error, "a binding must be an object.");
    binding = json_node_get_object(node);
    out->global = json_true(binding, "global");
    if (!axis) {
        const char *code = NULL;
        if (!json_string_member(binding, "code", &code) || code[0] == '\0') {
            return fail_text(error, "a button binding needs a code.");
        }
        out->code = g_strdup(code);
        return TRUE;
    }
    if (json_object_has_member(binding, "sensor") || json_object_has_member(binding, "axis")) {
        const char *sensor = NULL;
        const char *axis_name = NULL;
        if (!json_string_member(binding, "sensor", &sensor) || !g_str_equal(sensor, "accelerometer")) {
            return fail_text(error, "a sensor binding must be accelerometer.");
        }
        if (!json_string_member(binding, "axis", &axis_name) ||
            (!g_str_equal(axis_name, "x") && !g_str_equal(axis_name, "y") && !g_str_equal(axis_name, "z"))) {
            return fail_text(error, "a sensor axis must be x, y, or z.");
        }
        out->sensor = g_strdup(sensor);
        out->sensor_axis = g_strdup(axis_name);
    } else {
        out->sensor = g_strdup("");
        out->sensor_axis = g_strdup("");
    }
    {
        const char *fields[4] = { "negativeX", "positiveX", "negativeY", "positiveY" };
        char **slots[4] = {
            &out->negative_x, &out->positive_x, &out->negative_y, &out->positive_y
        };
        int index;
        for (index = 0; index < 4; index++) {
            const char *text = NULL;
            if (!json_object_has_member(binding, fields[index])) {
                *slots[index] = g_strdup("");
                continue;
            }
            if (!json_string_member(binding, fields[index], &text)) {
                binding_clear(out);
                return fail_name(error, "%s must be a string.", fields[index]);
            }
            *slots[index] = g_strdup(text);
        }
    }
    return TRUE;
}

static gboolean
copy_action(JsonNode *node, Action *out, GHashTable *seen, char **error)
{
    JsonObject *action;
    JsonNode *bindings_node;
    JsonArray *bindings;
    const char *name = NULL;
    const char *kind = NULL;
    guint index;
    memset(out, 0, sizeof *out);
    if (!json_is_object(node)) return fail_text(error, "an input action must be an object.");
    action = json_node_get_object(node);
    if (!json_string_member(action, "name", &name) || name[0] == '\0') {
        return fail_text(error, "an input action needs a name.");
    }
    if (g_hash_table_contains(seen, name)) {
        return fail_name(error, "action '%s' is listed twice.", name);
    }
    if (!json_string_member(action, "kind", &kind) ||
        (!g_str_equal(kind, "button") && !g_str_equal(kind, "axis2"))) {
        return fail_text(error, "an action kind must be button or axis2.");
    }
    if (!json_object_has_member(action, "bindings") ||
        !JSON_NODE_HOLDS_ARRAY(json_object_get_member(action, "bindings")) ||
        json_array_get_length(json_object_get_array_member(action, "bindings")) == 0) {
        return fail_text(error, "an action needs bindings.");
    }
    out->name = g_strdup(name);
    out->axis = g_str_equal(kind, "axis2");
    out->bindings = g_array_new(FALSE, TRUE, sizeof(Binding));
    g_hash_table_add(seen, out->name);
    bindings_node = json_object_get_member(action, "bindings");
    bindings = json_node_get_array(bindings_node);
    for (index = 0; index < json_array_get_length(bindings); index++) {
        Binding binding;
        if (!copy_binding(json_array_get_element(bindings, index), out->axis, &binding, error)) {
            g_hash_table_remove(seen, out->name);
            action_clear(out);
            return FALSE;
        }
        g_array_append_val(out->bindings, binding);
    }
    return TRUE;
}

static gboolean
copy_map(JsonNode *node, InputMap **out, GHashTable *seen_maps, char **error)
{
    JsonObject *map;
    JsonNode *actions_node;
    JsonArray *actions;
    InputMap *stored;
    GHashTable *seen_actions;
    const char *name = NULL;
    guint index;
    *out = NULL;
    if (!json_is_object(node)) return fail_text(error, "an input map must be an object.");
    map = json_node_get_object(node);
    if (!json_string_member(map, "name", &name) || name[0] == '\0') {
        return fail_text(error, "an input map needs a name.");
    }
    if (g_hash_table_contains(seen_maps, name)) {
        return fail_name(error, "input map '%s' is listed twice.", name);
    }
    if (!json_object_has_member(map, "actions") ||
        !JSON_NODE_HOLDS_ARRAY(json_object_get_member(map, "actions"))) {
        return fail_text(error, "input actions must be an array.");
    }
    stored = g_new0(InputMap, 1);
    stored->name = g_strdup(name);
    stored->actions = g_array_new(FALSE, TRUE, sizeof(Action));
    g_hash_table_add(seen_maps, stored->name);
    seen_actions = g_hash_table_new(g_str_hash, g_str_equal);
    actions_node = json_object_get_member(map, "actions");
    actions = json_node_get_array(actions_node);
    for (index = 0; index < json_array_get_length(actions); index++) {
        Action action;
        if (!copy_action(json_array_get_element(actions, index), &action, seen_actions, error)) {
            g_hash_table_unref(seen_actions);
            g_hash_table_remove(seen_maps, stored->name);
            free_map(stored);
            return FALSE;
        }
        g_array_append_val(stored->actions, action);
    }
    g_hash_table_unref(seen_actions);
    *out = stored;
    return TRUE;
}

gboolean
input_snapshot_load_json(const char *text, char **error)
{
    JsonParser *parser;
    JsonNode *root;
    JsonObject *document;
    JsonNode *maps_node;
    JsonArray *map_array;
    GPtrArray *loaded;
    GHashTable *seen_maps;
    GError *parse_error = NULL;
    guint index;
    if (error != NULL) *error = NULL;
    ensure_state();
    if (text == NULL) return fail_text(error, "input must be an object.");
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, text, -1, &parse_error)) {
        if (error != NULL) {
            *error = g_strdup(parse_error != NULL ? parse_error->message : "input must be an object.");
        }
        g_clear_error(&parse_error);
        g_object_unref(parser);
        return FALSE;
    }
    root = json_parser_get_root(parser);
    if (!json_is_object(root)) {
        g_object_unref(parser);
        return fail_text(error, "input must be an object.");
    }
    document = json_node_get_object(root);
    if (!json_object_has_member(document, "maps") ||
        !JSON_NODE_HOLDS_ARRAY(json_object_get_member(document, "maps")) ||
        json_array_get_length(json_object_get_array_member(document, "maps")) == 0) {
        g_object_unref(parser);
        return fail_text(error, "input maps must be an array.");
    }
    maps_node = json_object_get_member(document, "maps");
    map_array = json_node_get_array(maps_node);
    loaded = g_ptr_array_new();
    seen_maps = g_hash_table_new(g_str_hash, g_str_equal);
    for (index = 0; index < json_array_get_length(map_array); index++) {
        InputMap *map = NULL;
        if (!copy_map(json_array_get_element(map_array, index), &map, seen_maps, error)) {
            g_hash_table_unref(seen_maps);
            free_map_list(loaded);
            g_object_unref(parser);
            return FALSE;
        }
        g_ptr_array_add(loaded, map);
    }
    g_hash_table_unref(seen_maps);
    g_object_unref(parser);
    free_map_list(maps);
    maps = loaded;
    active_map = 0;
    g_hash_table_remove_all(action_was);
    return TRUE;
}

static double
dead_zone(double value)
{
    double clamped;
    if (!isfinite(value)) return 0;
    clamped = clamp_axis(value);
    if (fabs(clamped) < 0.15) return 0;
    return clamped;
}

static double
clamp_trigger(double value)
{
    if (!isfinite(value)) return 0;
    if (value < 0) return 0;
    if (value > 1) return 1;
    return value;
}

static void
close_joystick(void)
{
    if (pad_fd >= 0) close(pad_fd);
    pad_fd = -1;
    pad_connected = FALSE;
    g_free(pad_name);
    pad_name = NULL;
    raw_axis_count = 0;
    raw_button_count = 0;
    logical_axis_count = 0;
    memset(logical_down, 0, sizeof logical_down);
}

static gint
compare_js_names(gconstpointer left, gconstpointer right)
{
    const char *a = *(char * const *) left;
    const char *b = *(char * const *) right;
    return strcmp(a, b);
}

static gboolean
open_joystick(void)
{
    GDir *dir;
    const char *entry;
    GPtrArray *names;
    guint index;
    dir = g_dir_open("/dev/input", 0, NULL);
    if (dir == NULL) return FALSE;
    names = g_ptr_array_new_with_free_func(g_free);
    while ((entry = g_dir_read_name(dir)) != NULL) {
        if (g_str_has_prefix(entry, "js")) g_ptr_array_add(names, g_strdup(entry));
    }
    g_dir_close(dir);
    g_ptr_array_sort(names, compare_js_names);
    for (index = 0; index < names->len; index++) {
        char *path = g_build_filename("/dev/input", g_ptr_array_index(names, index), NULL);
        int fd = open(path, O_RDONLY | O_NONBLOCK);
        char name[128];
        struct stat info;
        __u8 axes = 0;
        __u8 buttons = 0;
        g_free(path);
        if (fd < 0) continue;
        if (fstat(fd, &info) < 0 || !S_ISCHR(info.st_mode)) {
            close(fd);
            continue;
        }
        memset(name, 0, sizeof name);
        if (ioctl(fd, JSIOCGNAME(sizeof name), name) < 0) name[0] = '\0';
        name[sizeof name - 1] = '\0';
        ioctl(fd, JSIOCGAXES, &axes);
        ioctl(fd, JSIOCGBUTTONS, &buttons);
        pad_fd = fd;
        g_free(pad_name);
        pad_name = g_strdup(name);
        raw_axis_count = axes > 8 ? 8 : (int) axes;
        raw_button_count = buttons > 16 ? 16 : (int) buttons;
        memset(raw_axis, 0, sizeof raw_axis);
        memset(raw_button, 0, sizeof raw_button);
        pad_connected = TRUE;
        g_ptr_array_free(names, TRUE);
        return TRUE;
    }
    g_ptr_array_free(names, TRUE);
    return FALSE;
}

static void
read_joystick(void)
{
    for (;;) {
        struct js_event event;
        ssize_t got = read(pad_fd, &event, sizeof event);
        int type;
        if (got < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) return;
            close_joystick();
            return;
        }
        if (got != (ssize_t) sizeof event) return;
        type = event.type & ~JS_EVENT_INIT;
        if (type == JS_EVENT_BUTTON && event.number < 16) {
            raw_button[event.number] = event.value != 0;
        } else if (type == JS_EVENT_AXIS && event.number < 8) {
            raw_axis[event.number] = event.value / 32767.0;
        }
    }
}

static void
push_axis(const char *code, double value)
{
    if (logical_axis_count >= 6) return;
    logical_axis_code[logical_axis_count] = code;
    logical_axis_value[logical_axis_count] = value;
    logical_axis_count += 1;
}

/* xpad reports axes in ABS order: left X/Y, left trigger, right X/Y, right
 * trigger, then the hat. Buttons follow A, B, X, Y, LB, RB, Back, Start. */
static void
map_joystick(void)
{
    logical_axis_count = 0;
    memset(logical_down, 0, sizeof logical_down);
    if (raw_button_count > 0 && raw_button[0]) logical_down[0] = TRUE;
    if (raw_button_count > 1 && raw_button[1]) logical_down[1] = TRUE;
    if (raw_button_count > 2 && raw_button[2]) logical_down[2] = TRUE;
    if (raw_button_count > 3 && raw_button[3]) logical_down[3] = TRUE;
    if (raw_button_count > 4 && raw_button[4]) logical_down[10] = TRUE;
    if (raw_button_count > 5 && raw_button[5]) logical_down[11] = TRUE;
    if (raw_button_count > 6 && raw_button[6]) logical_down[9] = TRUE;
    if (raw_button_count > 7 && raw_button[7]) logical_down[8] = TRUE;
    if (raw_axis_count >= 2) {
        push_axis("PadLeftX", dead_zone(raw_axis[0]));
        push_axis("PadLeftY", dead_zone(-raw_axis[1]));
    }
    if (raw_axis_count >= 6) {
        push_axis("PadLeftTrigger", clamp_trigger((raw_axis[2] + 1.0) / 2.0));
        push_axis("PadRightX", dead_zone(raw_axis[3]));
        push_axis("PadRightY", dead_zone(-raw_axis[4]));
        push_axis("PadRightTrigger", clamp_trigger((raw_axis[5] + 1.0) / 2.0));
        if (raw_axis_count >= 8) {
            if (raw_axis[6] < -0.5) logical_down[4] = TRUE;
            if (raw_axis[6] > 0.5) logical_down[5] = TRUE;
            if (raw_axis[7] < -0.5) logical_down[6] = TRUE;
            if (raw_axis[7] > 0.5) logical_down[7] = TRUE;
        }
    } else if (raw_axis_count >= 4) {
        push_axis("PadRightX", dead_zone(raw_axis[2]));
        push_axis("PadRightY", dead_zone(-raw_axis[3]));
    }
}

static void
poll_joystick(void)
{
    if (pad_fd < 0 && !open_joystick()) {
        pad_connected = FALSE;
        logical_axis_count = 0;
        memset(logical_down, 0, sizeof logical_down);
        return;
    }
    read_joystick();
    if (pad_fd < 0) return;
    map_joystick();
}

static void
apply_pad(void)
{
    int index;
    poll_joystick();
    for (index = 0; index < 12; index++) {
        const char *code = pad_codes[index];
        gboolean now = logical_down[index];
        gboolean was = g_hash_table_contains(keys_down, code);
        if (now && !was) set_add(keys_pressed, code);
        if (!now && was) set_add(keys_released, code);
        if (now) {
            set_add(keys_down, code);
            set_add(keys_raw, code);
        } else {
            g_hash_table_remove(keys_down, code);
            g_hash_table_remove(keys_raw, code);
        }
    }
}

void
input_snapshot_gamepad(gboolean *connected, const char **name)
{
    ensure_state();
    poll_joystick();
    if (connected != NULL) *connected = pad_connected;
    if (name != NULL) *name = pad_name != NULL ? pad_name : "";
}

gboolean
input_snapshot_action(const char *name, InputSnapshotAction *out, char **error)
{
    Action *action;
    ensure_state();
    action = find_named_action(name);
    if (action == NULL) {
        return fail_name(error, "Unknown action '%s'.", name);
    }
    memset(out, 0, sizeof *out);
    if (action->axis) {
        out->axis = TRUE;
        axis_value(action, &out->x, &out->y);
    } else {
        out->value = button_value(action);
    }
    return TRUE;
}

gboolean
input_snapshot_map(const char *name, char **error)
{
    guint index;
    ensure_state();
    if (maps != NULL && name != NULL) {
        for (index = 0; index < maps->len; index++) {
            InputMap *map = g_ptr_array_index(maps, index);
            if (g_str_equal(map->name, name)) {
                active_map = index;
                g_hash_table_remove_all(action_was);
                return TRUE;
            }
        }
    }
    return fail_name(error, "Unknown map '%s'.", name);
}
