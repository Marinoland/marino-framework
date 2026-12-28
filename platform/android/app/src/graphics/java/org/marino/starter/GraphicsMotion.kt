package org.marino.starter

import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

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

internal fun GraphicsWorld.defineClip(path: String, document: Map<String, Any?>) {
    if (path.isEmpty()) throw IllegalArgumentException("Clip '' was not found.")
    clipAssets[path] = loadClip(document)
}

internal fun GraphicsWorld.applyClip(id: String, document: Map<String, Any?>, time: Double) {
    val clip = loadClip(document)
    if (!time.isFinite()) throw IllegalArgumentException("time must be a finite number.")
    var at = time
    if (at < 0.0) at = 0.0
    if (at > clip.length) at = clip.length
    applyTracks(nodeOrThrow(id, "sample"), clip, at)
}

internal fun GraphicsWorld.setParameter(
    id: String,
    index: Int,
    name: String,
    isBoolean: Boolean,
    flag: Boolean,
    number: Double,
) {
    val animator = animatorAt(id, index, "setParameter")
    val parameter = animator.animParameters[name] ?: throw IllegalArgumentException("Unknown parameter '$name'.")
    if (parameter.kind == 2) throw IllegalArgumentException("trigger '$name' is set with setTrigger.")
    if (parameter.kind == 1) {
        if (!isBoolean) throw IllegalArgumentException("$name must be a boolean.")
        parameter.flag = flag
        return
    }
    if (!number.isFinite()) throw IllegalArgumentException("$name must be a finite number.")
    parameter.number = number
}

internal fun GraphicsWorld.setTrigger(id: String, index: Int, name: String) {
    val animator = animatorAt(id, index, "setTrigger")
    val parameter = animator.animParameters[name] ?: throw IllegalArgumentException("Unknown parameter '$name'.")
    if (parameter.kind != 2) throw IllegalArgumentException("parameter '$name' is not a trigger.")
    parameter.flag = true
}

internal fun GraphicsWorld.sampleAnimation() {
    if (paused) return
    for (id in order.toList()) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        for (animator in node.components) {
            if (animator.type != "animator" || !animator.enabled) continue
            if (!animator.animPlaying) {
                var start = animator.animDefault
                if (start.isEmpty() && animator.animStates.isNotEmpty()) start = animator.animStates[0].name
                if (start.isEmpty()) continue
                enterState(animator, start)
            }
            val matched = animator.animTransitions.firstOrNull { transitionMatches(animator, it) }
            if (matched != null) {
                val parameter = animator.animParameters[matched.parameter]
                enterState(animator, matched.to)
                if (parameter != null && parameter.kind == 2) parameter.flag = false
            }
            val state = animator.animStates.firstOrNull { it.name == animator.animStateName } ?: continue
            playClip(node, animator, state, frameDt)
        }
    }
}

internal fun GraphicsWorld.offerPointer(type: String, x: Double, y: Double, pointerId: Int): Boolean {
    if (type == "down") {
        val hit = hitControl(x, y) ?: return false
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

private fun loadClip(source: Map<String, Any?>): ClipAsset {
    if (!source.containsKey("length")) throw IllegalArgumentException("length must be a finite number.")
    val length = finite(source["length"], "length")
    if (!(length > 0.0)) throw IllegalArgumentException("clip length must be greater than 0.")
    val tracks = asList(source["tracks"], "clip tracks must be an array.")
    val storedTracks = ArrayList<ClipTrack>()
    for (item in tracks) {
        val track = asMap(item, "a clip track must be an object.")
        if (!track.containsKey("path")) throw IllegalArgumentException("a clip track needs a path.")
        val path = readText(track["path"], "path")
        if (path.isEmpty()) throw IllegalArgumentException("a clip track needs a path.")
        val keys = asList(track["keys"], "clip keys must be an array.")
        val storedKeys = ArrayList<ClipKey>()
        for (keyValue in keys) {
            val key = asMap(keyValue, "a clip key must be an object.")
            if (!key.containsKey("time")) throw IllegalArgumentException("time must be a finite number.")
            val time = finite(key["time"], "time")
            if (time < 0.0 || time > length) throw IllegalArgumentException("a clip key is outside 0 through the length.")
            if (!key.containsKey("value")) throw IllegalArgumentException("a clip key needs a value.")
            storedKeys.add(ClipKey(time, clipValue(key["value"])))
        }
        storedKeys.sortBy { it.time }
        storedTracks.add(ClipTrack(path, storedKeys))
    }
    val events = ArrayList<ClipEventMark>()
    if (source.containsKey("events")) {
        for (item in asList(source["events"], "clip events must be an array.")) {
            val mark = asMap(item, "a clip event must be an object.")
            if (!mark.containsKey("time")) throw IllegalArgumentException("time must be a finite number.")
            val time = finite(mark["time"], "time")
            if (time < 0.0 || time > length) throw IllegalArgumentException("a clip key is outside 0 through the length.")
            val function = if (mark.containsKey("function")) readText(mark["function"], "function") else ""
            if (function.trim().isEmpty()) throw IllegalArgumentException("a clip event needs a function.")
            events.add(ClipEventMark(time, function))
        }
        events.sortBy { it.time }
    }
    return ClipAsset(length, storedTracks, events)
}

private fun clipValue(value: Any?): Any {
    return when (value) {
        is Boolean -> value
        is String -> value
        is Number -> {
            val number = value.toDouble()
            if (!number.isFinite()) throw IllegalArgumentException("a clip key needs a value.")
            number
        }
        else -> throw IllegalArgumentException("a clip key needs a value.")
    }
}

private fun GraphicsWorld.applyTracks(node: WorldNode, clip: ClipAsset, time: Double) {
    for (track in clip.tracks) {
        val sampled = sampleTrack(track, time) ?: continue
        applySampled(node, track.path, sampled)
    }
}

private fun sampleTrack(track: ClipTrack, time: Double): Any? {
    if (track.keys.isEmpty()) return null
    if (time <= track.keys[0].time) return track.keys[0].value
    var index = 0
    while (index + 1 < track.keys.size && track.keys[index + 1].time <= time) index += 1
    val left = track.keys[index]
    if (index + 1 >= track.keys.size) return left.value
    val right = track.keys[index + 1]
    val stepped = left.value is Boolean || (left.value is String && colorChannels(left.value as String) == null)
    if (stepped) return if (time < right.time) left.value else right.value
    val span = right.time - left.time
    val blend = if (span == 0.0) 1.0 else (time - left.time) / span
    val from = (left.value as? String)?.let { colorChannels(it) }
    val to = (right.value as? String)?.let { colorChannels(it) }
    if (from != null && to != null) {
        val channels = IntArray(4) { channel ->
            roundToByte(from[channel] + (to[channel] - from[channel]) * blend)
        }
        return formatChannels(channels)
    }
    if (left.value is Double && right.value is Double) {
        return left.value + (right.value - left.value) * blend
    }
    return if (time < right.time) left.value else right.value
}

private fun colorChannels(value: String): IntArray? {
    if ((value.length != 7 && value.length != 9) || value[0] != '#') return null
    for (index in 1 until value.length) {
        if (value[index] !in "0123456789abcdefABCDEF") return null
    }
    val alpha = if (value.length == 9) value.substring(7, 9).toInt(16) else 255
    return intArrayOf(
        value.substring(1, 3).toInt(16),
        value.substring(3, 5).toInt(16),
        value.substring(5, 7).toInt(16),
        alpha,
    )
}

private fun roundToByte(value: Double): Int {
    return min(255, max(0, value.roundToInt()))
}

private fun formatChannels(channels: IntArray): String {
    val body = channels.take(3).joinToString("") { it.toString(16).padStart(2, '0') }
    if (channels[3] == 255) return "#$body"
    return "#$body" + channels[3].toString(16).padStart(2, '0')
}

private fun GraphicsWorld.applySampled(node: WorldNode, path: String, value: Any?) {
    if (graphicsPoseKeys.contains(path)) {
        val number = value as? Double ?: throw IllegalArgumentException("$path must be a finite number.")
        node.pose.assign(path, number)
        return
    }
    val dot = path.indexOf('.')
    if (dot <= 0) throw IllegalArgumentException("clip path '$path' is not a pose or component field.")
    val head = path.substring(0, dot)
    val rest = path.substring(dot + 1)
    val index = strictIndex(head) ?: throw IllegalArgumentException("clip path '$path' is not a pose or component field.")
    if (index < 0 || index >= node.components.size) {
        throw IllegalArgumentException("clip path '$path' is not a component.")
    }
    val part = node.components[index]
    if (rest.startsWith("fields.")) {
        val name = rest.substring("fields.".length)
        if (name.isEmpty() || part.type != "script" || !part.fields.containsKey(name)) {
            throw IllegalArgumentException("script has no field '$name'.")
        }
        part.fields[name] = value
        return
    }
    if (rest == "frame") {
        part.frame = value as? String ?: ""
        return
    }
    if (value is Double) {
        when (rest) {
            "width" -> part.width = value
            "height" -> part.height = value
            "order" -> part.order = value
            "radius" -> part.radius = value
        }
    } else if (value is Boolean) {
        when (rest) {
            "flipX" -> part.flipX = value
            "flipY" -> part.flipY = value
            "tile" -> part.tile = value
            "enabled" -> part.enabled = value
        }
    } else if (value is String) {
        when (rest) {
            "color" -> part.color = value
            "image" -> part.image = value
        }
    }
}

private fun strictIndex(text: String): Int? {
    if (text.isEmpty() || text[0] !in '0'..'9') return null
    if (text[0] == '0' && text.length != 1) return null
    if (text.any { it !in '0'..'9' }) return null
    return text.toIntOrNull()
}

private fun GraphicsWorld.animatorAt(id: String, index: Int, label: String): WorldComponent {
    val node = nodeOrThrow(id, label)
    if (index < 0 || index >= node.components.size) {
        throw IllegalArgumentException("Component index $index is out of range.")
    }
    val part = node.components[index]
    if (part.type != "animator") throw IllegalArgumentException("component is not an animator.")
    return part
}

private fun enterState(animator: WorldComponent, name: String) {
    if (animator.animStates.none { it.name == name }) {
        throw IllegalArgumentException("Unknown animator state '$name'.")
    }
    animator.animStateName = name
    animator.animTime = 0.0
    animator.animPlaying = true
}

private fun transitionMatches(animator: WorldComponent, transition: AnimTransition): Boolean {
    if (transition.from != animator.animStateName) return false
    val parameter = animator.animParameters[transition.parameter] ?: return false
    return when (transition.op) {
        "true" -> parameter.kind != 0 && parameter.flag
        "false" -> parameter.kind != 0 && !parameter.flag
        "greater" -> parameter.kind == 0 && parameter.number > transition.number
        "less" -> parameter.kind == 0 && parameter.number < transition.number
        else -> false
    }
}

private fun GraphicsWorld.playClip(node: WorldNode, animator: WorldComponent, state: AnimState, dt: Double) {
    val path = animator.animClips[state.clip]
    if (path.isNullOrEmpty()) throw IllegalArgumentException("Unknown clip '${state.clip}'.")
    val clip = clipAssets[path] ?: run {
        val read = clipResource ?: throw IllegalArgumentException("Clip '$path' was not found.")
        defineClip(path, parseGraphicsDocument(read(path), "Clip", path))
        clipAssets.getValue(path)
    }
    val loop = state.loop
    var time = animator.animTime
    var left = dt * state.speed
    val forward = left >= 0.0
    left = abs(left)
    var guard = 0
    while (left > 1e-12 && guard < 8) {
        guard += 1
        if (forward) {
            val end = time + left
            if (!loop || end < clip.length) {
                val stop = min(end, clip.length)
                fireEvents(node, clip, time, stop, true)
                time = if (loop) end else stop
                if (loop && time >= clip.length) {
                    time -= clip.length
                    fireTimeZero(node, clip)
                }
                left = 0.0
            } else {
                fireEvents(node, clip, time, clip.length, true)
                left -= clip.length - time
                time = 0.0
                fireTimeZero(node, clip)
            }
        } else {
            val end = time - left
            if (!loop || end > 0.0) {
                val stop = max(end, 0.0)
                fireEvents(node, clip, time, stop, false)
                time = if (loop) end else stop
                if (loop && time <= 0.0) {
                    time += clip.length
                    fireTimeZero(node, clip)
                }
                left = 0.0
            } else {
                fireEvents(node, clip, time, 0.0, false)
                left -= time
                time = clip.length
            }
        }
    }
    if (loop) {
        if (time < 0.0) time = 0.0
        if (time >= clip.length) time -= clip.length
    }
    animator.animTime = time
    applyTracks(node, clip, time)
}

private fun GraphicsWorld.fireEvents(node: WorldNode, clip: ClipAsset, from: Double, to: Double, forward: Boolean) {
    val found = ArrayList<ClipEventMark>()
    for (mark in clip.events) {
        if (forward) {
            if (mark.time > from && mark.time <= to) found.add(mark)
        } else if (mark.time >= to && mark.time < from) {
            found.add(mark)
        }
    }
    found.sortWith { left, right ->
        if (forward) left.time.compareTo(right.time) else right.time.compareTo(left.time)
    }
    for (mark in found) pushClip(node, mark.function, mark.time)
}

private fun GraphicsWorld.fireTimeZero(node: WorldNode, clip: ClipAsset) {
    for (mark in clip.events) {
        if (mark.time == 0.0) pushClip(node, mark.function, 0.0)
    }
}

private fun GraphicsWorld.pushClip(node: WorldNode, source: String, time: Double) {
    if (calls.size >= GRAPHICS_CALL_LIMIT) throw IllegalArgumentException("Too many script calls.")
    calls.add(eventCall(source, false, "clip", node.id, value = time))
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
