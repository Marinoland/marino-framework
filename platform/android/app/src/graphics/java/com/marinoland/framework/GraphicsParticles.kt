package com.marinoland.framework

import kotlin.math.floor

internal data class Particle2d(
    var x: Double, var y: Double, var z: Double,
    val vx: Double, val vy: Double, var age: Double, val life: Double, val size: Double,
)

internal fun normalizeParticles(source: Map<String, Any?>): WorldComponent {
    rejectUnknown(source, listOf(
        "image", "frame", "rate", "life", "speed", "angle", "spread", "size", "sizeEnd",
        "color", "colorEnd", "max", "space", "sortingLayer", "order", "enabled",
    ), "particles")
    val result = WorldComponent(type = "particles", spaceName = "world")
    fun number(name: String) = finite(source[name], name)
    fun text(name: String) = source[name] as? String ?: throw IllegalArgumentException("$name must be a string.")
    fun whole(name: String): Int {
        val value = number(name)
        if (value != floor(value)) throw IllegalArgumentException("$name must be an integer.")
        return value.toInt()
    }
    if (source.containsKey("image")) result.image = text("image")
    if (source.containsKey("frame")) result.frame = text("frame")
    if (source.containsKey("rate")) result.particleRate = number("rate")
    if (source.containsKey("life")) result.particleLife = number("life").also { positive(it, "life") }
    if (source.containsKey("speed")) result.particleSpeed = number("speed")
    if (source.containsKey("angle")) result.particleAngle = number("angle")
    if (source.containsKey("spread")) result.particleSpread = number("spread")
    if (source.containsKey("size")) result.particleSize = number("size").also { positive(it, "size") }
    if (source.containsKey("sizeEnd")) result.particleSizeEnd = number("sizeEnd")
    if (source.containsKey("color")) result.color = hexColor(source["color"])
    if (source.containsKey("colorEnd")) result.particleColorEnd = hexColor(source["colorEnd"])
    if (source.containsKey("max")) result.particleMax = whole("max")
    if (result.particleMax !in 1..1024) throw IllegalArgumentException("max must be from 1 through 1024.")
    if (source.containsKey("space")) {
        val space = text("space")
        if (space != "screen" && space != "world") throw IllegalArgumentException("space must be \"screen\" or \"world\".")
        result.spaceName = space
    }
    if (source.containsKey("sortingLayer")) result.sortingLayer = whole("sortingLayer")
    if (source.containsKey("order")) result.order = whole("order").toDouble()
    if (source.containsKey("enabled")) result.enabled = source["enabled"] as? Boolean
        ?: throw IllegalArgumentException("enabled must be a boolean.")
    return result
}
