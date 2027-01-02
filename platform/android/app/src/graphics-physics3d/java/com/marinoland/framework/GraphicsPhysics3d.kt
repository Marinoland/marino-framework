package com.marinoland.framework

import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sqrt

private class Body3d(
    val node: WorldNode,
    val bodyPart: WorldComponent,
    val id: String,
    val motion: String,
    val shape: String,
    val layer: Int,
    val trigger: Boolean,
    var x: Double,
    var y: Double,
    var z: Double,
    var vx: Double,
    var vy: Double,
    var vz: Double,
    val radius: Double,
    val width: Double,
    val height: Double,
    val depth: Double,
    val bounce: Double,
    val mesh: Mesh3dData?,
)

private class Contact3d(
    val sphere: Body3d,
    val box: Body3d,
    val nx: Double,
    val ny: Double,
    val nz: Double,
    val pen: Double,
    val trigger: Boolean,
)

private fun storedDouble3(component: WorldComponent, name: String, fallback: Double): Double {
    val raw = component.stored[name] ?: return fallback
    val value = (raw as? Number)?.toDouble() ?: return fallback
    return if (value.isFinite()) value else fallback
}

private fun storedBool3(component: WorldComponent, name: String, fallback: Boolean): Boolean {
    val raw = component.stored[name] ?: return fallback
    return raw as? Boolean ?: fallback
}

private fun storedString3(component: WorldComponent, name: String, fallback: String): String {
    val raw = component.stored[name] ?: return fallback
    return raw as? String ?: fallback
}

private fun layerAllows3d(mask: Long, layer: Int): Boolean {
    if (layer < 0 || layer >= 32) return false
    return (mask and (1L shl layer)) != 0L
}

private fun GraphicsWorld.collectBodies3d(): ArrayList<Body3d> {
    val bodies = ArrayList<Body3d>()
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        val body = node.components.firstOrNull { it.type == "body3d" && it.enabled } ?: continue
        val box = node.components.firstOrNull { it.type == "box3d" && it.enabled }
        val sphere = node.components.firstOrNull { it.type == "sphere3d" && it.enabled }
        val capsule = node.components.firstOrNull { it.type == "capsule3d" && it.enabled }
        val mesh3 = node.components.firstOrNull { it.type == "mesh3d" && it.enabled }
        val terrain = node.components.firstOrNull { it.type == "terrain" && it.enabled }
        if (box == null && sphere == null && capsule == null && mesh3 == null && terrain == null) continue
        val material = node.components.firstOrNull { it.type == "material3d" && it.enabled }
        val pose = worldPose(node)
        var shape = if (sphere != null) "sphere" else "box"
        var radius = 0.0
        var width = 1.0
        var height = 1.0
        var depth = 1.0
        if (sphere != null) {
            radius = storedDouble3(sphere, "radius", 0.5)
            height = radius * 2
        } else if (capsule != null) {
            radius = storedDouble3(capsule, "radius", 0.4)
            width = radius * 2
            depth = radius * 2
            height = storedDouble3(capsule, "height", 2.0)
        } else if (box != null) {
            width = storedDouble3(box, "width", 1.0)
            height = storedDouble3(box, "height", 1.0)
            depth = storedDouble3(box, "depth", 1.0)
        }
        val trigger = (box != null && storedBool3(box, "trigger", false)) ||
            (sphere != null && storedBool3(sphere, "trigger", false)) ||
            (capsule != null && storedBool3(capsule, "trigger", false))
        var mesh: Mesh3dData? = null
        if (mesh3 != null || terrain != null) {
            shape = "mesh"
            val path = storedString3(mesh3 ?: terrain!!, "mesh", "")
            mesh = meshes3d[path]
        }
        val motion = storedString3(body, "motion", "dynamic")
        bodies.add(Body3d(
            node, body, node.id, motion, shape, node.layer, trigger,
            pose.x, pose.y, pose.z, body.physicsVx, body.physicsVy, body.physicsVz,
            radius, width, height, depth,
            material?.let { storedDouble3(it, "bounce", 0.0) } ?: 0.0,
            mesh,
        ))
    }
    return bodies
}

private fun boundsOf3d(body: Body3d): DoubleArray {
    if (body.shape == "mesh") {
        val mesh = body.mesh ?: return doubleArrayOf(body.x - 0.5, body.x + 0.5, body.y - 0.5, body.y + 0.5, body.z - 0.5, body.z + 0.5)
        return doubleArrayOf(mesh.minX, mesh.maxX, mesh.minY, mesh.maxY, mesh.minZ, mesh.maxZ)
    }
    val hz = if (body.depth != 0.0) body.depth / 2 else body.width / 2
    return doubleArrayOf(body.x - body.width / 2, body.x + body.width / 2,
        body.y - body.height / 2, body.y + body.height / 2,
        body.z - hz, body.z + hz)
}

private fun overlaps3(low: Double, high: Double, min: Double, max: Double): Boolean = high > min && low < max

private fun slideMove3d(x0: Double, y0: Double, z0: Double, radius: Double, height: Double,
                        dx: Double, dy: Double, dz: Double, solids: List<Body3d>): MoveResult3d {
    var x = x0; var y = y0; var z = z0
    val half = height / 2
    fun run(axis: Int, delta: Double): Double {
        if (delta == 0.0) return if (axis == 0) x else if (axis == 1) y else z
        var value = (if (axis == 0) x else if (axis == 1) y else z) + delta
        val dir = if (delta > 0) 1 else -1
        for (solid in solids) {
            val b = boundsOf3d(solid)
            if (axis == 0) {
                if (!overlaps3(y - half, y + half, b[2], b[3])) continue
                if (!overlaps3(z - radius, z + radius, b[4], b[5])) continue
                if (dir > 0 && x + radius <= b[1] + 1e-6) value = min(value, b[0] - radius)
                if (dir < 0 && x - radius >= b[0] - 1e-6) value = max(value, b[1] + radius)
            } else if (axis == 2) {
                if (!overlaps3(y - half, y + half, b[2], b[3])) continue
                if (!overlaps3(x - radius, x + radius, b[0], b[1])) continue
                if (dir > 0 && z + radius <= b[5] + 1e-6) value = min(value, b[4] - radius)
                if (dir < 0 && z - radius >= b[4] - 1e-6) value = max(value, b[5] + radius)
            } else {
                if (!overlaps3(x - radius, x + radius, b[0], b[1])) continue
                if (!overlaps3(z - radius, z + radius, b[4], b[5])) continue
                if (dir > 0 && y + half <= b[3] + 1e-6) value = min(value, b[2] - half)
                if (dir < 0 && y - half >= b[2] - 1e-6) value = max(value, b[3] + half)
            }
        }
        return value
    }
    x = run(0, dx)
    z = run(2, dz)
    val before = y
    val nextY = run(1, dy)
    val grounded = dy < 0 && nextY > before + dy - 1e-6 && nextY != before + dy
    y = nextY
    return MoveResult3d(x, y, z, grounded)
}

private fun pair3d(bodies: List<Body3d>): ArrayList<Contact3d> {
    val contacts = ArrayList<Contact3d>()
    for (left in bodies.indices) {
        for (right in left + 1 until bodies.size) {
            val a = bodies[left]; val b = bodies[right]
            if (a.motion != "dynamic" && b.motion != "dynamic") continue
            val sphere = if (a.shape == "sphere") a else if (b.shape == "sphere") b else null
            val box = if (a.shape == "box") a else if (b.shape == "box") b else null
            if (sphere == null || box == null) continue
            val hx = box.width / 2; val hy = box.height / 2
            val hz = (if (box.depth != 0.0) box.depth else box.width) / 2
            val cx = min(max(sphere.x, box.x - hx), box.x + hx)
            val cy = min(max(sphere.y, box.y - hy), box.y + hy)
            val cz = min(max(sphere.z, box.z - hz), box.z + hz)
            var dx = sphere.x - cx; var dy = sphere.y - cy; var dz = sphere.z - cz
            var dist = sqrt(dx * dx + dy * dy + dz * dz)
            if (dist >= sphere.radius) continue
            if (dist < 1e-8) { dy = 1.0; dist = 1.0 }
            contacts.add(Contact3d(sphere, box, dx / dist, dy / dist, dz / dist, sphere.radius - dist, sphere.trigger || box.trigger))
        }
    }
    contacts.sortWith(compareBy<Contact3d> { it.sphere.id }.thenBy { it.box.id })
    return contacts
}

private fun GraphicsWorld.stepCharacters3d(dt: Double) {
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node) || node.parentId.isNotEmpty()) continue
        val character = node.components.firstOrNull { it.type == "character3d" && it.enabled } ?: continue
        if (!storedBool3(character, "gravity", false)) continue
        character.physicsFall -= 9.81 * dt
        val bodies = collectBodies3d()
        val solids = bodies.filter { it.id != id && it.motion != "dynamic" && !it.trigger }
        val pose = worldPose(node)
        val radius = storedDouble3(character, "radius", 0.4)
        val height = storedDouble3(character, "height", 2.0)
        val moved = slideMove3d(pose.x, pose.y, pose.z, radius, height, 0.0, character.physicsFall * dt, 0.0, solids)
        node.pose.x = moved.x; node.pose.y = moved.y; node.pose.z = moved.z
        if (moved.grounded) character.physicsFall = 0.0
    }
}

internal fun GraphicsWorld.stepPhysics3d(dt: Double) {
    stepCharacters3d(dt)
    val bodies = collectBodies3d()
    if (bodies.isEmpty()) return
    for (body in bodies) {
        if (body.motion != "dynamic") continue
        body.vy += -9.81 * storedDouble3(body.bodyPart, "gravityScale", 1.0) * dt
        body.x += body.vx * dt; body.y += body.vy * dt; body.z += body.vz * dt
    }
    repeat(8) {
        for (c in pair3d(bodies)) {
            if (c.trigger) continue
            val dynamic = if (c.sphere.motion == "dynamic") c.sphere else c.box
            if (dynamic.motion != "dynamic") continue
            val rel = dynamic.vx * c.nx + dynamic.vy * c.ny + dynamic.vz * c.nz
            if (rel > 0) continue
            val bounce = max(c.sphere.bounce, c.box.bounce)
            val change = -(1.0 + bounce) * rel
            dynamic.vx += change * c.nx; dynamic.vy += change * c.ny; dynamic.vz += change * c.nz
        }
    }
    repeat(3) {
        for (c in pair3d(bodies)) {
            if (c.trigger || !(c.pen > 0.0)) continue
            val dynamic = if (c.sphere.motion == "dynamic") c.sphere else c.box
            if (dynamic.motion != "dynamic") continue
            dynamic.x += c.nx * c.pen; dynamic.y += c.ny * c.pen; dynamic.z += c.nz * c.pen
        }
    }
    for (body in bodies) {
        val node = body.node
        if (node.parentId.isNotEmpty()) continue
        node.pose.x = body.x; node.pose.y = body.y; node.pose.z = body.z
        body.bodyPart.physicsVx = body.vx; body.bodyPart.physicsVy = body.vy; body.bodyPart.physicsVz = body.vz
    }
}

internal fun GraphicsWorld.solverMove3d(id: String, dx: Double, dy: Double, dz: Double): MoveResult3d {
    val node = nodeOrThrow(id, "move3d")
    val character = node.components.firstOrNull { it.type == "character3d" && it.enabled }
        ?: throw IllegalArgumentException("Graphics object '$id' has no character3d.")
    if (!dx.isFinite()) throw IllegalArgumentException("dx must be a finite number.")
    if (!dy.isFinite()) throw IllegalArgumentException("dy must be a finite number.")
    if (!dz.isFinite()) throw IllegalArgumentException("dz must be a finite number.")
    val solids = collectBodies3d().filter { it.id != id && it.motion != "dynamic" && !it.trigger }
    val pose = worldPose(node)
    val moved = slideMove3d(pose.x, pose.y, pose.z, storedDouble3(character, "radius", 0.4),
        storedDouble3(character, "height", 2.0), dx, dy, dz, solids)
    if (node.parentId.isEmpty()) { node.pose.x = moved.x; node.pose.y = moved.y; node.pose.z = moved.z }
    return moved
}

private class RayHit3(val distance: Double, val nx: Double, val ny: Double, val nz: Double)

private fun rayTriangle3(positions: DoubleArray, ia: Int, ib: Int, ic: Int,
                         ox: Double, oy: Double, oz: Double, dx: Double, dy: Double, dz: Double): RayHit3? {
    val ax = positions[ia * 3]; val ay = positions[ia * 3 + 1]; val az = positions[ia * 3 + 2]
    val bx = positions[ib * 3]; val by = positions[ib * 3 + 1]; val bz = positions[ib * 3 + 2]
    val cx = positions[ic * 3]; val cy = positions[ic * 3 + 1]; val cz = positions[ic * 3 + 2]
    val abx = bx - ax; val aby = by - ay; val abz = bz - az
    val acx = cx - ax; val acy = cy - ay; val acz = cz - az
    val px = dy * acz - dz * acy; val py = dz * acx - dx * acz; val pz = dx * acy - dy * acx
    val det = abx * px + aby * py + abz * pz
    if (abs(det) < 1e-8) return null
    val inv = 1.0 / det
    val tx = ox - ax; val ty = oy - ay; val tz = oz - az
    val u = (tx * px + ty * py + tz * pz) * inv
    if (u < 0 || u > 1) return null
    val qx = ty * abz - tz * aby; val qy = tz * abx - tx * abz; val qz = tx * aby - ty * abx
    val v = (dx * qx + dy * qy + dz * qz) * inv
    if (v < 0 || u + v > 1) return null
    val distance = (acx * qx + acy * qy + acz * qz) * inv
    if (distance < 0) return null
    var nx = aby * acz - abz * acy
    var ny = abz * acx - abx * acz
    var nz = abx * acy - aby * acx
    val length = sqrt(nx * nx + ny * ny + nz * nz).let { if (it == 0.0) 1.0 else it }
    nx /= length; ny /= length; nz /= length
    return RayHit3(distance, nx, ny, nz)
}

private fun rayBox3(body: Body3d, ox: Double, oy: Double, oz: Double,
                    dx: Double, dy: Double, dz: Double): RayHit3? {
    val hx = body.width / 2; val hy = body.height / 2
    val hz = (if (body.depth != 0.0) body.depth else body.width) / 2
    val minB = doubleArrayOf(body.x - hx, body.y - hy, body.z - hz)
    val maxB = doubleArrayOf(body.x + hx, body.y + hy, body.z + hz)
    val origin = doubleArrayOf(ox, oy, oz)
    val dir = doubleArrayOf(dx, dy, dz)
    var near = 0.0; var far = Double.POSITIVE_INFINITY
    var nearAxis = 0; var nearSign = 1
    for (axis in 0..2) {
        if (abs(dir[axis]) < 1e-12) {
            if (origin[axis] < minB[axis] || origin[axis] > maxB[axis]) return null
            continue
        }
        var t1 = (minB[axis] - origin[axis]) / dir[axis]
        var t2 = (maxB[axis] - origin[axis]) / dir[axis]
        var sign = if (dir[axis] > 0) -1 else 1
        if (t1 > t2) { val swap = t1; t1 = t2; t2 = swap; sign = -sign }
        if (t1 > near) { near = t1; nearAxis = axis; nearSign = sign }
        far = min(far, t2)
        if (near > far) return null
    }
    if (far < 0) return null
    val normal = doubleArrayOf(0.0, 0.0, 0.0)
    normal[nearAxis] = nearSign.toDouble()
    return RayHit3(if (near >= 0) near else far, normal[0], normal[1], normal[2])
}

internal fun GraphicsWorld.solverRaycast3d(ox: Double, oy: Double, oz: Double, dx: Double, dy: Double, dz: Double,
                                     mask: Long): RaycastHit3d? {
    val length = sqrt(dx * dx + dy * dy + dz * dz)
    if (!(length > 0)) return null
    val dirX = dx / length; val dirY = dy / length; val dirZ = dz / length
    var best: RaycastHit3d? = null
    for (body in collectBodies3d()) {
        if (!layerAllows3d(mask, body.layer)) continue
        var hit: RayHit3? = null
        if (body.shape == "sphere") {
            val sx = ox - body.x; val sy = oy - body.y; val sz = oz - body.z
            val b = sx * dirX + sy * dirY + sz * dirZ
            val c = sx * sx + sy * sy + sz * sz - body.radius * body.radius
            val disc = b * b - c
            if (disc >= 0) {
                val root = sqrt(disc)
                val t = if (-b - root >= 0) -b - root else -b + root
                if (t >= 0) {
                    val hx = ox + dirX * t; val hy = oy + dirY * t; val hz = oz + dirZ * t
                    hit = RayHit3(t, (hx - body.x) / body.radius, (hy - body.y) / body.radius, (hz - body.z) / body.radius)
                }
            }
        } else if (body.shape == "mesh") {
            val mesh = body.mesh
            if (mesh != null) {
                var index = 0
                while (index + 2 < mesh.indices.size) {
                    val next = rayTriangle3(mesh.positions, mesh.indices[index], mesh.indices[index + 1],
                        mesh.indices[index + 2], ox, oy, oz, dirX, dirY, dirZ)
                    if (next != null && (hit == null || next.distance < hit!!.distance)) hit = next
                    index += 3
                }
            }
        } else {
            hit = rayBox3(body, ox, oy, oz, dirX, dirY, dirZ)
        }
        if (hit == null) continue
        if (best == null || hit.distance < best!!.distance) {
            best = RaycastHit3d(body.id, ox + dirX * hit.distance, oy + dirY * hit.distance,
                oz + dirZ * hit.distance, hit.nx, hit.ny, hit.nz, hit.distance)
        }
    }
    return best
}

internal fun GraphicsWorld.solverSetVelocity3d(id: String, vx: Double, vy: Double, vz: Double) {
    val node = nodeOrThrow(id, "velocity3d")
    val body = node.components.firstOrNull { it.type == "body3d" }
        ?: throw IllegalArgumentException("Graphics object '$id' has no body3d.")
    if (!vx.isFinite()) throw IllegalArgumentException("vx must be a finite number.")
    if (!vy.isFinite()) throw IllegalArgumentException("vy must be a finite number.")
    if (!vz.isFinite()) throw IllegalArgumentException("vz must be a finite number.")
    body.physicsVx = vx; body.physicsVy = vy; body.physicsVz = vz
}

internal fun GraphicsWorld.solverBodyState3d(id: String): BodyState3d {
    val node = nodeOrThrow(id, "body3d")
    val body = node.components.firstOrNull { it.type == "body3d" }
        ?: throw IllegalArgumentException("Graphics object '$id' has no body3d.")
    val pose = worldPose(node)
    return BodyState3d(pose.x, pose.y, pose.z, body.physicsVx, body.physicsVy, body.physicsVz)
}

internal fun installGraphicsPhysics3d() {
    PhysicsHooks.step3d = { world, dt -> world.stepPhysics3d(dt) }
    PhysicsHooks.setVelocity3d = { world, id, vx, vy, vz -> world.solverSetVelocity3d(id, vx, vy, vz) }
    PhysicsHooks.bodyState3d = { world, id -> world.solverBodyState3d(id) }
    PhysicsHooks.move3d = { world, id, dx, dy, dz -> world.solverMove3d(id, dx, dy, dz) }
    PhysicsHooks.raycast3d = { world, ox, oy, oz, dx, dy, dz, mask ->
        world.solverRaycast3d(ox, oy, oz, dx, dy, dz, mask)
    }
}
