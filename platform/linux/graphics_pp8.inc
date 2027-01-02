/* PP-8: particles, ribbons, timelines, parallax, and follow. Included by graphics_world.c. */

typedef struct {
    double x, y, z;
} Pp8Vec;

typedef struct {
    double x, y, z, age;
} Pp8Point;

typedef struct {
    double x, y, z, vx, vy, age, life, size;
} Pp8Particle;

typedef struct {
    char *type;
    double p_rate, p_life, p_speed, p_angle, p_spread, p_size, p_size_end, p_credit;
    char *p_color, *p_color_end, *p_image, *p_space, *p_frame;
    int p_max;
    GPtrArray *particles;
    int ribbon_length;
    double ribbon_width, ribbon_time;
    GPtrArray *line_points;
    GPtrArray *samples;
    char *timeline_source;
    gboolean timeline_play_on_awake, timeline_has_play, timeline_play;
    double timeline_clock;
    double factor_x, factor_y, factor_z;
    gboolean has_prev;
    double prev_x, prev_y, prev_z;
    char *follow_target;
    double follow_smooth, dead_x, dead_y, dead_z, vel_x, vel_y, vel_z;
    char *tile_set;
    double tile_cell;
    int tile_columns, tile_rows;
    GArray *tile_data;
    gboolean tile_collision;
} Pp8Part;

typedef struct {
    double x, y, z;
    GArray *neighbors;
    gboolean blocked;
} Pp8NavPoly;

typedef struct {
    double cell;
    GArray *polygons;
} Pp8NavDoc;

typedef struct {
    char *atlas;
    GArray *solids;
} Pp8Tileset;

typedef struct {
    GHashTable *timelines;
    GHashTable *navs;
    GHashTable *tilesets;
    GraphicsTileReader tile_reader;
    gpointer tile_reader_data;
    GraphicsTimelineNotify log_fn, audio_fn, scene_fn;
    gpointer callback_data;
} Pp8World;

static void pp8_nav_doc_free(gpointer data)
{
    Pp8NavDoc *doc = data;
    guint index;
    if (doc == NULL) return;
    for (index = 0; doc->polygons != NULL && index < doc->polygons->len; index++) {
        Pp8NavPoly *poly = &g_array_index(doc->polygons, Pp8NavPoly, index);
        if (poly->neighbors != NULL) g_array_free(poly->neighbors, TRUE);
    }
    if (doc->polygons != NULL) g_array_free(doc->polygons, TRUE);
    g_free(doc);
}

static void pp8_tileset_free(gpointer data)
{
    Pp8Tileset *tileset = data;
    if (tileset == NULL) return;
    g_free(tileset->atlas);
    if (tileset->solids != NULL) g_array_free(tileset->solids, TRUE);
    g_free(tileset);
}

static Pp8World *pp8_world(GraphicsWorld *world)
{
    Pp8World *data;
    if (world == NULL) return NULL;
    if (world->pp8 == NULL) {
        data = g_new0(Pp8World, 1);
        data->timelines = g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
                                                (GDestroyNotify) json_object_unref);
        data->navs = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, pp8_nav_doc_free);
        data->tilesets = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, pp8_tileset_free);
        world->pp8 = data;
    }
    return world->pp8;
}

void graphics_pp8_world_free(GraphicsWorld *world)
{
    Pp8World *data;
    if (world == NULL || world->pp8 == NULL) return;
    data = world->pp8;
    if (data->timelines != NULL) g_hash_table_destroy(data->timelines);
    if (data->navs != NULL) g_hash_table_destroy(data->navs);
    if (data->tilesets != NULL) g_hash_table_destroy(data->tilesets);
    g_free(data);
    world->pp8 = NULL;
}

static double pp8_number(JsonObject *object, const char *name, double fallback)
{
    JsonNode *node;
    if (object == NULL || name == NULL || !json_object_has_member(object, name)) return fallback;
    node = json_object_get_member(object, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return fallback;
    if (json_node_get_value_type(node) == G_TYPE_INT64 || json_node_get_value_type(node) == G_TYPE_DOUBLE) {
        return json_node_get_double(node);
    }
    return fallback;
}

static gboolean pp8_flag(JsonObject *object, const char *name, gboolean fallback)
{
    JsonNode *node;
    if (object == NULL || name == NULL || !json_object_has_member(object, name)) return fallback;
    node = json_object_get_member(object, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return fallback;
    if (json_node_get_value_type(node) == G_TYPE_BOOLEAN) return json_node_get_boolean(node);
    return fallback;
}

static const char *pp8_text(JsonObject *object, const char *name, const char *fallback)
{
    JsonNode *node;
    if (object == NULL || name == NULL || !json_object_has_member(object, name)) return fallback;
    node = json_object_get_member(object, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return fallback;
    if (json_node_get_value_type(node) == G_TYPE_STRING) {
        const char *text = json_node_get_string(node);
        return text != NULL ? text : fallback;
    }
    return fallback;
}

static void pp8_point_free(gpointer data)
{
    g_free(data);
}

static void pp8_particle_free(gpointer data)
{
    g_free(data);
}

static Pp8Part *pp8_part_ensure(GraphicsPart *part)
{
    Pp8Part *data;
    JsonObject *record;
    if (part == NULL) return NULL;
    if (part->pp8 != NULL) return part->pp8;
    record = part->record;
    data = g_new0(Pp8Part, 1);
    data->type = g_strdup(hud_string(record, "type", ""));
    data->p_life = 1.0;
    data->p_size = 8.0;
    data->p_size_end = 8.0;
    data->p_max = 128;
    data->p_color = g_strdup(pp8_text(record, "color", "#ffffff"));
    data->p_color_end = g_strdup(pp8_text(record, "colorEnd", "#ffffff"));
    data->p_image = g_strdup(pp8_text(record, "image", ""));
    data->p_frame = g_strdup(pp8_text(record, "frame", ""));
    data->p_space = g_strdup(pp8_text(record, "space", "world"));
    data->particles = g_ptr_array_new_with_free_func(pp8_particle_free);
    data->line_points = g_ptr_array_new_with_free_func(pp8_point_free);
    data->samples = g_ptr_array_new_with_free_func(pp8_point_free);
    data->tile_set = g_strdup(pp8_text(record, "tileset", ""));
    data->tile_cell = pp8_number(record, "cell", 32.0);
    data->tile_columns = (int) pp8_number(record, "columns", 1.0);
    data->tile_rows = (int) pp8_number(record, "rows", 1.0);
    data->tile_collision = pp8_flag(record, "collision", FALSE);
    data->tile_data = g_array_new(FALSE, TRUE, sizeof(double));
    if (record != NULL && json_object_has_member(record, "data") &&
        JSON_NODE_HOLDS_ARRAY(json_object_get_member(record, "data"))) {
        JsonArray *tiles = json_object_get_array_member(record, "data");
        guint ti;
        for (ti = 0; ti < json_array_get_length(tiles); ti++) {
            double tile_value = json_array_get_double_element(tiles, ti);
            g_array_append_val(data->tile_data, tile_value);
        }
    }
    if (record != NULL && g_str_equal(data->type, "particles")) {
        data->p_rate = pp8_number(record, "rate", 0.0);
        data->p_life = pp8_number(record, "life", 1.0);
        data->p_speed = pp8_number(record, "speed", 0.0);
        data->p_angle = pp8_number(record, "angle", 0.0);
        data->p_spread = pp8_number(record, "spread", 0.0);
        data->p_size = pp8_number(record, "size", 8.0);
        data->p_size_end = pp8_number(record, "sizeEnd", data->p_size);
        data->p_max = (int) pp8_number(record, "max", 128.0);
    } else if (record != NULL && (g_str_equal(data->type, "trail") || g_str_equal(data->type, "line"))) {
        data->ribbon_length = (int) pp8_number(record, "length", 16.0);
        data->ribbon_width = pp8_number(record, "width", g_str_equal(data->type, "line") ? 2.0 : 4.0);
        data->ribbon_time = pp8_number(record, "time", 0.5);
        if (g_str_equal(data->type, "line") && json_object_has_member(record, "points") &&
            JSON_NODE_HOLDS_ARRAY(json_object_get_member(record, "points"))) {
            JsonArray *points = json_object_get_array_member(record, "points");
            guint index;
            for (index = 0; index < json_array_get_length(points); index++) {
                JsonNode *node = json_array_get_element(points, index);
                JsonObject *point;
                Pp8Point *stored;
                if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) continue;
                point = json_node_get_object(node);
                stored = g_new0(Pp8Point, 1);
                stored->x = pp8_number(point, "x", 0.0);
                stored->y = pp8_number(point, "y", 0.0);
                stored->z = pp8_number(point, "z", 0.0);
                g_ptr_array_add(data->line_points, stored);
            }
        }
    } else if (record != NULL && g_str_equal(data->type, "timeline")) {
        data->timeline_source = g_strdup(pp8_text(record, "source", ""));
        data->timeline_play_on_awake = pp8_flag(record, "playOnAwake", TRUE);
    } else if (record != NULL && g_str_equal(data->type, "parallax")) {
        data->factor_x = pp8_number(record, "factorX", 1.0);
        data->factor_y = pp8_number(record, "factorY", 1.0);
        data->factor_z = pp8_number(record, "factorZ", 1.0);
    } else if (record != NULL && g_str_equal(data->type, "follow")) {
        data->follow_target = g_strdup(pp8_text(record, "target", ""));
        data->follow_smooth = pp8_number(record, "smooth", 0.15);
        data->dead_x = pp8_number(record, "deadX", 0.0);
        data->dead_y = pp8_number(record, "deadY", 0.0);
        data->dead_z = pp8_number(record, "deadZ", 0.0);
    }
    part->pp8 = data;
    return data;
}

void graphics_pp8_part_free(GraphicsPart *part)
{
    Pp8Part *data;
    if (part == NULL || part->pp8 == NULL) return;
    data = part->pp8;
    g_free(data->type);
    g_free(data->p_color);
    g_free(data->p_color_end);
    g_free(data->p_image);
    g_free(data->p_frame);
    g_free(data->p_space);
    g_free(data->timeline_source);
    g_free(data->follow_target);
    g_free(data->tile_set);
    if (data->tile_data != NULL) g_array_free(data->tile_data, TRUE);
    if (data->particles != NULL) g_ptr_array_free(data->particles, TRUE);
    if (data->line_points != NULL) g_ptr_array_free(data->line_points, TRUE);
    if (data->samples != NULL) g_ptr_array_free(data->samples, TRUE);
    g_free(data);
    part->pp8 = NULL;
}

void graphics_pp8_part_copy(const GraphicsPart *from, GraphicsPart *to)
{
    Pp8Part *src;
    Pp8Part *dst;
    guint index;
    if (from == NULL || to == NULL || from->pp8 == NULL) return;
    src = from->pp8;
    dst = g_new0(Pp8Part, 1);
    *dst = *src;
    dst->type = g_strdup(src->type);
    dst->p_color = g_strdup(src->p_color);
    dst->p_color_end = g_strdup(src->p_color_end);
    dst->p_image = g_strdup(src->p_image);
    dst->p_frame = g_strdup(src->p_frame);
    dst->p_space = g_strdup(src->p_space);
    dst->timeline_source = g_strdup(src->timeline_source);
    dst->follow_target = g_strdup(src->follow_target);
    dst->tile_set = g_strdup(src->tile_set);
    dst->tile_data = g_array_new(FALSE, TRUE, sizeof(double));
    if (src->tile_data != NULL && src->tile_data->len > 0) {
        g_array_append_vals(dst->tile_data, src->tile_data->data, src->tile_data->len);
    }
    dst->particles = g_ptr_array_new_with_free_func(pp8_particle_free);
    for (index = 0; src->particles != NULL && index < src->particles->len; index++) {
        Pp8Particle *copy = g_new0(Pp8Particle, 1);
        *copy = *(Pp8Particle *) g_ptr_array_index(src->particles, index);
        g_ptr_array_add(dst->particles, copy);
    }
    dst->line_points = g_ptr_array_new_with_free_func(pp8_point_free);
    for (index = 0; src->line_points != NULL && index < src->line_points->len; index++) {
        Pp8Point *copy = g_new0(Pp8Point, 1);
        *copy = *(Pp8Point *) g_ptr_array_index(src->line_points, index);
        g_ptr_array_add(dst->line_points, copy);
    }
    dst->samples = g_ptr_array_new_with_free_func(pp8_point_free);
    for (index = 0; src->samples != NULL && index < src->samples->len; index++) {
        Pp8Point *copy = g_new0(Pp8Point, 1);
        *copy = *(Pp8Point *) g_ptr_array_index(src->samples, index);
        g_ptr_array_add(dst->samples, copy);
    }
    to->pp8 = dst;
}

#if MARINO_CAP_GRAPHICS_FX
static void pp8_spawn(Pp8Part *emitter, GraphicsPose pose)
{
    Pp8Particle *particle;
    double offset;
    double angle;
    while ((int) emitter->particles->len >= emitter->p_max) {
        g_ptr_array_remove_index(emitter->particles, 0);
    }
    offset = emitter->p_spread == 0.0 ? 0.0
        : ((double) (emitter->particles->len % 5) - 2.0) * (emitter->p_spread / 4.0);
    angle = (emitter->p_angle + offset) * G_PI / 180.0;
    particle = g_new0(Pp8Particle, 1);
    particle->x = pose.x;
    particle->y = pose.y;
    particle->z = pose.z;
    particle->vx = cos(angle) * emitter->p_speed;
    particle->vy = sin(angle) * emitter->p_speed;
    particle->age = 0.0;
    particle->life = emitter->p_life > 0.0 ? emitter->p_life : 1.0;
    particle->size = emitter->p_size;
    g_ptr_array_add(emitter->particles, particle);
}

const char *graphics_pp8_step_particles(GraphicsWorld *world, double dt)
{
    guint index;
    if (world == NULL || world->paused) return NULL;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        GraphicsPose pose;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        pose = world_pose(world, node);
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            Pp8Part *emitter;
            int spawned = 0;
            guint p;
            if (!part->enabled || !part_is_type(part, "particles")) continue;
            emitter = pp8_part_ensure(part);
            emitter->p_credit += emitter->p_rate * dt;
            while (emitter->p_credit >= 1.0 && spawned < emitter->p_max) {
                emitter->p_credit -= 1.0;
                spawned += 1;
                pp8_spawn(emitter, pose);
            }
            p = 0;
            while (p < emitter->particles->len) {
                Pp8Particle *particle = g_ptr_array_index(emitter->particles, p);
                particle->age += dt;
                particle->x += particle->vx * dt;
                particle->y += particle->vy * dt;
                if (particle->age >= particle->life) {
                    g_ptr_array_remove_index(emitter->particles, p);
                } else {
                    p++;
                }
            }
        }
    }
    return NULL;
}

static void pp8_rgb(const char *text, int *r, int *g, int *b)
{
    const char *raw = text != NULL ? text : "#ffffff";
    unsigned long value = 0xffffff;
    if (raw[0] == '#') raw++;
    if (strlen(raw) == 6) value = strtoul(raw, NULL, 16);
    *r = (int) ((value >> 16) & 255);
    *g = (int) ((value >> 8) & 255);
    *b = (int) (value & 255);
}

static char *pp8_lerp_color(const char *start, const char *end, double t)
{
    int ar, ag, ab, br, bg, bb;
    double f = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
    pp8_rgb(start, &ar, &ag, &ab);
    pp8_rgb(end, &br, &bg, &bb);
    return g_strdup_printf("#%02x%02x%02x",
                           (int) floor(ar + (br - ar) * f + 0.5),
                           (int) floor(ag + (bg - ag) * f + 0.5),
                           (int) floor(ab + (bb - ab) * f + 0.5));
}

static void pp8_rotate(double *x, double *y, double *z, double rx, double ry, double rz)
{
    if (rz != 0.0) {
        double a = rz * G_PI / 180.0, c = cos(a), s = sin(a);
        double nx = *x * c - *y * s, ny = *x * s + *y * c;
        *x = nx; *y = ny;
    }
    if (ry != 0.0) {
        double a = ry * G_PI / 180.0, c = cos(a), s = sin(a);
        double nx = *x * c + *z * s, nz = -*x * s + *z * c;
        *x = nx; *z = nz;
    }
    if (rx != 0.0) {
        double a = rx * G_PI / 180.0, c = cos(a), s = sin(a);
        double ny = *y * c - *z * s, nz = *y * s + *z * c;
        *y = ny; *z = nz;
    }
}

#else
const char *graphics_pp8_step_particles(GraphicsWorld *world, double dt)
{
    (void) world;
    (void) dt;
    return NULL;
}
#endif

#if MARINO_CAP_GRAPHICS_TILEMAP
void graphics_world_set_tile_reader(GraphicsWorld *world, GraphicsTileReader reader, gpointer user_data)
{
    Pp8World *data = pp8_world(world);
    if (data == NULL) return;
    data->tile_reader = reader;
    data->tile_reader_data = user_data;
}

static void pp8_tile_load_data(GraphicsWorld *world, GraphicsPart *part, Pp8Part *map)
{
    Pp8World *data = pp8_world(world);
    const char *data_file;
    char *text = NULL;
    if (map->tile_data->len > 0 || part->record == NULL) return;
    data_file = pp8_text(part->record, "dataFile", "");
    if (data_file[0] == '\0') return;
    if (data != NULL && data->tile_reader != NULL) {
        text = data->tile_reader(data_file, data->tile_reader_data);
    } else {
        GError *gerror = NULL;
        text = marino_resource_read(data_file, NULL, &gerror);
        if (gerror != NULL) g_error_free(gerror);
    }
    if (text == NULL) return;
    {
        JsonParser *parser = json_parser_new();
        if (json_parser_load_from_data(parser, text, -1, NULL)) {
            JsonNode *root = json_parser_get_root(parser);
            if (root != NULL && JSON_NODE_HOLDS_ARRAY(root)) {
                JsonArray *tiles = json_node_get_array(root);
                guint ti;
                for (ti = 0; ti < json_array_get_length(tiles); ti++) {
                    double tile_value = json_array_get_double_element(tiles, ti);
                    g_array_append_val(map->tile_data, tile_value);
                }
            }
        }
        g_object_unref(parser);
    }
    g_free(text);
}

#else
void graphics_world_set_tile_reader(GraphicsWorld *world, GraphicsTileReader reader, gpointer user_data)
{
    (void) world;
    (void) reader;
    (void) user_data;
}
#endif

void graphics_pp8_append_visuals(GraphicsWorld *world, GPtrArray *visuals)
{
    guint index;
    if (world == NULL || visuals == NULL) return;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
#if !MARINO_CAP_GRAPHICS_TILEMAP && !MARINO_CAP_GRAPHICS_FX
            (void) part;
#endif
#if MARINO_CAP_GRAPHICS_TILEMAP
            if (part->enabled && part_is_type(part, "tilemap")) {
                Pp8Part *map = pp8_part_ensure(part);
                GraphicsPose pose = world_pose(world, node);
                pp8_tile_load_data(world, part, map);
                int row, column;
                for (row = 0; row < map->tile_rows; row++) {
                    for (column = 0; column < map->tile_columns; column++) {
                        int cell_index = row * map->tile_columns + column;
                        double tile = cell_index < (int) map->tile_data->len
                            ? g_array_index(map->tile_data, double, cell_index) : 0.0;
                        if (tile == 0.0) continue;
                        GraphicsVisual *visual = g_new0(GraphicsVisual, 1);
                        visual->id = g_strdup_printf("%s#%d,%d", node->id, column, row);
                        visual->kind = GRAPHICS_PART_SPRITE;
                        visual->x = pose.x + column * map->tile_cell;
                        visual->y = pose.y + row * map->tile_cell;
                        visual->z = pose.z;
                        visual->width = map->tile_cell;
                        visual->height = map->tile_cell;
                        visual->anchor_x = 0.0;
                        visual->anchor_y = 0.0;
                        visual->color = g_strdup("#ffffff");
                        visual->image = g_strdup("");
                        visual->shape = g_strdup("box");
                        visual->space_name = g_strdup("world");
                        visual->tile = TRUE;
                        visual->part = -1;
                        g_ptr_array_add(visuals, visual);
                    }
                }
                continue;
            }
#endif
#if MARINO_CAP_GRAPHICS_FX
            Pp8Part *emitter;
            guint p;
            if (!part->enabled || !part_is_type(part, "particles")) continue;
            emitter = pp8_part_ensure(part);
            for (p = 0; p < emitter->particles->len; p++) {
                Pp8Particle *particle = g_ptr_array_index(emitter->particles, p);
                GraphicsVisual *visual = g_new0(GraphicsVisual, 1);
                double t = particle->life > 0.0 ? particle->age / particle->life : 0.0;
                double size = emitter->p_size + (emitter->p_size_end - emitter->p_size) * t;
                visual->id = g_strdup_printf("%s#particle%u", node->id, p);
                visual->kind = GRAPHICS_PART_SPRITE;
                visual->x = particle->x;
                visual->y = particle->y;
                visual->z = particle->z;
                visual->width = size;
                visual->height = size;
                visual->anchor_x = 0.5;
                visual->anchor_y = 0.5;
                visual->color = pp8_lerp_color(emitter->p_color, emitter->p_color_end, t);
                visual->image = g_strdup(emitter->p_image);
                visual->shape = g_strdup("box");
                visual->space_name = g_strdup(emitter->p_space);
                visual->u1 = 1.0;
                visual->v1 = 1.0;
                visual->has_uv = TRUE;
                visual->part = -1;
                g_ptr_array_add(visuals, visual);
            }
#endif
        }
    }
}

#if MARINO_CAP_GRAPHICS_FX || MARINO_CAP_GRAPHICS_MOTION
static void pp8_camera(GraphicsWorld *world, double *x, double *y, double *z,
                       double *tx, double *ty, double *tz, int *ortho)
{
    guint index;
    *x = 0.0; *y = 1.2; *z = 3.4;
    *tx = 0.0; *ty = 0.0; *tz = 0.0; *ortho = 0;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            GraphicsPose pose;
            if (!part->enabled || part->kind != GRAPHICS_PART_CAMERA) continue;
            pose = world_pose(world, node);
            *x = pose.x; *y = pose.y; *z = pose.z;
            *tx = part->target_x; *ty = part->target_y; *tz = part->target_z;
            *ortho = part->projection == 1;
            return;
        }
    }
    if (world->has_override) {
        *x = world->override.x; *y = world->override.y; *z = world->override.z;
        *tx = world->override.target_x; *ty = world->override.target_y; *tz = world->override.target_z;
        *ortho = world->override.projection == 1;
    }
}

#endif

#if MARINO_CAP_GRAPHICS_MOTION
static void pp8_follow_smooth(double current, double target, double velocity, double smooth, double dt,
                              double *value, double *next_velocity)
{
    double smooth_time = smooth > 0.0001 ? smooth : 0.0001;
    double omega = 2.0 / smooth_time;
    double x = omega * dt;
    double exp = 1.0 / (1.0 + x + 0.48 * x * x + 0.235 * x * x * x);
    double change = current - target;
    double temp = (velocity + omega * change) * dt;
    *value = target + (change + temp) * exp;
    *next_velocity = (velocity - omega * temp) * exp;
}

static void pp8_follow_axis(double current, double goal, double dead, double speed, double smooth, double dt,
                            double *value, double *velocity)
{
    double delta = goal - current;
    double error = 0.0;
    if (delta > dead) error = delta - dead;
    else if (delta < -dead) error = delta + dead;
    pp8_follow_smooth(current, current + error, speed, smooth, dt, value, velocity);
}

static void pp8_follow_axis_value(double current, double goal, double dead, double speed, double smooth, double dt,
                                  double *value, double *velocity)
{
    pp8_follow_axis(current, goal, dead, speed, smooth, dt, value, velocity);
}

#endif

const char *graphics_world_finish_frame(GraphicsWorld *world)
{
    guint index;
    if (world == NULL || world->paused) return NULL;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        GraphicsPose pose;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        pose = world_pose(world, node);
#if !MARINO_CAP_GRAPHICS_FX && !MARINO_CAP_GRAPHICS_MOTION
        (void) part_index;
        (void) pose;
#endif
#if MARINO_CAP_GRAPHICS_FX
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            Pp8Part *data;
            if (!part->enabled || !part_is_type(part, "trail")) continue;
            data = pp8_part_ensure(part);
            {
                guint p = 0;
                Pp8Point *fresh;
                while (p < data->samples->len) {
                    Pp8Point *sample = g_ptr_array_index(data->samples, p);
                    sample->age += world->frame_dt;
                    if (sample->age <= data->ribbon_time) p++;
                    else g_ptr_array_remove_index(data->samples, p);
                }
                fresh = g_new0(Pp8Point, 1);
                fresh->x = pose.x; fresh->y = pose.y; fresh->z = pose.z; fresh->age = 0.0;
                g_ptr_array_add(data->samples, fresh);
                while ((int) data->samples->len > data->ribbon_length) {
                    g_ptr_array_remove_index(data->samples, 0);
                }
            }
        }
#endif
#if MARINO_CAP_GRAPHICS_MOTION
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            Pp8Part *follow;
            WorldNode *target;
            GraphicsPose goal;
            double sx, sy, sz, vx, vy, vz;
            if (!part->enabled || !part_is_type(part, "follow")) continue;
            follow = pp8_part_ensure(part);
            target = lookup_node(world, follow->follow_target);
            if (target == NULL || target->removing) continue;
            goal = world_pose(world, target);
            pp8_follow_axis_value(pose.x, goal.x, follow->dead_x, follow->vel_x, follow->follow_smooth,
                                  world->frame_dt, &sx, &vx);
            pp8_follow_axis_value(pose.y, goal.y, follow->dead_y, follow->vel_y, follow->follow_smooth,
                                  world->frame_dt, &sy, &vy);
            pp8_follow_axis_value(pose.z, goal.z, follow->dead_z, follow->vel_z, follow->follow_smooth,
                                  world->frame_dt, &sz, &vz);
            if (node->parent_id == NULL || node->parent_id[0] == '\0') {
                node->pose.x = sx; node->pose.y = sy; node->pose.z = sz;
            }
            follow->vel_x = vx; follow->vel_y = vy; follow->vel_z = vz;
        }
#endif
    }
    return NULL;
}

static void solve_ik2(double upper_length, double lower_length, double tx, double ty, double tz,
                      double hx, double hy, double hz,
                      double *elbow_x, double *elbow_y, double *elbow_z,
                      double *end_x, double *end_y, double *end_z)
{
    double distance = sqrt(tx * tx + ty * ty + tz * tz);
    double reach = upper_length + lower_length;
    double dir_x = distance < 1e-8 ? 1.0 : tx / distance;
    double dir_y = distance < 1e-8 ? 0.0 : ty / distance;
    double dir_z = distance < 1e-8 ? 0.0 : tz / distance;
    double along = hx * dir_x + hy * dir_y + hz * dir_z;
    double pole_x = hx - along * dir_x;
    double pole_y = hy - along * dir_y;
    double pole_z = hz - along * dir_z;
    double span = sqrt(pole_x * pole_x + pole_y * pole_y + pole_z * pole_z);
    double used, cos_a, side, forward;
    if (span < 1e-8) {
        double alt_x = fabs(dir_y) < 0.9 ? 0.0 : 1.0;
        double alt_y = fabs(dir_y) < 0.9 ? 1.0 : 0.0;
        double dot = alt_x * dir_x + alt_y * dir_y;
        pole_x = alt_x - dot * dir_x;
        pole_y = alt_y - dot * dir_y;
        pole_z = -dot * dir_z;
        span = sqrt(pole_x * pole_x + pole_y * pole_y + pole_z * pole_z);
        if (span < 1e-8) span = 1.0;
    }
    pole_x /= span; pole_y /= span; pole_z /= span;
    if (distance >= reach - 1e-8) {
        *elbow_x = dir_x * upper_length;
        *elbow_y = dir_y * upper_length;
        *elbow_z = dir_z * upper_length;
        *end_x = dir_x * reach;
        *end_y = dir_y * reach;
        *end_z = dir_z * reach;
        return;
    }
    used = distance > fabs(upper_length - lower_length) ? distance : fabs(upper_length - lower_length);
    cos_a = (upper_length * upper_length + used * used - lower_length * lower_length) /
        (2.0 * upper_length * used);
    if (cos_a < -1.0) cos_a = -1.0;
    if (cos_a > 1.0) cos_a = 1.0;
    side = sqrt(1.0 - cos_a * cos_a > 0.0 ? 1.0 - cos_a * cos_a : 0.0) * upper_length;
    forward = cos_a * upper_length;
    *elbow_x = dir_x * forward + pole_x * side;
    *elbow_y = dir_y * forward + pole_y * side;
    *elbow_z = dir_z * forward + pole_z * side;
    *end_x = dir_x * used;
    *end_y = dir_y * used;
    *end_z = dir_z * used;
}

static void solve_world_ik(GraphicsWorld *world)
{
    guint index;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        GraphicsPart *ik = NULL;
        JsonObject *record;
        const char *upper_id, *lower_id, *end_id;
        WorldNode *upper, *lower, *end;
        GraphicsPose upper_world, lower_world, end_world;
        double upper_length, lower_length, reach;
        double tx = 0.0, ty = 0.0, tz = 0.0;
        double ex, ey, ez, endx, endy, endz;
        JsonNode *target;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            if (part->enabled && part_is_type(part, "ik2")) { ik = part; break; }
        }
        if (ik == NULL || ik->record == NULL) continue;
        record = ik->record;
        upper_id = pp8_text(record, "upper", "");
        lower_id = pp8_text(record, "lower", "");
        end_id = pp8_text(record, "end", "");
        upper = upper_id[0] != '\0' ? lookup_node(world, upper_id) : NULL;
        lower = lower_id[0] != '\0' ? lookup_node(world, lower_id) : NULL;
        end = end_id[0] != '\0' ? lookup_node(world, end_id) : NULL;
        if (upper == NULL || lower == NULL || end == NULL) continue;
        upper_length = sqrt(lower->pose.x * lower->pose.x + lower->pose.y * lower->pose.y +
                            lower->pose.z * lower->pose.z);
        lower_length = sqrt(end->pose.x * end->pose.x + end->pose.y * end->pose.y +
                            end->pose.z * end->pose.z);
        if (!(upper_length > 0.0) || !(lower_length > 0.0)) continue;
        target = json_object_get_member(record, "target");
        if (target != NULL && JSON_NODE_HOLDS_VALUE(target) &&
            json_node_get_value_type(target) == G_TYPE_STRING) {
            const char *goal_id = json_node_get_string(target);
            WorldNode *goal;
            GraphicsPose goal_world;
            if (goal_id == NULL || goal_id[0] == '\0') continue;
            goal = lookup_node(world, goal_id);
            if (goal == NULL) continue;
            goal_world = world_pose(world, goal);
            upper_world = world_pose(world, upper);
            tx = goal_world.x - upper_world.x;
            ty = goal_world.y - upper_world.y;
            tz = goal_world.z - upper_world.z;
        } else if (target != NULL && JSON_NODE_HOLDS_OBJECT(target)) {
            JsonObject *point = json_node_get_object(target);
            if (json_object_has_member(point, "x")) tx = json_object_get_double_member(point, "x");
            if (json_object_has_member(point, "y")) ty = json_object_get_double_member(point, "y");
            if (json_object_has_member(point, "z")) tz = json_object_get_double_member(point, "z");
        } else {
            continue;
        }
        lower_world = world_pose(world, lower);
        end_world = world_pose(world, end);
        (void) lower_world; (void) end_world;
        solve_ik2(upper_length, lower_length, tx, ty, tz,
                  lower->pose.x, lower->pose.y, lower->pose.z,
                  &ex, &ey, &ez, &endx, &endy, &endz);
        reach = 0.0; (void) reach;
        if (lower->parent_id != NULL && upper->id != NULL && g_str_equal(lower->parent_id, upper->id)) {
            lower->pose.x = ex;
            lower->pose.y = ey;
            lower->pose.z = ez;
        }
        if (end->parent_id != NULL && lower->id != NULL && g_str_equal(end->parent_id, lower->id)) {
            end->pose.x = endx - ex;
            end->pose.y = endy - ey;
            end->pose.z = endz - ez;
        }
    }
}

const char *graphics_pp8_after_sample(GraphicsWorld *world)
{
    if (world == NULL || world->paused) return NULL;
    solve_world_ik(world);
#if MARINO_CAP_GRAPHICS_MOTION
    {
    guint index;
    double cx, cy, cz, tx, ty, tz;
    Pp8World *data;
    pp8_camera(world, &cx, &cy, &cz, &tx, &ty, &tz, &(int){0});
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            Pp8Part *parallax;
            if (!part->enabled || !part_is_type(part, "parallax")) continue;
            parallax = pp8_part_ensure(part);
            if (parallax->has_prev) {
                node->pose.x += (cx - parallax->prev_x) * (1.0 - parallax->factor_x);
                node->pose.y += (cy - parallax->prev_y) * (1.0 - parallax->factor_y);
                node->pose.z += (cz - parallax->prev_z) * (1.0 - parallax->factor_z);
            }
            parallax->has_prev = TRUE;
            parallax->prev_x = cx; parallax->prev_y = cy; parallax->prev_z = cz;
        }
    }
    data = pp8_world(world);
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            Pp8Part *timeline;
            JsonObject *document;
            JsonArray *tracks;
            double previous, next;
            guint track_index;
            if (!part->enabled || !part_is_type(part, "timeline")) continue;
            timeline = pp8_part_ensure(part);
            if (!timeline->timeline_has_play) {
                timeline->timeline_play = timeline->timeline_play_on_awake;
                timeline->timeline_has_play = TRUE;
            }
            if (!timeline->timeline_play) continue;
            document = g_hash_table_lookup(data->timelines, timeline->timeline_source);
            if (document == NULL) {
                if (data->log_fn != NULL) data->log_fn("Timeline track 'animator' is unavailable.", data->callback_data);
                continue;
            }
            if (!json_object_has_member(document, "tracks") ||
                !JSON_NODE_HOLDS_ARRAY(json_object_get_member(document, "tracks"))) continue;
            tracks = json_object_get_array_member(document, "tracks");
            previous = timeline->timeline_clock;
            next = previous + world->frame_dt;
            timeline->timeline_clock = next;
            for (track_index = 0; track_index < json_array_get_length(tracks); track_index++) {
                JsonNode *track_node = json_array_get_element(tracks, track_index);
                JsonObject *track;
                const char *kind;
                double at;
                if (track_node == NULL || !JSON_NODE_HOLDS_OBJECT(track_node)) continue;
                track = json_node_get_object(track_node);
                kind = pp8_text(track, "kind", "");
                at = pp8_number(track, "time", 0.0);
                if (!(previous < at && next >= at)) continue;
                if (g_str_equal(kind, "animator")) {
                    const char *actor_id = pp8_text(track, "id", "");
                    const char *state = pp8_text(track, "state", "");
                    WorldNode *actor = lookup_node(world, actor_id);
                    GraphicsPart *animator = NULL;
                    guint ai;
                    gboolean known = FALSE;
                    for (ai = 0; actor != NULL && actor->parts != NULL && ai < actor->parts->len; ai++) {
                        GraphicsPart *candidate = g_ptr_array_index(actor->parts, ai);
                        if (candidate->kind == GRAPHICS_PART_ANIMATOR) { animator = candidate; break; }
                    }
                    for (ai = 0; animator != NULL && animator->anim_states != NULL && ai < animator->anim_states->len; ai++) {
                        GraphicsAnimState *entry = g_ptr_array_index(animator->anim_states, ai);
                        if (entry->name != NULL && g_str_equal(entry->name, state)) { known = TRUE; break; }
                    }
                    if (animator == NULL || !known) {
                        if (data->log_fn != NULL) data->log_fn("Timeline track 'animator' is unavailable.", data->callback_data);
                    } else {
                        g_free(animator->anim_state);
                        animator->anim_state = g_strdup(state);
                        animator->anim_playing = TRUE;
                        animator->anim_time = 0.0;
                    }
                } else if (g_str_equal(kind, "audio")) {
                    if (data->audio_fn != NULL) data->audio_fn(pp8_text(track, "path", ""), data->callback_data);
                    else if (data->log_fn != NULL) data->log_fn("Timeline track 'audio' is unavailable.", data->callback_data);
                } else if (g_str_equal(kind, "load")) {
                    if (data->scene_fn != NULL) data->scene_fn(pp8_text(track, "scene", ""), data->callback_data);
                    else if (data->log_fn != NULL) data->log_fn("Timeline track 'load' is unavailable.", data->callback_data);
                } else {
                    if (data->log_fn != NULL) {
                        char *message = g_strdup_printf("Timeline track '%s' is unavailable.", kind);
                        data->log_fn(message, data->callback_data);
                        g_free(message);
                    }
                }
            }
        }
    }
    }
#endif
    return NULL;
}

#if MARINO_CAP_GRAPHICS_MOTION
const char *graphics_world_define_timeline(GraphicsWorld *world, const char *path, const char *json_text)
{
    Pp8World *data;
    JsonParser *parser;
    JsonNode *root;
    if (world == NULL) return "Graphics is unavailable.";
    if (path == NULL || path[0] == '\0') return "Timeline '' was not found.";
    parser = json_parser_new();
    if (json_text == NULL || !json_parser_load_from_data(parser, json_text, -1, NULL)) {
        g_object_unref(parser);
        return "Timeline file is not valid JSON.";
    }
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return "a timeline must be an object.";
    }
    data = pp8_world(world);
    g_hash_table_insert(data->timelines, g_strdup(path), json_object_ref(json_node_get_object(root)));
    g_object_unref(parser);
    return NULL;
}

void graphics_world_set_timeline_callbacks(GraphicsWorld *world, GraphicsTimelineNotify log_fn,
                                           GraphicsTimelineNotify audio_fn,
                                           GraphicsTimelineNotify scene_fn, gpointer data)
{
    Pp8World *pp8 = pp8_world(world);
    if (pp8 == NULL) return;
    pp8->log_fn = log_fn;
    pp8->audio_fn = audio_fn;
    pp8->scene_fn = scene_fn;
    pp8->callback_data = data;
}

const char *graphics_world_timeline(GraphicsWorld *world, const char *id, const char *action)
{
    WorldNode *node;
    const char *error;
    guint index;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "timeline", &node);
    if (error != NULL) return error;
    for (index = 0; node->parts != NULL && index < node->parts->len; index++) {
        GraphicsPart *part = g_ptr_array_index(node->parts, index);
        Pp8Part *timeline;
        if (!part_is_type(part, "timeline")) continue;
        timeline = pp8_part_ensure(part);
        if (action != NULL && g_str_equal(action, "play")) {
            timeline->timeline_play = TRUE;
            timeline->timeline_has_play = TRUE;
        } else if (action != NULL && g_str_equal(action, "pause")) {
            timeline->timeline_play = FALSE;
            timeline->timeline_has_play = TRUE;
        } else if (action != NULL && g_str_equal(action, "stop")) {
            timeline->timeline_play = FALSE;
            timeline->timeline_has_play = TRUE;
            timeline->timeline_clock = 0.0;
        } else {
            return failf(world, "Unknown timeline action '%s'.", action != NULL ? action : "");
        }
        return NULL;
    }
    return failf(world, "Graphics object '%s' has no timeline.", id);
}

#else
const char *graphics_world_define_timeline(GraphicsWorld *world, const char *path, const char *json_text)
{
    (void) world;
    (void) path;
    (void) json_text;
    return "Motion is not in this build.";
}

void graphics_world_set_timeline_callbacks(GraphicsWorld *world, GraphicsTimelineNotify log_fn,
                                           GraphicsTimelineNotify audio_fn,
                                           GraphicsTimelineNotify scene_fn, gpointer data)
{
    (void) world;
    (void) log_fn;
    (void) audio_fn;
    (void) scene_fn;
    (void) data;
}

const char *graphics_world_timeline(GraphicsWorld *world, const char *id, const char *action)
{
    (void) world;
    (void) id;
    (void) action;
    return "Motion is not in this build.";
}
#endif

#if MARINO_CAP_GRAPHICS_FX
static const char *pp8_ribbon_part(GraphicsWorld *world, const char *id, GraphicsPart **part_out)
{
    WorldNode *node;
    const char *error;
    guint index;
    *part_out = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "ribbon", &node);
    if (error != NULL) return error;
    for (index = 0; node->parts != NULL && index < node->parts->len; index++) {
        GraphicsPart *part = g_ptr_array_index(node->parts, index);
        if (part->enabled && (part_is_type(part, "trail") || part_is_type(part, "line"))) {
            *part_out = part;
            return NULL;
        }
    }
    return NULL;
}

const char *graphics_world_trail_samples(GraphicsWorld *world, const char *id, char **json)
{
    GraphicsPart *part = NULL;
    Pp8Part *trail;
    GString *out;
    guint index;
    const char *error;
    if (json != NULL) *json = NULL;
    error = pp8_ribbon_part(world, id, &part);
    if (error != NULL) return error;
    if (part == NULL) return failf(world, "Graphics object '%s' has no trail.", id);
    trail = pp8_part_ensure(part);
    out = g_string_new("[");
    for (index = 0; index < trail->samples->len; index++) {
        Pp8Point *point = g_ptr_array_index(trail->samples, index);
        if (index > 0) g_string_append_c(out, ',');
        g_string_append(out, "{\"x\":"); append_json_number(out, point->x);
        g_string_append(out, ",\"y\":"); append_json_number(out, point->y);
        g_string_append(out, ",\"z\":"); append_json_number(out, point->z);
        g_string_append(out, ",\"age\":"); append_json_number(out, point->age);
        g_string_append_c(out, '}');
    }
    g_string_append_c(out, ']');
    if (json != NULL) *json = g_string_free(out, FALSE);
    else g_string_free(out, TRUE);
    return NULL;
}

typedef struct {
    double x, y, z;
} Pp8Dir;

static double pp8_len(double x, double y, double z)
{
    return sqrt(x * x + y * y + z * z);
}

const char *graphics_world_ribbon(GraphicsWorld *world, const char *id, char **json)
{
    GraphicsPart *part = NULL;
    Pp8Part *ribbon;
    WorldNode *node;
    GraphicsPose pose;
    GPtrArray *points;
    GArray *sides;
    GString *out;
    double cx, cy, cz, tx, ty, tz;
    int ortho;
    guint index;
    const char *error;
    if (json != NULL) *json = NULL;
    error = pp8_ribbon_part(world, id, &part);
    if (error != NULL) return error;
    if (part == NULL) return NULL;
    ribbon = pp8_part_ensure(part);
    node = lookup_node(world, id);
    pose = world_pose(world, node);
    points = g_ptr_array_new_with_free_func(pp8_point_free);
    if (g_str_equal(ribbon->type, "trail")) {
        for (index = 0; index < ribbon->samples->len; index++) {
            Pp8Point *sample = g_ptr_array_index(ribbon->samples, index);
            Pp8Point *copy = g_new0(Pp8Point, 1);
            *copy = *sample;
            g_ptr_array_add(points, copy);
        }
    } else {
        for (index = 0; index < ribbon->line_points->len; index++) {
            Pp8Point *point = g_ptr_array_index(ribbon->line_points, index);
            Pp8Point *copy = g_new0(Pp8Point, 1);
            double x = point->x * pose.scale_x;
            double y = point->y * pose.scale_y;
            double z = point->z * pose.scale_z;
            pp8_rotate(&x, &y, &z, pose.rotation_x, pose.rotation_y, pose.rotation_z);
            copy->x = pose.x + x; copy->y = pose.y + y; copy->z = pose.z + z;
            g_ptr_array_add(points, copy);
        }
    }
    {
        guint p = 1;
        while (p < points->len) {
            Pp8Point *prev = g_ptr_array_index(points, p - 1);
            Pp8Point *point = g_ptr_array_index(points, p);
            if (fabs(point->x - prev->x) + fabs(point->y - prev->y) + fabs(point->z - prev->z) < 1e-12) {
                g_ptr_array_remove_index(points, p);
            } else p++;
        }
    }
    sides = g_array_new(FALSE, FALSE, sizeof(Pp8Dir));
    pp8_camera(world, &cx, &cy, &cz, &tx, &ty, &tz, &ortho);
    for (index = 0; index + 1 < points->len; index++) {
        Pp8Point *a = g_ptr_array_index(points, index);
        Pp8Point *b = g_ptr_array_index(points, index + 1);
        double dx = b->x - a->x, dy = b->y - a->y, dz = b->z - a->z;
        double vx = ortho ? cx - tx : cx - (a->x + b->x) / 2.0;
        double vy = ortho ? cy - ty : cy - (a->y + b->y) / 2.0;
        double vz = ortho ? cz - tz : cz - (a->z + b->z) / 2.0;
        Pp8Dir side;
        double length;
        side.x = dy * vz - dz * vy;
        side.y = dz * vx - dx * vz;
        side.z = dx * vy - dy * vx;
        length = pp8_len(side.x, side.y, side.z);
        if (length < 1e-12) { side.x = 0.0; side.y = 0.0; side.z = 0.0; }
        else { side.x /= length; side.y /= length; side.z /= length; }
        g_array_append_val(sides, side);
    }
    out = g_string_new("[");
    for (index = 0; index < sides->len; index++) {
        Pp8Dir side = g_array_index(sides, Pp8Dir, index);
        Pp8Dir start_down, end_down;
        Pp8Point *a, *b;
        double sx, sy, sz, ex, ey, ez;
        double rx, ry, rz, x, y, z;
        if (side.x == 0.0 && side.y == 0.0 && side.z == 0.0) continue;
        {
            Pp8Dir other = index > 0 ? g_array_index(sides, Pp8Dir, index - 1) : side;
            Pp8Dir next = index + 1 < sides->len ? g_array_index(sides, Pp8Dir, index + 1) : side;
            double ux, uy, uz, len, dot, scale;
            if (other.x == 0.0 && other.y == 0.0 && other.z == 0.0) other = side;
            if (next.x == 0.0 && next.y == 0.0 && next.z == 0.0) next = side;
            ux = other.x + next.x; uy = other.y + next.y; uz = other.z + next.z;
            len = pp8_len(ux, uy, uz);
            if (len < 1e-12) {
                start_down.x = side.x * ribbon->ribbon_width;
                start_down.y = side.y * ribbon->ribbon_width;
                start_down.z = side.z * ribbon->ribbon_width;
            } else {
                ux /= len; uy /= len; uz /= len;
                dot = ux * side.x + uy * side.y + uz * side.z;
                scale = ribbon->ribbon_width / (dot > 0.25 ? dot : 0.25);
                start_down.x = ux * scale; start_down.y = uy * scale; start_down.z = uz * scale;
            }
        }
        {
            Pp8Dir other = side;
            Pp8Dir next = index + 1 < sides->len ? g_array_index(sides, Pp8Dir, index + 1) : side;
            double ux, uy, uz, len, dot, scale;
            if (next.x == 0.0 && next.y == 0.0 && next.z == 0.0) next = side;
            ux = other.x + next.x; uy = other.y + next.y; uz = other.z + next.z;
            len = pp8_len(ux, uy, uz);
            if (len < 1e-12) {
                end_down.x = side.x * ribbon->ribbon_width;
                end_down.y = side.y * ribbon->ribbon_width;
                end_down.z = side.z * ribbon->ribbon_width;
            } else {
                ux /= len; uy /= len; uz /= len;
                dot = ux * side.x + uy * side.y + uz * side.z;
                scale = ribbon->ribbon_width / (dot > 0.25 ? dot : 0.25);
                end_down.x = ux * scale; end_down.y = uy * scale; end_down.z = uz * scale;
            }
        }
        a = g_ptr_array_index(points, index);
        b = g_ptr_array_index(points, index + 1);
        x = a->x - start_down.x * 0.5; y = a->y - start_down.y * 0.5; z = a->z - start_down.z * 0.5;
        sx = b->x - end_down.x * 0.5; sy = b->y - end_down.y * 0.5; sz = b->z - end_down.z * 0.5;
        rx = sx - x; ry = sy - y; rz = sz - z;
        ex = end_down.x; ey = end_down.y; ez = end_down.z;
        if (out->len > 1) g_string_append_c(out, ',');
        g_string_append(out, "{\"id\":");
        {
            char *segment_id = g_strdup_printf("%s#%s%u", id, ribbon->type, index);
            append_json_string(out, segment_id);
            g_free(segment_id);
        }
        g_string_append(out, ",\"x\":"); append_json_number(out, x);
        g_string_append(out, ",\"y\":"); append_json_number(out, y);
        g_string_append(out, ",\"z\":"); append_json_number(out, z);
        g_string_append(out, ",\"right\":["); append_json_number(out, rx);
        g_string_append_c(out, ','); append_json_number(out, ry);
        g_string_append_c(out, ','); append_json_number(out, rz);
        g_string_append(out, "],\"down\":["); append_json_number(out, start_down.x);
        g_string_append_c(out, ','); append_json_number(out, start_down.y);
        g_string_append_c(out, ','); append_json_number(out, start_down.z);
        g_string_append(out, "],\"endDown\":["); append_json_number(out, ex);
        g_string_append_c(out, ','); append_json_number(out, ey);
        g_string_append_c(out, ','); append_json_number(out, ez);
        g_string_append(out, "],\"color\":");
        append_json_string(out, part->color != NULL ? part->color : "#ffffff");
        g_string_append(out, "}");
    }
    g_string_append_c(out, ']');
    g_array_free(sides, TRUE);
    g_ptr_array_free(points, TRUE);
    if (json != NULL) *json = g_string_free(out, FALSE);
    else g_string_free(out, TRUE);
    return NULL;
}

const char *graphics_world_emit_particles(GraphicsWorld *world, const char *id, double count)
{
    WorldNode *node;
    const char *error;
    guint part_index;
    int amount;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "emit", &node);
    if (error != NULL) return error;
    amount = count > 0.0 ? (int) floor(count) : 0;
    if (amount > 0) {
        for (part_index = 0; node->parts != NULL && part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            Pp8Part *emitter;
            GraphicsPose pose;
            int spawned;
            if (!part_is_type(part, "particles")) continue;
            emitter = pp8_part_ensure(part);
            pose = world_pose(world, node);
            for (spawned = 0; spawned < amount; spawned++) pp8_spawn(emitter, pose);
            return NULL;
        }
        return failf(world, "Graphics object '%s' has no particles.", id);
    }
    for (part_index = 0; node->parts != NULL && part_index < node->parts->len; part_index++) {
        if (part_is_type(g_ptr_array_index(node->parts, part_index), "particles")) return NULL;
    }
    return failf(world, "Graphics object '%s' has no particles.", id);
}

GPtrArray *graphics_world_ribbon_ids(GraphicsWorld *world)
{
    GPtrArray *ids = g_ptr_array_new_with_free_func(g_free);
    guint index;
    if (world == NULL) return ids;
    for (index = 0; index < world->order->len; index++) {
        const char *id = g_ptr_array_index(world->order, index);
        WorldNode *node = lookup_node(world, id);
        guint part_index;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            if (part->enabled && (part_is_type(part, "trail") || part_is_type(part, "line"))) {
                g_ptr_array_add(ids, g_strdup(id));
                break;
            }
        }
    }
    return ids;
}

#else
const char *graphics_world_trail_samples(GraphicsWorld *world, const char *id, char **json)
{
    (void) world;
    (void) id;
    if (json != NULL) *json = NULL;
    return "Effects are not in this build.";
}

const char *graphics_world_ribbon(GraphicsWorld *world, const char *id, char **json)
{
    (void) world;
    (void) id;
    if (json != NULL) *json = NULL;
    return "Effects are not in this build.";
}

const char *graphics_world_emit_particles(GraphicsWorld *world, const char *id, double count)
{
    (void) world;
    (void) id;
    (void) count;
    return "Effects are not in this build.";
}

GPtrArray *graphics_world_ribbon_ids(GraphicsWorld *world)
{
    (void) world;
    return g_ptr_array_new_with_free_func(g_free);
}
#endif

#if MARINO_CAP_GRAPHICS_TILEMAP
const char *graphics_world_define_nav(GraphicsWorld *world, const char *path, const char *json_text)
{
    Pp8World *data;
    JsonParser *parser;
    JsonNode *root;
    JsonObject *object;
    Pp8NavDoc *doc;
    JsonArray *polygons;
    guint index;
    if (world == NULL) return "Graphics is unavailable.";
    if (path == NULL || path[0] == '\0') return "Navmesh path must be a string.";
    parser = json_parser_new();
    if (json_text == NULL || !json_parser_load_from_data(parser, json_text, -1, NULL)) {
        g_object_unref(parser);
        return "Navmesh file is not valid JSON.";
    }
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return "a navmesh must be an object.";
    }
    object = json_node_get_object(root);
    doc = g_new0(Pp8NavDoc, 1);
    doc->cell = pp8_number(object, "cell", 0.0);
    doc->polygons = g_array_new(FALSE, FALSE, sizeof(Pp8NavPoly));
    polygons = json_object_has_member(object, "polygons") &&
        JSON_NODE_HOLDS_ARRAY(json_object_get_member(object, "polygons"))
        ? json_object_get_array_member(object, "polygons") : NULL;
    for (index = 0; polygons != NULL && index < json_array_get_length(polygons); index++) {
        JsonNode *node = json_array_get_element(polygons, index);
        JsonObject *poly;
        JsonObject *center;
        Pp8NavPoly stored;
        guint ni;
        if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) continue;
        poly = json_node_get_object(node);
        if (!json_object_has_member(poly, "center") ||
            !JSON_NODE_HOLDS_OBJECT(json_object_get_member(poly, "center"))) continue;
        center = json_object_get_object_member(poly, "center");
        stored.x = pp8_number(center, "x", 0.0);
        stored.y = pp8_number(center, "y", 0.0);
        stored.z = pp8_number(center, "z", 0.0);
        stored.blocked = pp8_flag(poly, "blocked", FALSE);
        stored.neighbors = g_array_new(FALSE, FALSE, sizeof(int));
        if (json_object_has_member(poly, "neighbors") &&
            JSON_NODE_HOLDS_ARRAY(json_object_get_member(poly, "neighbors"))) {
            JsonArray *list = json_object_get_array_member(poly, "neighbors");
            for (ni = 0; ni < json_array_get_length(list); ni++) {
                JsonNode *entry = json_array_get_element(list, ni);
                double value = 0.0;
                int neighbor;
                if (entry == NULL || !JSON_NODE_HOLDS_VALUE(entry)) continue;
                if (json_node_get_value_type(entry) != G_TYPE_INT64 &&
                    json_node_get_value_type(entry) != G_TYPE_DOUBLE) continue;
                value = json_node_get_double(entry);
                if (value != floor(value) || value < 0.0 ||
                    value >= (double) json_array_get_length(polygons)) {
                    guint pi;
                    for (pi = 0; pi < doc->polygons->len; pi++) {
                        Pp8NavPoly *old = &g_array_index(doc->polygons, Pp8NavPoly, pi);
                        g_array_free(old->neighbors, TRUE);
                    }
                    g_array_free(doc->polygons, TRUE);
                    g_free(doc);
                    g_object_unref(parser);
                    return "invalid neighbor.";
                }
                neighbor = (int) value;
                g_array_append_val(stored.neighbors, neighbor);
            }
        }
        g_array_append_val(doc->polygons, stored);
    }
    data = pp8_world(world);
    g_hash_table_insert(data->navs, g_strdup(path), doc);
    g_object_unref(parser);
    return NULL;
}

static double pp8_nav_distance(const Pp8NavPoly *poly, double x, double z)
{
    double dx = poly->x - x, dz = poly->z - z;
    return sqrt(dx * dx + dz * dz);
}

static int pp8_nav_nearest(const Pp8NavDoc *doc, double x, double z)
{
    int best = -1;
    double distance = HUGE_VAL;
    guint index;
    for (index = 0; index < doc->polygons->len; index++) {
        const Pp8NavPoly *poly = &g_array_index(doc->polygons, Pp8NavPoly, index);
        double candidate;
        if (poly->blocked) continue;
        candidate = pp8_nav_distance(poly, x, z);
        if (candidate < distance) { best = (int) index; distance = candidate; }
    }
    return distance <= doc->cell * 2.0 ? best : -1;
}

const char *graphics_world_nav_path(GraphicsWorld *world, const char *path, double fx, double fz,
                                    double tx, double tz, char **json)
{
    Pp8World *data;
    Pp8NavDoc *doc;
    int start, goal;
    guint count, index;
    double *costs;
    int *came;
    gboolean *seen;
    GArray *open;
    GString *out = NULL;
    if (json != NULL) *json = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    data = pp8_world(world);
    if (path != NULL && !g_hash_table_contains(data->navs, path)) {
        GError *gerror = NULL;
        char *text = marino_resource_read(path, NULL, &gerror);
        if (gerror != NULL) g_error_free(gerror);
        if (text != NULL) {
            graphics_world_define_nav(world, path, text);
            g_free(text);
        }
    }
    doc = g_hash_table_lookup(data->navs, path != NULL ? path : "");
    if (doc == NULL) { if (json != NULL) *json = g_strdup("null"); return NULL; }
    count = doc->polygons->len;
    start = pp8_nav_nearest(doc, fx, fz);
    goal = pp8_nav_nearest(doc, tx, tz);
    if (start < 0 || goal < 0) { if (json != NULL) *json = g_strdup("null"); return NULL; }
    costs = g_new(double, count);
    came = g_new(int, count);
    seen = g_new(gboolean, count);
    for (index = 0; index < count; index++) {
        costs[index] = HUGE_VAL;
        came[index] = -1;
        seen[index] = FALSE;
    }
    open = g_array_new(FALSE, FALSE, sizeof(int));
    {
        int first = start;
        g_array_append_val(open, first);
        costs[start] = 0.0;
    }
    while (open->len > 0) {
        guint best_pos = 0, i;
        double best_f = HUGE_VAL;
        int current;
        Pp8NavPoly *poly;
        for (i = 0; i < open->len; i++) {
            int candidate = g_array_index(open, int, i);
            double f = costs[candidate] + pp8_nav_distance(&g_array_index(doc->polygons, Pp8NavPoly, candidate),
                                                           g_array_index(doc->polygons, Pp8NavPoly, goal).x,
                                                           g_array_index(doc->polygons, Pp8NavPoly, goal).z);
            if (f < best_f) { best_f = f; best_pos = i; }
        }
        current = g_array_index(open, int, best_pos);
        g_array_remove_index(open, best_pos);
        if (seen[current]) continue;
        seen[current] = TRUE;
        if (current == goal) {
            GArray *route = g_array_new(FALSE, FALSE, sizeof(int));
            int walk = goal;
            while (walk >= 0) { int item = walk; g_array_append_val(route, item); walk = came[walk]; }
            out = g_string_new("[");
            for (i = 0; i < route->len; i++) {
                int p = g_array_index(route, int, route->len - 1 - i);
                Pp8NavPoly *poly_point = &g_array_index(doc->polygons, Pp8NavPoly, p);
                if (i > 0) g_string_append_c(out, ',');
                g_string_append(out, "{\"x\":"); append_json_number(out, poly_point->x);
                g_string_append(out, ",\"y\":"); append_json_number(out, poly_point->y);
                g_string_append(out, ",\"z\":"); append_json_number(out, poly_point->z);
                g_string_append_c(out, '}');
            }
            g_string_append_c(out, ']');
            g_array_free(route, TRUE);
            break;
        }
        poly = &g_array_index(doc->polygons, Pp8NavPoly, current);
        for (i = 0; i < poly->neighbors->len; i++) {
            int next = g_array_index(poly->neighbors, int, i);
            Pp8NavPoly *target = &g_array_index(doc->polygons, Pp8NavPoly, next);
            double next_cost;
            if (target->blocked || seen[next]) continue;
            next_cost = costs[current] + pp8_nav_distance(poly, target->x, target->z);
            if (next_cost >= costs[next] - 1e-9) continue;
            costs[next] = next_cost;
            came[next] = current;
            g_array_append_val(open, next);
        }
    }
    if (out == NULL) out = g_string_new("null");
    g_array_free(open, TRUE);
    g_free(costs); g_free(came); g_free(seen);
    if (json != NULL) *json = g_string_free(out, FALSE);
    else g_string_free(out, TRUE);
    return NULL;
}

void graphics_world_nav_block(GraphicsWorld *world, const char *path, double x, double z, double radius)
{
    Pp8World *data;
    Pp8NavDoc *doc;
    guint index;
    if (world == NULL) return;
    data = pp8_world(world);
    if (path != NULL && !g_hash_table_contains(data->navs, path)) {
        GError *gerror = NULL;
        char *text = marino_resource_read(path, NULL, &gerror);
        if (gerror != NULL) g_error_free(gerror);
        if (text != NULL) {
            graphics_world_define_nav(world, path, text);
            g_free(text);
        }
    }
    doc = g_hash_table_lookup(data->navs, path != NULL ? path : "");
    if (doc == NULL) return;
    for (index = 0; index < doc->polygons->len; index++) {
        Pp8NavPoly *poly = &g_array_index(doc->polygons, Pp8NavPoly, index);
        if (pp8_nav_distance(poly, x, z) <= radius) poly->blocked = TRUE;
    }
}

void graphics_world_nav_clear(GraphicsWorld *world, const char *path)
{
    Pp8World *data;
    Pp8NavDoc *doc;
    guint index;
    if (world == NULL) return;
    data = pp8_world(world);
    if (path != NULL && !g_hash_table_contains(data->navs, path)) {
        GError *gerror = NULL;
        char *text = marino_resource_read(path, NULL, &gerror);
        if (gerror != NULL) g_error_free(gerror);
        if (text != NULL) {
            graphics_world_define_nav(world, path, text);
            g_free(text);
        }
    }
    doc = g_hash_table_lookup(data->navs, path != NULL ? path : "");
    if (doc == NULL) return;
    for (index = 0; index < doc->polygons->len; index++) {
        Pp8NavPoly *poly = &g_array_index(doc->polygons, Pp8NavPoly, index);
        poly->blocked = FALSE;
    }
}

static Pp8Tileset *pp8_tileset(GraphicsWorld *world, const char *path)
{
    Pp8World *data = pp8_world(world);
    if (data == NULL || path == NULL) return NULL;
    return g_hash_table_lookup(data->tilesets, path);
}

const char *graphics_world_define_tileset(GraphicsWorld *world, const char *path, const char *json_text)
{
    JsonParser *parser;
    JsonNode *root;
    JsonObject *object;
    Pp8Tileset *tileset;
    JsonArray *tiles;
    guint index;
    if (world == NULL) return "Graphics is unavailable.";
    if (path == NULL || path[0] == '\0') return "Tileset path must be a string.";
    parser = json_parser_new();
    if (json_text == NULL || !json_parser_load_from_data(parser, json_text, -1, NULL)) {
        g_object_unref(parser);
        return "Tileset file is not valid JSON.";
    }
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return "a tileset must be an object.";
    }
    object = json_node_get_object(root);
    tileset = g_new0(Pp8Tileset, 1);
    tileset->atlas = g_strdup(pp8_text(object, "atlas", ""));
    tileset->solids = g_array_new(FALSE, TRUE, sizeof(double));
    tiles = json_object_has_member(object, "tiles") &&
        JSON_NODE_HOLDS_ARRAY(json_object_get_member(object, "tiles"))
        ? json_object_get_array_member(object, "tiles") : NULL;
    for (index = 0; tiles != NULL && index < json_array_get_length(tiles); index++) {
        JsonNode *entry = json_array_get_element(tiles, index);
        JsonObject *tile;
        double id;
        if (entry == NULL || !JSON_NODE_HOLDS_OBJECT(entry)) continue;
        tile = json_node_get_object(entry);
        id = pp8_number(tile, "id", 0.0);
        if (id != 0.0 && pp8_flag(tile, "solid", FALSE)) {
            g_array_append_val(tileset->solids, id);
        }
    }
    g_hash_table_replace(pp8_world(world)->tilesets, g_strdup(path), tileset);
    g_object_unref(parser);
    return NULL;
}

static const char *pp8_tilemap_part(GraphicsWorld *world, const char *id, const char *label,
                                    WorldNode **node_out, GraphicsPart **part_out)
{
    WorldNode *node;
    const char *error;
    guint index;
    *node_out = NULL;
    *part_out = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, label, &node);
    if (error != NULL) return error;
    for (index = 0; node->parts != NULL && index < node->parts->len; index++) {
        GraphicsPart *part = g_ptr_array_index(node->parts, index);
        if (part_is_type(part, "tilemap")) {
            *node_out = node;
            *part_out = part;
            return NULL;
        }
    }
    return failf(world, "Graphics object '%s' has no tilemap.", id);
}

static gboolean pp8_tile_index(GraphicsWorld *world, Pp8Part *map, double column, double row, int *index)
{
    if (!isfinite(column) || !isfinite(row) || column != floor(column) || row != floor(row) ||
        column < 0.0 || row < 0.0 || column >= map->tile_columns || row >= map->tile_rows) {
        failf(world, "Tile coordinate is outside the map.");
        return FALSE;
    }
    *index = (int) row * map->tile_columns + (int) column;
    return TRUE;
}

const char *graphics_world_tile(GraphicsWorld *world, const char *id, double column, double row, double *out)
{
    WorldNode *node;
    GraphicsPart *part;
    Pp8Part *map;
    int index;
    const char *error = pp8_tilemap_part(world, id, "tile", &node, &part);
    if (out != NULL) *out = 0.0;
    if (error != NULL) return error;
    map = pp8_part_ensure(part);
    pp8_tile_load_data(world, part, map);
    if (!pp8_tile_index(world, map, column, row, &index)) return NULL;
    if (out != NULL && index < (int) map->tile_data->len) *out = g_array_index(map->tile_data, double, index);
    return NULL;
}

const char *graphics_world_set_tile(GraphicsWorld *world, const char *id, double column, double row, double tile)
{
    WorldNode *node;
    GraphicsPart *part;
    Pp8Part *map;
    int index;
    const char *error = pp8_tilemap_part(world, id, "setTile", &node, &part);
    if (error != NULL) return error;
    map = pp8_part_ensure(part);
    pp8_tile_load_data(world, part, map);
    if (!pp8_tile_index(world, map, column, row, &index)) return NULL;
    if (!isfinite(tile)) return failf(world, "tile must be a finite number.");
    if (tile != floor(tile)) return failf(world, "tile must be an integer.");
    while ((int) map->tile_data->len <= index) {
        double zero = 0.0;
        g_array_append_val(map->tile_data, zero);
    }
    g_array_index(map->tile_data, double, index) = tile;
    return NULL;
}

static gboolean pp8_tile_solid(GraphicsWorld *world, Pp8Part *map, int column, int row)
{
    Pp8Tileset *tileset = pp8_tileset(world, map->tile_set);
    int index = row * map->tile_columns + column;
    double tile = index < (int) map->tile_data->len ? g_array_index(map->tile_data, double, index) : 0.0;
    guint i;
    if (tileset == NULL || tile == 0.0) return FALSE;
    for (i = 0; i < tileset->solids->len; i++) {
        if (g_array_index(tileset->solids, double, i) == tile) return TRUE;
    }
    return FALSE;
}

const char *graphics_world_tile_path(GraphicsWorld *world, const char *id, double from_column, double from_row,
                                     double to_column, double to_row, char **json)
{
    WorldNode *node;
    GraphicsPart *part;
    Pp8Part *map;
    const char *error;
    int fc, fr, tc, tr, columns, count, index;
    typedef struct { int c, r; double g; double f; int parent; gboolean closed; } Node;
    GArray *open = NULL;
    int dirs[8][3] = {{1,0,1},{-1,0,1},{0,1,1},{0,-1,1},{1,1,0},{-1,1,0},{1,-1,0},{-1,-1,0}};
    if (json != NULL) *json = NULL;
    error = pp8_tilemap_part(world, id, "path", &node, &part);
    if (error != NULL) return error;
    map = pp8_part_ensure(part);
    pp8_tile_load_data(world, part, map);
    columns = map->tile_columns;
    count = map->tile_columns * map->tile_rows;
    if (!isfinite(from_column) || !isfinite(from_row) || !isfinite(to_column) || !isfinite(to_row) ||
        from_column != floor(from_column) || from_row != floor(from_row) ||
        to_column != floor(to_column) || to_row != floor(to_row) ||
        from_column < 0 || from_row < 0 || to_column < 0 || to_row < 0 ||
        from_column >= columns || to_column >= columns ||
        from_row >= map->tile_rows || to_row >= map->tile_rows) {
        if (json != NULL) *json = g_strdup("null");
        return NULL;
    }
    fc = (int) from_column; fr = (int) from_row; tc = (int) to_column; tr = (int) to_row;
    if (pp8_tile_solid(world, map, fc, fr) || pp8_tile_solid(world, map, tc, tr)) {
        if (json != NULL) *json = g_strdup("null");
        return NULL;
    }
    {
        Node *nodes = g_new0(Node, count);
        int i, expanded = 0, goal = tr * columns + tc, start = fr * columns + fc;
        GString *out;
        for (i = 0; i < count; i++) {
            nodes[i].c = i % columns; nodes[i].r = i / columns;
            nodes[i].g = G_MAXDOUBLE; nodes[i].f = G_MAXDOUBLE; nodes[i].parent = -1;
        }
        nodes[start].g = 0.0; nodes[start].f = 0.0;
        for (i = 0; i < count; i++) {
            int best = -1, d;
            Node *cur;
            for (d = 0; d < count; d++) {
                if (nodes[d].closed || nodes[d].g == G_MAXDOUBLE) continue;
                if (best < 0 || nodes[d].f < nodes[best].f || nodes[d].f == nodes[best].f && d < best) best = d;
            }
            if (best < 0) break;
            cur = &nodes[best];
            if (best == goal || expanded >= count) {
                GString *reverse = g_string_new("[");
                int walk = best, first = 1;
                int *stack = g_new(int, count);
                int top = 0;
                while (walk >= 0 && top < count) { stack[top++] = walk; walk = nodes[walk].parent; }
                out = g_string_new("[");
                while (top > 0) {
                    int cell = stack[--top];
                    if (!first) g_string_append_c(out, ',');
                    first = 0;
                    g_string_append_printf(out, "{\"column\":%d,\"row\":%d}", cell % columns, cell / columns);
                }
                g_string_append_c(out, ']');
                g_string_free(reverse, TRUE);
                g_free(stack);
                if (json != NULL) *json = g_string_free(out, FALSE); else g_string_free(out, TRUE);
                g_free(nodes);
                return NULL;
            }
            cur->closed = TRUE;
            expanded++;
            for (d = 0; d < 8; d++) {
                int nc = cur->c + dirs[d][0], nr = cur->r + dirs[d][1], ni;
                double step = (dirs[d][0] != 0 && dirs[d][1] != 0) ? 1.414 : 1.0;
                double cost;
                Node *next;
                if (nc < 0 || nr < 0 || nc >= columns || nr >= map->tile_rows) continue;
                if (pp8_tile_solid(world, map, nc, nr)) continue;
                if (dirs[d][0] != 0 && dirs[d][1] != 0 &&
                    (pp8_tile_solid(world, map, cur->c + dirs[d][0], cur->r) ||
                     pp8_tile_solid(world, map, cur->c, cur->r + dirs[d][1]))) continue;
                ni = nr * columns + nc;
                cost = cur->g + step;
                next = &nodes[ni];
                if (cost >= next->g - 1e-9) continue;
                next->g = cost;
                { double dc = tc - nc, dr = tr - nr; next->f = cost + sqrt(dc * dc + dr * dr); }
                next->parent = best;
            }
        }
        g_free(nodes);
    }
    if (json != NULL) *json = g_strdup("null");
    return NULL;
}

#else
const char *graphics_world_define_nav(GraphicsWorld *world, const char *path, const char *json_text)
{
    (void) world;
    (void) path;
    (void) json_text;
    return "Tilemaps are not in this build.";
}

const char *graphics_world_nav_path(GraphicsWorld *world, const char *path, double fx, double fz,
                                    double tx, double tz, char **json)
{
    (void) world;
    (void) path;
    (void) fx;
    (void) fz;
    (void) tx;
    (void) tz;
    if (json != NULL) *json = g_strdup("null");
    return "Tilemaps are not in this build.";
}

void graphics_world_nav_block(GraphicsWorld *world, const char *path, double x, double z, double radius)
{
    (void) world;
    (void) path;
    (void) x;
    (void) z;
    (void) radius;
}

void graphics_world_nav_clear(GraphicsWorld *world, const char *path)
{
    (void) world;
    (void) path;
}

const char *graphics_world_define_tileset(GraphicsWorld *world, const char *path, const char *json_text)
{
    (void) world;
    (void) path;
    (void) json_text;
    return "Tilemaps are not in this build.";
}

const char *graphics_world_tile(GraphicsWorld *world, const char *id, double column, double row, double *out)
{
    (void) world;
    (void) id;
    (void) column;
    (void) row;
    if (out != NULL) *out = 0.0;
    return "Tilemaps are not in this build.";
}

const char *graphics_world_set_tile(GraphicsWorld *world, const char *id, double column, double row, double tile)
{
    (void) world;
    (void) id;
    (void) column;
    (void) row;
    (void) tile;
    return "Tilemaps are not in this build.";
}

const char *graphics_world_tile_path(GraphicsWorld *world, const char *id, double fc, double fr,
                                    double tc, double tr, char **json)
{
    (void) world;
    (void) id;
    (void) fc;
    (void) fr;
    (void) tc;
    (void) tr;
    if (json != NULL) *json = g_strdup("null");
    return "Tilemaps are not in this build.";
}
#endif
