#ifndef MARINO_GRAPHICS_SCENE_H
#define MARINO_GRAPHICS_SCENE_H

#include "graphics_world.h"

#include <json-glib/json-glib.h>

/* Loads a scene document into placements. read_text returns a newly
 * allocated file body for a project path, or NULL and an owned error. */

typedef char *(*GraphicsSceneRead)(const char *path, gpointer user_data, char **error);

typedef struct {
    gboolean present;
    char *color;
    char *mode;
    double start, end, density;
} GraphicsSceneFog;

typedef struct {
    gboolean present;
    gboolean faces;
    char *color;
    char *face[6];
} GraphicsSceneSky;

typedef struct {
    GraphicsSceneCamera camera;
    GPtrArray *placements;
    GraphicsSceneFog fog;
    GraphicsSceneSky sky;
} GraphicsLoadedScene;

char *graphics_scene_load(JsonObject *document, const char *scene_path,
                          GraphicsSceneRead read_text, gpointer user_data,
                          GraphicsLoadedScene *loaded);
char *graphics_scene_load_text(const char *text, gssize length, const char *scene_path,
                               GraphicsSceneRead read_text, gpointer user_data,
                               GraphicsLoadedScene *loaded);
char *graphics_scene_load_path(const char *scene_path,
                               GraphicsSceneRead read_text, gpointer user_data,
                               GraphicsLoadedScene *loaded);
void graphics_loaded_scene_clear(GraphicsLoadedScene *loaded);
void graphics_loaded_apply_environment(GraphicsLoadedScene *loaded, GraphicsWorld *world, gboolean base);
char *graphics_scene_changes(JsonObject *fields, GraphicsChanges *changes);
void graphics_scene_changes_clear(GraphicsChanges *changes);
/* NULL object returns "A component must be an object." On success *out is owned. */
char *graphics_scene_read_component(JsonObject *object, GraphicsPart **out);
/* Owned field array. An empty object is an empty array. */
char *graphics_scene_read_fields(JsonNode *node, GPtrArray **out);
char *graphics_scene_read_field_value(JsonNode *node, const char *name, GraphicsField **out);
/* node NULL means the project omitted layers. Otherwise node is the
 * application.layers value. On success names holds 32 owned strings. */
char *graphics_layer_names(JsonNode *node, char *names[32]);
char *graphics_scene_load_clip(JsonNode *node, GraphicsClip **out);

#endif
