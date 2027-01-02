package com.marinoland.framework

import kotlin.math.abs
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/* Animation, timelines, parallax, and follow. Absent when graphics-motion is excluded.
 * IK, pointer driving, and sprite checks stay in GraphicsMotion.kt. */

internal fun GraphicsWorld.defineClipMotion(path: String, document: Map<String, Any?>) {
    if (path.isEmpty()) throw IllegalArgumentException("Clip '' was not found.")
    clipAssets[path] = loadClip(document)
}

internal fun GraphicsWorld.applyClipMotion(id: String, document: Map<String, Any?>, time: Double) {
    val clip = loadClip(document)
    if (!time.isFinite()) throw IllegalArgumentException("time must be a finite number.")
    var at = time
    if (at < 0.0) at = 0.0
    if (at > clip.length) at = clip.length
    applyTracks(nodeOrThrow(id, "sample"), clip, at)
}

internal fun GraphicsWorld.setParameterMotion(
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

internal fun GraphicsWorld.setTriggerMotion(id: String, index: Int, name: String) {
    val animator = animatorAt(id, index, "setTrigger")
    val parameter = animator.animParameters[name] ?: throw IllegalArgumentException("Unknown parameter '$name'.")
    if (parameter.kind != 2) throw IllegalArgumentException("parameter '$name' is not a trigger.")
    parameter.flag = true
}

internal fun GraphicsWorld.sampleAnimators() {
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

private fun readText(value: Any?, name: String): String {
    if (value !is String) throw IllegalArgumentException("$name must be a string.")
    return value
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
    if (path.startsWith("bone:")) {
        val rest = path.substring("bone:".length)
        val dot = rest.lastIndexOf('.')
        if (dot <= 0) throw IllegalArgumentException("clip path '$path' is not a pose or component field.")
        val name = rest.substring(0, dot)
        val field = rest.substring(dot + 1)
        val bone = nodes[name]
        if (bone == null || !graphicsPoseKeys.contains(field)) {
            throw IllegalArgumentException("clip path '$path' is not a pose or component field.")
        }
        val number = value as? Double ?: throw IllegalArgumentException("$field must be a finite number.")
        if (!number.isFinite()) throw IllegalArgumentException("$field must be a finite number.")
        bone.pose.assign(field, number)
        return
    }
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
        defineClipMotion(path, parseGraphicsDocument(read(path), "Clip", path))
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

internal fun GraphicsWorld.defineTimelineMotion(path: String, document: Map<String, Any?>) {
    if (path.isEmpty()) throw IllegalArgumentException("Timeline '' was not found.")
    val length = if (document.containsKey("length")) finite(document["length"], "length") else 0.0
    val tracks = if (document.containsKey("tracks")) {
        val list = document["tracks"] as? List<*> ?: throw IllegalArgumentException("tracks must be an array.")
        list.map { value ->
            val track = value as? Map<*, *> ?: throw IllegalArgumentException("a timeline track must be an object.")
            fun text(name: String) = track[name] as? String ?: ""
            TimelineTrack(
                text("kind"), text("id"), text("state"), text("path"), text("scene"),
                if (track.containsKey("time")) finite(track["time"], "time") else 0.0,
            )
        }
    } else emptyList()
    timelines[path] = TimelineDoc(length, tracks)
}

internal fun GraphicsWorld.timelineControlMotion(id: String, action: String) {
    val component = timelineOf(id, action)
    when (action) {
        "play" -> component.timelinePlaying = true
        "pause" -> component.timelinePlaying = false
        "stop" -> {
            component.timelinePlaying = false
            component.timelineClock = 0.0
        }
        else -> throw IllegalArgumentException("Unknown timeline action '$action'.")
    }
}

private fun GraphicsWorld.timelineOf(id: String, action: String): WorldComponent {
    val node = nodes[id]
    if (node == null || node.removing) throw IllegalArgumentException("No graphics object with id '$id'.")
    return node.components.firstOrNull { it.type == "timeline" }
        ?: throw IllegalArgumentException("Graphics object '$id' has no timeline.")
}

internal fun GraphicsWorld.applyParallax() {
    val found = order.firstNotNullOfOrNull { id ->
        val node = nodes[id] ?: return@firstNotNullOfOrNull null
        if (node.removing || !active(node)) return@firstNotNullOfOrNull null
        val component = node.components.firstOrNull { it.type == "camera" && it.enabled } ?: return@firstNotNullOfOrNull null
        worldPose(node)
    }
    val current = found?.let { doubleArrayOf(it.x, it.y, it.z) }
        ?: cameraOverride?.let { doubleArrayOf(it.x, it.y, it.z) }
        ?: doubleArrayOf(0.0, 1.2, 3.4)
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        val component = node.components.firstOrNull { it.type == "parallax" && it.enabled } ?: continue
        val previous = component.parallaxPrev
        if (previous != null) {
            node.pose.x += (current[0] - previous.x) * (1.0 - component.parallaxFactorX)
            node.pose.y += (current[1] - previous.y) * (1.0 - component.parallaxFactorY)
            node.pose.z += (current[2] - previous.z) * (1.0 - component.parallaxFactorZ)
        }
        component.parallaxPrev = RibbonPoint(current[0], current[1], current[2])
    }
}

internal fun GraphicsWorld.stepTimelines() {
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        val timeline = node.components.firstOrNull { it.type == "timeline" && it.enabled } ?: continue
        if (timeline.timelinePlaying == null) timeline.timelinePlaying = timeline.timelinePlayOnAwake
        if (timeline.timelinePlaying != true) continue
        val document = timelines[timeline.timelineSource]
        if (document == null) {
            timelineLog?.invoke("Timeline track 'animator' is unavailable.")
            continue
        }
        val previous = timeline.timelineClock
        val next = previous + frameDt
        timeline.timelineClock = next
        for (track in document.tracks) {
            if (!(previous < track.time && next >= track.time)) continue
            when (track.kind) {
                "animator" -> {
                    val actor = nodes[track.id]
                    val animator = actor?.components?.firstOrNull { it.type == "animator" }
                    if (animator == null || animator.animStates.none { it.name == track.state }) {
                        timelineLog?.invoke("Timeline track 'animator' is unavailable.")
                    } else enterStatePublic(animator, track.state)
                }
                "audio" -> {
                    if (timelineAudio != null) timelineAudio!!.invoke(track.path)
                    else timelineLog?.invoke("Timeline track 'audio' is unavailable.")
                }
                "load" -> {
                    if (timelineScene != null) timelineScene!!.invoke(track.scene)
                    else timelineLog?.invoke("Timeline track 'load' is unavailable.")
                }
                else -> timelineLog?.invoke("Timeline track '${track.kind}' is unavailable.")
            }
        }
    }
}

internal fun GraphicsWorld.enterStatePublic(animator: WorldComponent, name: String) {
    if (animator.animStates.none { it.name == name }) {
        throw IllegalArgumentException("Unknown animator state '$name'.")
    }
    animator.animStateName = name
    animator.animPlaying = true
    animator.animTime = 0.0
}

private fun smoothDamp(current: Double, target: Double, velocity: Double, smooth: Double, dt: Double): Pair<Double, Double> {
    val smoothTime = max(0.0001, smooth)
    val omega = 2.0 / smoothTime
    val x = omega * dt
    val exp = 1.0 / (1.0 + x + 0.48 * x * x + 0.235 * x * x * x)
    val change = current - target
    val temp = (velocity + omega * change) * dt
    return Pair(target + (change + temp) * exp, (velocity - omega * temp) * exp)
}

private fun followAxis(current: Double, goal: Double, dead: Double, speed: Double, smooth: Double, dt: Double): Pair<Double, Double> {
    val delta = goal - current
    var error = 0.0
    if (delta > dead) error = delta - dead
    else if (delta < -dead) error = delta + dead
    return smoothDamp(current, current + error, speed, smooth, dt)
}

internal fun GraphicsWorld.followFrame() {
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        val pose = worldPose(node)
        val follow = node.components.firstOrNull { it.type == "follow" && it.enabled } ?: continue
        val target = nodes[follow.followTarget]
        if (target == null || target.removing) continue
        val goal = worldPose(target)
        val sx = followAxis(pose.x, goal.x, follow.followDeadX, follow.followVx, follow.followSmooth, frameDt)
        val sy = followAxis(pose.y, goal.y, follow.followDeadY, follow.followVy, follow.followSmooth, frameDt)
        val sz = followAxis(pose.z, goal.z, follow.followDeadZ, follow.followVz, follow.followSmooth, frameDt)
        if (node.parentId.isEmpty()) {
            node.pose.x = sx.first
            node.pose.y = sy.first
            node.pose.z = sz.first
        }
        follow.followVx = sx.second
        follow.followVy = sy.second
        follow.followVz = sz.second
    }
}

internal fun installGraphicsMotion() {
    SimHooks.defineClip = { world, path, document -> world.defineClipMotion(path, document) }
    SimHooks.applyClip = { world, id, document, time -> world.applyClipMotion(id, document, time) }
    SimHooks.setParameter = { world, id, index, name, isBoolean, flag, number ->
        world.setParameterMotion(id, index, name, isBoolean, flag, number)
    }
    SimHooks.setTrigger = { world, id, index, name -> world.setTriggerMotion(id, index, name) }
    SimHooks.sampleAnimators = { world -> world.sampleAnimators() }
    SimHooks.defineTimeline = { world, path, document -> world.defineTimelineMotion(path, document) }
    SimHooks.timelineControl = { world, id, action -> world.timelineControlMotion(id, action) }
    SimHooks.applyParallax = { world -> world.applyParallax() }
    SimHooks.stepTimelines = { world -> world.stepTimelines() }
    SimHooks.followFrame = { world -> world.followFrame() }
}
