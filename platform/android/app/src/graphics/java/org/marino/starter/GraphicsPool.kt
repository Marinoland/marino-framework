package org.marino.starter

internal data class PoolState(
    val template: Placement,
    val limit: Int,
    val members: MutableList<String> = ArrayList(),
)

internal fun GraphicsWorld.pool(path: String, count: Int, readText: (String) -> String): String {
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

internal fun GraphicsWorld.acquire(poolId: String, x: Double, y: Double, z: Double): String {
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

internal fun GraphicsWorld.release(id: String) {
    if (!nodes.containsKey(id)) return
    setFields(id, mapOf("enabled" to false))
}
