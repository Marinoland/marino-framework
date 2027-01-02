#ifndef MARINO_GRAPHICS_WORLD_H
#define MARINO_GRAPHICS_WORLD_H

#include <glib.h>

/* One graphics control owns one world. Nodes keep a local pose and any
 * number of sprite, mesh, camera, and script parts. Drawing uses the
 * world pose. */

enum {
    GRAPHICS_PART_SPRITE = 0,
    GRAPHICS_PART_MESH = 1,
    GRAPHICS_PART_CAMERA = 2,
    GRAPHICS_PART_SCRIPT = 3,
    GRAPHICS_PART_STICK = 4,
    GRAPHICS_PART_TOUCH = 5,
    GRAPHICS_PART_ANIMATOR = 6,
    GRAPHICS_PART_RECORD = 7
};

enum {
    GRAPHICS_POSE_X = 1u << 0,
    GRAPHICS_POSE_Y = 1u << 1,
    GRAPHICS_POSE_Z = 1u << 2,
    GRAPHICS_POSE_ROTATION = 1u << 3,
    GRAPHICS_POSE_ROTATION_X = 1u << 4,
    GRAPHICS_POSE_ROTATION_Y = 1u << 5,
    GRAPHICS_POSE_ROTATION_Z = 1u << 6,
    GRAPHICS_POSE_SCALE_X = 1u << 7,
    GRAPHICS_POSE_SCALE_Y = 1u << 8,
    GRAPHICS_POSE_SCALE_Z = 1u << 9
};

enum {
    GRAPHICS_LOOK_WIDTH = 1u << 0,
    GRAPHICS_LOOK_HEIGHT = 1u << 1,
    GRAPHICS_LOOK_DEPTH = 1u << 2,
    GRAPHICS_LOOK_ANCHOR_X = 1u << 3,
    GRAPHICS_LOOK_ANCHOR_Y = 1u << 4,
    GRAPHICS_LOOK_COLOR = 1u << 5,
    GRAPHICS_LOOK_CIRCLE = 1u << 6,
    GRAPHICS_LOOK_IMAGE = 1u << 7,
    GRAPHICS_LOOK_SHAPE = 1u << 8,
    GRAPHICS_LOOK_SORTING_LAYER = 1u << 9,
    GRAPHICS_LOOK_ORDER = 1u << 10,
    GRAPHICS_LOOK_FRAME = 1u << 11,
    GRAPHICS_LOOK_SPACE = 1u << 12,
    GRAPHICS_LOOK_FLIP_X = 1u << 13,
    GRAPHICS_LOOK_FLIP_Y = 1u << 14,
    GRAPHICS_LOOK_TILE = 1u << 15
};

enum {
    GRAPHICS_CAMERA_X = 1u << 0,
    GRAPHICS_CAMERA_Y = 1u << 1,
    GRAPHICS_CAMERA_Z = 1u << 2,
    GRAPHICS_CAMERA_TARGET_X = 1u << 3,
    GRAPHICS_CAMERA_TARGET_Y = 1u << 4,
    GRAPHICS_CAMERA_TARGET_Z = 1u << 5,
    GRAPHICS_CAMERA_FOV = 1u << 6,
    GRAPHICS_CAMERA_SIZE = 1u << 7,
    GRAPHICS_CAMERA_ORTHOGRAPHIC = 1u << 8
};

typedef struct _GraphicsWorld GraphicsWorld;

typedef struct {
    double x, y, z;
    double rotation, rotation_x, rotation_y, rotation_z;
    double scale_x, scale_y, scale_z;
} GraphicsPose;

typedef struct {
    int kind;
    double width, height, depth;
    double anchor_x, anchor_y;
    gboolean circle;
    char *color;
    char *image;
    char *shape;
    double target_x, target_y, target_z, fov;
    char *awake;
    char *start;
    char *update;
    char *fixed_update;
    char *late_update;
    char *on_enable;
    char *on_disable;
    char *on_destroy;
    double order;
    int sorting_layer;
    gboolean enabled;
    gboolean started;
    GPtrArray *fields;
    GPtrArray *actions;
    char *frame;
    char *space_name;
    gboolean flip_x;
    gboolean flip_y;
    gboolean tile;
    gboolean has_slice;
    double slice_left, slice_right, slice_top, slice_bottom;
    char *control_action;
    double radius;
    char *base_color;
    char *knob_color;
    gboolean has_drive;
    double drive_x;
    double drive_y;
    char *anim_default;
    GHashTable *anim_clips;
    GPtrArray *anim_states;
    GPtrArray *anim_transitions;
    GHashTable *anim_parameters;
    char *anim_state;
    double anim_time;
    gboolean anim_playing;
    int projection;
    double camera_size;
    double physics_vx;
    double physics_vy;
    double physics_vz;
    double physics_fall;
    double physics_angular_velocity;
    gpointer record; /* JsonObject, owned. Authoring snapshot for components(). */
    gpointer pp8;
} GraphicsPart;

typedef struct {
    char *name;
    char *clip;
    double speed;
    gboolean loop;
} GraphicsAnimState;

typedef struct {
    char *from_state;
    char *to_state;
    char *parameter;
    char *op;
    double number;
    gboolean flag;
    gboolean numeric;
    double duration;
} GraphicsAnimTransition;

typedef struct {
    char *name;
    int kind;
    double number;
    gboolean flag;
} GraphicsAnimParameter;

enum {
    GRAPHICS_VALUE_NUMBER = 0,
    GRAPHICS_VALUE_STRING = 1,
    GRAPHICS_VALUE_BOOL = 2
};

typedef struct {
    double time;
    int kind;
    double number;
    char *text;
    gboolean flag;
} GraphicsClipKey;

typedef struct {
    char *path;
    GArray *keys;
} GraphicsClipTrack;

typedef struct {
    double time;
    char *function;
} GraphicsClipEvent;

typedef struct {
    double length;
    GPtrArray *tracks;
    GPtrArray *events;
} GraphicsClip;

typedef struct {
    double u0, v0, u1, v1;
    double tex_width, tex_height;
    gboolean has_size;
} GraphicsSpriteRect;

typedef struct {
    gboolean button;
    double x;
    double y;
    double value;
} GraphicsActionReading;

void graphics_anim_state_free(gpointer data);
void graphics_anim_transition_free(gpointer data);
void graphics_anim_parameter_free(gpointer data);
void graphics_clip_free(gpointer data);

typedef struct {
    char *name;
    char *source;
} GraphicsScriptAction;

void graphics_script_action_free(gpointer data);

/* on + an ASCII letter, then ASCII letters or digits. */
gboolean graphics_custom_event_name(const char *name);
gboolean graphics_broadcast_name_ok(const char *name);

#define GRAPHICS_FIELD_NUMBER 0
#define GRAPHICS_FIELD_STRING 1
#define GRAPHICS_FIELD_BOOL 2
#define GRAPHICS_FIELD_LIST 3

typedef struct _GraphicsField {
    char *name;
    int kind;
    double number;
    char *text;
    gboolean flag;
    GPtrArray *items;
} GraphicsField;

typedef struct GraphicsPlacement {
    char *id;
    char *parent;
    gboolean enabled;
    char *tag;
    int layer;
    gboolean persist;
    char *scene;
    gboolean base;
    GraphicsPose pose;
    GPtrArray *parts;
    GPtrArray *children;
} GraphicsPlacement;

typedef struct {
    unsigned pose_mask;
    GraphicsPose pose;
    unsigned look_mask;
    double width, height, depth;
    double anchor_x, anchor_y;
    gboolean circle;
    const char *color;
    const char *image;
    const char *shape;
    int sorting_layer;
    double draw_order;
    const char *frame;
    const char *space_name;
    gboolean flip_x;
    gboolean flip_y;
    gboolean tile;
    gboolean has_parent;
    const char *parent;
    gboolean has_enabled;
    gboolean enabled;
    gboolean has_tag;
    const char *tag;
    gboolean has_layer;
    int layer;
    gboolean keep_world;
} GraphicsChanges;

typedef struct {
    double *positions;
    guint position_count;
    guint16 *indices;
    guint index_count;
    double min_x, max_x, min_y, max_y, min_z, max_z;
    float *render_vertices;
    float *render_uvs;
    guint render_vertex_count;
} GraphicsMesh3d;

typedef struct {
    char *shader;
    char *color;
    char *albedo;
    char *blend;
    double cutoff;
} GraphicsMaterial;

typedef struct {
    char *id;
    int kind;
    double x, y, z;
    double width, height, depth;
    double rotation, rotation_x, rotation_y, rotation_z;
    double anchor_x, anchor_y;
    gboolean circle;
    char *color;
    char *image;
    char *shape;
    char *tag;
    int layer;
    double u0, v0, u1, v1;
    gboolean has_uv;
    char *space_name;
    gboolean tile;
    gboolean flip_x;
    gboolean flip_y;
    gboolean sliced;
    int part;
    char *mesh_path;
    char *material_path;
    const GraphicsMesh3d *mesh;
    const GraphicsMaterial *material;
    gboolean skinned;
    GArray *skin_vertices;
} GraphicsVisual;

typedef struct {
    char *id;
    char *parent;
    GPtrArray *children;
    GraphicsPose local;
    GraphicsPose world;
    gboolean enabled;
    gboolean active;
    char *tag;
    int layer;
    char *scene;
    GPtrArray *parts;
} GraphicsNodeDetail;

enum {
    GRAPHICS_BROADCAST_NUMBER = 1,
    GRAPHICS_BROADCAST_STRING = 2,
    GRAPHICS_BROADCAST_BOOL = 3,
    GRAPHICS_BROADCAST_NULL = 4
};

typedef struct {
    gboolean has_text;
    char *text;
    gboolean has_value;
    int value_kind;
    double value_number;
    char *value_text;
    gboolean value_bool;
    gboolean has_checked;
    gboolean checked_null;
    gboolean checked;
    gboolean has_from;
    double from;
    gboolean has_index;
    double index;
    gboolean has_place;
    char *place;
} GraphicsBroadcastExtra;

typedef struct {
    double x, y, z;
    double target_x, target_y, target_z;
    double fov;
    int projection;
    double size;
} GraphicsCamera;

typedef struct {
    gboolean present;
    unsigned fields;
    GraphicsCamera camera;
} GraphicsSceneCamera;

typedef void (*GraphicsWorldInvoke)(gpointer data,
                                    const char *source,
                                    const char *type,
                                    const char *target_id,
                                    double time,
                                    double dt,
                                    const char *fields_json,
                                    const char *extra_json,
                                    int timer_id);

GraphicsWorld *graphics_world_new(const char *view_id);
void graphics_world_use_shared_mixer(GraphicsWorld *world);
void graphics_world_free(GraphicsWorld *world);

GraphicsPose graphics_pose_identity(void);
GraphicsPlacement *graphics_placement_new(const char *id);
void graphics_placement_free(gpointer data);
GraphicsPart *graphics_part_new(int kind);
void graphics_part_free(gpointer data);
void graphics_field_free(gpointer data);
GraphicsField *graphics_field_copy(const GraphicsField *field);
GPtrArray *graphics_fields_copy(GPtrArray *fields);
char *graphics_fields_json(GPtrArray *fields);
char *graphics_field_canonical(const GraphicsField *field);
char *graphics_color_normalize(const char *text, const char **error);

char *graphics_world_unique_id(GraphicsWorld *world);
const char *graphics_world_place(GraphicsWorld *world, const GraphicsPlacement *placement);
const char *graphics_world_apply_look(GraphicsWorld *world, GPtrArray *parts,
                                      const GraphicsChanges *changes, gboolean strict);
const char *graphics_world_set(GraphicsWorld *world, const char *id, const GraphicsChanges *changes);
const char *graphics_world_set_component_enabled(GraphicsWorld *world, const char *id,
                                                 int index, gboolean enabled);
const char *graphics_world_add_component(GraphicsWorld *world, const char *id,
                                         const GraphicsPart *part, int *index);
const char *graphics_world_remove_component(GraphicsWorld *world, const char *id, int index);
/* Copies of one type. indexes holds each copy's place in the node. */
const char *graphics_world_components(GraphicsWorld *world, const char *id, const char *type,
                                      GPtrArray **parts, GArray **indexes);
/* encoded is a new canonical JSON value, or NULL when the member is absent. */
const char *graphics_world_component_field(GraphicsWorld *world, const char *id,
                                          const char *type, const char *name,
                                          char **encoded);
const char *graphics_world_set_field(GraphicsWorld *world, const char *id, int index,
                                     const char *name, const GraphicsField *value);
/* Copies the live field. The caller frees it. */
const char *graphics_world_field(GraphicsWorld *world, const char *id, int index,
                                 const char *name, GraphicsField **out);
/* Copies the first animator state. The caller frees *state. */
const char *graphics_world_animator(GraphicsWorld *world, const char *id,
                                   char **state, double *time);
const char *graphics_world_remove(GraphicsWorld *world, const char *id);
/* Pools own pooled template instances. ids are copied by the caller. */
const char *graphics_world_pool(GraphicsWorld *world, const char *path, int count, char **id_out);
const char *graphics_world_acquire(GraphicsWorld *world, const char *pool_id, double x, double y, double z,
                                   char **id_out);
const char *graphics_world_release(GraphicsWorld *world, const char *id);
typedef char *(*GraphicsWorldRead)(const char *path, gpointer user_data, char **error);
void graphics_world_set_pool_reader(GraphicsWorld *world, GraphicsWorldRead reader, gpointer user_data);
/* Applies a capture JSON document. Checks every node before it writes. */
const char *graphics_world_apply_capture(GraphicsWorld *world, const char *json);
/* Returns the live scene as a JSON text. The caller frees it. */
char *graphics_world_capture_json(GraphicsWorld *world);
const char *graphics_world_node(GraphicsWorld *world, const char *id, GraphicsNodeDetail **detail);
void graphics_node_detail_free(GraphicsNodeDetail *detail);
const char *graphics_world_visual(GraphicsWorld *world, const char *id, GraphicsVisual **visual);
GPtrArray *graphics_world_visuals(GraphicsWorld *world);
void graphics_world_set_fog(GraphicsWorld *world, gboolean present, const char *color,
                            const char *mode, double start, double end, double density);
void graphics_world_set_sky(GraphicsWorld *world, gboolean present, const char *color,
                            const char *const faces[6]);
void graphics_world_set_quality(GraphicsWorld *world, gboolean shadows);
void graphics_world_player_quality(int *msaa, gboolean *grade, float *contrast,
                                     float *brightness, float *saturate);

gboolean graphics_world_shadows(const GraphicsWorld *world);
gboolean graphics_world_has_fog(const GraphicsWorld *world);
gboolean graphics_world_has_sky(const GraphicsWorld *world);
char *graphics_world_shadow_passes_json(GraphicsWorld *world);
double graphics_world_fog_factor(GraphicsWorld *world, double distance);
char *graphics_world_render_info_json(GraphicsWorld *world);
char *graphics_world_logs_json(GraphicsWorld *world);
gboolean graphics_world_fog_rgb(GraphicsWorld *world, float rgb[3]);
gboolean graphics_world_sky_rgb(GraphicsWorld *world, float rgb[3]);
void graphics_visual_free(gpointer data);

void graphics_world_set_pause(GraphicsWorld *world, gboolean paused);
const char *graphics_world_set_time_scale(GraphicsWorld *world, double scale);
const char *graphics_world_set_fixed_step(GraphicsWorld *world, double step);
double graphics_world_alpha(const GraphicsWorld *world);
const char *graphics_world_step_fixed(GraphicsWorld *world, GraphicsWorldInvoke invoke, gpointer data);
double graphics_world_time(const GraphicsWorld *world);
gboolean graphics_world_is_paused(const GraphicsWorld *world);
gboolean graphics_world_has_motion(const GraphicsWorld *world);

const char *graphics_world_set_camera(GraphicsWorld *world, const GraphicsCamera *camera);
gboolean graphics_world_copy_override(const GraphicsWorld *world, GraphicsCamera *camera);
gboolean graphics_world_effective_camera(GraphicsWorld *world, GraphicsCamera *camera);

const char *graphics_world_begin_frame(GraphicsWorld *world, double dt);
const char *graphics_world_queue_phase(GraphicsWorld *world, const char *phase);
const char *graphics_world_drain(GraphicsWorld *world, GraphicsWorldInvoke invoke, gpointer data);
const char *graphics_world_step_timers(GraphicsWorld *world, GraphicsWorldInvoke invoke, gpointer data);

char *graphics_world_find(GraphicsWorld *world, const char *id);
const char *graphics_world_find_tag(GraphicsWorld *world, const char *tag, GPtrArray **ids);
const char *graphics_world_find_layer(GraphicsWorld *world, int layer, GPtrArray **ids);
const char *graphics_world_broadcast(GraphicsWorld *world, const char *name,
                                    const GraphicsBroadcastExtra *extra);
const char *graphics_world_after(GraphicsWorld *world, double seconds, const char *source, int *id_out);
const char *graphics_world_every(GraphicsWorld *world, double seconds, const char *source, int *id_out);
void graphics_world_cancel(GraphicsWorld *world, int id);
/* "Scene '<path>' is not in the build." when the project lists scenes and
 * path is absent. NULL when the path is listed or the project has no list. */
const char *graphics_world_listed_scene(const char *path);
const char *graphics_world_load_scene(GraphicsWorld *world, GPtrArray *placements,
                                     const GraphicsSceneCamera *camera, const char *path,
                                     GraphicsWorldInvoke invoke, gpointer data);
const char *graphics_world_add_scene(GraphicsWorld *world, GPtrArray *placements,
                                    const GraphicsSceneCamera *camera, const char *path);
const char *graphics_world_unload(GraphicsWorld *world, const char *path);

const char *graphics_world_define_sprite(GraphicsWorld *world, const char *key,
                                        const GraphicsSpriteRect *rect);
/* Records a decoded texture size. An existing UV window is left in place. */
void graphics_world_note_texture_size(GraphicsWorld *world, const char *key,
                                     double width, double height);
void graphics_world_visit_sprite_images(GraphicsWorld *world,
                                       void (*visit)(const char *image, gpointer user),
                                       gpointer user);
const char *graphics_world_define_clip(GraphicsWorld *world, const char *path, GraphicsClip *clip);
const char *graphics_world_apply_clip(GraphicsWorld *world, const char *id,
                                     const GraphicsClip *clip, double time);
const char *graphics_world_set_parameter(GraphicsWorld *world, const char *id, int index,
                                        const char *name, gboolean boolean, gboolean flag,
                                        double number);
const char *graphics_world_set_trigger(GraphicsWorld *world, const char *id, int index,
                                      const char *name);
const char *graphics_world_sample_animation(GraphicsWorld *world);
gboolean graphics_world_offer_pointer(GraphicsWorld *world, const char *type,
                                      double x, double y, int pointer_id);
typedef struct {
    double left, top, right, bottom;
} GraphicsSafeArea;

typedef struct {
    double x, y, width, height;
} GraphicsLayoutRect;

void graphics_world_set_viewport(GraphicsWorld *world, double width, double height);
void graphics_world_set_safe_insets(GraphicsWorld *world, double left, double top,
                                    double right, double bottom);
GraphicsSafeArea graphics_world_safe_area(const GraphicsWorld *world);
gboolean graphics_world_layout(GraphicsWorld *world, const char *id, GraphicsLayoutRect *out);
const char *graphics_world_define_font(GraphicsWorld *world, const char *path, const char *json_text);

const char *graphics_world_define_audio(GraphicsWorld *world, const char *clip,
                                        const float *samples, int frames, int channels,
                                        int rate);
const char *graphics_world_decode_audio_wav(GraphicsWorld *world, const char *clip,
                                            const guint8 *data, gsize length);
const char *graphics_world_audio(GraphicsWorld *world, const char *id, const char *action);
const char *graphics_world_mix(GraphicsWorld *world, const char *group, double volume);
const char *graphics_world_update_audio(GraphicsWorld *world);
const char *graphics_world_play_legacy(GraphicsWorld *world, const char *clip);
void graphics_world_stop_legacy(GraphicsWorld *world);

/* PP-8: particles, ribbons, timelines, parallax, and follow. */
typedef void (*GraphicsTimelineNotify)(const char *message, gpointer data);
const char *graphics_world_define_timeline(GraphicsWorld *world, const char *path,
                                           const char *json_text);
void graphics_world_set_timeline_callbacks(GraphicsWorld *world, GraphicsTimelineNotify log_fn,
                                           GraphicsTimelineNotify audio_fn,
                                           GraphicsTimelineNotify scene_fn, gpointer data);
const char *graphics_world_timeline(GraphicsWorld *world, const char *id, const char *action);
const char *graphics_world_finish_frame(GraphicsWorld *world);
const char *graphics_world_trail_samples(GraphicsWorld *world, const char *id, char **json);
const char *graphics_world_ribbon(GraphicsWorld *world, const char *id, char **json);
const char *graphics_world_emit_particles(GraphicsWorld *world, const char *id, double count);
GPtrArray *graphics_world_ribbon_ids(GraphicsWorld *world);
const char *graphics_world_define_nav(GraphicsWorld *world, const char *path, const char *json_text);
const char *graphics_world_define_tileset(GraphicsWorld *world, const char *path, const char *json_text);
char *graphics_world_stats_json(GraphicsWorld *world);
typedef char *(*GraphicsTileReader)(const char *path, gpointer user_data);
void graphics_world_set_tile_reader(GraphicsWorld *world, GraphicsTileReader reader, gpointer user_data);
const char *graphics_world_tile(GraphicsWorld *world, const char *id, double column, double row, double *out);
const char *graphics_world_set_tile(GraphicsWorld *world, const char *id, double column, double row, double tile);
const char *graphics_world_tile_path(GraphicsWorld *world, const char *id, double fc, double fr, double tc, double tr, char **json);
const char *graphics_world_define_mesh3d_bytes(GraphicsWorld *world, const char *path,
                                               const guint8 *bytes, gsize length);
const char *graphics_world_define_mesh_meta(GraphicsWorld *world, const char *path,
                                           const char *json);
const char *graphics_world_define_material(GraphicsWorld *world, const char *path,
                                           const char *json);
char *graphics_world_mesh_calls_json(GraphicsWorld *world);
const GraphicsMaterial *graphics_world_material(GraphicsWorld *world, const char *path);
const GraphicsMesh3d *graphics_world_mesh(GraphicsWorld *world, const char *path);
const char *graphics_world_move3d(GraphicsWorld *world, const char *id, double dx, double dy, double dz,
                                  gboolean *grounded);
typedef struct {
    gboolean hit;
    char *id;
    double x, y, z, nx, ny, nz, distance;
} GraphicsRaycastHit3d;
const char *graphics_world_raycast3d(GraphicsWorld *world, double ox, double oy, double oz,
                                     double dx, double dy, double dz, guint32 mask,
                                     GraphicsRaycastHit3d *out);
const char *graphics_world_set_velocity3d(GraphicsWorld *world, const char *id, double vx, double vy, double vz);
typedef struct {
    double x, y, z, vx, vy, vz;
} GraphicsBodyState3d;
const char *graphics_world_body_state3d(GraphicsWorld *world, const char *id, GraphicsBodyState3d *out);
const char *graphics_world_nav_path(GraphicsWorld *world, const char *path, double fx, double fz,
                                    double tx, double tz, char **json);
void graphics_world_nav_block(GraphicsWorld *world, const char *path, double x, double z, double radius);
void graphics_world_nav_clear(GraphicsWorld *world, const char *path);
void graphics_pp8_part_free(GraphicsPart *part);
void graphics_pp8_part_copy(const GraphicsPart *from, GraphicsPart *to);
void graphics_pp8_world_free(GraphicsWorld *world);
const char *graphics_pp8_step_particles(GraphicsWorld *world, double dt);
const char *graphics_pp8_after_sample(GraphicsWorld *world);
void graphics_pp8_append_visuals(GraphicsWorld *world, GPtrArray *visuals);
gint16 *graphics_world_render_audio(GraphicsWorld *world, int frames, gboolean *active);
/* Cooked PNG path for a font path. The caller frees it. */
char *graphics_world_font_image(const char *path);
const char *graphics_world_check_sprites(GraphicsWorld *world);
GPtrArray *graphics_world_action_names(GraphicsWorld *world);
gboolean graphics_world_action_reading(GraphicsWorld *world, const char *name,
                                      GraphicsActionReading *out);

typedef struct {
    double x, y, vx, vy, rotation;
} GraphicsBodyState2d;

typedef struct {
    char *id;
    double x, y, nx, ny, distance;
} GraphicsRaycastHit2d;

typedef struct {
    double x, y;
    gboolean grounded;
} GraphicsMoveResult2d;

const char *graphics_world_set_gravity(GraphicsWorld *world, double x, double y);
const char *graphics_world_set_physics_matrix(GraphicsWorld *world, const char *const rows[32]);
const char *graphics_world_set_velocity(GraphicsWorld *world, const char *id, double vx, double vy);
const char *graphics_world_body_state(GraphicsWorld *world, const char *id, GraphicsBodyState2d *out);
const char *graphics_world_raycast2d(GraphicsWorld *world, double x, double y,
                                     double dx, double dy, guint32 mask,
                                     gboolean *hit_out, GraphicsRaycastHit2d *out);
const char *graphics_world_overlap2d(GraphicsWorld *world, double x, double y,
                                     double radius, guint32 mask, GPtrArray **ids_out);
const char *graphics_world_move2d(GraphicsWorld *world, const char *id,
                                  double dx, double dy, GraphicsMoveResult2d *out);

GHashTable *graphics_world_id_set(const GraphicsWorld *world);
GPtrArray *graphics_world_live_order(const GraphicsWorld *world);
void graphics_world_replicate(GraphicsWorld *world, const char *path);
void graphics_world_interest(GraphicsWorld *world, const char *id, double radius);
gboolean graphics_world_remote(GraphicsWorld *world, const char *id, const char *name);
void graphics_world_discard_added(GraphicsWorld *world, GHashTable *before);

#endif
