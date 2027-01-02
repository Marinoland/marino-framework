package com.marinoland.framework

import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin
import kotlin.math.sqrt

private class Body2d(
    val node: WorldNode,
    val bodyPart: WorldComponent,
    val id: String,
    val motion: String,
    val layer: Int,
    val circle: Boolean,
    val trigger: Boolean,
    val freezeRotation: Boolean,
    var x: Double,
    var y: Double,
    var rotation: Double,
    var vx: Double,
    var vy: Double,
    var av: Double,
    val mass: Double,
    val gravityScale: Double,
    val radius: Double,
    val width: Double,
    val height: Double,
    val friction: Double,
    val bounce: Double,
)

private class Contact2d(
    val a: Body2d,
    val b: Body2d,
    val nx: Double,
    val ny: Double,
    val overlap: Double,
    val px: Double,
    val py: Double,
    val trigger: Boolean,
    val friction: Double,
    val bounce: Double,
)

private class Joint2d(
    val id: String,
    val other: String,
    val hinge: Boolean,
    val minDist: Double,
    val maxDist: Double,
    val anchorX: Double,
    val anchorY: Double,
    val hasLimits: Boolean,
    val lower: Double,
    val upper: Double,
)

private class SweepHit2d(val distance: Double, val nx: Double, val ny: Double)
private class Manifold2d(
    val nx: Double,
    val ny: Double,
    val overlap: Double,
    val px: Double,
    val py: Double,
)

internal fun normalizePhysics2d(source: Map<String, Any?>, type: String): WorldComponent {
    val fields = when (type) {
        "body2d" -> listOf("motion", "mass", "gravityScale", "freezeRotation", "enabled")
        "box2d" -> listOf("width", "height", "trigger", "enabled")
        "circle2d" -> listOf("radius", "trigger", "enabled")
        else -> listOf("radius", "height", "step", "slope", "enabled")
    }
    rejectUnknown(source, fields, type)
    val component = WorldComponent(type = type)
    fun boolean(name: String): Boolean = source[name] as? Boolean
        ?: throw IllegalArgumentException("$name must be a boolean.")
    fun positiveValue(name: String): Double {
        val value = finite(source[name], name)
        positive(value, name)
        return value
    }
    if (source.containsKey("enabled")) component.enabled = boolean("enabled")
    if (type == "body2d") {
        if (source.containsKey("motion")) {
            val motion = source["motion"] as? String ?: throw IllegalArgumentException("motion must be a string.")
            if (motion !in listOf("static", "kinematic", "dynamic")) throw IllegalArgumentException("motion is invalid.")
            component.physicsMotion = motion
        }
        if (source.containsKey("mass")) component.physicsMass = positiveValue("mass")
        if (source.containsKey("gravityScale")) component.physicsGravityScale = finite(source["gravityScale"], "gravityScale")
        if (source.containsKey("freezeRotation")) component.physicsFreezeRotation = boolean("freezeRotation")
    } else {
        if (type == "character2d") {
            component.physicsRadius = 0.5
            component.physicsHeight = 1.0
        }
        if (source.containsKey("width")) component.physicsWidth = positiveValue("width")
        if (source.containsKey("height")) component.physicsHeight = positiveValue("height")
        if (source.containsKey("radius")) component.physicsRadius = positiveValue("radius")
        if (source.containsKey("trigger")) component.physicsTrigger = boolean("trigger")
        if (source.containsKey("step")) component.physicsStep = finite(source["step"], "step")
        if (source.containsKey("slope")) component.physicsSlope = finite(source["slope"], "slope")
    }
    return component
}

private fun storedNumber(component: WorldComponent, name: String): Double? {
    val raw = component.stored[name] ?: return null
    val num = (raw as? Number)?.toDouble() ?: return null
    return if (num.isFinite()) num else null
}

private fun storedString(component: WorldComponent, name: String, fallback: String): String {
    val raw = component.stored[name] ?: return fallback
    return raw as? String ?: fallback
}

private fun invMass2d(body: Body2d): Double {
    if (body.motion != "dynamic") return 0.0
    return if (body.mass > 0.0) 1.0 / body.mass else 0.0
}

private fun inertia2d(body: Body2d): Double {
    if (body.motion != "dynamic" || body.freezeRotation) return 0.0
    return if (body.circle) {
        body.mass * body.radius * body.radius * 0.5
    } else {
        body.mass * (body.width * body.width + body.height * body.height) / 12.0
    }
}

private fun GraphicsWorld.layersCollide2d(left: Int, right: Int): Boolean {
    val matrix = physicsMatrix2d ?: return true
    if (left < 0 || left >= 32 || right < 0 || right >= 32) return false
    return matrix[left][right] == '1' && matrix[right][left] == '1'
}

private fun layerVisible2d(mask: Long, layer: Int): Boolean {
    if (layer < 0 || layer >= 32) return false
    return (mask and (1L shl layer)) != 0L
}

private fun circleCircle2d(a: Body2d, b: Body2d): Manifold2d? {
    val dx = b.x - a.x
    val dy = b.y - a.y
    val distance = hypot(dx, dy)
    val limit = a.radius + b.radius
    if (distance >= limit) return null
    if (distance < 1e-8) {
        return Manifold2d(1.0, 0.0, limit, a.x + a.radius, a.y)
    }
    val nx = dx / distance
    val ny = dy / distance
    return Manifold2d(nx, ny, limit - distance, a.x + nx * a.radius, a.y + ny * a.radius)
}

private fun circleBox2d(circle: Body2d, box: Body2d): Manifold2d? {
    val hw = box.width * 0.5
    val hh = box.height * 0.5
    val minX = box.x - hw
    val maxX = box.x + hw
    val minY = box.y - hh
    val maxY = box.y + hh
    val cx = min(max(circle.x, minX), maxX)
    val cy = min(max(circle.y, minY), maxY)
    val dx = circle.x - cx
    val dy = circle.y - cy
    val inside = circle.x > minX && circle.x < maxX && circle.y > minY && circle.y < maxY
    if (!inside) {
        val distance = hypot(dx, dy)
        if (distance >= circle.radius) return null
        if (distance < 1e-8) {
            return Manifold2d(0.0, 1.0, circle.radius, cx, cy)
        }
        return Manifold2d(dx / distance, dy / distance, circle.radius - distance, cx, cy)
    }
    val left = circle.x - minX
    val right = maxX - circle.x
    val bottom = circle.y - minY
    val top = maxY - circle.y
    val depth = min(min(left, right), min(bottom, top))
    return when (depth) {
        left -> Manifold2d(-1.0, 0.0, circle.radius + depth, minX, circle.y)
        right -> Manifold2d(1.0, 0.0, circle.radius + depth, maxX, circle.y)
        bottom -> Manifold2d(0.0, -1.0, circle.radius + depth, circle.x, minY)
        else -> Manifold2d(0.0, 1.0, circle.radius + depth, circle.x, maxY)
    }
}

private fun boxBox2d(a: Body2d, b: Body2d): Manifold2d? {
    val ahw = a.width * 0.5
    val ahh = a.height * 0.5
    val bhw = b.width * 0.5
    val bhh = b.height * 0.5
    val dx = b.x - a.x
    val dy = b.y - a.y
    val ox = ahw + bhw - abs(dx)
    val oy = ahh + bhh - abs(dy)
    if (ox <= 0.0 || oy <= 0.0) return null
    val nx: Double
    val ny: Double
    val overlap: Double
    if (ox < oy) {
        overlap = ox
        nx = if (dx >= 0.0) 1.0 else -1.0
        ny = 0.0
    } else {
        overlap = oy
        nx = 0.0
        ny = if (dy >= 0.0) 1.0 else -1.0
    }
    val minX = max(a.x - ahw, b.x - bhw)
    val maxX = min(a.x + ahw, b.x + bhw)
    val minY = max(a.y - ahh, b.y - bhh)
    val maxY = min(a.y + ahh, b.y + bhh)
    return Manifold2d(nx, ny, overlap, (minX + maxX) * 0.5, (minY + maxY) * 0.5)
}

private fun contactOf2d(a: Body2d, b: Body2d): Manifold2d? {
    if (a.circle && b.circle) return circleCircle2d(a, b)
    if (a.circle && !b.circle) {
        val m = circleBox2d(a, b) ?: return null
        return Manifold2d(-m.nx, -m.ny, m.overlap, m.px, m.py)
    }
    if (!a.circle && b.circle) return circleBox2d(b, a)
    return boxBox2d(a, b)
}

private fun GraphicsWorld.collectBodies2d(): ArrayList<Body2d> {
    val bodies = ArrayList<Body2d>()
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        val body = node.components.firstOrNull { it.type == "body2d" && it.enabled } ?: continue
        val box = node.components.firstOrNull { it.type == "box2d" && it.enabled }
        val circle = node.components.firstOrNull { it.type == "circle2d" && it.enabled }
        if (box == null && circle == null) continue
        val material = node.components.firstOrNull { it.type == "material2d" && it.enabled }
        val character = node.components.firstOrNull { it.type == "character2d" && it.enabled }
        val pose = worldPose(node)
        val motion = if (character != null) "kinematic" else body.physicsMotion
        val mass = if (body.physicsMass > 0.0) body.physicsMass else 1.0
        val radius = if (circle != null && !circle.physicsRadius.isNaN()) circle.physicsRadius else 0.5
        val width = if (box != null && !box.physicsWidth.isNaN()) box.physicsWidth else 1.0
        val height = if (box != null && !box.physicsHeight.isNaN()) box.physicsHeight else 1.0
        val friction = if (material != null) storedNumber(material, "friction") ?: 0.2 else 0.2
        val bounce = if (material != null) storedNumber(material, "bounce") ?: 0.0 else 0.0
        val trigger = (circle?.physicsTrigger == true) || (box?.physicsTrigger == true)
        bodies.add(
            Body2d(
                node = node,
                bodyPart = body,
                id = node.id,
                motion = motion,
                layer = node.layer,
                circle = circle != null,
                trigger = trigger,
                freezeRotation = body.physicsFreezeRotation,
                x = pose.x,
                y = pose.y,
                rotation = node.pose.rotation,
                vx = body.physicsVx,
                vy = body.physicsVy,
                av = body.physicsAngularVelocity,
                mass = mass,
                gravityScale = body.physicsGravityScale,
                radius = radius,
                width = width,
                height = height,
                friction = friction,
                bounce = bounce,
            ),
        )
    }
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
            for (map in node.components) {
            if (map.type != "tilemap" || !map.enabled || !map.tileCollision) continue
            val solids = tilesets[map.tileSet]?.solids ?: continue
            val pose = worldPose(node)
            if (solids.isEmpty()) continue
            for (row in 0 until map.tileRows) {
                var start = -1
                for (column in 0..map.tileColumns) {
                    val index = row * map.tileColumns + column
                    val tile = if (column < map.tileColumns && index < map.tileData.size) map.tileData[index] else 0.0
                    val blocked = column < map.tileColumns && solids.contains(tile)
                    if (blocked && start < 0) start = column
                    if (!blocked && start >= 0) {
                        val span = column - start
                        bodies.add(
                            Body2d(
                                node = node, bodyPart = map, id = "~tile:${node.id}:$row:$start",
                                motion = "static", layer = 0, circle = false, trigger = false,
                                freezeRotation = true, x = pose.x + (start + span / 2.0) * map.tileCell,
                                y = pose.y + (row + 0.5) * map.tileCell, rotation = 0.0,
                                vx = 0.0, vy = 0.0, av = 0.0, mass = 0.0, gravityScale = 0.0,
                                radius = 0.0, width = span * map.tileCell, height = map.tileCell,
                                friction = 0.2, bounce = 0.0,
                            ),
                        )
                        start = -1
                    }
                }
            }
        }
    }
    return bodies
}

private fun GraphicsWorld.collectJoints2d(): ArrayList<Joint2d> {
    val joints = ArrayList<Joint2d>()
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        for (part in node.components) {
            if (!part.enabled) continue
            if (part.type != "distance2d" && part.type != "hinge2d") continue
            val other = storedString(part, "other", "")
            val target = if (other.isNotEmpty()) nodes[other] else null
            if (target == null || target.removing) {
                throw IllegalArgumentException("Joint '${node.id}' is missing '$other'.")
            }
            val lower = storedNumber(part, "lower")
            val upper = storedNumber(part, "upper")
            joints.add(
                Joint2d(
                    id = node.id,
                    other = other,
                    hinge = part.type == "hinge2d",
                    minDist = storedNumber(part, "min") ?: 0.0,
                    maxDist = storedNumber(part, "max") ?: 1.0,
                    anchorX = storedNumber(part, "anchorX") ?: 0.0,
                    anchorY = storedNumber(part, "anchorY") ?: 0.0,
                    hasLimits = lower != null && upper != null,
                    lower = lower ?: 0.0,
                    upper = upper ?: 0.0,
                ),
            )
        }
    }
    return joints
}

private fun GraphicsWorld.pairContacts2d(bodies: List<Body2d>): ArrayList<Contact2d> {
    val contacts = ArrayList<Contact2d>()
    val ordered = bodies.sortedBy { it.id }
    for (i in ordered.indices) {
        val a = ordered[i]
        for (j in i + 1 until ordered.size) {
            val b = ordered[j]
            if (!layersCollide2d(a.layer, b.layer)) continue
            if (a.motion != "dynamic" && b.motion != "dynamic" && !a.trigger && !b.trigger) continue
            val m = contactOf2d(a, b) ?: continue
            contacts.add(
                Contact2d(
                    a = a,
                    b = b,
                    nx = m.nx,
                    ny = m.ny,
                    overlap = m.overlap,
                    px = m.px,
                    py = m.py,
                    trigger = a.trigger || b.trigger,
                    friction = (a.friction + b.friction) * 0.5,
                    bounce = max(a.bounce, b.bounce),
                ),
            )
        }
    }
    return contacts
}

private fun applyImpulse2d(body: Body2d, jx: Double, jy: Double, px: Double, py: Double) {
    val inv = invMass2d(body)
    if (inv == 0.0) return
    body.vx += jx * inv
    body.vy += jy * inv
    val inertia = inertia2d(body)
    if (inertia > 0.0) {
        val rx = px - body.x
        val ry = py - body.y
        body.av += (rx * jy - ry * jx) / inertia
    }
}

private fun dampJoint2d(bodies: List<Body2d>, joint: Joint2d) {
    if (joint.hinge) return
    val a = bodies.firstOrNull { it.id == joint.id } ?: return
    val b = bodies.firstOrNull { it.id == joint.other } ?: return
    val dx = b.x - a.x
    val dy = b.y - a.y
    val distance = hypot(dx, dy)
    if (!(distance > 1e-8)) return
    val nx = dx / distance
    val ny = dy / distance
    val closing = (b.vx - a.vx) * nx + (b.vy - a.vy) * ny
    val stretched = distance > joint.maxDist - 1e-4 && closing > 0.0
    val crushed = distance < joint.minDist + 1e-4 && closing < 0.0
    if (!stretched && !crushed) return
    val invA = invMass2d(a)
    val invB = invMass2d(b)
    val total = invA + invB
    if (total == 0.0) return
    val impulse = closing / total
    a.vx += nx * impulse * invA
    a.vy += ny * impulse * invA
    b.vx -= nx * impulse * invB
    b.vy -= ny * impulse * invB
}

private fun correctJoint2d(bodies: List<Body2d>, joint: Joint2d) {
    val a = bodies.firstOrNull { it.id == joint.id } ?: return
    val b = bodies.firstOrNull { it.id == joint.other } ?: return
    val invA = invMass2d(a)
    val invB = invMass2d(b)
    val total = invA + invB
    if (total == 0.0) return
    if (!joint.hinge) {
        val dx = b.x - a.x
        val dy = b.y - a.y
        val distance = hypot(dx, dy)
        if (!(distance > 1e-8)) return
        val error = when {
            distance > joint.maxDist -> distance - joint.maxDist
            distance < joint.minDist -> distance - joint.minDist
            else -> 0.0
        }
        if (abs(error) <= 1e-8) return
        val nx = dx / distance
        val ny = dy / distance
        val share = error / total
        a.x += nx * share * invA
        a.y += ny * share * invA
        b.x -= nx * share * invB
        b.y -= ny * share * invB
        return
    }
    val angle = a.rotation * PI / 180.0
    val ax = a.x + joint.anchorX * cos(angle) - joint.anchorY * sin(angle)
    val ay = a.y + joint.anchorX * sin(angle) + joint.anchorY * cos(angle)
    val dx = b.x - ax
    val dy = b.y - ay
    a.x += dx * (invA / total)
    a.y += dy * (invA / total)
    b.x -= dx * (invB / total)
    b.y -= dy * (invB / total)
    if (!joint.hasLimits) return
    var relative = b.rotation - a.rotation
    while (relative > 180.0) relative -= 360.0
    while (relative < -180.0) relative += 360.0
    val fix = when {
        relative < joint.lower -> joint.lower - relative
        relative > joint.upper -> joint.upper - relative
        else -> 0.0
    }
    if (fix == 0.0) return
    val ia = inertia2d(a)
    val ib = inertia2d(b)
    val invI = (if (ia > 0.0) 1.0 / ia else 0.0) + (if (ib > 0.0) 1.0 / ib else 0.0)
    if (!(invI > 0.0)) return
    val share = (fix * PI / 180.0) / invI
    if (ia > 0.0) a.rotation -= (share / ia) * 180.0 / PI
    if (ib > 0.0) b.rotation += (share / ib) * 180.0 / PI
}

private fun sweepOne2d(
    x: Double,
    y: Double,
    dirX: Double,
    dirY: Double,
    radius: Double,
    obstacle: Body2d,
): SweepHit2d? {
    if (obstacle.circle) {
        val fx = obstacle.x - x
        val fy = obstacle.y - y
        val limit = radius + obstacle.radius
        val a = dirX * dirX + dirY * dirY
        val b = -2.0 * (fx * dirX + fy * dirY)
        val c = fx * fx + fy * fy - limit * limit
        val disc = b * b - 4.0 * a * c
        if (disc < 0.0 || a == 0.0) return null
        val root = sqrt(disc)
        val t0 = (-b - root) / (2.0 * a)
        val t1 = (-b + root) / (2.0 * a)
        val t = if (t0 >= 0.0) t0 else t1
        if (!(t >= 0.0)) return null
        return SweepHit2d(t, (x + dirX * t - obstacle.x) / limit, (y + dirY * t - obstacle.y) / limit)
    }
    var tMin = 0.0
    var tMax = Double.POSITIVE_INFINITY
    var nx = 0.0
    var ny = 0.0
    for (axis in 0..1) {
        val origin = if (axis == 0) x else y
        val dir = if (axis == 0) dirX else dirY
        val center = if (axis == 0) obstacle.x else obstacle.y
        val half = (if (axis == 0) obstacle.width else obstacle.height) * 0.5 + radius
        val sMin = center - half
        val sMax = center + half
        if (abs(dir) < 1e-12) {
            if (origin < sMin || origin > sMax) return null
            continue
        }
        var t1 = (sMin - origin) / dir
        var t2 = (sMax - origin) / dir
        var enterN = if (dir > 0.0) -1.0 else 1.0
        if (t1 > t2) {
            val swap = t1
            t1 = t2
            t2 = swap
            enterN = -enterN
        }
        if (t1 > tMin) {
            tMin = t1
            nx = if (axis == 0) enterN else 0.0
            ny = if (axis == 1) enterN else 0.0
        }
        if (t2 < tMax) tMax = t2
        if (tMin > tMax) return null
    }
    if (!(tMin >= 0.0) || !tMin.isFinite()) return null
    return SweepHit2d(tMin, nx, ny)
}

private fun GraphicsWorld.sweepCircle2d(
    body: Body2d,
    dx: Double,
    dy: Double,
    bodies: List<Body2d>,
): Body2d? {
    val length = hypot(dx, dy)
    if (!(length > 0.0)) return null
    val dirX = dx / length
    val dirY = dy / length
    var bestDist = Double.POSITIVE_INFINITY
    var bestNx = 0.0
    var bestNy = 0.0
    var hitBody: Body2d? = null
    for (obs in bodies) {
        if (obs === body || obs.motion == "dynamic" || obs.trigger || !layersCollide2d(body.layer, obs.layer)) {
            continue
        }
        val hit = sweepOne2d(body.x, body.y, dirX, dirY, body.radius, obs) ?: continue
        if (hit.distance <= length && hit.distance < bestDist) {
            bestDist = hit.distance
            bestNx = hit.nx
            bestNy = hit.ny
            hitBody = obs
        }
    }
    if (hitBody == null) {
        body.x += dx
        body.y += dy
        return null
    }
    val travel = max(0.0, bestDist - 1e-4)
    body.x += dirX * travel
    body.y += dirY * travel
    val remain = length - travel
    val dot = dirX * bestNx + dirY * bestNy
    val tx = dirX - bestNx * dot
    val ty = dirY - bestNy * dot
    val tangent = hypot(tx, ty)
    if (tangent > 1e-8) {
        body.x += (tx / tangent) * remain
        body.y += (ty / tangent) * remain
    }
    val into = body.vx * bestNx + body.vy * bestNy
    if (into < 0.0) {
        body.vx -= into * bestNx
        body.vy -= into * bestNy
    }
    return hitBody
}

private fun canonicalContactKey(left: String, right: String, trigger: Boolean): ContactKey2d {
    return if (left <= right) ContactKey2d(left, right, trigger) else ContactKey2d(right, left, trigger)
}

private fun GraphicsWorld.queueContact2d(targetId: String, otherId: String, type: String, dt: Double) {
    val node = nodes[targetId] ?: return
    if (node.removing) return
    for (component in node.components) {
        if (!component.enabled || component.type != "script") continue
        val source = component.actions[type] ?: continue
        calls.add(eventCall(source, false, type, targetId, component.fields, value = otherId, dtOverride = dt))
    }
}

internal fun GraphicsWorld.hasDynamicBody2d(): Boolean {
    return order.any { id ->
        val node = nodes[id] ?: return@any false
        if (node.removing || !active(node)) return@any false
        node.components.any { it.type == "body2d" && it.enabled && it.physicsMotion == "dynamic" }
    }
}

internal fun GraphicsWorld.stepPhysics2d(dt: Double) {
    val bodies = collectBodies2d()
    if (bodies.isEmpty()) return
    val joints = collectJoints2d()
    val next = LinkedHashSet<ContactKey2d>()
    for (body in bodies) {
        if (body.motion != "dynamic") continue
        body.vx += gravityX2d * body.gravityScale * dt
        body.vy += gravityY2d * body.gravityScale * dt
        val dx = body.vx * dt
        val dy = body.vy * dt
        if (body.circle && !body.trigger && hypot(dx, dy) > body.radius) {
            val hit = sweepCircle2d(body, dx, dy, bodies)
            if (hit != null) next.add(canonicalContactKey(body.id, hit.id, false))
        } else {
            body.x += dx
            body.y += dy
        }
        if (!body.freezeRotation) body.rotation += (body.av * dt * 180.0) / PI
    }
    repeat(8) {
        val contacts = pairContacts2d(bodies)
        for (c in contacts) {
            if (c.trigger) continue
            val rax = c.px - c.a.x
            val ray = c.py - c.a.y
            val rbx = c.px - c.b.x
            val rby = c.py - c.b.y
            val rvx = (c.b.vx - c.b.av * rby) - (c.a.vx - c.a.av * ray)
            val rvy = (c.b.vy + c.b.av * rbx) - (c.a.vy + c.a.av * rax)
            val closing = -(rvx * c.nx + rvy * c.ny)
            if (closing <= 0.0) continue
            val bounce = if (closing > 1.0) c.bounce else 0.0
            val invA = invMass2d(c.a)
            val invB = invMass2d(c.b)
            val ia = inertia2d(c.a)
            val ib = inertia2d(c.b)
            val crossA = rax * c.ny - ray * c.nx
            val crossB = rbx * c.ny - rby * c.nx
            val denom = invA + invB +
                (if (ia > 0.0) (crossA * crossA) / ia else 0.0) +
                (if (ib > 0.0) (crossB * crossB) / ib else 0.0)
            if (!(denom > 0.0)) continue
            val impulse = (bounce + 1.0) * closing / denom
            val jx = c.nx * impulse
            val jy = c.ny * impulse
            applyImpulse2d(c.a, -jx, -jy, c.px, c.py)
            applyImpulse2d(c.b, jx, jy, c.px, c.py)
            val along = rvx * c.nx + rvy * c.ny
            val tx = rvx - c.nx * along
            val ty = rvy - c.ny * along
            val tangent = hypot(tx, ty)
            if (tangent > 1e-8) {
                val maxF = tangent / denom
                val f = min(c.friction * impulse, maxF)
                val fx = (-tx / tangent) * f
                val fy = (-ty / tangent) * f
                applyImpulse2d(c.a, -fx, -fy, c.px, c.py)
                applyImpulse2d(c.b, fx, fy, c.px, c.py)
            }
        }
        for (joint in joints) dampJoint2d(bodies, joint)
    }
    repeat(3) {
        val contacts = pairContacts2d(bodies)
        for (c in contacts) {
            if (c.trigger || c.overlap <= 0.0) continue
            val invA = invMass2d(c.a)
            val invB = invMass2d(c.b)
            val total = invA + invB
            if (total == 0.0) continue
            val share = c.overlap / total
            c.a.x -= c.nx * share * invA
            c.a.y -= c.ny * share * invA
            c.b.x += c.nx * share * invB
            c.b.y += c.ny * share * invB
        }
        for (joint in joints) correctJoint2d(bodies, joint)
    }
    for (body in bodies) {
        if (body.node.parentId.isEmpty()) {
            body.node.pose.x = body.x
            body.node.pose.y = body.y
            body.node.pose.rotation = body.rotation
        }
        body.bodyPart.physicsVx = body.vx
        body.bodyPart.physicsVy = body.vy
        body.bodyPart.physicsAngularVelocity = body.av
    }
    for (c in pairContacts2d(bodies)) {
        next.add(canonicalContactKey(c.a.id, c.b.id, c.trigger))
    }
    val orderedNext = next.sortedWith(compareBy({ it.a }, { it.b }, { if (it.trigger) 1 else 0 }))
    for (key in orderedNext) {
        if (contacts2d.contains(key)) continue
        val type = if (key.trigger) "onTriggerEnter" else "onCollisionEnter"
        queueContact2d(key.a, key.b, type, dt)
        queueContact2d(key.b, key.a, type, dt)
    }
    val orderedPrev = contacts2d.sortedWith(compareBy({ it.a }, { it.b }, { if (it.trigger) 1 else 0 }))
    for (key in orderedPrev) {
        if (next.contains(key)) continue
        val type = if (key.trigger) "onTriggerExit" else "onCollisionExit"
        queueContact2d(key.a, key.b, type, dt)
        queueContact2d(key.b, key.a, type, dt)
    }
    contacts2d = next
}

internal fun GraphicsWorld.solverSetGravity(x: Double, y: Double) {
    gravityX2d = finite(x, "gravity.x")
    gravityY2d = finite(y, "gravity.y")
}

internal fun GraphicsWorld.solverSetPhysicsMatrix(rows: List<*>) {
    if (rows.size != 32) throw IllegalArgumentException("physics matrix must be 32 strings.")
    val validated = ArrayList<String>(32)
    for (row in rows) {
        if (row !is String || row.length != 32) {
            throw IllegalArgumentException("physics matrix must be 32 strings.")
        }
        validated.add(row)
    }
    physicsMatrix2d = validated
}

internal fun GraphicsWorld.solverSetVelocity(id: String, vx: Double, vy: Double) {
    val node = nodeOrThrow(id, "velocity")
    val body = node.components.firstOrNull { it.type == "body2d" }
        ?: throw IllegalArgumentException("Graphics object '$id' has no body2d.")
    body.physicsVx = finite(vx, "vx")
    body.physicsVy = finite(vy, "vy")
}

internal fun GraphicsWorld.solverBodyState(id: String): BodyState2d {
    val node = nodeOrThrow(id, "body")
    val body = node.components.firstOrNull { it.type == "body2d" }
        ?: throw IllegalArgumentException("Graphics object '$id' has no body2d.")
    return BodyState2d(
        x = node.pose.x,
        y = node.pose.y,
        vx = body.physicsVx,
        vy = body.physicsVy,
        rotation = node.pose.rotation,
    )
}

internal fun GraphicsWorld.solverRaycast2d(
    x: Double,
    y: Double,
    dx: Double,
    dy: Double,
    mask: Long = 0xffffffffL,
): RaycastHit2d? {
    val ox = finite(x, "x")
    val oy = finite(y, "y")
    val ddx = finite(dx, "dx")
    val ddy = finite(dy, "dy")
    val length = hypot(ddx, ddy)
    if (!(length > 0.0)) return null
    val dirX = ddx / length
    val dirY = ddy / length
    var best: Body2d? = null
    var bestDist = Double.POSITIVE_INFINITY
    var bestNx = 0.0
    var bestNy = 0.0
    for (body in collectBodies2d()) {
        if (!layerVisible2d(mask, body.layer)) continue
        val hit = if (body.circle) {
            val fx = body.x - ox
            val fy = body.y - oy
            val closest = fx * dirX + fy * dirY
            val dist2 = fx * fx + fy * fy - closest * closest
            val r2 = body.radius * body.radius
            if (dist2 > r2) null
            else {
                val offset = sqrt(r2 - dist2)
                val t = if (closest - offset >= 0.0) closest - offset else closest + offset
                if (!(t >= 0.0)) null
                else SweepHit2d(t, (ox + dirX * t - body.x) / body.radius, (oy + dirY * t - body.y) / body.radius)
            }
        } else {
            sweepOne2d(ox, oy, dirX, dirY, 0.0, body)
        } ?: continue
        if (best == null || hit.distance < bestDist) {
            best = body
            bestDist = hit.distance
            bestNx = hit.nx
            bestNy = hit.ny
        }
    }
    val chosen = best ?: return null
    return RaycastHit2d(
        id = chosen.id,
        x = ox + dirX * bestDist,
        y = oy + dirY * bestDist,
        nx = bestNx,
        ny = bestNy,
        distance = bestDist,
    )
}

internal fun GraphicsWorld.solverOverlap2d(
    x: Double,
    y: Double,
    radius: Double,
    mask: Long = 0xffffffffL,
): List<String> {
    val px = finite(x, "x")
    val py = finite(y, "y")
    val pr = finite(radius, "radius")
    val dummy = WorldNode(id = "probe", parentId = "", pose = Pose(), components = ArrayList())
    val dummyBody = WorldComponent(type = "body2d")
    val probe = Body2d(
        node = dummy, bodyPart = dummyBody, id = "probe", motion = "dynamic",
        layer = 0, circle = true, trigger = true, freezeRotation = false,
        x = px, y = py, rotation = 0.0, vx = 0.0, vy = 0.0, av = 0.0,
        mass = 1.0, gravityScale = 0.0, radius = pr, width = 0.0, height = 0.0,
        friction = 0.0, bounce = 0.0,
    )
    val ids = ArrayList<String>()
    for (body in collectBodies2d()) {
        if (!layerVisible2d(mask, body.layer)) continue
        if (contactOf2d(probe, body) != null) ids.add(body.id)
    }
    ids.sort()
    return ids
}

internal fun GraphicsWorld.solverMove2d(id: String, deltaX: Double, deltaY: Double): CharacterMove2d {
    val node = nodeOrThrow(id, "move2d")
    val character = node.components.firstOrNull { it.type == "character2d" && it.enabled }
        ?: throw IllegalArgumentException("Graphics object '$id' has no character2d.")
    val dx = finite(deltaX, "dx")
    val dy = finite(deltaY, "dy")
    val solids = collectBodies2d().filter { it.id != id && it.motion != "dynamic" && !it.trigger }
    val start = worldPose(node)
    var x = start.x
    var y = start.y
    val radius = character.physicsRadius
    val height = character.physicsHeight
    if (dx != 0.0) {
        var limit = x + dx
        var rise = 0.0
        for (solid in solids) {
            val hw = if (solid.circle) solid.radius else solid.width * 0.5
            val hh = if (solid.circle) solid.radius else solid.height * 0.5
            val minX = solid.x - hw
            val maxX = solid.x + hw
            val minY = solid.y - hh
            val maxY = solid.y + hh
            val feet = y - height * 0.5
            val top = y + height * 0.5
            if (!(feet < maxY && top > minY)) continue
            val right = dx > 0 && x + radius <= maxX + 1e-6 && x < minX
            val left = dx < 0 && x - radius >= minX - 1e-6 && x > maxX
            if (!right && !left) continue
            val hit = if (right) minX - radius else maxX + radius
            val climb = maxY - feet
            if (climb > 0 && climb <= character.physicsStep + 1e-6 && maxY < top && character.physicsSlope >= 0) {
                if (if (right) hit < x + dx else hit > x + dx) rise = max(rise, climb)
            } else if (if (right) hit < limit else hit > limit) limit = hit
        }
        if (rise > 0 && abs(limit - (x + dx)) < 1e-8) y += rise
        x = limit
    }
    if (dy != 0.0) {
        var limit = y + dy
        for (solid in solids) {
            val hw = if (solid.circle) solid.radius else solid.width * 0.5
            val hh = if (solid.circle) solid.radius else solid.height * 0.5
            val minX = solid.x - hw
            val maxX = solid.x + hw
            val minY = solid.y - hh
            val maxY = solid.y + hh
            if (!(x - radius < maxX && x + radius > minX)) continue
            val feet = y - height * 0.5
            if (dy > 0 && feet + height <= maxY && y < minY) {
                limit = min(limit, minY - height * 0.5)
            } else if (dy < 0 && feet >= minY && y > maxY) {
                limit = max(limit, maxY + height * 0.5)
            }
        }
        y = limit
    }
    val grounded = solids.any { solid ->
        val hw = if (solid.circle) solid.radius else solid.width * 0.5
        val hh = if (solid.circle) solid.radius else solid.height * 0.5
        val gap = y - height * 0.5 - (solid.y + hh)
        x - radius < solid.x + hw && x + radius > solid.x - hw && gap >= -1e-4 && gap <= 0.05
    }
    if (node.parentId.isEmpty()) {
        node.pose.x = x
        node.pose.y = y
    }
    return CharacterMove2d(x, y, grounded)
}

internal fun installGraphicsPhysics2d() {
    PhysicsHooks.normalize2d = ::normalizePhysics2d
    PhysicsHooks.step2d = { world, dt -> world.stepPhysics2d(dt) }
    PhysicsHooks.hasDynamic2d = { world -> world.hasDynamicBody2d() }
    PhysicsHooks.setGravity = { world, x, y -> world.solverSetGravity(x, y) }
    PhysicsHooks.setPhysicsMatrix = { world, rows -> world.solverSetPhysicsMatrix(rows) }
    PhysicsHooks.setVelocity = { world, id, vx, vy -> world.solverSetVelocity(id, vx, vy) }
    PhysicsHooks.bodyState = { world, id -> world.solverBodyState(id) }
    PhysicsHooks.raycast2d = { world, x, y, dx, dy, mask -> world.solverRaycast2d(x, y, dx, dy, mask) }
    PhysicsHooks.overlap2d = { world, x, y, radius, mask -> world.solverOverlap2d(x, y, radius, mask) }
    PhysicsHooks.move2d = { world, id, dx, dy -> world.solverMove2d(id, dx, dy) }
}
