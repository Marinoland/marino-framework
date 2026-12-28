#include <epoxy/gl.h>

#include "graphics_view.h"
#include "graphics_scene.h"
#include "graphics_world.h"
#include "embedded_resources.h"
#include "input_snapshot.h"

#include <stdlib.h>

#include <gdk/gdktexturedownloader.h>
#include <json-glib/json-glib.h>
#include <math.h>
#include <string.h>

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

typedef struct {
    char *id;
    gboolean mesh;
    double x, y, z;
    double width, height, depth;
    double rotation, rotation_x, rotation_y, rotation_z;
    double anchor_x, anchor_y;
    gboolean circle;
    gboolean enabled;
    char *tag;
    int layer;
    float color[4];
    char *image;
    float u0, v0, u1, v1;
} GraphicsNode;

typedef struct {
    int width;
    int height;
    guint8 *pixels;
    GLuint texture;
    gboolean nearest;
    gboolean repeat;
} SpriteImage;

struct _GraphicsView {
    GtkWidget *area;
    char *id;
    char *scene;
    gboolean scene_loaded;
    GHashTable *nodes;
    GPtrArray *order;
    double camera_x, camera_y, camera_z;
    double target_x, target_y, target_z;
    double fov;
    float clear_color[4];
    gboolean failed;
    gboolean reported;
    gboolean animating;
    gboolean ready;
    gboolean dead;
    gint64 start_usec;
    GraphicsFrameHandler frame;
    GraphicsPointerHandler pointer;
    GraphicsReportHandler report;
    gpointer handler_data;
    GDestroyNotify handler_destroy;
    GLuint sprite_program;
    GLuint mesh_program;
    GLuint quad_buffer;
    GLuint quad_vao;
    GLuint box_buffer;
    GLuint box_vao;
    GLint sprite_resolution;
    GLint sprite_rect;
    GLint sprite_anchor;
    GLint sprite_rotation;
    GLint sprite_scale;
    GLint sprite_color;
    GLint sprite_circle;
    GLint sprite_image;
    GLint sprite_uv;
    GLuint white_texture;
    GHashTable *images;
    GLint mesh_mvp;
    GLint mesh_model;
    GLint mesh_color;
};

static GHashTable *views = NULL;

static const char *SPRITE_VS_GL =
    "#version 330 core\n"
    "layout(location = 0) in vec2 a_corner;\n"
    "uniform vec2 u_resolution;\n"
    "uniform vec4 u_rect;\n"
    "uniform vec2 u_anchor;\n"
    "uniform float u_rotation;\n"
    "uniform float u_scale;\n"
    "uniform vec4 u_uv;\n"
    "out vec2 v_uv;\n"
    "out vec2 v_local;\n"
    "void main() {\n"
    "  vec2 local = (a_corner - u_anchor) * u_rect.zw;\n"
    "  float c = cos(u_rotation);\n"
    "  float s = sin(u_rotation);\n"
    "  vec2 rotated = vec2(c * local.x - s * local.y, s * local.x + c * local.y);\n"
    "  vec2 pixel = (u_rect.xy + rotated) * u_scale;\n"
    "  vec2 clip = vec2(pixel.x / u_resolution.x * 2.0 - 1.0,\n"
    "                   1.0 - pixel.y / u_resolution.y * 2.0);\n"
    "  gl_Position = vec4(clip, 0.0, 1.0);\n"
    "  v_local = a_corner;\n"
    "  v_uv = mix(u_uv.xy, u_uv.zw, a_corner);\n"
    "}\n";

static const char *SPRITE_FS_GL =
    "#version 330 core\n"
    "uniform sampler2D u_image;\n"
    "uniform vec4 u_color;\n"
    "uniform float u_circle;\n"
    "in vec2 v_uv;\n"
    "in vec2 v_local;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "  if (u_circle > 0.5) {\n"
    "    vec2 d = v_local - vec2(0.5);\n"
    "    if (dot(d, d) > 0.25) discard;\n"
    "  }\n"
    "  fragColor = u_color * texture(u_image, v_uv);\n"
    "}\n";

static const char *MESH_VS_GL =
    "#version 330 core\n"
    "layout(location = 0) in vec3 a_position;\n"
    "layout(location = 1) in vec3 a_normal;\n"
    "uniform mat4 u_mvp;\n"
    "uniform mat4 u_model;\n"
    "out vec3 v_normal;\n"
    "void main() {\n"
    "  gl_Position = u_mvp * vec4(a_position, 1.0);\n"
    "  v_normal = mat3(u_model) * a_normal;\n"
    "}\n";

static const char *MESH_FS_GL =
    "#version 330 core\n"
    "uniform vec4 u_color;\n"
    "in vec3 v_normal;\n"
    "out vec4 fragColor;\n"
    "float marinoPointAttenuation(float distance, float range) {\n"
    "  return 1.0 / (1.0 + (distance * distance) / (range * range));\n"
    "}\n"
    "void main() {\n"
    "  vec3 normal = normalize(v_normal);\n"
    "  vec3 light = normalize(vec3(0.4, 0.8, 0.5));\n"
    "  float shade = 0.25 + 0.75 * max(dot(normal, light), 0.0);\n"
    "  fragColor = vec4(u_color.rgb * shade, u_color.a);\n"
    "}\n";

static const char *SPRITE_VS_ES =
    "#version 300 es\n"
    "layout(location = 0) in vec2 a_corner;\n"
    "uniform vec2 u_resolution;\n"
    "uniform vec4 u_rect;\n"
    "uniform vec2 u_anchor;\n"
    "uniform float u_rotation;\n"
    "uniform float u_scale;\n"
    "uniform vec4 u_uv;\n"
    "out vec2 v_uv;\n"
    "out vec2 v_local;\n"
    "void main() {\n"
    "  vec2 local = (a_corner - u_anchor) * u_rect.zw;\n"
    "  float c = cos(u_rotation);\n"
    "  float s = sin(u_rotation);\n"
    "  vec2 rotated = vec2(c * local.x - s * local.y, s * local.x + c * local.y);\n"
    "  vec2 pixel = (u_rect.xy + rotated) * u_scale;\n"
    "  vec2 clip = vec2(pixel.x / u_resolution.x * 2.0 - 1.0,\n"
    "                   1.0 - pixel.y / u_resolution.y * 2.0);\n"
    "  gl_Position = vec4(clip, 0.0, 1.0);\n"
    "  v_local = a_corner;\n"
    "  v_uv = mix(u_uv.xy, u_uv.zw, a_corner);\n"
    "}\n";

static const char *SPRITE_FS_ES =
    "#version 300 es\n"
    "precision mediump float;\n"
    "uniform sampler2D u_image;\n"
    "uniform vec4 u_color;\n"
    "uniform float u_circle;\n"
    "in vec2 v_uv;\n"
    "in vec2 v_local;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "  if (u_circle > 0.5) {\n"
    "    vec2 d = v_local - vec2(0.5);\n"
    "    if (dot(d, d) > 0.25) discard;\n"
    "  }\n"
    "  fragColor = u_color * texture(u_image, v_uv);\n"
    "}\n";

static const char *MESH_VS_ES =
    "#version 300 es\n"
    "layout(location = 0) in vec3 a_position;\n"
    "layout(location = 1) in vec3 a_normal;\n"
    "uniform mat4 u_mvp;\n"
    "uniform mat4 u_model;\n"
    "out vec3 v_normal;\n"
    "void main() {\n"
    "  gl_Position = u_mvp * vec4(a_position, 1.0);\n"
    "  v_normal = mat3(u_model) * a_normal;\n"
    "}\n";

static const char *MESH_FS_ES =
    "#version 300 es\n"
    "precision mediump float;\n"
    "uniform vec4 u_color;\n"
    "in vec3 v_normal;\n"
    "out vec4 fragColor;\n"
    "float marinoPointAttenuation(float distance, float range) {\n"
    "  return 1.0 / (1.0 + (distance * distance) / (range * range));\n"
    "}\n"
    "void main() {\n"
    "  vec3 normal = normalize(v_normal);\n"
    "  vec3 light = normalize(vec3(0.4, 0.8, 0.5));\n"
    "  float shade = 0.25 + 0.75 * max(dot(normal, light), 0.0);\n"
    "  fragColor = vec4(u_color.rgb * shade, u_color.a);\n"
    "}\n";

static void identity(float m[16])
{
    memset(m, 0, sizeof(float) * 16);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static void multiply(float out[16], const float left[16], const float right[16])
{
    for (int column = 0; column < 4; column++) {
        for (int row = 0; row < 4; row++) {
            out[column * 4 + row] =
                left[row] * right[column * 4] +
                left[4 + row] * right[column * 4 + 1] +
                left[8 + row] * right[column * 4 + 2] +
                left[12 + row] * right[column * 4 + 3];
        }
    }
}

static void translation(float m[16], double x, double y, double z)
{
    identity(m);
    m[12] = (float) x;
    m[13] = (float) y;
    m[14] = (float) z;
}

static void scaling(float m[16], double x, double y, double z)
{
    identity(m);
    m[0] = (float) x;
    m[5] = (float) y;
    m[10] = (float) z;
}

static void rotation_x(float m[16], double degrees)
{
    double radians = degrees * G_PI / 180.0;
    float c = (float) cos(radians);
    float s = (float) sin(radians);
    identity(m);
    m[5] = c;
    m[6] = s;
    m[9] = -s;
    m[10] = c;
}

static void rotation_y(float m[16], double degrees)
{
    double radians = degrees * G_PI / 180.0;
    float c = (float) cos(radians);
    float s = (float) sin(radians);
    identity(m);
    m[0] = c;
    m[2] = -s;
    m[8] = s;
    m[10] = c;
}

static void rotation_z(float m[16], double degrees)
{
    double radians = degrees * G_PI / 180.0;
    float c = (float) cos(radians);
    float s = (float) sin(radians);
    identity(m);
    m[0] = c;
    m[1] = s;
    m[4] = -s;
    m[5] = c;
}

static gboolean look_at(float m[16], double ex, double ey, double ez,
                        double tx, double ty, double tz, const char **error)
{
    double fx = tx - ex;
    double fy = ty - ey;
    double fz = tz - ez;
    double length = hypot(fx, hypot(fy, fz));
    if (length < 1e-8) {
        *error = "The camera position and target must differ.";
        return FALSE;
    }
    fx /= length;
    fy /= length;
    fz /= length;
    double sx = fy * 0.0 - fz * 1.0;
    double sy = fz * 0.0 - fx * 0.0;
    double sz = fx * 1.0 - fy * 0.0;
    double side = hypot(sx, hypot(sy, sz));
    if (side < 1e-6) {
        *error = "The camera cannot look straight along the vertical axis.";
        return FALSE;
    }
    sx /= side;
    sy /= side;
    sz /= side;
    double ux = sy * fz - sz * fy;
    double uy = sz * fx - sx * fz;
    double uz = sx * fy - sy * fx;
    identity(m);
    m[0] = (float) sx;
    m[1] = (float) ux;
    m[2] = (float) -fx;
    m[4] = (float) sy;
    m[5] = (float) uy;
    m[6] = (float) -fy;
    m[8] = (float) sz;
    m[9] = (float) uz;
    m[10] = (float) -fz;
    m[12] = (float) -(sx * ex + sy * ey + sz * ez);
    m[13] = (float) -(ux * ex + uy * ey + uz * ez);
    m[14] = (float) (fx * ex + fy * ey + fz * ez);
    return TRUE;
}

static void perspective(float m[16], double fov, double aspect, double near, double far)
{
    double f = 1.0 / tan((fov * G_PI / 180.0) / 2.0);
    memset(m, 0, sizeof(float) * 16);
    m[0] = (float) (f / aspect);
    m[5] = (float) f;
    m[10] = (float) ((far + near) / (near - far));
    m[11] = -1.0f;
    m[14] = (float) ((2.0 * far * near) / (near - far));
}

static const char *camera_error(double ex, double ey, double ez,
                                double tx, double ty, double tz, double fov)
{
    float ignored[16];
    const char *error = NULL;
    if (!(fov > 0.0 && fov < 180.0)) {
        return "fov must be between 0 and 180 degrees.";
    }
    if (!look_at(ignored, ex, ey, ez, tx, ty, tz, &error)) {
        return error;
    }
    return NULL;
}

static void parse_background(const char *background, float color[4])
{
    unsigned rgb = 0;
    color[0] = 16.0f / 255.0f;
    color[1] = 20.0f / 255.0f;
    color[2] = 24.0f / 255.0f;
    color[3] = 1.0f;
    if (background == NULL || background[0] != '#' || strlen(background) != 7) {
        return;
    }
    if (sscanf(background + 1, "%06x", &rgb) != 1) {
        return;
    }
    color[0] = ((rgb >> 16) & 0xff) / 255.0f;
    color[1] = ((rgb >> 8) & 0xff) / 255.0f;
    color[2] = (rgb & 0xff) / 255.0f;
}

static char image_error[512];

static const char *image_failure(const char *message)
{
    g_strlcpy(image_error, message != NULL ? message : "image must be a JPEG, PNG, or GIF file.",
              sizeof image_error);
    return image_error;
}

static gboolean image_extension(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (dot == NULL) return FALSE;
    return g_ascii_strcasecmp(dot, ".png") == 0 ||
        g_ascii_strcasecmp(dot, ".jpg") == 0 ||
        g_ascii_strcasecmp(dot, ".jpeg") == 0 ||
        g_ascii_strcasecmp(dot, ".gif") == 0;
}

static void free_sprite_image(gpointer data)
{
    SpriteImage *image = data;
    g_free(image->pixels);
    g_free(image);
}

static SpriteImage *decode_image(const char *path, const char **error)
{
    GError *gerror = NULL;
    gsize length = 0;
    char *file_bytes;
    GBytes *encoded;
    GdkTexture *texture;
    GdkTextureDownloader *downloader;
    GBytes *downloaded;
    gsize stride = 0;
    int width;
    int height;
    const guint8 *source;
    SpriteImage *image;
    int y;
    *error = NULL;
    file_bytes = marino_resource_read(path, &length, &gerror);
    if (file_bytes == NULL) {
        *error = image_failure(gerror != NULL ? gerror->message : NULL);
        g_clear_error(&gerror);
        return NULL;
    }
    encoded = g_bytes_new_take(file_bytes, length);
    texture = gdk_texture_new_from_bytes(encoded, &gerror);
    g_bytes_unref(encoded);
    if (texture == NULL) {
        *error = image_failure("image must be a JPEG, PNG, or GIF file.");
        g_clear_error(&gerror);
        return NULL;
    }
    width = gdk_texture_get_width(texture);
    height = gdk_texture_get_height(texture);
    downloader = gdk_texture_downloader_new(texture);
    gdk_texture_downloader_set_format(downloader, GDK_MEMORY_R8G8B8A8);
    downloaded = gdk_texture_downloader_download_bytes(downloader, &stride);
    gdk_texture_downloader_free(downloader);
    g_object_unref(texture);
    if (downloaded == NULL || width < 1 || height < 1 || stride < (gsize) width * 4) {
        if (downloaded != NULL) g_bytes_unref(downloaded);
        *error = image_failure("image must be a JPEG, PNG, or GIF file.");
        return NULL;
    }
    source = g_bytes_get_data(downloaded, NULL);
    image = g_new0(SpriteImage, 1);
    image->width = width;
    image->height = height;
    image->pixels = g_malloc((gsize) width * (gsize) height * 4);
    for (y = 0; y < height; y++) {
        memcpy(image->pixels + (gsize) y * (gsize) width * 4,
               source + (gsize) y * stride,
               (gsize) width * 4);
    }
    g_bytes_unref(downloaded);
    return image;
}

static char *sprite_error = NULL;

static const char *sprite_missing(const char *name, const char *path)
{
    g_free(sprite_error);
    sprite_error = g_strdup_printf("Sprite '%s' was not found in '%s'.",
                                   name != NULL ? name : "",
                                   path != NULL ? path : "");
    return sprite_error;
}

static gboolean json_string_member(JsonObject *object, const char *name, const char **value)
{
    JsonNode *node;
    if (object == NULL || !json_object_has_member(object, name)) return FALSE;
    node = json_object_get_member(object, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_STRING) {
        return FALSE;
    }
    *value = json_node_get_string(node);
    return *value != NULL;
}

static gboolean json_finite_number(JsonObject *object, const char *name, double *value)
{
    JsonNode *node;
    GType type;
    if (object == NULL || !json_object_has_member(object, name)) return FALSE;
    node = json_object_get_member(object, name);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return FALSE;
    type = json_node_get_value_type(node);
    if (type != G_TYPE_DOUBLE && type != G_TYPE_INT64) return FALSE;
    *value = json_node_get_double(node);
    return isfinite(*value);
}

static JsonObject *import_document(const char *normalized)
{
    char *path;
    char *text;
    GError *error = NULL;
    JsonParser *parser;
    JsonNode *root;
    JsonObject *object;
    path = g_strdup_printf("imported/%s.json", normalized);
    text = marino_resource_read(path, NULL, &error);
    g_free(path);
    if (text == NULL) {
        g_clear_error(&error);
        return NULL;
    }
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, text, -1, NULL)) {
        g_free(text);
        g_object_unref(parser);
        return NULL;
    }
    g_free(text);
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return NULL;
    }
    object = json_object_ref(json_node_get_object(root));
    g_object_unref(parser);
    return object;
}

static void sampling_from_json(JsonObject *document, gboolean *nearest, gboolean *repeat)
{
    const char *filter = NULL;
    const char *wrap = NULL;
    *nearest = FALSE;
    *repeat = FALSE;
    if (document == NULL) return;
    if (json_string_member(document, "filter", &filter) && g_str_equal(filter, "nearest")) {
        *nearest = TRUE;
    }
    if (json_string_member(document, "wrap", &wrap) && g_str_equal(wrap, "repeat")) {
        *repeat = TRUE;
    }
}

static gboolean object_rect(JsonObject *object, float *u0, float *v0, float *u1, float *v1)
{
    double a, b, c, d;
    if (!json_finite_number(object, "u0", &a) || !json_finite_number(object, "v0", &b) ||
        !json_finite_number(object, "u1", &c) || !json_finite_number(object, "v1", &d)) {
        return FALSE;
    }
    *u0 = (float) a;
    *v0 = (float) b;
    *u1 = (float) c;
    *v1 = (float) d;
    return TRUE;
}

static gboolean table_rect(JsonObject *table, const char *key, float *u0, float *v0,
                           float *u1, float *v1)
{
    JsonNode *node;
    if (table == NULL || key == NULL || key[0] == '\0' || !json_object_has_member(table, key)) {
        return FALSE;
    }
    node = json_object_get_member(table, key);
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) return FALSE;
    return object_rect(json_node_get_object(node), u0, v0, u1, v1);
}

static gboolean lookup_sprite(JsonObject *document, const char *raw_key, const char *normalized_key,
                              const char *name, float *u0, float *v0, float *u1, float *v1)
{
    gboolean found = FALSE;
    if (document == NULL || name == NULL) return FALSE;
    if (json_object_has_member(document, "sprites")) {
        JsonNode *node = json_object_get_member(document, "sprites");
        if (node != NULL && JSON_NODE_HOLDS_ARRAY(node)) {
            JsonArray *sprites = json_node_get_array(node);
            guint index;
            for (index = 0; index < json_array_get_length(sprites); index++) {
                JsonNode *item = json_array_get_element(sprites, index);
                JsonObject *sprite;
                const char *sprite_name = NULL;
                float a, b, c, d;
                if (item == NULL || !JSON_NODE_HOLDS_OBJECT(item)) continue;
                sprite = json_node_get_object(item);
                if (!json_string_member(sprite, "name", &sprite_name) ||
                    !g_str_equal(sprite_name, name)) {
                    continue;
                }
                if (!object_rect(sprite, &a, &b, &c, &d)) continue;
                *u0 = a;
                *v0 = b;
                *u1 = c;
                *v1 = d;
                found = TRUE;
            }
        }
    }
    if (found) return TRUE;
    if (json_object_has_member(document, "table")) {
        JsonNode *node = json_object_get_member(document, "table");
        JsonObject *table;
        if (node != NULL && JSON_NODE_HOLDS_OBJECT(node)) {
            table = json_node_get_object(node);
            if (table_rect(table, raw_key, u0, v0, u1, v1)) return TRUE;
            if (normalized_key != NULL &&
                (raw_key == NULL || !g_str_equal(raw_key, normalized_key)) &&
                table_rect(table, normalized_key, u0, v0, u1, v1)) {
                return TRUE;
            }
        }
    }
    return FALSE;
}

static const char *ensure_image(GraphicsView *view, const char *raw, char **owned_path,
                                float *u0, float *v0, float *u1, float *v1)
{
    GError *gerror = NULL;
    const char *hash;
    char *file_raw = NULL;
    const char *sprite_name = NULL;
    char *normalized = NULL;
    const char *error = NULL;
    SpriteImage *image;
    JsonObject *document = NULL;
    char *normalized_key = NULL;
    *owned_path = NULL;
    *u0 = 0.0f;
    *v0 = 0.0f;
    *u1 = 1.0f;
    *v1 = 1.0f;
    if (raw == NULL || raw[0] == '\0') return NULL;
    hash = strchr(raw, '#');
    if (hash != NULL) {
        file_raw = g_strndup(raw, (gsize) (hash - raw));
        sprite_name = hash + 1;
    } else {
        file_raw = g_strdup(raw);
    }
    normalized = marino_resource_normalize(file_raw, &gerror);
    if (normalized == NULL) {
        error = image_failure(gerror != NULL ? gerror->message : NULL);
        g_clear_error(&gerror);
        g_free(file_raw);
        return error;
    }
    if (!image_extension(normalized)) {
        g_free(normalized);
        g_free(file_raw);
        return "image must be a JPEG, PNG, or GIF file.";
    }
    if (!g_hash_table_contains(view->images, normalized)) {
        image = decode_image(normalized, &error);
        if (image == NULL) {
            g_free(normalized);
            g_free(file_raw);
            return error;
        }
        g_hash_table_insert(view->images, g_strdup(normalized), image);
    }
    image = g_hash_table_lookup(view->images, normalized);
    document = import_document(normalized);
    if (image != NULL && image->texture == 0) {
        sampling_from_json(document, &image->nearest, &image->repeat);
    }
    if (sprite_name != NULL) {
        normalized_key = g_strdup_printf("%s#%s", normalized, sprite_name);
        if (!lookup_sprite(document, raw, normalized_key, sprite_name, u0, v0, u1, v1)) {
            error = sprite_missing(sprite_name, file_raw);
            g_free(normalized_key);
            g_free(normalized);
            g_free(file_raw);
            if (document != NULL) json_object_unref(document);
            return error;
        }
        g_free(normalized_key);
    }
    if (document != NULL) json_object_unref(document);
    g_free(file_raw);
    *owned_path = normalized;
    return NULL;
}

static void texture_params(gboolean nearest, gboolean repeat)
{
    GLenum sampling = nearest ? GL_NEAREST : GL_LINEAR;
    GLenum edge = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, sampling);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, sampling);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, edge);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, edge);
}

static GLuint upload_texture(const guint8 *pixels, int width, int height,
                             gboolean nearest, gboolean repeat)
{
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    texture_params(nearest, repeat);
    return texture;
}

static GLuint sprite_texture(GraphicsView *view, const char *path)
{
    SpriteImage *image;
    if (path == NULL || path[0] == '\0') return view->white_texture;
    image = g_hash_table_lookup(view->images, path);
    if (image == NULL) return view->white_texture;
    if (image->texture == 0) {
        image->texture = upload_texture(image->pixels, image->width, image->height,
                                         image->nearest, image->repeat);
    }
    return image->texture;
}

static void free_node(gpointer data)
{
    GraphicsNode *node = data;
    g_free(node->id);
    g_free(node->tag);
    g_free(node->image);
    g_free(node);
}

static void invalidate(GraphicsView *view)
{
    if (view->area != NULL && !view->dead) {
        gtk_gl_area_queue_render(GTK_GL_AREA(view->area));
    }
}

static GraphicsNode *require_node(GraphicsView *view, const char *id, const char **error)
{
    GraphicsNode *node;
    if (id == NULL || id[0] == '\0') {
        *error = "set requires a graphics object id.";
        return NULL;
    }
    node = g_hash_table_lookup(view->nodes, id);
    if (node == NULL) {
        *error = "No graphics object with that id.";
        return NULL;
    }
    return node;
}

static const char *reject_size(double value, const char *name)
{
    if (!(value > 0.0) || !isfinite(value)) {
        if (g_str_equal(name, "width")) return "width must be greater than 0.";
        if (g_str_equal(name, "height")) return "height must be greater than 0.";
        return "depth must be greater than 0.";
    }
    return NULL;
}

static const char *duplicate_id(GraphicsView *view, const char *id)
{
    if (id == NULL || id[0] == '\0') {
        return "A graphics object requires a non-empty id.";
    }
    if (g_hash_table_contains(view->nodes, id)) {
        return "A graphics object with that id already exists.";
    }
    return NULL;
}

const char *graphics_view_sprite(GraphicsView *view, const GraphicsDesc *desc)
{
    const char *error;
    GraphicsNode *node;
    if (view == NULL || view->dead) return "Graphics is unavailable.";
    if (view->failed) return "Graphics is unavailable.";
    error = duplicate_id(view, desc->id);
    if (error != NULL) return error;
    error = reject_size(desc->width, "width");
    if (error == NULL) error = reject_size(desc->height, "height");
    if (error != NULL) return error;
    node = g_new0(GraphicsNode, 1);
    node->id = g_strdup(desc->id);
    node->mesh = FALSE;
    node->x = desc->x;
    node->y = desc->y;
    node->width = desc->width;
    node->height = desc->height;
    node->rotation = desc->rotation;
    node->anchor_x = desc->anchor_x;
    node->anchor_y = desc->anchor_y;
    node->circle = desc->circle;
    node->enabled = (desc->fields & GRAPHICS_ENABLED) ? desc->enabled : TRUE;
    node->tag = g_strdup((desc->fields & GRAPHICS_TAG) && desc->tag != NULL ? desc->tag : "");
    node->layer = (desc->fields & GRAPHICS_LAYER) ? desc->layer : 0;
    node->u1 = 1.0f;
    node->v1 = 1.0f;
    memcpy(node->color, desc->color, sizeof node->color);
    error = ensure_image(view, desc->image, &node->image, &node->u0, &node->v0, &node->u1, &node->v1);
    if (error != NULL) {
        g_free(node->id);
        g_free(node->tag);
        g_free(node);
        return error;
    }
    g_hash_table_insert(view->nodes, node->id, node);
    g_ptr_array_add(view->order, node);
    invalidate(view);
    return NULL;
}

const char *graphics_view_mesh(GraphicsView *view, const GraphicsDesc *desc)
{
    const char *error;
    GraphicsNode *node;
    if (view == NULL || view->dead || view->failed) return "Graphics is unavailable.";
    if (desc->shape != NULL && !shape_known(desc->shape)) {
        return "shape must be box, sphere, plane, quad, capsule, or cylinder.";
    }
    error = duplicate_id(view, desc->id);
    if (error != NULL) return error;
    error = reject_size(desc->width, "width");
    if (error == NULL) error = reject_size(desc->height, "height");
    if (error == NULL) error = reject_size(desc->depth, "depth");
    if (error != NULL) return error;
    node = g_new0(GraphicsNode, 1);
    node->id = g_strdup(desc->id);
    node->mesh = TRUE;
    node->x = desc->x;
    node->y = desc->y;
    node->z = desc->z;
    node->width = desc->width;
    node->height = desc->height;
    node->depth = desc->depth;
    node->rotation_x = desc->rotation_x;
    node->rotation_y = desc->rotation_y;
    node->rotation_z = desc->rotation_z;
    node->enabled = (desc->fields & GRAPHICS_ENABLED) ? desc->enabled : TRUE;
    node->tag = g_strdup((desc->fields & GRAPHICS_TAG) && desc->tag != NULL ? desc->tag : "");
    node->layer = (desc->fields & GRAPHICS_LAYER) ? desc->layer : 0;
    node->u1 = 1.0f;
    node->v1 = 1.0f;
    memcpy(node->color, desc->color, sizeof node->color);
    g_hash_table_insert(view->nodes, node->id, node);
    g_ptr_array_add(view->order, node);
    invalidate(view);
    return NULL;
}

const char *graphics_view_camera(GraphicsView *view, const GraphicsDesc *desc)
{
    double x, y, z, tx, ty, tz, fov;
    const char *error;
    if (view == NULL || view->dead || view->failed) return "Graphics is unavailable.";
    x = (desc->fields & GRAPHICS_X) ? desc->x : view->camera_x;
    y = (desc->fields & GRAPHICS_Y) ? desc->y : view->camera_y;
    z = (desc->fields & GRAPHICS_Z) ? desc->z : view->camera_z;
    tx = (desc->fields & GRAPHICS_ROTATION_X) ? desc->rotation_x : view->target_x;
    ty = (desc->fields & GRAPHICS_ROTATION_Y) ? desc->rotation_y : view->target_y;
    tz = (desc->fields & GRAPHICS_ROTATION_Z) ? desc->rotation_z : view->target_z;
    fov = (desc->fields & GRAPHICS_ROTATION) ? desc->rotation : view->fov;
    error = camera_error(x, y, z, tx, ty, tz, fov);
    if (error != NULL) return error;
    view->camera_x = x;
    view->camera_y = y;
    view->camera_z = z;
    view->target_x = tx;
    view->target_y = ty;
    view->target_z = tz;
    view->fov = fov;
    invalidate(view);
    return NULL;
}

const char *graphics_view_set(GraphicsView *view, const char *id, const GraphicsDesc *desc)
{
    GraphicsNode *node;
    const char *error = NULL;
    double width, height, depth;
    if (view == NULL || view->dead || view->failed) return "Graphics is unavailable.";
    node = require_node(view, id, &error);
    if (node == NULL) return error;
    width = (desc->fields & GRAPHICS_WIDTH) ? desc->width : node->width;
    height = (desc->fields & GRAPHICS_HEIGHT) ? desc->height : node->height;
    depth = (desc->fields & GRAPHICS_DEPTH) ? desc->depth : node->depth;
    if (desc->fields & GRAPHICS_WIDTH) error = reject_size(width, "width");
    if (error == NULL && (desc->fields & GRAPHICS_HEIGHT)) error = reject_size(height, "height");
    if (error == NULL && node->mesh && (desc->fields & GRAPHICS_DEPTH)) {
        error = reject_size(depth, "depth");
    }
    if (error != NULL) return error;
    if (!node->mesh && (desc->fields & GRAPHICS_IMAGE)) {
        char *image_path = NULL;
        float u0 = 0.0f;
        float v0 = 0.0f;
        float u1 = 1.0f;
        float v1 = 1.0f;
        error = ensure_image(view, desc->image, &image_path, &u0, &v0, &u1, &v1);
        if (error != NULL) return error;
        g_free(node->image);
        node->image = image_path;
        node->u0 = u0;
        node->v0 = v0;
        node->u1 = u1;
        node->v1 = v1;
    }
    if (!node->mesh) {
        if (desc->fields & GRAPHICS_X) node->x = desc->x;
        if (desc->fields & GRAPHICS_Y) node->y = desc->y;
        if (desc->fields & GRAPHICS_ROTATION) node->rotation = desc->rotation;
        if (desc->fields & GRAPHICS_ANCHOR_X) node->anchor_x = desc->anchor_x;
        if (desc->fields & GRAPHICS_ANCHOR_Y) node->anchor_y = desc->anchor_y;
        if (desc->fields & GRAPHICS_CIRCLE) node->circle = desc->circle;
        if (desc->fields & GRAPHICS_WIDTH) node->width = width;
        if (desc->fields & GRAPHICS_HEIGHT) node->height = height;
    } else {
        if (desc->fields & GRAPHICS_X) node->x = desc->x;
        if (desc->fields & GRAPHICS_Y) node->y = desc->y;
        if (desc->fields & GRAPHICS_Z) node->z = desc->z;
        if (desc->fields & GRAPHICS_ROTATION_X) node->rotation_x = desc->rotation_x;
        if (desc->fields & GRAPHICS_ROTATION_Y) node->rotation_y = desc->rotation_y;
        if (desc->fields & GRAPHICS_ROTATION_Z) node->rotation_z = desc->rotation_z;
        if (desc->fields & GRAPHICS_WIDTH) node->width = width;
        if (desc->fields & GRAPHICS_HEIGHT) node->height = height;
        if (desc->fields & GRAPHICS_DEPTH) node->depth = depth;
    }
    if (desc->fields & GRAPHICS_COLOR) {
        memcpy(node->color, desc->color, sizeof node->color);
    }
    if (desc->fields & GRAPHICS_ENABLED) node->enabled = desc->enabled;
    if (desc->fields & GRAPHICS_TAG) {
        g_free(node->tag);
        node->tag = g_strdup(desc->tag != NULL ? desc->tag : "");
    }
    if (desc->fields & GRAPHICS_LAYER) node->layer = desc->layer;
    invalidate(view);
    return NULL;
}

const char *graphics_view_set_enabled(GraphicsView *view, const char *id, gboolean enabled)
{
    GraphicsNode *node;
    const char *error = NULL;
    if (view == NULL || view->dead || view->failed) return "Graphics is unavailable.";
    node = require_node(view, id, &error);
    if (node == NULL) return error;
    node->enabled = enabled;
    invalidate(view);
    return NULL;
}

const char *graphics_view_remove(GraphicsView *view, const char *id)
{
    GraphicsNode *node;
    const char *error = NULL;
    if (view == NULL || view->dead || view->failed) return "Graphics is unavailable.";
    node = require_node(view, id, &error);
    if (node == NULL) {
        return "No graphics object with that id.";
    }
    g_ptr_array_remove(view->order, node);
    g_hash_table_remove(view->nodes, id);
    invalidate(view);
    return NULL;
}

static gboolean report_idle(gpointer data);

static void mark_failed(GraphicsView *view, const char *message)
{
    typedef struct {
        char *id;
        char *message;
    } FailureNotice;
    FailureNotice *notice;
    view->failed = TRUE;
    if (view->reported || view->id == NULL) return;
    view->reported = TRUE;
    notice = g_new0(FailureNotice, 1);
    notice->id = g_strdup(view->id);
    notice->message = g_strdup(message);
    g_idle_add(report_idle, notice);
}

static gboolean report_idle(gpointer data)
{
    typedef struct {
        char *id;
        char *message;
    } FailureNotice;
    FailureNotice *notice = data;
    GraphicsView *view = graphics_view_lookup(notice->id);
    if (view != NULL && view->report != NULL && !view->dead) {
        view->report(view->handler_data, notice->message);
    }
    g_free(notice->id);
    g_free(notice->message);
    g_free(notice);
    return G_SOURCE_REMOVE;
}

static GLuint compile_shader(GLenum type, const char *source)
{
    GLuint shader = glCreateShader(type);
    GLint status = GL_FALSE;
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (status != GL_TRUE) {
        char log[512];
        glGetShaderInfoLog(shader, sizeof log, NULL, log);
        g_warning("Graphics shader: %s", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static GLuint link_program(const char *vertex_source, const char *fragment_source)
{
    GLuint vertex = compile_shader(GL_VERTEX_SHADER, vertex_source);
    GLuint fragment = compile_shader(GL_FRAGMENT_SHADER, fragment_source);
    GLuint program;
    GLint status = GL_FALSE;
    if (vertex == 0 || fragment == 0) {
        if (vertex != 0) glDeleteShader(vertex);
        if (fragment != 0) glDeleteShader(fragment);
        return 0;
    }
    program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    glGetProgramiv(program, GL_LINK_STATUS, &status);
    if (status != GL_TRUE) {
        char log[512];
        glGetProgramInfoLog(program, sizeof log, NULL, log);
        g_warning("Graphics program: %s", log);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

static void append_face(GArray *array, const float *corners, const float normal[3])
{
    for (int vertex = 0; vertex < 6; vertex++) {
        g_array_append_vals(array, corners + vertex * 3, 3);
        g_array_append_vals(array, normal, 3);
    }
}

static void upload_geometry(GraphicsView *view)
{
    static const float quad[] = {
        0, 0, 1, 0, 1, 1,
        0, 0, 1, 1, 0, 1
    };
    static const float px[] = {
        0.5f, -0.5f, 0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, -0.5f,
        0.5f, -0.5f, 0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0.5f
    };
    static const float nx[] = {
        -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0.5f,
        -0.5f, -0.5f, -0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0.5f, -0.5f
    };
    static const float py[] = {
        -0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
        -0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, -0.5f
    };
    static const float ny[] = {
        -0.5f, -0.5f, 0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f, -0.5f,
        -0.5f, -0.5f, 0.5f, 0.5f, -0.5f, -0.5f, 0.5f, -0.5f, 0.5f
    };
    static const float pz[] = {
        -0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
        -0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f
    };
    static const float nz[] = {
        0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f,
        0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0.5f, -0.5f
    };
    static const float normals[6][3] = {
        {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}
    };
    const float *faces[6] = {px, nx, py, ny, pz, nz};
    GArray *box = g_array_new(FALSE, FALSE, sizeof(float));
    for (int index = 0; index < 6; index++) {
        append_face(box, faces[index], normals[index]);
    }
    glGenVertexArrays(1, &view->quad_vao);
    glGenBuffers(1, &view->quad_buffer);
    glBindVertexArray(view->quad_vao);
    glBindBuffer(GL_ARRAY_BUFFER, view->quad_buffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, NULL);

    glGenVertexArrays(1, &view->box_vao);
    glGenBuffers(1, &view->box_buffer);
    glBindVertexArray(view->box_vao);
    glBindBuffer(GL_ARRAY_BUFFER, view->box_buffer);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (box->len * sizeof(float)),
                 box->data, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), NULL);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                          (void *) (3 * sizeof(float)));
    glBindVertexArray(0);
    g_array_free(box, TRUE);
}

static gboolean prepare_gl(GraphicsView *view)
{
    const char *version;
    gboolean es;
    if (view->ready) return TRUE;
    version = (const char *) glGetString(GL_VERSION);
    es = version != NULL && g_str_has_prefix(version, "OpenGL ES");
    view->sprite_program = link_program(
        es ? SPRITE_VS_ES : SPRITE_VS_GL, es ? SPRITE_FS_ES : SPRITE_FS_GL);
    view->mesh_program = link_program(
        es ? MESH_VS_ES : MESH_VS_GL, es ? MESH_FS_ES : MESH_FS_GL);
    if (view->sprite_program == 0 || view->mesh_program == 0) {
        mark_failed(view, "Graphics is unavailable.");
        return FALSE;
    }
    view->sprite_resolution = glGetUniformLocation(view->sprite_program, "u_resolution");
    view->sprite_rect = glGetUniformLocation(view->sprite_program, "u_rect");
    view->sprite_anchor = glGetUniformLocation(view->sprite_program, "u_anchor");
    view->sprite_rotation = glGetUniformLocation(view->sprite_program, "u_rotation");
    view->sprite_scale = glGetUniformLocation(view->sprite_program, "u_scale");
    view->sprite_color = glGetUniformLocation(view->sprite_program, "u_color");
    view->sprite_circle = glGetUniformLocation(view->sprite_program, "u_circle");
    view->sprite_image = glGetUniformLocation(view->sprite_program, "u_image");
    view->sprite_uv = glGetUniformLocation(view->sprite_program, "u_uv");
    {
        guint8 white[4] = { 255, 255, 255, 255 };
        view->white_texture = upload_texture(white, 1, 1, FALSE, FALSE);
    }
    view->mesh_mvp = glGetUniformLocation(view->mesh_program, "u_mvp");
    view->mesh_model = glGetUniformLocation(view->mesh_program, "u_model");
    view->mesh_color = glGetUniformLocation(view->mesh_program, "u_color");
    upload_geometry(view);
    view->ready = TRUE;
    return TRUE;
}

static void draw_scene(GraphicsView *view, int width, int height, float scale)
{
    float view_matrix[16];
    float projection[16];
    float view_projection[16];
    const char *error = NULL;
    guint index;
    if (width < 1 || height < 1) return;
    glViewport(0, 0, width, height);
    glClearColor(view->clear_color[0], view->clear_color[1],
                 view->clear_color[2], 1.0f);
    glEnable(GL_DEPTH_TEST);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    if (!look_at(view_matrix, view->camera_x, view->camera_y, view->camera_z,
                 view->target_x, view->target_y, view->target_z, &error)) {
        return;
    }
    perspective(projection, view->fov, (double) width / (double) height, 0.1, 100.0);
    multiply(view_projection, projection, view_matrix);
    glUseProgram(view->mesh_program);
    glBindVertexArray(view->box_vao);
    for (index = 0; index < view->order->len; index++) {
        GraphicsNode *node = g_ptr_array_index(view->order, index);
        float t[16], rz[16], ry[16], rx[16], s[16], model[16], mvp[16];
        float a[16], b[16], c[16];
        if (!node->mesh || !node->enabled) continue;
        translation(t, node->x, node->y, node->z);
        rotation_z(rz, node->rotation_z);
        rotation_y(ry, node->rotation_y);
        rotation_x(rx, node->rotation_x);
        scaling(s, node->width, node->height, node->depth);
        multiply(a, rx, s);
        multiply(b, ry, a);
        multiply(c, rz, b);
        multiply(model, t, c);
        multiply(mvp, view_projection, model);
        glUniformMatrix4fv(view->mesh_model, 1, GL_FALSE, model);
        glUniformMatrix4fv(view->mesh_mvp, 1, GL_FALSE, mvp);
        glUniform4fv(view->mesh_color, 1, node->color);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(view->sprite_program);
    glBindVertexArray(view->quad_vao);
    glUniform2f(view->sprite_resolution, (float) width, (float) height);
    glUniform1f(view->sprite_scale, scale);
    glUniform1i(view->sprite_image, 0);
    glActiveTexture(GL_TEXTURE0);
    for (index = 0; index < view->order->len; index++) {
        GraphicsNode *node = g_ptr_array_index(view->order, index);
        if (node->mesh || !node->enabled) continue;
        glUniform4f(view->sprite_rect, (float) node->x, (float) node->y,
                    (float) node->width, (float) node->height);
        glUniform2f(view->sprite_anchor, (float) node->anchor_x, (float) node->anchor_y);
        glUniform1f(view->sprite_rotation, (float) (node->rotation * G_PI / 180.0));
        glUniform1f(view->sprite_circle, node->circle ? 1.0f : 0.0f);
        glUniform4fv(view->sprite_color, 1, node->color);
        {
            float u0 = node->u0;
            float v0 = node->v0;
            float u1 = node->u1;
            float v1 = node->v1;
            if (u0 == 0.0f && v0 == 0.0f && u1 == 0.0f && v1 == 0.0f) {
                u1 = 1.0f;
                v1 = 1.0f;
            }
            glUniform4f(view->sprite_uv, u0, v0, u1, v1);
        }
        glBindTexture(GL_TEXTURE_2D, sprite_texture(view, node->image));
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    glDisable(GL_BLEND);
    glBindVertexArray(0);
}

static void begin_input_frame(GtkWidget *widget, GdkFrameClock *clock)
{
    if (clock == NULL && widget != NULL) clock = gtk_widget_get_frame_clock(widget);
    if (clock != NULL) {
        input_snapshot_begin_frame(gdk_frame_clock_get_frame_counter(clock));
        return;
    }
    input_snapshot_begin_frame(g_get_monotonic_time());
}

static gboolean on_render(GtkGLArea *area, GdkGLContext *context, gpointer user_data)
{
    GraphicsView *view = user_data;
    int scale;
    int width;
    int height;
    GError *error;
    (void) context;
    if (view->dead) return TRUE;
    /* Same frame serial as on_tick, so a second call does not clear edges. */
    begin_input_frame(GTK_WIDGET(area), NULL);
    error = gtk_gl_area_get_error(area);
    if (error != NULL) {
        mark_failed(view, "Graphics is unavailable.");
        return TRUE;
    }
    if (!prepare_gl(view)) return TRUE;
    scale = gtk_widget_get_scale_factor(GTK_WIDGET(area));
    if (scale < 1) scale = 1;
    width = gtk_widget_get_width(GTK_WIDGET(area)) * scale;
    height = gtk_widget_get_height(GTK_WIDGET(area)) * scale;
    draw_scene(view, width, height, (float) scale);
    return TRUE;
}

static gboolean on_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data)
{
    GraphicsView *view = user_data;
    int width;
    int height;
    if (view->dead || view->failed) return G_SOURCE_REMOVE;
    begin_input_frame(widget, clock);
    width = gtk_widget_get_width(widget);
    height = gtk_widget_get_height(widget);
    if (view->animating && view->frame != NULL && width > 0 && height > 0) {
        if (view->start_usec == 0) view->start_usec = g_get_monotonic_time();
        view->frame(view->handler_data,
                    (g_get_monotonic_time() - view->start_usec) / 1000000.0,
                    width, height);
    }
    if (view->dead || view->failed || view->area == NULL) return G_SOURCE_REMOVE;
    if (view->animating) gtk_gl_area_queue_render(GTK_GL_AREA(widget));
    return G_SOURCE_CONTINUE;
}

static void emit_pointer(GraphicsView *view, const char *type, double x, double y)
{
    if (view->dead || view->failed || view->pointer == NULL) return;
    view->pointer(view->handler_data, type, x, y);
}

static void on_pressed(GtkGestureClick *gesture, gint n_press, double x, double y,
                       gpointer user_data)
{
    (void) gesture;
    (void) n_press;
    emit_pointer(user_data, "down", x, y);
}

static void on_released(GtkGestureClick *gesture, gint n_press, double x, double y,
                        gpointer user_data)
{
    (void) gesture;
    (void) n_press;
    emit_pointer(user_data, "up", x, y);
}

static void on_motion(GtkEventControllerMotion *controller, double x, double y,
                      gpointer user_data)
{
    (void) controller;
    emit_pointer(user_data, "move", x, y);
}

static void release_images(GraphicsView *view)
{
    GHashTableIter iter;
    gpointer value;
    if (!view->ready || view->area == NULL) return;
    gtk_gl_area_make_current(GTK_GL_AREA(view->area));
    if (gtk_gl_area_get_error(GTK_GL_AREA(view->area)) != NULL) return;
    if (view->white_texture != 0) {
        glDeleteTextures(1, &view->white_texture);
        view->white_texture = 0;
    }
    if (view->images == NULL) return;
    g_hash_table_iter_init(&iter, view->images);
    while (g_hash_table_iter_next(&iter, NULL, &value)) {
        SpriteImage *image = value;
        if (image->texture != 0) {
            glDeleteTextures(1, &image->texture);
            image->texture = 0;
        }
    }
}

static void on_widget_destroy(GtkWidget *widget, gpointer user_data)
{
    GraphicsView *view = user_data;
    (void) widget;
    release_images(view);
    view->dead = TRUE;
    view->area = NULL;
}

static void free_view(gpointer data)
{
    GraphicsView *view = data;
    view->dead = TRUE;
    if (views != NULL && view->id != NULL &&
        g_hash_table_lookup(views, view->id) == view) {
        g_hash_table_remove(views, view->id);
    }
    if (view->handler_destroy != NULL) {
        view->handler_destroy(view->handler_data);
    }
    if (view->nodes != NULL) g_hash_table_destroy(view->nodes);
    if (view->images != NULL) g_hash_table_destroy(view->images);
    if (view->order != NULL) g_ptr_array_free(view->order, TRUE);
    g_free(view->scene);
    g_free(view->id);
    g_free(view);
}

void graphics_view_set_scene(GraphicsView *view, const char *scene)
{
    if (view == NULL) return;
    g_free(view->scene);
    view->scene = scene != NULL && scene[0] != '\0' ? g_strdup(scene) : NULL;
    view->scene_loaded = FALSE;
}

const char *graphics_view_scene_path(const GraphicsView *view)
{
    return view == NULL ? NULL : view->scene;
}

gboolean graphics_view_scene_loaded(const GraphicsView *view)
{
    return view != NULL && view->scene_loaded;
}

void graphics_view_set_scene_loaded(GraphicsView *view, gboolean loaded)
{
    if (view != NULL) view->scene_loaded = loaded;
}

static char *read_embedded_text(const char *path, gpointer user_data, char **error)
{
    GError *gerror = NULL;
    gsize length = 0;
    char *text;
    (void) user_data;
    text = marino_resource_read(path, &length, &gerror);
    if (text == NULL) {
        *error = g_strdup(gerror != NULL ? gerror->message : "Embedded resource was not found.");
        g_clear_error(&gerror);
        return NULL;
    }
    return text;
}

static void color_from_text(const char *text, float color[4])
{
    unsigned long value;
    char *end = NULL;
    size_t length;
    color[0] = color[1] = color[2] = color[3] = 1.0f;
    if (text == NULL || text[0] != '#') return;
    length = strlen(text);
    if (length != 7 && length != 9) return;
    value = strtoul(text + 1, &end, 16);
    if (end == NULL || *end != '\0') return;
    if (length == 7) {
        color[0] = ((value >> 16) & 255) / 255.0f;
        color[1] = ((value >> 8) & 255) / 255.0f;
        color[2] = (value & 255) / 255.0f;
        return;
    }
    color[0] = ((value >> 24) & 255) / 255.0f;
    color[1] = ((value >> 16) & 255) / 255.0f;
    color[2] = ((value >> 8) & 255) / 255.0f;
    color[3] = (value & 255) / 255.0f;
}

char *graphics_view_apply_scene(GraphicsView *view)
{
    GraphicsLoadedScene loaded;
    GraphicsWorld *world = NULL;
    GPtrArray *visuals = NULL;
    GPtrArray *added = NULL;
    GraphicsCamera camera;
    char *error = NULL;
    guint index;
    if (view == NULL || view->dead || view->failed) return g_strdup("Graphics is unavailable.");
    if (view->scene == NULL || view->scene[0] == '\0') {
        view->scene_loaded = TRUE;
        return NULL;
    }
    memset(&loaded, 0, sizeof loaded);
    error = graphics_scene_load_path(view->scene, read_embedded_text, NULL, &loaded);
    if (error != NULL) return error;
    world = graphics_world_new(view->id);
    for (index = 0; loaded.placements != NULL && index < loaded.placements->len; index++) {
        error = g_strdup(graphics_world_place(world, g_ptr_array_index(loaded.placements, index)));
        if (error != NULL && error[0] == '\0') {
            g_free(error);
            error = NULL;
        }
        if (error != NULL) break;
    }
    if (error == NULL && loaded.camera.present) {
        memset(&camera, 0, sizeof camera);
        camera.y = 1.2;
        camera.z = 3.4;
        camera.fov = 45.0;
        if (loaded.camera.fields & GRAPHICS_CAMERA_X) camera.x = loaded.camera.camera.x;
        if (loaded.camera.fields & GRAPHICS_CAMERA_Y) camera.y = loaded.camera.camera.y;
        if (loaded.camera.fields & GRAPHICS_CAMERA_Z) camera.z = loaded.camera.camera.z;
        if (loaded.camera.fields & GRAPHICS_CAMERA_TARGET_X) camera.target_x = loaded.camera.camera.target_x;
        if (loaded.camera.fields & GRAPHICS_CAMERA_TARGET_Y) camera.target_y = loaded.camera.camera.target_y;
        if (loaded.camera.fields & GRAPHICS_CAMERA_TARGET_Z) camera.target_z = loaded.camera.camera.target_z;
        if (loaded.camera.fields & GRAPHICS_CAMERA_FOV) camera.fov = loaded.camera.camera.fov;
        {
            const char *camera_error = graphics_world_set_camera(world, &camera);
            if (camera_error != NULL) error = g_strdup(camera_error);
        }
    }
    if (error == NULL) {
        const char *drain_error = graphics_world_drain(world, NULL, NULL);
        if (drain_error != NULL) error = g_strdup(drain_error);
    }
    if (error == NULL && graphics_world_effective_camera(world, &camera)) {
        view->camera_x = camera.x;
        view->camera_y = camera.y;
        view->camera_z = camera.z;
        view->target_x = camera.target_x;
        view->target_y = camera.target_y;
        view->target_z = camera.target_z;
        view->fov = camera.fov;
    }
    visuals = error == NULL ? graphics_world_visuals(world) : NULL;
    added = g_ptr_array_new();
    for (index = 0; error == NULL && visuals != NULL && index < visuals->len; index++) {
        GraphicsVisual *visual = g_ptr_array_index(visuals, index);
        GraphicsDesc desc;
        const char *place_error;
        memset(&desc, 0, sizeof desc);
        desc.id = visual->id;
        desc.shape = visual->shape;
        desc.x = visual->x;
        desc.y = visual->y;
        desc.z = visual->z;
        desc.width = visual->width;
        desc.height = visual->height;
        desc.depth = visual->depth;
        desc.rotation = visual->rotation;
        desc.rotation_x = visual->rotation_x;
        desc.rotation_y = visual->rotation_y;
        desc.rotation_z = visual->rotation_z;
        desc.anchor_x = visual->anchor_x;
        desc.anchor_y = visual->anchor_y;
        desc.circle = visual->circle;
        desc.image = visual->image;
        desc.tag = visual->tag != NULL ? visual->tag : "";
        desc.layer = visual->layer;
        desc.fields |= GRAPHICS_TAG | GRAPHICS_LAYER;
        color_from_text(visual->color, desc.color);
        place_error = visual->kind == GRAPHICS_PART_MESH
            ? graphics_view_mesh(view, &desc)
            : graphics_view_sprite(view, &desc);
        if (place_error != NULL) {
            error = g_strdup(place_error);
            break;
        }
        g_ptr_array_add(added, (gpointer) visual->id);
    }
    if (error != NULL) {
        for (index = 0; index < added->len; index++) {
            graphics_view_remove(view, g_ptr_array_index(added, index));
        }
    } else {
        view->scene_loaded = TRUE;
    }
    g_ptr_array_free(added, TRUE);
    if (visuals != NULL) g_ptr_array_free(visuals, TRUE);
    graphics_world_free(world);
    graphics_loaded_scene_clear(&loaded);
    return error;
}

const char *graphics_view_describe(GraphicsView *view, const char *id, GraphicsNodeInfo *info)
{
    GraphicsNode *node;
    if (view == NULL || view->dead || view->failed) return "Graphics is unavailable.";
    if (id == NULL || id[0] == '\0') return "get requires a graphics object id.";
    node = g_hash_table_lookup(view->nodes, id);
    if (node == NULL) return "No graphics object with that id.";
    memset(info, 0, sizeof *info);
    info->mesh = node->mesh;
    info->x = node->x;
    info->y = node->y;
    info->z = node->z;
    info->width = node->width;
    info->height = node->height;
    info->depth = node->depth;
    info->rotation = node->rotation;
    info->rotation_x = node->rotation_x;
    info->rotation_y = node->rotation_y;
    info->rotation_z = node->rotation_z;
    info->anchor_x = node->anchor_x;
    info->anchor_y = node->anchor_y;
    info->circle = node->circle;
    memcpy(info->color, node->color, sizeof info->color);
    info->image = g_strdup(node->image != NULL ? node->image : "");
    return NULL;
}

static GraphicsView *graphics_view_from_widget(GtkWidget *widget)
{
    GraphicsView *view;
    if (widget == NULL) return NULL;
    view = g_object_get_data(G_OBJECT(widget), "marino-graphics-view");
    if (view != NULL && !view->dead && view->area != NULL) return view;
    return NULL;
}

static GraphicsView *first_graphics_view(GtkWidget *widget)
{
    GtkWidget *child;
    GraphicsView *view;
    if (widget == NULL) return NULL;
    view = graphics_view_from_widget(widget);
    if (view != NULL) return view;
    for (child = gtk_widget_get_first_child(widget);
         child != NULL;
         child = gtk_widget_get_next_sibling(child)) {
        view = first_graphics_view(child);
        if (view != NULL) return view;
    }
    return NULL;
}

gboolean graphics_view_control_point(GtkWidget *window, double x, double y,
                                     double *out_x, double *out_y)
{
    GtkWidget *picked;
    GraphicsView *view;
    graphene_point_t point;
    graphene_point_t converted;
    if (out_x == NULL || out_y == NULL) return FALSE;
    *out_x = x;
    *out_y = y;
    if (window == NULL) return FALSE;
    picked = gtk_widget_pick(window, x, y, GTK_PICK_DEFAULT);
    view = NULL;
    while (picked != NULL) {
        view = graphics_view_from_widget(picked);
        if (view != NULL) break;
        picked = gtk_widget_get_parent(picked);
    }
    if (view == NULL) view = first_graphics_view(window);
    if (view == NULL || view->area == NULL) return FALSE;
    point.x = (float) x;
    point.y = (float) y;
    if (!gtk_widget_compute_point(window, view->area, &point, &converted)) return FALSE;
    *out_x = converted.x;
    *out_y = converted.y;
    return TRUE;
}

GraphicsView *graphics_view_lookup(const char *id)
{
    GraphicsView *view;
    if (views == NULL || id == NULL) return NULL;
    view = g_hash_table_lookup(views, id);
    if (view == NULL || view->dead) return NULL;
    return view;
}

gboolean graphics_view_failed(const GraphicsView *view)
{
    return view != NULL && view->failed;
}

gpointer graphics_view_handler_data(const GraphicsView *view)
{
    return view == NULL ? NULL : view->handler_data;
}

void graphics_view_set_handlers(GraphicsView *view,
                                GraphicsFrameHandler frame,
                                GraphicsPointerHandler pointer,
                                GraphicsReportHandler report,
                                gpointer data,
                                GDestroyNotify destroy)
{
    if (view->handler_destroy != NULL && view->handler_data != NULL) {
        view->handler_destroy(view->handler_data);
    }
    view->frame = frame;
    view->pointer = pointer;
    view->report = report;
    view->handler_data = data;
    view->handler_destroy = destroy;
}

void graphics_view_set_animating(GraphicsView *view, gboolean animating)
{
    view->animating = animating;
    if (animating) invalidate(view);
}

GtkWidget *graphics_view_new(const char *id, const char *background)
{
    GraphicsView *view = g_new0(GraphicsView, 1);
    GtkWidget *area = gtk_gl_area_new();
    GtkGesture *click = gtk_gesture_click_new();
    GtkEventController *motion = gtk_event_controller_motion_new();
    view->area = area;
    view->id = g_strdup(id);
    view->nodes = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, free_node);
    view->images = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, free_sprite_image);
    view->order = g_ptr_array_new();
    view->camera_y = 1.2;
    view->camera_z = 3.4;
    view->fov = 45.0;
    parse_background(background, view->clear_color);
    gtk_gl_area_set_required_version(GTK_GL_AREA(area), 3, 3);
    gtk_gl_area_set_has_depth_buffer(GTK_GL_AREA(area), TRUE);
    gtk_gl_area_set_auto_render(GTK_GL_AREA(area), TRUE);
    gtk_gl_area_set_allowed_apis(GTK_GL_AREA(area), GDK_GL_API_GL | GDK_GL_API_GLES);
    gtk_widget_set_hexpand(area, TRUE);
    gtk_widget_set_vexpand(area, TRUE);
    gtk_widget_set_halign(area, GTK_ALIGN_FILL);
    gtk_widget_set_valign(area, GTK_ALIGN_FILL);
    gtk_widget_set_size_request(area, 320, 200);
    g_signal_connect(area, "render", G_CALLBACK(on_render), view);
    g_signal_connect(area, "destroy", G_CALLBACK(on_widget_destroy), view);
    gtk_widget_add_tick_callback(area, on_tick, view, NULL);
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_PRIMARY);
    g_signal_connect(click, "pressed", G_CALLBACK(on_pressed), view);
    g_signal_connect(click, "released", G_CALLBACK(on_released), view);
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(click));
    g_signal_connect(motion, "motion", G_CALLBACK(on_motion), view);
    gtk_widget_add_controller(area, motion);
    g_object_set_data_full(G_OBJECT(area), "marino-graphics-view", view, free_view);
    if (views == NULL) {
        views = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, NULL);
    }
    g_hash_table_insert(views, view->id, view);
    return area;
}
