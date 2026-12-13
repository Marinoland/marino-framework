#ifndef MARINO_GRAPHICS_VIEW_H
#define MARINO_GRAPHICS_VIEW_H

#include <gtk/gtk.h>

typedef struct _GraphicsView GraphicsView;

typedef struct {
    unsigned fields;
    const char *id;
    const char *shape;
    double x, y, z;
    double width, height, depth;
    double rotation, rotation_x, rotation_y, rotation_z;
    double anchor_x, anchor_y;
    gboolean circle;
    float color[4];
    const char *image;
} GraphicsDesc;

enum {
    GRAPHICS_X = 1u << 0,
    GRAPHICS_Y = 1u << 1,
    GRAPHICS_Z = 1u << 2,
    GRAPHICS_WIDTH = 1u << 3,
    GRAPHICS_HEIGHT = 1u << 4,
    GRAPHICS_DEPTH = 1u << 5,
    GRAPHICS_ROTATION = 1u << 6,
    GRAPHICS_ROTATION_X = 1u << 7,
    GRAPHICS_ROTATION_Y = 1u << 8,
    GRAPHICS_ROTATION_Z = 1u << 9,
    GRAPHICS_ANCHOR_X = 1u << 10,
    GRAPHICS_ANCHOR_Y = 1u << 11,
    GRAPHICS_CIRCLE = 1u << 12,
    GRAPHICS_COLOR = 1u << 13,
    GRAPHICS_IMAGE = 1u << 14
};

typedef void (*GraphicsFrameHandler)(gpointer data, double time, int width, int height);
typedef void (*GraphicsPointerHandler)(gpointer data, const char *type, double x, double y);
typedef void (*GraphicsReportHandler)(gpointer data, const char *message);

typedef struct {
    gboolean mesh;
    double x, y, z;
    double width, height, depth;
    double rotation, rotation_x, rotation_y, rotation_z;
    double anchor_x, anchor_y;
    gboolean circle;
    float color[4];
    char *image;
} GraphicsNodeInfo;

GtkWidget *graphics_view_new(const char *id, const char *background);
GraphicsView *graphics_view_lookup(const char *id);
void graphics_view_set_scene(GraphicsView *view, const char *scene);
const char *graphics_view_scene_path(const GraphicsView *view);
gboolean graphics_view_scene_loaded(const GraphicsView *view);
void graphics_view_set_scene_loaded(GraphicsView *view, gboolean loaded);
gboolean graphics_view_failed(const GraphicsView *view);
gpointer graphics_view_handler_data(const GraphicsView *view);
void graphics_view_set_handlers(GraphicsView *view,
                                GraphicsFrameHandler frame,
                                GraphicsPointerHandler pointer,
                                GraphicsReportHandler report,
                                gpointer data,
                                GDestroyNotify destroy);
void graphics_view_set_animating(GraphicsView *view, gboolean animating);

const char *graphics_view_sprite(GraphicsView *view, const GraphicsDesc *desc);
const char *graphics_view_mesh(GraphicsView *view, const GraphicsDesc *desc);
const char *graphics_view_camera(GraphicsView *view, const GraphicsDesc *desc);
const char *graphics_view_set(GraphicsView *view, const char *id, const GraphicsDesc *desc);
const char *graphics_view_remove(GraphicsView *view, const char *id);
const char *graphics_view_describe(GraphicsView *view, const char *id, GraphicsNodeInfo *info);
char *graphics_view_apply_scene(GraphicsView *view);

#endif
