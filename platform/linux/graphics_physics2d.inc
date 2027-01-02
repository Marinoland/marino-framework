/* 2D rigid-body physics, joints, queries, and character movement.
 * Included at the bottom of graphics_world.c so it shares node/part helpers
 * with both marino-linux and world-fixture. */

typedef struct {
    char *a;
    char *b;
    gboolean trigger;
} ContactKey2d;

static void contact_key2d_free(gpointer data)
{
    ContactKey2d *key = data;
    if (key == NULL) return;
    g_free(key->a);
    g_free(key->b);
    g_free(key);
}

static const char *fill_physics_shapes2d(GraphicsWorld *world, WorldNode *node)
{
    GraphicsPart *body;
    GraphicsPart *box;
    GraphicsPart *circle;
    GraphicsPart *sprite;
    double value;
    if (node == NULL) return NULL;
    {
        GraphicsPart *body3 = find_part_by_type(node, "body3d", FALSE);
        GraphicsPart *mesh3 = find_part_by_type(node, "mesh3d", FALSE);
        body = find_part_by_type(node, "body2d", FALSE);
        if (body != NULL && body3 != NULL) {
            return failf(world, "Node '%s' has both body2d and body3d.", node->id);
        }
        if (mesh3 != NULL &&
            (body3 == NULL || !g_str_equal(record_string(body3, "motion", "dynamic"), "static"))) {
            return failf(world, "mesh3d requires a static body.");
        }
    }
    body = find_part_by_type(node, "body2d", FALSE);
    if (body == NULL) return NULL;
    box = find_part_by_type(node, "box2d", FALSE);
    circle = find_part_by_type(node, "circle2d", FALSE);
    if (box == NULL && circle == NULL) {
        return failf(world, "body2d '%s' requires a box2d or circle2d.", node->id);
    }
    sprite = find_part_by_type(node, "sprite", FALSE);
    if (box != NULL) {
        if (box->record == NULL) box->record = json_object_new();
        if (!record_double(box, "width", &value)) {
            json_object_set_double_member((JsonObject *) box->record, "width",
                                          sprite != NULL ? sprite->width : 1.0);
        }
        if (!record_double(box, "height", &value)) {
            json_object_set_double_member((JsonObject *) box->record, "height",
                                          sprite != NULL ? sprite->height : 1.0);
        }
    }
    if (circle != NULL) {
        if (circle->record == NULL) circle->record = json_object_new();
        if (!record_double(circle, "radius", &value)) {
            double r = 0.5;
            if (sprite != NULL) {
                r = (sprite->width > sprite->height ? sprite->width : sprite->height) * 0.5;
            }
            json_object_set_double_member((JsonObject *) circle->record, "radius", r);
        }
    }
    return NULL;
}

typedef struct {
    WorldNode *node;
    GraphicsPart *body_part;
    const char *id;
    const char *motion;
    int layer;
    gboolean circle;
    gboolean trigger;
    gboolean freeze_rotation;
    double x, y, rotation;
    double vx, vy, av;
    double mass, gravity_scale;
    double radius, width, height;
    double friction, bounce;
} Body2d;

typedef struct {
    Body2d *a;
    Body2d *b;
    double nx, ny, overlap, px, py;
    gboolean trigger;
    double friction, bounce;
} Contact2d;

typedef struct {
    const char *id;
    const char *other;
    gboolean hinge;
    double min_dist, max_dist;
    double anchor_x, anchor_y;
    gboolean has_limits;
    double lower, upper;
} Joint2d;

static double inv_mass2d(const Body2d *body)
{
    if (!g_str_equal(body->motion, "dynamic")) return 0.0;
    return body->mass > 0.0 ? 1.0 / body->mass : 0.0;
}

static double inertia2d(const Body2d *body)
{
    if (!g_str_equal(body->motion, "dynamic") || body->freeze_rotation) return 0.0;
    if (body->circle) return body->mass * body->radius * body->radius * 0.5;
    return body->mass * (body->width * body->width + body->height * body->height) / 12.0;
}

static gboolean layers_collide2d(const GraphicsWorld *world, int left, int right)
{
    if (!world->has_physics_matrix) return TRUE;
    if (left < 0 || left >= 32 || right < 0 || right >= 32) return FALSE;
    return world->physics_matrix[left][right] == '1' &&
        world->physics_matrix[right][left] == '1';
}

static gboolean layer_visible2d(guint32 mask, int layer)
{
    if (layer < 0 || layer >= 32) return FALSE;
    return (mask & (1u << (unsigned) layer)) != 0u;
}

static int body2d_compare_id(const void *left_data, const void *right_data, gpointer user)
{
    const Body2d *left = *(const Body2d *const *) left_data;
    const Body2d *right = *(const Body2d *const *) right_data;
    (void) user;
    return strcmp(left->id, right->id);
}

static gboolean circle_circle2d(const Body2d *a, const Body2d *b,
                                double *nx, double *ny, double *overlap,
                                double *px, double *py)
{
    double dx = b->x - a->x;
    double dy = b->y - a->y;
    double distance = hypot(dx, dy);
    double limit = a->radius + b->radius;
    if (distance >= limit) return FALSE;
    if (distance < 1e-8) {
        *nx = 1.0;
        *ny = 0.0;
        *overlap = limit;
        *px = a->x + a->radius;
        *py = a->y;
        return TRUE;
    }
    *nx = dx / distance;
    *ny = dy / distance;
    *overlap = limit - distance;
    *px = a->x + (*nx) * a->radius;
    *py = a->y + (*ny) * a->radius;
    return TRUE;
}

static gboolean circle_box2d(const Body2d *circle, const Body2d *box,
                             double *nx, double *ny, double *overlap,
                             double *px, double *py)
{
    double hw = box->width * 0.5;
    double hh = box->height * 0.5;
    double min_x = box->x - hw;
    double max_x = box->x + hw;
    double min_y = box->y - hh;
    double max_y = box->y + hh;
    double cx = circle->x < min_x ? min_x : (circle->x > max_x ? max_x : circle->x);
    double cy = circle->y < min_y ? min_y : (circle->y > max_y ? max_y : circle->y);
    double dx = circle->x - cx;
    double dy = circle->y - cy;
    gboolean inside = circle->x > min_x && circle->x < max_x &&
        circle->y > min_y && circle->y < max_y;
    if (!inside) {
        double distance = hypot(dx, dy);
        if (distance >= circle->radius) return FALSE;
        if (distance < 1e-8) {
            *nx = 0.0;
            *ny = 1.0;
            *overlap = circle->radius;
            *px = cx;
            *py = cy;
            return TRUE;
        }
        *nx = dx / distance;
        *ny = dy / distance;
        *overlap = circle->radius - distance;
        *px = cx;
        *py = cy;
        return TRUE;
    }
    {
        double left = circle->x - min_x;
        double right = max_x - circle->x;
        double bottom = circle->y - min_y;
        double top = max_y - circle->y;
        double min = left;
        if (right < min) min = right;
        if (bottom < min) min = bottom;
        if (top < min) min = top;
        if (min == left) {
            *nx = -1.0; *ny = 0.0; *px = min_x; *py = circle->y;
        } else if (min == right) {
            *nx = 1.0; *ny = 0.0; *px = max_x; *py = circle->y;
        } else if (min == bottom) {
            *nx = 0.0; *ny = -1.0; *px = circle->x; *py = min_y;
        } else {
            *nx = 0.0; *ny = 1.0; *px = circle->x; *py = max_y;
        }
        *overlap = circle->radius + min;
        return TRUE;
    }
}

static gboolean box_box2d(const Body2d *a, const Body2d *b,
                          double *nx, double *ny, double *overlap,
                          double *px, double *py)
{
    double ahw = a->width * 0.5, ahh = a->height * 0.5;
    double bhw = b->width * 0.5, bhh = b->height * 0.5;
    double dx = b->x - a->x;
    double dy = b->y - a->y;
    double ox = ahw + bhw - fabs(dx);
    double oy = ahh + bhh - fabs(dy);
    double min_x, max_x, min_y, max_y;
    if (ox <= 0.0 || oy <= 0.0) return FALSE;
    if (ox < oy) {
        *overlap = ox;
        *nx = dx >= 0.0 ? 1.0 : -1.0;
        *ny = 0.0;
    } else {
        *overlap = oy;
        *nx = 0.0;
        *ny = dy >= 0.0 ? 1.0 : -1.0;
    }
    min_x = (a->x - ahw > b->x - bhw) ? a->x - ahw : b->x - bhw;
    max_x = (a->x + ahw < b->x + bhw) ? a->x + ahw : b->x + bhw;
    min_y = (a->y - ahh > b->y - bhh) ? a->y - ahh : b->y - bhh;
    max_y = (a->y + ahh < b->y + bhh) ? a->y + ahh : b->y + bhh;
    *px = (min_x + max_x) * 0.5;
    *py = (min_y + max_y) * 0.5;
    return TRUE;
}

static gboolean contact_of2d(const Body2d *a, const Body2d *b,
                             double *nx, double *ny, double *overlap,
                             double *px, double *py)
{
    if (a->circle && b->circle) return circle_circle2d(a, b, nx, ny, overlap, px, py);
    if (a->circle && !b->circle) {
        if (!circle_box2d(a, b, nx, ny, overlap, px, py)) return FALSE;
        *nx = -(*nx);
        *ny = -(*ny);
        return TRUE;
    }
    if (!a->circle && b->circle) return circle_box2d(b, a, nx, ny, overlap, px, py);
    return box_box2d(a, b, nx, ny, overlap, px, py);
}

static Pp8Part *pp8_part_ensure(GraphicsPart *part);
#if MARINO_CAP_GRAPHICS_TILEMAP
static void pp8_tile_load_data(GraphicsWorld *world, GraphicsPart *part, Pp8Part *map);
static gboolean pp8_tile_solid(GraphicsWorld *world, Pp8Part *map, int column, int row);
#endif

static GArray *collect_bodies2d(GraphicsWorld *world)
{
    GArray *bodies = g_array_new(FALSE, TRUE, sizeof(Body2d));
    guint index;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        GraphicsPart *body;
        GraphicsPart *box;
        GraphicsPart *circle;
        GraphicsPart *material;
        GraphicsPart *character;
        GraphicsPose pose;
        Body2d item;
        double val;
        if (node == NULL || node->removing || !node_active(world, node)) continue;
        body = find_part_by_type(node, "body2d", TRUE);
        if (body == NULL) continue;
        box = find_part_by_type(node, "box2d", TRUE);
        circle = find_part_by_type(node, "circle2d", TRUE);
        if (box == NULL && circle == NULL) continue;
        material = find_part_by_type(node, "material2d", TRUE);
        character = find_part_by_type(node, "character2d", TRUE);
        pose = world_pose(world, node);
        memset(&item, 0, sizeof item);
        item.node = node;
        item.body_part = body;
        item.id = node->id;
        item.motion = character != NULL ? "kinematic" : record_string(body, "motion", "dynamic");
        item.layer = node->layer;
        item.circle = circle != NULL;
        item.trigger = (circle != NULL && record_bool(circle, "trigger", FALSE)) ||
            (box != NULL && record_bool(box, "trigger", FALSE));
        item.freeze_rotation = record_bool(body, "freezeRotation", FALSE);
        item.x = pose.x;
        item.y = pose.y;
        item.rotation = node->pose.rotation;
        item.vx = body->physics_vx;
        item.vy = body->physics_vy;
        item.av = body->physics_angular_velocity;
        item.mass = 1.0;
        if (record_double(body, "mass", &val) && val > 0.0) item.mass = val;
        item.gravity_scale = 1.0;
        if (record_double(body, "gravityScale", &val)) item.gravity_scale = val;
        item.radius = 0.5;
        if (circle != NULL && record_double(circle, "radius", &val)) item.radius = val;
        item.width = 1.0;
        item.height = 1.0;
        if (box != NULL) {
            if (record_double(box, "width", &val)) item.width = val;
            if (record_double(box, "height", &val)) item.height = val;
        }
        item.friction = 0.2;
        item.bounce = 0.0;
        if (material != NULL) {
            if (record_double(material, "friction", &val)) item.friction = val;
            if (record_double(material, "bounce", &val)) item.bounce = val;
        }
        g_array_append_val(bodies, item);
    }
#if MARINO_CAP_GRAPHICS_TILEMAP
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        GraphicsPose pose;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            Pp8Part *map;
            int row, column;
            if (!part->enabled || !part_is_type(part, "tilemap")) continue;
            map = pp8_part_ensure(part);
            pp8_tile_load_data(world, part, map);
            if (!map->tile_collision) continue;
            pose = world_pose(world, node);
            for (row = 0; row < map->tile_rows; row++) {
                int start = -1;
                for (column = 0; column <= map->tile_columns; column++) {
                    gboolean blocked = column < map->tile_columns && pp8_tile_solid(world, map, column, row);
                    if (blocked && start < 0) start = column;
                    if (!blocked && start >= 0) {
                        int span = column - start;
                        Body2d box;
                        memset(&box, 0, sizeof box);
                        box.node = node;
                        box.body_part = part;
                        box.id = g_strdup_printf("~tile:%s:%d:%d", node->id, row, start);
                        box.motion = "static";
                        box.layer = 0;
                        box.circle = FALSE;
                        box.trigger = FALSE;
                        box.freeze_rotation = TRUE;
                        box.x = pose.x + (start + span / 2.0) * map->tile_cell;
                        box.y = pose.y + (row + 0.5) * map->tile_cell;
                        box.width = span * map->tile_cell;
                        box.height = map->tile_cell;
                        box.friction = 0.2;
                        g_array_append_val(bodies, box);
                        start = -1;
                    }
                }
            }
        }
    }
#endif
    return bodies;
}

static const char *collect_joints2d(GraphicsWorld *world, GArray **out)
{
    GArray *joints = g_array_new(FALSE, TRUE, sizeof(Joint2d));
    guint index;
    *out = NULL;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            const char *type;
            const char *other;
            WorldNode *target;
            Joint2d joint;
            double val;
            if (!part->enabled) continue;
            type = part_type_name(part);
            if (type == NULL || (!g_str_equal(type, "distance2d") && !g_str_equal(type, "hinge2d"))) {
                continue;
            }
            other = record_string(part, "other", "");
            target = other[0] != '\0' ? lookup_node(world, other) : NULL;
            if (target == NULL || target->removing) {
                g_array_free(joints, TRUE);
                return failf(world, "Joint '%s' is missing '%s'.", node->id, other);
            }
            memset(&joint, 0, sizeof joint);
            joint.id = node->id;
            joint.other = other;
            joint.hinge = g_str_equal(type, "hinge2d");
            joint.min_dist = 0.0;
            joint.max_dist = 1.0;
            if (record_double(part, "min", &val)) joint.min_dist = val;
            if (record_double(part, "max", &val)) joint.max_dist = val;
            if (record_double(part, "anchorX", &val)) joint.anchor_x = val;
            if (record_double(part, "anchorY", &val)) joint.anchor_y = val;
            if (record_double(part, "lower", &val) && record_double(part, "upper", &joint.upper)) {
                joint.has_limits = TRUE;
                joint.lower = val;
            }
            g_array_append_val(joints, joint);
        }
    }
    *out = joints;
    return NULL;
}

static Body2d *find_body2d(GArray *bodies, const char *id)
{
    guint index;
    for (index = 0; index < bodies->len; index++) {
        Body2d *body = &g_array_index(bodies, Body2d, index);
        if (g_str_equal(body->id, id)) return body;
    }
    return NULL;
}

static GArray *pair_contacts2d(const GraphicsWorld *world, GArray *bodies)
{
    GArray *contacts = g_array_new(FALSE, TRUE, sizeof(Contact2d));
    GPtrArray *ordered = g_ptr_array_sized_new(bodies->len);
    guint i, j;
    for (i = 0; i < bodies->len; i++) {
        g_ptr_array_add(ordered, &g_array_index(bodies, Body2d, i));
    }
    if (ordered->len > 1) {
        g_sort_array(ordered->pdata, (gssize) ordered->len, sizeof(gpointer), body2d_compare_id, NULL);
    }
    for (i = 0; i < ordered->len; i++) {
        Body2d *a = g_ptr_array_index(ordered, i);
        for (j = i + 1; j < ordered->len; j++) {
            Body2d *b = g_ptr_array_index(ordered, j);
            double nx = 0.0, ny = 0.0, overlap = 0.0, px = 0.0, py = 0.0;
            Contact2d contact;
            if (!layers_collide2d(world, a->layer, b->layer)) continue;
            if (!g_str_equal(a->motion, "dynamic") && !g_str_equal(b->motion, "dynamic") &&
                !a->trigger && !b->trigger) continue;
            if (!contact_of2d(a, b, &nx, &ny, &overlap, &px, &py)) continue;
            contact.a = a;
            contact.b = b;
            contact.nx = nx;
            contact.ny = ny;
            contact.overlap = overlap;
            contact.px = px;
            contact.py = py;
            contact.trigger = a->trigger || b->trigger;
            contact.friction = (a->friction + b->friction) * 0.5;
            contact.bounce = a->bounce > b->bounce ? a->bounce : b->bounce;
            g_array_append_val(contacts, contact);
        }
    }
    g_ptr_array_free(ordered, TRUE);
    return contacts;
}

static void apply_impulse2d(Body2d *body, double jx, double jy, double px, double py)
{
    double inv = inv_mass2d(body);
    double inertia;
    if (inv == 0.0) return;
    body->vx += jx * inv;
    body->vy += jy * inv;
    inertia = inertia2d(body);
    if (inertia > 0.0) {
        double rx = px - body->x;
        double ry = py - body->y;
        body->av += (rx * jy - ry * jx) / inertia;
    }
}

static void damp_joint2d(GArray *bodies, const Joint2d *joint)
{
    Body2d *a, *b;
    double dx, dy, distance, nx, ny, closing, inv_a, inv_b, total, impulse;
    gboolean stretched, crushed;
    if (joint->hinge) return;
    a = find_body2d(bodies, joint->id);
    b = find_body2d(bodies, joint->other);
    if (a == NULL || b == NULL) return;
    dx = b->x - a->x;
    dy = b->y - a->y;
    distance = hypot(dx, dy);
    if (!(distance > 1e-8)) return;
    nx = dx / distance;
    ny = dy / distance;
    closing = (b->vx - a->vx) * nx + (b->vy - a->vy) * ny;
    stretched = distance > joint->max_dist - 1e-4 && closing > 0.0;
    crushed = distance < joint->min_dist + 1e-4 && closing < 0.0;
    if (!stretched && !crushed) return;
    inv_a = inv_mass2d(a);
    inv_b = inv_mass2d(b);
    total = inv_a + inv_b;
    if (total == 0.0) return;
    impulse = closing / total;
    a->vx += nx * impulse * inv_a;
    a->vy += ny * impulse * inv_a;
    b->vx -= nx * impulse * inv_b;
    b->vy -= ny * impulse * inv_b;
}

static void correct_joint2d(GArray *bodies, const Joint2d *joint)
{
    Body2d *a = find_body2d(bodies, joint->id);
    Body2d *b = find_body2d(bodies, joint->other);
    double inv_a, inv_b, total;
    if (a == NULL || b == NULL) return;
    inv_a = inv_mass2d(a);
    inv_b = inv_mass2d(b);
    total = inv_a + inv_b;
    if (total == 0.0) return;
    if (!joint->hinge) {
        double dx = b->x - a->x;
        double dy = b->y - a->y;
        double distance = hypot(dx, dy);
        double error = 0.0;
        double nx, ny, share;
        if (!(distance > 1e-8)) return;
        if (distance > joint->max_dist) error = distance - joint->max_dist;
        else if (distance < joint->min_dist) error = distance - joint->min_dist;
        if (fabs(error) <= 1e-8) return;
        nx = dx / distance;
        ny = dy / distance;
        share = error / total;
        a->x += nx * share * inv_a;
        a->y += ny * share * inv_a;
        b->x -= nx * share * inv_b;
        b->y -= ny * share * inv_b;
        return;
    }
    {
        double angle = a->rotation * G_PI / 180.0;
        double ax = a->x + joint->anchor_x * cos(angle) - joint->anchor_y * sin(angle);
        double ay = a->y + joint->anchor_x * sin(angle) + joint->anchor_y * cos(angle);
        double dx = b->x - ax;
        double dy = b->y - ay;
        a->x += dx * (inv_a / total);
        a->y += dy * (inv_a / total);
        b->x -= dx * (inv_b / total);
        b->y -= dy * (inv_b / total);
    }
    if (!joint->has_limits) return;
    {
        double relative = b->rotation - a->rotation;
        double fix = 0.0;
        double ia, ib, inv_i, share;
        while (relative > 180.0) relative -= 360.0;
        while (relative < -180.0) relative += 360.0;
        if (relative < joint->lower) fix = joint->lower - relative;
        else if (relative > joint->upper) fix = joint->upper - relative;
        if (fix == 0.0) return;
        ia = inertia2d(a);
        ib = inertia2d(b);
        inv_i = (ia > 0.0 ? 1.0 / ia : 0.0) + (ib > 0.0 ? 1.0 / ib : 0.0);
        if (!(inv_i > 0.0)) return;
        share = (fix * G_PI / 180.0) / inv_i;
        if (ia > 0.0) a->rotation -= (share / ia) * 180.0 / G_PI;
        if (ib > 0.0) b->rotation += (share / ib) * 180.0 / G_PI;
    }
}

static gboolean sweep_one2d(double x, double y, double dir_x, double dir_y, double radius,
                            const Body2d *obstacle, double *dist_out, double *nx_out, double *ny_out)
{
    if (obstacle->circle) {
        double fx = obstacle->x - x;
        double fy = obstacle->y - y;
        double limit = radius + obstacle->radius;
        double a = dir_x * dir_x + dir_y * dir_y;
        double b = -2.0 * (fx * dir_x + fy * dir_y);
        double c = fx * fx + fy * fy - limit * limit;
        double disc = b * b - 4.0 * a * c;
        double root, t0, t1, t;
        if (disc < 0.0 || a == 0.0) return FALSE;
        root = sqrt(disc);
        t0 = (-b - root) / (2.0 * a);
        t1 = (-b + root) / (2.0 * a);
        t = t0 >= 0.0 ? t0 : t1;
        if (!(t >= 0.0)) return FALSE;
        *dist_out = t;
        *nx_out = (x + dir_x * t - obstacle->x) / limit;
        *ny_out = (y + dir_y * t - obstacle->y) / limit;
        return TRUE;
    }
    {
        double t_min = 0.0;
        double t_max = INFINITY;
        double nx = 0.0, ny = 0.0;
        int axis;
        for (axis = 0; axis < 2; axis++) {
            double origin = axis == 0 ? x : y;
            double dir = axis == 0 ? dir_x : dir_y;
            double center = axis == 0 ? obstacle->x : obstacle->y;
            double half = (axis == 0 ? obstacle->width : obstacle->height) * 0.5 + radius;
            double s_min = center - half;
            double s_max = center + half;
            double t1, t2, enter_n;
            if (fabs(dir) < 1e-12) {
                if (origin < s_min || origin > s_max) return FALSE;
                continue;
            }
            t1 = (s_min - origin) / dir;
            t2 = (s_max - origin) / dir;
            enter_n = dir > 0.0 ? -1.0 : 1.0;
            if (t1 > t2) {
                double swap = t1;
                t1 = t2;
                t2 = swap;
                enter_n = -enter_n;
            }
            if (t1 > t_min) {
                t_min = t1;
                nx = axis == 0 ? enter_n : 0.0;
                ny = axis == 1 ? enter_n : 0.0;
            }
            if (t2 < t_max) t_max = t2;
            if (t_min > t_max) return FALSE;
        }
        if (!(t_min >= 0.0) || !isfinite(t_min)) return FALSE;
        *dist_out = t_min;
        *nx_out = nx;
        *ny_out = ny;
        return TRUE;
    }
}

static const Body2d *sweep_circle2d(const GraphicsWorld *world, Body2d *body,
                                    double dx, double dy, GArray *bodies)
{
    double length = hypot(dx, dy);
    double dir_x, dir_y, best_dist = INFINITY, best_nx = 0.0, best_ny = 0.0;
    const Body2d *hit_body = NULL;
    guint index;
    if (!(length > 0.0)) return NULL;
    dir_x = dx / length;
    dir_y = dy / length;
    for (index = 0; index < bodies->len; index++) {
        const Body2d *obs = &g_array_index(bodies, Body2d, index);
        double dist = 0.0, nx = 0.0, ny = 0.0;
        if (obs == body || g_str_equal(obs->motion, "dynamic") || obs->trigger ||
            !layers_collide2d(world, body->layer, obs->layer)) continue;
        if (sweep_one2d(body->x, body->y, dir_x, dir_y, body->radius, obs, &dist, &nx, &ny) &&
            dist <= length && dist < best_dist) {
            best_dist = dist;
            best_nx = nx;
            best_ny = ny;
            hit_body = obs;
        }
    }
    if (hit_body == NULL) {
        body->x += dx;
        body->y += dy;
        return NULL;
    }
    {
        double travel = best_dist - 1e-4;
        double remain, dot, tx, ty, tangent, into;
        if (travel < 0.0) travel = 0.0;
        body->x += dir_x * travel;
        body->y += dir_y * travel;
        remain = length - travel;
        dot = dir_x * best_nx + dir_y * best_ny;
        tx = dir_x - best_nx * dot;
        ty = dir_y - best_ny * dot;
        tangent = hypot(tx, ty);
        if (tangent > 1e-8) {
            body->x += (tx / tangent) * remain;
            body->y += (ty / tangent) * remain;
        }
        into = body->vx * best_nx + body->vy * best_ny;
        if (into < 0.0) {
            body->vx -= into * best_nx;
            body->vy -= into * best_ny;
        }
    }
    return hit_body;
}

static gboolean contact_key_exists(GPtrArray *list, const char *a, const char *b, gboolean trigger)
{
    guint index;
    if (list == NULL) return FALSE;
    for (index = 0; index < list->len; index++) {
        const ContactKey2d *key = g_ptr_array_index(list, index);
        if (key->trigger == trigger && g_str_equal(key->a, a) && g_str_equal(key->b, b)) {
            return TRUE;
        }
    }
    return FALSE;
}

static void add_contact_key_unique(GPtrArray *list, const char *left, const char *right, gboolean trigger)
{
    const char *a = strcmp(left, right) <= 0 ? left : right;
    const char *b = strcmp(left, right) <= 0 ? right : left;
    ContactKey2d *key;
    if (contact_key_exists(list, a, b, trigger)) return;
    key = g_new0(ContactKey2d, 1);
    key->a = g_strdup(a);
    key->b = g_strdup(b);
    key->trigger = trigger;
    g_ptr_array_add(list, key);
}

static int contact_key_compare(const void *left_data, const void *right_data, gpointer user)
{
    const ContactKey2d *left = *(const ContactKey2d *const *) left_data;
    const ContactKey2d *right = *(const ContactKey2d *const *) right_data;
    int cmp = strcmp(left->a, right->a);
    (void) user;
    if (cmp != 0) return cmp;
    cmp = strcmp(left->b, right->b);
    if (cmp != 0) return cmp;
    return (int) left->trigger - (int) right->trigger;
}

static void queue_contact2d(GraphicsWorld *world, const char *target_id, const char *other_id,
                            const char *type, double dt)
{
    WorldNode *node = lookup_node(world, target_id);
    GArray *slots;
    guint index;
    if (node == NULL || node->removing || node->parts == NULL) return;
    slots = ordered_script_indexes(node);
    for (index = 0; index < slots->len; index++) {
        guint part_index = g_array_index(slots, guint, index);
        GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
        char *source;
        char *fields;
        WorldCall *call;
        JsonObject *extra;
        JsonNode *root;
        JsonGenerator *gen;
        if (!part->enabled) continue;
        source = script_source(part, type);
        if (source == NULL) continue;
        fields = script_fields_json(part);
        call = g_new0(WorldCall, 1);
        call->source = g_strdup(source);
        call->drops = FALSE;
        call->type = g_strdup(type);
        call->target_id = g_strdup(target_id);
        call->time = world->time;
        call->dt = dt;
        if (fields != NULL && fields[0] != '\0') call->fields_json = g_strdup(fields);
        g_free(fields);
        extra = json_object_new();
        json_object_set_string_member(extra, "value", other_id);
        root = json_node_new(JSON_NODE_OBJECT);
        json_node_set_object(root, extra);
        json_object_unref(extra);
        gen = json_generator_new();
        json_generator_set_root(gen, root);
        call->extra_json = json_generator_to_data(gen, NULL);
        g_object_unref(gen);
        json_node_unref(root);
        g_queue_push_tail(world->calls, call);
    }
    g_array_free(slots, TRUE);
}

static const char *step_physics2d(GraphicsWorld *world, double dt)
{
    GArray *bodies;
    GArray *joints = NULL;
    GArray *contacts;
    GPtrArray *next;
    const char *error;
    guint i;
    int iter;
    if (world == NULL) return NULL;
    bodies = collect_bodies2d(world);
    if (bodies->len == 0) {
        g_array_free(bodies, TRUE);
        return NULL;
    }
    error = collect_joints2d(world, &joints);
    if (error != NULL) {
        g_array_free(bodies, TRUE);
        return error;
    }
    next = g_ptr_array_new_with_free_func(contact_key2d_free);
    for (i = 0; i < bodies->len; i++) {
        Body2d *body = &g_array_index(bodies, Body2d, i);
        double dx, dy;
        if (!g_str_equal(body->motion, "dynamic")) continue;
        body->vx += world->gravity_x * body->gravity_scale * dt;
        body->vy += world->gravity_y * body->gravity_scale * dt;
        dx = body->vx * dt;
        dy = body->vy * dt;
        if (body->circle && !body->trigger && hypot(dx, dy) > body->radius) {
            const Body2d *hit = sweep_circle2d(world, body, dx, dy, bodies);
            if (hit != NULL) add_contact_key_unique(next, body->id, hit->id, FALSE);
        } else {
            body->x += dx;
            body->y += dy;
        }
        if (!body->freeze_rotation) body->rotation += (body->av * dt * 180.0) / G_PI;
    }
    for (iter = 0; iter < 8; iter++) {
        contacts = pair_contacts2d(world, bodies);
        for (i = 0; i < contacts->len; i++) {
            Contact2d *c = &g_array_index(contacts, Contact2d, i);
            double rax, ray, rbx, rby, rvx, rvy, closing;
            double inv_a, inv_b, ia, ib, cross_a, cross_b, denom, bounce, impulse;
            double jx, jy, along, tx, ty, tangent;
            if (c->trigger) continue;
            rax = c->px - c->a->x; ray = c->py - c->a->y;
            rbx = c->px - c->b->x; rby = c->py - c->b->y;
            rvx = (c->b->vx - c->b->av * rby) - (c->a->vx - c->a->av * ray);
            rvy = (c->b->vy + c->b->av * rbx) - (c->a->vy + c->a->av * rax);
            closing = -(rvx * c->nx + rvy * c->ny);
            if (closing <= 0.0) continue;
            bounce = closing > 1.0 ? c->bounce : 0.0;
            inv_a = inv_mass2d(c->a);
            inv_b = inv_mass2d(c->b);
            ia = inertia2d(c->a);
            ib = inertia2d(c->b);
            cross_a = rax * c->ny - ray * c->nx;
            cross_b = rbx * c->ny - rby * c->nx;
            denom = inv_a + inv_b +
                (ia > 0.0 ? (cross_a * cross_a) / ia : 0.0) +
                (ib > 0.0 ? (cross_b * cross_b) / ib : 0.0);
            if (!(denom > 0.0)) continue;
            impulse = (bounce + 1.0) * closing / denom;
            jx = c->nx * impulse;
            jy = c->ny * impulse;
            apply_impulse2d(c->a, -jx, -jy, c->px, c->py);
            apply_impulse2d(c->b, jx, jy, c->px, c->py);
            along = rvx * c->nx + rvy * c->ny;
            tx = rvx - c->nx * along;
            ty = rvy - c->ny * along;
            tangent = hypot(tx, ty);
            if (tangent > 1e-8) {
                double max_f = tangent / denom;
                double f = c->friction * impulse;
                double fx, fy;
                if (f > max_f) f = max_f;
                fx = (-tx / tangent) * f;
                fy = (-ty / tangent) * f;
                apply_impulse2d(c->a, -fx, -fy, c->px, c->py);
                apply_impulse2d(c->b, fx, fy, c->px, c->py);
            }
        }
        g_array_free(contacts, TRUE);
        for (i = 0; i < joints->len; i++) {
            damp_joint2d(bodies, &g_array_index(joints, Joint2d, i));
        }
    }
    for (iter = 0; iter < 3; iter++) {
        contacts = pair_contacts2d(world, bodies);
        for (i = 0; i < contacts->len; i++) {
            Contact2d *c = &g_array_index(contacts, Contact2d, i);
            double inv_a, inv_b, total, share;
            if (c->trigger || c->overlap <= 0.0) continue;
            inv_a = inv_mass2d(c->a);
            inv_b = inv_mass2d(c->b);
            total = inv_a + inv_b;
            if (total == 0.0) continue;
            share = c->overlap / total;
            c->a->x -= c->nx * share * inv_a;
            c->a->y -= c->ny * share * inv_a;
            c->b->x += c->nx * share * inv_b;
            c->b->y += c->ny * share * inv_b;
        }
        g_array_free(contacts, TRUE);
        for (i = 0; i < joints->len; i++) {
            correct_joint2d(bodies, &g_array_index(joints, Joint2d, i));
        }
    }
    for (i = 0; i < bodies->len; i++) {
        Body2d *body = &g_array_index(bodies, Body2d, i);
        if (g_str_has_prefix(body->id, "~tile:")) continue;
        if (body->node->parent_id == NULL || body->node->parent_id[0] == '\0') {
            body->node->pose.x = body->x;
            body->node->pose.y = body->y;
            body->node->pose.rotation = body->rotation;
        }
        body->body_part->physics_vx = body->vx;
        body->body_part->physics_vy = body->vy;
        body->body_part->physics_angular_velocity = body->av;
    }
    contacts = pair_contacts2d(world, bodies);
    for (i = 0; i < contacts->len; i++) {
        Contact2d *c = &g_array_index(contacts, Contact2d, i);
        add_contact_key_unique(next, c->a->id, c->b->id, c->trigger);
    }
    g_array_free(contacts, TRUE);
    if (next->len > 1) {
        g_sort_array(next->pdata, (gssize) next->len, sizeof(gpointer), contact_key_compare, NULL);
    }
    for (i = 0; i < next->len; i++) {
        const ContactKey2d *key = g_ptr_array_index(next, i);
        const char *type;
        if (contact_key_exists(world->contacts2d, key->a, key->b, key->trigger)) continue;
        type = key->trigger ? "onTriggerEnter" : "onCollisionEnter";
        queue_contact2d(world, key->a, key->b, type, dt);
        queue_contact2d(world, key->b, key->a, type, dt);
    }
    if (world->contacts2d != NULL) {
        for (i = 0; i < world->contacts2d->len; i++) {
            const ContactKey2d *key = g_ptr_array_index(world->contacts2d, i);
            const char *type;
            if (contact_key_exists(next, key->a, key->b, key->trigger)) continue;
            type = key->trigger ? "onTriggerExit" : "onCollisionExit";
            queue_contact2d(world, key->a, key->b, type, dt);
            queue_contact2d(world, key->b, key->a, type, dt);
        }
        g_ptr_array_free(world->contacts2d, TRUE);
    }
    world->contacts2d = next;
    g_array_free(joints, TRUE);
    g_array_free(bodies, TRUE);
    return NULL;
}

const char *graphics_world_set_gravity(GraphicsWorld *world, double x, double y)
{
    if (world == NULL) return "Graphics is unavailable.";
    if (!isfinite(x)) return "gravity.x must be a finite number.";
    if (!isfinite(y)) return "gravity.y must be a finite number.";
    world->gravity_x = x;
    world->gravity_y = y;
    return NULL;
}

const char *graphics_world_set_physics_matrix(GraphicsWorld *world, const char *const rows[32])
{
    int i;
    if (world == NULL) return "Graphics is unavailable.";
    if (rows == NULL) return "physics matrix must be 32 strings.";
    for (i = 0; i < 32; i++) {
        if (rows[i] == NULL || strlen(rows[i]) != 32) {
            return "physics matrix must be 32 strings.";
        }
    }
    for (i = 0; i < 32; i++) {
        memcpy(world->physics_matrix[i], rows[i], 32);
        world->physics_matrix[i][32] = '\0';
    }
    world->has_physics_matrix = TRUE;
    return NULL;
}

const char *graphics_world_set_velocity(GraphicsWorld *world, const char *id, double vx, double vy)
{
    WorldNode *node;
    GraphicsPart *body;
    const char *error;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "velocity", &node);
    if (error != NULL) return error;
    body = find_part_by_type(node, "body2d", FALSE);
    if (body == NULL) return failf(world, "Graphics object '%s' has no body2d.", id);
    if (!isfinite(vx)) return "vx must be a finite number.";
    if (!isfinite(vy)) return "vy must be a finite number.";
    body->physics_vx = vx;
    body->physics_vy = vy;
    return NULL;
}

const char *graphics_world_body_state(GraphicsWorld *world, const char *id, GraphicsBodyState2d *out)
{
    WorldNode *node;
    GraphicsPart *body;
    const char *error;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "body", &node);
    if (error != NULL) return error;
    body = find_part_by_type(node, "body2d", FALSE);
    if (body == NULL) return failf(world, "Graphics object '%s' has no body2d.", id);
    if (out != NULL) {
        out->x = node->pose.x;
        out->y = node->pose.y;
        out->vx = body->physics_vx;
        out->vy = body->physics_vy;
        out->rotation = node->pose.rotation;
    }
    return NULL;
}

const char *graphics_world_raycast2d(GraphicsWorld *world, double x, double y,
                                     double dx, double dy, guint32 mask,
                                     gboolean *hit_out, GraphicsRaycastHit2d *out)
{
    GArray *bodies;
    double length, dir_x, dir_y, best_dist = INFINITY;
    const Body2d *best = NULL;
    double best_nx = 0.0, best_ny = 0.0;
    guint i;
    if (hit_out != NULL) *hit_out = FALSE;
    if (world == NULL) return "Graphics is unavailable.";
    if (!isfinite(x)) return "x must be a finite number.";
    if (!isfinite(y)) return "y must be a finite number.";
    if (!isfinite(dx)) return "dx must be a finite number.";
    if (!isfinite(dy)) return "dy must be a finite number.";
    length = hypot(dx, dy);
    if (!(length > 0.0)) return NULL;
    dir_x = dx / length;
    dir_y = dy / length;
    bodies = collect_bodies2d(world);
    for (i = 0; i < bodies->len; i++) {
        const Body2d *body = &g_array_index(bodies, Body2d, i);
        double dist = 0.0, nx = 0.0, ny = 0.0;
        if (!layer_visible2d(mask, body->layer)) continue;
        if (body->circle) {
            double fx = body->x - x;
            double fy = body->y - y;
            double closest = fx * dir_x + fy * dir_y;
            double dist2 = fx * fx + fy * fy - closest * closest;
            double r2 = body->radius * body->radius;
            double offset, t;
            if (dist2 > r2) continue;
            offset = sqrt(r2 - dist2);
            t = closest - offset >= 0.0 ? closest - offset : closest + offset;
            if (!(t >= 0.0)) continue;
            dist = t;
            nx = (x + dir_x * t - body->x) / body->radius;
            ny = (y + dir_y * t - body->y) / body->radius;
        } else {
            if (!sweep_one2d(x, y, dir_x, dir_y, 0.0, body, &dist, &nx, &ny)) continue;
        }
        if (best == NULL || dist < best_dist) {
            best = body;
            best_dist = dist;
            best_nx = nx;
            best_ny = ny;
        }
    }
    if (best != NULL) {
        if (hit_out != NULL) *hit_out = TRUE;
        if (out != NULL) {
            out->id = g_strdup(best->id);
            out->x = x + dir_x * best_dist;
            out->y = y + dir_y * best_dist;
            out->nx = best_nx;
            out->ny = best_ny;
            out->distance = best_dist;
        }
    }
    g_array_free(bodies, TRUE);
    return NULL;
}

static int string_ptr_compare(const void *left_data, const void *right_data, gpointer user)
{
    const char *left = *(const char *const *) left_data;
    const char *right = *(const char *const *) right_data;
    (void) user;
    return strcmp(left, right);
}

const char *graphics_world_overlap2d(GraphicsWorld *world, double x, double y,
                                     double radius, guint32 mask, GPtrArray **ids_out)
{
    GArray *bodies;
    GPtrArray *ids;
    Body2d probe;
    guint i;
    if (ids_out != NULL) *ids_out = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    if (!isfinite(x)) return "x must be a finite number.";
    if (!isfinite(y)) return "y must be a finite number.";
    if (!isfinite(radius)) return "radius must be a finite number.";
    bodies = collect_bodies2d(world);
    ids = g_ptr_array_new_with_free_func(g_free);
    memset(&probe, 0, sizeof probe);
    probe.circle = TRUE;
    probe.x = x;
    probe.y = y;
    probe.radius = radius;
    probe.motion = "dynamic";
    probe.trigger = TRUE;
    for (i = 0; i < bodies->len; i++) {
        const Body2d *body = &g_array_index(bodies, Body2d, i);
        double nx, ny, overlap, px, py;
        if (!layer_visible2d(mask, body->layer)) continue;
        if (contact_of2d(&probe, body, &nx, &ny, &overlap, &px, &py)) {
            g_ptr_array_add(ids, g_strdup(body->id));
        }
    }
    if (ids->len > 1) {
        g_sort_array(ids->pdata, (gssize) ids->len, sizeof(gpointer), string_ptr_compare, NULL);
    }
    g_array_free(bodies, TRUE);
    if (ids_out != NULL) *ids_out = ids;
    else g_ptr_array_free(ids, TRUE);
    return NULL;
}

const char *graphics_world_move2d(GraphicsWorld *world, const char *id,
                                  double dx, double dy, GraphicsMoveResult2d *out)
{
    WorldNode *node;
    GraphicsPart *character;
    GArray *bodies;
    GraphicsPose pose;
    double x, y, radius = 0.5, height = 1.0, step = 0.4, slope = 50.0, val;
    gboolean grounded = FALSE;
    const char *error;
    guint i;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "move2d", &node);
    if (error != NULL) return error;
    character = find_part_by_type(node, "character2d", TRUE);
    if (character == NULL) return failf(world, "Graphics object '%s' has no character2d.", id);
    if (!isfinite(dx)) return "dx must be a finite number.";
    if (!isfinite(dy)) return "dy must be a finite number.";
    if (record_double(character, "radius", &val)) radius = val;
    if (record_double(character, "height", &val)) height = val;
    if (record_double(character, "step", &val)) step = val;
    if (record_double(character, "slope", &val)) slope = val;
    pose = world_pose(world, node);
    x = pose.x;
    y = pose.y;
    bodies = collect_bodies2d(world);
    if (dx != 0.0) {
        double limit = x + dx;
        double rise = 0.0;
        for (i = 0; i < bodies->len; i++) {
            const Body2d *solid = &g_array_index(bodies, Body2d, i);
            double hw, hh, min_x, max_x, min_y, max_y, feet, top;
            if (g_str_equal(solid->id, id) || g_str_equal(solid->motion, "dynamic") || solid->trigger) {
                continue;
            }
            hw = solid->circle ? solid->radius : solid->width * 0.5;
            hh = solid->circle ? solid->radius : solid->height * 0.5;
            min_x = solid->x - hw; max_x = solid->x + hw;
            min_y = solid->y - hh; max_y = solid->y + hh;
            feet = y - height * 0.5;
            top = y + height * 0.5;
            if (!(feet < max_y && top > min_y)) continue;
            if (dx > 0.0 && x + radius <= max_x + 1e-6 && x < min_x) {
                double hit_x = min_x - radius;
                double climb = max_y - feet;
                if (climb > 0.0 && climb <= step + 1e-6 && max_y < top && slope >= 0.0) {
                    if (hit_x < x + dx && climb > rise) rise = climb;
                } else if (hit_x < limit) limit = hit_x;
            } else if (dx < 0.0 && x - radius >= min_x - 1e-6 && x > max_x) {
                double hit_x = max_x + radius;
                double climb = max_y - feet;
                if (climb > 0.0 && climb <= step + 1e-6 && max_y < top && slope >= 0.0) {
                    if (hit_x > x + dx && climb > rise) rise = climb;
                } else if (hit_x > limit) limit = hit_x;
            }
        }
        if (rise > 0.0 && fabs(limit - (x + dx)) < 1e-8) y += rise;
        x = limit;
    }
    if (dy != 0.0) {
        double limit = y + dy;
        for (i = 0; i < bodies->len; i++) {
            const Body2d *solid = &g_array_index(bodies, Body2d, i);
            double hw, hh, min_x, max_x, min_y, max_y, feet;
            if (g_str_equal(solid->id, id) || g_str_equal(solid->motion, "dynamic") || solid->trigger) {
                continue;
            }
            hw = solid->circle ? solid->radius : solid->width * 0.5;
            hh = solid->circle ? solid->radius : solid->height * 0.5;
            min_x = solid->x - hw; max_x = solid->x + hw;
            min_y = solid->y - hh; max_y = solid->y + hh;
            if (!(x - radius < max_x && x + radius > min_x)) continue;
            feet = y - height * 0.5;
            if (dy > 0.0 && feet + height <= max_y && y < min_y) {
                double hit_y = min_y - height * 0.5;
                if (hit_y < limit) limit = hit_y;
            } else if (dy < 0.0 && feet >= min_y && y > max_y) {
                double hit_y = max_y + height * 0.5;
                if (hit_y > limit) limit = hit_y;
            }
        }
        y = limit;
    }
    for (i = 0; i < bodies->len; i++) {
        const Body2d *solid = &g_array_index(bodies, Body2d, i);
        double hw, hh, min_x, max_x, max_y, gap;
        if (g_str_equal(solid->id, id) || g_str_equal(solid->motion, "dynamic") || solid->trigger) {
            continue;
        }
        hw = solid->circle ? solid->radius : solid->width * 0.5;
        hh = solid->circle ? solid->radius : solid->height * 0.5;
        min_x = solid->x - hw; max_x = solid->x + hw;
        max_y = solid->y + hh;
        gap = (y - height * 0.5) - max_y;
        if (x - radius < max_x && x + radius > min_x && gap >= -1e-4 && gap <= 0.05) {
            grounded = TRUE;
            break;
        }
    }
    g_array_free(bodies, TRUE);
    if (node->parent_id == NULL || node->parent_id[0] == '\0') {
        node->pose.x = x;
        node->pose.y = y;
    }
    if (out != NULL) {
        out->x = x;
        out->y = y;
        out->grounded = grounded;
    }
    return NULL;
}

static gboolean has_dynamic_body2d(const GraphicsWorld *world)
{
    guint index;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node((GraphicsWorld *) world, g_ptr_array_index(world->order, index));
        GraphicsPart *body;
        if (node == NULL || node->removing || !node_active((GraphicsWorld *) world, node)) continue;
        body = find_part_by_type(node, "body2d", TRUE);
        if (body != NULL && g_str_equal(record_string(body, "motion", "dynamic"), "dynamic")) {
            return TRUE;
        }
    }
    return FALSE;
}
