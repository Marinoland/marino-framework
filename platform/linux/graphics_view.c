#include <epoxy/gl.h>

#include "graphics_view.h"
#include "graphics_scene.h"
#include "graphics_world.h"
#include "embedded_resources.h"
#include "input_snapshot.h"
#include "marino_capabilities.h"

#include <stdlib.h>

#include <gdk/gdktexturedownloader.h>
#include <json-glib/json-glib.h>
#include <math.h>
#include <string.h>

static GraphicsWorld *new_live_world(const char *id)
{
    GraphicsWorld *world = graphics_world_new(id);
#if MARINO_CAP_SOUND
    graphics_world_use_shared_mixer(world);
#endif
    return world;
}

static void color_from_text(const char *text, float color[4]);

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
    char *space;
    gboolean tile;
    float u0, v0, u1, v1;
    const GraphicsMesh3d *mesh3d;
    const GraphicsMaterial *material;
    char *mesh_path;
    char *albedo_image;
    gboolean skinned;
    float *skin_vertices;
    int skin_vertex_count;
} GraphicsNode;

typedef struct {
    GLuint vao;
    GLuint buffer;
    GLuint uv_buffer;
    int count;
} MeshGeometry;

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
    int projection;
    double camera_size;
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
    GLuint mesh_instance_buffer;
    GHashTable *mesh_geometries;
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
    GLint mesh_vp;
    GLint mesh_material;
    GLint mesh_cutoff;
    GLint mesh_unlit;
    GLint mesh_has_albedo;
    GLint mesh_albedo;
    GLuint ribbon_program;
    GLuint ribbon_buffer;
    GLuint ribbon_vao;
    GLint ribbon_vp;
    GLint ribbon_color;
    gboolean es;
    int quality_msaa;
    gboolean quality_grade;
    float grade_contrast_value;
    float grade_brightness_value;
    float grade_saturate_value;
    GLint max_samples;
    gboolean msaa_message_logged;
    GLuint grade_program;
    GLint grade_scene;
    GLint grade_contrast;
    GLint grade_brightness;
    GLint grade_saturate;
    int target_width;
    int target_height;
    int target_requested;
    int target_samples;
    gboolean target_grade;
    GLuint target_fbo;
    GLuint target_color;
    GLuint target_depth;
    GLuint resolve_fbo;
    GLuint resolve_texture;
    GraphicsWorld *world;
    GraphicsWorldInvoke script_invoke;
    gpointer script_data;
    gint64 last_step_usec;
    gboolean have_step;
};

static const char *RIBBON_VS_GL =
    "#version 330 core\n"
    "layout(location = 0) in vec3 a_position;\n"
    "uniform mat4 u_vp;\n"
    "void main() { gl_Position = u_vp * vec4(a_position, 1.0); }\n";

static const char *RIBBON_FS_GL =
    "#version 330 core\n"
    "uniform vec4 u_color;\n"
    "out vec4 fragColor;\n"
    "void main() { fragColor = u_color; }\n";

static const char *RIBBON_VS_ES =
    "#version 300 es\n"
    "layout(location = 0) in vec3 a_position;\n"
    "uniform mat4 u_vp;\n"
    "void main() { gl_Position = u_vp * vec4(a_position, 1.0); }\n";

static const char *RIBBON_FS_ES =
    "#version 300 es\n"
    "precision mediump float;\n"
    "uniform vec4 u_color;\n"
    "out vec4 fragColor;\n"
    "void main() { fragColor = u_color; }\n";

static const char *GRADE_VS_GL =
    "#version 330 core\n"
    "layout(location = 0) in vec2 a_corner;\n"
    "out vec2 v_uv;\n"
    "void main() { v_uv = a_corner; gl_Position = vec4(a_corner * 2.0 - 1.0, 0.0, 1.0); }\n";

static const char *GRADE_FS_GL =
    "#version 330 core\n"
    "uniform sampler2D u_scene;\n"
    "uniform float u_contrast;\n"
    "uniform float u_brightness;\n"
    "uniform float u_saturate;\n"
    "in vec2 v_uv;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "  vec4 color = texture(u_scene, v_uv);\n"
    "  vec3 graded = (color.rgb - 0.5) * u_contrast + 0.5 + u_brightness;\n"
    "  graded = 0.5 + (graded - 0.5) * u_saturate;\n"
    "  fragColor = vec4(clamp(graded, 0.0, 1.0), color.a);\n"
    "}\n";

static const char *GRADE_VS_ES =
    "#version 300 es\n"
    "layout(location = 0) in vec2 a_corner;\n"
    "out vec2 v_uv;\n"
    "void main() { v_uv = a_corner; gl_Position = vec4(a_corner * 2.0 - 1.0, 0.0, 1.0); }\n";

static const char *GRADE_FS_ES =
    "#version 300 es\n"
    "precision mediump float;\n"
    "uniform sampler2D u_scene;\n"
    "uniform float u_contrast;\n"
    "uniform float u_brightness;\n"
    "uniform float u_saturate;\n"
    "in vec2 v_uv;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "  vec4 color = texture(u_scene, v_uv);\n"
    "  vec3 graded = (color.rgb - 0.5) * u_contrast + 0.5 + u_brightness;\n"
    "  graded = 0.5 + (graded - 0.5) * u_saturate;\n"
    "  fragColor = vec4(clamp(graded, 0.0, 1.0), color.a);\n"
    "}\n";

static void ribbon_color(const char *text, float out[4])
{
    unsigned long value = 0xffffff;
    const char *raw = text != NULL ? text : "#ffffff";
    if (raw[0] == '#') raw++;
    if (strlen(raw) >= 6) value = strtoul(raw, NULL, 16);
    out[0] = (float) ((value >> 16) & 255) / 255.0f;
    out[1] = (float) ((value >> 8) & 255) / 255.0f;
    out[2] = (float) (value & 255) / 255.0f;
    out[3] = 1.0f;
}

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
    "layout(location = 2) in vec2 a_uv;\n"
    "layout(location = 3) in vec4 i_m0;\n"
    "layout(location = 4) in vec4 i_m1;\n"
    "layout(location = 5) in vec4 i_m2;\n"
    "layout(location = 6) in vec4 i_m3;\n"
    "layout(location = 7) in vec4 i_color;\n"
    "uniform mat4 u_vp;\n"
    "out vec3 v_normal;\n"
    "out vec2 v_uv;\n"
    "out vec4 v_color;\n"
    "void main() {\n"
    "  mat4 model = mat4(i_m0, i_m1, i_m2, i_m3);\n"
    "  gl_Position = u_vp * model * vec4(a_position, 1.0);\n"
    "  v_normal = mat3(model) * a_normal;\n"
    "  v_uv = a_uv;\n"
    "  v_color = i_color;\n"
    "}\n";

static const char *MESH_FS_GL =
    "#version 330 core\n"
    "uniform sampler2D u_albedo;\n"
    "uniform vec4 u_material;\n"
    "uniform float u_cutoff;\n"
    "uniform float u_unlit;\n"
    "uniform float u_hasAlbedo;\n"
    "in vec3 v_normal;\n"
    "in vec2 v_uv;\n"
    "in vec4 v_color;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "  vec4 tex = u_hasAlbedo > 0.5 ? texture(u_albedo, v_uv) : vec4(1.0);\n"
    "  vec4 surface = v_color * u_material * tex;\n"
    "  if (u_cutoff > 0.0 && surface.a < u_cutoff) discard;\n"
    "  vec3 normal = normalize(v_normal);\n"
    "  vec3 light = normalize(vec3(0.4, 0.8, 0.5));\n"
    "  float shade = u_unlit > 0.5 ? 1.0 : 0.25 + 0.75 * max(dot(normal, light), 0.0);\n"
    "  fragColor = vec4(surface.rgb * shade, surface.a);\n"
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
    "layout(location = 2) in vec2 a_uv;\n"
    "layout(location = 3) in vec4 i_m0;\n"
    "layout(location = 4) in vec4 i_m1;\n"
    "layout(location = 5) in vec4 i_m2;\n"
    "layout(location = 6) in vec4 i_m3;\n"
    "layout(location = 7) in vec4 i_color;\n"
    "uniform mat4 u_vp;\n"
    "out vec3 v_normal;\n"
    "out vec2 v_uv;\n"
    "out vec4 v_color;\n"
    "void main() {\n"
    "  mat4 model = mat4(i_m0, i_m1, i_m2, i_m3);\n"
    "  gl_Position = u_vp * model * vec4(a_position, 1.0);\n"
    "  v_normal = mat3(model) * a_normal;\n"
    "  v_uv = a_uv;\n"
    "  v_color = i_color;\n"
    "}\n";

static const char *MESH_FS_ES =
    "#version 300 es\n"
    "precision mediump float;\n"
    "uniform sampler2D u_albedo;\n"
    "uniform vec4 u_material;\n"
    "uniform float u_cutoff;\n"
    "uniform float u_unlit;\n"
    "uniform float u_hasAlbedo;\n"
    "in vec3 v_normal;\n"
    "in vec2 v_uv;\n"
    "in vec4 v_color;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "  vec4 tex = u_hasAlbedo > 0.5 ? texture(u_albedo, v_uv) : vec4(1.0);\n"
    "  vec4 surface = v_color * u_material * tex;\n"
    "  if (u_cutoff > 0.0 && surface.a < u_cutoff) discard;\n"
    "  vec3 normal = normalize(v_normal);\n"
    "  vec3 light = normalize(vec3(0.4, 0.8, 0.5));\n"
    "  float shade = u_unlit > 0.5 ? 1.0 : 0.25 + 0.75 * max(dot(normal, light), 0.0);\n"
    "  fragColor = vec4(surface.rgb * shade, surface.a);\n"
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

static void orthographic(float m[16], double size, double aspect, double near, double far)
{
    double half_height = size > 0.0 ? size : 5.0;
    double half_width = half_height * aspect;
    memset(m, 0, sizeof(float) * 16);
    m[0] = (float) (1.0 / half_width);
    m[5] = (float) (1.0 / half_height);
    m[10] = (float) (-2.0 / (far - near));
    m[14] = (float) (-(far + near) / (far - near));
    m[15] = 1.0f;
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
    g_free(node->space);
    g_free(node->mesh_path);
    g_free(node->albedo_image);
    g_free(node->skin_vertices);
    g_free(node);
}

static void free_mesh_geometry(gpointer data)
{
    MeshGeometry *geometry = data;
    if (geometry == NULL) return;
    if (geometry->buffer != 0) glDeleteBuffers(1, &geometry->buffer);
    if (geometry->uv_buffer != 0) glDeleteBuffers(1, &geometry->uv_buffer);
    if (geometry->vao != 0) glDeleteVertexArrays(1, &geometry->vao);
    g_free(geometry);
}

static MeshGeometry *mesh_geometry_for(GraphicsView *view, const GraphicsNode *node)
{
    MeshGeometry *geometry;
    const GraphicsMesh3d *mesh = node->mesh3d;
    float *vertices;
    float *uvs;
    int vertex_count;
    if (mesh == NULL || node->mesh_path == NULL || node->mesh_path[0] == '\0' ||
        mesh->render_vertices == NULL || mesh->render_vertex_count == 0) return NULL;
    {
        char *lookup_key = node->skinned ? g_strdup_printf("@skin:%s", node->id) : g_strdup(node->mesh_path);
        geometry = g_hash_table_lookup(view->mesh_geometries, lookup_key);
        if (geometry != NULL) {
            if (node->skinned && node->skin_vertices != NULL) {
                glBindBuffer(GL_ARRAY_BUFFER, geometry->buffer);
                glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (sizeof(float) * (gsize) node->skin_vertex_count * 6u),
                             node->skin_vertices, GL_DYNAMIC_DRAW);
            }
            g_free(lookup_key);
            return geometry;
        }
        geometry = g_new0(MeshGeometry, 1);
        geometry->count = (int) mesh->render_vertex_count;
        glGenVertexArrays(1, &geometry->vao);
        glBindVertexArray(geometry->vao);
        glGenBuffers(1, &geometry->buffer);
        glBindBuffer(GL_ARRAY_BUFFER, geometry->buffer);
        vertex_count = geometry->count * 6;
        vertices = g_new(float, vertex_count);
        if (node->skinned && node->skin_vertices != NULL) {
            memcpy(vertices, node->skin_vertices, sizeof(float) * (gsize) vertex_count);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (sizeof(float) * (gsize) vertex_count), vertices, GL_DYNAMIC_DRAW);
        } else {
            memcpy(vertices, mesh->render_vertices, sizeof(float) * (gsize) vertex_count);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (sizeof(float) * (gsize) vertex_count), vertices, GL_STATIC_DRAW);
        }
        g_free(vertices);
        {
            /* Keep the original key path for the cache insert below. */
        }
        if (node->skinned) {
            g_hash_table_insert(view->mesh_geometries, lookup_key, geometry);
            lookup_key = NULL;
        } else {
            g_free(lookup_key);
        }
    }
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, NULL);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 24, (const void *) (intptr_t) 12);
    glGenBuffers(1, &geometry->uv_buffer);
    glBindBuffer(GL_ARRAY_BUFFER, geometry->uv_buffer);
    uvs = g_new(float, geometry->count * 2);
    if (mesh->render_uvs != NULL) memcpy(uvs, mesh->render_uvs, sizeof(float) * (gsize) geometry->count * 2u);
    else memset(uvs, 0, sizeof(float) * (gsize) geometry->count * 2u);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (sizeof(float) * (gsize) geometry->count * 2u), uvs, GL_STATIC_DRAW);
    g_free(uvs);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8, NULL);
    glBindVertexArray(0);
    if (!node->skinned) g_hash_table_insert(view->mesh_geometries, g_strdup(node->mesh_path), geometry);
    return geometry;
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
    node->space = g_strdup("screen");
    node->u1 = 1.0f;
    node->v1 = 1.0f;
    memcpy(node->color, desc->color, sizeof node->color);
    error = ensure_image(view, desc->image, &node->image, &node->u0, &node->v0, &node->u1, &node->v1);
    if (error != NULL) {
        g_free(node->id);
        g_free(node->tag);
        g_free(node->space);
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
    node->space = g_strdup("world");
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
    g_hash_table_remove(view->nodes, id);
    g_ptr_array_remove(view->order, node);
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
    view->es = es;
    view->sprite_program = link_program(
        es ? SPRITE_VS_ES : SPRITE_VS_GL, es ? SPRITE_FS_ES : SPRITE_FS_GL);
    view->mesh_program = link_program(
        es ? MESH_VS_ES : MESH_VS_GL, es ? MESH_FS_ES : MESH_FS_GL);
    view->ribbon_program = link_program(
        es ? RIBBON_VS_ES : RIBBON_VS_GL, es ? RIBBON_FS_ES : RIBBON_FS_GL);
    view->grade_program = link_program(
        es ? GRADE_VS_ES : GRADE_VS_GL, es ? GRADE_FS_ES : GRADE_FS_GL);
    if (view->sprite_program == 0 || view->mesh_program == 0 || view->ribbon_program == 0 ||
        view->grade_program == 0) {
        mark_failed(view, "Graphics is unavailable.");
        return FALSE;
    }
    graphics_world_player_quality(&view->quality_msaa, &view->quality_grade,
                                  &view->grade_contrast_value, &view->grade_brightness_value,
                                  &view->grade_saturate_value);
    glGetIntegerv(GL_MAX_SAMPLES, &view->max_samples);
    if (view->max_samples < 1) view->max_samples = 1;
    view->grade_scene = glGetUniformLocation(view->grade_program, "u_scene");
    view->grade_contrast = glGetUniformLocation(view->grade_program, "u_contrast");
    view->grade_brightness = glGetUniformLocation(view->grade_program, "u_brightness");
    view->grade_saturate = glGetUniformLocation(view->grade_program, "u_saturate");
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
    view->mesh_vp = glGetUniformLocation(view->mesh_program, "u_vp");
    view->mesh_material = glGetUniformLocation(view->mesh_program, "u_material");
    view->mesh_cutoff = glGetUniformLocation(view->mesh_program, "u_cutoff");
    view->mesh_unlit = glGetUniformLocation(view->mesh_program, "u_unlit");
    view->mesh_has_albedo = glGetUniformLocation(view->mesh_program, "u_hasAlbedo");
    view->mesh_albedo = glGetUniformLocation(view->mesh_program, "u_albedo");
    glGenBuffers(1, &view->mesh_instance_buffer);
    view->mesh_geometries = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, free_mesh_geometry);
    view->ribbon_vp = glGetUniformLocation(view->ribbon_program, "u_vp");
    view->ribbon_color = glGetUniformLocation(view->ribbon_program, "u_color");
    glGenBuffers(1, &view->ribbon_buffer);
    glGenVertexArrays(1, &view->ribbon_vao);
    glBindVertexArray(view->ribbon_vao);
    glBindBuffer(GL_ARRAY_BUFFER, view->ribbon_buffer);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, NULL);
    glBindVertexArray(0);
    upload_geometry(view);
    view->ready = TRUE;
    return TRUE;
}

static gboolean sprite_pixels(const GraphicsView *view, const float view_matrix[16],
                              const GraphicsNode *node, double css_width, double css_height,
                              double *out_x, double *out_y, double *out_w, double *out_h)
{
    double px, py, pz, aspect, size, fov, ndc_x, ndc_y, ppu;
    if (node->space == NULL || !g_str_equal(node->space, "world")) {
        *out_x = node->x;
        *out_y = node->y;
        *out_w = node->width;
        *out_h = node->height;
        return TRUE;
    }
    px = view_matrix[0] * node->x + view_matrix[4] * node->y + view_matrix[8] * node->z + view_matrix[12];
    py = view_matrix[1] * node->x + view_matrix[5] * node->y + view_matrix[9] * node->z + view_matrix[13];
    pz = view_matrix[2] * node->x + view_matrix[6] * node->y + view_matrix[10] * node->z + view_matrix[14];
    aspect = css_width / (css_height > 1.0 ? css_height : 1.0);
    size = view->camera_size > 0.0 ? view->camera_size : 5.0;
    fov = view->fov > 0.0 ? view->fov : 45.0;
    if (view->projection == 1) {
        ndc_x = px / (size * aspect);
        ndc_y = py / size;
        ppu = css_height / (2.0 * size);
    } else {
        double depth = -pz;
        double focal;
        if (!(depth > 0.05)) return FALSE;
        focal = 1.0 / tan((fov * G_PI / 180.0) / 2.0);
        ndc_x = (focal / aspect) * px / depth;
        ndc_y = focal * py / depth;
        ppu = (css_height / 2.0) * focal / depth;
    }
    *out_x = (ndc_x * 0.5 + 0.5) * css_width;
    *out_y = (0.5 - ndc_y * 0.5) * css_height;
    *out_w = node->width * ppu;
    *out_h = node->height * ppu;
    return TRUE;
}

static void draw_scene_content(GraphicsView *view, int width, int height, float scale)
{
    float view_matrix[16];
    float projection[16];
    float view_projection[16];
    const char *error = NULL;
    double aspect;
    double css_width;
    double css_height;
    guint index;
    if (width < 1 || height < 1) return;
    {
        float sky[3];
        glViewport(0, 0, width, height);
        if (view->world != NULL && graphics_world_sky_rgb(view->world, sky)) {
            glClearColor(sky[0], sky[1], sky[2], 1.0f);
        } else {
            glClearColor(view->clear_color[0], view->clear_color[1],
                         view->clear_color[2], 1.0f);
        }
    }
    glEnable(GL_DEPTH_TEST);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    if (!look_at(view_matrix, view->camera_x, view->camera_y, view->camera_z,
                 view->target_x, view->target_y, view->target_z, &error)) {
        return;
    }
    aspect = (double) width / (double) height;
    css_width = (double) width / (scale > 0.0f ? (double) scale : 1.0);
    css_height = (double) height / (scale > 0.0f ? (double) scale : 1.0);
    if (view->projection == 1) {
        orthographic(projection, view->camera_size, aspect, 0.1, 100.0);
    } else {
        perspective(projection, view->fov, aspect, 0.1, 100.0);
    }
    multiply(view_projection, projection, view_matrix);
    glUseProgram(view->mesh_program);
    glUniformMatrix4fv(view->mesh_vp, 1, GL_FALSE, view_projection);
    {
        GPtrArray *meshes = g_ptr_array_new();
        GPtrArray *alpha_meshes = g_ptr_array_new();
        guint start = 0;
        for (index = 0; index < view->order->len; index++) {
            GraphicsNode *node = g_ptr_array_index(view->order, index);
            gboolean alpha;
            if (!node->mesh || !node->enabled) continue;
            alpha = node->material != NULL && g_str_equal(node->material->blend, "alpha") &&
                !(node->material->cutoff > 0.0);
            g_ptr_array_add(alpha ? alpha_meshes : meshes, node);
        }
        for (index = 1; index < alpha_meshes->len; index++) {
            GraphicsNode *node = g_ptr_array_index(alpha_meshes, index);
            double distance = (node->x - view->camera_x) * (node->x - view->camera_x) +
                (node->y - view->camera_y) * (node->y - view->camera_y) +
                (node->z - view->camera_z) * (node->z - view->camera_z);
            guint at = index;
            while (at > 0) {
                GraphicsNode *prev = g_ptr_array_index(alpha_meshes, at - 1);
                double prev_distance = (prev->x - view->camera_x) * (prev->x - view->camera_x) +
                    (prev->y - view->camera_y) * (prev->y - view->camera_y) +
                    (prev->z - view->camera_z) * (prev->z - view->camera_z);
                if (prev_distance >= distance) break;
                alpha_meshes->pdata[at] = prev;
                at--;
            }
            alpha_meshes->pdata[at] = node;
        }
        for (index = 0; index < alpha_meshes->len; index++) {
            g_ptr_array_add(meshes, g_ptr_array_index(alpha_meshes, index));
        }
        g_ptr_array_free(alpha_meshes, TRUE);
        while (start < meshes->len) {
            GraphicsNode *first = g_ptr_array_index(meshes, start);
            gboolean transparent = first->material != NULL && g_str_equal(first->material->blend, "alpha") &&
                !(first->material->cutoff > 0.0);
            gboolean shared = !transparent && !first->skinned;
            guint end = start + 1;
            MeshGeometry *geometry;
            GArray *data = g_array_new(FALSE, FALSE, sizeof(float));
            int count;
            guint i;
            if (shared) {
                while (end < meshes->len) {
                    GraphicsNode *next = g_ptr_array_index(meshes, end);
                    gboolean nextTransparent = next->material != NULL && g_str_equal(next->material->blend, "alpha") &&
                        !(next->material->cutoff > 0.0);
                    const char *keyA = first->mesh3d != NULL ? first->mesh_path : "box";
                    const char *keyB = next->mesh3d != NULL ? next->mesh_path : "box";
                    gboolean same;
                    if (nextTransparent || next->skinned) break;
                    same = g_str_equal(keyA, keyB);
                    if (same) {
                        if (first->material == NULL && next->material == NULL) same = TRUE;
                        else if (first->material == NULL || next->material == NULL) same = FALSE;
                        else same = g_str_equal(first->material->shader, next->material->shader) &&
                            g_str_equal(first->material->albedo, next->material->albedo) &&
                            g_str_equal(first->material->blend, next->material->blend) &&
                            g_str_equal(first->material->color, next->material->color);
                    }
                    if (!same) break;
                    end++;
                }
            }
            for (i = start; i < end; i++) {
                GraphicsNode *node = g_ptr_array_index(meshes, i);
                float t[16], rz[16], ry[16], rx[16], s[16], model[16];
                float a[16], b[16], c[16];
                float color[4] = { node->color[0], node->color[1], node->color[2], node->color[3] };
                float fog[3];
                translation(t, node->x, node->y, node->z);
                rotation_z(rz, node->rotation_z);
                rotation_y(ry, node->rotation_y);
                rotation_x(rx, node->rotation_x);
                scaling(s, node->width, node->height, node->depth);
                multiply(a, rx, s);
                multiply(b, ry, a);
                multiply(c, rz, b);
                multiply(model, t, c);
                if (view->world != NULL && graphics_world_fog_rgb(view->world, fog)) {
                    double dx = node->x - view->camera_x, dy = node->y - view->camera_y, dz = node->z - view->camera_z;
                    double amount = graphics_world_fog_factor(view->world, sqrt(dx * dx + dy * dy + dz * dz));
                    color[0] = (float) (color[0] + (fog[0] - color[0]) * amount);
                    color[1] = (float) (color[1] + (fog[1] - color[1]) * amount);
                    color[2] = (float) (color[2] + (fog[2] - color[2]) * amount);
                }
                g_array_append_vals(data, model, 16);
                g_array_append_vals(data, color, 4);
            }
            geometry = mesh_geometry_for(view, first);
            count = geometry != NULL ? geometry->count : 36;
            glBindVertexArray(geometry != NULL ? geometry->vao : view->box_vao);
            glBindBuffer(GL_ARRAY_BUFFER, view->mesh_instance_buffer);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (data->len * sizeof(float)), data->data, GL_DYNAMIC_DRAW);
            g_array_free(data, TRUE);
            for (int attribute = 3; attribute <= 7; attribute++) {
                glEnableVertexAttribArray((GLuint) attribute);
                glVertexAttribPointer((GLuint) attribute, 4, GL_FLOAT, GL_FALSE, 80,
                                      (const void *) (intptr_t) ((attribute - 3) * 16));
                glVertexAttribDivisor((GLuint) attribute, 1);
            }
            {
                float materialColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
                if (first->material != NULL) color_from_text(first->material->color, materialColor);
                glUniform4fv(view->mesh_material, 1, materialColor);
                glUniform1f(view->mesh_cutoff, first->material != NULL ? (float) first->material->cutoff : 0.0f);
                glUniform1f(view->mesh_unlit, first->material != NULL && g_str_equal(first->material->shader, "unlit") ? 1.0f : 0.0f);
                {
                    GLuint texture = view->white_texture;
                    SpriteImage *image = NULL;
                    if (first->albedo_image != NULL && first->albedo_image[0] != '\0') {
                        image = g_hash_table_lookup(view->images, first->albedo_image);
                        if (image != NULL) texture = image->texture;
                    }
                    glActiveTexture(GL_TEXTURE0);
                    glBindTexture(GL_TEXTURE_2D, texture);
                    if (image != NULL) texture_params(image->nearest, image->repeat);
                    else texture_params(FALSE, FALSE);
                    glUniform1i(view->mesh_albedo, 0);
                    glUniform1f(view->mesh_has_albedo, image != NULL ? 1.0f : 0.0f);
                }
            }
            if (transparent) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glDepthMask(GL_FALSE);
            }
            glDrawArraysInstanced(GL_TRIANGLES, 0, count, (GLsizei) (end - start));
            for (int attribute = 3; attribute <= 7; attribute++) glVertexAttribDivisor((GLuint) attribute, 0);
            if (transparent) {
                glDepthMask(GL_TRUE);
                glDisable(GL_BLEND);
            }
            start = end;
        }
        g_ptr_array_free(meshes, TRUE);
    }
    glDisable(GL_CULL_FACE);
    if (view->world != NULL) {
        GPtrArray *ribbon_ids = graphics_world_ribbon_ids(view->world);
        if (ribbon_ids != NULL && ribbon_ids->len > 0) {
            glUseProgram(view->ribbon_program);
            glBindVertexArray(view->ribbon_vao);
            glBindBuffer(GL_ARRAY_BUFFER, view->ribbon_buffer);
            glUniformMatrix4fv(view->ribbon_vp, 1, GL_FALSE, view_projection);
            for (index = 0; index < ribbon_ids->len; index++) {
                const char *id = g_ptr_array_index(ribbon_ids, index);
                char *json = NULL;
                if (graphics_world_ribbon(view->world, id, &json) != NULL || json == NULL) continue;
                {
                    JsonParser *parser = json_parser_new();
                    if (json_parser_load_from_data(parser, json, -1, NULL)) {
                        JsonNode *root = json_parser_get_root(parser);
                        if (root != NULL && JSON_NODE_HOLDS_ARRAY(root)) {
                            JsonArray *segments = json_node_get_array(root);
                            guint si;
                            for (si = 0; si < json_array_get_length(segments); si++) {
                                JsonNode *seg_node = json_array_get_element(segments, si);
                                JsonObject *seg;
                                float pts[18];
                                float color[4];
                                if (seg_node == NULL || !JSON_NODE_HOLDS_OBJECT(seg_node)) continue;
                                seg = json_node_get_object(seg_node);
                                {
                                    double x = json_object_get_double_member(seg, "x");
                                    double y = json_object_get_double_member(seg, "y");
                                    double z = json_object_get_double_member(seg, "z");
                                    JsonArray *right = json_object_get_array_member(seg, "right");
                                    JsonArray *down = json_object_get_array_member(seg, "down");
                                    JsonArray *end_down = json_object_get_array_member(seg, "endDown");
                                    double rx = json_array_get_double_element(right, 0), ry = json_array_get_double_element(right, 1), rz = json_array_get_double_element(right, 2);
                                    double dx = json_array_get_double_element(down, 0), dy = json_array_get_double_element(down, 1), dz = json_array_get_double_element(down, 2);
                                    double ex = json_array_get_double_element(end_down, 0), ey = json_array_get_double_element(end_down, 1), ez = json_array_get_double_element(end_down, 2);
                                    float v[6][3] = {
                                        { (float) x, (float) y, (float) z },
                                        { (float) (x + rx), (float) (y + ry), (float) (z + rz) },
                                        { (float) (x + dx), (float) (y + dy), (float) (z + dz) },
                                        { (float) (x + rx), (float) (y + ry), (float) (z + rz) },
                                        { (float) (x + dx), (float) (y + dy), (float) (z + dz) },
                                        { (float) (x + rx + ex), (float) (y + ry + ey), (float) (z + rz + ez) },
                                    };
                                    memcpy(pts, v, sizeof pts);
                                }
                                ribbon_color(json_object_get_string_member(seg, "color"), color);
                                glBufferData(GL_ARRAY_BUFFER, sizeof pts, pts, GL_DYNAMIC_DRAW);
                                glUniform4fv(view->ribbon_color, 1, color);
                                glDrawArrays(GL_TRIANGLES, 0, 6);
                            }
                        }
                    }
                    g_object_unref(parser);
                }
                g_free(json);
            }
        }
        if (ribbon_ids != NULL) g_ptr_array_free(ribbon_ids, TRUE);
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
        double sx, sy, sw, sh;
        SpriteImage *image = NULL;
        if (node->mesh || !node->enabled) continue;
        if (!sprite_pixels(view, view_matrix, node, css_width, css_height,
                           &sx, &sy, &sw, &sh)) {
            continue;
        }
        glUniform4f(view->sprite_rect, (float) sx, (float) sy,
                    (float) sw, (float) sh);
        glUniform2f(view->sprite_anchor, (float) node->anchor_x, (float) node->anchor_y);
        glUniform1f(view->sprite_rotation, (float) (node->rotation * G_PI / 180.0));
        glUniform1f(view->sprite_circle, node->circle ? 1.0f : 0.0f);
        glUniform4fv(view->sprite_color, 1, node->color);
        glUniform4f(view->sprite_uv, node->u0, node->v0, node->u1, node->v1);
        if (node->image != NULL && node->image[0] != '\0') {
            image = g_hash_table_lookup(view->images, node->image);
        }
        glBindTexture(GL_TEXTURE_2D, sprite_texture(view, node->image));
        if (image != NULL) {
            texture_params(image->nearest, node->tile ? TRUE : image->repeat);
        } else {
            texture_params(FALSE, FALSE);
        }
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    glDisable(GL_BLEND);
    glBindVertexArray(0);
}

static void delete_scene_target(GraphicsView *view)
{
    if (view->target_fbo != 0) glDeleteFramebuffers(1, &view->target_fbo);
    if (view->resolve_fbo != 0) glDeleteFramebuffers(1, &view->resolve_fbo);
    if (view->target_color != 0) glDeleteRenderbuffers(1, &view->target_color);
    if (view->target_depth != 0) glDeleteRenderbuffers(1, &view->target_depth);
    if (view->resolve_texture != 0) glDeleteTextures(1, &view->resolve_texture);
    view->target_fbo = 0;
    view->resolve_fbo = 0;
    view->target_color = 0;
    view->target_depth = 0;
    view->resolve_texture = 0;
}

static void msaa_unavailable(GraphicsView *view, int requested)
{
    if (view->msaa_message_logged) return;
    view->msaa_message_logged = TRUE;
    g_warning("MSAA %d is unavailable.", requested);
}

static GLuint scene_texture(int width, int height)
{
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return texture;
}

static void ensure_scene_target(GraphicsView *view, int width, int height)
{
    int requested = view->quality_msaa;
    gboolean grade = view->quality_grade;
    int samples;
    if (view->target_width == width && view->target_height == height &&
        view->target_requested == requested && view->target_grade == grade) return;
    delete_scene_target(view);
    view->target_width = width;
    view->target_height = height;
    view->target_requested = requested;
    view->target_grade = grade;
    view->target_samples = 1;
    if (requested <= 1 && !grade) return;
    samples = requested;
    if (samples > 1 && (view->max_samples < samples)) {
        samples = 1;
        msaa_unavailable(view, requested);
    }
    if (samples > 1) {
        GLuint fbo = 0, color = 0, depth = 0;
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glGenRenderbuffers(1, &color);
        glBindRenderbuffer(GL_RENDERBUFFER, color);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, width, height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
        glGenRenderbuffers(1, &depth);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, width, height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
            view->target_fbo = fbo;
            view->target_color = color;
            view->target_depth = depth;
            view->target_samples = samples;
            if (grade) {
                view->resolve_texture = scene_texture(width, height);
                glGenFramebuffers(1, &view->resolve_fbo);
                glBindFramebuffer(GL_FRAMEBUFFER, view->resolve_fbo);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                       view->resolve_texture, 0);
            }
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            return;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &fbo);
        glDeleteRenderbuffers(1, &color);
        glDeleteRenderbuffers(1, &depth);
        msaa_unavailable(view, requested);
    }
    if (!grade) return;
    {
        GLuint fbo = 0, depth = 0;
        view->resolve_texture = scene_texture(width, height);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                               view->resolve_texture, 0);
        glGenRenderbuffers(1, &depth);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        view->target_fbo = fbo;
        view->target_depth = depth;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
}

/* GtkGLArea presents its own framebuffer. Framebuffer 0 is not that buffer. */
static void bind_widget_framebuffer(GraphicsView *view)
{
    if (view != NULL && view->area != NULL) {
        gtk_gl_area_attach_buffers(GTK_GL_AREA(view->area));
    }
}

static void draw_grade(GraphicsView *view, GLuint texture, int width, int height)
{
    bind_widget_framebuffer(view);
    glViewport(0, 0, width, height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glUseProgram(view->grade_program);
    glBindVertexArray(view->quad_vao);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glUniform1i(view->grade_scene, 0);
    glUniform1f(view->grade_contrast, view->grade_contrast_value);
    glUniform1f(view->grade_brightness, view->grade_brightness_value);
    glUniform1f(view->grade_saturate, view->grade_saturate_value);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

static void draw_scene(GraphicsView *view, int width, int height, float scale)
{
    ensure_scene_target(view, width, height);
    if (view->target_fbo != 0) glBindFramebuffer(GL_FRAMEBUFFER, view->target_fbo);
    else bind_widget_framebuffer(view);
    draw_scene_content(view, width, height, scale);
    if (view->target_fbo == 0) return;
    if (view->target_samples > 1) {
        if (view->quality_grade) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, view->target_fbo);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, view->resolve_fbo);
            glBlitFramebuffer(0, 0, width, height, 0, 0, width, height,
                              GL_COLOR_BUFFER_BIT, GL_NEAREST);
            draw_grade(view, view->resolve_texture, width, height);
        } else {
            bind_widget_framebuffer(view);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, view->target_fbo);
            glBlitFramebuffer(0, 0, width, height, 0, 0, width, height,
                              GL_COLOR_BUFFER_BIT, GL_NEAREST);
            bind_widget_framebuffer(view);
        }
        return;
    }
    if (view->quality_grade) draw_grade(view, view->resolve_texture, width, height);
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

static void step_world(GraphicsView *view, double dt)
{
    GraphicsWorld *world = view->world;
    const char *error = NULL;
    if (world == NULL) return;
    error = graphics_world_begin_frame(world, dt);
    if (error == NULL) error = graphics_world_drain(world, view->script_invoke, view->script_data);
    if (error == NULL) error = graphics_world_step_fixed(world, view->script_invoke, view->script_data);
    if (error == NULL) error = graphics_world_queue_phase(world, "update");
    if (error == NULL) error = graphics_world_drain(world, view->script_invoke, view->script_data);
    if (error == NULL) {
        graphics_world_sample_animation(world);
        error = graphics_world_drain(world, view->script_invoke, view->script_data);
    }
    if (error == NULL) error = graphics_world_queue_phase(world, "lateUpdate");
    if (error == NULL) error = graphics_world_drain(world, view->script_invoke, view->script_data);
    if (error == NULL) error = graphics_world_finish_frame(world);
    if (error == NULL) error = graphics_world_step_timers(world, view->script_invoke, view->script_data);
    if (error == NULL) error = graphics_view_sync(view);
    if (error != NULL && view->report != NULL) view->report(view->handler_data, error);
}

static gboolean on_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data)
{
    GraphicsView *view = user_data;
    int width;
    int height;
    gint64 now;
    double dt;
    gboolean paused;
    if (view->dead || view->failed) return G_SOURCE_REMOVE;
    begin_input_frame(widget, clock);
    width = gtk_widget_get_width(widget);
    height = gtk_widget_get_height(widget);
    if (view->world != NULL && width > 0 && height > 0) {
        graphics_world_set_viewport(view->world, (double) width, (double) height);
    }
    now = g_get_monotonic_time();
    dt = 0.0;
    if (view->have_step) {
        dt = (now - view->last_step_usec) / 1000000.0;
        if (dt < 0.0) dt = 0.0;
    }
    view->last_step_usec = now;
    view->have_step = TRUE;
    paused = view->world != NULL && graphics_world_is_paused(view->world);
    if (!paused && width > 0 && height > 0) step_world(view, dt);
    if (view->dead || view->failed || view->area == NULL) return G_SOURCE_REMOVE;
    paused = view->world != NULL && graphics_world_is_paused(view->world);
    if (!paused && view->world != NULL && graphics_world_has_motion(view->world)) {
        view->animating = TRUE;
    }
    if (!paused && view->animating && view->frame != NULL && width > 0 && height > 0) {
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
    gboolean consumed = FALSE;
    const char *error = NULL;
    if (view->dead || view->failed) return;
    if (view->world != NULL) {
        consumed = graphics_world_offer_pointer(view->world, type, x, y, 0);
        error = graphics_world_drain(view->world, view->script_invoke, view->script_data);
        if (error == NULL) error = graphics_view_sync(view);
        if (error != NULL && view->report != NULL) view->report(view->handler_data, error);
    }
    if (consumed || view->pointer == NULL) return;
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
    if (view->order != NULL) g_ptr_array_free(view->order, TRUE);
    if (view->images != NULL) g_hash_table_destroy(view->images);
    if (view->mesh_geometries != NULL) g_hash_table_destroy(view->mesh_geometries);
    if (view->world != NULL) graphics_world_free(view->world);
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

static const char *node_from_visual(GraphicsView *view, const GraphicsVisual *visual, GraphicsNode **out)
{
    GraphicsNode *node = g_new0(GraphicsNode, 1);
    const char *error = NULL;
    float img_u0 = 0.0f;
    float img_v0 = 0.0f;
    float img_u1 = 1.0f;
    float img_v1 = 1.0f;
    node->id = g_strdup(visual->id != NULL ? visual->id : "");
    node->mesh = visual->kind == GRAPHICS_PART_MESH;
    node->x = visual->x;
    node->y = visual->y;
    node->z = visual->z;
    node->width = visual->width;
    node->height = visual->height;
    node->depth = visual->depth;
    node->rotation = visual->rotation;
    node->rotation_x = visual->rotation_x;
    node->rotation_y = visual->rotation_y;
    node->rotation_z = visual->rotation_z;
    node->anchor_x = visual->anchor_x;
    node->anchor_y = visual->anchor_y;
    node->circle = visual->circle;
    node->enabled = TRUE;
    node->tag = g_strdup(visual->tag != NULL ? visual->tag : "");
    node->layer = visual->layer;
    node->space = g_strdup(visual->space_name != NULL && visual->space_name[0] != '\0'
                           ? visual->space_name
                           : (node->mesh ? "world" : "screen"));
    node->tile = visual->tile;
    node->u1 = 1.0f;
    node->v1 = 1.0f;
    color_from_text(visual->color, node->color);
    if (node->mesh) {
        node->mesh3d = visual->mesh;
        node->material = visual->material;
        node->skinned = visual->skinned;
        node->mesh_path = g_strdup(visual->mesh != NULL && visual->mesh_path != NULL ? visual->mesh_path : "");
        if (visual->skinned && visual->skin_vertices != NULL && visual->mesh != NULL) {
            node->skin_vertex_count = (int) visual->mesh->render_vertex_count;
            node->skin_vertices = g_new(float, (gsize) node->skin_vertex_count * 6u);
            memcpy(node->skin_vertices, visual->skin_vertices->data,
                   sizeof(float) * (gsize) node->skin_vertex_count * 6u);
        }
        if (visual->material != NULL && visual->material->albedo != NULL && visual->material->albedo[0] != '\0') {
            error = ensure_image(view, visual->material->albedo, &node->albedo_image, &img_u0, &img_v0, &img_u1, &img_v1);
        }
    } else {
        node->mesh_path = g_strdup("");
    }
    if (!node->mesh && visual->image != NULL && visual->image[0] != '\0') {
        char *font_image = NULL;
        const char *image_path = visual->image;
        if (strstr(node->id, "#glyph") != NULL) {
            font_image = graphics_world_font_image(visual->image);
            if (font_image != NULL) image_path = font_image;
        }
        error = ensure_image(view, image_path, &node->image, &img_u0, &img_v0, &img_u1, &img_v1);
        g_free(font_image);
    }
    if (error != NULL) {
        g_free(node->id);
        g_free(node->tag);
        g_free(node->image);
        g_free(node->space);
        g_free(node->mesh_path);
        g_free(node->albedo_image);
        g_free(node);
        return error;
    }
    if (!node->mesh) {
        if (visual->has_uv) {
            node->u0 = (float) visual->u0;
            node->v0 = (float) visual->v0;
            node->u1 = (float) visual->u1;
            node->v1 = (float) visual->v1;
        } else {
            node->u0 = img_u0;
            node->v0 = img_v0;
            node->u1 = img_u1;
            node->v1 = img_v1;
            if (visual->flip_x) {
                float swap = node->u0;
                node->u0 = node->u1;
                node->u1 = swap;
            }
            if (visual->flip_y) {
                float swap = node->v0;
                node->v0 = node->v1;
                node->v1 = swap;
            }
        }
    }
    *out = node;
    return NULL;
}

typedef struct {
    GraphicsView *view;
    const char *error;
} SpriteSync;

static void define_imported_sprites(GraphicsWorld *world, const char *normalized,
                                    const char *raw_file, JsonObject *document,
                                    int tex_width, int tex_height)
{
    if (document == NULL) return;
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
                GraphicsSpriteRect rect;
                char *key;
                if (item == NULL || !JSON_NODE_HOLDS_OBJECT(item)) continue;
                sprite = json_node_get_object(item);
                if (!json_string_member(sprite, "name", &sprite_name)) continue;
                if (!object_rect(sprite, &a, &b, &c, &d)) continue;
                rect.u0 = a;
                rect.v0 = b;
                rect.u1 = c;
                rect.v1 = d;
                rect.tex_width = (double) tex_width;
                rect.tex_height = (double) tex_height;
                rect.has_size = tex_width > 0 && tex_height > 0;
                key = g_strdup_printf("%s#%s", normalized, sprite_name);
                graphics_world_define_sprite(world, key, &rect);
                g_free(key);
                if (raw_file != NULL && !g_str_equal(raw_file, normalized)) {
                    key = g_strdup_printf("%s#%s", raw_file, sprite_name);
                    graphics_world_define_sprite(world, key, &rect);
                    g_free(key);
                }
            }
        }
    }
    if (json_object_has_member(document, "table")) {
        JsonNode *node = json_object_get_member(document, "table");
        if (node != NULL && JSON_NODE_HOLDS_OBJECT(node)) {
            JsonObject *table = json_node_get_object(node);
            GList *members = json_object_get_members(table);
            for (GList *entry = members; entry != NULL; entry = entry->next) {
                const char *key = entry->data;
                JsonNode *item = json_object_get_member(table, key);
                float a, b, c, d;
                GraphicsSpriteRect rect;
                if (item == NULL || !JSON_NODE_HOLDS_OBJECT(item)) continue;
                if (!object_rect(json_node_get_object(item), &a, &b, &c, &d)) continue;
                rect.u0 = a;
                rect.v0 = b;
                rect.u1 = c;
                rect.v1 = d;
                rect.tex_width = (double) tex_width;
                rect.tex_height = (double) tex_height;
                rect.has_size = tex_width > 0 && tex_height > 0;
                graphics_world_define_sprite(world, key, &rect);
            }
            g_list_free(members);
        }
    }
}

static void sync_sprite_image(const char *raw, gpointer user)
{
    SpriteSync *sync = user;
    GraphicsView *view = sync->view;
    char *normalized = NULL;
    char *raw_file = NULL;
    const char *hash;
    float u0, v0, u1, v1;
    SpriteImage *image;
    JsonObject *document;
    const char *error;
    if (sync->error != NULL || raw == NULL || raw[0] == '\0') return;
    error = ensure_image(view, raw, &normalized, &u0, &v0, &u1, &v1);
    if (error != NULL) {
        sync->error = error;
        return;
    }
    hash = strchr(raw, '#');
    raw_file = hash != NULL ? g_strndup(raw, (gsize) (hash - raw)) : g_strdup(raw);
    image = normalized != NULL ? g_hash_table_lookup(view->images, normalized) : NULL;
    document = normalized != NULL ? import_document(normalized) : NULL;
    if (image != NULL) {
        if (document != NULL) {
            define_imported_sprites(view->world, normalized, raw_file, document,
                                    image->width, image->height);
        }
        graphics_world_note_texture_size(view->world, normalized,
                                         (double) image->width, (double) image->height);
        if (!g_str_equal(raw_file, normalized)) {
            graphics_world_note_texture_size(view->world, raw_file,
                                             (double) image->width, (double) image->height);
        }
    }
    if (document != NULL) json_object_unref(document);
    g_free(raw_file);
    g_free(normalized);
}

static void adopt_draw_list(GraphicsView *view, GHashTable *nodes, GPtrArray *order)
{
    if (view->nodes != NULL) g_hash_table_destroy(view->nodes);
    if (view->order != NULL) g_ptr_array_free(view->order, TRUE);
    view->nodes = nodes;
    view->order = order;
    invalidate(view);
}

static void copy_effective_camera(GraphicsView *view)
{
    GraphicsCamera camera;
    if (view->world == NULL || !graphics_world_effective_camera(view->world, &camera)) return;
    view->camera_x = camera.x;
    view->camera_y = camera.y;
    view->camera_z = camera.z;
    view->target_x = camera.target_x;
    view->target_y = camera.target_y;
    view->target_z = camera.target_z;
    view->fov = camera.fov;
    view->projection = camera.projection;
    view->camera_size = camera.size > 0.0 ? camera.size : 5.0;
}

const char *graphics_view_sync(GraphicsView *view)
{
    GPtrArray *visuals;
    GHashTable *nodes;
    GPtrArray *order;
    SpriteSync sync;
    guint index;
    const char *error = NULL;
    if (view == NULL || view->dead || view->failed || view->world == NULL) {
        return "Graphics is unavailable.";
    }
    sync.view = view;
    sync.error = NULL;
    graphics_world_visit_sprite_images(view->world, sync_sprite_image, &sync);
    if (sync.error != NULL) return sync.error;
    visuals = graphics_world_visuals(view->world);
    nodes = g_hash_table_new(g_str_hash, g_str_equal);
    order = g_ptr_array_new_with_free_func(free_node);
    for (index = 0; index < visuals->len; index++) {
        GraphicsVisual *visual = g_ptr_array_index(visuals, index);
        GraphicsNode *node = NULL;
        error = node_from_visual(view, visual, &node);
        if (error != NULL) break;
        if (!g_hash_table_contains(nodes, node->id)) {
            g_hash_table_insert(nodes, node->id, node);
        }
        g_ptr_array_add(order, node);
    }
    g_ptr_array_free(visuals, TRUE);
    if (error != NULL) {
        g_hash_table_destroy(nodes);
        g_ptr_array_free(order, TRUE);
        return error;
    }
    adopt_draw_list(view, nodes, order);
    copy_effective_camera(view);
    return NULL;
}

static char *restore_previous_world(GraphicsView *view, GraphicsWorld *previous, GraphicsWorld *attempt,
                                    const char *message)
{
    view->world = previous;
    graphics_world_free(attempt);
    graphics_view_sync(view);
    return g_strdup(message);
}

char *graphics_view_apply_scene(GraphicsView *view)
{
    GraphicsLoadedScene loaded;
    GraphicsWorld *attempt = NULL;
    GraphicsWorld *previous;
    GraphicsCamera camera;
    char *error = NULL;
    const char *world_error;
    guint index;
    if (view == NULL || view->dead || view->failed) return g_strdup("Graphics is unavailable.");
    if (view->scene == NULL || view->scene[0] == '\0') {
        view->scene_loaded = TRUE;
        return NULL;
    }
    memset(&loaded, 0, sizeof loaded);
    error = graphics_scene_load_path(view->scene, read_embedded_text, NULL, &loaded);
    if (error != NULL) return error;
    attempt = new_live_world(view->id);
    for (index = 0; loaded.placements != NULL && index < loaded.placements->len; index++) {
        world_error = graphics_world_place(attempt, g_ptr_array_index(loaded.placements, index));
        if (world_error != NULL) {
            error = g_strdup(world_error);
            break;
        }
    }
    if (error == NULL && loaded.camera.present) {
        memset(&camera, 0, sizeof camera);
        camera.y = 1.2;
        camera.z = 3.4;
        camera.fov = 45.0;
        camera.size = 5.0;
        if (loaded.camera.fields & GRAPHICS_CAMERA_X) camera.x = loaded.camera.camera.x;
        if (loaded.camera.fields & GRAPHICS_CAMERA_Y) camera.y = loaded.camera.camera.y;
        if (loaded.camera.fields & GRAPHICS_CAMERA_Z) camera.z = loaded.camera.camera.z;
        if (loaded.camera.fields & GRAPHICS_CAMERA_TARGET_X) camera.target_x = loaded.camera.camera.target_x;
        if (loaded.camera.fields & GRAPHICS_CAMERA_TARGET_Y) camera.target_y = loaded.camera.camera.target_y;
        if (loaded.camera.fields & GRAPHICS_CAMERA_TARGET_Z) camera.target_z = loaded.camera.camera.target_z;
        if (loaded.camera.fields & GRAPHICS_CAMERA_FOV) camera.fov = loaded.camera.camera.fov;
        if (loaded.camera.fields & GRAPHICS_CAMERA_SIZE) camera.size = loaded.camera.camera.size;
        if (loaded.camera.fields & GRAPHICS_CAMERA_ORTHOGRAPHIC) camera.projection = loaded.camera.camera.projection;
        world_error = graphics_world_set_camera(attempt, &camera);
        if (world_error != NULL) error = g_strdup(world_error);
    }
    if (error != NULL) {
        graphics_world_free(attempt);
        graphics_loaded_scene_clear(&loaded);
        return error;
    }
    previous = view->world;
    view->world = attempt;
    graphics_loaded_apply_environment(&loaded, attempt, TRUE);
    world_error = graphics_world_drain(attempt, view->script_invoke, view->script_data);
    if (world_error != NULL) {
        graphics_loaded_scene_clear(&loaded);
        return restore_previous_world(view, previous, attempt, world_error);
    }
    world_error = graphics_view_sync(view);
    if (world_error != NULL) {
        graphics_loaded_scene_clear(&loaded);
        return restore_previous_world(view, previous, attempt, world_error);
    }
    graphics_world_free(previous);
    view->scene_loaded = TRUE;
    graphics_loaded_scene_clear(&loaded);
    return NULL;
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

void graphics_view_replace_handlers(GraphicsView *view,
                                    GraphicsFrameHandler frame,
                                    GraphicsPointerHandler pointer,
                                    GraphicsReportHandler report,
                                    gpointer data,
                                    GDestroyNotify destroy)
{
    if (view == NULL) return;
    view->frame = frame;
    view->pointer = pointer;
    view->report = report;
    view->handler_data = data;
    view->handler_destroy = destroy;
}

void graphics_view_get_handlers(const GraphicsView *view, GraphicsViewHandlers *handlers)
{
    if (handlers == NULL) return;
    memset(handlers, 0, sizeof *handlers);
    if (view == NULL) return;
    handlers->frame = view->frame;
    handlers->pointer = view->pointer;
    handlers->report = view->report;
    handlers->data = view->handler_data;
    handlers->destroy = view->handler_destroy;
}

void graphics_view_restore_handlers(GraphicsView *view, const GraphicsViewHandlers *handlers)
{
    if (view == NULL || handlers == NULL) return;
    view->frame = handlers->frame;
    view->pointer = handlers->pointer;
    view->report = handlers->report;
    view->handler_data = handlers->data;
    view->handler_destroy = handlers->destroy;
}

void graphics_view_set_animating(GraphicsView *view, gboolean animating)
{
    view->animating = animating;
    if (animating) invalidate(view);
}

GraphicsWorld *graphics_view_world(GraphicsView *view)
{
    return view == NULL ? NULL : view->world;
}

void graphics_view_set_script_invoke(GraphicsView *view, GraphicsWorldInvoke invoke, gpointer data)
{
    if (view == NULL) return;
    view->script_invoke = invoke;
    view->script_data = data;
}

const char *graphics_view_drain(GraphicsView *view)
{
    if (view == NULL || view->world == NULL) return "Graphics is unavailable.";
    return graphics_world_drain(view->world, view->script_invoke, view->script_data);
}

GtkWidget *graphics_view_new(const char *id, const char *background)
{
    GraphicsView *view = g_new0(GraphicsView, 1);
    GtkWidget *area = gtk_gl_area_new();
    GtkGesture *click = gtk_gesture_click_new();
    GtkEventController *motion = gtk_event_controller_motion_new();
    view->area = area;
    view->id = g_strdup(id);
    view->nodes = g_hash_table_new(g_str_hash, g_str_equal);
    view->images = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, free_sprite_image);
    view->order = g_ptr_array_new_with_free_func(free_node);
    view->camera_y = 1.2;
    view->camera_z = 3.4;
    view->fov = 45.0;
    view->projection = 0;
    view->camera_size = 5.0;
    view->world = new_live_world(id);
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
