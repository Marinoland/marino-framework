package org.marino.starter

import org.json.JSONArray
import org.json.JSONException
import org.json.JSONObject
import org.json.JSONTokener
import kotlin.math.cos
import kotlin.math.min
import kotlin.math.sin

internal const val GRAPHICS_MAX_FRAME_DT = 0.1
private const val CALL_LIMIT = 10000

internal val graphicsPoseKeys = listOf(
    "x", "y", "z", "rotation", "rotationX", "rotationY", "rotationZ",
    "scaleX", "scaleY", "scaleZ",
)
internal val graphicsSpriteKeys = listOf(
    "width", "height", "anchorX", "anchorY", "circle", "color", "image",
)
internal val graphicsMeshKeys = listOf("shape", "width", "height", "depth", "color")
internal val graphicsLookKeys = listOf(
    "width", "height", "depth", "anchorX", "anchorY", "color", "circle", "image", "shape",
)
internal val graphicsCameraKeys = listOf("x", "y", "z", "targetX", "targetY", "targetZ", "fov")
private val scaleKeys = listOf("scaleX", "scaleY", "scaleZ")
private val lifecycleNames = listOf("awake", "start", "update", "lateUpdate", "onDestroy")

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
    val lateUpdate: String? = null,
    val onDestroy: String? = null,
)

internal data class Placement(
    val id: String,
    val parent: String,
    val pose: Pose,
    val components: List<WorldComponent>,
    val children: List<Placement>,
)

internal data class CameraView(
    val x: Double,
    val y: Double,
    val z: Double,
    val targetX: Double,
    val targetY: Double,
    val targetZ: Double,
    val fov: Double,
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
)

internal data class NodeView(
    val id: String,
    val parent: String,
    val children: List<String>,
    val pose: Pose,
    val world: Pose,
    val components: List<WorldComponent>,
)

internal class ScriptCall(
    val source: String,
    val drops: Boolean,
    val type: String,
    val targetId: String,
    val view: String,
    val time: Double,
    val dt: Double,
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
)

private data class DefinedComponent(
    val pose: Map<String, Double>,
    val components: List<WorldComponent>,
    val children: List<PlacementDraft>,
)

private class WorldNode(
    val id: String,
    var parentId: String,
    val pose: Pose,
    val components: MutableList<WorldComponent>,
    var started: Boolean = false,
    var removing: Boolean = false,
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
    val placements = scene.objects.map { realize(it, scenePath, readText, emptyList(), seen) }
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
    private val nodes = HashMap<String, WorldNode>()
    private val order = ArrayList<String>()
    private val calls = ArrayList<ScriptCall>()
    private var draining = false
    private var time = 0.0
    private var frameDt = 0.0
    private var paused = false
    private var timeScale = 1.0
    private var cameraOverride: CameraView? = null
    private var serial = 0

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
            components = spec.components.map { it.copy() }.toMutableList(),
        )
        nodes[node.id] = node
        val chosen = if (parentId.isNotEmpty()) parentId else spec.parent
        try {
            link(node.id, chosen)
        } catch (error: RuntimeException) {
            nodes.remove(node.id)
            throw error
        }
        node.parentId = chosen
        insertOrder(node.id, node.parentId)
        queue(node, "awake")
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
            node.removing = true
            val sources = node.components.mapNotNull { scriptAction(it, "onDestroy") }.toMutableList()
            if (sources.isEmpty()) sources.add("")
            sources.forEachIndexed { index, source ->
                calls.add(eventCall(source, index == sources.lastIndex, "onDestroy", node.id))
            }
        }
    }

    fun setFields(id: String, fields: Map<String, Any?>) {
        val node = nodeOrThrow(id, "set")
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
        for (name in graphicsPoseKeys) {
            if (fields.containsKey(name)) node.pose.assign(name, readPoseValue(name, fields[name]))
        }
        val look = LinkedHashMap<String, Any?>()
        for (name in graphicsLookKeys) {
            if (fields.containsKey(name)) look[name] = readLookValue(name, fields[name])
        }
        if (look.isNotEmpty()) applyLook(node.components, look, false)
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
            node.components.map { it.copy() },
        )
    }

    fun visual(id: String): Visual {
        val node = nodeOrThrow(id, "get")
        val component = node.components.firstOrNull { it.type == "sprite" || it.type == "mesh" }
            ?: throw IllegalArgumentException("Graphics object '$id' has no sprite or mesh.")
        return picture(node, component, id)
    }

    fun visuals(): List<Visual> {
        val pictures = ArrayList<Visual>()
        for (id in order) {
            val node = nodes[id] ?: continue
            if (node.removing) continue
            val drawables = node.components.filter { it.type == "sprite" || it.type == "mesh" }
            drawables.forEachIndexed { index, component ->
                val visualId = if (drawables.size == 1) id else "$id#$index"
                pictures.add(picture(node, component, visualId))
            }
        }
        return pictures
    }

    fun cameras(): List<CameraView> {
        cameraOverride?.let { return listOf(it.copy()) }
        for (id in order) {
            val node = nodes[id] ?: continue
            if (node.removing) continue
            val camera = node.components.firstOrNull { it.type == "camera" } ?: continue
            val pose = worldPose(node)
            return listOf(
                CameraView(pose.x, pose.y, pose.z, camera.targetX, camera.targetY, camera.targetZ, camera.fov)
            )
        }
        return emptyList()
    }

    fun setCamera(fields: Map<String, Any?>) {
        var x = cameraOverride?.x ?: 0.0
        var y = cameraOverride?.y ?: 1.2
        var z = cameraOverride?.z ?: 3.4
        var targetX = cameraOverride?.targetX ?: 0.0
        var targetY = cameraOverride?.targetY ?: 0.0
        var targetZ = cameraOverride?.targetZ ?: 0.0
        var fov = cameraOverride?.fov ?: 45.0
        if (fields.containsKey("x")) x = finite(fields["x"], "x")
        if (fields.containsKey("y")) y = finite(fields["y"], "y")
        if (fields.containsKey("z")) z = finite(fields["z"], "z")
        if (fields.containsKey("targetX")) targetX = finite(fields["targetX"], "targetX")
        if (fields.containsKey("targetY")) targetY = finite(fields["targetY"], "targetY")
        if (fields.containsKey("targetZ")) targetZ = finite(fields["targetZ"], "targetZ")
        if (fields.containsKey("fov")) fov = finite(fields["fov"], "fov")
        if (!(fov > 0.0 && fov < 180.0)) {
            throw IllegalArgumentException("fov must be between 0 and 180 degrees.")
        }
        cameraOverride = CameraView(x, y, z, targetX, targetY, targetZ, fov)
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
            if (node.removing || node.started) continue
            queue(node, "start")
            node.started = true
        }
    }

    fun queuePhase(type: String) {
        if (paused) return
        if (type != "update" && type != "lateUpdate") {
            throw IllegalArgumentException("Unknown world phase '$type'.")
        }
        for (id in order.toList()) {
            val node = nodes[id] ?: continue
            if (!node.removing && node.started) queue(node, type)
        }
    }

    fun drain(invoke: (ScriptCall) -> Unit) {
        if (draining) return
        draining = true
        var count = 0
        try {
            while (calls.isNotEmpty()) {
                count += 1
                if (count > CALL_LIMIT) {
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

    fun hasMotion(): Boolean = order.any { id ->
        val node = nodes[id] ?: return@any false
        if (node.removing) return@any false
        node.components.any { component ->
            component.type == "script" && (
                !node.started || component.update != null || component.lateUpdate != null
                )
        }
    }

    private fun picture(node: WorldNode, component: WorldComponent, id: String): Visual {
        val pose = worldPose(node)
        return if (component.type == "sprite") {
            Visual(
                id, "sprite", pose.x, pose.y, pose.z,
                component.width * pose.scaleX, component.height * pose.scaleY, 0.0,
                pose.rotation, pose.rotationX, pose.rotationY, pose.rotationZ,
                component.anchorX, component.anchorY, component.circle,
                component.color, component.image, "box",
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

    private fun eventCall(source: String, drops: Boolean, type: String, targetId: String): ScriptCall {
        val dt = if (type == "update" || type == "lateUpdate") frameDt else 0.0
        return ScriptCall(source, drops, type, targetId, viewId, time, dt)
    }

    private fun queue(node: WorldNode, type: String) {
        for (component in node.components) {
            val source = scriptAction(component, type) ?: continue
            calls.add(eventCall(source, false, type, node.id))
        }
    }

    private fun nodeOrThrow(id: String, label: String): WorldNode {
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

    private fun worldPose(node: WorldNode): Pose {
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
    val components = defined.components.map { it.copy() }.toMutableList()
    applyLook(components, placement.look, true)
    val nestedStack = if (placement.inline != null) stack else stack + childBase
    val children = defined.children.map { realize(it, childBase, readText, nestedStack, seen) } +
        placement.children.map { realize(it, basePath, readText, stack, seen) }
    return Placement(
        placement.id,
        placement.parent,
        fullPose(defined.pose, placement.pose),
        components,
        children.map { it.copy(parent = "") },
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
    return PlacementDraft(id, component, inline, parent, copyPose(source), copyLook(source), readChildren(source))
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
        else -> throw IllegalArgumentException("Unknown component type '$type'.")
    }
}

private fun normalizeSprite(source: Map<String, Any?>): WorldComponent {
    rejectUnknown(source, graphicsSpriteKeys, "sprite")
    val component = WorldComponent(type = "sprite")
    for (name in graphicsSpriteKeys) {
        if (source.containsKey(name)) assignLook(component, name, readLookValue(name, source[name]))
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
        if (source.containsKey(name)) assignLook(component, name, readLookValue(name, source[name]))
    }
    return component
}

private fun normalizeCamera(source: Map<String, Any?>): WorldComponent {
    rejectUnknown(source, listOf("targetX", "targetY", "targetZ", "fov"), "camera")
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
    return component
}

private fun normalizeScript(source: Map<String, Any?>): WorldComponent {
    var awake: String? = null
    var start: String? = null
    var update: String? = null
    var lateUpdate: String? = null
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
            "lateUpdate" -> lateUpdate = action
            "onDestroy" -> onDestroy = action
        }
    }
    for (key in source.keys) {
        if (key == "type" || lifecycleNames.contains(key)) continue
        throw IllegalArgumentException("script does not support '$key'.")
    }
    if (!found) throw IllegalArgumentException("script requires a lifecycle function.")
    return WorldComponent(
        type = "script",
        awake = awake,
        start = start,
        update = update,
        lateUpdate = lateUpdate,
        onDestroy = onDestroy,
    )
}

private fun scriptAction(component: WorldComponent, type: String): String? {
    if (component.type != "script") return null
    return when (type) {
        "awake" -> component.awake
        "start" -> component.start
        "update" -> component.update
        "lateUpdate" -> component.lateUpdate
        "onDestroy" -> component.onDestroy
        else -> null
    }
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

private fun readLookValue(name: String, value: Any?): Any {
    if (name == "color") return hexColor(value)
    if (name == "circle") {
        if (value !is Boolean) throw IllegalArgumentException("circle must be a boolean.")
        return value
    }
    if (name == "image" || name == "shape") {
        if (value !is String) throw IllegalArgumentException("$name must be a string.")
        if (name == "shape" && value != "box") throw IllegalArgumentException("shape must be \"box\".")
        return value
    }
    val number = finite(value, name)
    if (name == "width" || name == "height" || name == "depth") positive(number, name)
    return number
}

private fun rejectUnknown(source: Map<String, Any?>, allowed: List<String>, type: String) {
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

private fun finite(value: Any?, name: String): Double {
    val number = (value as? Number)?.toDouble()
    if (number == null || !number.isFinite()) {
        throw IllegalArgumentException("$name must be a finite number.")
    }
    return number
}

private fun positive(value: Double, name: String) {
    if (!(value > 0.0)) throw IllegalArgumentException("$name must be greater than 0.")
}

private fun hexColor(value: Any?): String {
    val text = value as? String
    if (text == null || !Regex("^#[0-9A-Fa-f]{6}([0-9A-Fa-f]{2})?$").matches(text)) {
        throw IllegalArgumentException("color must be #RRGGBB or #RRGGBBAA.")
    }
    return text.lowercase()
}

private fun asMap(value: Any?, message: String): Map<String, Any?> {
    if (value !is Map<*, *>) throw IllegalArgumentException(message)
    val result = LinkedHashMap<String, Any?>()
    for ((key, item) in value) {
        if (key is String) result[key] = item
    }
    return result
}

private fun asList(value: Any?, message: String): List<Any?> {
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

private fun rotate2(x: Double, y: Double, degrees: Double): Pair<Double, Double> {
    val angle = Math.toRadians(degrees)
    val cosine = cos(angle)
    val sine = sin(angle)
    return Pair(x * cosine + y * sine, x * sine + y * cosine)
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
