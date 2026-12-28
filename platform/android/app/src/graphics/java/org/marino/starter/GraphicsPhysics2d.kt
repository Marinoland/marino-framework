package org.marino.starter

import kotlin.math.abs
import kotlin.math.max
import kotlin.math.min

internal data class CharacterMove2d(val x: Double, val y: Double, val grounded: Boolean)
private data class Solid2d(val minX: Double, val maxX: Double, val minY: Double, val maxY: Double)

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
        if (component.physicsMotion == "dynamic") throw IllegalArgumentException("Dynamic body2d is not yet supported on Android.")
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

internal fun fillPhysicsShapes(node: WorldNode) {
    if (node.components.none { it.type == "body2d" }) return
    val box = node.components.firstOrNull { it.type == "box2d" }
    val circle = node.components.firstOrNull { it.type == "circle2d" }
    if (box == null && circle == null) throw IllegalArgumentException("body2d '${node.id}' requires a box2d or circle2d.")
    val sprite = node.components.firstOrNull { it.type == "sprite" }
    if (box != null) {
        if (box.physicsWidth.isNaN()) box.physicsWidth = sprite?.width ?: 1.0
        if (box.physicsHeight.isNaN()) box.physicsHeight = sprite?.height ?: 1.0
    }
    if (circle != null && circle.physicsRadius.isNaN()) {
        circle.physicsRadius = if (sprite == null) 0.5 else max(sprite.width, sprite.height) / 2
    }
}

internal fun GraphicsWorld.move2d(id: String, deltaX: Double, deltaY: Double): CharacterMove2d {
    val node = nodeOrThrow(id, "move2d")
    val character = node.components.firstOrNull { it.type == "character2d" && it.enabled }
        ?: throw IllegalArgumentException("Graphics object '$id' has no character2d.")
    val dx = finite(deltaX, "dx")
    val dy = finite(deltaY, "dy")
    val solids = ArrayList<Solid2d>()
    for (otherId in order) {
        val other = nodes[otherId] ?: continue
        if (other.id == id || other.removing || !active(other)) continue
        val body = other.components.firstOrNull { it.type == "body2d" && it.enabled } ?: continue
        val isCharacter = other.components.any { it.type == "character2d" && it.enabled }
        if (!isCharacter && body.physicsMotion == "dynamic") continue
        val box = other.components.firstOrNull { it.type == "box2d" && it.enabled }
        val circle = other.components.firstOrNull { it.type == "circle2d" && it.enabled }
        if (box == null && circle == null || box?.physicsTrigger == true || circle?.physicsTrigger == true) continue
        val pose = worldPose(other)
        val halfWidth = circle?.physicsRadius ?: (box!!.physicsWidth / 2)
        val halfHeight = circle?.physicsRadius ?: (box!!.physicsHeight / 2)
        solids.add(Solid2d(pose.x - halfWidth, pose.x + halfWidth, pose.y - halfHeight, pose.y + halfHeight))
    }
    val start = worldPose(node)
    var x = start.x
    var y = start.y
    val radius = character.physicsRadius
    val height = character.physicsHeight
    if (dx != 0.0) {
        var limit = x + dx
        var rise = 0.0
        for (solid in solids) {
            val feet = y - height / 2
            val top = y + height / 2
            if (!(feet < solid.maxY && top > solid.minY)) continue
            val right = dx > 0 && x + radius <= solid.maxX + 1e-6 && x < solid.minX
            val left = dx < 0 && x - radius >= solid.minX - 1e-6 && x > solid.maxX
            if (!right && !left) continue
            val hit = if (right) solid.minX - radius else solid.maxX + radius
            val climb = solid.maxY - feet
            if (climb > 0 && climb <= character.physicsStep + 1e-6 && solid.maxY < top && character.physicsSlope >= 0) {
                if (if (right) hit < x + dx else hit > x + dx) rise = max(rise, climb)
            } else if (if (right) hit < limit else hit > limit) limit = hit
        }
        if (rise > 0 && abs(limit - (x + dx)) < 1e-8) y += rise
        x = limit
    }
    if (dy != 0.0) {
        var limit = y + dy
        for (solid in solids) {
            if (!(x - radius < solid.maxX && x + radius > solid.minX)) continue
            val feet = y - height / 2
            if (dy > 0 && feet + height <= solid.maxY && y < solid.minY)
                limit = min(limit, solid.minY - height / 2)
            else if (dy < 0 && feet >= solid.minY && y > solid.maxY)
                limit = max(limit, solid.maxY + height / 2)
        }
        y = limit
    }
    val grounded = solids.any {
        val gap = y - height / 2 - it.maxY
        x - radius < it.maxX && x + radius > it.minX && gap >= -1e-4 && gap <= 0.05
    }
    if (node.parentId.isEmpty()) {
        node.pose.x = x
        node.pose.y = y
    }
    return CharacterMove2d(x, y, grounded)
}
