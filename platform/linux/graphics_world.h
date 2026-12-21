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
    GRAPHICS_PART_SCRIPT = 3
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
    GRAPHICS_LOOK_SHAPE = 1u << 8
};

enum {
    GRAPHICS_CAMERA_X = 1u << 0,
    GRAPHICS_CAMERA_Y = 1u << 1,
    GRAPHICS_CAMERA_Z = 1u << 2,
    GRAPHICS_CAMERA_TARGET_X = 1u << 3,
    GRAPHICS_CAMERA_TARGET_Y = 1u << 4,
    GRAPHICS_CAMERA_TARGET_Z = 1u << 5,
    GRAPHICS_CAMERA_FOV = 1u << 6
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
    char *late_update;
    char *on_destroy;
} GraphicsPart;

typedef struct GraphicsPlacement {
    char *id;
    char *parent;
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
    gboolean has_parent;
    const char *parent;
} GraphicsChanges;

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
} GraphicsVisual;

typedef struct {
    char *id;
    char *parent;
    GPtrArray *children;
    GraphicsPose local;
    GraphicsPose world;
    GPtrArray *parts;
} GraphicsNodeDetail;

typedef struct {
    double x, y, z;
    double target_x, target_y, target_z;
    double fov;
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
                                    double dt);

GraphicsWorld *graphics_world_new(const char *view_id);
void graphics_world_free(GraphicsWorld *world);

GraphicsPose graphics_pose_identity(void);
GraphicsPlacement *graphics_placement_new(const char *id);
void graphics_placement_free(gpointer data);
GraphicsPart *graphics_part_new(int kind);
void graphics_part_free(gpointer data);
char *graphics_color_normalize(const char *text, const char **error);

char *graphics_world_unique_id(GraphicsWorld *world);
const char *graphics_world_place(GraphicsWorld *world, const GraphicsPlacement *placement);
const char *graphics_world_apply_look(GraphicsWorld *world, GPtrArray *parts,
                                      const GraphicsChanges *changes, gboolean strict);
const char *graphics_world_set(GraphicsWorld *world, const char *id, const GraphicsChanges *changes);
const char *graphics_world_remove(GraphicsWorld *world, const char *id);
const char *graphics_world_node(GraphicsWorld *world, const char *id, GraphicsNodeDetail **detail);
void graphics_node_detail_free(GraphicsNodeDetail *detail);
const char *graphics_world_visual(GraphicsWorld *world, const char *id, GraphicsVisual **visual);
GPtrArray *graphics_world_visuals(GraphicsWorld *world);
void graphics_visual_free(gpointer data);

void graphics_world_set_pause(GraphicsWorld *world, gboolean paused);
const char *graphics_world_set_time_scale(GraphicsWorld *world, double scale);
double graphics_world_time(const GraphicsWorld *world);
gboolean graphics_world_is_paused(const GraphicsWorld *world);
gboolean graphics_world_has_motion(const GraphicsWorld *world);

const char *graphics_world_set_camera(GraphicsWorld *world, const GraphicsCamera *camera);
gboolean graphics_world_copy_override(const GraphicsWorld *world, GraphicsCamera *camera);
gboolean graphics_world_effective_camera(GraphicsWorld *world, GraphicsCamera *camera);

const char *graphics_world_begin_frame(GraphicsWorld *world, double dt);
const char *graphics_world_queue_phase(GraphicsWorld *world, const char *phase);
const char *graphics_world_drain(GraphicsWorld *world, GraphicsWorldInvoke invoke, gpointer data);

GHashTable *graphics_world_id_set(const GraphicsWorld *world);
void graphics_world_discard_added(GraphicsWorld *world, GHashTable *before);

#endif
