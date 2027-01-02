/* 3D rigid bodies, character movement, mesh and terrain colliders, raycast. */

typedef enum {
    BODY3D_BOX = 0,
    BODY3D_SPHERE = 1,
    BODY3D_MESH = 2
} Body3dShape;

typedef struct {
    WorldNode *node;
    GraphicsPart *body_part;
    const char *id;
    const char *motion;
    Body3dShape shape;
    int layer;
    gboolean trigger;
    double x, y, z, vx, vy, vz;
    double mass, gravity_scale;
    double radius, width, height, depth;
    double friction, bounce;
    const GraphicsMesh3d *mesh;
} Body3d;

typedef struct {
    Body3d *sphere;
    Body3d *box;
    double nx, ny, nz, pen;
    gboolean trigger;
} Contact3d;

static gboolean layer_allows3d(guint32 mask, int layer)
{
    if (layer < 0 || layer >= 32) return FALSE;
    return (mask & (layer == 31 ? 0x80000000u : (1u << (unsigned) layer))) != 0u;
}

static GArray *collect_bodies3d(GraphicsWorld *world)
{
    GArray *bodies = g_array_new(FALSE, TRUE, sizeof(Body3d));
    guint index;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        GraphicsPart *body, *box, *sphere, *capsule, *mesh3, *terrain, *material;
        GraphicsPose pose;
        Body3d item;
        double val;
        if (node == NULL || node->removing || !node_active(world, node)) continue;
        body = find_part_by_type(node, "body3d", TRUE);
        if (body == NULL) continue;
        box = find_part_by_type(node, "box3d", TRUE);
        sphere = find_part_by_type(node, "sphere3d", TRUE);
        capsule = find_part_by_type(node, "capsule3d", TRUE);
        mesh3 = find_part_by_type(node, "mesh3d", TRUE);
        terrain = find_part_by_type(node, "terrain", TRUE);
        if (box == NULL && sphere == NULL && capsule == NULL && mesh3 == NULL && terrain == NULL) continue;
        material = find_part_by_type(node, "material3d", TRUE);
        pose = world_pose(world, node);
        memset(&item, 0, sizeof item);
        item.node = node;
        item.body_part = body;
        item.id = node->id;
        item.motion = record_string(body, "motion", "dynamic");
        item.layer = node->layer;
        item.shape = sphere != NULL ? BODY3D_SPHERE : BODY3D_BOX;
        item.x = pose.x;
        item.y = pose.y;
        item.z = pose.z;
        item.vx = body->physics_vx;
        item.vy = body->physics_vy;
        item.vz = body->physics_vz;
        item.mass = 1.0;
        if (record_double(body, "mass", &val) && val > 0.0) item.mass = val;
        item.gravity_scale = 1.0;
        if (record_double(body, "gravityScale", &val)) item.gravity_scale = val;
        item.radius = 0.0;
        item.width = 1.0;
        item.height = 1.0;
        item.depth = 1.0;
        if (sphere != NULL) {
            item.radius = 0.5;
            if (record_double(sphere, "radius", &val)) item.radius = val;
            item.height = item.radius * 2.0;
        } else if (capsule != NULL) {
            item.radius = 0.4;
            if (record_double(capsule, "radius", &val)) item.radius = val;
            item.width = item.radius * 2.0;
            item.depth = item.radius * 2.0;
            item.height = 2.0;
            if (record_double(capsule, "height", &val)) item.height = val;
        } else if (box != NULL) {
            if (record_double(box, "width", &val)) item.width = val;
            if (record_double(box, "height", &val)) item.height = val;
            if (record_double(box, "depth", &val)) item.depth = val;
        }
        item.trigger = (box != NULL && record_bool(box, "trigger", FALSE)) ||
            (sphere != NULL && record_bool(sphere, "trigger", FALSE)) ||
            (capsule != NULL && record_bool(capsule, "trigger", FALSE));
        item.friction = 0.2;
        item.bounce = 0.0;
        if (material != NULL) {
            if (record_double(material, "friction", &val)) item.friction = val;
            if (record_double(material, "bounce", &val)) item.bounce = val;
        }
        if (mesh3 != NULL || terrain != NULL) {
            const char *path = record_string(mesh3 != NULL ? mesh3 : terrain, "mesh", "");
            item.shape = BODY3D_MESH;
            item.mesh = mesh3d_lookup(world, path);
        }
        g_array_append_val(bodies, item);
    }
    return bodies;
}

static gboolean overlaps_range(double low, double high, double min, double max)
{
    return high > min && low < max;
}

static void bounds_of_body3d(const Body3d *body, double *min_x, double *max_x,
                             double *min_y, double *max_y, double *min_z, double *max_z)
{
    if (body->shape == BODY3D_MESH) {
        if (body->mesh != NULL) {
            *min_x = body->mesh->min_x; *max_x = body->mesh->max_x;
            *min_y = body->mesh->min_y; *max_y = body->mesh->max_y;
            *min_z = body->mesh->min_z; *max_z = body->mesh->max_z;
            return;
        }
        *min_x = body->x - 0.5; *max_x = body->x + 0.5;
        *min_y = body->y - 0.5; *max_y = body->y + 0.5;
        *min_z = body->z - 0.5; *max_z = body->z + 0.5;
        return;
    }
    *min_x = body->x - body->width * 0.5; *max_x = body->x + body->width * 0.5;
    *min_y = body->y - body->height * 0.5; *max_y = body->y + body->height * 0.5;
    *min_z = body->z - (body->depth != 0.0 ? body->depth : body->width) * 0.5;
    *max_z = body->z + (body->depth != 0.0 ? body->depth : body->width) * 0.5;
}

typedef struct {
    double x, y, z, radius, height;
} MoveBody3d;

static MoveBody3d move_body_slide3d(const MoveBody3d *body, double dx, double dy, double dz,
                                    const GArray *solids, gboolean *grounded)
{
    double x = body->x, y = body->y, z = body->z;
    double radius = body->radius >= 0.0 ? body->radius : 0.4;
    double height = body->height >= 0.0 ? body->height : 2.0;
    double half = height * 0.5;
    int axis_index;
    double deltas[3];
    MoveBody3d result;
    deltas[0] = dx; deltas[1] = dy; deltas[2] = dz;
    for (axis_index = 0; axis_index < 2; axis_index++) {
        int axis = axis_index == 0 ? 0 : 2;
        double delta = deltas[axis];
        double value;
        int sign;
        guint index;
        if (delta == 0.0) continue;
        value = (axis == 0 ? x : z) + delta;
        sign = delta > 0.0 ? 1 : -1;
        for (index = 0; index < solids->len; index++) {
            const Body3d *solid = &g_array_index(solids, Body3d, index);
            double min_x, max_x, min_y, max_y, min_z, max_z;
            if (g_str_equal(solid->motion, "dynamic") || solid->trigger) continue;
            bounds_of_body3d(solid, &min_x, &max_x, &min_y, &max_y, &min_z, &max_z);
            if (!overlaps_range(y - half, y + half, min_y, max_y)) continue;
            if (axis == 0) {
                if (!overlaps_range(z - radius, z + radius, min_z, max_z)) continue;
                if (sign > 0 && x + radius <= max_x + 1e-6 && min_x - radius < value) value = min_x - radius;
                if (sign < 0 && x - radius >= min_x - 1e-6 && max_x + radius > value) value = max_x + radius;
            } else {
                if (!overlaps_range(x - radius, x + radius, min_x, max_x)) continue;
                if (sign > 0 && z + radius <= max_z + 1e-6 && min_z - radius < value) value = min_z - radius;
                if (sign < 0 && z - radius >= min_z - 1e-6 && max_z + radius > value) value = max_z + radius;
            }
        }
        if (axis == 0) x = value; else z = value;
    }
    {
        double dy_delta = deltas[1];
        double next_y = y + dy_delta;
        int sign = dy_delta > 0.0 ? 1 : (dy_delta < 0.0 ? -1 : 0);
        guint index;
        if (sign != 0) {
            for (index = 0; index < solids->len; index++) {
                const Body3d *solid = &g_array_index(solids, Body3d, index);
                double min_x, max_x, min_y, max_y, min_z, max_z;
                if (g_str_equal(solid->motion, "dynamic") || solid->trigger) continue;
                bounds_of_body3d(solid, &min_x, &max_x, &min_y, &max_y, &min_z, &max_z);
                if (!overlaps_range(x - radius, x + radius, min_x, max_x)) continue;
                if (!overlaps_range(z - radius, z + radius, min_z, max_z)) continue;
                if (sign > 0 && y + half <= max_y + 1e-6 && min_y - half < next_y) next_y = min_y - half;
                if (sign < 0 && y - half >= min_y - 1e-6 && max_y + half > next_y) next_y = max_y + half;
            }
        }
        if (grounded != NULL) {
            *grounded = dy_delta < 0.0 && next_y > y + dy_delta - 1e-6 && next_y != y + dy_delta;
        }
        y = next_y;
    }
    result.x = x; result.y = y; result.z = z; result.radius = radius; result.height = height;
    return result;
}

static GArray *pair_contacts3d(GArray *bodies)
{
    GArray *contacts = g_array_new(FALSE, TRUE, sizeof(Contact3d));
    guint left, right;
    for (left = 0; left < bodies->len; left++) {
        for (right = left + 1; right < bodies->len; right++) {
            Body3d *a = &g_array_index(bodies, Body3d, left);
            Body3d *b = &g_array_index(bodies, Body3d, right);
            Body3d *sphere, *box;
            double hx, hy, hz, cx, cy, cz, dx, dy, dz, dist;
            Contact3d contact;
            if (!g_str_equal(a->motion, "dynamic") && !g_str_equal(b->motion, "dynamic")) continue;
            sphere = a->shape == BODY3D_SPHERE ? a : (b->shape == BODY3D_SPHERE ? b : NULL);
            box = a->shape == BODY3D_BOX ? a : (b->shape == BODY3D_BOX ? b : NULL);
            if (sphere == NULL || box == NULL) continue;
            hx = box->width * 0.5;
            hy = box->height * 0.5;
            hz = (box->depth != 0.0 ? box->depth : box->width) * 0.5;
            cx = sphere->x < box->x - hx ? box->x - hx : (sphere->x > box->x + hx ? box->x + hx : sphere->x);
            cy = sphere->y < box->y - hy ? box->y - hy : (sphere->y > box->y + hy ? box->y + hy : sphere->y);
            cz = sphere->z < box->z - hz ? box->z - hz : (sphere->z > box->z + hz ? box->z + hz : sphere->z);
            dx = sphere->x - cx; dy = sphere->y - cy; dz = sphere->z - cz;
            dist = sqrt(dx * dx + dy * dy + dz * dz);
            if (dist >= sphere->radius) continue;
            if (dist < 1e-8) { dy = 1.0; dist = 1.0; }
            contact.sphere = sphere;
            contact.box = box;
            contact.nx = dx / dist; contact.ny = dy / dist; contact.nz = dz / dist;
            contact.pen = sphere->radius - dist;
            contact.trigger = sphere->trigger || box->trigger;
            g_array_append_val(contacts, contact);
        }
    }
    /* Sort contacts by sphere id then box id, matching Web string order. */
    {
        guint i, j;
        for (i = 0; i + 1 < contacts->len; i++) {
            for (j = i + 1; j < contacts->len; j++) {
                Contact3d *a = &g_array_index(contacts, Contact3d, i);
                Contact3d *b = &g_array_index(contacts, Contact3d, j);
                if (strcmp(a->sphere->id, b->sphere->id) > 0 ||
                    (strcmp(a->sphere->id, b->sphere->id) == 0 &&
                     strcmp(a->box->id, b->box->id) > 0)) {
                    Contact3d temp = *a; *a = *b; *b = temp;
                }
            }
        }
    }
    return contacts;
}

static void set_body_record_double(GraphicsPart *part, const char *name, double value)
{
    if (part == NULL) return;
    if (part->record == NULL) part->record = json_object_new();
    json_object_set_double_member((JsonObject *) part->record, name, value);
}

static void step_characters3d(GraphicsWorld *world, double dt)
{
    guint index;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        GraphicsPart *character;
        GArray *bodies;
        GArray *solids;
        GraphicsPose pose;
        MoveBody3d body;
        gboolean grounded = FALSE;
        MoveBody3d moved;
        double radius = 0.4, height = 2.0;
        guint i;
        if (node == NULL || node->removing || !node_active(world, node) ||
            (node->parent_id != NULL && node->parent_id[0] != '\0')) continue;
        character = find_part_by_type(node, "character3d", TRUE);
        if (character == NULL || !record_bool(character, "gravity", FALSE)) continue;
        character->physics_fall -= 9.81 * dt;
        bodies = collect_bodies3d(world);
        solids = g_array_new(FALSE, TRUE, sizeof(Body3d));
        for (i = 0; i < bodies->len; i++) {
            Body3d *item = &g_array_index(bodies, Body3d, i);
            if (g_str_equal(item->id, node->id) || g_str_equal(item->motion, "dynamic") || item->trigger) continue;
            g_array_append_val(solids, *item);
        }
        if (record_double(character, "radius", &radius) && radius <= 0.0) radius = 0.4;
        if (record_double(character, "height", &height) && height <= 0.0) height = 2.0;
        pose = world_pose(world, node);
        body.x = pose.x; body.y = pose.y; body.z = pose.z;
        body.radius = radius; body.height = height;
        moved = move_body_slide3d(&body, 0.0, character->physics_fall * dt, 0.0, solids, &grounded);
        node->pose.x = moved.x;
        node->pose.y = moved.y;
        node->pose.z = moved.z;
        if (grounded) character->physics_fall = 0.0;
        g_array_free(solids, TRUE);
        g_array_free(bodies, TRUE);
    }
}

static const char *step_physics3d(GraphicsWorld *world, double dt)
{
    GArray *bodies;
    guint i;
    int iteration;
    if (world == NULL) return NULL;
    step_characters3d(world, dt);
    bodies = collect_bodies3d(world);
    if (bodies->len == 0) {
        g_array_free(bodies, TRUE);
        return NULL;
    }
    for (i = 0; i < bodies->len; i++) {
        Body3d *body = &g_array_index(bodies, Body3d, i);
        if (!g_str_equal(body->motion, "dynamic")) continue;
        {
            double mass = body->mass > 0.0 ? body->mass : 1.0;
            double scale = body->gravity_scale;
            body->vx += 0.0 * scale * dt;
            body->vy += -9.81 * scale * dt;
            body->vz += 0.0 * scale * dt;
            (void) mass;
        }
        body->x += body->vx * dt;
        body->y += body->vy * dt;
        body->z += body->vz * dt;
    }
    for (iteration = 0; iteration < 8; iteration++) {
        GArray *contacts = pair_contacts3d(bodies);
        for (i = 0; i < contacts->len; i++) {
            Contact3d *contact = &g_array_index(contacts, Contact3d, i);
            Body3d *dynamic;
            double rel, bounce, change;
            if (contact->trigger) continue;
            dynamic = g_str_equal(contact->sphere->motion, "dynamic") ? contact->sphere : contact->box;
            if (!g_str_equal(dynamic->motion, "dynamic")) continue;
            rel = dynamic->vx * contact->nx + dynamic->vy * contact->ny + dynamic->vz * contact->nz;
            bounce = contact->sphere->bounce > contact->box->bounce ? contact->sphere->bounce : contact->box->bounce;
            if (rel > 0.0) continue;
            change = -(1.0 + bounce) * rel;
            dynamic->vx += change * contact->nx;
            dynamic->vy += change * contact->ny;
            dynamic->vz += change * contact->nz;
        }
        g_array_free(contacts, TRUE);
    }
    for (iteration = 0; iteration < 3; iteration++) {
        GArray *contacts = pair_contacts3d(bodies);
        for (i = 0; i < contacts->len; i++) {
            Contact3d *contact = &g_array_index(contacts, Contact3d, i);
            Body3d *dynamic;
            if (contact->trigger || !(contact->pen > 0.0)) continue;
            dynamic = g_str_equal(contact->sphere->motion, "dynamic") ? contact->sphere : contact->box;
            if (!g_str_equal(dynamic->motion, "dynamic")) continue;
            dynamic->x += contact->nx * contact->pen;
            dynamic->y += contact->ny * contact->pen;
            dynamic->z += contact->nz * contact->pen;
        }
        g_array_free(contacts, TRUE);
    }
    for (i = 0; i < bodies->len; i++) {
        Body3d *body = &g_array_index(bodies, Body3d, i);
        WorldNode *node = body->node;
        if (node == NULL || (node->parent_id != NULL && node->parent_id[0] != '\0')) continue;
        node->pose.x = body->x;
        node->pose.y = body->y;
        node->pose.z = body->z;
        body->body_part->physics_vx = body->vx;
        body->body_part->physics_vy = body->vy;
        body->body_part->physics_vz = body->vz;
    }
    g_array_free(bodies, TRUE);
    return NULL;
}

const char *graphics_world_move3d(GraphicsWorld *world, const char *id, double dx, double dy, double dz,
                                  gboolean *grounded)
{
    WorldNode *node;
    GraphicsPart *character;
    GArray *bodies;
    GArray *solids;
    GraphicsPose pose;
    MoveBody3d body;
    MoveBody3d moved;
    double radius = 0.4, height = 2.0;
    guint i;
    const char *error;
    if (grounded != NULL) *grounded = FALSE;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "move3d", &node);
    if (error != NULL) return error;
    character = find_part_by_type(node, "character3d", TRUE);
    if (character == NULL) return failf(world, "Graphics object '%s' has no character3d.", id);
    if (!isfinite(dx)) return "dx must be a finite number.";
    if (!isfinite(dy)) return "dy must be a finite number.";
    if (!isfinite(dz)) return "dz must be a finite number.";
    if (record_double(character, "radius", &radius) && radius <= 0.0) radius = 0.4;
    if (record_double(character, "height", &height) && height <= 0.0) height = 2.0;
    bodies = collect_bodies3d(world);
    solids = g_array_new(FALSE, TRUE, sizeof(Body3d));
    for (i = 0; i < bodies->len; i++) {
        Body3d *item = &g_array_index(bodies, Body3d, i);
        if (g_str_equal(item->id, id) || g_str_equal(item->motion, "dynamic") || item->trigger) continue;
        g_array_append_val(solids, *item);
    }
    pose = world_pose(world, node);
    body.x = pose.x; body.y = pose.y; body.z = pose.z;
    body.radius = radius; body.height = height;
    moved = move_body_slide3d(&body, dx, dy, dz, solids, grounded);
    if (node->parent_id == NULL || node->parent_id[0] == '\0') {
        node->pose.x = moved.x;
        node->pose.y = moved.y;
        node->pose.z = moved.z;
    }
    g_array_free(solids, TRUE);
    g_array_free(bodies, TRUE);
    return NULL;
}

static gboolean ray_sphere3d(const Body3d *sphere, double ox, double oy, double oz,
                             double dx, double dy, double dz, double *distance,
                             double *nx, double *ny, double *nz)
{
    double sx = ox - sphere->x, sy = oy - sphere->y, sz = oz - sphere->z;
    double b = sx * dx + sy * dy + sz * dz;
    double c = sx * sx + sy * sy + sz * sz - sphere->radius * sphere->radius;
    double disc = b * b - c;
    double root, near, far, t, hx, hy, hz;
    if (disc < 0.0) return FALSE;
    root = sqrt(disc);
    near = -b - root; far = -b + root;
    t = near >= 0.0 ? near : far;
    if (t < 0.0) return FALSE;
    hx = ox + dx * t; hy = oy + dy * t; hz = oz + dz * t;
    *distance = t;
    *nx = (hx - sphere->x) / sphere->radius;
    *ny = (hy - sphere->y) / sphere->radius;
    *nz = (hz - sphere->z) / sphere->radius;
    return TRUE;
}

static gboolean ray_box3d(const Body3d *box, double ox, double oy, double oz,
                          double dx, double dy, double dz, double *distance,
                          double *nx, double *ny, double *nz)
{
    double hx = box->width * 0.5;
    double hy = box->height * 0.5;
    double hz = (box->depth != 0.0 ? box->depth : box->width) * 0.5;
    double min[3] = { box->x - hx, box->y - hy, box->z - hz };
    double max[3] = { box->x + hx, box->y + hy, box->z + hz };
    double origin[3] = { ox, oy, oz };
    double dir[3] = { dx, dy, dz };
    double near = 0.0, far = INFINITY;
    int near_axis = 0, near_sign = 1, axis;
    double normal[3] = { 0.0, 0.0, 0.0 };
    for (axis = 0; axis < 3; axis++) {
        if (fabs(dir[axis]) < 1e-12) {
            if (origin[axis] < min[axis] || origin[axis] > max[axis]) return FALSE;
            continue;
        }
        {
            double t1 = (min[axis] - origin[axis]) / dir[axis];
            double t2 = (max[axis] - origin[axis]) / dir[axis];
            int sign = dir[axis] > 0.0 ? -1 : 1;
            if (t1 > t2) { double swap = t1; t1 = t2; t2 = swap; sign = -sign; }
            if (t1 > near) { near = t1; near_axis = axis; near_sign = sign; }
            if (t2 < far) far = t2;
            if (near > far) return FALSE;
        }
    }
    if (far < 0.0) return FALSE;
    *distance = near >= 0.0 ? near : far;
    normal[near_axis] = near_sign;
    *nx = normal[0]; *ny = normal[1]; *nz = normal[2];
    return TRUE;
}

static gboolean ray_triangle3d(const double *positions, guint16 ia, guint16 ib, guint16 ic,
                               double ox, double oy, double oz, double dx, double dy, double dz,
                               double *distance, double *nx, double *ny, double *nz)
{
    double ax = positions[ia * 3], ay = positions[ia * 3 + 1], az = positions[ia * 3 + 2];
    double bx = positions[ib * 3], by = positions[ib * 3 + 1], bz = positions[ib * 3 + 2];
    double cx = positions[ic * 3], cy = positions[ic * 3 + 1], cz = positions[ic * 3 + 2];
    double abx = bx - ax, aby = by - ay, abz = bz - az;
    double acx = cx - ax, acy = cy - ay, acz = cz - az;
    double px = dy * acz - dz * acy;
    double py = dz * acx - dx * acz;
    double pz = dx * acy - dy * acx;
    double det = abx * px + aby * py + abz * pz;
    double inv, tx, ty, tz, u, qx, qy, qz, v, t, len;
    if (fabs(det) < 1e-8) return FALSE;
    inv = 1.0 / det;
    tx = ox - ax; ty = oy - ay; tz = oz - az;
    u = (tx * px + ty * py + tz * pz) * inv;
    if (u < 0.0 || u > 1.0) return FALSE;
    qx = ty * abz - tz * aby;
    qy = tz * abx - tx * abz;
    qz = tx * aby - ty * abx;
    v = (dx * qx + dy * qy + dz * qz) * inv;
    if (v < 0.0 || u + v > 1.0) return FALSE;
    t = (acx * qx + acy * qy + acz * qz) * inv;
    if (t < 0.0) return FALSE;
    *nx = aby * acz - abz * acy;
    *ny = abz * acx - abx * acz;
    *nz = abx * acy - aby * acx;
    len = sqrt((*nx) * (*nx) + (*ny) * (*ny) + (*nz) * (*nz));
    if (len == 0.0) len = 1.0;
    *nx /= len; *ny /= len; *nz /= len;
    *distance = t;
    return TRUE;
}

const char *graphics_world_raycast3d(GraphicsWorld *world, double ox, double oy, double oz,
                                     double dx, double dy, double dz, guint32 mask,
                                     GraphicsRaycastHit3d *out)
{
    GArray *bodies;
    double length, dir_x, dir_y, dir_z;
    gboolean found = FALSE;
    guint i;
    if (out != NULL) memset(out, 0, sizeof *out);
    if (world == NULL) return "Graphics is unavailable.";
    if (!isfinite(ox)) return "origin.x must be a finite number.";
    if (!isfinite(oy)) return "origin.y must be a finite number.";
    if (!isfinite(oz)) return "origin.z must be a finite number.";
    if (!isfinite(dx)) return "direction.x must be a finite number.";
    if (!isfinite(dy)) return "direction.y must be a finite number.";
    if (!isfinite(dz)) return "direction.z must be a finite number.";
    length = sqrt(dx * dx + dy * dy + dz * dz);
    if (!(length > 0.0)) return NULL;
    dir_x = dx / length; dir_y = dy / length; dir_z = dz / length;
    bodies = collect_bodies3d(world);
    for (i = 0; i < bodies->len; i++) {
        Body3d *body = &g_array_index(bodies, Body3d, i);
        double distance = 0.0, nx = 0.0, ny = 0.0, nz = 0.0;
        gboolean hit = FALSE;
        if (!layer_allows3d(mask, body->layer)) continue;
        if (body->shape == BODY3D_SPHERE) {
            hit = ray_sphere3d(body, ox, oy, oz, dir_x, dir_y, dir_z, &distance, &nx, &ny, &nz);
        } else if (body->shape == BODY3D_MESH) {
            const GraphicsMesh3d *mesh = body->mesh;
            guint index;
            for (index = 0; mesh != NULL && index + 2 < mesh->index_count; index += 3) {
                double candidate, cnx, cny, cnz;
                if (ray_triangle3d(mesh->positions, mesh->indices[index], mesh->indices[index + 1],
                                   mesh->indices[index + 2], ox, oy, oz, dir_x, dir_y, dir_z,
                                   &candidate, &cnx, &cny, &cnz) &&
                    (!hit || candidate < distance)) {
                    hit = TRUE; distance = candidate; nx = cnx; ny = cny; nz = cnz;
                }
            }
        } else {
            hit = ray_box3d(body, ox, oy, oz, dir_x, dir_y, dir_z, &distance, &nx, &ny, &nz);
        }
        if (!hit) continue;
        if (!found || distance < out->distance) {
            found = TRUE;
            g_free(out->id);
            out->id = g_strdup(body->id);
            out->x = ox + dir_x * distance;
            out->y = oy + dir_y * distance;
            out->z = oz + dir_z * distance;
            out->nx = nx; out->ny = ny; out->nz = nz;
            out->distance = distance;
        }
    }
    g_array_free(bodies, TRUE);
    if (out != NULL) out->hit = found;
    return NULL;
}

const char *graphics_world_set_velocity3d(GraphicsWorld *world, const char *id, double vx, double vy, double vz)
{
    WorldNode *node;
    GraphicsPart *body;
    const char *error;
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "velocity3d", &node);
    if (error != NULL) return error;
    body = find_part_by_type(node, "body3d", FALSE);
    if (body == NULL) return failf(world, "Graphics object '%s' has no body3d.", id);
    if (!isfinite(vx)) return "vx must be a finite number.";
    if (!isfinite(vy)) return "vy must be a finite number.";
    if (!isfinite(vz)) return "vz must be a finite number.";
    body->physics_vx = vx;
    body->physics_vy = vy;
    body->physics_vz = vz;
    return NULL;
}

const char *graphics_world_body_state3d(GraphicsWorld *world, const char *id, GraphicsBodyState3d *out)
{
    WorldNode *node;
    GraphicsPart *body;
    GraphicsPose pose;
    const char *error;
    if (out != NULL) memset(out, 0, sizeof *out);
    if (world == NULL) return "Graphics is unavailable.";
    error = require_node(world, id, "body3d", &node);
    if (error != NULL) return error;
    body = find_part_by_type(node, "body3d", FALSE);
    if (body == NULL) return failf(world, "Graphics object '%s' has no body3d.", id);
    pose = world_pose(world, node);
    if (out != NULL) {
        out->x = pose.x; out->y = pose.y; out->z = pose.z;
        out->vx = body->physics_vx; out->vy = body->physics_vy; out->vz = body->physics_vz;
    }
    return NULL;
}
