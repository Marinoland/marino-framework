#include "graphics_world.h"

#include <math.h>
#include <stdarg.h>
#include <string.h>

#define WORLD_MAX_FRAME_DT 0.1
#define WORLD_CALL_LIMIT 10000

typedef struct {
    char *id;
    char *parent_id;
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
} WorldCall;

struct _GraphicsWorld {
    char *view_id;
    GHashTable *nodes;
    GPtrArray *order;
    GQueue *calls;
    gboolean draining;
    double time;
    double frame_dt;
    gboolean paused;
    double time_scale;
    gboolean has_override;
    GraphicsCamera override;
    int serial;
    char *error;
};

static const char *failf(GraphicsWorld *world, const char *format, ...) G_GNUC_PRINTF(2, 3);

static GraphicsPart *part_copy(const GraphicsPart *part);
static void node_free(gpointer data);
static WorldNode *lookup_node(GraphicsWorld *world, const char *id);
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
    if (kind == GRAPHICS_PART_SPRITE) {
        part->width = 32.0;
        part->height = 32.0;
        part->anchor_x = 0.5;
        part->anchor_y = 0.5;
        part->color = g_strdup("#ffffff");
        part->image = g_strdup("");
    } else if (kind == GRAPHICS_PART_MESH) {
        part->shape = g_strdup("box");
        part->width = 1.0;
        part->height = 1.0;
        part->depth = 1.0;
        part->color = g_strdup("#ffffff");
    } else if (kind == GRAPHICS_PART_CAMERA) {
        part->fov = 45.0;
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
    g_free(part->late_update);
    g_free(part->on_destroy);
    g_free(part);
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
    copy->late_update = g_strdup(part->late_update);
    copy->on_destroy = g_strdup(part->on_destroy);
    return copy;
}

GraphicsPlacement *graphics_placement_new(const char *id)
{
    GraphicsPlacement *placement = g_new0(GraphicsPlacement, 1);
    placement->id = g_strdup(id != NULL ? id : "");
    placement->parent = g_strdup("");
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
    if (node->parts != NULL) g_ptr_array_free(node->parts, TRUE);
    g_free(node);
}

static void call_free(gpointer data)
{
    WorldCall *call = data;
    if (call == NULL) return;
    g_free(call->source);
    g_free(call->type);
    g_free(call->target_id);
    g_free(call);
}

GraphicsWorld *graphics_world_new(const char *view_id)
{
    GraphicsWorld *world = g_new0(GraphicsWorld, 1);
    world->view_id = g_strdup(view_id != NULL ? view_id : "");
    world->nodes = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, node_free);
    world->order = g_ptr_array_new();
    world->calls = g_queue_new();
    world->time_scale = 1.0;
    world->override.y = 1.2;
    world->override.z = 3.4;
    world->override.fov = 45.0;
    return world;
}

void graphics_world_free(GraphicsWorld *world)
{
    if (world == NULL) return;
    g_hash_table_destroy(world->nodes);
    g_ptr_array_free(world->order, TRUE);
    g_queue_free_full(world->calls, call_free);
    g_free(world->view_id);
    g_free(world->error);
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
    if (g_str_equal(type, "lateUpdate")) return part->late_update;
    if (g_str_equal(type, "onDestroy")) return part->on_destroy;
    return NULL;
}

static double event_dt(const GraphicsWorld *world, const char *type)
{
    if (type != NULL && (g_str_equal(type, "update") || g_str_equal(type, "lateUpdate"))) {
        return world->frame_dt;
    }
    return 0.0;
}

static void queue_call(GraphicsWorld *world, const char *source, gboolean drops,
                       const char *type, const char *target_id)
{
    WorldCall *call = g_new0(WorldCall, 1);
    call->source = g_strdup(source != NULL ? source : "");
    call->drops = drops;
    call->type = g_strdup(type != NULL ? type : "");
    call->target_id = g_strdup(target_id != NULL ? target_id : "");
    call->time = world->time;
    call->dt = event_dt(world, type);
    g_queue_push_tail(world->calls, call);
}

static void queue_scripts(GraphicsWorld *world, WorldNode *node, const char *type)
{
    guint index;
    if (node == NULL || node->parts == NULL) return;
    for (index = 0; index < node->parts->len; index++) {
        GraphicsPart *part = g_ptr_array_index(node->parts, index);
        char *source = script_source(part, type);
        if (source == NULL) continue;
        queue_call(world, source, FALSE, type, node->id);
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
        g_str_equal(name, "image");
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
        { GRAPHICS_LOOK_SHAPE, "shape" }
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
        if (!g_str_equal(changes->shape, "box")) {
            g_free(color);
            return "shape must be \"box\".";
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
    if ((changes->look_mask & GRAPHICS_LOOK_SHAPE) && mesh != NULL) {
        g_free(mesh->shape);
        mesh->shape = g_strdup(changes->shape);
    }
    g_free(color);
    return NULL;
}

const char *graphics_world_set(GraphicsWorld *world, const char *id, const GraphicsChanges *changes)
{
    WorldNode *node;
    const char *error;
    if (world == NULL || changes == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "set", &node);
    if (error != NULL) return error;
    if (changes->has_parent) {
        if (changes->parent == NULL) return "parent must be a string.";
        error = set_parent(world, node, changes->parent);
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
    return graphics_world_apply_look(world, node->parts, changes, FALSE);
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
        guint part_index;
        node = lookup_node(world, item);
        if (node == NULL || node->removing) {
            g_ptr_array_free(sources, TRUE);
            continue;
        }
        node->removing = TRUE;
        if (node->parts != NULL) {
            for (part_index = 0; part_index < node->parts->len; part_index++) {
                GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
                if (part->kind == GRAPHICS_PART_SCRIPT && part->on_destroy != NULL) {
                    g_ptr_array_add(sources, g_strdup(part->on_destroy));
                }
            }
        }
        if (sources->len == 0) g_ptr_array_add(sources, g_strdup(""));
        for (part_index = 0; part_index < sources->len; part_index++) {
            queue_call(world, g_ptr_array_index(sources, part_index),
                       part_index + 1 == sources->len, "onDestroy", node->id);
        }
        g_ptr_array_free(sources, TRUE);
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
    g_free(visual);
}

GPtrArray *graphics_world_visuals(GraphicsWorld *world)
{
    GPtrArray *visuals = g_ptr_array_new_with_free_func(graphics_visual_free);
    guint index;
    if (world == NULL) return visuals;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        GPtrArray *pictures;
        guint picture;
        if (node == NULL || node->removing || node->parts == NULL) continue;
        pictures = g_ptr_array_new();
        for (picture = 0; picture < node->parts->len; picture++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, picture);
            if (part->kind == GRAPHICS_PART_SPRITE || part->kind == GRAPHICS_PART_MESH) {
                g_ptr_array_add(pictures, part);
            }
        }
        for (picture = 0; picture < pictures->len; picture++) {
            g_ptr_array_add(visuals, visual_from(world, node, g_ptr_array_index(pictures, picture),
                                                 (int) picture, (int) pictures->len));
        }
        g_ptr_array_free(pictures, TRUE);
    }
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
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node((GraphicsWorld *) world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            if (part->kind != GRAPHICS_PART_SCRIPT) continue;
            if (!node->started || part->update != NULL || part->late_update != NULL) return TRUE;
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
        if (node == NULL || node->removing) continue;
        part = first_part(node->parts, GRAPHICS_PART_CAMERA);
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
        if (node == NULL || node->removing || node->started) continue;
        queue_scripts(world, node, "start");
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
    if (phase == NULL || (!g_str_equal(phase, "update") && !g_str_equal(phase, "lateUpdate"))) {
        return failf(world, "Unknown world phase '%s'.", phase != NULL ? phase : "");
    }
    count = world->order->len;
    for (index = 0; index < count && index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        if (node == NULL || node->removing || !node->started) continue;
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
            invoke(data, call->source, call->type, call->target_id, call->time, call->dt);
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
