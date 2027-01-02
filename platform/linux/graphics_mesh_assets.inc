/* Cooked mesh decode, materials, and skin documents.
 * Compiled when graphics-assets is on. The world still owns the tables.
 */

static void mesh3d_free(gpointer data)
{
    GraphicsMesh3d *mesh = data;
    if (mesh == NULL) return;
    g_free(mesh->positions);
    g_free(mesh->indices);
    g_free(mesh->render_vertices);
    g_free(mesh->render_uvs);
    g_free(mesh);
}

static void material_free(gpointer data)
{
    GraphicsMaterial *material = data;
    if (material == NULL) return;
    g_free(material->shader);
    g_free(material->color);
    g_free(material->albedo);
    g_free(material->blend);
    g_free(material);
}

#if MARINO_CAP_GRAPHICS_ASSETS
static guint32 read_u32(const guint8 *bytes, gsize offset)
{
    return (guint32) bytes[offset] | ((guint32) bytes[offset + 1] << 8) |
        ((guint32) bytes[offset + 2] << 16) | ((guint32) bytes[offset + 3] << 24);
}

static guint16 read_u16(const guint8 *bytes, gsize offset)
{
    return (guint16) ((guint16) bytes[offset] | ((guint16) bytes[offset + 1] << 8));
}

static float read_f32(const guint8 *bytes, gsize offset)
{
    guint32 bits = read_u32(bytes, offset);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static const char *decode_mesh3d(GraphicsWorld *world, const char *path, const guint8 *bytes,
                                 gsize length, GraphicsMesh3d **out)
{
    const char *label = path != NULL ? path : "";
    guint32 vertices, index_count, flags;
    guint stride, index, vertex;
    gsize payload, offset;
    gsize header = 0;
    gboolean normals;
    GraphicsMesh3d *mesh;
    *out = NULL;
    if (bytes == NULL || length < 20 || memcmp(bytes, "MMSH", 4) != 0 ||
        read_u32(bytes, 4) != 1) {
        return failf(world, "Mesh '%s' is not a Marino mesh.", label);
    }
    vertices = read_u32(bytes, 8);
    index_count = read_u32(bytes, 12);
    flags = read_u32(bytes, 16);
    if (vertices == 0 || vertices > 65535 || index_count == 0 || index_count % 3 != 0 ||
        (flags & ~1u) != 0) {
        return failf(world, "Mesh '%s' is not a Marino mesh.", label);
    }
    normals = (flags & 1u) != 0;
    stride = normals ? 32u : 20u;
    payload = (gsize) vertices * stride + (gsize) index_count * 2u;
    if (length == payload + 20u) header = 20;
    else if (length == payload + 24u) header = 24;
    else return failf(world, "Mesh '%s' is not a Marino mesh.", label);
    mesh = g_new0(GraphicsMesh3d, 1);
    mesh->position_count = vertices * 3u;
    mesh->index_count = index_count;
    mesh->positions = g_new0(double, mesh->position_count);
    mesh->indices = g_new0(guint16, index_count);
    mesh->render_vertex_count = index_count;
    mesh->render_vertices = g_new0(float, (gsize) index_count * 6u);
    mesh->render_uvs = g_new0(float, (gsize) index_count * 2u);
    {
        float *source = g_new0(float, (gsize) vertices * 6u);
        float *uvs = g_new0(float, (gsize) vertices * 2u);
        offset = header;
        for (index = 0; index < vertices; index++) {
            int axis;
            for (axis = 0; axis < 3; axis++) {
                float value = read_f32(bytes, offset + (gsize) axis * 4u);
                if (!isfinite(value)) { g_free(source); g_free(uvs); mesh3d_free(mesh); return failf(world, "Mesh '%s' is not a Marino mesh.", label); }
                source[index * 6u + axis] = value;
                mesh->positions[index * 3u + axis] = value;
            }
            if (normals) {
                for (axis = 0; axis < 3; axis++) {
                    float value = read_f32(bytes, offset + 12u + (gsize) axis * 4u);
                    if (!isfinite(value)) { g_free(source); g_free(uvs); mesh3d_free(mesh); return failf(world, "Mesh '%s' is not a Marino mesh.", label); }
                    source[index * 6u + 3u + axis] = value;
                }
            }
            for (axis = 0; axis < 2; axis++) {
                float value = read_f32(bytes, offset + (normals ? 24u : 12u) + (gsize) axis * 4u);
                if (!isfinite(value)) { g_free(source); g_free(uvs); mesh3d_free(mesh); return failf(world, "Mesh '%s' is not a Marino mesh.", label); }
                uvs[index * 2u + axis] = value;
            }
            if (index == 0) {
                mesh->min_x = mesh->max_x = source[0];
                mesh->min_y = mesh->max_y = source[1];
                mesh->min_z = mesh->max_z = source[2];
            } else {
                if (source[index * 6u] < mesh->min_x) mesh->min_x = source[index * 6u];
                if (source[index * 6u] > mesh->max_x) mesh->max_x = source[index * 6u];
                if (source[index * 6u + 1] < mesh->min_y) mesh->min_y = source[index * 6u + 1];
                if (source[index * 6u + 1] > mesh->max_y) mesh->max_y = source[index * 6u + 1];
                if (source[index * 6u + 2] < mesh->min_z) mesh->min_z = source[index * 6u + 2];
                if (source[index * 6u + 2] > mesh->max_z) mesh->max_z = source[index * 6u + 2];
            }
            offset += stride;
        }
        for (index = 0; index < index_count; index++) {
            guint16 value = read_u16(bytes, offset);
            if (value >= vertices) { g_free(source); g_free(uvs); mesh3d_free(mesh); return failf(world, "Mesh '%s' is not a Marino mesh.", label); }
            mesh->indices[index] = value;
            memcpy(&mesh->render_vertices[(gsize) index * 6u], &source[value * 6u], 6u * sizeof(float));
            memcpy(&mesh->render_uvs[(gsize) index * 2u], &uvs[value * 2u], 2u * sizeof(float));
            offset += 2;
        }
        if (!normals) {
            for (index = 0; index + 2 < index_count; index += 3) {
                float *a = &mesh->render_vertices[(gsize) index * 6u];
                float *b = &mesh->render_vertices[(gsize) (index + 1u) * 6u];
                float *c = &mesh->render_vertices[(gsize) (index + 2u) * 6u];
                double ax = b[0] - a[0], ay = b[1] - a[1], az = b[2] - a[2];
                double bx = c[0] - a[0], by = c[1] - a[1], bz = c[2] - a[2];
                double nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
                double length = sqrt(nx * nx + ny * ny + nz * nz);
                if (length > 1e-20) { nx /= length; ny /= length; nz /= length; }
                else { nx = 0; ny = 1; nz = 0; }
                for (vertex = 0; vertex < 3; vertex++) {
                    float *target = &mesh->render_vertices[(gsize) (index + vertex) * 6u];
                    target[3] = (float) nx; target[4] = (float) ny; target[5] = (float) nz;
                }
            }
        }
        g_free(source);
        g_free(uvs);
    }
    *out = mesh;
    return NULL;
}

const char *graphics_world_define_mesh3d_bytes(GraphicsWorld *world, const char *path,
                                               const guint8 *bytes, gsize length)
{
    GraphicsMesh3d *mesh = NULL;
    const char *error;
    if (world == NULL) return "Graphics is unavailable.";
    if (path == NULL || path[0] == '\0') return "mesh requires a path.";
    error = decode_mesh3d(world, path, bytes, length, &mesh);
    if (error != NULL) return error;
    g_hash_table_replace(world->meshes3d, g_strdup(path), mesh);
    return NULL;
}

static const GraphicsMesh3d *mesh3d_lookup(GraphicsWorld *world, const char *path)
{
    GraphicsMesh3d *mesh = NULL;
    gsize length = 0;
    GError *error = NULL;
    char *bytes;
    if (world == NULL || path == NULL || path[0] == '\0') return NULL;
    if (g_hash_table_contains(world->meshes3d, path)) {
        return g_hash_table_lookup(world->meshes3d, path);
    }
    bytes = marino_resource_read(path, &length, &error);
    if (bytes == NULL) {
        g_clear_error(&error);
        g_hash_table_insert(world->meshes3d, g_strdup(path), NULL);
        return NULL;
    }
    if (decode_mesh3d(world, path, (const guint8 *) bytes, length, &mesh) != NULL) mesh = NULL;
    g_free(bytes);
    g_hash_table_insert(world->meshes3d, g_strdup(path), mesh);
    return mesh;
}

const char *graphics_world_define_material(GraphicsWorld *world, const char *path,
                                           const char *json)
{
    JsonParser *parser;
    JsonNode *root;
    JsonObject *object;
    GraphicsMaterial *material;
    const char *shader;
    const char *blend = "opaque";
    const char *color_text = "#ffffff";
    const char *albedo_text = "";
    double cutoff = 0.0;
    char *color;
    const char *error = NULL;
    if (world == NULL) return "Graphics is unavailable.";
    if (path == NULL || path[0] == '\0') return "material requires a path.";
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, json != NULL ? json : "", -1, NULL)) {
        g_object_unref(parser);
        return failf(world, "Material '%s' is not valid JSON.", path);
    }
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return failf(world, "a material must be an object.");
    }
    object = json_node_get_object(root);
    shader = json_object_has_member(object, "shader") ? json_object_get_string_member_with_default(object, "shader", "") : "";
    if (shader == NULL || (g_str_equal(shader, "") && json_object_has_member(object, "shader") && json_node_get_value_type(json_object_get_member(object, "shader")) != G_TYPE_STRING) ||
        (!g_str_equal(shader, "lit") && !g_str_equal(shader, "unlit"))) {
        g_object_unref(parser);
        return failf(world, "shader must be lit or unlit.");
    }
    if (json_object_has_member(object, "blend")) {
        JsonNode *node = json_object_get_member(object, "blend");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) blend = "";
        else blend = json_node_get_string(node);
        if (blend == NULL || (!g_str_equal(blend, "opaque") && !g_str_equal(blend, "alpha"))) {
            g_object_unref(parser);
            return failf(world, "blend must be \"opaque\" or \"alpha\".");
        }
    }
    if (json_object_has_member(object, "cutoff")) {
        JsonNode *node = json_object_get_member(object, "cutoff");
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_DOUBLE) {
            g_object_unref(parser);
            return failf(world, "cutoff must be from 0 through 1.");
        }
        cutoff = json_node_get_double(node);
        if (!isfinite(cutoff) || cutoff < 0.0 || cutoff > 1.0) {
            g_object_unref(parser);
            return failf(world, "cutoff must be from 0 through 1.");
        }
    }
    if (json_object_has_member(object, "color")) {
        JsonNode *node = json_object_get_member(object, "color");
        const char *error_text = NULL;
        if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_STRING) {
            g_object_unref(parser);
            return failf(world, "color must be #RRGGBB or #RRGGBBAA.");
        }
        color = graphics_color_normalize(json_node_get_string(node), &error_text);
        if (color == NULL) {
            g_object_unref(parser);
            return failf(world, "%s", error_text != NULL ? error_text : "color must be #RRGGBB or #RRGGBBAA.");
        }
        g_free(color);
        color_text = json_node_get_string(node);
    }
    if (json_object_has_member(object, "albedo")) {
        JsonNode *node = json_object_get_member(object, "albedo");
        if (JSON_NODE_HOLDS_VALUE(node) && json_node_get_value_type(node) == G_TYPE_STRING)
            albedo_text = json_node_get_string(node);
    }
    material = g_new0(GraphicsMaterial, 1);
    material->shader = g_strdup(shader);
    material->blend = g_strdup(blend);
    material->color = graphics_color_normalize(color_text, &error);
    if (material->color == NULL) {
        g_free(material->shader); g_free(material->blend); g_free(material);
        g_object_unref(parser);
        return failf(world, "%s", error != NULL ? error : "color must be #RRGGBB or #RRGGBBAA.");
    }
    material->albedo = g_strdup(albedo_text != NULL ? albedo_text : "");
    material->cutoff = cutoff;
    g_hash_table_replace(world->materials, g_strdup(path), material);
    g_object_unref(parser);
    return NULL;
}

const GraphicsMaterial *graphics_world_material(GraphicsWorld *world, const char *path)
{
    if (world == NULL || path == NULL || path[0] == '\0') return NULL;
    return g_hash_table_lookup(world->materials, path);
}

const GraphicsMesh3d *graphics_world_mesh(GraphicsWorld *world, const char *path)
{
    if (world == NULL || path == NULL || path[0] == '\0') return NULL;
    return mesh3d_lookup(world, path);
}

const char *graphics_world_define_mesh_meta(GraphicsWorld *world, const char *path, const char *json)
{
    JsonParser *parser;
    JsonNode *root;
    JsonObject *object;
    JsonObject *skin_object;
    JsonArray *bones_array;
    JsonArray *joints_array;
    JsonArray *weights_array;
    GraphicsMeshSkin *skin;
    guint index;
    int count;
    if (world == NULL) return "Graphics is unavailable.";
    if (path == NULL || json == NULL) return NULL;
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, json, -1, NULL)) {
        g_object_unref(parser);
        return NULL;
    }
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return NULL;
    }
    object = json_node_get_object(root);
    if (!json_object_has_member(object, "skin") ||
        !JSON_NODE_HOLDS_OBJECT(json_object_get_member(object, "skin"))) {
        g_object_unref(parser);
        return NULL;
    }
    skin_object = json_node_get_object(json_object_get_member(object, "skin"));
    bones_array = json_object_has_member(skin_object, "bones") &&
        JSON_NODE_HOLDS_ARRAY(json_object_get_member(skin_object, "bones"))
        ? json_node_get_array(json_object_get_member(skin_object, "bones")) : NULL;
    if (bones_array != NULL && json_array_get_length(bones_array) > 64) {
        const char *message = failf(world, "Skin '%s' exceeds 64 bones.", path);
        g_object_unref(parser);
        return message;
    }
    skin = g_new0(GraphicsMeshSkin, 1);
    skin->bones = g_ptr_array_new();
    if (bones_array != NULL) {
        for (index = 0; index < json_array_get_length(bones_array); index++) {
            JsonNode *bone_node = json_array_get_element(bones_array, index);
            GraphicsSkinBone *bone = g_new0(GraphicsSkinBone, 1);
            JsonObject *bone_object = bone_node != NULL && JSON_NODE_HOLDS_OBJECT(bone_node)
                ? json_node_get_object(bone_node) : NULL;
            json_double_array16(bone_object != NULL && json_object_has_member(bone_object, "inverseBind")
                ? json_object_get_member(bone_object, "inverseBind") : NULL, bone->inverse_bind);
            g_ptr_array_add(skin->bones, bone);
        }
    }
    joints_array = json_object_has_member(skin_object, "joints") &&
        JSON_NODE_HOLDS_ARRAY(json_object_get_member(skin_object, "joints"))
        ? json_node_get_array(json_object_get_member(skin_object, "joints")) : NULL;
    weights_array = json_object_has_member(skin_object, "weights") &&
        JSON_NODE_HOLDS_ARRAY(json_object_get_member(skin_object, "weights"))
        ? json_node_get_array(json_object_get_member(skin_object, "weights")) : NULL;
    count = joints_array != NULL ? (int) json_array_get_length(joints_array) : 0;
    if (weights_array != NULL && (int) json_array_get_length(weights_array) > count) count = (int) json_array_get_length(weights_array);
    skin->vertex_count = count;
    skin->joints = g_new0(int, (gsize) (count > 0 ? count : 1) * 4u);
    skin->weights = g_new0(double, (gsize) (count > 0 ? count : 1) * 4u);
    for (index = 0; index < (guint) count; index++) {
        int channel;
        JsonNode *jnode = joints_array != NULL && index < json_array_get_length(joints_array)
            ? json_array_get_element(joints_array, index) : NULL;
        JsonNode *wnode = weights_array != NULL && index < json_array_get_length(weights_array)
            ? json_array_get_element(weights_array, index) : NULL;
        JsonArray *ja = jnode != NULL && JSON_NODE_HOLDS_ARRAY(jnode) ? json_node_get_array(jnode) : NULL;
        JsonArray *wa = wnode != NULL && JSON_NODE_HOLDS_ARRAY(wnode) ? json_node_get_array(wnode) : NULL;
        for (channel = 0; channel < 4; channel++) {
            skin->joints[index * 4 + channel] = ja != NULL && (guint) channel < json_array_get_length(ja)
                ? (int) json_array_get_int_element(ja, (guint) channel) : 0;
            skin->weights[index * 4 + channel] = wa != NULL && (guint) channel < json_array_get_length(wa)
                ? json_array_get_double_element(wa, (guint) channel) : (channel == 0 ? 1.0 : 0.0);
        }
    }
    g_hash_table_replace(world->mesh_skins, g_strdup(path), skin);
    g_object_unref(parser);
    return NULL;
}

#else
static const GraphicsMesh3d *mesh3d_lookup(GraphicsWorld *world, const char *path)
{
    (void) world;
    (void) path;
    return NULL;
}

const char *graphics_world_define_mesh3d_bytes(GraphicsWorld *world, const char *path,
                                               const guint8 *bytes, gsize length)
{
    (void) world;
    (void) path;
    (void) bytes;
    (void) length;
    return "Mesh assets are not in this build.";
}

const char *graphics_world_define_mesh_meta(GraphicsWorld *world, const char *path, const char *json)
{
    (void) world;
    (void) path;
    (void) json;
    return "Mesh assets are not in this build.";
}

const char *graphics_world_define_material(GraphicsWorld *world, const char *path, const char *json)
{
    (void) world;
    (void) path;
    (void) json;
    return "Mesh assets are not in this build.";
}

const GraphicsMaterial *graphics_world_material(GraphicsWorld *world, const char *path)
{
    (void) world;
    (void) path;
    return NULL;
}

const GraphicsMesh3d *graphics_world_mesh(GraphicsWorld *world, const char *path)
{
    (void) world;
    (void) path;
    return NULL;
}
#endif
