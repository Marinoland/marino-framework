package com.marinoland.framework

import org.json.JSONArray
import org.json.JSONObject
import kotlin.math.floor

internal fun GraphicsWorld.poolSnapshot(path: String, count: Int, readText: (String) -> String): String {
    if (count < 1 || count > 200) throw IllegalArgumentException("count must be from 1 through 200.")
    val template = poolTemplates.getOrPut(path) {
        loadScene(
            mapOf("objects" to listOf(mapOf("id" to "pool-template", "component" to path))),
            "app.scene", readText,
        ).placements[0]
    }
    val id = "pool-${++poolSerial}"
    val state = PoolState(template, count * 2)
    repeat(count) { state.members.add(spawnPooled(template)) }
    pools[id] = state
    return id
}

private fun GraphicsWorld.spawnPooled(template: Placement): String {
    fun copy(source: Placement, root: Boolean): Placement = source.copy(
        id = uniqueId(),
        parent = "",
        enabled = !root && source.enabled,
        scene = "",
        persist = false,
        base = true,
        pose = source.pose.copy(),
        children = source.children.map { copy(it, false) },
    )
    val placement = copy(template, true)
    place(placement)
    return placement.id
}

internal fun GraphicsWorld.acquireSnapshot(poolId: String, x: Double, y: Double, z: Double): String {
    val pool = pools[poolId] ?: throw IllegalArgumentException("Pool '$poolId' is exhausted.")
    finite(x, "x")
    finite(y, "y")
    finite(z, "z")
    val existing = pool.members.firstOrNull { id ->
        val node = nodes[id]
        node != null && !node.enabled && !node.removing
    }
    val id = if (existing != null) existing else {
        if (pool.members.size >= pool.limit) throw IllegalArgumentException("Pool '$poolId' is exhausted.")
        spawnPooled(pool.template).also { pool.members.add(it) }
    }
    setFields(id, mapOf("x" to x, "y" to y, "z" to z, "enabled" to true))
    return id
}

internal fun GraphicsWorld.releaseSnapshot(id: String) {
    if (!nodes.containsKey(id)) return
    setFields(id, mapOf("enabled" to false))
}

internal fun GraphicsWorld.statsSnapshot(): WorldStats {
    val list = visuals()
    var spriteBatches = 0
    var meshCalls = 0
    var lastSprite: String? = null
    var lastMesh: String? = null
    var lastSliced = false
    var haveSprite = false
    for (item in list) {
        if (item.kind == "mesh") {
            val key = item.shape
            if (key != lastMesh) meshCalls += 1
            lastMesh = key
            lastSprite = null
            lastSliced = false
            haveSprite = false
        } else {
            if (!haveSprite || lastSliced || item.sliced || item.image != lastSprite) {
                spriteBatches += 1
                lastSprite = item.image
            }
            lastSliced = item.sliced
            haveSprite = true
            lastMesh = null
        }
    }
    return WorldStats(0.0, 0.0, 0, order.count { id -> nodes[id]?.removing != true },
        meshCalls + spriteBatches, spriteBatches)
}

internal fun GraphicsWorld.captureJsonSnapshot(): String {
    val nodesArray = JSONArray()
    for (id in orderSnapshot()) {
        val node = nodes[id] ?: continue
        if (node.removing) continue
        val item = JSONObject()
        item.put("id", node.id)
        item.put("scene", node.scene ?: "")
        item.put("x", node.pose.x)
        item.put("y", node.pose.y)
        item.put("z", node.pose.z)
        item.put("rotation", node.pose.rotation)
        item.put("rotationX", node.pose.rotationX)
        item.put("rotationY", node.pose.rotationY)
        item.put("rotationZ", node.pose.rotationZ)
        val components = JSONArray()
        node.components.forEachIndexed { index, component ->
            val fields = JSONObject()
            for ((key, value) in component.stored) {
                if (key == "type" || key == "index") continue
                fields.put(key, value)
            }
            components.put(JSONObject().put("index", index).put("fields", fields))
        }
        item.put("components", components)
        nodesArray.put(item)
    }
    return JSONObject().put("nodes", nodesArray).toString()
}

private fun captureMap(value: Any?, label: String): Map<String, Any?> {
    return when (value) {
        is String -> parseGraphicsDocument(value, label, label)
        is JSONObject -> parseGraphicsDocument(value.toString(), label, label)
        is Map<*, *> -> {
            val result = LinkedHashMap<String, Any?>()
            for ((key, item) in value) if (key is String) result[key] = item
            result
        }
        else -> throw IllegalArgumentException("capture must be an object.")
    }
}

private fun captureFinite(value: Any?, name: String): Double {
    val number = when (value) {
        is Number -> value.toDouble()
        else -> throw IllegalArgumentException("$name must be a finite number.")
    }
    if (!number.isFinite()) throw IllegalArgumentException("$name must be a finite number.")
    return number
}

internal fun GraphicsWorld.applyCaptureSnapshot(value: Any?) {
    val document = captureMap(value, "capture")
    val sourceNodes = document["nodes"] as? List<*> ?: throw IllegalArgumentException("capture must be an object.")
    data class PlannedComponent(val index: Int, val component: WorldComponent)
    data class PlannedNode(val node: WorldNode, val pose: Pose, val components: List<PlannedComponent>)
    val planned = ArrayList<PlannedNode>()
    for (source in sourceNodes) {
        val item = when (source) {
            is JSONObject -> captureMap(source, "capture")
            is Map<*, *> -> captureMap(source, "capture")
            else -> throw IllegalArgumentException("capture must be an object.")
        }
        val id = item["id"] as? String ?: continue
        val node = nodes[id] ?: continue
        if (node.removing) continue
        val pose = Pose(
            x = captureFinite(item["x"], "x"), y = captureFinite(item["y"], "y"),
            z = captureFinite(item["z"], "z"), rotation = captureFinite(item["rotation"], "rotation"),
            rotationX = captureFinite(item["rotationX"], "rotationX"),
            rotationY = captureFinite(item["rotationY"], "rotationY"),
            rotationZ = captureFinite(item["rotationZ"], "rotationZ"),
        )
        val components = ArrayList<PlannedComponent>()
        val entries = item["components"] as? List<*> ?: emptyList<Any?>()
        for (entryValue in entries) {
            val entry = captureMap(entryValue, "capture")
            val rawIndex = captureFinite(entry["index"], "index")
            if (rawIndex != floor(rawIndex)) throw IllegalArgumentException("index must be an integer.")
            val index = rawIndex.toInt()
            val existing = node.components.getOrNull(index) ?: continue
            val fieldsValue = entry["fields"] ?: emptyMap<String, Any?>()
            val fields = captureMap(fieldsValue, "capture")
            val normalized = normalizeComponent(fields + ("type" to existing.type))
            components.add(PlannedComponent(index, normalized))
        }
        planned.add(PlannedNode(node, pose, components))
    }
    for (change in planned) {
        change.node.pose.x = change.pose.x
        change.node.pose.y = change.pose.y
        change.node.pose.z = change.pose.z
        change.node.pose.rotation = change.pose.rotation
        change.node.pose.rotationX = change.pose.rotationX
        change.node.pose.rotationY = change.pose.rotationY
        change.node.pose.rotationZ = change.pose.rotationZ
        for (entry in change.components) {
            val old = change.node.components[entry.index]
            val next = entry.component
            if (old.type == "body2d" && next.type == "body2d") {
                next.physicsVx = old.physicsVx
                next.physicsVy = old.physicsVy
                next.physicsAngularVelocity = old.physicsAngularVelocity
            }
            change.node.components[entry.index] = next
        }
    }
}

internal fun installGraphicsSnapshot() {
    SimHooks.pool = { world, path, count, readText -> world.poolSnapshot(path, count, readText) }
    SimHooks.acquire = { world, poolId, x, y, z -> world.acquireSnapshot(poolId, x, y, z) }
    SimHooks.release = { world, id -> world.releaseSnapshot(id) }
    SimHooks.stats = { world -> world.statsSnapshot() }
    SimHooks.captureJson = { world -> world.captureJsonSnapshot() }
    SimHooks.applyCapture = { world, value -> world.applyCaptureSnapshot(value) }
}
