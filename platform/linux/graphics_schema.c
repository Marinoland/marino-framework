#include "graphics_schema.h"

#include "graphics_world.h"

#include <math.h>
#include <stdarg.h>
#include <string.h>

/* Field tables match framework/graphics-components.json. Per-type kinds
 * avoid the shared map that skips camera depth, canvas size, and the
 * particles angle. */

enum {
    KIND_NUMBER = 1,
    KIND_INTEGER,
    KIND_POSITIVE,
    KIND_ANGLE,
    KIND_BOOL,
    KIND_COLOR,
    KIND_STRING,
    KIND_ENUM,
    KIND_OBJECT,
    KIND_LIST
};

enum {
    DEF_NONE = 0,
    DEF_NUM,
    DEF_BOOL,
    DEF_STRING,
    DEF_OBJECT,
    DEF_LIST
};

typedef struct {
    const char *name;
    guint8 kind;
    guint8 def_kind;
    guint8 skip;
    double def_number;
    const char *def_text;
    const char *enums;
} SchemaField;

typedef struct {
    const char *type;
    const SchemaField *fields;
    int count;
    gboolean script;
} SchemaType;

#define F(name, kind, def_kind, skip, number, text, enums) \
    { name, kind, def_kind, skip, number, text, enums }

static const SchemaField sprite_fields[] = {
    F("width", KIND_POSITIVE, DEF_NUM, 0, 32, NULL, NULL),
    F("height", KIND_POSITIVE, DEF_NUM, 0, 32, NULL, NULL),
    F("anchorX", KIND_NUMBER, DEF_NUM, 0, 0.5, NULL, NULL),
    F("anchorY", KIND_NUMBER, DEF_NUM, 0, 0.5, NULL, NULL),
    F("circle", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("color", KIND_COLOR, DEF_STRING, 0, 0, "#ffffff", NULL),
    F("image", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("frame", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("space", KIND_ENUM, DEF_STRING, 0, 0, "screen", "screen|world"),
    F("flipX", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("flipY", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("tile", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("slice", KIND_OBJECT, DEF_NONE, 0, 0, NULL, NULL),
    F("sortingLayer", KIND_INTEGER, DEF_NUM, 0, 0, NULL, NULL),
    F("order", KIND_INTEGER, DEF_NUM, 0, 0, NULL, NULL),
    F("camera", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("lit", KIND_BOOL, DEF_NONE, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField mesh_fields[] = {
    F("shape", KIND_ENUM, DEF_STRING, 0, 0, "box", "box|sphere|plane|quad|capsule|cylinder"),
    F("width", KIND_POSITIVE, DEF_NUM, 0, 1, NULL, NULL),
    F("height", KIND_POSITIVE, DEF_NUM, 0, 1, NULL, NULL),
    F("depth", KIND_POSITIVE, DEF_NUM, 0, 1, NULL, NULL),
    F("color", KIND_COLOR, DEF_STRING, 0, 0, "#ffffff", NULL),
    F("mesh", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("material", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField camera_fields[] = {
    F("targetX", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("targetY", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("targetZ", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("fov", KIND_ANGLE, DEF_NUM, 0, 45, NULL, NULL),
    F("projection", KIND_ENUM, DEF_STRING, 0, 0, "perspective", "perspective|orthographic"),
    F("size", KIND_POSITIVE, DEF_NUM, 0, 5, NULL, NULL),
    F("near", KIND_POSITIVE, DEF_NUM, 1, 0.1, NULL, NULL),
    F("far", KIND_POSITIVE, DEF_NUM, 1, 100, NULL, NULL),
    F("rect", KIND_OBJECT, DEF_NONE, 0, 0, NULL, NULL),
    F("clear", KIND_ENUM, DEF_STRING, 0, 0, "sky", "sky|none"),
    F("mask", KIND_INTEGER, DEF_NUM, 0, 4294967295.0, NULL, NULL),
    F("depth", KIND_INTEGER, DEF_NUM, 1, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField script_fields[] = {
    F("awake", KIND_STRING, DEF_NONE, 0, 0, NULL, NULL),
    F("start", KIND_STRING, DEF_NONE, 0, 0, NULL, NULL),
    F("update", KIND_STRING, DEF_NONE, 0, 0, NULL, NULL),
    F("fixedUpdate", KIND_STRING, DEF_NONE, 0, 0, NULL, NULL),
    F("lateUpdate", KIND_STRING, DEF_NONE, 0, 0, NULL, NULL),
    F("onEnable", KIND_STRING, DEF_NONE, 0, 0, NULL, NULL),
    F("onDisable", KIND_STRING, DEF_NONE, 0, 0, NULL, NULL),
    F("onDestroy", KIND_STRING, DEF_NONE, 0, 0, NULL, NULL),
    F("fields", KIND_OBJECT, DEF_NONE, 0, 0, NULL, NULL),
    F("order", KIND_NUMBER, DEF_NONE, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_NONE, 0, 0, NULL, NULL),
};

static const SchemaField stick_fields[] = {
    F("action", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("radius", KIND_POSITIVE, DEF_NUM, 0, 64, NULL, NULL),
    F("space", KIND_ENUM, DEF_STRING, 0, 0, "screen", "screen|world"),
    F("base", KIND_COLOR, DEF_STRING, 0, 0, "#ffffff", NULL),
    F("knob", KIND_COLOR, DEF_STRING, 0, 0, "#222222", NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField touch_fields[] = {
    F("action", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("radius", KIND_POSITIVE, DEF_NUM, 0, 48, NULL, NULL),
    F("base", KIND_COLOR, DEF_STRING, 0, 0, "#ffffff", NULL),
    F("knob", KIND_COLOR, DEF_STRING, 0, 0, "#222222", NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField animator_fields[] = {
    F("clips", KIND_OBJECT, DEF_OBJECT, 0, 0, NULL, NULL),
    F("states", KIND_LIST, DEF_LIST, 0, 0, NULL, NULL),
    F("default", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("transitions", KIND_LIST, DEF_LIST, 0, 0, NULL, NULL),
    F("parameters", KIND_OBJECT, DEF_OBJECT, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField audio_fields[] = {
    F("clip", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("loop", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("volume", KIND_NUMBER, DEF_NUM, 0, 1, NULL, NULL),
    F("pitch", KIND_POSITIVE, DEF_NUM, 0, 1, NULL, NULL),
    F("playOnAwake", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("group", KIND_ENUM, DEF_STRING, 0, 0, "sfx", "master|music|sfx"),
    F("spatial", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("reference", KIND_POSITIVE, DEF_NUM, 0, 5, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField listener_fields[] = {
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField body2d_fields[] = {
    F("motion", KIND_ENUM, DEF_STRING, 0, 0, "dynamic", "static|kinematic|dynamic"),
    F("mass", KIND_POSITIVE, DEF_NUM, 0, 1, NULL, NULL),
    F("gravityScale", KIND_NUMBER, DEF_NUM, 0, 1, NULL, NULL),
    F("freezeRotation", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField box2d_fields[] = {
    F("width", KIND_POSITIVE, DEF_NONE, 0, 0, NULL, NULL),
    F("height", KIND_POSITIVE, DEF_NONE, 0, 0, NULL, NULL),
    F("trigger", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField circle2d_fields[] = {
    F("radius", KIND_POSITIVE, DEF_NONE, 0, 0, NULL, NULL),
    F("trigger", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField material2d_fields[] = {
    F("friction", KIND_NUMBER, DEF_NUM, 0, 0.2, NULL, NULL),
    F("bounce", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField character2d_fields[] = {
    F("radius", KIND_POSITIVE, DEF_NUM, 0, 0.5, NULL, NULL),
    F("height", KIND_POSITIVE, DEF_NUM, 0, 1, NULL, NULL),
    F("step", KIND_NUMBER, DEF_NUM, 0, 0.4, NULL, NULL),
    F("slope", KIND_NUMBER, DEF_NUM, 0, 50, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField canvas_fields[] = {
    F("mode", KIND_ENUM, DEF_STRING, 0, 0, "overlay", "overlay|camera|world"),
    F("camera", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("size", KIND_OBJECT, DEF_NONE, 1, 0, NULL, NULL),
    F("safe", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField rect_fields[] = {
    F("anchorMin", KIND_OBJECT, DEF_NONE, 0, 0, NULL, NULL),
    F("anchorMax", KIND_OBJECT, DEF_NONE, 0, 0, NULL, NULL),
    F("pivot", KIND_OBJECT, DEF_NONE, 0, 0, NULL, NULL),
    F("left", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("right", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("top", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("bottom", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("width", KIND_POSITIVE, DEF_NUM, 0, 100, NULL, NULL),
    F("height", KIND_POSITIVE, DEF_NUM, 0, 100, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField button_fields[] = {
    F("text", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("font", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("color", KIND_COLOR, DEF_STRING, 0, 0, "#ffffff", NULL),
    F("background", KIND_COLOR, DEF_STRING, 0, 0, "#3d4856", NULL),
    F("click", KIND_STRING, DEF_NONE, 0, 0, NULL, NULL),
    F("blocks", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField slider_fields[] = {
    F("min", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("max", KIND_NUMBER, DEF_NUM, 0, 1, NULL, NULL),
    F("value", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("change", KIND_STRING, DEF_NONE, 0, 0, NULL, NULL),
    F("blocks", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField toggle_fields[] = {
    F("checked", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("change", KIND_STRING, DEF_NONE, 0, 0, NULL, NULL),
    F("blocks", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField parallax_fields[] = {
    F("factorX", KIND_NUMBER, DEF_NUM, 0, 1, NULL, NULL),
    F("factorY", KIND_NUMBER, DEF_NUM, 0, 1, NULL, NULL),
    F("factorZ", KIND_NUMBER, DEF_NUM, 0, 1, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField light_fields[] = {
    F("kind", KIND_ENUM, DEF_STRING, 0, 0, "directional", "directional|point|spot"),
    F("color", KIND_COLOR, DEF_STRING, 0, 0, "#ffffff", NULL),
    F("intensity", KIND_NUMBER, DEF_NUM, 0, 1, NULL, NULL),
    F("range", KIND_POSITIVE, DEF_NUM, 0, 10, NULL, NULL),
    F("angle", KIND_ANGLE, DEF_NUM, 0, 30, NULL, NULL),
    F("shadow", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField tilemap_fields[] = {
    F("tileset", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("cell", KIND_POSITIVE, DEF_NUM, 0, 32, NULL, NULL),
    F("columns", KIND_INTEGER, DEF_NUM, 0, 1, NULL, NULL),
    F("rows", KIND_INTEGER, DEF_NUM, 0, 1, NULL, NULL),
    F("data", KIND_LIST, DEF_LIST, 0, 0, NULL, NULL),
    F("dataFile", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("collision", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("sortingLayer", KIND_INTEGER, DEF_NUM, 0, 0, NULL, NULL),
    F("order", KIND_INTEGER, DEF_NUM, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField particles_fields[] = {
    F("image", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("frame", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("rate", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("life", KIND_POSITIVE, DEF_NUM, 0, 1, NULL, NULL),
    F("speed", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("angle", KIND_NUMBER, DEF_NUM, 1, 0, NULL, NULL),
    F("spread", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("size", KIND_POSITIVE, DEF_NUM, 0, 8, NULL, NULL),
    F("sizeEnd", KIND_NUMBER, DEF_NUM, 0, 8, NULL, NULL),
    F("color", KIND_COLOR, DEF_STRING, 0, 0, "#ffffff", NULL),
    F("colorEnd", KIND_COLOR, DEF_STRING, 0, 0, "#ffffff", NULL),
    F("max", KIND_INTEGER, DEF_NUM, 1, 128, NULL, NULL),
    F("space", KIND_ENUM, DEF_STRING, 0, 0, "world", "screen|world"),
    F("sortingLayer", KIND_INTEGER, DEF_NUM, 0, 0, NULL, NULL),
    F("order", KIND_INTEGER, DEF_NUM, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField trail_fields[] = {
    F("length", KIND_INTEGER, DEF_NUM, 0, 16, NULL, NULL),
    F("width", KIND_POSITIVE, DEF_NUM, 0, 4, NULL, NULL),
    F("color", KIND_COLOR, DEF_STRING, 0, 0, "#ffffff", NULL),
    F("time", KIND_POSITIVE, DEF_NUM, 0, 0.5, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField line_fields[] = {
    F("points", KIND_LIST, DEF_NONE, 0, 0, NULL, NULL),
    F("width", KIND_POSITIVE, DEF_NUM, 0, 2, NULL, NULL),
    F("color", KIND_COLOR, DEF_STRING, 0, 0, "#ffffff", NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField timeline_fields[] = {
    F("source", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("playOnAwake", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField distance2d_fields[] = {
    F("other", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("min", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("max", KIND_NUMBER, DEF_NUM, 0, 1, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField hinge2d_fields[] = {
    F("other", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("anchorX", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("anchorY", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("lower", KIND_NUMBER, DEF_NONE, 0, 0, NULL, NULL),
    F("upper", KIND_NUMBER, DEF_NONE, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField follow_fields[] = {
    F("target", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("smooth", KIND_NUMBER, DEF_NUM, 0, 0.15, NULL, NULL),
    F("deadX", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("deadY", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("deadZ", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField text_fields[] = {
    F("font", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("text", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("size", KIND_POSITIVE, DEF_NONE, 1, 0, NULL, NULL),
    F("color", KIND_COLOR, DEF_STRING, 0, 0, "#ffffff", NULL),
    F("align", KIND_ENUM, DEF_STRING, 0, 0, "left", "left|center|right"),
    F("space", KIND_ENUM, DEF_STRING, 0, 0, "screen", "screen|world"),
    F("sortingLayer", KIND_INTEGER, DEF_NUM, 0, 0, NULL, NULL),
    F("order", KIND_INTEGER, DEF_NUM, 0, 0, NULL, NULL),
    F("anchorX", KIND_NUMBER, DEF_NONE, 1, 0, NULL, NULL),
    F("anchorY", KIND_NUMBER, DEF_NONE, 1, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField skin_fields[] = {
    F("mesh", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("material", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("bones", KIND_LIST, DEF_LIST, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField character3d_fields[] = {
    F("radius", KIND_POSITIVE, DEF_NUM, 0, 0.4, NULL, NULL),
    F("height", KIND_POSITIVE, DEF_NUM, 0, 2, NULL, NULL),
    F("step", KIND_NUMBER, DEF_NUM, 0, 0.4, NULL, NULL),
    F("slope", KIND_NUMBER, DEF_NUM, 0, 50, NULL, NULL),
    F("gravity", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField ik2_fields[] = {
    F("upper", KIND_STRING, DEF_STRING, 1, 0, "", NULL),
    F("lower", KIND_STRING, DEF_STRING, 1, 0, "", NULL),
    F("end", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("target", KIND_STRING, DEF_STRING, 1, 0, "", NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField body3d_fields[] = {
    F("motion", KIND_ENUM, DEF_STRING, 0, 0, "dynamic", "static|kinematic|dynamic"),
    F("mass", KIND_POSITIVE, DEF_NUM, 0, 1, NULL, NULL),
    F("gravityScale", KIND_NUMBER, DEF_NUM, 0, 1, NULL, NULL),
    F("freezeRotation", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField box3d_fields[] = {
    F("width", KIND_POSITIVE, DEF_NUM, 0, 1, NULL, NULL),
    F("height", KIND_POSITIVE, DEF_NUM, 0, 1, NULL, NULL),
    F("depth", KIND_POSITIVE, DEF_NUM, 0, 1, NULL, NULL),
    F("trigger", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField sphere3d_fields[] = {
    F("radius", KIND_POSITIVE, DEF_NUM, 0, 0.5, NULL, NULL),
    F("trigger", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField capsule3d_fields[] = {
    F("radius", KIND_POSITIVE, DEF_NUM, 0, 0.4, NULL, NULL),
    F("height", KIND_POSITIVE, DEF_NUM, 0, 2, NULL, NULL),
    F("trigger", KIND_BOOL, DEF_BOOL, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField material3d_fields[] = {
    F("friction", KIND_NUMBER, DEF_NUM, 0, 0.2, NULL, NULL),
    F("bounce", KIND_NUMBER, DEF_NUM, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField mesh3d_fields[] = {
    F("mesh", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField lod_fields[] = {
    F("levels", KIND_LIST, DEF_LIST, 0, 0, NULL, NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

static const SchemaField terrain_fields[] = {
    F("mesh", KIND_STRING, DEF_STRING, 0, 0, "", NULL),
    F("enabled", KIND_BOOL, DEF_BOOL, 0, 1, NULL, NULL),
};

#define TYPE(name, fields, script) { name, fields, (int) G_N_ELEMENTS(fields), script }

static const SchemaType schema_types[] = {
    TYPE("sprite", sprite_fields, FALSE),
    TYPE("mesh", mesh_fields, FALSE),
    TYPE("camera", camera_fields, FALSE),
    TYPE("script", script_fields, TRUE),
    TYPE("stick", stick_fields, FALSE),
    TYPE("touchButton", touch_fields, FALSE),
    TYPE("animator", animator_fields, FALSE),
    TYPE("audio", audio_fields, FALSE),
    TYPE("listener", listener_fields, FALSE),
    TYPE("body2d", body2d_fields, FALSE),
    TYPE("box2d", box2d_fields, FALSE),
    TYPE("circle2d", circle2d_fields, FALSE),
    TYPE("material2d", material2d_fields, FALSE),
    TYPE("character2d", character2d_fields, FALSE),
    TYPE("canvas", canvas_fields, FALSE),
    TYPE("rect", rect_fields, FALSE),
    TYPE("button", button_fields, FALSE),
    TYPE("slider", slider_fields, FALSE),
    TYPE("toggle", toggle_fields, FALSE),
    TYPE("parallax", parallax_fields, FALSE),
    TYPE("light", light_fields, FALSE),
    TYPE("tilemap", tilemap_fields, FALSE),
    TYPE("particles", particles_fields, FALSE),
    TYPE("trail", trail_fields, FALSE),
    TYPE("line", line_fields, FALSE),
    TYPE("timeline", timeline_fields, FALSE),
    TYPE("distance2d", distance2d_fields, FALSE),
    TYPE("hinge2d", hinge2d_fields, FALSE),
    TYPE("follow", follow_fields, FALSE),
    TYPE("text", text_fields, FALSE),
    TYPE("skin", skin_fields, FALSE),
    TYPE("character3d", character3d_fields, FALSE),
    TYPE("ik2", ik2_fields, FALSE),
    TYPE("body3d", body3d_fields, FALSE),
    TYPE("box3d", box3d_fields, FALSE),
    TYPE("sphere3d", sphere3d_fields, FALSE),
    TYPE("capsule3d", capsule3d_fields, FALSE),
    TYPE("material3d", material3d_fields, FALSE),
    TYPE("mesh3d", mesh3d_fields, FALSE),
    TYPE("lod", lod_fields, FALSE),
    TYPE("terrain", terrain_fields, FALSE),
};

static const SchemaType *find_type(const char *type)
{
    guint index;
    if (type == NULL) return NULL;
    for (index = 0; index < G_N_ELEMENTS(schema_types); index++) {
        if (g_str_equal(schema_types[index].type, type)) return &schema_types[index];
    }
    return NULL;
}

gboolean graphics_schema_known(const char *type)
{
    return find_type(type) != NULL;
}

static char *failf(const char *format, ...) G_GNUC_PRINTF(1, 2);

static char *failf(const char *format, ...)
{
    va_list args;
    char *text;
    va_start(args, format);
    text = g_strdup_vprintf(format, args);
    va_end(args);
    return text;
}

static gboolean is_whole(double value)
{
    return isfinite(value) && value == floor(value) && fabs(value) < 9007199254740992.0;
}

static gboolean node_number(JsonNode *node, double *value)
{
    GType type;
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return FALSE;
    type = json_node_get_value_type(node);
    if (type == G_TYPE_INT64) {
        *value = (double) json_node_get_int(node);
        return TRUE;
    }
    if (type == G_TYPE_DOUBLE) {
        *value = json_node_get_double(node);
        return TRUE;
    }
    return FALSE;
}

static char *read_finite(JsonNode *node, const char *name, double *value)
{
    if (!node_number(node, value) || !isfinite(*value)) {
        return failf("%s must be a finite number.", name);
    }
    return NULL;
}

static gboolean node_string(JsonNode *node, const char **text)
{
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_STRING) {
        return FALSE;
    }
    *text = json_node_get_string(node);
    if (*text == NULL) *text = "";
    return TRUE;
}

static gboolean text_blank(const char *text)
{
    char *copy;
    gboolean blank;
    if (text == NULL) return TRUE;
    copy = g_strdup(text);
    g_strstrip(copy);
    blank = copy[0] == '\0';
    g_free(copy);
    return blank;
}

static void set_num(JsonObject *object, const char *name, double value)
{
    json_object_set_double_member(object, name, value);
}

static char *require_object(JsonNode *node, const char *message, JsonObject **out)
{
    *out = NULL;
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) return g_strdup(message);
    *out = json_node_get_object(node);
    return NULL;
}

static char *enum_message(const char *name, const char *enums)
{
    GString *out = g_string_new("");
    char **parts = g_strsplit(enums != NULL ? enums : "", "|", -1);
    int index;
    g_string_printf(out, "%s must be ", name);
    for (index = 0; parts[index] != NULL; index++) {
        if (index > 0) g_string_append(out, " or ");
        g_string_append_printf(out, "\"%s\"", parts[index]);
    }
    g_string_append_c(out, '.');
    g_strfreev(parts);
    return g_string_free(out, FALSE);
}

static gboolean enum_has(const char *enums, const char *value)
{
    char **parts = g_strsplit(enums != NULL ? enums : "", "|", -1);
    int index;
    gboolean found = FALSE;
    for (index = 0; parts[index] != NULL; index++) {
        if (g_str_equal(parts[index], value)) found = TRUE;
    }
    g_strfreev(parts);
    return found;
}

static char *read_action(JsonNode *node, const char *label, char **source)
{
    const char *text = NULL;
    JsonObject *action;
    JsonNode *function_node;
    *source = NULL;
    if (node_string(node, &text)) {
        if (text_blank(text)) return failf("%s.function must be a non-empty string.", label);
        *source = g_strdup(text);
        return NULL;
    }
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) {
        return failf("%s must specify a function.", label);
    }
    action = json_node_get_object(node);
    if (!json_object_has_member(action, "function")) {
        return failf("%s.function must be a non-empty string.", label);
    }
    function_node = json_object_get_member(action, "function");
    if (!node_string(function_node, &text) || text_blank(text)) {
        return failf("%s.function must be a non-empty string.", label);
    }
    *source = g_strdup(text);
    return NULL;
}

static char *field_message(const char *name)
{
    return failf("script field '%s' must be a number, string, boolean, or an array of those.",
                 name != NULL ? name : "");
}

static char *read_field_node(JsonNode *node, const char *name, JsonNode **out)
{
    double number = 0.0;
    const char *text = NULL;
    *out = NULL;
    if (node != NULL && JSON_NODE_HOLDS_VALUE(node)) {
        GType type = json_node_get_value_type(node);
        if (type == G_TYPE_INT64 || type == G_TYPE_DOUBLE) {
            if (!node_number(node, &number) || !isfinite(number)) return field_message(name);
            *out = json_node_init_double(json_node_alloc(), number);
            return NULL;
        }
        if (type == G_TYPE_STRING) {
            node_string(node, &text);
            *out = json_node_init_string(json_node_alloc(), text);
            return NULL;
        }
        if (type == G_TYPE_BOOLEAN) {
            *out = json_node_init_boolean(json_node_alloc(), json_node_get_boolean(node));
            return NULL;
        }
    }
    if (node != NULL && JSON_NODE_HOLDS_ARRAY(node)) {
        JsonArray *array = json_node_get_array(node);
        JsonArray *copy = json_array_new();
        guint index;
        for (index = 0; index < json_array_get_length(array); index++) {
            JsonNode *item = json_array_get_element(array, index);
            JsonNode *stored = NULL;
            char *error = read_field_node(item, name, &stored);
            if (error != NULL) {
                if (stored != NULL) json_node_free(stored);
                json_array_unref(copy);
                return error;
            }
            if (stored != NULL && JSON_NODE_HOLDS_ARRAY(stored)) {
                json_node_free(stored);
                json_array_unref(copy);
                return field_message(name);
            }
            json_array_add_element(copy, stored);
        }
        *out = json_node_init_array(json_node_alloc(), copy);
        json_array_unref(copy);
        return NULL;
    }
    return field_message(name);
}

static char *read_fields_object(JsonNode *node, JsonObject **out)
{
    JsonObject *source;
    JsonObject *stored;
    GList *members;
    GList *link;
    char *error = NULL;
    *out = NULL;
    if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) return g_strdup("fields must be an object.");
    source = json_node_get_object(node);
    stored = json_object_new();
    members = json_object_get_members(source);
    for (link = members; error == NULL && link != NULL; link = link->next) {
        const char *key = link->data;
        JsonNode *value;
        if (key == NULL || key[0] == '\0') {
            error = g_strdup("script field name must be a non-empty string.");
            break;
        }
        value = NULL;
        error = read_field_node(json_object_get_member(source, key), key, &value);
        if (error == NULL) json_object_set_member(stored, key, value);
        else if (value != NULL) json_node_free(value);
    }
    g_list_free(members);
    if (error != NULL) {
        json_object_unref(stored);
        return error;
    }
    *out = stored;
    return NULL;
}

static char *make_xy(JsonObject *source, const char *label, gboolean unit, JsonObject **out)
{
    double x = 0.0;
    double y = 0.0;
    char *error = NULL;
    char *x_name = g_strdup_printf("%s.x", label);
    char *y_name = g_strdup_printf("%s.y", label);
    JsonObject *stored;
    *out = NULL;
    if (source == NULL) {
        g_free(x_name);
        g_free(y_name);
        return failf("%s must be an object.", label);
    }
    if (json_object_has_member(source, "x")) error = read_finite(json_object_get_member(source, "x"), x_name, &x);
    if (error == NULL && json_object_has_member(source, "y")) {
        error = read_finite(json_object_get_member(source, "y"), y_name, &y);
    }
    g_free(x_name);
    g_free(y_name);
    if (error == NULL && unit && (x < 0.0 || x > 1.0 || y < 0.0 || y > 1.0)) {
        error = failf("%s must be from 0 through 1.", label);
    }
    if (error != NULL) return error;
    stored = json_object_new();
    set_num(stored, "x", x);
    set_num(stored, "y", y);
    *out = stored;
    return NULL;
}

static char *read_slice(JsonNode *node, JsonObject **out)
{
    static const char *names[] = { "left", "right", "top", "bottom" };
    JsonObject *source;
    JsonObject *stored;
    guint index;
    char *error;
    *out = NULL;
    error = require_object(node, "slice must be an object.", &source);
    if (error != NULL) return error;
    stored = json_object_new();
    for (index = 0; index < G_N_ELEMENTS(names); index++) {
        char *label = g_strdup_printf("slice.%s", names[index]);
        double value = 0.0;
        if (!json_object_has_member(source, names[index])) {
            json_object_unref(stored);
            error = failf("slice needs %s.", names[index]);
            g_free(label);
            return error;
        }
        error = read_finite(json_object_get_member(source, names[index]), label, &value);
        g_free(label);
        if (error == NULL && value < 0.0) error = failf("slice.%s must be 0 or more.", names[index]);
        if (error != NULL) {
            json_object_unref(stored);
            return error;
        }
        set_num(stored, names[index], value);
    }
    *out = stored;
    return NULL;
}

static char *read_clips(JsonNode *node, JsonObject **out)
{
    JsonObject *source;
    JsonObject *stored;
    GList *members;
    GList *link;
    char *error;
    *out = NULL;
    error = require_object(node, "clips must be an object.", &source);
    if (error != NULL) return error;
    stored = json_object_new();
    members = json_object_get_members(source);
    for (link = members; link != NULL; link = link->next) {
        const char *text = NULL;
        JsonNode *value = json_object_get_member(source, link->data);
        if (!node_string(value, &text) || text[0] == '\0') {
            g_list_free(members);
            json_object_unref(stored);
            return g_strdup("a clip path must be a string.");
        }
        json_object_set_string_member(stored, link->data, text);
    }
    g_list_free(members);
    *out = stored;
    return NULL;
}

static char *read_parameters(JsonNode *node, JsonObject **out)
{
    JsonObject *source;
    JsonObject *stored;
    GList *members;
    GList *link;
    char *error;
    *out = NULL;
    error = require_object(node, "parameters must be an object.", &source);
    if (error != NULL) return error;
    stored = json_object_new();
    members = json_object_get_members(source);
    for (link = members; link != NULL; link = link->next) {
        JsonObject *item;
        JsonObject *one;
        const char *kind = NULL;
        JsonNode *value_node;
        double number = 0.0;
        gboolean flag = FALSE;
        error = require_object(json_object_get_member(source, link->data), "a parameter must be an object.", &item);
        if (error != NULL) break;
        if (!json_object_has_member(item, "kind") ||
            !node_string(json_object_get_member(item, "kind"), &kind) ||
            (!g_str_equal(kind, "boolean") && !g_str_equal(kind, "number") && !g_str_equal(kind, "trigger"))) {
            error = g_strdup("a parameter kind must be boolean, number, or trigger.");
            break;
        }
        one = json_object_new();
        json_object_set_string_member(one, "kind", kind);
        value_node = json_object_has_member(item, "value") ? json_object_get_member(item, "value") : NULL;
        if (g_str_equal(kind, "number")) {
            if (value_node == NULL) number = 0.0;
            else {
                error = read_finite(value_node, link->data, &number);
                if (error != NULL) {
                    json_object_unref(one);
                    break;
                }
            }
            set_num(one, "value", number);
        } else {
            if (value_node != NULL && JSON_NODE_HOLDS_VALUE(value_node) &&
                json_node_get_value_type(value_node) == G_TYPE_BOOLEAN) {
                flag = json_node_get_boolean(value_node);
            }
            json_object_set_boolean_member(one, "value", flag);
        }
        json_object_set_object_member(stored, link->data, one);
    }
    g_list_free(members);
    if (error != NULL) {
        json_object_unref(stored);
        return error;
    }
    *out = stored;
    return NULL;
}

static char *read_unit_point(JsonNode *node, const char *name, JsonObject **out)
{
    JsonObject *source;
    char *error = require_object(node, NULL, &source);
    char *message;
    if (error != NULL) {
        g_free(error);
        return failf("%s must be an object.", name);
    }
    message = NULL;
    error = make_xy(source, name, g_strcmp0(name, "pivot") != 0, out);
    if (error != NULL) message = error;
    return message;
}

static char *read_rect(JsonNode *node, JsonObject **out)
{
    JsonObject *source;
    JsonObject *stored;
    double x = 0.0;
    double y = 0.0;
    double width = 1.0;
    double height = 1.0;
    char *error;
    *out = NULL;
    error = require_object(node, "rect must be an object.", &source);
    if (error != NULL) return error;
    if (json_object_has_member(source, "x")) error = read_finite(json_object_get_member(source, "x"), "rect.x", &x);
    if (error == NULL && json_object_has_member(source, "y")) {
        error = read_finite(json_object_get_member(source, "y"), "rect.y", &y);
    }
    if (error == NULL && json_object_has_member(source, "width")) {
        error = read_finite(json_object_get_member(source, "width"), "rect.width", &width);
    }
    if (error == NULL && json_object_has_member(source, "height")) {
        error = read_finite(json_object_get_member(source, "height"), "rect.height", &height);
    }
    if (error != NULL) return error;
    stored = json_object_new();
    set_num(stored, "x", x);
    set_num(stored, "y", y);
    set_num(stored, "width", width);
    set_num(stored, "height", height);
    *out = stored;
    return NULL;
}

static char *read_size_object(JsonNode *node, JsonObject **out)
{
    JsonObject *source;
    JsonObject *stored;
    double width = 0.0;
    double height = 0.0;
    char *error;
    *out = NULL;
    error = require_object(node, "size must be an object.", &source);
    if (error != NULL) return error;
    if (!json_object_has_member(source, "width")) {
        return g_strdup("size.width must be a finite number.");
    }
    error = read_finite(json_object_get_member(source, "width"), "size.width", &width);
    if (error == NULL && !(width > 0.0)) error = g_strdup("size.width must be greater than 0.");
    if (error == NULL && !json_object_has_member(source, "height")) {
        error = g_strdup("size.height must be a finite number.");
    }
    if (error == NULL) error = read_finite(json_object_get_member(source, "height"), "size.height", &height);
    if (error == NULL && !(height > 0.0)) error = g_strdup("size.height must be greater than 0.");
    if (error != NULL) return error;
    stored = json_object_new();
    set_num(stored, "width", width);
    set_num(stored, "height", height);
    *out = stored;
    return NULL;
}

static char *read_blend(JsonNode *node, JsonObject **out)
{
    JsonObject *source;
    JsonArray *clips;
    JsonArray *stored_clips;
    JsonObject *stored;
    const char *parameter = NULL;
    guint index;
    char *error;
    *out = NULL;
    error = require_object(node, "blend must be an object.", &source);
    if (error != NULL) return error;
    if (!json_object_has_member(source, "parameter") ||
        !node_string(json_object_get_member(source, "parameter"), &parameter) ||
        parameter[0] == '\0') {
        return g_strdup("blend needs a parameter.");
    }
    if (!json_object_has_member(source, "clips") ||
        !JSON_NODE_HOLDS_ARRAY(json_object_get_member(source, "clips"))) {
        return g_strdup("blend needs clips.");
    }
    clips = json_node_get_array(json_object_get_member(source, "clips"));
    if (json_array_get_length(clips) == 0) return g_strdup("blend needs clips.");
    stored_clips = json_array_new();
    for (index = 0; index < json_array_get_length(clips); index++) {
        JsonObject *clip;
        JsonObject *one;
        const char *name = NULL;
        double at = 0.0;
        error = require_object(json_array_get_element(clips, index), "a blend clip must be an object.", &clip);
        if (error != NULL) break;
        if (!json_object_has_member(clip, "clip") ||
            !node_string(json_object_get_member(clip, "clip"), &name) || name[0] == '\0') {
            error = g_strdup("a blend clip needs a clip.");
            break;
        }
        if (!json_object_has_member(clip, "at")) error = g_strdup("at must be a finite number.");
        else error = read_finite(json_object_get_member(clip, "at"), "at", &at);
        if (error != NULL) break;
        one = json_object_new();
        json_object_set_string_member(one, "clip", name);
        set_num(one, "at", at);
        json_array_add_object_element(stored_clips, one);
    }
    if (error == NULL && json_array_get_length(stored_clips) > 1) {
        guint count = json_array_get_length(stored_clips);
        gboolean *used = g_new0(gboolean, count);
        JsonArray *sorted = json_array_new();
        guint placed;
        for (placed = 0; placed < count; placed++) {
            double best = 0.0;
            guint best_index = 0;
            gboolean have = FALSE;
            guint cursor;
            for (cursor = 0; cursor < count; cursor++) {
                double at;
                if (used[cursor]) continue;
                at = json_object_get_double_member(json_array_get_object_element(stored_clips, cursor), "at");
                if (!have || at < best) {
                    best = at;
                    best_index = cursor;
                    have = TRUE;
                }
            }
            used[best_index] = TRUE;
            json_array_add_object_element(sorted,
                json_object_ref(json_array_get_object_element(stored_clips, best_index)));
        }
        g_free(used);
        json_array_unref(stored_clips);
        stored_clips = sorted;
    }
    if (error == NULL) {
        guint index2;
        for (index2 = 1; index2 < json_array_get_length(stored_clips); index2++) {
            double left = json_object_get_double_member(json_array_get_object_element(stored_clips, index2 - 1), "at");
            double right = json_object_get_double_member(json_array_get_object_element(stored_clips, index2), "at");
            if (left == right) {
                error = g_strdup("blend thresholds must be unique.");
                break;
            }
        }
    }
    if (error != NULL) {
        json_array_unref(stored_clips);
        return error;
    }
    stored = json_object_new();
    json_object_set_string_member(stored, "parameter", parameter);
    json_object_set_array_member(stored, "clips", stored_clips);
    *out = stored;
    return NULL;
}

static char *read_states(JsonNode *node, JsonArray **out)
{
    JsonArray *source;
    JsonArray *stored;
    guint index;
    *out = NULL;
    if (node == NULL || !JSON_NODE_HOLDS_ARRAY(node)) return g_strdup("states must be an array.");
    source = json_node_get_array(node);
    stored = json_array_new();
    for (index = 0; index < json_array_get_length(source); index++) {
        JsonObject *item;
        JsonObject *one;
        const char *name = NULL;
        const char *clip = NULL;
        gboolean has_clip;
        gboolean has_blend;
        double speed = 1.0;
        gboolean loop = TRUE;
        char *error;
        JsonObject *blend = NULL;
        error = require_object(json_array_get_element(source, index), "a state must be an object.", &item);
        if (error != NULL) {
            json_array_unref(stored);
            return error;
        }
        if (!json_object_has_member(item, "name") ||
            !node_string(json_object_get_member(item, "name"), &name) || name[0] == '\0') {
            json_array_unref(stored);
            return g_strdup("a state needs a name.");
        }
        has_clip = json_object_has_member(item, "clip") &&
            node_string(json_object_get_member(item, "clip"), &clip) && clip[0] != '\0';
        has_blend = json_object_has_member(item, "blend") &&
            json_node_get_node_type(json_object_get_member(item, "blend")) != JSON_NODE_NULL;
        if (has_clip && has_blend) {
            json_array_unref(stored);
            return g_strdup("a state cannot set clip and blend together.");
        }
        if (!has_clip && !has_blend) {
            json_array_unref(stored);
            return g_strdup("a state needs a clip.");
        }
        if (json_object_has_member(item, "speed")) {
            error = read_finite(json_object_get_member(item, "speed"), "speed", &speed);
            if (error != NULL) {
                json_array_unref(stored);
                return error;
            }
        }
        if (json_object_has_member(item, "loop")) {
            JsonNode *loop_node = json_object_get_member(item, "loop");
            if (loop_node == NULL || !JSON_NODE_HOLDS_VALUE(loop_node) ||
                json_node_get_value_type(loop_node) != G_TYPE_BOOLEAN) {
                json_array_unref(stored);
                return g_strdup("loop must be a boolean.");
            }
            loop = json_node_get_boolean(loop_node);
        }
        if (has_blend) {
            error = read_blend(json_object_get_member(item, "blend"), &blend);
            if (error != NULL) {
                json_array_unref(stored);
                return error;
            }
        }
        one = json_object_new();
        json_object_set_string_member(one, "name", name);
        json_object_set_string_member(one, "clip", has_clip ? clip : "");
        if (blend != NULL) json_object_set_object_member(one, "blend", blend);
        else json_object_set_null_member(one, "blend");
        set_num(one, "speed", speed);
        json_object_set_boolean_member(one, "loop", loop);
        json_array_add_object_element(stored, one);
    }
    *out = stored;
    return NULL;
}

static char *read_transitions(JsonNode *node, JsonArray **out)
{
    JsonArray *source;
    JsonArray *stored;
    guint index;
    *out = NULL;
    if (node == NULL || !JSON_NODE_HOLDS_ARRAY(node)) return g_strdup("transitions must be an array.");
    source = json_node_get_array(node);
    stored = json_array_new();
    for (index = 0; index < json_array_get_length(source); index++) {
        JsonObject *item;
        JsonObject *one;
        const char *from = NULL;
        const char *to = NULL;
        const char *parameter = NULL;
        const char *op = NULL;
        double duration = 0.0;
        char *error;
        error = require_object(json_array_get_element(source, index), "a transition must be an object.", &item);
        if (error != NULL) {
            json_array_unref(stored);
            return error;
        }
        if (!json_object_has_member(item, "from") ||
            !node_string(json_object_get_member(item, "from"), &from) || from[0] == '\0') {
            json_array_unref(stored);
            return g_strdup("a transition needs from.");
        }
        if (!json_object_has_member(item, "to") ||
            !node_string(json_object_get_member(item, "to"), &to) || to[0] == '\0') {
            json_array_unref(stored);
            return g_strdup("a transition needs to.");
        }
        if (!json_object_has_member(item, "parameter") ||
            !node_string(json_object_get_member(item, "parameter"), &parameter) || parameter[0] == '\0') {
            json_array_unref(stored);
            return g_strdup("a transition needs parameter.");
        }
        if (!json_object_has_member(item, "op") ||
            !node_string(json_object_get_member(item, "op"), &op) ||
            (!g_str_equal(op, "true") && !g_str_equal(op, "false") &&
             !g_str_equal(op, "greater") && !g_str_equal(op, "less"))) {
            json_array_unref(stored);
            return g_strdup("a transition op must be \"true\", \"false\", \"greater\", or \"less\".");
        }
        if (json_object_has_member(item, "duration")) {
            error = read_finite(json_object_get_member(item, "duration"), "duration", &duration);
            if (error != NULL) {
                json_array_unref(stored);
                return error;
            }
            if (duration < 0.0) {
                json_array_unref(stored);
                return g_strdup("duration must be 0 or more.");
            }
        }
        one = json_object_new();
        json_object_set_string_member(one, "from", from);
        json_object_set_string_member(one, "to", to);
        json_object_set_string_member(one, "parameter", parameter);
        json_object_set_string_member(one, "op", op);
        if (g_str_equal(op, "greater") || g_str_equal(op, "less")) {
            double compared = 0.0;
            if (!json_object_has_member(item, "value")) {
                json_object_unref(one);
                json_array_unref(stored);
                return g_strdup("value must be a finite number.");
            }
            error = read_finite(json_object_get_member(item, "value"), "value", &compared);
            if (error != NULL) {
                json_object_unref(one);
                json_array_unref(stored);
                return error;
            }
            set_num(one, "value", compared);
        } else if (!json_object_has_member(item, "value")) {
            json_object_set_boolean_member(one, "value", FALSE);
        } else {
            JsonNode *value = json_object_get_member(item, "value");
            json_object_set_member(one, "value", json_node_copy(value));
        }
        set_num(one, "duration", duration);
        json_array_add_object_element(stored, one);
    }
    *out = stored;
    return NULL;
}

static char *assign_object_field(JsonObject *stored, const char *name, JsonNode *node)
{
    JsonObject *value = NULL;
    char *error = NULL;
    if (g_str_equal(name, "slice")) error = read_slice(node, &value);
    else if (g_str_equal(name, "clips")) error = read_clips(node, &value);
    else if (g_str_equal(name, "parameters")) error = read_parameters(node, &value);
    else if (g_str_equal(name, "anchorMin") || g_str_equal(name, "anchorMax") || g_str_equal(name, "pivot")) {
        error = read_unit_point(node, name, &value);
    } else if (g_str_equal(name, "rect")) error = read_rect(node, &value);
    else if (g_str_equal(name, "size")) error = read_size_object(node, &value);
    else {
        error = require_object(node, NULL, &value);
        if (error != NULL) {
            g_free(error);
            return failf("%s must be an object.", name);
        }
        value = json_object_ref(value);
        json_object_set_object_member(stored, name, value);
        return NULL;
    }
    if (error != NULL) return error;
    json_object_set_object_member(stored, name, value);
    return NULL;
}

static char *assign_list_field(JsonObject *stored, const char *name, JsonNode *node)
{
    if (g_str_equal(name, "states")) {
        JsonArray *value = NULL;
        char *error = read_states(node, &value);
        if (error != NULL) return error;
        json_object_set_array_member(stored, name, value);
        return NULL;
    }
    if (g_str_equal(name, "transitions")) {
        JsonArray *value = NULL;
        char *error = read_transitions(node, &value);
        if (error != NULL) return error;
        json_object_set_array_member(stored, name, value);
        return NULL;
    }
    if (g_str_equal(name, "click") || g_str_equal(name, "change")) {
        char *source = NULL;
        char *error = read_action(node, name, &source);
        if (error != NULL) return error;
        json_object_set_string_member(stored, name, source);
        g_free(source);
        return NULL;
    }
    if (node == NULL || !JSON_NODE_HOLDS_ARRAY(node)) return failf("%s must be an array.", name);
    json_object_set_member(stored, name, json_node_copy(node));
    return NULL;
}

static char *assign_field(JsonObject *stored, const SchemaField *field, JsonNode *node)
{
    double number = 0.0;
    const char *text = NULL;
    char *error = NULL;
    if (g_str_equal(field->name, "click") || g_str_equal(field->name, "change")) {
        return assign_list_field(stored, field->name, node);
    }
    switch (field->kind) {
    case KIND_NUMBER:
    case KIND_INTEGER:
    case KIND_POSITIVE:
    case KIND_ANGLE:
        error = read_finite(node, field->name, &number);
        if (error != NULL) return error;
        if (field->kind == KIND_INTEGER && !is_whole(number)) {
            return failf("%s must be an integer.", field->name);
        }
        if (field->kind == KIND_POSITIVE && !(number > 0.0)) {
            return failf("%s must be greater than 0.", field->name);
        }
        if (field->kind == KIND_ANGLE && !(number > 0.0 && number < 180.0)) {
            return failf("%s must be between 0 and 180 degrees.", field->name);
        }
        set_num(stored, field->name, number);
        return NULL;
    case KIND_BOOL:
        if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
            json_node_get_value_type(node) != G_TYPE_BOOLEAN) {
            return failf("%s must be a boolean.", field->name);
        }
        json_object_set_boolean_member(stored, field->name, json_node_get_boolean(node));
        return NULL;
    case KIND_COLOR: {
        const char *color_error = NULL;
        char *color;
        if (!node_string(node, &text)) return g_strdup("color must be #RRGGBB or #RRGGBBAA.");
        color = graphics_color_normalize(text, &color_error);
        if (color == NULL) return g_strdup(color_error != NULL ? color_error : "color must be #RRGGBB or #RRGGBBAA.");
        json_object_set_string_member(stored, field->name, color);
        g_free(color);
        return NULL;
    }
    case KIND_STRING:
        if (!node_string(node, &text)) return failf("%s must be a string.", field->name);
        json_object_set_string_member(stored, field->name, text);
        return NULL;
    case KIND_ENUM:
        if (g_str_equal(field->name, "shape")) {
            if (!node_string(node, &text)) return g_strdup("shape must be a string.");
            if (!enum_has(field->enums, text)) {
                return g_strdup("shape must be box, sphere, plane, quad, capsule, or cylinder.");
            }
            json_object_set_string_member(stored, field->name, text);
            return NULL;
        }
        if (!node_string(node, &text)) return failf("%s must be a string.", field->name);
        if (!enum_has(field->enums, text)) return enum_message(field->name, field->enums);
        json_object_set_string_member(stored, field->name, text);
        return NULL;
    case KIND_OBJECT:
        return assign_object_field(stored, field->name, node);
    case KIND_LIST:
        return assign_list_field(stored, field->name, node);
    default:
        return failf("%s must be a finite number.", field->name);
    }
}

static void apply_default(JsonObject *stored, const SchemaField *field)
{
    if (field->def_kind == DEF_NONE) return;
    if (field->def_kind == DEF_NUM) {
        set_num(stored, field->name, field->def_number);
        return;
    }
    if (field->def_kind == DEF_BOOL) {
        json_object_set_boolean_member(stored, field->name, field->def_number != 0.0);
        return;
    }
    if (field->def_kind == DEF_STRING) {
        json_object_set_string_member(stored, field->name, field->def_text != NULL ? field->def_text : "");
        return;
    }
    if (field->def_kind == DEF_OBJECT) {
        json_object_set_object_member(stored, field->name, json_object_new());
        return;
    }
    if (field->def_kind == DEF_LIST) {
        json_object_set_array_member(stored, field->name, json_array_new());
    }
}

static gboolean named(const SchemaField *fields, int count, const char *name)
{
    int index;
    for (index = 0; index < count; index++) {
        if (g_str_equal(fields[index].name, name)) return TRUE;
    }
    return FALSE;
}

static char *reject_unknown(JsonObject *source, const SchemaType *type)
{
    GList *members = json_object_get_members(source);
    GList *link;
    char *error = NULL;
    for (link = members; link != NULL; link = link->next) {
        const char *key = link->data;
        if (key == NULL || g_str_equal(key, "type") || named(type->fields, type->count, key)) continue;
        if (type->script && graphics_custom_event_name(key)) continue;
        error = failf("%s does not support '%s'.", type->type, key);
        break;
    }
    g_list_free(members);
    return error;
}

static char *store_script(JsonObject *source, const SchemaType *type, JsonObject **out)
{
    JsonObject *stored = json_object_new();
    gboolean found = FALSE;
    int index;
    GList *members;
    GList *link;
    char *error = NULL;
    *out = NULL;
    json_object_set_string_member(stored, "type", "script");
    json_object_set_boolean_member(stored, "enabled", TRUE);
    set_num(stored, "order", 0);
    for (index = 0; error == NULL && index < type->count; index++) {
        const SchemaField *field = &type->fields[index];
        if (g_str_equal(field->name, "enabled")) continue;
        if (!json_object_has_member(source, field->name)) continue;
        if (g_str_equal(field->name, "fields")) {
            JsonObject *fields = NULL;
            error = read_fields_object(json_object_get_member(source, "fields"), &fields);
            if (error == NULL) json_object_set_object_member(stored, "fields", fields);
            continue;
        }
        if (g_str_equal(field->name, "order")) {
            double order = 0.0;
            error = read_finite(json_object_get_member(source, "order"), "order", &order);
            if (error == NULL) set_num(stored, "order", order);
            continue;
        }
        {
            char *source_text = NULL;
            char *label = g_strdup_printf("script %s", field->name);
            error = read_action(json_object_get_member(source, field->name), label, &source_text);
            g_free(label);
            if (error == NULL) {
                json_object_set_string_member(stored, field->name, source_text);
                found = TRUE;
            }
            g_free(source_text);
        }
    }
    members = error == NULL ? json_object_get_members(source) : NULL;
    for (link = members; error == NULL && link != NULL; link = link->next) {
        const char *key = link->data;
        char *source_text = NULL;
        char *label;
        if (key == NULL || g_str_equal(key, "type") || named(type->fields, type->count, key)) continue;
        if (!graphics_custom_event_name(key)) {
            error = failf("script does not support '%s'.", key);
            break;
        }
        label = g_strdup_printf("script %s", key);
        error = read_action(json_object_get_member(source, key), label, &source_text);
        g_free(label);
        if (error == NULL) {
            json_object_set_string_member(stored, key, source_text);
            found = TRUE;
        }
        g_free(source_text);
    }
    g_list_free(members);
    if (error == NULL && json_object_has_member(source, "enabled")) {
        error = assign_field(stored, &type->fields[type->count - 1], json_object_get_member(source, "enabled"));
    }
    if (error == NULL && !found) error = g_strdup("script requires a lifecycle function.");
    if (error != NULL) {
        json_object_unref(stored);
        return error;
    }
    *out = stored;
    return NULL;
}

static char *check_unit(JsonObject *stored, const char *name)
{
    double value;
    if (!json_object_has_member(stored, name)) return NULL;
    value = json_object_get_double_member(stored, name);
    if (value < 0.0 || value > 1.0) return failf("%s must be from 0 through 1.", name);
    return NULL;
}

static char *member_finite(JsonObject *object, const char *name, double *value)
{
    if (!json_object_has_member(object, name)) {
        *value = 0.0;
        return NULL;
    }
    return read_finite(json_object_get_member(object, name), name, value);
}

static char *finish_camera(JsonObject *stored, JsonObject *source)
{
    double near = json_object_get_double_member(stored, "near");
    double far = json_object_get_double_member(stored, "far");
    char *error = NULL;
    if (json_object_has_member(source, "near")) {
        error = read_finite(json_object_get_member(source, "near"), "near", &near);
        if (error == NULL) set_num(stored, "near", near);
    }
    if (error == NULL && json_object_has_member(source, "far")) {
        error = read_finite(json_object_get_member(source, "far"), "far", &far);
        if (error == NULL) set_num(stored, "far", far);
    }
    if (error == NULL && json_object_has_member(source, "depth")) {
        double depth = 0.0;
        error = read_finite(json_object_get_member(source, "depth"), "depth", &depth);
        if (error == NULL && !is_whole(depth)) error = g_strdup("depth must be an integer.");
        if (error == NULL) set_num(stored, "depth", depth);
    }
    if (error == NULL && json_object_has_member(source, "rect")) {
        error = assign_object_field(stored, "rect", json_object_get_member(source, "rect"));
    } else if (error == NULL) {
        JsonObject *rect = json_object_new();
        set_num(rect, "x", 0);
        set_num(rect, "y", 0);
        set_num(rect, "width", 1);
        set_num(rect, "height", 1);
        json_object_set_object_member(stored, "rect", rect);
    }
    if (error == NULL && (!(near > 0.0) || !(near < far))) {
        error = g_strdup("near must be greater than 0 and less than far.");
    }
    return error;
}

static char *finish_text(JsonObject *stored, JsonObject *source)
{
    char *error = NULL;
    if (json_object_has_member(source, "size") &&
        json_node_get_node_type(json_object_get_member(source, "size")) != JSON_NODE_NULL) {
        double size = 0.0;
        error = read_finite(json_object_get_member(source, "size"), "size", &size);
        if (error == NULL && !(size > 0.0)) error = g_strdup("size must be greater than 0.");
        if (error == NULL) set_num(stored, "size", size);
    } else {
        json_object_set_null_member(stored, "size");
    }
    if (error == NULL && json_object_has_member(source, "anchorX")) {
        double value = 0.0;
        error = read_finite(json_object_get_member(source, "anchorX"), "anchorX", &value);
        if (error == NULL) set_num(stored, "anchorX", value);
    }
    if (error == NULL && json_object_has_member(source, "anchorY")) {
        double value = 0.0;
        error = read_finite(json_object_get_member(source, "anchorY"), "anchorY", &value);
        if (error == NULL) set_num(stored, "anchorY", value);
    }
    return error;
}

static char *read_id_string(JsonNode *node, const char *name, const char **text)
{
    if (!node_string(node, text)) return failf("%s must be a string.", name);
    return NULL;
}

static char *finish_ik(JsonObject *stored, JsonObject *source)
{
    const char *upper = "";
    const char *lower = "";
    char *error = NULL;
    if (json_object_has_member(source, "upper")) {
        error = read_id_string(json_object_get_member(source, "upper"), "upper", &upper);
    }
    if (error == NULL && json_object_has_member(source, "lower")) {
        error = read_id_string(json_object_get_member(source, "lower"), "lower", &lower);
    }
    if (error != NULL) return error;
    json_object_set_string_member(stored, "upper", upper);
    json_object_set_string_member(stored, "lower", lower);
    if (!json_object_has_member(source, "target")) {
        json_object_set_string_member(stored, "target", "");
        return NULL;
    }
    {
        JsonNode *node = json_object_get_member(source, "target");
        const char *text = NULL;
        if (node == NULL || json_node_get_node_type(node) == JSON_NODE_NULL) {
            json_object_set_string_member(stored, "target", "");
            return NULL;
        }
        if (node_string(node, &text)) {
            json_object_set_string_member(stored, "target", text);
            return NULL;
        }
        if (JSON_NODE_HOLDS_OBJECT(node)) {
            JsonObject *point = json_node_get_object(node);
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            JsonObject *stored_point;
            error = member_finite(point, "x", &x);
            if (error == NULL) error = member_finite(point, "y", &y);
            if (error == NULL) error = member_finite(point, "z", &z);
            if (error != NULL) return error;
            stored_point = json_object_new();
            set_num(stored_point, "x", x);
            set_num(stored_point, "y", y);
            set_num(stored_point, "z", z);
            json_object_set_object_member(stored, "target", stored_point);
            return NULL;
        }
        return g_strdup("target must be an id or a point.");
    }
}

static char *finish_lod(JsonObject *stored)
{
    JsonArray *levels;
    JsonArray *next;
    guint count;
    guint index;
    if (!json_object_has_member(stored, "levels") ||
        !JSON_NODE_HOLDS_ARRAY(json_object_get_member(stored, "levels"))) {
        return g_strdup("lod needs levels.");
    }
    levels = json_object_get_array_member(stored, "levels");
    count = json_array_get_length(levels);
    if (count == 0) return g_strdup("lod needs levels.");
    next = json_array_new();
    for (index = 0; index < count; index++) {
        JsonNode *node = json_array_get_element(levels, index);
        JsonObject *level;
        const char *mesh = NULL;
        double distance = 0.0;
        char *error;
        if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) {
            json_array_unref(next);
            return g_strdup("a lod level must be an object.");
        }
        level = json_node_get_object(node);
        if (!json_object_has_member(level, "mesh") ||
            !node_string(json_object_get_member(level, "mesh"), &mesh) || mesh[0] == '\0') {
            json_array_unref(next);
            return g_strdup("a lod level needs a mesh.");
        }
        if (!json_object_has_member(level, "distance")) error = g_strdup("distance must be a finite number.");
        else error = read_finite(json_object_get_member(level, "distance"), "distance", &distance);
        if (error != NULL) {
            json_array_unref(next);
            return error;
        }
        {
            JsonObject *one = json_object_new();
            json_object_set_string_member(one, "mesh", mesh);
            set_num(one, "distance", distance);
            json_array_add_object_element(next, one);
        }
    }
    {
        JsonArray *sorted = json_array_new();
        gboolean *used = g_new0(gboolean, count);
        guint placed;
        for (placed = 0; placed < count; placed++) {
            double best = 0.0;
            guint best_index = 0;
            gboolean have = FALSE;
            for (index = 0; index < count; index++) {
                double distance;
                if (used[index]) continue;
                distance = json_object_get_double_member(json_array_get_object_element(next, index), "distance");
                if (!have || distance < best) {
                    best = distance;
                    best_index = index;
                    have = TRUE;
                }
            }
            used[best_index] = TRUE;
            json_array_add_object_element(sorted, json_object_ref(json_array_get_object_element(next, best_index)));
        }
        g_free(used);
        json_array_unref(next);
        json_object_set_array_member(stored, "levels", sorted);
    }
    return NULL;
}

static char *finish_line(JsonObject *stored)
{
    JsonArray *points;
    JsonArray *next;
    guint index;
    if (!json_object_has_member(stored, "points") ||
        !JSON_NODE_HOLDS_ARRAY(json_object_get_member(stored, "points")) ||
        json_array_get_length(json_object_get_array_member(stored, "points")) < 2) {
        return g_strdup("line needs at least two points.");
    }
    points = json_object_get_array_member(stored, "points");
    next = json_array_new();
    for (index = 0; index < json_array_get_length(points); index++) {
        JsonNode *node = json_array_get_element(points, index);
        JsonObject *point;
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        char *error = NULL;
        JsonObject *one;
        if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) {
            json_array_unref(next);
            return g_strdup("a line point must be an object.");
        }
        point = json_node_get_object(node);
        if (json_object_has_member(point, "x")) error = read_finite(json_object_get_member(point, "x"), "x", &x);
        if (error == NULL && json_object_has_member(point, "y")) {
            error = read_finite(json_object_get_member(point, "y"), "y", &y);
        }
        if (error == NULL && json_object_has_member(point, "z")) {
            error = read_finite(json_object_get_member(point, "z"), "z", &z);
        }
        if (error != NULL) {
            json_array_unref(next);
            return error;
        }
        one = json_object_new();
        set_num(one, "x", x);
        set_num(one, "y", y);
        set_num(one, "z", z);
        json_array_add_object_element(next, one);
    }
    json_object_set_array_member(stored, "points", next);
    return NULL;
}

static char *finish_tilemap(JsonObject *stored)
{
    double columns = json_object_get_double_member(stored, "columns");
    double rows = json_object_get_double_member(stored, "rows");
    JsonArray *data;
    JsonArray *next;
    guint index;
    if (!(columns > 0.0)) return g_strdup("columns must be greater than 0.");
    if (!(rows > 0.0)) return g_strdup("rows must be greater than 0.");
    if (!is_whole(columns) || !is_whole(rows)) return g_strdup("columns must be an integer.");
    if (!json_object_has_member(stored, "data") ||
        !JSON_NODE_HOLDS_ARRAY(json_object_get_member(stored, "data"))) {
        return g_strdup("data must be an array.");
    }
    data = json_object_get_array_member(stored, "data");
    next = json_array_new();
    for (index = 0; index < json_array_get_length(data); index++) {
        double number = 0.0;
        char *error = read_finite(json_array_get_element(data, index), "data", &number);
        if (error != NULL) {
            json_array_unref(next);
            return error;
        }
        if (!is_whole(number)) {
            json_array_unref(next);
            return g_strdup("data must be integers.");
        }
        json_array_add_double_element(next, number);
    }
    json_object_set_array_member(stored, "data", next);
    return NULL;
}

static char *finish_particles(JsonObject *stored, JsonObject *source)
{
    double angle = 0.0;
    double max = json_object_get_double_member(stored, "max");
    char *error = NULL;
    if (json_object_has_member(source, "angle")) {
        error = read_finite(json_object_get_member(source, "angle"), "angle", &angle);
    }
    if (error == NULL) set_num(stored, "angle", angle);
    if (error == NULL && json_object_has_member(source, "max")) {
        error = read_finite(json_object_get_member(source, "max"), "max", &max);
        if (error == NULL && !is_whole(max)) error = g_strdup("max must be an integer.");
        if (error == NULL) set_num(stored, "max", max);
    }
    if (error == NULL && (!is_whole(max) || max < 1.0 || max > 1024.0)) {
        error = g_strdup("max must be from 1 through 1024.");
    }
    return error;
}

static char *finish_special(const SchemaType *type, JsonObject *stored, JsonObject *source)
{
    char *error = NULL;
    int index;
    if (g_str_equal(type->type, "camera")) error = finish_camera(stored, source);
    if (error == NULL && g_str_equal(type->type, "audio")) {
        error = check_unit(stored, "volume");
        if (error == NULL) error = check_unit(stored, "spatial");
    }
    if (error == NULL && (g_str_equal(type->type, "material2d") || g_str_equal(type->type, "material3d"))) {
        error = check_unit(stored, "friction");
        if (error == NULL) error = check_unit(stored, "bounce");
    }
    if (error == NULL && g_str_equal(type->type, "text")) error = finish_text(stored, source);
    if (error == NULL && g_str_equal(type->type, "ik2")) error = finish_ik(stored, source);
    if (error == NULL && g_str_equal(type->type, "lod")) error = finish_lod(stored);
    if (error == NULL && g_str_equal(type->type, "skin")) {
        if (json_object_has_member(stored, "bones") &&
            JSON_NODE_HOLDS_ARRAY(json_object_get_member(stored, "bones")) &&
            json_array_get_length(json_object_get_array_member(stored, "bones")) > 64) {
            const char *mesh = "";
            if (json_object_has_member(stored, "mesh")) {
                mesh = json_object_get_string_member(stored, "mesh");
                if (mesh == NULL) mesh = "";
            }
            error = failf("Skin '%s' exceeds 64 bones.", mesh);
        }
    }
    if (error == NULL && g_str_equal(type->type, "sprite")) {
        gboolean tile = json_object_has_member(stored, "tile") && json_object_get_boolean_member(stored, "tile");
        if (tile && json_object_has_member(stored, "slice")) {
            error = g_strdup("sprite does not support tile and slice together.");
        }
    }
    if (error == NULL && g_str_equal(type->type, "particles")) error = finish_particles(stored, source);
    if (error == NULL && g_str_equal(type->type, "tilemap")) error = finish_tilemap(stored);
    if (error == NULL && g_str_equal(type->type, "line")) error = finish_line(stored);
    if (error == NULL && g_str_equal(type->type, "trail")) {
        double length = json_object_get_double_member(stored, "length");
        if (!(length > 0.0)) error = g_strdup("length must be greater than 0.");
    }
    if (error == NULL && g_str_equal(type->type, "canvas") && json_object_has_member(source, "size")) {
        error = assign_object_field(stored, "size", json_object_get_member(source, "size"));
    }
    for (index = 0; error == NULL && index < type->count; index++) {
        const SchemaField *field = &type->fields[index];
        double value;
        if (field->kind != KIND_ANGLE) continue;
        if (!json_object_has_member(stored, field->name)) continue;
        value = json_object_get_double_member(stored, field->name);
        if (!(value > 0.0 && value < 180.0)) {
            error = failf("%s must be between 0 and 180 degrees.", field->name);
        }
    }
    return error;
}

static char *store_type(const SchemaType *type, JsonObject *source, JsonObject **out)
{
    JsonObject *stored;
    int index;
    char *error;
    *out = NULL;
    if (type->script) return store_script(source, type, out);
    error = reject_unknown(source, type);
    if (error != NULL) return error;
    stored = json_object_new();
    json_object_set_string_member(stored, "type", type->type);
    for (index = 0; index < type->count; index++) apply_default(stored, &type->fields[index]);
    for (index = 0; index < type->count; index++) {
        const SchemaField *field = &type->fields[index];
        if (field->skip || !json_object_has_member(source, field->name)) continue;
        error = assign_field(stored, field, json_object_get_member(source, field->name));
        if (error != NULL) {
            json_object_unref(stored);
            return error;
        }
    }
    error = finish_special(type, stored, source);
    if (error != NULL) {
        json_object_unref(stored);
        return error;
    }
    *out = stored;
    return NULL;
}

char *graphics_schema_store(JsonObject *source, JsonObject **out)
{
    JsonNode *type_node;
    const char *type;
    const SchemaType *found;
    if (out != NULL) *out = NULL;
    if (source == NULL || !json_object_has_member(source, "type")) {
        return g_strdup("component.type must be a non-empty string.");
    }
    type_node = json_object_get_member(source, "type");
    if (!node_string(type_node, &type) || text_blank(type)) {
        return g_strdup("component.type must be a non-empty string.");
    }
    found = find_type(type);
    if (found == NULL) return failf("Unknown component type '%s'.", type);
    return store_type(found, source, out);
}

JsonObject *graphics_schema_copy_object(JsonObject *object)
{
    JsonNode *node;
    JsonNode *copy;
    JsonObject *result;
    if (object == NULL) return NULL;
    node = json_node_new(JSON_NODE_OBJECT);
    json_node_set_object(node, object);
    copy = json_node_copy(node);
    result = json_node_get_object(copy);
    json_object_ref(result);
    json_node_free(node);
    json_node_free(copy);
    return result;
}

static void append_string(GString *out, const char *text)
{
    const unsigned char *cursor = (const unsigned char *) (text != NULL ? text : "");
    g_string_append_c(out, '"');
    while (*cursor != '\0') {
        unsigned char byte = *cursor;
        if (byte == '"' || byte == '\\') {
            g_string_append_c(out, '\\');
            g_string_append_c(out, (char) byte);
        } else if (byte == '\b') {
            g_string_append(out, "\\b");
        } else if (byte == '\f') {
            g_string_append(out, "\\f");
        } else if (byte == '\n') {
            g_string_append(out, "\\n");
        } else if (byte == '\r') {
            g_string_append(out, "\\r");
        } else if (byte == '\t') {
            g_string_append(out, "\\t");
        } else if (byte < 0x20) {
            g_string_append_printf(out, "\\u%04x", byte);
        } else {
            g_string_append_c(out, (char) byte);
        }
        cursor++;
    }
    g_string_append_c(out, '"');
}

static void append_number(GString *out, double value)
{
    char buffer[64];
    if (value == 0.0) {
        g_string_append(out, "0");
        return;
    }
    if (is_whole(value)) {
        g_ascii_formatd(buffer, sizeof buffer, "%.0f", value);
        g_string_append(out, buffer);
        return;
    }
    g_ascii_formatd(buffer, sizeof buffer, "%.15g", value);
    g_string_append(out, buffer);
}

static void append_node(GString *out, JsonNode *node)
{
    if (node == NULL || json_node_get_node_type(node) == JSON_NODE_NULL) {
        g_string_append(out, "null");
        return;
    }
    if (JSON_NODE_HOLDS_VALUE(node)) {
        GType type = json_node_get_value_type(node);
        if (type == G_TYPE_BOOLEAN) {
            g_string_append(out, json_node_get_boolean(node) ? "true" : "false");
            return;
        }
        if (type == G_TYPE_STRING) {
            append_string(out, json_node_get_string(node));
            return;
        }
        if (type == G_TYPE_INT64) {
            append_number(out, (double) json_node_get_int(node));
            return;
        }
        if (type == G_TYPE_DOUBLE) {
            append_number(out, json_node_get_double(node));
            return;
        }
    }
    if (JSON_NODE_HOLDS_ARRAY(node)) {
        JsonArray *array = json_node_get_array(node);
        guint length = json_array_get_length(array);
        guint index;
        g_string_append_c(out, '[');
        for (index = 0; index < length; index++) {
            if (index > 0) g_string_append_c(out, ',');
            append_node(out, json_array_get_element(array, index));
        }
        g_string_append_c(out, ']');
        return;
    }
    if (JSON_NODE_HOLDS_OBJECT(node)) {
        JsonObject *object = json_node_get_object(node);
        GList *members = json_object_get_members(object);
        GList *link;
        gboolean first = TRUE;
        g_string_append_c(out, '{');
        for (link = members; link != NULL; link = link->next) {
            if (!first) g_string_append_c(out, ',');
            first = FALSE;
            append_string(out, link->data);
            g_string_append_c(out, ':');
            append_node(out, json_object_get_member(object, link->data));
        }
        g_list_free(members);
        g_string_append_c(out, '}');
    }
}

char *graphics_schema_canonical(JsonNode *node)
{
    GString *out = g_string_new("");
    append_node(out, node);
    return g_string_free(out, FALSE);
}

char *graphics_schema_canonical_object(JsonObject *object)
{
    JsonNode *node = json_node_new(JSON_NODE_OBJECT);
    char *text;
    json_node_set_object(node, object);
    text = graphics_schema_canonical(node);
    json_node_free(node);
    return text;
}
