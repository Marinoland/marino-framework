/* Pools, capture, apply, and stats. Compiled when graphics-snapshot is on. */

#if MARINO_CAP_GRAPHICS_SNAPSHOT
void graphics_world_set_pool_reader(GraphicsWorld *world, GraphicsWorldRead reader, gpointer user_data)
{
    if (world == NULL) return;
    world->pool_reader = reader;
    world->pool_reader_data = user_data;
}

static char *pool_read_text(const char *path, gpointer data, char **error)
{
    GraphicsWorld *world = data;
    GError *gerror = NULL;
    gsize length = 0;
    char *text;
    if (world != NULL && world->pool_reader != NULL) {
        return world->pool_reader(path, world->pool_reader_data, error);
    }
    text = marino_resource_read(path, &length, &gerror);
    if (text == NULL) {
        *error = g_strdup(gerror != NULL ? gerror->message :
                          g_strdup_printf("Embedded resource '%s' was not found.", path));
        g_clear_error(&gerror);
    }
    return text;
}

static GraphicsPlacement *placement_clone(GraphicsPlacement *source)
{
    GraphicsPlacement *copy;
    guint index;
    if (source == NULL) return NULL;
    copy = graphics_placement_new(source->id);
    g_free(copy->parent);
    copy->parent = g_strdup(source->parent != NULL ? source->parent : "");
    copy->enabled = source->enabled;
    g_free(copy->tag);
    copy->tag = g_strdup(source->tag != NULL ? source->tag : "");
    copy->layer = source->layer;
    copy->persist = source->persist;
    g_free(copy->scene);
    copy->scene = g_strdup(source->scene != NULL ? source->scene : "");
    copy->base = source->base;
    copy->pose = source->pose;
    if (source->parts != NULL) {
        for (index = 0; index < source->parts->len; index++) {
            g_ptr_array_add(copy->parts, part_copy(g_ptr_array_index(source->parts, index)));
        }
    }
    if (source->children != NULL) {
        for (index = 0; index < source->children->len; index++) {
            GraphicsPlacement *child = placement_clone(g_ptr_array_index(source->children, index));
            if (child != NULL) g_ptr_array_add(copy->children, child);
        }
    }
    return copy;
}

static GraphicsPlacement *pool_spawn_copy(GraphicsWorld *world, GraphicsPlacement *source, gboolean root)
{
    GraphicsPlacement *copy;
    guint index;
    if (source == NULL) return NULL;
    copy = graphics_placement_new(graphics_world_unique_id(world));
    copy->enabled = root ? FALSE : source->enabled;
    g_free(copy->parent);
    copy->parent = g_strdup("");
    g_free(copy->tag);
    copy->tag = g_strdup(source->tag != NULL ? source->tag : "");
    copy->layer = source->layer;
    copy->persist = FALSE;
    g_free(copy->scene);
    copy->scene = g_strdup("");
    copy->base = TRUE;
    copy->pose = source->pose;
    if (source->parts != NULL) {
        for (index = 0; index < source->parts->len; index++) {
            g_ptr_array_add(copy->parts, part_copy(g_ptr_array_index(source->parts, index)));
        }
    }
    for (index = 0; source->children != NULL && index < source->children->len; index++) {
        GraphicsPlacement *child = pool_spawn_copy(world, g_ptr_array_index(source->children, index), FALSE);
        if (child != NULL) g_ptr_array_add(copy->children, child);
    }
    return copy;
}

static char *pool_spawn(GraphicsWorld *world, WorldPool *pool)
{
    GraphicsPlacement *placement = pool_spawn_copy(world, pool->template, TRUE);
    char *id = g_strdup(placement != NULL ? placement->id : "");
    const char *error;
    if (placement == NULL) return NULL;
    error = graphics_world_place(world, placement);
    if (error != NULL) {
        graphics_placement_free(placement);
        g_free(id);
        return NULL;
    }
    graphics_placement_free(placement);
    return id;
}

static const char *load_pool_template(GraphicsWorld *world, const char *path, GraphicsPlacement **out)
{
    JsonObject *root;
    JsonArray *objects;
    JsonObject *entry;
    JsonNode *root_node;
    JsonGenerator *generator;
    char *scene_text;
    char *error;
    GraphicsLoadedScene loaded;
    memset(&loaded, 0, sizeof loaded);
    *out = NULL;
    if (path == NULL || path[0] == '\0') return "pool requires a component path.";
    root = json_object_new();
    objects = json_array_new();
    entry = json_object_new();
    json_object_set_string_member(entry, "id", "pool-template");
    json_object_set_string_member(entry, "component", path);
    json_array_add_object_element(objects, entry);
    json_object_set_array_member(root, "objects", objects);
    root_node = json_node_new(JSON_NODE_OBJECT);
    json_node_take_object(root_node, root);
    generator = json_generator_new();
    json_generator_set_root(generator, root_node);
    scene_text = json_generator_to_data(generator, NULL);
    g_object_unref(generator);
    json_node_free(root_node);
    error = graphics_scene_load_text(scene_text, -1, "app.scene", pool_read_text, world, &loaded);
    g_free(scene_text);
    if (error != NULL) {
        const char *message = failf(world, "%s", error);
        g_free(error);
        graphics_loaded_scene_clear(&loaded);
        return message;
    }
    if (loaded.placements == NULL || loaded.placements->len < 1) {
        graphics_loaded_scene_clear(&loaded);
        return failf(world, "Embedded resource '%s' was not found.", path);
    }
    *out = placement_clone(g_ptr_array_index(loaded.placements, 0));
    graphics_loaded_scene_clear(&loaded);
    return NULL;
}

const char *graphics_world_pool(GraphicsWorld *world, const char *path, int count, char **id_out)
{
    GraphicsPlacement *template = NULL;
    const char *error;
    WorldPool *pool;
    char *id;
    int index;
    if (id_out != NULL) *id_out = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    if (count < 1 || count > 200) return "count must be from 1 through 200.";
    error = load_pool_template(world, path, &template);
    if (error != NULL) return error;
    pool = g_new0(WorldPool, 1);
    pool->template = template;
    pool->members = g_ptr_array_new_with_free_func(g_free);
    pool->limit = count * 2;
    world->pool_serial += 1;
    id = g_strdup_printf("pool-%d", world->pool_serial);
    for (index = 0; index < count; index++) {
        char *member = pool_spawn(world, pool);
        if (member == NULL) {
            g_hash_table_remove(world->pools, id);
            world_pool_free(pool);
            g_free(id);
            return world->error != NULL ? world->error : "Embedded resource was not found.";
        }
        g_ptr_array_add(pool->members, member);
    }
    g_hash_table_insert(world->pools, g_strdup(id), pool);
    if (id_out != NULL) *id_out = id;
    else g_free(id);
    return NULL;
}

const char *graphics_world_acquire(GraphicsWorld *world, const char *pool_id, double x, double y, double z,
                                   char **id_out)
{
    WorldPool *pool;
    char *id = NULL;
    guint index;
    const char *error;
    GraphicsChanges changes;
    if (id_out != NULL) *id_out = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    pool = pool_id != NULL ? g_hash_table_lookup(world->pools, pool_id) : NULL;
    if (pool == NULL) return failf(world, "Pool '%s' is exhausted.", pool_id != NULL ? pool_id : "");
    if (!isfinite(x)) return "x must be a finite number.";
    if (!isfinite(y)) return "y must be a finite number.";
    if (!isfinite(z)) return "z must be a finite number.";
    for (index = 0; index < pool->members->len; index++) {
        const char *member = g_ptr_array_index(pool->members, index);
        WorldNode *node = lookup_node(world, member);
        if (node != NULL && !node->enabled && !node->removing) {
            id = g_strdup(member);
            break;
        }
    }
    if (id == NULL) {
        if ((int) pool->members->len >= pool->limit) return failf(world, "Pool '%s' is exhausted.", pool_id);
        id = pool_spawn(world, pool);
        if (id == NULL) return "Embedded resource was not found.";
        g_ptr_array_add(pool->members, g_strdup(id));
    }
    memset(&changes, 0, sizeof changes);
    changes.pose_mask = GRAPHICS_POSE_X | GRAPHICS_POSE_Y | GRAPHICS_POSE_Z;
    changes.pose.x = x;
    changes.pose.y = y;
    changes.pose.z = z;
    changes.has_enabled = TRUE;
    changes.enabled = TRUE;
    error = graphics_world_set(world, id, &changes);
    if (error != NULL) {
        g_free(id);
        return error;
    }
    if (id_out != NULL) *id_out = id;
    else g_free(id);
    return NULL;
}

const char *graphics_world_release(GraphicsWorld *world, const char *id)
{
    GraphicsChanges changes;
    if (world == NULL) return "Graphics is unavailable.";
    if (id == NULL || lookup_node(world, id) == NULL) return NULL;
    memset(&changes, 0, sizeof changes);
    changes.has_enabled = TRUE;
    changes.enabled = FALSE;
    return graphics_world_set(world, id, &changes);
}

char *graphics_world_capture_json(GraphicsWorld *world)
{
    GPtrArray *ids = graphics_world_live_order(world);
    JsonArray *nodes = json_array_new();
    JsonObject *root = json_object_new();
    JsonNode *node = json_node_new(JSON_NODE_OBJECT);
    JsonGenerator *generator;
    char *text;
    guint index;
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
            GList *members = part->record != NULL ? json_object_get_members(part->record) : NULL;
            GList *link;
            json_object_set_int_member(entry, "index", (gint64) part_index);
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
    json_node_take_object(node, root);
    generator = json_generator_new();
    json_generator_set_root(generator, node);
    text = json_generator_to_data(generator, NULL);
    g_object_unref(generator);
    json_node_free(node);
    return text;
}

typedef struct {
    int index;
    GraphicsPart *part;
} CapturePart;

typedef struct {
    WorldNode *node;
    GraphicsPose pose;
    GPtrArray *parts;
} CaptureNode;

static void capture_part_free(gpointer data)
{
    CapturePart *entry = data;
    if (entry == NULL) return;
    graphics_part_free(entry->part);
    g_free(entry);
}

static void capture_node_free(gpointer data)
{
    CaptureNode *item = data;
    if (item == NULL) return;
    if (item->parts != NULL) g_ptr_array_free(item->parts, TRUE);
    g_free(item);
}

static gboolean capture_finite(JsonObject *object, const char *name, double *out)
{
    JsonNode *node = json_object_get_member(object, name);
    GType type;
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return FALSE;
    type = json_node_get_value_type(node);
    if (type == G_TYPE_DOUBLE) *out = json_node_get_double(node);
    else if (type == G_TYPE_INT64) *out = (double) json_node_get_int(node);
    else return FALSE;
    return isfinite(*out);
}

static const char *capture_pose(JsonObject *item, GraphicsPose *pose)
{
    if (!capture_finite(item, "x", &pose->x)) return "x must be a finite number.";
    if (!capture_finite(item, "y", &pose->y)) return "y must be a finite number.";
    if (!capture_finite(item, "z", &pose->z)) return "z must be a finite number.";
    if (!capture_finite(item, "rotation", &pose->rotation)) return "rotation must be a finite number.";
    if (!capture_finite(item, "rotationX", &pose->rotation_x)) return "rotationX must be a finite number.";
    if (!capture_finite(item, "rotationY", &pose->rotation_y)) return "rotationY must be a finite number.";
    if (!capture_finite(item, "rotationZ", &pose->rotation_z)) return "rotationZ must be a finite number.";
    return NULL;
}

const char *graphics_world_apply_capture(GraphicsWorld *world, const char *json)
{
    JsonParser *parser;
    JsonNode *root;
    JsonObject *document;
    JsonNode *nodes_node;
    JsonArray *nodes;
    guint index;
    GPtrArray *planned;
    const char *error = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    if (json == NULL) return "capture must be an object.";
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, json, -1, NULL)) {
        g_object_unref(parser);
        return "capture must be an object.";
    }
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return "capture must be an object.";
    }
    document = json_node_get_object(root);
    nodes_node = json_object_get_member(document, "nodes");
    if (nodes_node == NULL || !JSON_NODE_HOLDS_ARRAY(nodes_node)) {
        g_object_unref(parser);
        return "capture must be an object.";
    }
    nodes = json_node_get_array(nodes_node);
    planned = g_ptr_array_new_with_free_func(capture_node_free);
    for (index = 0; index < json_array_get_length(nodes) && error == NULL; index++) {
        JsonNode *source = json_array_get_element(nodes, index);
        JsonObject *item;
        JsonNode *id_node;
        const char *id;
        WorldNode *node;
        CaptureNode *change;
        JsonNode *components_node = NULL;
        JsonArray *components = NULL;
        guint part_index;
        if (source == NULL || !JSON_NODE_HOLDS_OBJECT(source)) {
            error = "capture must be an object.";
            break;
        }
        item = json_node_get_object(source);
        id_node = json_object_get_member(item, "id");
        if (id_node == NULL || !JSON_NODE_HOLDS_VALUE(id_node) ||
            json_node_get_value_type(id_node) != G_TYPE_STRING) continue;
        id = json_node_get_string(id_node);
        node = lookup_node(world, id);
        if (node == NULL || node->removing) continue;
        change = g_new0(CaptureNode, 1);
        change->node = node;
        change->parts = g_ptr_array_new_with_free_func(capture_part_free);
        g_ptr_array_add(planned, change);
        error = capture_pose(item, &change->pose);
        if (error != NULL) break;
        components_node = json_object_get_member(item, "components");
        if (components_node != NULL && JSON_NODE_HOLDS_ARRAY(components_node)) {
            components = json_node_get_array(components_node);
        }
        for (part_index = 0; components != NULL && part_index < json_array_get_length(components); part_index++) {
            JsonNode *source_part = json_array_get_element(components, part_index);
            JsonObject *entry;
            JsonObject *fields;
            JsonObject *record;
            JsonNode *fields_node;
            double raw_index;
            int stored;
            GraphicsPart *existing;
            GraphicsPart *next = NULL;
            CapturePart *planned_part;
            char *part_error;
            if (source_part == NULL || !JSON_NODE_HOLDS_OBJECT(source_part)) {
                error = "capture must be an object.";
                break;
            }
            entry = json_node_get_object(source_part);
            if (!capture_finite(entry, "index", &raw_index)) {
                error = "index must be a finite number.";
                break;
            }
            if (raw_index != floor(raw_index)) {
                error = "index must be an integer.";
                break;
            }
            stored = (int) raw_index;
            if (node->parts == NULL || stored < 0 || (guint) stored >= node->parts->len) continue;
            existing = g_ptr_array_index(node->parts, stored);
            fields_node = json_object_get_member(entry, "fields");
            if (fields_node != NULL && !JSON_NODE_HOLDS_OBJECT(fields_node)) {
                error = "capture must be an object.";
                break;
            }
            fields = fields_node != NULL ? json_node_get_object(fields_node) : json_object_new();
            record = graphics_schema_copy_object(fields);
            if (fields_node == NULL) json_object_unref(fields);
            {
                const char *type = part_type_name(existing);
                if (type != NULL) json_object_set_string_member(record, "type", type);
            }
            part_error = graphics_scene_read_component(record, &next);
            json_object_unref(record);
            if (part_error != NULL) {
                error = failf(world, "%s", part_error);
                g_free(part_error);
                break;
            }
            if (next == NULL) continue;
            if (part_is_type(next, "body2d") && part_is_type(existing, "body2d")) {
                next->physics_vx = existing->physics_vx;
                next->physics_vy = existing->physics_vy;
                next->physics_angular_velocity = existing->physics_angular_velocity;
            }
            planned_part = g_new0(CapturePart, 1);
            planned_part->index = stored;
            planned_part->part = next;
            g_ptr_array_add(change->parts, planned_part);
        }
    }
    if (error == NULL) {
        for (index = 0; index < planned->len; index++) {
            CaptureNode *change = g_ptr_array_index(planned, index);
            WorldNode *node = change->node;
            guint part_index;
            node->pose.x = change->pose.x;
            node->pose.y = change->pose.y;
            node->pose.z = change->pose.z;
            node->pose.rotation = change->pose.rotation;
            node->pose.rotation_x = change->pose.rotation_x;
            node->pose.rotation_y = change->pose.rotation_y;
            node->pose.rotation_z = change->pose.rotation_z;
            for (part_index = 0; part_index < change->parts->len; part_index++) {
                CapturePart *entry = g_ptr_array_index(change->parts, part_index);
                GraphicsPart *live = g_ptr_array_index(node->parts, entry->index);
                g_ptr_array_index(node->parts, entry->index) = entry->part;
                entry->part = NULL;
                graphics_part_free(live);
            }
        }
    }
    g_ptr_array_free(planned, TRUE);
    g_object_unref(parser);
    return error;
}

char *graphics_world_stats_json(GraphicsWorld *world)
{
    GPtrArray *ids;
    GPtrArray *visuals;
    GString *out;
    int nodes = 0, sprite_batches = 0, mesh_calls = 0;
    char *last_sprite = NULL;
    gboolean last_sliced = FALSE, have_sprite = FALSE;
    char *last_mesh = NULL;
    guint index;
    if (world == NULL) return g_strdup("{\"frameMs\":0,\"scriptMs\":0,\"fixedSteps\":0,\"nodes\":0,\"drawCalls\":0,\"batches\":0}");
    ids = graphics_world_live_order(world);
    nodes = ids != NULL ? (int) ids->len : 0;
    if (ids != NULL) g_ptr_array_free(ids, TRUE);
    visuals = graphics_world_visuals(world);
    for (index = 0; visuals != NULL && index < visuals->len; index++) {
        GraphicsVisual *visual = g_ptr_array_index(visuals, index);
        if (visual->kind == GRAPHICS_PART_MESH) {
            const char *key = visual->shape != NULL ? visual->shape : "";
            if (last_mesh == NULL || !g_str_equal(last_mesh, key)) {
                mesh_calls++;
                g_free(last_mesh);
                last_mesh = g_strdup(key);
            }
            g_free(last_sprite);
            last_sprite = NULL;
            last_sliced = FALSE;
            have_sprite = FALSE;
        } else {
            const char *image = visual->image != NULL ? visual->image : "";
            if (!have_sprite || last_sliced || visual->sliced ||
                last_sprite == NULL || !g_str_equal(last_sprite, image)) {
                sprite_batches++;
                g_free(last_sprite);
                last_sprite = g_strdup(image);
            }
            last_sliced = visual->sliced;
            have_sprite = TRUE;
            g_free(last_mesh);
            last_mesh = NULL;
        }
    }
    g_free(last_sprite);
    g_free(last_mesh);
    out = g_string_new(NULL);
    g_string_append_printf(out,
        "{\"frameMs\":0,\"scriptMs\":0,\"fixedSteps\":0,\"nodes\":%d,"
        "\"drawCalls\":%d,\"batches\":%d}", nodes, mesh_calls + sprite_batches, sprite_batches);
    if (visuals != NULL) g_ptr_array_free(visuals, TRUE);
    return g_string_free(out, FALSE);
}

#else
void graphics_world_set_pool_reader(GraphicsWorld *world, GraphicsWorldRead reader, gpointer user_data)
{
    (void) world;
    (void) reader;
    (void) user_data;
}

const char *graphics_world_pool(GraphicsWorld *world, const char *path, int count, char **id_out)
{
    (void) world;
    (void) path;
    (void) count;
    if (id_out != NULL) *id_out = NULL;
    return "Pools are not in this build.";
}

const char *graphics_world_acquire(GraphicsWorld *world, const char *pool_id, double x, double y, double z,
                                   char **id_out)
{
    (void) world;
    (void) pool_id;
    (void) x;
    (void) y;
    (void) z;
    if (id_out != NULL) *id_out = NULL;
    return "Pools are not in this build.";
}

const char *graphics_world_release(GraphicsWorld *world, const char *id)
{
    (void) world;
    (void) id;
    return "Pools are not in this build.";
}

char *graphics_world_capture_json(GraphicsWorld *world)
{
    (void) world;
    return g_strdup("{}");
}

const char *graphics_world_apply_capture(GraphicsWorld *world, const char *json)
{
    (void) world;
    (void) json;
    return "Snapshots are not in this build.";
}

char *graphics_world_stats_json(GraphicsWorld *world)
{
    (void) world;
    return g_strdup("{\"frameMs\":0,\"scriptMs\":0,\"fixedSteps\":0,\"nodes\":0,\"drawCalls\":0,\"batches\":0}");
}
#endif
