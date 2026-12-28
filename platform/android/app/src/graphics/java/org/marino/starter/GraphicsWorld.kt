package org.marino.starter

import org.json.JSONArray
import org.json.JSONException
import org.json.JSONObject
import org.json.JSONTokener
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.min
import kotlin.math.sin

internal const val GRAPHICS_MAX_FRAME_DT = 0.1
internal const val GRAPHICS_CALL_LIMIT = 10000

internal val graphicsPoseKeys = listOf(
    "x", "y", "z", "rotation", "rotationX", "rotationY", "rotationZ",
    "scaleX", "scaleY", "scaleZ",
)
/* Field names and defaults match framework/graphics-components.json. */
internal val graphicsSpriteKeys = listOf(
    "width", "height", "anchorX", "anchorY", "circle", "color", "image",
    "sortingLayer", "order", "enabled", "frame", "space", "flipX", "flipY", "tile", "slice",
)
internal val graphicsMeshKeys = listOf("shape", "width", "height", "depth", "color", "enabled")
internal val graphicsLookKeys = listOf(
    "width", "height", "depth", "anchorX", "anchorY", "color", "circle", "image", "shape",
    "sortingLayer", "order", "frame", "space", "flipX", "flipY", "tile", "slice",
)
internal val graphicsCameraKeys = listOf("x", "y", "z", "targetX", "targetY", "targetZ", "fov")
private val scaleKeys = listOf("scaleX", "scaleY", "scaleZ")
private val lifecycleNames = listOf(
    "awake", "start", "update", "fixedUpdate", "lateUpdate", "onEnable", "onDisable", "onDestroy",
)
private val customActionName = Regex("^on[A-Za-z][A-Za-z0-9]*$")

internal data class Pose(
    var x: Double = 0.0,
    var y: Double = 0.0,
    var z: Double = 0.0,
    var rotation: Double = 0.0,
    var rotationX: Double = 0.0,
    var rotationY: Double = 0.0,
    var rotationZ: Double = 0.0,
    var scaleX: Double = 1.0,
    var scaleY: Double = 1.0,
    var scaleZ: Double = 1.0,
) {
    fun assign(name: String, value: Double) {
        when (name) {
            "x" -> x = value
            "y" -> y = value
            "z" -> z = value
            "rotation" -> rotation = value
            "rotationX" -> rotationX = value
            "rotationY" -> rotationY = value
            "rotationZ" -> rotationZ = value
            "scaleX" -> scaleX = value
            "scaleY" -> scaleY = value
            "scaleZ" -> scaleZ = value
        }
    }
}

internal data class WorldComponent(
    val type: String,
    var width: Double = 32.0,
    var height: Double = 32.0,
    var anchorX: Double = 0.5,
    var anchorY: Double = 0.5,
    var circle: Boolean = false,
    var color: String = "#ffffff",
    var image: String = "",
    var shape: String = "box",
    var depth: Double = 1.0,
    var targetX: Double = 0.0,
    var targetY: Double = 0.0,
    var targetZ: Double = 0.0,
    var fov: Double = 45.0,
    val awake: String? = null,
    val start: String? = null,
    val update: String? = null,
    val fixedUpdate: String? = null,
    val lateUpdate: String? = null,
    val onEnable: String? = null,
    val onDisable: String? = null,
    val onDestroy: String? = null,
    var order: Double = 0.0,
    var sortingLayer: Int = 0,
    var enabled: Boolean = true,
    var started: Boolean = false,
    val fields: LinkedHashMap<String, Any?> = LinkedHashMap(),
    val actions: LinkedHashMap<String, String> = LinkedHashMap(),
    var frame: String = "",
    var spaceName: String = "screen",
    var flipX: Boolean = false,
    var flipY: Boolean = false,
    var tile: Boolean = false,
    var hasSlice: Boolean = false,
    var sliceLeft: Double = 0.0,
    var sliceRight: Double = 0.0,
    var sliceTop: Double = 0.0,
    var sliceBottom: Double = 0.0,
    var actionName: String = "",
    var radius: Double = 64.0,
    var baseColor: String = "#ffffff",
    var knobColor: String = "#222222",
    var hasDrive: Boolean = false,
    var driveX: Double = 0.0,
    var driveY: Double = 0.0,
    var animDefault: String = "",
    var animClips: LinkedHashMap<String, String> = LinkedHashMap(),
    var animStates: ArrayList<AnimState> = ArrayList(),
    var animTransitions: ArrayList<AnimTransition> = ArrayList(),
    var animParameters: LinkedHashMap<String, AnimParameter> = LinkedHashMap(),
    var animStateName: String = "",
    var animTime: Double = 0.0,
    var animPlaying: Boolean = false,
    var projection: String = "perspective",
    var cameraSize: Double = 5.0,
    var physicsMotion: String = "dynamic",
    var physicsMass: Double = 1.0,
    var physicsGravityScale: Double = 1.0,
    var physicsFreezeRotation: Boolean = false,
    var physicsWidth: Double = Double.NaN,
    var physicsHeight: Double = Double.NaN,
    var physicsRadius: Double = Double.NaN,
    var physicsTrigger: Boolean = false,
    var physicsStep: Double = 0.4,
    var physicsSlope: Double = 50.0,
    var particleRate: Double = 0.0,
    var particleLife: Double = 1.0,
    var particleSpeed: Double = 0.0,
    var particleAngle: Double = 0.0,
    var particleSpread: Double = 0.0,
    var particleSize: Double = 8.0,
    var particleSizeEnd: Double = 8.0,
    var particleColorEnd: String = "#ffffff",
    var particleMax: Int = 128,
    var particleCredit: Double = 0.0,
    var particles: MutableList<Particle2d> = ArrayList(),
)

internal data class IndexedComponent(
    val component: WorldComponent,
    val index: Int,
)

internal data class Placement(
    val id: String,
    val parent: String,
    val pose: Pose,
    val components: List<WorldComponent>,
    val children: List<Placement>,
    val enabled: Boolean = true,
    val tag: String = "",
    val layer: Int = 0,
    val persist: Boolean = false,
    val scene: String = "",
    val base: Boolean = true,
)

internal data class CameraView(
    val x: Double,
    val y: Double,
    val z: Double,
    val targetX: Double,
    val targetY: Double,
    val targetZ: Double,
    val fov: Double,
    val projection: String = "perspective",
    val size: Double = 5.0,
)

internal data class SpriteDraw(
    val visual: Visual,
    val layer: Int,
    val order: Double,
    val scene: Int,
)

internal data class Visual(
    val id: String,
    val kind: String,
    val x: Double,
    val y: Double,
    val z: Double,
    val width: Double,
    val height: Double,
    val depth: Double,
    val rotation: Double,
    val rotationX: Double,
    val rotationY: Double,
    val rotationZ: Double,
    val anchorX: Double,
    val anchorY: Double,
    val circle: Boolean,
    val color: String,
    val image: String,
    val shape: String,
    val space: String = "screen",
)

internal data class NodeView(
    val id: String,
    val parent: String,
    val children: List<String>,
    val pose: Pose,
    val world: Pose,
    val components: List<WorldComponent>,
    val enabled: Boolean = true,
    val active: Boolean = true,
    val tag: String = "",
    val layer: Int = 0,
    val scene: String = "",
)

internal class ScriptCall(
    val source: String,
    val drops: Boolean,
    val type: String,
    val targetId: String,
    val view: String,
    val time: Double,
    val dt: Double,
    val fields: Map<String, Any?> = emptyMap(),
    val text: String = "",
    val value: Any? = null,
    val checked: Boolean? = null,
    val from: Int = -1,
    val index: Int = -1,
    val place: String = "",
    val timerId: Int = 0,
)

internal data class LoadedScene(
    val camera: Map<String, Any?>?,
    val placements: List<Placement>,
)

private data class PlacementDraft(
    val id: String,
    val component: String?,
    val inline: List<Any?>?,
    val parent: String,
    val pose: Map<String, Double>,
    val look: Map<String, Any?>,
    val children: List<PlacementDraft>,
    val enabled: Boolean = true,
    val tag: String = "",
    val layer: Int = 0,
    val persist: Boolean = false,
    val removed: Set<String> = emptySet(),
)

private data class DefinedComponent(
    val pose: Map<String, Double>,
    val components: List<WorldComponent>,
    val children: List<PlacementDraft>,
)

internal class WorldNode(
    val id: String,
    var parentId: String,
    val pose: Pose,
    val components: MutableList<WorldComponent>,
    var enabled: Boolean = true,
    var tag: String = "",
    var layer: Int = 0,
    var started: Boolean = false,
    var removing: Boolean = false,
    var scene: String = "",
    var persist: Boolean = false,
    var base: Boolean = true,
)

private class WorldTimer(
    val id: Int,
    val kind: String,
    val source: String,
    var remaining: Double,
    val interval: Double,
)

private data class BroadcastExtra(
    val text: String = "",
    val value: Any? = null,
    val checked: Boolean? = null,
    val from: Int = -1,
    val index: Int = -1,
    val place: String = "",
)

internal fun parseGraphicsDocument(text: String, label: String, path: String): Map<String, Any?> {
    val value = try {
        JSONTokener(text).nextValue()
    } catch (error: JSONException) {
        throw IllegalArgumentException("$label file '$path' is not valid JSON.")
    }
    val document = value as? JSONObject
        ?: throw IllegalArgumentException("$label file '$path' must be an object.")
    return jsonToTree(document) as Map<String, Any?>
}

internal fun loadScene(
    document: Any?,
    scenePath: String,
    readText: (String) -> String,
): LoadedScene {
    val scene = defineScene(document)
    val seen = HashSet<String>()
    val placements = scene.objects.map { realize(it, scenePath, readText, emptyList(), seen, scenePath) }
    return LoadedScene(scene.camera, placements)
}

internal fun compileComponent(source: Map<String, Any?>): WorldComponent = normalizeComponent(source)

internal fun poseFromFields(fields: Map<String, Any?>): Pose {
    val pose = Pose()
    for (name in graphicsPoseKeys) {
        if (fields.containsKey(name)) pose.assign(name, readPoseValue(name, fields[name]))
    }
    return pose
}

internal class GraphicsWorld(private val viewId: String) {
    internal val nodes = HashMap<String, WorldNode>()
    internal val order = ArrayList<String>()
    internal val calls = ArrayList<ScriptCall>()
    private var draining = false
    private var time = 0.0
    internal var frameDt = 0.0
    internal var paused = false
    private var timeScale = 1.0
    private var fixedStep = 0.02
    private var accumulator = 0.0
    private var alphaValue = 0.0
    private var cameraOverride: CameraView? = null
    private var serial = 0
    private val timers = ArrayList<WorldTimer>()
    private var timerSerial = 0
    internal val spriteRects = HashMap<String, SpriteSample>()
    internal val clipAssets = HashMap<String, ClipAsset>()
    internal var clipResource: ((String) -> String)? = null
    internal val pointerGrabs = HashMap<Int, Pair<String, Int>>()
    internal val pools = HashMap<String, PoolState>()
    internal val poolTemplates = HashMap<String, Placement>()
    internal var poolSerial = 0

    fun orderSnapshot(): List<String> = order.toList()

    fun exists(id: String): Boolean {
        val node = nodes[id]
        return node != null && !node.removing
    }

    fun uniqueId(): String {
        var id: String
        do {
            serial += 1
            id = "node-$serial"
        } while (nodes.containsKey(id))
        return id
    }

    fun place(spec: Placement, parentId: String = ""): String {
        if (spec.id.isEmpty()) {
            throw IllegalArgumentException("A graphics object requires a non-empty id.")
        }
        if (nodes.containsKey(spec.id)) {
            throw IllegalArgumentException("A graphics object with id '${spec.id}' already exists.")
        }
        val node = WorldNode(
            id = spec.id,
            parentId = "",
            pose = spec.pose.copy(),
            components = spec.components.map { it.detached() }.toMutableList(),
            enabled = spec.enabled,
            tag = spec.tag,
            layer = spec.layer,
            scene = spec.scene,
            persist = spec.persist,
            base = spec.base,
        )
        nodes[node.id] = node
        val chosen = if (parentId.isNotEmpty()) parentId else spec.parent
        try {
            link(node.id, chosen)
            fillPhysicsShapes(node)
        } catch (error: RuntimeException) {
            nodes.remove(node.id)
            throw error
        }
        node.parentId = chosen
        insertOrder(node.id, node.parentId)
        queue(node, "awake")
        if (active(node)) queue(node, "onEnable")
        for (child in spec.children) place(child, node.id)
        return node.id
    }

    fun discard(id: String) {
        if (!nodes.containsKey(id)) return
        val ids = postorder(id)
        val idSet = ids.toSet()
        calls.removeAll { idSet.contains(it.targetId) }
        for (item in ids) forget(item)
    }

    fun remove(id: String) {
        nodeOrThrow(id, "remove")
        for (item in postorder(id)) {
            val node = nodes[item] ?: continue
            if (node.removing) continue
            val live = active(node)
            node.removing = true
            val scripts = orderedScripts(node).filter { it.enabled }
            if (live) {
                for (component in scripts) {
                    val source = scriptAction(component, "onDisable") ?: continue
                    calls.add(eventCall(source, false, "onDisable", node.id, component.fields))
                }
            }
            val destroying = scripts.filter { scriptAction(it, "onDestroy") != null }
            if (destroying.isEmpty()) {
                calls.add(eventCall("", true, "onDestroy", node.id))
            } else {
                destroying.forEachIndexed { index, component ->
                    val source = scriptAction(component, "onDestroy") ?: ""
                    calls.add(eventCall(source, index == destroying.lastIndex, "onDestroy", node.id, component.fields))
                }
            }
        }
    }

    fun setFields(id: String, fields: Map<String, Any?>) {
        val node = nodeOrThrow(id, "set")
        val keepWorld = if (fields.containsKey("keepWorld")) {
            val value = fields["keepWorld"]
            if (value !is Boolean) throw IllegalArgumentException("keepWorld must be a boolean.")
            value
        } else {
            false
        }
        if (keepWorld && !fields.containsKey("parent")) {
            throw IllegalArgumentException("keepWorld requires parent.")
        }
        val held = if (keepWorld) worldPose(node) else null
        if (fields.containsKey("parent")) {
            val next = fields["parent"] as? String
                ?: throw IllegalArgumentException("parent must be a string.")
            if (next != node.parentId) {
                val moving = listOf(node.id) + descendantIds(node.id)
                link(node.id, next)
                val movingSet = moving.toHashSet()
                order.removeAll { movingSet.contains(it) }
                node.parentId = next
                for (item in moving) insertOrder(item, nodes.getValue(item).parentId)
            }
        }
        if (keepWorld && held != null) applyKeptPose(node, held)
        for (name in graphicsPoseKeys) {
            if (fields.containsKey(name)) node.pose.assign(name, readPoseValue(name, fields[name]))
        }
        val look = LinkedHashMap<String, Any?>()
        for (name in graphicsLookKeys) {
            if (fields.containsKey(name)) look[name] = readLookValue(name, fields[name])
        }
        if (fields.containsKey("enabled")) applyEnabled(node, readEnabled(fields["enabled"]))
        if (fields.containsKey("tag")) node.tag = readTag(fields["tag"])
        if (fields.containsKey("layer")) node.layer = readLayer(fields["layer"])
        if (look.isNotEmpty()) applyLook(node.components, look, false)
    }

    fun setComponentEnabled(id: String, index: Int, enabled: Boolean) {
        val node = nodeOrThrow(id, "setComponentEnabled")
        if (index < 0 || index >= node.components.size) {
            throw IllegalArgumentException("Component index $index is out of range.")
        }
        val component = node.components[index]
        val was = component.enabled
        component.enabled = enabled
        if (was == enabled || component.type != "script" || !active(node)) return
        val source = if (was) component.onDisable else component.onEnable
        val type = if (was) "onDisable" else "onEnable"
        if (source != null) calls.add(eventCall(source, false, type, node.id, component.fields))
    }

    fun addComponent(id: String, source: Map<String, Any?>): Int {
        val node = nodeOrThrow(id, "addComponent")
        val component = normalizeComponent(source).detached(started = false)
        node.components.add(component)
        try {
            fillPhysicsShapes(node)
        } catch (error: RuntimeException) {
            node.components.removeAt(node.components.lastIndex)
            throw error
        }
        val awake = scriptAction(component, "awake")
        if (awake != null) calls.add(eventCall(awake, false, "awake", node.id, component.fields))
        if (active(node)) {
            val enable = scriptAction(component, "onEnable")
            if (enable != null) calls.add(eventCall(enable, false, "onEnable", node.id, component.fields))
        }
        return node.components.lastIndex
    }

    fun removeComponent(id: String, index: Int) {
        val node = nodeOrThrow(id, "removeComponent")
        if (index < 0 || index >= node.components.size) {
            throw IllegalArgumentException("Component index $index is out of range.")
        }
        val component = node.components[index]
        val disable = if (active(node)) scriptAction(component, "onDisable") else null
        val destroy = scriptAction(component, "onDestroy")
        val fields = component.fields
        node.components.removeAt(index)
        if (disable != null) calls.add(eventCall(disable, false, "onDisable", node.id, fields))
        if (destroy != null) calls.add(eventCall(destroy, false, "onDestroy", node.id, fields))
    }

    fun components(id: String, type: String): List<IndexedComponent> {
        val node = nodeOrThrow(id, "components")
        if (type != "sprite" && type != "mesh" && type != "camera" && type != "script" &&
            type != "stick" && type != "touchButton" && type != "animator" &&
            type != "body2d" && type != "box2d" && type != "circle2d" && type != "character2d" &&
            type != "particles"
        ) {
            throw IllegalArgumentException("Unknown component type '$type'.")
        }
        return node.components.mapIndexedNotNull { index, item ->
            if (item.type == type) IndexedComponent(item.detached(), index) else null
        }
    }

    fun nodeView(id: String): NodeView {
        val node = nodeOrThrow(id, "node")
        val children = order.filter { candidate ->
            val child = nodes[candidate]
            child != null && child.parentId == id && !child.removing
        }
        return NodeView(
            node.id,
            node.parentId,
            children,
            node.pose.copy(),
            worldPose(node),
            node.components.map { it.detached() },
            node.enabled,
            active(node),
            node.tag,
            node.layer,
            node.scene,
        )
    }

    fun visual(id: String): Visual {
        val node = nodeOrThrow(id, "get")
        val component = node.components.firstOrNull { it.type == "sprite" || it.type == "mesh" }
            ?: throw IllegalArgumentException("Graphics object '$id' has no sprite or mesh.")
        return picture(node, component, id)
    }

    fun visuals(): List<Visual> {
        val meshes = ArrayList<Visual>()
        val sprites = ArrayList<SpriteDraw>()
        val controls = ArrayList<Visual>()
        var scene = 0
        for (id in order) {
            val node = nodes[id] ?: continue
            if (node.removing || !active(node)) continue
            val drawables = node.components.filter { it.type == "sprite" || it.type == "mesh" }
            drawables.forEachIndexed { index, component ->
                if (!component.enabled) return@forEachIndexed
                val visualId = if (drawables.size == 1) id else "$id#$index"
                val visual = picture(node, component, visualId)
                if (component.type == "sprite") {
                    sprites.add(SpriteDraw(visual, component.sortingLayer, component.order, scene))
                } else {
                    meshes.add(visual)
                }
                scene += 1
            }
            val emitter = node.components.firstOrNull { it.type == "particles" && it.enabled }
            if (emitter != null) {
                emitter.particles.forEachIndexed { index, particle ->
                    val visual = Visual(
                        "$id#particle$index", "sprite", particle.x, particle.y, particle.z,
                        particle.size, particle.size, 0.0, 0.0, 0.0, 0.0, 0.0,
                        0.5, 0.5, false, emitter.color, emitter.image, "box", emitter.spaceName,
                    )
                    sprites.add(SpriteDraw(visual, emitter.sortingLayer, emitter.order, scene++))
                }
            }
            val pose = worldPose(node)
            node.components.forEachIndexed { index, component ->
                if (!component.enabled || (component.type != "stick" && component.type != "touchButton")) {
                    return@forEachIndexed
                }
                val radius = component.radius
                val rotation = if (component.spaceName == "world") pose.rotationZ else pose.rotation
                fun controlVisual(suffix: String, x: Double, y: Double, size: Double, color: String) = Visual(
                    "$id#control$index-$suffix", "sprite", x, y, pose.z, size, size, 0.0,
                    rotation, 0.0, 0.0, 0.0, 0.5, 0.5, true, color, "", "box", component.spaceName,
                )
                controls.add(controlVisual("base", pose.x, pose.y, radius * 2, component.baseColor))
                val driven = component.type == "stick" && component.hasDrive
                controls.add(controlVisual("knob",
                    pose.x + if (driven) component.driveX * radius else 0.0,
                    pose.y - if (driven) component.driveY * radius else 0.0, radius, component.knobColor))
            }
        }
        sprites.sortWith(compareBy({ it.layer }, { it.order }, { it.scene }))
        return meshes + sprites.map { it.visual } + controls
    }

    fun cameras(): List<CameraView> {
        cameraOverride?.let { return listOf(it.copy()) }
        for (id in order) {
            val node = nodes[id] ?: continue
            if (node.removing || !active(node)) continue
            val camera = node.components.firstOrNull { it.type == "camera" && it.enabled } ?: continue
            val pose = worldPose(node)
            return listOf(
                CameraView(pose.x, pose.y, pose.z, camera.targetX, camera.targetY, camera.targetZ,
                    camera.fov, camera.projection, camera.cameraSize)
            )
        }
        return emptyList()
    }

    fun setCamera(fields: Map<String, Any?>, replace: Boolean = false) {
        val base = if (replace) null else cameraOverride
        var x = base?.x ?: 0.0
        var y = base?.y ?: 1.2
        var z = base?.z ?: 3.4
        var targetX = base?.targetX ?: 0.0
        var targetY = base?.targetY ?: 0.0
        var targetZ = base?.targetZ ?: 0.0
        var fov = base?.fov ?: 45.0
        var projection = base?.projection ?: "perspective"
        var size = base?.size ?: 5.0
        if (fields.containsKey("x")) x = finite(fields["x"], "x")
        if (fields.containsKey("y")) y = finite(fields["y"], "y")
        if (fields.containsKey("z")) z = finite(fields["z"], "z")
        if (fields.containsKey("targetX")) targetX = finite(fields["targetX"], "targetX")
        if (fields.containsKey("targetY")) targetY = finite(fields["targetY"], "targetY")
        if (fields.containsKey("targetZ")) targetZ = finite(fields["targetZ"], "targetZ")
        if (fields.containsKey("fov")) fov = finite(fields["fov"], "fov")
        if (fields.containsKey("projection")) projection = readLookValue("projection", fields["projection"]) as String
        if (fields.containsKey("size")) {
            size = finite(fields["size"], "size")
            positive(size, "size")
        }
        if (!(fov > 0.0 && fov < 180.0)) {
            throw IllegalArgumentException("fov must be between 0 and 180 degrees.")
        }
        cameraOverride = CameraView(x, y, z, targetX, targetY, targetZ, fov, projection, size)
    }

    fun setPause(value: Boolean) {
        paused = value
    }

    fun setTimeScale(scale: Any?) {
        val number = finite(scale, "timeScale")
        if (number < 0.0) {
            throw IllegalArgumentException("timeScale must be a finite number of 0 or more.")
        }
        timeScale = number
    }

    fun setFixedStep(seconds: Any?) {
        val number = finite(seconds, "fixed step")
        if (!(number > 0.0) || number > 0.1) {
            throw IllegalArgumentException("fixed step must be greater than 0 and at most 0.1.")
        }
        fixedStep = number
    }

    fun alpha(): Double = alphaValue

    fun stepFixed(invoke: (ScriptCall) -> Unit) {
        if (paused || timeScale == 0.0) return
        val slice = fixedStep * timeScale
        if (!(slice > 0.0)) return
        accumulator += frameDt
        val savedTime = time
        val savedDt = frameDt
        val base = savedTime - savedDt
        var count = 0
        while (accumulator + 1e-12 >= slice && count < 4) {
            accumulator -= slice
            if (accumulator < 1e-12) accumulator = 0.0
            count += 1
            time = base + count * slice
            queuePhase("fixedUpdate")
            drain(invoke)
            stepParticles(slice)
        }
        time = savedTime
        frameDt = savedDt
        alphaValue = accumulator / slice
    }

    fun timeValue(): Double = time

    fun isPaused(): Boolean = paused

    fun beginFrame(dt: Double) {
        val step = finite(dt, "dt")
        if (step < 0.0) throw IllegalArgumentException("dt must be a finite number of 0 or more.")
        if (paused) return
        val scaled = min(step, GRAPHICS_MAX_FRAME_DT) * timeScale
        time += scaled
        frameDt = scaled
        for (id in order.toList()) {
            val node = nodes[id] ?: continue
            if (node.removing || !active(node)) continue
            queue(node, "start")
            for (component in node.components) {
                if (component.type == "script") component.started = true
            }
            node.started = true
        }
    }

    fun queuePhase(type: String) {
        if (paused) return
        if (type != "update" && type != "lateUpdate" && type != "fixedUpdate") {
            throw IllegalArgumentException("Unknown world phase '$type'.")
        }
        for (id in order.toList()) {
            val node = nodes[id] ?: continue
            if (!node.removing && node.started && active(node)) queue(node, type)
        }
    }

    fun drain(invoke: (ScriptCall) -> Unit) {
        if (draining) return
        draining = true
        var count = 0
        try {
            while (calls.isNotEmpty()) {
                count += 1
                if (count > GRAPHICS_CALL_LIMIT) {
                    throw IllegalArgumentException("A world script is still creating objects.")
                }
                val call = calls.removeAt(0)
                try {
                    if (call.source.isNotEmpty()) invoke(call)
                } finally {
                    if (call.drops) forget(call.targetId)
                }
            }
        } finally {
            draining = false
        }
    }

    fun hasMotion(): Boolean {
        if (timers.isNotEmpty()) return true
        return order.any { id ->
            val node = nodes[id] ?: return@any false
            if (node.removing) return@any false
            node.components.any { component ->
                component.type == "animator" && component.enabled ||
                    component.type == "particles" && component.enabled && active(node) &&
                    (component.particleRate > 0 || component.particles.isNotEmpty()) ||
                    component.type == "script" && (
                    !component.started || component.update != null || component.lateUpdate != null
                        || component.fixedUpdate != null
                    )
            }
        }
    }

    fun find(id: Any?): String {
        val name = id as? String ?: return ""
        if (name.isEmpty()) return ""
        val node = nodes[name]
        if (node == null || node.removing) return ""
        return name
    }

    fun findTag(tag: Any?): List<String> {
        val name = readTag(tag)
        val found = ArrayList<String>()
        for (id in order) {
            val node = nodes[id] ?: continue
            if (node.removing || node.tag != name) continue
            found.add(id)
        }
        return found
    }

    fun findLayer(layer: Any?): List<String> {
        val number = readLayer(layer)
        val found = ArrayList<String>()
        for (id in order) {
            val node = nodes[id] ?: continue
            if (node.removing || node.layer != number) continue
            found.add(id)
        }
        return found
    }

    fun broadcast(name: Any?, extra: Any?) {
        val kind = name as? String
            ?: throw IllegalArgumentException("Unknown broadcast '${broadcastLabel(name)}'.")
        if (kind != "update" && kind != "lateUpdate" && kind != "fixedUpdate" && !customActionName.matches(kind)) {
            throw IllegalArgumentException("Unknown broadcast '$kind'.")
        }
        val payload = readBroadcastExtra(extra)
        for (id in order) {
            val node = nodes[id] ?: continue
            if (node.removing || !active(node)) continue
            for (component in orderedScripts(node)) {
                val source = scriptAction(component, kind) ?: continue
                if ((kind == "update" || kind == "lateUpdate" || kind == "fixedUpdate") && !component.started) {
                    continue
                }
                if (calls.size >= GRAPHICS_CALL_LIMIT) throw IllegalArgumentException("Too many script calls.")
                calls.add(
                    eventCall(
                        source, false, kind, node.id, component.fields,
                        payload.text, payload.value, payload.checked, payload.from, payload.index, payload.place,
                    )
                )
            }
        }
    }

    fun after(seconds: Any?, source: Any?): Int = scheduleTimer("after", seconds, source)

    fun every(seconds: Any?, source: Any?): Int = scheduleTimer("every", seconds, source)

    fun cancel(id: Any?) {
        val number = (id as? Number)?.toDouble() ?: return
        if (!number.isFinite() || number != floor(number)) return
        if (number < Int.MIN_VALUE.toDouble() || number > Int.MAX_VALUE.toDouble()) return
        timers.removeAll { it.id == number.toInt() }
    }

    fun stepTimers(invoke: (ScriptCall) -> Unit) {
        if (paused) return
        val fired = ArrayList<Int>()
        for (timer in timers) {
            timer.remaining -= frameDt
            var fires = 0
            while (timer.remaining <= 1e-12 && fires < 4) {
                fires += 1
                if (calls.size >= GRAPHICS_CALL_LIMIT) throw IllegalArgumentException("Too many script calls.")
                calls.add(timerCall(timer))
                if (timer.kind == "after") {
                    fired.add(timer.id)
                    break
                }
                timer.remaining += timer.interval
            }
        }
        if (fired.isNotEmpty()) timers.removeAll { fired.contains(it.id) }
        drain(invoke)
    }

    fun loadScene(loaded: LoadedScene, path: String, invoke: (ScriptCall) -> Unit) {
        if (path.isEmpty()) throw IllegalArgumentException("load requires a scene path.")
        val staying = LinkedHashSet<String>()
        for (id in liveIds()) {
            if (nodes.getValue(id).persist) staying.add(id)
        }
        for (id in staying) {
            val node = nodes.getValue(id)
            if (node.parentId.isNotEmpty() && !staying.contains(node.parentId)) {
                setFields(id, mapOf("parent" to ""))
            }
        }
        val doomed = liveIds().filter { !nodes.getValue(it).persist }
        for (id in doomed) {
            val node = nodes[id] ?: continue
            if (!node.removing && node.parentId.isEmpty()) remove(id)
        }
        for (id in liveIds()) {
            if (!nodes.getValue(id).persist) remove(id)
        }
        drain(invoke)
        cancelTimers()
        pools.clear()
        placeLoaded(loaded, path, true)
        drain(invoke)
    }

    fun addScene(loaded: LoadedScene, path: String) {
        if (path.isEmpty()) throw IllegalArgumentException("loadAdditive requires a scene path.")
        placeLoaded(loaded, path, false)
    }

    fun unload(path: Any?) {
        val scenePath = path as? String
        if (scenePath.isNullOrEmpty()) throw IllegalArgumentException("unload requires a scene path.")
        val victims = liveIds().filter { id ->
            val node = nodes.getValue(id)
            node.scene == scenePath && !(node.persist && node.base)
        }
        val victimSet = victims.toHashSet()
        for (id in victims) {
            val node = nodes[id] ?: continue
            if (node.removing) continue
            if (node.parentId.isNotEmpty() && victimSet.contains(node.parentId)) continue
            remove(id)
        }
    }

    private fun scheduleTimer(kind: String, seconds: Any?, source: Any?): Int {
        val delay = finite(seconds, "seconds")
        positive(delay, "seconds")
        val body = source as? String
        if (body == null || body.trim().isEmpty()) {
            throw IllegalArgumentException("source must be a non-empty string.")
        }
        timerSerial += 1
        val interval = if (kind == "every") delay else 0.0
        timers.add(WorldTimer(timerSerial, kind, body, delay, interval))
        return timerSerial
    }

    private fun cancelTimers() {
        timers.clear()
    }

    private fun timerCall(timer: WorldTimer): ScriptCall {
        return eventCall(
            timer.source, false, timer.kind, "", emptyMap(),
            timerId = timer.id, dtOverride = frameDt,
        )
    }

    private fun liveIds(): List<String> {
        return order.filter { id ->
            val node = nodes[id]
            node != null && !node.removing
        }
    }

    private fun hasCamera(): Boolean {
        if (cameraOverride != null) return true
        for (id in order) {
            val node = nodes[id] ?: continue
            if (node.removing || !active(node)) continue
            if (node.components.any { it.type == "camera" && it.enabled }) return true
        }
        return false
    }

    private fun placeLoaded(loaded: LoadedScene, path: String, base: Boolean) {
        val before = liveIds().toHashSet()
        val cameraBefore = hasCamera()
        try {
            for (placement in loaded.placements) place(stampScene(placement, path, base))
            val camera = loaded.camera
            if (camera != null && (base || !cameraBefore)) setCamera(camera, true)
        } catch (error: RuntimeException) {
            rollbackAdded(before)
            throw error
        }
    }

    private fun stampScene(spec: Placement, scene: String, base: Boolean): Placement {
        return spec.copy(
            scene = scene,
            base = base,
            children = spec.children.map { stampScene(it, scene, base) },
        )
    }

    private fun rollbackAdded(before: Set<String>) {
        val fresh = ArrayList<String>()
        for (id in order) {
            if (!before.contains(id)) fresh.add(id)
        }
        for (id in fresh) discard(id)
    }

    private fun picture(node: WorldNode, component: WorldComponent, id: String): Visual {
        val pose = worldPose(node)
        return if (component.type == "sprite") {
            Visual(
                id, "sprite", pose.x, pose.y, pose.z,
                component.width * pose.scaleX, component.height * pose.scaleY, 0.0,
                pose.rotation, pose.rotationX, pose.rotationY, pose.rotationZ,
                component.anchorX, component.anchorY, component.circle,
                component.color, component.image, "box", component.spaceName,
            )
        } else {
            Visual(
                id, "mesh", pose.x, pose.y, pose.z,
                component.width * pose.scaleX, component.height * pose.scaleY, component.depth * pose.scaleZ,
                pose.rotation, pose.rotationX, pose.rotationY, pose.rotationZ,
                0.5, 0.5, false, component.color, "", component.shape,
            )
        }
    }

    internal fun eventCall(
        source: String,
        drops: Boolean,
        type: String,
        targetId: String,
        fields: Map<String, Any?> = emptyMap(),
        text: String = "",
        value: Any? = null,
        checked: Boolean? = null,
        from: Int = -1,
        index: Int = -1,
        place: String = "",
        timerId: Int = 0,
        dtOverride: Double? = null,
    ): ScriptCall {
        val dt = dtOverride ?: when (type) {
            "fixedUpdate" -> fixedStep * timeScale
            "update", "lateUpdate" -> frameDt
            else -> 0.0
        }
        return ScriptCall(
            source, drops, type, targetId, viewId, time, dt, copyFields(fields),
            text, value, checked, from, index, place, timerId,
        )
    }

    fun field(id: String, index: Int, name: String): Any? {
        val script = scriptAt(id, index, "field")
        requireFieldName(name)
        if (!script.fields.containsKey(name)) {
            throw IllegalArgumentException("script has no field '$name'.")
        }
        val value = script.fields.getValue(name)
        return if (value is List<*>) ArrayList(value) else value
    }

    fun setField(id: String, index: Int, name: String, value: Any?) {
        val script = scriptAt(id, index, "setField")
        requireFieldName(name)
        if (!script.fields.containsKey(name)) {
            throw IllegalArgumentException("script has no field '$name'.")
        }
        script.fields[name] = readFieldValue(value, name)
    }

    private fun scriptAt(id: String, index: Int, label: String): WorldComponent {
        val node = nodeOrThrow(id, label)
        if (index < 0 || index >= node.components.size) {
            throw IllegalArgumentException("Component index $index is out of range.")
        }
        val component = node.components[index]
        if (component.type != "script") throw IllegalArgumentException("component is not a script.")
        return component
    }

    private fun requireFieldName(name: String) {
        if (name.isEmpty()) throw IllegalArgumentException("script field name must be a non-empty string.")
    }

    internal fun active(node: WorldNode): Boolean {
        var current: WorldNode? = node
        while (current != null) {
            if (!current.enabled) return false
            current = if (current.parentId.isEmpty()) null else nodes[current.parentId]
        }
        return true
    }

    private fun orderedScripts(node: WorldNode): List<WorldComponent> {
        return node.components.mapIndexed { index, component -> index to component }
            .filter { it.second.type == "script" }
            .sortedWith(compareBy<Pair<Int, WorldComponent>> { it.second.order }.thenBy { it.first })
            .map { it.second }
    }

    private fun subtreeIds(id: String): List<String> {
        return listOf(id) + descendantIds(id).filter { nodes[it]?.removing != true }
    }

    private fun applyEnabled(node: WorldNode, next: Boolean) {
        val was = node.enabled
        if (was == next) {
            node.enabled = next
            return
        }
        if (was && !next) {
            val ids = subtreeIds(node.id).filter { active(nodes.getValue(it)) }
            node.enabled = false
            for (item in ids) queue(nodes.getValue(item), "onDisable")
            return
        }
        node.enabled = true
        for (item in subtreeIds(node.id)) {
            val current = nodes.getValue(item)
            if (active(current)) queue(current, "onEnable")
        }
    }

    private fun queue(node: WorldNode, type: String) {
        for (component in orderedScripts(node)) {
            if (type == "start" && component.started) continue
            if ((type == "update" || type == "lateUpdate" || type == "fixedUpdate") && !component.started) continue
            val source = scriptAction(component, type) ?: continue
            calls.add(eventCall(source, false, type, node.id, component.fields))
        }
    }

    internal fun nodeOrThrow(id: String, label: String): WorldNode {
        if (id.isEmpty()) throw IllegalArgumentException("$label requires a graphics object id.")
        val node = nodes[id]
        if (node == null || node.removing) {
            throw IllegalArgumentException("No graphics object with id '$id'.")
        }
        return node
    }

    private fun isSpace3d(node: WorldNode): Boolean {
        var current: WorldNode? = node
        while (current != null) {
            if (current.components.any { it.type == "mesh" }) return true
            current = if (current.parentId.isEmpty()) null else nodes[current.parentId]
        }
        return false
    }

    private fun applyKeptPose(node: WorldNode, held: Pose) {
        val parent = if (node.parentId.isEmpty()) null else nodes[node.parentId]
        if (parent == null) {
            copyPose(node.pose, held)
            return
        }
        val parentPose = worldPose(parent)
        val scaleX = held.scaleX / parentPose.scaleX
        val scaleY = held.scaleY / parentPose.scaleY
        val scaleZ = held.scaleZ / parentPose.scaleZ
        positive(scaleX, "scaleX")
        positive(scaleY, "scaleY")
        positive(scaleZ, "scaleZ")
        val undone = if (isSpace3d(parent)) {
            inverseEuler(
                held.x - parentPose.x, held.y - parentPose.y, held.z - parentPose.z,
                parentPose.rotationX, parentPose.rotationY, parentPose.rotationZ,
            )
        } else {
            val flat = inverseRotate2(held.x - parentPose.x, held.y - parentPose.y, parentPose.rotation)
            Triple(flat.first, flat.second, held.z - parentPose.z)
        }
        node.pose.x = undone.first / parentPose.scaleX
        node.pose.y = undone.second / parentPose.scaleY
        node.pose.z = undone.third / parentPose.scaleZ
        node.pose.rotation = held.rotation - parentPose.rotation
        node.pose.rotationX = held.rotationX - parentPose.rotationX
        node.pose.rotationY = held.rotationY - parentPose.rotationY
        node.pose.rotationZ = held.rotationZ - parentPose.rotationZ
        node.pose.scaleX = scaleX
        node.pose.scaleY = scaleY
        node.pose.scaleZ = scaleZ
    }

    internal fun worldPose(node: WorldNode): Pose {
        val local = node.pose
        if (node.parentId.isEmpty()) return local.copy()
        val parent = nodes[node.parentId] ?: return local.copy()
        val pose = worldPose(parent)
        val scaledX = local.x * pose.scaleX
        val scaledY = local.y * pose.scaleY
        val scaledZ = local.z * pose.scaleZ
        val turned = if (isSpace3d(parent)) {
            rotateEuler(scaledX, scaledY, scaledZ, pose.rotationX, pose.rotationY, pose.rotationZ)
        } else {
            val flat = rotate2(scaledX, scaledY, pose.rotation)
            Triple(flat.first, flat.second, scaledZ)
        }
        return Pose(
            x = pose.x + turned.first,
            y = pose.y + turned.second,
            z = pose.z + turned.third,
            rotation = pose.rotation + local.rotation,
            rotationX = pose.rotationX + local.rotationX,
            rotationY = pose.rotationY + local.rotationY,
            rotationZ = pose.rotationZ + local.rotationZ,
            scaleX = pose.scaleX * local.scaleX,
            scaleY = pose.scaleY * local.scaleY,
            scaleZ = pose.scaleZ * local.scaleZ,
        )
    }

    private fun descendantIds(id: String): List<String> {
        val found = ArrayList<String>()
        for (candidate in order) {
            var parent = nodes[candidate]?.parentId ?: continue
            while (parent.isNotEmpty()) {
                if (parent == id) {
                    found.add(candidate)
                    break
                }
                parent = nodes[parent]?.parentId ?: ""
            }
        }
        return found
    }

    private fun insertOrder(id: String, parentId: String) {
        if (parentId.isEmpty()) {
            order.add(id)
            return
        }
        val descendants = descendantIds(parentId)
        val after = if (descendants.isNotEmpty()) descendants.last() else parentId
        val index = order.indexOf(after)
        if (index < 0) order.add(id) else order.add(index + 1, id)
    }

    private fun link(nodeId: String, parentId: String) {
        if (parentId.isEmpty()) return
        val parent = nodeOrThrow(parentId, "parent")
        if (parent.id == nodeId || descendantIds(nodeId).contains(parent.id)) {
            throw IllegalArgumentException(
                if (parent.id == nodeId) "A graphics object cannot parent itself."
                else "A graphics object cannot parent one of its descendants."
            )
        }
    }

    private fun postorder(id: String): List<String> {
        val children = order.filter { nodes[it]?.parentId == id }
        val ids = ArrayList<String>()
        for (child in children) ids.addAll(postorder(child))
        ids.add(id)
        return ids
    }

    private fun forget(id: String) {
        if (nodes.remove(id) == null) return
        order.remove(id)
        for (candidate in nodes.values) {
            if (candidate.parentId == id) candidate.parentId = ""
        }
    }
}

private data class SceneDraft(
    val camera: Map<String, Any?>?,
    val objects: List<PlacementDraft>,
)

private fun defineScene(document: Any?): SceneDraft {
    val source = asMap(document, "Scene file must be an object.")
    var camera: Map<String, Any?>? = null
    if (source.containsKey("camera")) {
        val fields = asMap(source["camera"], "Scene camera must be an object.")
        val stored = LinkedHashMap<String, Any?>()
        for (name in graphicsCameraKeys) {
            if (fields.containsKey(name)) stored[name] = finite(fields[name], name)
        }
        val fov = stored["fov"] as? Double
        if (fov != null && !(fov > 0.0 && fov < 180.0)) {
            throw IllegalArgumentException("fov must be between 0 and 180 degrees.")
        }
        if (fields.containsKey("size")) {
            val size = finite(fields["size"], "size")
            positive(size, "size")
            stored["size"] = size
        }
        if (fields.containsKey("projection")) stored["projection"] = readLookValue("projection", fields["projection"])
        camera = stored
    }
    val objects = if (!source.containsKey("objects")) {
        emptyList()
    } else {
        asList(source["objects"], "Scene objects must be an array.")
    }
    return SceneDraft(camera, objects.map { placementFrom(it, false) })
}

private fun defineComponent(document: Any?, path: String): DefinedComponent {
    val source = asMap(document, "Component file '$path' must be an object.")
    val hasKind = source.containsKey("kind")
    val hasList = source.containsKey("components")
    if (hasKind && hasList) {
        throw IllegalArgumentException("A component file cannot set kind and components.")
    }
    if (!hasKind && !hasList) {
        throw IllegalArgumentException("Component '$path' kind must be \"sprite\" or \"mesh\".")
    }
    if (hasKind) {
        val kind = source["kind"]
        if (kind != "sprite" && kind != "mesh") {
            throw IllegalArgumentException("Component '$path' kind must be \"sprite\" or \"mesh\".")
        }
        val fields = LinkedHashMap<String, Any?>()
        fields["type"] = kind
        val names = if (kind == "sprite") graphicsSpriteKeys else graphicsMeshKeys
        for (name in names) {
            if (source.containsKey(name)) fields[name] = source[name]
        }
        return DefinedComponent(
            copyPose(source),
            listOf(normalizeComponent(fields)),
            readChildren(source),
        )
    }
    val components = asList(source["components"], "components must be an array.")
    return DefinedComponent(
        copyPose(source),
        components.map { normalizeComponent(asMap(it, "A component must be an object.")) },
        readChildren(source),
    )
}

private fun realize(
    placement: PlacementDraft,
    basePath: String,
    readText: (String) -> String,
    stack: List<String>,
    seen: MutableSet<String>,
    scenePath: String,
): Placement {
    if (!seen.add(placement.id)) {
        throw IllegalArgumentException("A graphics object with id '${placement.id}' already exists.")
    }
    val defined: DefinedComponent
    val childBase: String
    if (placement.inline != null) {
        defined = defineComponent(
            mapOf("components" to placement.inline, "children" to emptyList<Any>()),
            placement.id,
        )
        childBase = basePath
    } else {
        val componentPath = EmbeddedResources.resolve(basePath, placement.component ?: "")
        if (stack.contains(componentPath)) {
            throw IllegalArgumentException("Component '$componentPath' includes itself.")
        }
        val text = readText(componentPath)
        defined = defineComponent(parseGraphicsDocument(text, "Component", componentPath), componentPath)
        childBase = componentPath
    }
    val components = defined.components.map { it.detached() }.toMutableList()
    applyLook(components, placement.look, true)
    val nestedStack = if (placement.inline != null) stack else stack + childBase
    val children = defined.children.filterNot { it.id in placement.removed }
        .map { realize(it, childBase, readText, nestedStack, seen, scenePath) } +
        placement.children.map { realize(it, basePath, readText, stack, seen, scenePath) }
    return Placement(
        placement.id,
        placement.parent,
        fullPose(defined.pose, placement.pose),
        components,
        children.map { it.copy(parent = "") },
        placement.enabled,
        placement.tag,
        placement.layer,
        placement.persist,
        scenePath,
        true,
    )
}

private fun placementFrom(value: Any?, nested: Boolean): PlacementDraft {
    val source = asMap(value, if (nested) "A child object must be an object." else "A scene object must be an object.")
    val id = source["id"] as? String
    if (id.isNullOrEmpty()) {
        throw IllegalArgumentException(
            if (nested) "A child object requires a non-empty id." else "A scene object requires a non-empty id."
        )
    }
    val hasPath = source.containsKey("component")
    val hasInline = source.containsKey("components")
    if (hasPath && hasInline) {
        throw IllegalArgumentException("Scene object '$id' cannot set component and components.")
    }
    if (!hasPath && !hasInline) {
        throw IllegalArgumentException("Scene object '$id' requires a component.")
    }
    var component: String? = null
    if (hasPath) {
        component = source["component"] as? String
        if (component.isNullOrEmpty()) {
            throw IllegalArgumentException("Scene object '$id' requires a component.")
        }
    }
    val inline = if (hasInline) asList(source["components"], "components must be an array.") else null
    var parent = ""
    if (source.containsKey("parent")) {
        parent = source["parent"] as? String ?: throw IllegalArgumentException("parent must be a string.")
    }
    val enabled = if (source.containsKey("enabled")) readEnabled(source["enabled"]) else true
    val tag = if (source.containsKey("tag")) readTag(source["tag"]) else ""
    val layer = if (source.containsKey("layer")) readLayer(source["layer"]) else 0
    var persist = false
    if (source.containsKey("persist")) {
        val flag = source["persist"]
        if (flag !is Boolean) throw IllegalArgumentException("persist must be a boolean.")
        persist = flag
    }
    val removed = if (source.containsKey("removed")) {
        val values = source["removed"] as? List<*>
            ?: throw IllegalArgumentException("removed must be an array of ids.")
        if (values.any { it !is String }) throw IllegalArgumentException("removed must be an array of ids.")
        values.filterIsInstance<String>().toSet()
    } else emptySet()
    return PlacementDraft(
        id, component, inline, parent, copyPose(source), copyLook(source), readChildren(source),
        enabled, tag, layer, persist, removed,
    )
}

private fun readChildren(source: Map<String, Any?>): List<PlacementDraft> {
    if (!source.containsKey("children")) return emptyList()
    return asList(source["children"], "children must be an array.").map { placementFrom(it, true) }
}

private fun normalizeComponent(source: Map<String, Any?>): WorldComponent {
    val type = source["type"]
    if (type !is String || type.trim().isEmpty()) {
        throw IllegalArgumentException("component.type must be a non-empty string.")
    }
    return when (type) {
        "sprite" -> normalizeSprite(source)
        "mesh" -> normalizeMesh(source)
        "camera" -> normalizeCamera(source)
        "script" -> normalizeScript(source)
        "stick" -> normalizeControl(source, false)
        "touchButton" -> normalizeControl(source, true)
        "animator" -> normalizeAnimator(source)
        "body2d", "box2d", "circle2d", "character2d" -> normalizePhysics2d(source, type)
        "particles" -> normalizeParticles(source)
        else -> throw IllegalArgumentException("Unknown component type '$type'.")
    }
}

private fun normalizeSprite(source: Map<String, Any?>): WorldComponent {
    rejectUnknown(source, graphicsSpriteKeys, "sprite")
    val component = WorldComponent(type = "sprite")
    for (name in graphicsSpriteKeys) {
        if (name == "enabled" || !source.containsKey(name)) continue
        assignLook(component, name, readLookValue(name, source[name]))
    }
    if (source.containsKey("enabled")) component.enabled = readEnabled(source["enabled"])
    if (component.tile && component.hasSlice) {
        throw IllegalArgumentException("sprite does not support tile and slice together.")
    }
    return component
}

private fun normalizeMesh(source: Map<String, Any?>): WorldComponent {
    rejectUnknown(source, graphicsMeshKeys, "mesh")
    val component = WorldComponent(
        type = "mesh",
        shape = "box",
        width = 1.0,
        height = 1.0,
        depth = 1.0,
        color = "#ffffff",
    )
    for (name in graphicsMeshKeys) {
        if (name == "enabled" || !source.containsKey(name)) continue
        assignLook(component, name, readLookValue(name, source[name]))
    }
    if (source.containsKey("enabled")) component.enabled = readEnabled(source["enabled"])
    return component
}

private fun normalizeCamera(source: Map<String, Any?>): WorldComponent {
    rejectUnknown(source, listOf("targetX", "targetY", "targetZ", "fov", "enabled", "projection", "size"), "camera")
    val component = WorldComponent(type = "camera", fov = 45.0)
    for (name in listOf("targetX", "targetY", "targetZ", "fov")) {
        if (!source.containsKey(name)) continue
        val number = finite(source[name], name)
        when (name) {
            "targetX" -> component.targetX = number
            "targetY" -> component.targetY = number
            "targetZ" -> component.targetZ = number
            "fov" -> component.fov = number
        }
    }
    if (!(component.fov > 0.0 && component.fov < 180.0)) {
        throw IllegalArgumentException("fov must be between 0 and 180 degrees.")
    }
    if (source.containsKey("size")) {
        val number = finite(source["size"], "size")
        positive(number, "size")
        component.cameraSize = number
    }
    if (source.containsKey("projection")) {
        component.projection = readLookValue("projection", source["projection"]) as String
    }
    if (source.containsKey("enabled")) component.enabled = readEnabled(source["enabled"])
    return component
}

private fun normalizeScript(source: Map<String, Any?>): WorldComponent {
    var awake: String? = null
    var start: String? = null
    var update: String? = null
    var fixedUpdate: String? = null
    var lateUpdate: String? = null
    var onEnable: String? = null
    var onDisable: String? = null
    var onDestroy: String? = null
    var found = false
    for (name in lifecycleNames) {
        if (!source.containsKey(name)) continue
        val action = actionSource(source[name], "script $name")
        found = true
        when (name) {
            "awake" -> awake = action
            "start" -> start = action
            "update" -> update = action
            "fixedUpdate" -> fixedUpdate = action
            "lateUpdate" -> lateUpdate = action
            "onEnable" -> onEnable = action
            "onDisable" -> onDisable = action
            "onDestroy" -> onDestroy = action
        }
    }
    val fields = if (source.containsKey("fields")) readFields(source["fields"]) else LinkedHashMap()
    val order = if (source.containsKey("order")) finite(source["order"], "order") else 0.0
    val actions = LinkedHashMap<String, String>()
    for (key in source.keys) {
        if (key == "type" || key == "enabled" || key == "fields" || key == "order" || lifecycleNames.contains(key)) {
            continue
        }
        if (customActionName.matches(key)) {
            actions[key] = actionSource(source[key], "script $key")
            found = true
            continue
        }
        throw IllegalArgumentException("script does not support '$key'.")
    }
    val enabled = if (source.containsKey("enabled")) readEnabled(source["enabled"]) else true
    if (!found) throw IllegalArgumentException("script requires a lifecycle function.")
    return WorldComponent(
        type = "script",
        awake = awake,
        start = start,
        update = update,
        fixedUpdate = fixedUpdate,
        lateUpdate = lateUpdate,
        onEnable = onEnable,
        onDisable = onDisable,
        onDestroy = onDestroy,
        order = order,
        enabled = enabled,
        fields = fields,
        actions = actions,
    )
}

private fun scriptAction(component: WorldComponent, type: String): String? {
    if (component.type != "script" || !component.enabled) return null
    val named = when (type) {
        "awake" -> component.awake
        "start" -> component.start
        "update" -> component.update
        "fixedUpdate" -> component.fixedUpdate
        "lateUpdate" -> component.lateUpdate
        "onEnable" -> component.onEnable
        "onDisable" -> component.onDisable
        "onDestroy" -> component.onDestroy
        else -> null
    }
    if (named != null) return named
    return component.actions[type]
}

private fun broadcastLabel(name: Any?): String = when {
    name == null || name === JSONObject.NULL -> "null"
    name is Number -> jsonNumber(name.toDouble())
    name is Boolean -> if (name) "true" else "false"
    else -> name.toString()
}

private fun readBroadcastExtra(extra: Any?): BroadcastExtra {
    val source = broadcastObject(extra) ?: return BroadcastExtra()
    var text = ""
    var value: Any? = null
    var checked: Boolean? = null
    var from = -1
    var index = -1
    var place = ""
    for (key in source.keys) {
        if (key != "text" && key != "value" && key != "checked" &&
            key != "from" && key != "index" && key != "place"
        ) {
            throw IllegalArgumentException("broadcast field '$key' is not an event field.")
        }
        when (key) {
            "text" -> text = readBroadcastString(key, source[key])
            "place" -> place = readBroadcastString(key, source[key])
            "checked" -> checked = readBroadcastChecked(source[key])
            "from" -> from = readWhole(source[key], key)
            "index" -> index = readWhole(source[key], key)
            "value" -> value = readBroadcastValue(source[key])
        }
    }
    return BroadcastExtra(text, value, checked, from, index, place)
}

private fun broadcastObject(extra: Any?): Map<String, Any?>? {
    if (extra == null || extra === JSONObject.NULL) return null
    if (extra is Map<*, *>) {
        val map = LinkedHashMap<String, Any?>()
        for ((key, item) in extra) {
            if (key is String) map[key] = nullIfJson(item)
        }
        return map
    }
    if (extra is JSONObject) {
        val map = LinkedHashMap<String, Any?>()
        val keys = extra.keys()
        while (keys.hasNext()) {
            val key = keys.next()
            map[key] = nullIfJson(extra.get(key))
        }
        return map
    }
    throw IllegalArgumentException("broadcast extra must be an object.")
}

private fun nullIfJson(value: Any?): Any? = if (value == null || value === JSONObject.NULL) null else value

private fun readBroadcastString(name: String, value: Any?): String {
    return value as? String ?: throw IllegalArgumentException("$name must be a string.")
}

private fun readBroadcastChecked(value: Any?): Boolean? {
    if (value == null) return null
    return value as? Boolean ?: throw IllegalArgumentException("checked must be a boolean.")
}

private fun readWhole(value: Any?, name: String): Int {
    val number = (value as? Number)?.toDouble()
        ?: throw IllegalArgumentException("$name must be an integer.")
    if (!number.isFinite() || number != floor(number) ||
        number < Int.MIN_VALUE.toDouble() || number > Int.MAX_VALUE.toDouble()
    ) {
        throw IllegalArgumentException("$name must be an integer.")
    }
    return number.toInt()
}

private fun readBroadcastValue(value: Any?): Any? {
    if (value == null || value is String || value is Boolean) return value
    if (value is Number) {
        val number = value.toDouble()
        if (number.isFinite()) return number
    }
    throw IllegalArgumentException("value must be a number, string, boolean, or null.")
}

private fun applyLook(components: List<WorldComponent>, look: Map<String, Any?>, strict: Boolean) {
    if (look.isEmpty()) return
    val sprite = components.firstOrNull { it.type == "sprite" }
    val mesh = components.firstOrNull { it.type == "mesh" }
    for (name in look.keys) {
        val spriteField = sprite != null && graphicsSpriteKeys.contains(name)
        val meshField = mesh != null && graphicsMeshKeys.contains(name)
        if (!spriteField && !meshField) {
            if (!strict) continue
            val target = when {
                graphicsSpriteKeys.contains(name) && graphicsMeshKeys.contains(name) -> "sprite or mesh"
                graphicsSpriteKeys.contains(name) -> "sprite"
                else -> "mesh"
            }
            throw IllegalArgumentException("Component has no $target to receive '$name'.")
        }
        val value = look.getValue(name)
        if (spriteField && sprite != null) assignLook(sprite, name, value)
        if (meshField && mesh != null) assignLook(mesh, name, value)
    }
    if (sprite != null && sprite.tile && sprite.hasSlice) {
        throw IllegalArgumentException("sprite does not support tile and slice together.")
    }
}

private fun assignLook(component: WorldComponent, name: String, value: Any?) {
    when (name) {
        "width" -> component.width = value as Double
        "height" -> component.height = value as Double
        "depth" -> component.depth = value as Double
        "anchorX" -> component.anchorX = value as Double
        "anchorY" -> component.anchorY = value as Double
        "circle" -> component.circle = value as Boolean
        "color" -> component.color = value as String
        "image" -> component.image = value as String
        "shape" -> component.shape = value as String
        "sortingLayer" -> component.sortingLayer = (value as Number).toInt()
        "order" -> component.order = (value as Number).toDouble()
        "frame" -> component.frame = value as String
        "space" -> component.spaceName = value as String
        "flipX" -> component.flipX = value as Boolean
        "flipY" -> component.flipY = value as Boolean
        "tile" -> component.tile = value as Boolean
        "slice" -> {
            val slice = value as DoubleArray
            component.hasSlice = true
            component.sliceLeft = slice[0]
            component.sliceRight = slice[1]
            component.sliceTop = slice[2]
            component.sliceBottom = slice[3]
        }
    }
}

private fun fullPose(base: Map<String, Double>, extra: Map<String, Double>): Pose {
    val pose = Pose()
    for ((name, value) in base) pose.assign(name, value)
    for ((name, value) in extra) pose.assign(name, value)
    return pose
}

private fun copyPose(source: Map<String, Any?>): Map<String, Double> {
    val stored = LinkedHashMap<String, Double>()
    for (name in graphicsPoseKeys) {
        if (source.containsKey(name)) stored[name] = readPoseValue(name, source[name])
    }
    return stored
}

private fun copyLook(source: Map<String, Any?>): Map<String, Any?> {
    val stored = LinkedHashMap<String, Any?>()
    for (name in graphicsLookKeys) {
        if (source.containsKey(name)) stored[name] = readLookValue(name, source[name])
    }
    return stored
}

private fun readPoseValue(name: String, value: Any?): Double {
    val number = finite(value, name)
    if (scaleKeys.contains(name)) positive(number, name)
    return number
}

private object MissingLayers

internal fun normalizeLayerNames(layers: Any? = MissingLayers): List<String> {
    if (layers === MissingLayers) return List(32) { index -> "Layer$index" }
    if (layers !is List<*>) throw IllegalArgumentException("layers must be an array.")
    if (layers.size > 32) throw IllegalArgumentException("layers accepts at most 32 names.")
    return List(32) { index ->
        if (index < layers.size) {
            val name = layers[index]
            if (name !is String) throw IllegalArgumentException("layers[$index] must be a string.")
            name
        } else {
            "Layer$index"
        }
    }
}

private fun readTag(value: Any?): String {
    if (value !is String) throw IllegalArgumentException("tag must be a string.")
    return value
}

private fun readLayer(value: Any?): Int {
    val number = (value as? Number)?.toDouble()
        ?: throw IllegalArgumentException("layer must be an integer from 0 through 31.")
    if (!number.isFinite() || number != kotlin.math.floor(number) || number < 0.0 || number > 31.0) {
        throw IllegalArgumentException("layer must be an integer from 0 through 31.")
    }
    return number.toInt()
}

private fun readEnabled(value: Any?): Boolean {
    if (value !is Boolean) throw IllegalArgumentException("enabled must be a boolean.")
    return value
}

private fun readLookValue(name: String, value: Any?): Any {
    if (name == "color") return hexColor(value)
    if (name == "circle") {
        if (value !is Boolean) throw IllegalArgumentException("circle must be a boolean.")
        return value
    }
    if (name == "image" || name == "shape" || name == "frame") {
        if (value !is String) throw IllegalArgumentException("$name must be a string.")
        if (name == "shape" && value != "box" && value != "sphere" && value != "plane" && value != "quad" && value != "capsule" && value != "cylinder") {
            throw IllegalArgumentException("shape must be box, sphere, plane, quad, capsule, or cylinder.")
        }
        return value
    }
    if (name == "space" || name == "projection") {
        if (value !is String) throw IllegalArgumentException("$name must be a string.")
        val first = if (name == "space") "screen" else "perspective"
        val second = if (name == "space") "world" else "orthographic"
        if (value != first && value != second) {
            throw IllegalArgumentException("$name must be \"$first\" or \"$second\".")
        }
        return value
    }
    if (name == "flipX" || name == "flipY" || name == "tile") {
        if (value !is Boolean) throw IllegalArgumentException("$name must be a boolean.")
        return value
    }
    if (name == "slice") return readSlice(value)
    if (name == "sortingLayer" || name == "order") {
        val whole = finite(value, name)
        if (whole != floor(whole)) throw IllegalArgumentException("$name must be an integer.")
        return whole
    }
    val number = finite(value, name)
    if (name == "width" || name == "height" || name == "depth") positive(number, name)
    return number
}

private fun readSlice(value: Any?): DoubleArray {
    val source = asMap(value, "slice must be an object.")
    val names = arrayOf("left", "right", "top", "bottom")
    return DoubleArray(4) { index ->
        val label = "slice." + names[index]
        if (!source.containsKey(names[index])) throw IllegalArgumentException("slice needs ${names[index]}.")
        val number = finite(source[names[index]], label)
        if (number < 0.0) throw IllegalArgumentException("$label must be 0 or more.")
        number
    }
}

internal fun rejectUnknown(source: Map<String, Any?>, allowed: List<String>, type: String) {
    for (key in source.keys) {
        if (key == "type" || allowed.contains(key)) continue
        throw IllegalArgumentException("$type does not support '$key'.")
    }
}

private fun actionSource(value: Any?, name: String): String {
    val source = value as? Map<*, *> ?: throw IllegalArgumentException("$name must specify a function.")
    val text = source["function"] as? String
    if (text == null || text.trim().isEmpty()) {
        throw IllegalArgumentException("$name.function must be a non-empty string.")
    }
    return text
}

internal fun finite(value: Any?, name: String): Double {
    val number = (value as? Number)?.toDouble()
    if (number == null || !number.isFinite()) {
        throw IllegalArgumentException("$name must be a finite number.")
    }
    return number
}

internal fun positive(value: Double, name: String) {
    if (!(value > 0.0)) throw IllegalArgumentException("$name must be greater than 0.")
}

internal fun hexColor(value: Any?): String {
    val text = value as? String
    if (text == null || !Regex("^#[0-9A-Fa-f]{6}([0-9A-Fa-f]{2})?$").matches(text)) {
        throw IllegalArgumentException("color must be #RRGGBB or #RRGGBBAA.")
    }
    return text.lowercase()
}

internal fun asMap(value: Any?, message: String): Map<String, Any?> {
    if (value !is Map<*, *>) throw IllegalArgumentException(message)
    val result = LinkedHashMap<String, Any?>()
    for ((key, item) in value) {
        if (key is String) result[key] = item
    }
    return result
}

internal fun asList(value: Any?, message: String): List<Any?> {
    if (value !is List<*>) throw IllegalArgumentException(message)
    return value.map { it }
}

private fun jsonToTree(value: Any?): Any? = when (value) {
    null, JSONObject.NULL -> null
    is JSONObject -> {
        val map = LinkedHashMap<String, Any?>()
        val keys = value.keys()
        while (keys.hasNext()) {
            val key = keys.next()
            map[key] = jsonToTree(value.get(key))
        }
        map
    }
    is JSONArray -> {
        val list = ArrayList<Any?>(value.length())
        for (index in 0 until value.length()) list.add(jsonToTree(value.get(index)))
        list
    }
    is Number -> value.toDouble()
    else -> value
}

private fun WorldComponent.detached(started: Boolean = this.started): WorldComponent {
    return copy(
        started = started,
        fields = copyFields(fields),
        actions = LinkedHashMap(actions),
        animClips = LinkedHashMap(animClips),
        animStates = ArrayList(animStates.map { it.copy() }),
        animTransitions = ArrayList(animTransitions.map { it.copy() }),
        animParameters = LinkedHashMap(animParameters.mapValues { it.value.copy() }),
        particles = particles.mapTo(ArrayList()) { it.copy() },
    )
}

internal fun copyFields(fields: Map<String, Any?>?): LinkedHashMap<String, Any?> {
    val copy = LinkedHashMap<String, Any?>()
    if (fields == null) return copy
    for ((key, value) in fields) {
        copy[key] = if (value is List<*>) ArrayList(value) else value
    }
    return copy
}

private fun fieldMessage(name: String): String {
    return "script field '$name' must be a number, string, boolean, or an array of those."
}

internal fun readFieldValue(value: Any?, name: String): Any {
    when (value) {
        is Number -> {
            val number = value.toDouble()
            if (!number.isFinite()) throw IllegalArgumentException(fieldMessage(name))
            return number
        }
        is String -> return value
        is Boolean -> return value
        is JSONArray -> {
            val list = ArrayList<Any>(value.length())
            for (index in 0 until value.length()) {
                val item = readFieldValue(value.get(index), name)
                if (item is List<*>) throw IllegalArgumentException(fieldMessage(name))
                list.add(item)
            }
            return list
        }
        is List<*> -> {
            val list = ArrayList<Any>(value.size)
            for (item in value) {
                val stored = readFieldValue(item, name)
                if (stored is List<*>) throw IllegalArgumentException(fieldMessage(name))
                list.add(stored)
            }
            return list
        }
        else -> throw IllegalArgumentException(fieldMessage(name))
    }
}

internal fun readFields(value: Any?): LinkedHashMap<String, Any?> {
    val source = when (value) {
        is JSONObject -> {
            val map = LinkedHashMap<String, Any?>()
            val keys = value.keys()
            while (keys.hasNext()) {
                val key = keys.next()
                map[key] = value.get(key)
            }
            map
        }
        is Map<*, *> -> {
            val map = LinkedHashMap<String, Any?>()
            for ((key, item) in value) {
                if (key is String) map[key] = item
            }
            map
        }
        else -> throw IllegalArgumentException("fields must be an object.")
    }
    val stored = LinkedHashMap<String, Any?>()
    for ((key, item) in source) {
        if (key.isEmpty()) throw IllegalArgumentException("script field name must be a non-empty string.")
        stored[key] = readFieldValue(item, key)
    }
    return stored
}

internal fun eventExtrasJson(call: ScriptCall): String {
    val parts = ArrayList<String>()
    if (call.text.isNotEmpty()) parts.add(jsonString("text") + ":" + jsonString(call.text))
    if (call.value != null) parts.add(jsonString("value") + ":" + jsonAny(call.value))
    val checked = call.checked
    if (checked != null) parts.add(jsonString("checked") + ":" + if (checked) "true" else "false")
    if (call.from != -1) parts.add(jsonString("from") + ":" + jsonNumber(call.from.toDouble()))
    if (call.index != -1) parts.add(jsonString("index") + ":" + jsonNumber(call.index.toDouble()))
    if (call.place.isNotEmpty()) parts.add(jsonString("place") + ":" + jsonString(call.place))
    if (parts.isEmpty()) return ""
    return parts.joinToString(prefix = "{", postfix = "}", separator = ",")
}

internal fun fieldsJson(fields: Map<String, Any?>?): String {
    if (fields.isNullOrEmpty()) return ""
    return buildString {
        append('{')
        fields.entries.forEachIndexed { index, (key, value) ->
            if (index > 0) append(',')
            append(jsonString(key))
            append(':')
            append(jsonAny(value))
        }
        append('}')
    }
}

private fun jsonAny(value: Any?): String = when (value) {
    is Number -> jsonNumber(value.toDouble())
    is String -> jsonString(value)
    is Boolean -> if (value) "true" else "false"
    is List<*> -> value.joinToString(prefix = "[", postfix = "]", separator = ",") { jsonAny(it) }
    else -> "null"
}

private fun jsonNumber(value: Double): String {
    if (value == 0.0) return "0"
    if (value.isFinite() && value == floor(value) && abs(value) < 1e15) return value.toLong().toString()
    return value.toString()
}

private fun jsonString(text: String): String {
    val builder = StringBuilder("\"")
    for (character in text) {
        when (character) {
            '"', '\\' -> {
                builder.append('\\')
                builder.append(character)
            }
            '\b' -> builder.append("\\b")
            '\u000C' -> builder.append("\\f")
            '\n' -> builder.append("\\n")
            '\r' -> builder.append("\\r")
            '\t' -> builder.append("\\t")
            else -> {
                if (character.code < 0x20) builder.append("\\u").append(character.code.toString(16).padStart(4, '0'))
                else builder.append(character)
            }
        }
    }
    builder.append('"')
    return builder.toString()
}

private fun copyPose(target: Pose, source: Pose) {
    target.x = source.x
    target.y = source.y
    target.z = source.z
    target.rotation = source.rotation
    target.rotationX = source.rotationX
    target.rotationY = source.rotationY
    target.rotationZ = source.rotationZ
    target.scaleX = source.scaleX
    target.scaleY = source.scaleY
    target.scaleZ = source.scaleZ
}

private fun inverseRotate2(x: Double, y: Double, degrees: Double): Pair<Double, Double> {
    val angle = Math.toRadians(degrees)
    val cosine = cos(angle)
    val sine = sin(angle)
    return Pair(cosine * x + sine * y, -sine * x + cosine * y)
}

private fun inverseEuler(
    x0: Double,
    y0: Double,
    z0: Double,
    rx: Double,
    ry: Double,
    rz: Double,
): Triple<Double, Double, Double> {
    var x = x0
    var y = y0
    var z = z0
    if (rx != 0.0) {
        val angle = Math.toRadians(-rx)
        val cosine = cos(angle)
        val sine = sin(angle)
        val nextY = y * cosine - z * sine
        val nextZ = y * sine + z * cosine
        y = nextY
        z = nextZ
    }
    if (ry != 0.0) {
        val angle = Math.toRadians(-ry)
        val cosine = cos(angle)
        val sine = sin(angle)
        val nextX = x * cosine + z * sine
        val nextZ = -x * sine + z * cosine
        x = nextX
        z = nextZ
    }
    if (rz != 0.0) {
        val angle = Math.toRadians(-rz)
        val cosine = cos(angle)
        val sine = sin(angle)
        val nextX = x * cosine - y * sine
        val nextY = x * sine + y * cosine
        x = nextX
        y = nextY
    }
    return Triple(x, y, z)
}

private fun rotate2(x: Double, y: Double, degrees: Double): Pair<Double, Double> {
    val angle = Math.toRadians(degrees)
    val cosine = cos(angle)
    val sine = sin(angle)
    return Pair(x * cosine - y * sine, x * sine + y * cosine)
}

private fun rotateEuler(
    x0: Double,
    y0: Double,
    z0: Double,
    rx: Double,
    ry: Double,
    rz: Double,
): Triple<Double, Double, Double> {
    var x = x0
    var y = y0
    var z = z0
    if (rz != 0.0) {
        val angle = Math.toRadians(rz)
        val cosine = cos(angle)
        val sine = sin(angle)
        val nextX = x * cosine - y * sine
        val nextY = x * sine + y * cosine
        x = nextX
        y = nextY
    }
    if (ry != 0.0) {
        val angle = Math.toRadians(ry)
        val cosine = cos(angle)
        val sine = sin(angle)
        val nextX = x * cosine + z * sine
        val nextZ = -x * sine + z * cosine
        x = nextX
        z = nextZ
    }
    if (rx != 0.0) {
        val angle = Math.toRadians(rx)
        val cosine = cos(angle)
        val sine = sin(angle)
        val nextY = y * cosine - z * sine
        val nextZ = y * sine + z * cosine
        y = nextY
        z = nextZ
    }
    return Triple(x, y, z)
}
