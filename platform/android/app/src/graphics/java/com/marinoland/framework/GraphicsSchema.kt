package com.marinoland.framework

import kotlin.math.abs
import kotlin.math.floor

/* Handwritten component schema. The stored object matches the web
 * normalizeBuiltin authoring snapshot. Tables follow graphics-components.json. */

private enum class SchemaKind { NUMBER, INTEGER, POSITIVE, ANGLE, BOOL, COLOR, STRING, ENUM, OBJECT, LIST }
private enum class SchemaDefault { NONE, NUM, BOOL, STRING, OBJECT, LIST }

private data class SchemaField(
    val name: String,
    val kind: SchemaKind,
    val defaultKind: SchemaDefault,
    val skip: Boolean,
    val number: Double,
    val text: String?,
    val enums: String?,
)

private data class SchemaType(
    val name: String,
    val script: Boolean,
    val fields: Array<SchemaField>,
)

private val schemaTypes: Map<String, SchemaType> = buildSchema()

internal fun schemaKnown(type: String?): Boolean = type != null && schemaTypes.containsKey(type)

internal fun schemaStore(source: Map<String, Any?>): LinkedHashMap<String, Any?> {
    val typeText = source["type"]
    if (typeText !is String || typeText.trim().isEmpty()) {
        throw IllegalArgumentException("component.type must be a non-empty string.")
    }
    val type = schemaTypes[typeText]
        ?: throw IllegalArgumentException("Unknown component type '$typeText'.")
    return if (type.script) storeScript(source, type) else storeType(source, type)
}

internal fun schemaCanonical(value: Any?): String {
    val builder = StringBuilder()
    appendCanonical(builder, value)
    return builder.toString()
}

internal fun copySchemaMap(source: Map<String, Any?>): LinkedHashMap<String, Any?> {
    val copy = LinkedHashMap<String, Any?>()
    for ((key, value) in source) copy[key] = copySchemaValue(value)
    return copy
}

private fun copySchemaValue(value: Any?): Any? = when (value) {
    is Map<*, *> -> {
        val copy = LinkedHashMap<String, Any?>()
        for ((key, item) in value) {
            if (key is String) copy[key] = copySchemaValue(item)
        }
        copy
    }
    is List<*> -> ArrayList(value.map { copySchemaValue(it) })
    else -> value
}

private fun appendCanonical(builder: StringBuilder, value: Any?) {
    when (value) {
        null -> builder.append("null")
        is Boolean -> builder.append(if (value) "true" else "false")
        is String -> appendJsonString(builder, value)
        is Number -> appendJsonNumber(builder, value.toDouble())
        is Map<*, *> -> {
            builder.append('{')
            var first = true
            for ((key, item) in value) {
                if (key !is String) continue
                if (!first) builder.append(',')
                first = false
                appendJsonString(builder, key)
                builder.append(':')
                appendCanonical(builder, item)
            }
            builder.append('}')
        }
        is List<*> -> {
            builder.append('[')
            value.forEachIndexed { index, item ->
                if (index > 0) builder.append(',')
                appendCanonical(builder, item)
            }
            builder.append(']')
        }
    }
}

private fun appendJsonString(builder: StringBuilder, text: String) {
    builder.append('"')
    for (character in text) {
        when (character) {
            '"', '\\' -> {
                builder.append('\\')
                builder.append(character)
            }
            '\b' -> builder.append("\\b")
            '\u000C' -> builder.append("\\f")
            '\n' -> builder.append("\\n")
            '\r' -> builder.append("\\r")
            '\t' -> builder.append("\\t")
            else -> {
                if (character.code < 0x20) builder.append("\\u").append(character.code.toString(16).padStart(4, '0'))
                else builder.append(character)
            }
        }
    }
    builder.append('"')
}

private fun appendJsonNumber(builder: StringBuilder, value: Double) {
    if (value == 0.0) {
        builder.append('0')
        return
    }
    if (value.isFinite() && value == floor(value) && abs(value) < 1e15) {
        builder.append(value.toLong().toString())
        return
    }
    builder.append(value.toString())
}

private fun field(
    name: String,
    kind: SchemaKind,
    defaultKind: SchemaDefault,
    skip: Boolean,
    number: Double,
    text: String?,
    enums: String?,
): SchemaField = SchemaField(name, kind, defaultKind, skip, number, text, enums)

private fun typeOf(name: String, script: Boolean, vararg fields: SchemaField): SchemaType =
    SchemaType(name, script, fields.toList().toTypedArray())

private fun buildSchema(): Map<String, SchemaType> {
    val types = arrayOf(
        typeOf("sprite", false,
            field("width", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 32.0, null, null),
            field("height", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 32.0, null, null),
            field("anchorX", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.5, null, null),
            field("anchorY", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.5, null, null),
            field("circle", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("color", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#ffffff", null),
            field("image", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("frame", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("space", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "screen", "screen|world"),
            field("flipX", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("flipY", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("tile", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("slice", SchemaKind.OBJECT, SchemaDefault.NONE, false, 0.0, null, null),
            field("sortingLayer", SchemaKind.INTEGER, SchemaDefault.NUM, false, 0.0, null, null),
            field("order", SchemaKind.INTEGER, SchemaDefault.NUM, false, 0.0, null, null),
            field("camera", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("lit", SchemaKind.BOOL, SchemaDefault.NONE, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("mesh", false,
            field("shape", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "box", "box|sphere|plane|quad|capsule|cylinder"),
            field("width", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 1.0, null, null),
            field("height", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 1.0, null, null),
            field("depth", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 1.0, null, null),
            field("color", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#ffffff", null),
            field("mesh", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("material", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("camera", false,
            field("targetX", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("targetY", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("targetZ", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("fov", SchemaKind.ANGLE, SchemaDefault.NUM, false, 45.0, null, null),
            field("projection", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "perspective", "perspective|orthographic"),
            field("size", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 5.0, null, null),
            field("near", SchemaKind.POSITIVE, SchemaDefault.NUM, true, 0.1, null, null),
            field("far", SchemaKind.POSITIVE, SchemaDefault.NUM, true, 100.0, null, null),
            field("rect", SchemaKind.OBJECT, SchemaDefault.NONE, false, 0.0, null, null),
            field("clear", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "sky", "sky|none"),
            field("mask", SchemaKind.INTEGER, SchemaDefault.NUM, false, 4294967295.0, null, null),
            field("depth", SchemaKind.INTEGER, SchemaDefault.NUM, true, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("script", true,
            field("awake", SchemaKind.STRING, SchemaDefault.NONE, false, 0.0, null, null),
            field("start", SchemaKind.STRING, SchemaDefault.NONE, false, 0.0, null, null),
            field("update", SchemaKind.STRING, SchemaDefault.NONE, false, 0.0, null, null),
            field("fixedUpdate", SchemaKind.STRING, SchemaDefault.NONE, false, 0.0, null, null),
            field("lateUpdate", SchemaKind.STRING, SchemaDefault.NONE, false, 0.0, null, null),
            field("onEnable", SchemaKind.STRING, SchemaDefault.NONE, false, 0.0, null, null),
            field("onDisable", SchemaKind.STRING, SchemaDefault.NONE, false, 0.0, null, null),
            field("onDestroy", SchemaKind.STRING, SchemaDefault.NONE, false, 0.0, null, null),
            field("fields", SchemaKind.OBJECT, SchemaDefault.NONE, false, 0.0, null, null),
            field("order", SchemaKind.NUMBER, SchemaDefault.NONE, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.NONE, false, 0.0, null, null)),
        typeOf("stick", false,
            field("action", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("radius", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 64.0, null, null),
            field("space", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "screen", "screen|world"),
            field("base", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#ffffff", null),
            field("knob", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#222222", null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("touchButton", false,
            field("action", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("radius", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 48.0, null, null),
            field("base", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#ffffff", null),
            field("knob", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#222222", null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("animator", false,
            field("clips", SchemaKind.OBJECT, SchemaDefault.OBJECT, false, 0.0, null, null),
            field("states", SchemaKind.LIST, SchemaDefault.LIST, false, 0.0, null, null),
            field("default", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("transitions", SchemaKind.LIST, SchemaDefault.LIST, false, 0.0, null, null),
            field("parameters", SchemaKind.OBJECT, SchemaDefault.OBJECT, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("audio", false,
            field("clip", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("loop", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("volume", SchemaKind.NUMBER, SchemaDefault.NUM, false, 1.0, null, null),
            field("pitch", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 1.0, null, null),
            field("playOnAwake", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("group", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "sfx", "master|music|sfx"),
            field("spatial", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("reference", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 5.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("listener", false, field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("body2d", false,
            field("motion", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "dynamic", "static|kinematic|dynamic"),
            field("mass", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 1.0, null, null),
            field("gravityScale", SchemaKind.NUMBER, SchemaDefault.NUM, false, 1.0, null, null),
            field("freezeRotation", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("box2d", false,
            field("width", SchemaKind.POSITIVE, SchemaDefault.NONE, false, 0.0, null, null),
            field("height", SchemaKind.POSITIVE, SchemaDefault.NONE, false, 0.0, null, null),
            field("trigger", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("circle2d", false,
            field("radius", SchemaKind.POSITIVE, SchemaDefault.NONE, false, 0.0, null, null),
            field("trigger", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("material2d", false,
            field("friction", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.2, null, null),
            field("bounce", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("character2d", false,
            field("radius", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 0.5, null, null),
            field("height", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 1.0, null, null),
            field("step", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.4, null, null),
            field("slope", SchemaKind.NUMBER, SchemaDefault.NUM, false, 50.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("canvas", false,
            field("mode", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "overlay", "overlay|camera|world"),
            field("camera", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("size", SchemaKind.OBJECT, SchemaDefault.NONE, true, 0.0, null, null),
            field("safe", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("rect", false,
            field("anchorMin", SchemaKind.OBJECT, SchemaDefault.NONE, false, 0.0, null, null),
            field("anchorMax", SchemaKind.OBJECT, SchemaDefault.NONE, false, 0.0, null, null),
            field("pivot", SchemaKind.OBJECT, SchemaDefault.NONE, false, 0.0, null, null),
            field("left", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("right", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("top", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("bottom", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("width", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 100.0, null, null),
            field("height", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 100.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("button", false,
            field("text", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("font", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("color", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#ffffff", null),
            field("background", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#3d4856", null),
            field("click", SchemaKind.STRING, SchemaDefault.NONE, false, 0.0, null, null),
            field("blocks", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("slider", false,
            field("min", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("max", SchemaKind.NUMBER, SchemaDefault.NUM, false, 1.0, null, null),
            field("value", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("change", SchemaKind.STRING, SchemaDefault.NONE, false, 0.0, null, null),
            field("blocks", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("toggle", false,
            field("checked", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("change", SchemaKind.STRING, SchemaDefault.NONE, false, 0.0, null, null),
            field("blocks", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("parallax", false,
            field("factorX", SchemaKind.NUMBER, SchemaDefault.NUM, false, 1.0, null, null),
            field("factorY", SchemaKind.NUMBER, SchemaDefault.NUM, false, 1.0, null, null),
            field("factorZ", SchemaKind.NUMBER, SchemaDefault.NUM, false, 1.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("light", false,
            field("kind", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "directional", "directional|point|spot"),
            field("color", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#ffffff", null),
            field("intensity", SchemaKind.NUMBER, SchemaDefault.NUM, false, 1.0, null, null),
            field("range", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 10.0, null, null),
            field("angle", SchemaKind.ANGLE, SchemaDefault.NUM, false, 30.0, null, null),
            field("shadow", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("tilemap", false,
            field("tileset", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("cell", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 32.0, null, null),
            field("columns", SchemaKind.INTEGER, SchemaDefault.NUM, false, 1.0, null, null),
            field("rows", SchemaKind.INTEGER, SchemaDefault.NUM, false, 1.0, null, null),
            field("data", SchemaKind.LIST, SchemaDefault.LIST, false, 0.0, null, null),
            field("dataFile", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("collision", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("sortingLayer", SchemaKind.INTEGER, SchemaDefault.NUM, false, 0.0, null, null),
            field("order", SchemaKind.INTEGER, SchemaDefault.NUM, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("particles", false,
            field("image", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("frame", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("rate", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("life", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 1.0, null, null),
            field("speed", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("angle", SchemaKind.NUMBER, SchemaDefault.NUM, true, 0.0, null, null),
            field("spread", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("size", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 8.0, null, null),
            field("sizeEnd", SchemaKind.NUMBER, SchemaDefault.NUM, false, 8.0, null, null),
            field("color", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#ffffff", null),
            field("colorEnd", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#ffffff", null),
            field("max", SchemaKind.INTEGER, SchemaDefault.NUM, true, 128.0, null, null),
            field("space", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "world", "screen|world"),
            field("sortingLayer", SchemaKind.INTEGER, SchemaDefault.NUM, false, 0.0, null, null),
            field("order", SchemaKind.INTEGER, SchemaDefault.NUM, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("trail", false,
            field("length", SchemaKind.INTEGER, SchemaDefault.NUM, false, 16.0, null, null),
            field("width", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 4.0, null, null),
            field("color", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#ffffff", null),
            field("time", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 0.5, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("line", false,
            field("points", SchemaKind.LIST, SchemaDefault.NONE, false, 0.0, null, null),
            field("width", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 2.0, null, null),
            field("color", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#ffffff", null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("timeline", false,
            field("source", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("playOnAwake", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("distance2d", false,
            field("other", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("min", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("max", SchemaKind.NUMBER, SchemaDefault.NUM, false, 1.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("hinge2d", false,
            field("other", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("anchorX", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("anchorY", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("lower", SchemaKind.NUMBER, SchemaDefault.NONE, false, 0.0, null, null),
            field("upper", SchemaKind.NUMBER, SchemaDefault.NONE, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("follow", false,
            field("target", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("smooth", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.15, null, null),
            field("deadX", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("deadY", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("deadZ", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("text", false,
            field("font", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("text", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("size", SchemaKind.POSITIVE, SchemaDefault.NONE, true, 0.0, null, null),
            field("color", SchemaKind.COLOR, SchemaDefault.STRING, false, 0.0, "#ffffff", null),
            field("align", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "left", "left|center|right"),
            field("space", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "screen", "screen|world"),
            field("sortingLayer", SchemaKind.INTEGER, SchemaDefault.NUM, false, 0.0, null, null),
            field("order", SchemaKind.INTEGER, SchemaDefault.NUM, false, 0.0, null, null),
            field("anchorX", SchemaKind.NUMBER, SchemaDefault.NONE, true, 0.0, null, null),
            field("anchorY", SchemaKind.NUMBER, SchemaDefault.NONE, true, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("skin", false,
            field("mesh", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("material", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("bones", SchemaKind.LIST, SchemaDefault.LIST, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("character3d", false,
            field("radius", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 0.4, null, null),
            field("height", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 2.0, null, null),
            field("step", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.4, null, null),
            field("slope", SchemaKind.NUMBER, SchemaDefault.NUM, false, 50.0, null, null),
            field("gravity", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("ik2", false,
            field("upper", SchemaKind.STRING, SchemaDefault.STRING, true, 0.0, "", null),
            field("lower", SchemaKind.STRING, SchemaDefault.STRING, true, 0.0, "", null),
            field("end", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("target", SchemaKind.STRING, SchemaDefault.STRING, true, 0.0, "", null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("body3d", false,
            field("motion", SchemaKind.ENUM, SchemaDefault.STRING, false, 0.0, "dynamic", "static|kinematic|dynamic"),
            field("mass", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 1.0, null, null),
            field("gravityScale", SchemaKind.NUMBER, SchemaDefault.NUM, false, 1.0, null, null),
            field("freezeRotation", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("box3d", false,
            field("width", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 1.0, null, null),
            field("height", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 1.0, null, null),
            field("depth", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 1.0, null, null),
            field("trigger", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("sphere3d", false,
            field("radius", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 0.5, null, null),
            field("trigger", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("capsule3d", false,
            field("radius", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 0.4, null, null),
            field("height", SchemaKind.POSITIVE, SchemaDefault.NUM, false, 2.0, null, null),
            field("trigger", SchemaKind.BOOL, SchemaDefault.BOOL, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("material3d", false,
            field("friction", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.2, null, null),
            field("bounce", SchemaKind.NUMBER, SchemaDefault.NUM, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("mesh3d", false,
            field("mesh", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("lod", false,
            field("levels", SchemaKind.LIST, SchemaDefault.LIST, false, 0.0, null, null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
        typeOf("terrain", false,
            field("mesh", SchemaKind.STRING, SchemaDefault.STRING, false, 0.0, "", null),
            field("enabled", SchemaKind.BOOL, SchemaDefault.BOOL, false, 1.0, null, null)),
    )
    val map = LinkedHashMap<String, SchemaType>()
    for (type in types) map[type.name] = type
    return map
}

private val onActionName = Regex("^on[A-Za-z][A-Za-z0-9]*$")

private fun named(fields: Array<SchemaField>, name: String): Boolean {
    for (field in fields) {
        if (field.name == name) return true
    }
    return false
}

private fun rejectSchema(source: Map<String, Any?>, type: SchemaType) {
    for (key in source.keys) {
        if (key == "type" || named(type.fields, key)) continue
        if (type.script && onActionName.matches(key)) continue
        throw IllegalArgumentException("${type.name} does not support '$key'.")
    }
}

private fun applyDefault(stored: LinkedHashMap<String, Any?>, field: SchemaField) {
    when (field.defaultKind) {
        SchemaDefault.NUM -> stored[field.name] = field.number
        SchemaDefault.BOOL -> stored[field.name] = field.number != 0.0
        SchemaDefault.STRING -> stored[field.name] = field.text ?: ""
        SchemaDefault.OBJECT -> stored[field.name] = LinkedHashMap<String, Any?>()
        SchemaDefault.LIST -> stored[field.name] = ArrayList<Any?>()
        SchemaDefault.NONE -> {}
    }
}

private fun storeScript(source: Map<String, Any?>, type: SchemaType): LinkedHashMap<String, Any?> {
    val stored = LinkedHashMap<String, Any?>()
    stored["type"] = "script"
    stored["enabled"] = true
    stored["order"] = 0.0
    var found = false
    for (field in type.fields) {
        if (field.name == "enabled" || !source.containsKey(field.name)) continue
        if (field.name == "fields") {
            stored["fields"] = copyFields(readFields(source[field.name]))
            continue
        }
        if (field.name == "order") {
            stored["order"] = finite(source[field.name], "order")
            continue
        }
        stored[field.name] = actionSource(source[field.name], "script ${field.name}")
        found = true
    }
    for (key in source.keys) {
        if (key == "type" || named(type.fields, key)) continue
        if (!onActionName.matches(key)) throw IllegalArgumentException("script does not support '$key'.")
        stored[key] = actionSource(source[key], "script $key")
        found = true
    }
    if (source.containsKey("enabled")) stored["enabled"] = readBool(source["enabled"], "enabled")
    if (!found) throw IllegalArgumentException("script requires a lifecycle function.")
    return stored
}

private fun storeType(source: Map<String, Any?>, type: SchemaType): LinkedHashMap<String, Any?> {
    rejectSchema(source, type)
    val stored = LinkedHashMap<String, Any?>()
    stored["type"] = type.name
    for (field in type.fields) applyDefault(stored, field)
    for (field in type.fields) {
        if (field.skip || !source.containsKey(field.name)) continue
        if (field.name == "click" || field.name == "change") {
            stored[field.name] = actionSource(source[field.name], field.name)
            continue
        }
        stored[field.name] = readField(field, source[field.name])
    }
    finishSpecial(type, stored, source)
    return stored
}

private fun whole(value: Double): Boolean {
    return value.isFinite() && value == floor(value) && abs(value) < 9007199254740992.0
}

private fun readField(field: SchemaField, node: Any?): Any? {
    when (field.kind) {
        SchemaKind.NUMBER, SchemaKind.INTEGER, SchemaKind.POSITIVE, SchemaKind.ANGLE -> {
            val number = finite(node, field.name)
            if (field.kind == SchemaKind.INTEGER && !whole(number)) {
                throw IllegalArgumentException("${field.name} must be an integer.")
            }
            if (field.kind == SchemaKind.POSITIVE && !(number > 0.0)) {
                throw IllegalArgumentException("${field.name} must be greater than 0.")
            }
            if (field.kind == SchemaKind.ANGLE && !(number > 0.0 && number < 180.0)) {
                throw IllegalArgumentException("${field.name} must be between 0 and 180 degrees.")
            }
            return number
        }
        SchemaKind.BOOL -> return readBool(node, field.name)
        SchemaKind.COLOR -> return hexColor(node)
        SchemaKind.STRING -> return readText(node, field.name)
        SchemaKind.ENUM -> {
            if (node !is String) throw IllegalArgumentException("${field.name} must be a string.")
            if (field.name == "shape") {
                if (node != "box" && node != "sphere" && node != "plane" && node != "quad" &&
                    node != "capsule" && node != "cylinder"
                ) {
                    throw IllegalArgumentException("shape must be box, sphere, plane, quad, capsule, or cylinder.")
                }
                return node
            }
            val allowed = field.enums?.split('|') ?: emptyList()
            if (!allowed.contains(node)) throw IllegalArgumentException(enumMessage(field.name, field.enums))
            return node
        }
        SchemaKind.OBJECT -> return readObjectField(field.name, node)
        SchemaKind.LIST -> return readListField(field.name, node)
    }
}

private fun enumMessage(name: String, enums: String?): String {
    val parts = (enums ?: "").split('|')
    val builder = StringBuilder()
    builder.append(name).append(" must be ")
    for (index in parts.indices) {
        if (index > 0) builder.append(" or ")
        builder.append('"').append(parts[index]).append('"')
    }
    builder.append('.')
    return builder.toString()
}

private fun readText(value: Any?, name: String): String {
    return value as? String ?: throw IllegalArgumentException("$name must be a string.")
}

private fun readBool(value: Any?, name: String): Boolean {
    return value as? Boolean ?: throw IllegalArgumentException("$name must be a boolean.")
}

private fun boxRaw(value: Any?): Any? = when (value) {
    null -> null
    is Boolean -> value
    is String -> value
    is Number -> value.toDouble()
    is Map<*, *> -> {
        val map = LinkedHashMap<String, Any?>()
        for ((key, item) in value) {
            if (key is String) map[key] = boxRaw(item)
        }
        map
    }
    is List<*> -> ArrayList(value.map { boxRaw(it) })
    else -> null
}

private fun makeXy(source: Map<String, Any?>, label: String, unit: Boolean): LinkedHashMap<String, Any?> {
    var x = 0.0
    var y = 0.0
    if (source.containsKey("x")) x = finite(source["x"], "$label.x")
    if (source.containsKey("y")) y = finite(source["y"], "$label.y")
    if (unit && (x < 0.0 || x > 1.0 || y < 0.0 || y > 1.0)) {
        throw IllegalArgumentException("$label must be from 0 through 1.")
    }
    val stored = LinkedHashMap<String, Any?>()
    stored["x"] = x
    stored["y"] = y
    return stored
}

private fun readSliceObject(node: Any?): LinkedHashMap<String, Any?> {
    val source = asMap(node, "slice must be an object.")
    val stored = LinkedHashMap<String, Any?>()
    for (name in arrayOf("left", "right", "top", "bottom")) {
        if (!source.containsKey(name)) throw IllegalArgumentException("slice needs $name.")
        val value = finite(source[name], "slice.$name")
        if (value < 0.0) throw IllegalArgumentException("slice.$name must be 0 or more.")
        stored[name] = value
    }
    return stored
}

private fun readClips(node: Any?): LinkedHashMap<String, Any?> {
    val source = asMap(node, "clips must be an object.")
    val stored = LinkedHashMap<String, Any?>()
    for ((key, item) in source) {
        if (item !is String || item.isEmpty()) throw IllegalArgumentException("a clip path must be a string.")
        stored[key] = item
    }
    return stored
}

private fun readParameters(node: Any?): LinkedHashMap<String, Any?> {
    val source = asMap(node, "parameters must be an object.")
    val stored = LinkedHashMap<String, Any?>()
    for ((key, item) in source) {
        val parameter = asMap(item, "a parameter must be an object.")
        val kind = parameter["kind"]
        if (kind !is String || (kind != "boolean" && kind != "number" && kind != "trigger")) {
            throw IllegalArgumentException("a parameter kind must be boolean, number, or trigger.")
        }
        val one = LinkedHashMap<String, Any?>()
        one["kind"] = kind
        if (kind == "number") {
            one["value"] = if (parameter.containsKey("value")) finite(parameter["value"], key) else 0.0
        } else {
            one["value"] = parameter["value"] as? Boolean ?: false
        }
        stored[key] = one
    }
    return stored
}

private fun readRect(node: Any?): LinkedHashMap<String, Any?> {
    val source = asMap(node, "rect must be an object.")
    var x = 0.0
    var y = 0.0
    var width = 1.0
    var height = 1.0
    if (source.containsKey("x")) x = finite(source["x"], "rect.x")
    if (source.containsKey("y")) y = finite(source["y"], "rect.y")
    if (source.containsKey("width")) width = finite(source["width"], "rect.width")
    if (source.containsKey("height")) height = finite(source["height"], "rect.height")
    val stored = LinkedHashMap<String, Any?>()
    stored["x"] = x
    stored["y"] = y
    stored["width"] = width
    stored["height"] = height
    return stored
}

private fun readSizeObject(node: Any?): LinkedHashMap<String, Any?> {
    val source = asMap(node, "size must be an object.")
    if (!source.containsKey("width")) throw IllegalArgumentException("size.width must be a finite number.")
    val width = finite(source["width"], "size.width")
    if (!(width > 0.0)) throw IllegalArgumentException("size.width must be greater than 0.")
    if (!source.containsKey("height")) throw IllegalArgumentException("size.height must be a finite number.")
    val height = finite(source["height"], "size.height")
    if (!(height > 0.0)) throw IllegalArgumentException("size.height must be greater than 0.")
    val stored = LinkedHashMap<String, Any?>()
    stored["width"] = width
    stored["height"] = height
    return stored
}

private fun readObjectField(name: String, node: Any?): Any? {
    if (name == "slice") return readSliceObject(node)
    if (name == "clips") return readClips(node)
    if (name == "parameters") return readParameters(node)
    if (name == "anchorMin" || name == "anchorMax" || name == "pivot") {
        return makeXy(asMap(node, "$name must be an object."), name, name != "pivot")
    }
    if (name == "rect") return readRect(node)
    if (name == "size") return readSizeObject(node)
    if (node !is Map<*, *>) throw IllegalArgumentException("$name must be an object.")
    return boxRaw(node)
}

private fun readStates(node: Any?): ArrayList<Any?> {
    val source = asList(node, "states must be an array.")
    val stored = ArrayList<Any?>()
    for (itemNode in source) {
        val item = asMap(itemNode, "a state must be an object.")
        val stateName = item["name"]
        if (stateName !is String || stateName.isEmpty()) throw IllegalArgumentException("a state needs a name.")
        val clipText = item["clip"] as? String
        val hasClip = clipText != null && clipText.isNotEmpty()
        val hasBlend = item.containsKey("blend") && item["blend"] != null
        if (hasClip && hasBlend) throw IllegalArgumentException("a state cannot set clip and blend together.")
        if (!hasClip && !hasBlend) throw IllegalArgumentException("a state needs a clip.")
        var speed = 1.0
        if (item.containsKey("speed")) speed = finite(item["speed"], "speed")
        var loop = true
        if (item.containsKey("loop")) loop = readBool(item["loop"], "loop")
        val one = LinkedHashMap<String, Any?>()
        one["name"] = stateName
        one["clip"] = if (hasClip) clipText else ""
        one["blend"] = if (hasBlend) readBlend(item["blend"]) else null
        one["speed"] = speed
        one["loop"] = loop
        stored.add(one)
    }
    return stored
}

private fun readBlend(node: Any?): LinkedHashMap<String, Any?> {
    val source = asMap(node, "blend must be an object.")
    val parameter = source["parameter"]
    if (parameter !is String || parameter.isEmpty()) throw IllegalArgumentException("blend needs a parameter.")
    val clips = source["clips"]
    if (clips !is List<*> || clips.isEmpty()) throw IllegalArgumentException("blend needs clips.")
    val storedClips = ArrayList<LinkedHashMap<String, Any?>>()
    for (clipNode in clips) {
        val clip = asMap(clipNode, "a blend clip must be an object.")
        val clipName = clip["clip"]
        if (clipName !is String || clipName.isEmpty()) throw IllegalArgumentException("a blend clip needs a clip.")
        if (!clip.containsKey("at")) throw IllegalArgumentException("at must be a finite number.")
        val at = finite(clip["at"], "at")
        val one = LinkedHashMap<String, Any?>()
        one["clip"] = clipName
        one["at"] = at
        storedClips.add(one)
    }
    storedClips.sortWith { left, right -> (left["at"] as Double).compareTo(right["at"] as Double) }
    for (index in 1 until storedClips.size) {
        if (storedClips[index - 1]["at"] == storedClips[index]["at"]) {
            throw IllegalArgumentException("blend thresholds must be unique.")
        }
    }
    val stored = LinkedHashMap<String, Any?>()
    stored["parameter"] = parameter
    stored["clips"] = storedClips
    return stored
}

private fun readTransitions(node: Any?): ArrayList<Any?> {
    val source = asList(node, "transitions must be an array.")
    val stored = ArrayList<Any?>()
    for (itemNode in source) {
        val item = asMap(itemNode, "a transition must be an object.")
        val from = requiredText(item, "from", "a transition needs from.")
        val to = requiredText(item, "to", "a transition needs to.")
        val parameter = requiredText(item, "parameter", "a transition needs parameter.")
        val op = item["op"]
        if (op !is String || (op != "true" && op != "false" && op != "greater" && op != "less")) {
            throw IllegalArgumentException("a transition op must be \"true\", \"false\", \"greater\", or \"less\".")
        }
        var duration = 0.0
        if (item.containsKey("duration")) {
            duration = finite(item["duration"], "duration")
            if (duration < 0.0) throw IllegalArgumentException("duration must be 0 or more.")
        }
        val one = LinkedHashMap<String, Any?>()
        one["from"] = from
        one["to"] = to
        one["parameter"] = parameter
        one["op"] = op
        if (op == "greater" || op == "less") {
            if (!item.containsKey("value")) throw IllegalArgumentException("value must be a finite number.")
            one["value"] = finite(item["value"], "value")
        } else if (!item.containsKey("value")) {
            one["value"] = false
        } else {
            one["value"] = boxRaw(item["value"])
        }
        one["duration"] = duration
        stored.add(one)
    }
    return stored
}

private fun requiredText(source: Map<String, Any?>, name: String, message: String): String {
    val value = source[name]
    if (value !is String || value.isEmpty()) throw IllegalArgumentException(message)
    return value
}

private fun readListField(name: String, node: Any?): Any? {
    if (name == "states") return readStates(node)
    if (name == "transitions") return readTransitions(node)
    if (node !is List<*>) throw IllegalArgumentException("$name must be an array.")
    return boxRaw(node)
}

private fun memberNumber(source: Map<String, Any?>, name: String): Double {
    if (!source.containsKey(name) || source[name] == null) return 0.0
    val value = source[name]
    if (value !is Double || !value.isFinite()) throw IllegalArgumentException("$name must be a finite number.")
    return value
}

private fun finishSpecial(type: SchemaType, stored: LinkedHashMap<String, Any?>, source: Map<String, Any?>) {
    if (type.name == "camera") finishCamera(stored, source)
    if (type.name == "audio") {
        checkUnit(stored, "volume")
        checkUnit(stored, "spatial")
    }
    if (type.name == "material2d" || type.name == "material3d") {
        checkUnit(stored, "friction")
        checkUnit(stored, "bounce")
    }
    if (type.name == "text") finishText(stored, source)
    if (type.name == "ik2") finishIk(stored, source)
    if (type.name == "lod") finishLod(stored)
    if (type.name == "skin") finishSkin(stored)
    if (type.name == "sprite") {
        val tile = stored["tile"] as? Boolean ?: false
        if (tile && stored.containsKey("slice")) {
            throw IllegalArgumentException("sprite does not support tile and slice together.")
        }
    }
    if (type.name == "particles") finishParticles(stored, source)
    if (type.name == "tilemap") finishTilemap(stored)
    if (type.name == "line") finishLine(stored)
    if (type.name == "trail") {
        val length = stored["length"] as? Double ?: 0.0
        if (!(length > 0.0)) throw IllegalArgumentException("length must be greater than 0.")
    }
    if (type.name == "canvas" && source.containsKey("size")) stored["size"] = readSizeObject(source["size"])
    for (field in type.fields) {
        if (field.kind != SchemaKind.ANGLE) continue
        val angle = stored[field.name] as? Double
        if (angle == null || !(angle > 0.0 && angle < 180.0)) {
            throw IllegalArgumentException("${field.name} must be between 0 and 180 degrees.")
        }
    }
}

private fun checkUnit(stored: Map<String, Any?>, name: String) {
    val number = stored[name] as? Double ?: return
    if (number < 0.0 || number > 1.0) throw IllegalArgumentException("$name must be from 0 through 1.")
}

private fun finishCamera(stored: LinkedHashMap<String, Any?>, source: Map<String, Any?>) {
    var near = stored["near"] as? Double ?: 0.0
    var far = stored["far"] as? Double ?: 0.0
    if (source.containsKey("near")) {
        near = finite(source["near"], "near")
        stored["near"] = near
    }
    if (source.containsKey("far")) {
        far = finite(source["far"], "far")
        stored["far"] = far
    }
    if (source.containsKey("depth")) {
        val depth = finite(source["depth"], "depth")
        if (!whole(depth)) throw IllegalArgumentException("depth must be an integer.")
        stored["depth"] = depth
    }
    if (source.containsKey("rect")) stored["rect"] = readRect(source["rect"])
    else {
        val rect = LinkedHashMap<String, Any?>()
        rect["x"] = 0.0
        rect["y"] = 0.0
        rect["width"] = 1.0
        rect["height"] = 1.0
        stored["rect"] = rect
    }
    if (!(near > 0.0) || !(near < far)) {
        throw IllegalArgumentException("near must be greater than 0 and less than far.")
    }
}

private fun finishText(stored: LinkedHashMap<String, Any?>, source: Map<String, Any?>) {
    if (source.containsKey("size") && source["size"] != null) {
        val size = finite(source["size"], "size")
        if (!(size > 0.0)) throw IllegalArgumentException("size must be greater than 0.")
        stored["size"] = size
    } else {
        stored["size"] = null
    }
    if (source.containsKey("anchorX")) stored["anchorX"] = finite(source["anchorX"], "anchorX")
    if (source.containsKey("anchorY")) stored["anchorY"] = finite(source["anchorY"], "anchorY")
}

private fun finishIk(stored: LinkedHashMap<String, Any?>, source: Map<String, Any?>) {
    var upper = ""
    var lower = ""
    if (source.containsKey("upper")) upper = readText(source["upper"], "upper")
    if (source.containsKey("lower")) lower = readText(source["lower"], "lower")
    stored["upper"] = upper
    stored["lower"] = lower
    if (!source.containsKey("target") || source["target"] == null) {
        stored["target"] = ""
        return
    }
    val target = source["target"]
    if (target is String) {
        stored["target"] = target
        return
    }
    if (target is Map<*, *>) {
        val point = asMap(target, "target must be an id or a point.")
        val storedPoint = LinkedHashMap<String, Any?>()
        storedPoint["x"] = if (point.containsKey("x")) finite(point["x"], "x") else 0.0
        storedPoint["y"] = if (point.containsKey("y")) finite(point["y"], "y") else 0.0
        storedPoint["z"] = if (point.containsKey("z")) finite(point["z"], "z") else 0.0
        stored["target"] = storedPoint
        return
    }
    throw IllegalArgumentException("target must be an id or a point.")
}

private fun finishLod(stored: LinkedHashMap<String, Any?>) {
    val levels = stored["levels"] as? List<*>
    if (levels == null || levels.isEmpty()) throw IllegalArgumentException("lod needs levels.")
    val next = ArrayList<LinkedHashMap<String, Any?>>()
    for (item in levels) {
        val level = item as? Map<*, *> ?: throw IllegalArgumentException("a lod level must be an object.")
        val mesh = level["mesh"]
        if (mesh !is String || mesh.isEmpty()) throw IllegalArgumentException("a lod level needs a mesh.")
        if (!level.containsKey("distance")) throw IllegalArgumentException("distance must be a finite number.")
        val distance = memberNumber(asMap(level, "a lod level must be an object."), "distance")
        val one = LinkedHashMap<String, Any?>()
        one["mesh"] = mesh
        one["distance"] = distance
        next.add(one)
    }
    next.sortWith { left, right -> (left["distance"] as Double).compareTo(right["distance"] as Double) }
    stored["levels"] = next
}

private fun finishSkin(stored: Map<String, Any?>) {
    val bones = stored["bones"] as? List<*> ?: return
    if (bones.size > 64) {
        val mesh = stored["mesh"] as? String ?: ""
        throw IllegalArgumentException("Skin '$mesh' exceeds 64 bones.")
    }
}

private fun finishParticles(stored: LinkedHashMap<String, Any?>, source: Map<String, Any?>) {
    var angle = 0.0
    var max = stored["max"] as? Double ?: 0.0
    if (source.containsKey("angle")) angle = finite(source["angle"], "angle")
    stored["angle"] = angle
    if (source.containsKey("max")) {
        max = finite(source["max"], "max")
        if (!whole(max)) throw IllegalArgumentException("max must be an integer.")
        stored["max"] = max
    }
    if (!whole(max) || max < 1.0 || max > 1024.0) {
        throw IllegalArgumentException("max must be from 1 through 1024.")
    }
}

private fun finishTilemap(stored: LinkedHashMap<String, Any?>) {
    val columns = stored["columns"] as? Double ?: 0.0
    val rows = stored["rows"] as? Double ?: 0.0
    if (!(columns > 0.0)) throw IllegalArgumentException("columns must be greater than 0.")
    if (!(rows > 0.0)) throw IllegalArgumentException("rows must be greater than 0.")
    if (!whole(columns) || !whole(rows)) throw IllegalArgumentException("columns must be an integer.")
    val data = stored["data"] as? List<*> ?: throw IllegalArgumentException("data must be an array.")
    val next = ArrayList<Any?>()
    for (item in data) {
        if (item !is Double || !item.isFinite()) throw IllegalArgumentException("data must be a finite number.")
        if (!whole(item)) throw IllegalArgumentException("data must be integers.")
        next.add(item)
    }
    stored["data"] = next
}

private fun finishLine(stored: LinkedHashMap<String, Any?>) {
    val points = stored["points"] as? List<*>
    if (points == null || points.size < 2) throw IllegalArgumentException("line needs at least two points.")
    val next = ArrayList<Any?>()
    for (item in points) {
        val point = item as? Map<*, *> ?: throw IllegalArgumentException("a line point must be an object.")
        val source = asMap(point, "a line point must be an object.")
        val one = LinkedHashMap<String, Any?>()
        one["x"] = memberNumber(source, "x")
        one["y"] = memberNumber(source, "y")
        one["z"] = memberNumber(source, "z")
        next.add(one)
    }
    stored["points"] = next
}
