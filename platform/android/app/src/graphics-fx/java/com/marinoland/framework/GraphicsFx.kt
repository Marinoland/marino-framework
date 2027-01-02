package com.marinoland.framework

import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin
import kotlin.math.sqrt

/* Particles, trails, ribbons, and lines. Absent when graphics-fx is excluded. */

private fun spawnParticle(emitter: WorldComponent, pose: Pose) {
    while (emitter.particles.size >= emitter.particleMax) emitter.particles.removeAt(0)
    val offset = if (emitter.particleSpread == 0.0) 0.0
        else (emitter.particles.size % 5 - 2) * (emitter.particleSpread / 4)
    val angle = (emitter.particleAngle + offset) * Math.PI / 180
    emitter.particles.add(Particle2d(pose.x, pose.y, pose.z,
        cos(angle) * emitter.particleSpeed, sin(angle) * emitter.particleSpeed,
        0.0, emitter.particleLife, emitter.particleSize))
}

internal fun GraphicsWorld.emitFx(id: String, count: Double) {
    val node = nodeOrThrow(id, "emit")
    val emitter = node.components.firstOrNull { it.type == "particles" }
        ?: throw IllegalArgumentException("Graphics object '$id' has no particles.")
    val amount = min(max(floor(finite(count, "count")), 0.0), emitter.particleMax * 2.0).toInt()
    val pose = worldPose(node)
    repeat(amount) { spawnParticle(emitter, pose) }
}

internal fun GraphicsWorld.stepParticlesFx(dt: Double) {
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

private fun rotateEuler(x: Double, y: Double, z: Double, rx: Double, ry: Double, rz: Double): DoubleArray {
    var px = x; var py = y; var pz = z
    if (rz != 0.0) {
        val c = kotlin.math.cos(rz * Math.PI / 180.0); val s = kotlin.math.sin(rz * Math.PI / 180.0)
        val nx = px * c - py * s; val ny = px * s + py * c
        px = nx; py = ny
    }
    if (ry != 0.0) {
        val c = kotlin.math.cos(ry * Math.PI / 180.0); val s = kotlin.math.sin(ry * Math.PI / 180.0)
        val nx = px * c + pz * s; val nz = -px * s + pz * c
        px = nx; pz = nz
    }
    if (rx != 0.0) {
        val c = kotlin.math.cos(rx * Math.PI / 180.0); val s = kotlin.math.sin(rx * Math.PI / 180.0)
        val ny = py * c - pz * s; val nz = py * s + pz * c
        py = ny; pz = nz
    }
    return doubleArrayOf(px, py, pz)
}

internal fun GraphicsWorld.ribbonSegmentsFx(id: String): List<RibbonSegment> {
    val node = nodes[id] ?: throw IllegalArgumentException("No graphics object with id '$id'.")
    val component = node.components.firstOrNull { (it.type == "line" || it.type == "trail") && it.enabled }
        ?: return emptyList()
    val pose = worldPose(node)
    val raw = if (component.type == "trail") component.ribbonSamples.map { RibbonPoint(it.x, it.y, it.z, it.age) }
    else component.ribbonPoints.map {
        val turned = rotateEuler(it.x * pose.scaleX, it.y * pose.scaleY, it.z * pose.scaleZ,
            pose.rotationX, pose.rotationY, pose.rotationZ)
        RibbonPoint(pose.x + turned[0], pose.y + turned[1], pose.z + turned[2])
    }
    val points = ArrayList<RibbonPoint>()
    for (point in raw) {
        if (points.isEmpty()) {
            points.add(point)
            continue
        }
        val prev = points.last()
        if (abs(point.x - prev.x) + abs(point.y - prev.y) + abs(point.z - prev.z) >= 1e-12) points.add(point)
    }
    if (points.size < 2) return emptyList()
    val camera = cameras().firstOrNull() ?: CameraView(0.0, 1.2, 3.4, 0.0, 0.0, 0.0, 45.0)
    val sides = ArrayList<DoubleArray>()
    for (i in 0 until points.size - 1) {
        val a = points[i]; val b = points[i + 1]
        val dx = b.x - a.x; val dy = b.y - a.y; val dz = b.z - a.z
        val ortho = camera.projection == "orthographic"
        val vx = if (ortho) camera.x - camera.targetX else camera.x - (a.x + b.x) / 2.0
        val vy = if (ortho) camera.y - camera.targetY else camera.y - (a.y + b.y) / 2.0
        val vz = if (ortho) camera.z - camera.targetZ else camera.z - (a.z + b.z) / 2.0
        var sx = dy * vz - dz * vy
        var sy = dz * vx - dx * vz
        var sz = dx * vy - dy * vx
        val len = sqrt(sx * sx + sy * sy + sz * sz)
        if (len < 1e-12) { sx = 0.0; sy = 0.0; sz = 0.0 } else { sx /= len; sy /= len; sz /= len }
        sides.add(doubleArrayOf(sx, sy, sz))
    }
    fun join(index: Int, side: DoubleArray): DoubleArray {
        val zero = side[0] == 0.0 && side[1] == 0.0 && side[2] == 0.0
        val other = if (index > 0 && (sides[index - 1][0] != 0.0 || sides[index - 1][1] != 0.0 || sides[index - 1][2] != 0.0)) sides[index - 1] else side
        val next = if (index < sides.size && (sides[index][0] != 0.0 || sides[index][1] != 0.0 || sides[index][2] != 0.0)) sides[index] else side
        val sx = other[0] + next[0]; val sy = other[1] + next[1]; val sz = other[2] + next[2]
        val len = sqrt(sx * sx + sy * sy + sz * sz)
        if (len < 1e-12) return doubleArrayOf(side[0] * component.ribbonWidth, side[1] * component.ribbonWidth, side[2] * component.ribbonWidth)
        val ux = sx / len; val uy = sy / len; val uz = sz / len
        val dot = ux * side[0] + uy * side[1] + uz * side[2]
        val scale = component.ribbonWidth / max(0.25, dot)
        return doubleArrayOf(ux * scale, uy * scale, uz * scale)
    }
    val result = ArrayList<RibbonSegment>()
    for (i in 0 until sides.size) {
        val side = sides[i]
        if (side[0] == 0.0 && side[1] == 0.0 && side[2] == 0.0) continue
        val a = points[i]; val b = points[i + 1]
        val startDown = join(i, side)
        val endDown = join(i + 1, side)
        val x = a.x - startDown[0] * 0.5
        val y = a.y - startDown[1] * 0.5
        val z = a.z - startDown[2] * 0.5
        val rx = (b.x - endDown[0] * 0.5) - x
        val ry = (b.y - endDown[1] * 0.5) - y
        val rz = (b.z - endDown[2] * 0.5) - z
        result.add(RibbonSegment("$id#${component.type}$i", x, y, z, rx, ry, rz,
            startDown[0], startDown[1], startDown[2], endDown[0], endDown[1], endDown[2],
            component.ribbonWidth, component.color))
    }
    return result
}

internal fun GraphicsWorld.stepTrails() {
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        val pose = worldPose(node)
        val trail = node.components.firstOrNull { it.type == "trail" && it.enabled } ?: continue
        val next = ArrayList<RibbonPoint>()
        for (sample in trail.ribbonSamples) {
            sample.age += frameDt
            if (sample.age <= trail.ribbonTime) next.add(sample)
        }
        next.add(RibbonPoint(pose.x, pose.y, pose.z))
        while (next.size > trail.ribbonLength) next.removeAt(0)
        trail.ribbonSamples = next
    }
}

internal fun installGraphicsFx() {
    SimHooks.emit = { world, id, count -> world.emitFx(id, count) }
    SimHooks.stepParticles = { world, dt -> world.stepParticlesFx(dt) }
    SimHooks.ribbonSegments = { world, id -> world.ribbonSegmentsFx(id) }
    SimHooks.stepTrails = { world -> world.stepTrails() }
}
