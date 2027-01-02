package com.marinoland.framework

/* Optional graphics units register these hooks. A missing unit leaves the hook
 * null: stepping does nothing, and a stage call names the missing unit. */

internal object SimHooks {
    var emit: ((GraphicsWorld, String, Double) -> Unit)? = null
    var stepParticles: ((GraphicsWorld, Double) -> Unit)? = null
    var ribbonSegments: ((GraphicsWorld, String) -> List<RibbonSegment>)? = null
    var stepTrails: ((GraphicsWorld) -> Unit)? = null
    var defineClip: ((GraphicsWorld, String, Map<String, Any?>) -> Unit)? = null
    var applyClip: ((GraphicsWorld, String, Map<String, Any?>, Double) -> Unit)? = null
    var setParameter: ((GraphicsWorld, String, Int, String, Boolean, Boolean, Double) -> Unit)? = null
    var setTrigger: ((GraphicsWorld, String, Int, String) -> Unit)? = null
    var sampleAnimators: ((GraphicsWorld) -> Unit)? = null
    var defineTimeline: ((GraphicsWorld, String, Map<String, Any?>) -> Unit)? = null
    var timelineControl: ((GraphicsWorld, String, String) -> Unit)? = null
    var applyParallax: ((GraphicsWorld) -> Unit)? = null
    var stepTimelines: ((GraphicsWorld) -> Unit)? = null
    var followFrame: ((GraphicsWorld) -> Unit)? = null
    var defineTileset: ((GraphicsWorld, String, Map<String, Any?>) -> Unit)? = null
    var tile: ((GraphicsWorld, String, Double, Double) -> Double)? = null
    var setTile: ((GraphicsWorld, String, Double, Double, Double) -> Unit)? = null
    var tilePathJson: ((GraphicsWorld, String, Double, Double, Double, Double) -> String)? = null
    var defineNavDoc: ((GraphicsWorld, String, Map<String, Any?>) -> Unit)? = null
    var navPathJson: ((GraphicsWorld, String, Double, Double, Double, Double) -> String)? = null
    var navBlock: ((GraphicsWorld, String, Double, Double, Double) -> Unit)? = null
    var navClear: ((GraphicsWorld, String) -> Unit)? = null
    var defineMesh3d: ((GraphicsWorld, String, ByteArray) -> Unit)? = null
    var defineMeshMeta: ((GraphicsWorld, String, Map<String, Any?>) -> Unit)? = null
    var defineMaterial: ((GraphicsWorld, String, Map<String, Any?>) -> Unit)? = null
    var pool: ((GraphicsWorld, String, Int, (String) -> String) -> String)? = null
    var acquire: ((GraphicsWorld, String, Double, Double, Double) -> String)? = null
    var release: ((GraphicsWorld, String) -> Unit)? = null
    var stats: ((GraphicsWorld) -> WorldStats)? = null
    var captureJson: ((GraphicsWorld) -> String)? = null
    var applyCapture: ((GraphicsWorld, Any?) -> Unit)? = null
}

internal fun GraphicsWorld.emit(id: String, count: Double) {
    val hook = SimHooks.emit ?: throw IllegalArgumentException("Effects are not in this build.")
    hook(this, id, count)
}

internal fun GraphicsWorld.stepParticles(dt: Double) {
    SimHooks.stepParticles?.invoke(this, dt)
}

internal fun GraphicsWorld.ribbonSegments(id: String): List<RibbonSegment> {
    val hook = SimHooks.ribbonSegments ?: return emptyList()
    return hook(this, id)
}

internal fun GraphicsWorld.finishFrame() {
    SimHooks.stepTrails?.invoke(this)
    SimHooks.followFrame?.invoke(this)
}

internal fun GraphicsWorld.defineClip(path: String, document: Map<String, Any?>) {
    val hook = SimHooks.defineClip ?: throw IllegalArgumentException("Motion is not in this build.")
    hook(this, path, document)
}

internal fun GraphicsWorld.applyClip(id: String, document: Map<String, Any?>, time: Double) {
    val hook = SimHooks.applyClip ?: throw IllegalArgumentException("Motion is not in this build.")
    hook(this, id, document, time)
}

internal fun GraphicsWorld.setParameter(
    id: String,
    index: Int,
    name: String,
    isBoolean: Boolean,
    flag: Boolean,
    number: Double,
) {
    val hook = SimHooks.setParameter ?: throw IllegalArgumentException("Motion is not in this build.")
    hook(this, id, index, name, isBoolean, flag, number)
}

internal fun GraphicsWorld.setTrigger(id: String, index: Int, name: String) {
    val hook = SimHooks.setTrigger ?: throw IllegalArgumentException("Motion is not in this build.")
    hook(this, id, index, name)
}

internal fun GraphicsWorld.defineTimeline(path: String, document: Map<String, Any?>) {
    val hook = SimHooks.defineTimeline ?: throw IllegalArgumentException("Motion is not in this build.")
    hook(this, path, document)
}

internal fun GraphicsWorld.timelineControl(id: String, action: String) {
    val hook = SimHooks.timelineControl ?: throw IllegalArgumentException("Motion is not in this build.")
    hook(this, id, action)
}

internal fun GraphicsWorld.defineTileset(path: String, document: Map<String, Any?>) {
    val hook = SimHooks.defineTileset ?: throw IllegalArgumentException("Tilemaps are not in this build.")
    hook(this, path, document)
}

internal fun GraphicsWorld.tile(id: String, column: Double, row: Double): Double {
    val hook = SimHooks.tile ?: throw IllegalArgumentException("Tilemaps are not in this build.")
    return hook(this, id, column, row)
}

internal fun GraphicsWorld.setTile(id: String, column: Double, row: Double, tile: Double) {
    val hook = SimHooks.setTile ?: throw IllegalArgumentException("Tilemaps are not in this build.")
    hook(this, id, column, row, tile)
}

internal fun GraphicsWorld.tilePathJson(
    id: String,
    fromColumn: Double,
    fromRow: Double,
    toColumn: Double,
    toRow: Double,
): String {
    val hook = SimHooks.tilePathJson ?: throw IllegalArgumentException("Tilemaps are not in this build.")
    return hook(this, id, fromColumn, fromRow, toColumn, toRow)
}

internal fun GraphicsWorld.defineNavDoc(path: String, document: Map<String, Any?>) {
    val hook = SimHooks.defineNavDoc ?: throw IllegalArgumentException("Tilemaps are not in this build.")
    hook(this, path, document)
}

internal fun GraphicsWorld.navPathJson(path: String, fx: Double, fz: Double, tx: Double, tz: Double): String {
    val hook = SimHooks.navPathJson ?: throw IllegalArgumentException("Tilemaps are not in this build.")
    return hook(this, path, fx, fz, tx, tz)
}

internal fun GraphicsWorld.navBlock(path: String, x: Double, z: Double, radius: Double) {
    val hook = SimHooks.navBlock ?: throw IllegalArgumentException("Tilemaps are not in this build.")
    hook(this, path, x, z, radius)
}

internal fun GraphicsWorld.navClear(path: String) {
    val hook = SimHooks.navClear ?: throw IllegalArgumentException("Tilemaps are not in this build.")
    hook(this, path)
}

internal fun GraphicsWorld.defineMesh3d(path: String, bytes: ByteArray) {
    val hook = SimHooks.defineMesh3d ?: throw IllegalArgumentException("Mesh assets are not in this build.")
    hook(this, path, bytes)
}

internal fun GraphicsWorld.pool(path: String, count: Int, readText: (String) -> String): String {
    val hook = SimHooks.pool ?: throw IllegalArgumentException("Pools are not in this build.")
    return hook(this, path, count, readText)
}

internal fun GraphicsWorld.acquire(poolId: String, x: Double, y: Double, z: Double): String {
    val hook = SimHooks.acquire ?: throw IllegalArgumentException("Pools are not in this build.")
    return hook(this, poolId, x, y, z)
}

internal fun GraphicsWorld.release(id: String) {
    val hook = SimHooks.release ?: throw IllegalArgumentException("Pools are not in this build.")
    hook(this, id)
}

internal fun GraphicsWorld.stats(): WorldStats {
    val hook = SimHooks.stats ?: throw IllegalArgumentException("Snapshots are not in this build.")
    return hook(this)
}

internal fun GraphicsWorld.captureJson(): String {
    val hook = SimHooks.captureJson ?: throw IllegalArgumentException("Snapshots are not in this build.")
    return hook(this)
}

internal fun GraphicsWorld.applyCapture(value: Any?) {
    val hook = SimHooks.applyCapture ?: throw IllegalArgumentException("Snapshots are not in this build.")
    hook(this, value)
}
