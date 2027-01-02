package com.marinoland.framework

import kotlin.math.hypot

internal data class AnimState(
    val name: String,
    val clip: String,
    val speed: Double,
    val loop: Boolean,
)

internal data class AnimTransition(
    val from: String,
    val to: String,
    val parameter: String,
    val op: String,
    val number: Double,
    val flag: Boolean,
    val duration: Double,
)

internal data class AnimParameter(
    val name: String,
    val kind: Int,
    var number: Double,
    var flag: Boolean,
)

internal data class ClipAsset(
    val length: Double,
    val tracks: List<ClipTrack>,
    val events: List<ClipEventMark>,
)

internal data class ClipTrack(
    val path: String,
    val keys: List<ClipKey>,
)

internal data class ClipKey(
    val time: Double,
    val value: Any?,
)

internal data class ClipEventMark(
    val time: Double,
    val function: String,
)

internal data class SpriteSample(
    val u0: Double,
    val v0: Double,
    val u1: Double,
    val v1: Double,
    val texWidth: Double,
    val texHeight: Double,
    val hasSize: Boolean,
)

private val stickKeys = listOf("action", "radius", "space", "base", "knob", "enabled")
private val touchKeys = listOf("action", "radius", "base", "knob", "enabled")
private val animatorKeys = listOf("clips", "states", "default", "transitions", "parameters", "enabled")

internal fun normalizeControl(source: Map<String, Any?>, touch: Boolean): WorldComponent {
    rejectUnknown(source, if (touch) touchKeys else stickKeys, if (touch) "touchButton" else "stick")
    val component = WorldComponent(
        type = if (touch) "touchButton" else "stick",
        radius = if (touch) 48.0 else 64.0,
    )
    if (source.containsKey("action")) component.actionName = readText(source["action"], "action")
    if (source.containsKey("radius")) {
        val number = finite(source["radius"], "radius")
        positive(number, "radius")
        component.radius = number
    }
    if (!touch && source.containsKey("space")) {
        component.spaceName = readEnum(source["space"], "space", "screen", "world")
    }
    if (source.containsKey("base")) component.baseColor = hexColor(source["base"])
    if (source.containsKey("knob")) component.knobColor = hexColor(source["knob"])
    if (source.containsKey("enabled")) component.enabled = readFlag(source["enabled"], "enabled")
    return component
}

internal fun normalizeAnimator(source: Map<String, Any?>): WorldComponent {
    rejectUnknown(source, animatorKeys, "animator")
    val component = WorldComponent(type = "animator")
    if (source.containsKey("clips")) component.animClips = readClipMap(source["clips"])
    if (source.containsKey("states")) component.animStates = readAnimStates(source["states"])
    if (source.containsKey("default")) component.animDefault = readText(source["default"], "default")
    if (source.containsKey("transitions")) component.animTransitions = readAnimTransitions(source["transitions"])
    if (source.containsKey("parameters")) component.animParameters = readAnimParameters(source["parameters"])
    if (source.containsKey("enabled")) component.enabled = readFlag(source["enabled"], "enabled")
    return component
}

internal fun GraphicsWorld.defineSprite(
    key: String,
    u0: Double,
    v0: Double,
    u1: Double,
    v1: Double,
    hasSize: Boolean,
    texWidth: Double,
    texHeight: Double,
) {
    spriteRects[key] = SpriteSample(u0, v0, u1, v1, texWidth, texHeight, hasSize)
}

internal fun GraphicsWorld.sampleAnimation() {
    if (paused) return
    SimHooks.sampleAnimators?.invoke(this)
    solveWorldIk()
    SimHooks.applyParallax?.invoke(this)
    SimHooks.stepTimelines?.invoke(this)
}


private data class IkSolved3d(
    val elbowX: Double,
    val elbowY: Double,
    val elbowZ: Double,
    val endX: Double,
    val endY: Double,
    val endZ: Double,
)

private fun solveIk2(
    upperLength: Double,
    lowerLength: Double,
    targetX: Double,
    targetY: Double,
    targetZ: Double,
    hintX: Double,
    hintY: Double,
    hintZ: Double,
): IkSolved3d {
    val distance = kotlin.math.sqrt(targetX * targetX + targetY * targetY + targetZ * targetZ)
    val reach = upperLength + lowerLength
    val dirX = if (distance < 1e-8) 1.0 else targetX / distance
    val dirY = if (distance < 1e-8) 0.0 else targetY / distance
    val dirZ = if (distance < 1e-8) 0.0 else targetZ / distance
    val along = hintX * dirX + hintY * dirY + hintZ * dirZ
    var poleX = hintX - along * dirX
    var poleY = hintY - along * dirY
    var poleZ = hintZ - along * dirZ
    var span = kotlin.math.sqrt(poleX * poleX + poleY * poleY + poleZ * poleZ)
    if (span < 1e-8) {
        val altX = if (kotlin.math.abs(dirY) < 0.9) 0.0 else 1.0
        val altY = if (kotlin.math.abs(dirY) < 0.9) 1.0 else 0.0
        val dot = altX * dirX + altY * dirY
        poleX = altX - dot * dirX
        poleY = altY - dot * dirY
        poleZ = -dot * dirZ
        span = kotlin.math.sqrt(poleX * poleX + poleY * poleY + poleZ * poleZ)
        if (span < 1e-8) span = 1.0
    }
    poleX /= span; poleY /= span; poleZ /= span
    if (distance >= reach - 1e-8) {
        return IkSolved3d(
            dirX * upperLength, dirY * upperLength, dirZ * upperLength,
            dirX * reach, dirY * reach, dirZ * reach,
        )
    }
    val used = kotlin.math.max(distance, kotlin.math.abs(upperLength - lowerLength))
    val cosA = kotlin.math.min(1.0, kotlin.math.max(-1.0,
        (upperLength * upperLength + used * used - lowerLength * lowerLength) /
            (2.0 * upperLength * used)))
    val side = kotlin.math.sqrt(kotlin.math.max(0.0, 1.0 - cosA * cosA)) * upperLength
    val forward = cosA * upperLength
    return IkSolved3d(
        dirX * forward + poleX * side,
        dirY * forward + poleY * side,
        dirZ * forward + poleZ * side,
        dirX * used,
        dirY * used,
        dirZ * used,
    )
}

private fun ikStoredText(component: WorldComponent, name: String): String? {
    val value = component.stored[name] ?: return null
    return value as? String
}

private fun ikStoredNumber(map: Map<*, *>, name: String): Double {
    val value = (map[name] as? Number)?.toDouble() ?: return 0.0
    return if (value.isFinite()) value else 0.0
}

internal fun GraphicsWorld.solveWorldIk() {
    for (id in order.toList()) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        val ik = node.components.firstOrNull { it.type == "ik2" && it.enabled } ?: continue
        val upperId = ikStoredText(ik, "upper") ?: ""
        val lowerId = ikStoredText(ik, "lower") ?: ""
        val endId = ikStoredText(ik, "end") ?: ""
        val upper = if (upperId.isNotEmpty()) nodes[upperId] else null
        val lower = if (lowerId.isNotEmpty()) nodes[lowerId] else null
        val end = if (endId.isNotEmpty()) nodes[endId] else null
        if (upper == null || lower == null || end == null) continue
        val upperLength = kotlin.math.sqrt(
            lower.pose.x * lower.pose.x + lower.pose.y * lower.pose.y + lower.pose.z * lower.pose.z)
        val lowerLength = kotlin.math.sqrt(
            end.pose.x * end.pose.x + end.pose.y * end.pose.y + end.pose.z * end.pose.z)
        if (!(upperLength > 0.0) || !(lowerLength > 0.0)) continue
        val target = ik.stored["target"]
        val tx: Double
        val ty: Double
        val tz: Double
        if (target is String) {
            if (target.isEmpty()) continue
            val goal = nodes[target] ?: continue
            val goalPose = worldPose(goal)
            val origin = worldPose(upper)
            tx = goalPose.x - origin.x
            ty = goalPose.y - origin.y
            tz = goalPose.z - origin.z
        } else if (target is Map<*, *>) {
            tx = ikStoredNumber(target, "x")
            ty = ikStoredNumber(target, "y")
            tz = ikStoredNumber(target, "z")
        } else {
            continue
        }
        val solved = solveIk2(upperLength, lowerLength, tx, ty, tz,
            lower.pose.x, lower.pose.y, lower.pose.z)
        if (lower.parentId == upper.id) {
            lower.pose.x = solved.elbowX
            lower.pose.y = solved.elbowY
            lower.pose.z = solved.elbowZ
        }
        if (end.parentId == lower.id) {
            end.pose.x = solved.endX - solved.elbowX
            end.pose.y = solved.endY - solved.elbowY
            end.pose.z = solved.endZ - solved.elbowZ
        }
    }
}

internal fun GraphicsWorld.offerPointer(type: String, x: Double, y: Double, pointerId: Int): Boolean {
    val (hudHandled, hudConsumed) = offerHudPointer(type, x, y, pointerId)
    if (hudHandled && hudConsumed) return true
    if (type == "down") {
        val hit = hitControl(x, y) ?: return hudConsumed
        pointerGrabs[pointerId] = hit.node.id to hit.index
        driveControl(hit.part, hit.pose, x, y)
        return true
    }
    val grab = pointerGrabs[pointerId] ?: return false
    val node = nodes[grab.first]
    val component = if (node == null || node.removing || grab.second !in node.components.indices) null
        else node.components[grab.second]
    if (node == null || component == null) {
        pointerGrabs.remove(pointerId)
        return true
    }
    if (type == "up" || type == "cancel") {
        component.hasDrive = false
        component.driveX = 0.0
        component.driveY = 0.0
        pointerGrabs.remove(pointerId)
        return true
    }
    if (type == "move") driveControl(component, worldPose(node), x, y)
    return true
}

internal fun GraphicsWorld.actionNames(): List<String> {
    val names = ArrayList<String>()
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing) continue
        for (part in node.components) {
            if (part.type != "stick" && part.type != "touchButton") continue
            if (part.actionName.isEmpty() || names.contains(part.actionName)) continue
            names.add(part.actionName)
        }
    }
    return names
}

internal fun GraphicsWorld.pointerButtonAction(pointerId: Int): String? {
    val grab = pointerGrabs[pointerId] ?: return null
    val component = nodes[grab.first]?.components?.getOrNull(grab.second) ?: return null
    return if (component.type == "touchButton") component.actionName else null
}

internal data class ActionReading(val button: Boolean, val active: Boolean, val x: Double, val y: Double, val value: Double)

internal fun GraphicsWorld.actionReading(name: String): ActionReading? {
    var idle: WorldComponent? = null
    var driven: WorldComponent? = null
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        for (part in node.components) {
            if (part.actionName != name || !part.enabled) continue
            if (part.type != "stick" && part.type != "touchButton") continue
            idle = part
            if (part.hasDrive) driven = part
        }
    }
    val chosen = driven ?: idle ?: return null
    return if (chosen.type == "touchButton") {
        ActionReading(true, driven != null, 0.0, 0.0, if (driven != null) chosen.driveX else 0.0)
    } else {
        ActionReading(false, driven != null, if (driven != null) chosen.driveX else 0.0, if (driven != null) chosen.driveY else 0.0, 0.0)
    }
}

internal fun GraphicsWorld.checkSprites() {
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        for (part in node.components) {
            if (part.type != "sprite" || !part.enabled) continue
            checkSprite(part)
        }
    }
}

private fun readText(value: Any?, name: String): String {
    if (value !is String) throw IllegalArgumentException("$name must be a string.")
    return value
}

private fun readFlag(value: Any?, name: String): Boolean {
    if (value !is Boolean) throw IllegalArgumentException("$name must be a boolean.")
    return value
}

private fun readEnum(value: Any?, name: String, first: String, second: String): String {
    val text = readText(value, name)
    if (text != first && text != second) throw IllegalArgumentException("$name must be \"$first\" or \"$second\".")
    return text
}

private fun readClipMap(value: Any?): LinkedHashMap<String, String> {
    val source = asMap(value, "clips must be an object.")
    val stored = LinkedHashMap<String, String>()
    for ((key, item) in source) {
        if (item !is String || item.isEmpty()) throw IllegalArgumentException("a clip path must be a string.")
        stored[key] = item
    }
    return stored
}

private fun readAnimStates(value: Any?): ArrayList<AnimState> {
    val items = asList(value, "states must be an array.")
    val stored = ArrayList<AnimState>()
    for (item in items) {
        val source = asMap(item, "a state must be an object.")
        val name = if (source.containsKey("name")) readText(source["name"], "name") else ""
        val clip = if (source.containsKey("clip")) readText(source["clip"], "clip") else ""
        if (name.isEmpty()) throw IllegalArgumentException("a state needs a name.")
        if (clip.isEmpty()) throw IllegalArgumentException("a state needs a clip.")
        val speed = if (source.containsKey("speed")) finite(source["speed"], "speed") else 1.0
        val loop = if (source.containsKey("loop")) readFlag(source["loop"], "loop") else true
        stored.add(AnimState(name, clip, speed, loop))
    }
    return stored
}

private fun readAnimTransitions(value: Any?): ArrayList<AnimTransition> {
    val items = asList(value, "transitions must be an array.")
    val stored = ArrayList<AnimTransition>()
    for (item in items) {
        val source = asMap(item, "a transition must be an object.")
        val from = requiredText(source, "from")
        val to = requiredText(source, "to")
        val parameter = requiredText(source, "parameter")
        val op = if (source.containsKey("op")) readText(source["op"], "op") else ""
        if (op != "true" && op != "false" && op != "greater" && op != "less") {
            throw IllegalArgumentException("a transition op must be \"true\", \"false\", \"greater\", or \"less\".")
        }
        var duration = 0.0
        if (source.containsKey("duration")) {
            duration = finite(source["duration"], "duration")
            if (duration < 0.0) throw IllegalArgumentException("duration must be 0 or more.")
        }
        val numeric = op == "greater" || op == "less"
        val number = if (numeric) finite(if (source.containsKey("value")) source["value"] else null, "value") else 0.0
        val flag = if (!numeric && source["value"] is Boolean) source["value"] as Boolean else false
        stored.add(AnimTransition(from, to, parameter, op, number, flag, duration))
    }
    return stored
}

private fun requiredText(source: Map<String, Any?>, name: String): String {
    if (!source.containsKey(name)) throw IllegalArgumentException("a transition needs $name.")
    val text = readText(source[name], name)
    if (text.isEmpty()) throw IllegalArgumentException("a transition needs $name.")
    return text
}

private fun readAnimParameters(value: Any?): LinkedHashMap<String, AnimParameter> {
    val source = asMap(value, "parameters must be an object.")
    val stored = LinkedHashMap<String, AnimParameter>()
    for ((key, item) in source) {
        val parameter = asMap(item, "a parameter must be an object.")
        val kind = if (parameter.containsKey("kind")) readText(parameter["kind"], "kind") else ""
        val code = when (kind) {
            "number" -> 0
            "boolean" -> 1
            "trigger" -> 2
            else -> throw IllegalArgumentException("a parameter kind must be boolean, number, or trigger.")
        }
        val storedParameter = AnimParameter(key, code, 0.0, false)
        if (code == 0) {
            storedParameter.number = finite(if (parameter.containsKey("value")) parameter["value"] else 0.0, key)
        } else if (parameter["value"] is Boolean) {
            storedParameter.flag = parameter["value"] as Boolean
        }
        stored[key] = storedParameter
    }
    return stored
}


private data class ControlHit(val node: WorldNode, val part: WorldComponent, val index: Int, val pose: Pose)

private fun GraphicsWorld.hitControl(x: Double, y: Double): ControlHit? {
    var found: ControlHit? = null
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        val pose = worldPose(node)
        for ((index, component) in node.components.withIndex()) {
            if (!component.enabled) continue
            if (component.type != "stick" && component.type != "touchButton") continue
            if (component.type == "stick" && component.spaceName == "world") continue
            val dx = x - pose.x
            val dy = y - pose.y
            if (dx * dx + dy * dy <= component.radius * component.radius) {
                found = ControlHit(node, component, index, pose)
            }
        }
    }
    return found
}

private fun driveControl(part: WorldComponent, pose: Pose, x: Double, y: Double) {
    part.hasDrive = true
    if (part.type == "touchButton") {
        part.driveX = 1.0
        part.driveY = 0.0
        return
    }
    var axisX = if (part.radius != 0.0) (x - pose.x) / part.radius else 0.0
    var axisY = if (part.radius != 0.0) (pose.y - y) / part.radius else 0.0
    val length = hypot(axisX, axisY)
    if (length > 1.0) {
        axisX /= length
        axisY /= length
    }
    part.driveX = axisX
    part.driveY = axisY
}

private fun GraphicsWorld.checkSprite(part: WorldComponent) {
    val image = part.image
    val hash = image.indexOf('#')
    if (part.hasSlice) {
        val bare = if (hash >= 0) image.substring(0, hash) else image
        if (!sizedSprite(bare) && !sizedSprite(image)) {
            throw IllegalArgumentException("sprite slice needs a texture size.")
        }
    }
    val named = if (part.frame.isNotEmpty()) part.frame else if (hash >= 0) image.substring(hash + 1) else ""
    if (named.isEmpty()) return
    val path = if (hash >= 0) image.substring(0, hash) else image
    val key = "$path#$named"
    if (!spriteRects.containsKey(key) && !spriteRects.containsKey(image)) {
        throw IllegalArgumentException("Sprite '$named' was not found in '$path'.")
    }
}

private fun GraphicsWorld.sizedSprite(key: String): Boolean {
    val rect = spriteRects[key] ?: return false
    return rect.hasSize && rect.texWidth > 0.0 && rect.texHeight > 0.0
}
