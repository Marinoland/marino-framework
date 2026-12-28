package org.marino.starter

import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin

internal data class Particle2d(
    var x: Double, var y: Double, val z: Double,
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

private fun spawnParticle(emitter: WorldComponent, pose: Pose) {
    while (emitter.particles.size >= emitter.particleMax) emitter.particles.removeAt(0)
    val offset = if (emitter.particleSpread == 0.0) 0.0
        else (emitter.particles.size % 5 - 2) * (emitter.particleSpread / 4)
    val angle = (emitter.particleAngle + offset) * Math.PI / 180
    emitter.particles.add(Particle2d(pose.x, pose.y, pose.z,
        cos(angle) * emitter.particleSpeed, sin(angle) * emitter.particleSpeed,
        0.0, emitter.particleLife, emitter.particleSize))
}

internal fun GraphicsWorld.emit(id: String, count: Double) {
    val node = nodeOrThrow(id, "emit")
    val emitter = node.components.firstOrNull { it.type == "particles" }
        ?: throw IllegalArgumentException("Graphics object '$id' has no particles.")
    val amount = min(max(floor(finite(count, "count")), 0.0), emitter.particleMax * 2.0).toInt()
    val pose = worldPose(node)
    repeat(amount) { spawnParticle(emitter, pose) }
}

internal fun GraphicsWorld.stepParticles(dt: Double) {
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        val emitter = node.components.firstOrNull { it.type == "particles" && it.enabled } ?: continue
        emitter.particleCredit += emitter.particleRate * dt
        val pose = worldPose(node)
        var spawned = 0
        while (emitter.particleCredit >= 1 && spawned < emitter.particleMax) {
            emitter.particleCredit -= 1
            spawned++
            spawnParticle(emitter, pose)
        }
        for (particle in emitter.particles) {
            particle.age += dt
            particle.x += particle.vx * dt
            particle.y += particle.vy * dt
        }
        emitter.particles.removeAll { it.age >= it.life }
    }
}
