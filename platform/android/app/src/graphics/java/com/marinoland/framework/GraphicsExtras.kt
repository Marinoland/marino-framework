package com.marinoland.framework

import kotlin.math.floor

internal data class RibbonPoint(var x: Double, var y: Double, var z: Double, var age: Double = 0.0)

internal data class RibbonSegment(
    val id: String, val x: Double, val y: Double, val z: Double,
    val rx: Double, val ry: Double, val rz: Double,
    val dx: Double, val dy: Double, val dz: Double,
    val ex: Double, val ey: Double, val ez: Double,
    val width: Double, val color: String = "#ffffff",
)

internal data class TimelineTrack(
    val kind: String, val id: String = "", val state: String = "",
    val path: String = "", val scene: String = "", val time: Double = 0.0,
)

internal data class TimelineDoc(val length: Double, val tracks: List<TimelineTrack>)

private val ribbonKeys = listOf("length", "width", "color", "time", "enabled")
private val lineKeys = listOf("points", "width", "color", "enabled")
private val timelineKeys = listOf("source", "playOnAwake", "enabled")
private val parallaxKeys = listOf("factorX", "factorY", "factorZ", "enabled")
private val followKeys = listOf("target", "smooth", "deadX", "deadY", "deadZ", "enabled")

private fun extraText(value: Any?, name: String): String =
    value as? String ?: throw IllegalArgumentException("$name must be a string.")

private fun extraFlag(value: Any?, name: String): Boolean =
    value as? Boolean ?: throw IllegalArgumentException("$name must be a boolean.")

internal fun normalizeRibbon(source: Map<String, Any?>, type: String): WorldComponent {
    rejectUnknown(source, if (type == "line") lineKeys else ribbonKeys, type)
    val result = WorldComponent(type = type, ribbonWidth = if (type == "line") 2.0 else 4.0)
    if (source.containsKey("width")) {
        val width = finite(source["width"], "width")
        positive(width, "width")
        result.ribbonWidth = width
    }
    if (source.containsKey("color")) result.color = hexColor(source["color"])
    if (source.containsKey("enabled")) result.enabled = extraFlag(source["enabled"], "enabled") as Boolean
    if (type == "trail") {
        if (source.containsKey("length")) {
            val length = finite(source["length"], "length")
            if (length != floor(length)) throw IllegalArgumentException("length must be an integer.")
            result.ribbonLength = length.toInt()
        }
        if (result.ribbonLength <= 0) throw IllegalArgumentException("length must be greater than 0.")
        if (source.containsKey("time")) {
            val time = finite(source["time"], "time")
            positive(time, "time")
            result.ribbonTime = time
        }
    } else {
        val points = source["points"] as? List<*>
            ?: throw IllegalArgumentException("line needs at least two points.")
        if (points.size < 2) throw IllegalArgumentException("line needs at least two points.")
        for (value in points) {
            val point = value as? Map<*, *> ?: throw IllegalArgumentException("a line point must be an object.")
            fun axis(name: String): Double {
                if (!point.containsKey(name)) return 0.0
                return finite(point[name], name)
            }
            result.ribbonPoints.add(RibbonPoint(axis("x"), axis("y"), axis("z")))
        }
    }
    return result
}

internal fun normalizeTimeline(source: Map<String, Any?>): WorldComponent {
    rejectUnknown(source, timelineKeys, "timeline")
    val result = WorldComponent(type = "timeline")
    if (source.containsKey("source")) result.timelineSource = extraText(source["source"], "source")
    if (source.containsKey("playOnAwake")) result.timelinePlayOnAwake = extraFlag(source["playOnAwake"], "playOnAwake") as Boolean
    if (source.containsKey("enabled")) result.enabled = extraFlag(source["enabled"], "enabled") as Boolean
    return result
}

internal fun normalizeParallax(source: Map<String, Any?>): WorldComponent {
    rejectUnknown(source, parallaxKeys, "parallax")
    val result = WorldComponent(type = "parallax")
    if (source.containsKey("factorX")) result.parallaxFactorX = finite(source["factorX"], "factorX")
    if (source.containsKey("factorY")) result.parallaxFactorY = finite(source["factorY"], "factorY")
    if (source.containsKey("factorZ")) result.parallaxFactorZ = finite(source["factorZ"], "factorZ")
    if (source.containsKey("enabled")) result.enabled = extraFlag(source["enabled"], "enabled") as Boolean
    return result
}

internal fun normalizeFollow(source: Map<String, Any?>): WorldComponent {
    rejectUnknown(source, followKeys, "follow")
    val result = WorldComponent(type = "follow", followSmooth = 0.15)
    if (source.containsKey("target")) result.followTarget = extraText(source["target"], "target")
    if (source.containsKey("smooth")) {
        val smooth = finite(source["smooth"], "smooth")
        positive(smooth, "smooth")
        result.followSmooth = smooth
    }
    if (source.containsKey("deadX")) result.followDeadX = finite(source["deadX"], "deadX")
    if (source.containsKey("deadY")) result.followDeadY = finite(source["deadY"], "deadY")
    if (source.containsKey("deadZ")) result.followDeadZ = finite(source["deadZ"], "deadZ")
    if (source.containsKey("enabled")) result.enabled = extraFlag(source["enabled"], "enabled") as Boolean
    return result
}


internal fun WorldComponent.trailPoints(): List<RibbonPoint> = ribbonSamples

internal fun lerpHex(start: String, end: String, t: Double): String {
    fun rgb(text: String): IntArray {
        val clean = text.removePrefix("#")
        val value = clean.toLongOrNull(16) ?: 0xffffff
        return intArrayOf(((value shr 16) and 255).toInt(), ((value shr 8) and 255).toInt(), (value and 255L).toInt())
    }
    val a = rgb(start); val b = rgb(end)
    val f = if (t < 0.0) 0.0 else if (t > 1.0) 1.0 else t
    val r = kotlin.math.round(a[0] + (b[0] - a[0]) * f).toInt()
    val g = kotlin.math.round(a[1] + (b[1] - a[1]) * f).toInt()
    val bl = kotlin.math.round(a[2] + (b[2] - a[2]) * f).toInt()
    return String.format("#%02x%02x%02x", r, g, bl)
}

internal fun GraphicsWorld.nodeOrThrowFixture(id: String): WorldNode {
    val node = nodes[id]
    if (node == null || node.removing) throw IllegalArgumentException("No graphics object with id '$id'.")
    return node
}

internal data class NavPolygon(
    val x: Double, val y: Double, val z: Double,
    val neighbors: List<Int>, var blocked: Boolean = false,
)
internal data class NavDoc(val cell: Double, val polygons: List<NavPolygon>)

internal data class TileSetAsset(
    val atlas: String = "", val frames: Map<Double, String> = emptyMap(), val solids: Set<Double> = emptySet(),
)

internal fun normalizeTilemap(source: Map<String, Any?>): WorldComponent {
    rejectUnknown(source, listOf("tileset", "cell", "columns", "rows", "data", "dataFile",
        "collision", "sortingLayer", "order", "enabled"), "tilemap")
    val result = WorldComponent(type = "tilemap")
    if (source.containsKey("tileset")) result.tileSet = extraText(source["tileset"], "tileset")
    if (source.containsKey("cell")) result.tileCell = finite(source["cell"], "cell").also { positive(it, "cell") }
    fun size(name: String): Int {
        val value = finite(source[name], name).also { positive(it, name) }
        if (value != floor(value)) throw IllegalArgumentException("$name must be an integer.")
        return value.toInt()
    }
    if (source.containsKey("columns")) result.tileColumns = size("columns")
    if (source.containsKey("rows")) result.tileRows = size("rows")
    if (source.containsKey("data")) {
        val list = source["data"] as? List<*> ?: throw IllegalArgumentException("data must be an array.")
        for (item in list) {
            val tile = finite(item, "data")
            if (tile != floor(tile)) throw IllegalArgumentException("data must be integers.")
            result.tileData.add(tile)
        }
    }
    if (source.containsKey("dataFile")) result.tileDataFile = extraText(source["dataFile"], "dataFile")
    if (source.containsKey("collision")) result.tileCollision = extraFlag(source["collision"], "collision")
    if (source.containsKey("sortingLayer")) result.sortingLayer = size("sortingLayer")
    if (source.containsKey("order")) result.order = finite(source["order"], "order")
    if (source.containsKey("enabled")) result.enabled = extraFlag(source["enabled"], "enabled")
    return result
}

internal data class WorldStats(
    val frameMs: Double, val scriptMs: Double, val fixedSteps: Int,
    val nodes: Int, val drawCalls: Int, val batches: Int,
)

internal data class PoolState(
    val template: Placement,
    val limit: Int,
    val members: MutableList<String> = ArrayList(),
)
