#ifndef MARINO_GRAPHICS_VIEW_H
#define MARINO_GRAPHICS_VIEW_H

#include "graphics_world.h"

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
    gboolean enabled;
    const char *tag;
    int layer;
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
    GRAPHICS_IMAGE = 1u << 14,
    GRAPHICS_ENABLED = 1u << 15,
    GRAPHICS_TAG = 1u << 16,
    GRAPHICS_LAYER = 1u << 17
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
/* Swap handlers without calling the previous destroy. The play stage saves
 * the editor handlers and restores them on dispose. */
void graphics_view_replace_handlers(GraphicsView *view,
                                    GraphicsFrameHandler frame,
                                    GraphicsPointerHandler pointer,
                                    GraphicsReportHandler report,
                                    gpointer data,
                                    GDestroyNotify destroy);
typedef struct {
    GraphicsFrameHandler frame;
    GraphicsPointerHandler pointer;
    GraphicsReportHandler report;
    gpointer data;
    GDestroyNotify destroy;
} GraphicsViewHandlers;
/* Save and restore handler slots without destroying the stored data. A play
 * stage swaps in its own handlers and puts the editor handlers back on stop. */
void graphics_view_get_handlers(const GraphicsView *view, GraphicsViewHandlers *handlers);
void graphics_view_restore_handlers(GraphicsView *view, const GraphicsViewHandlers *handlers);
void graphics_view_set_animating(GraphicsView *view, gboolean animating);

const char *graphics_view_sprite(GraphicsView *view, const GraphicsDesc *desc);
const char *graphics_view_mesh(GraphicsView *view, const GraphicsDesc *desc);
const char *graphics_view_camera(GraphicsView *view, const GraphicsDesc *desc);
const char *graphics_view_set(GraphicsView *view, const char *id, const GraphicsDesc *desc);
const char *graphics_view_set_enabled(GraphicsView *view, const char *id, gboolean enabled);
const char *graphics_view_remove(GraphicsView *view, const char *id);
const char *graphics_view_describe(GraphicsView *view, const char *id, GraphicsNodeInfo *info);
char *graphics_view_apply_scene(GraphicsView *view);
GraphicsWorld *graphics_view_world(GraphicsView *view);
void graphics_view_set_script_invoke(GraphicsView *view, GraphicsWorldInvoke invoke, gpointer data);
/* Rebuilds the draw list from the world. Returns a static error string. */
const char *graphics_view_sync(GraphicsView *view);
const char *graphics_view_drain(GraphicsView *view);
/* Writes graphics-control pixels for the view under (x, y), or the first view.
 * Leaves window coordinates when the window has no graphics view. */
gboolean graphics_view_control_point(GtkWidget *window, double x, double y,
                                     double *out_x, double *out_y);

#endif
