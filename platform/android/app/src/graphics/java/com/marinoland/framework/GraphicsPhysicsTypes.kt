package com.marinoland.framework

import kotlin.math.max

internal data class ContactKey2d(val a: String, val b: String, val trigger: Boolean)

internal data class CharacterMove2d(val x: Double, val y: Double, val grounded: Boolean)
internal data class BodyState2d(
    val x: Double,
    val y: Double,
    val vx: Double,
    val vy: Double,
    val rotation: Double,
)
internal data class RaycastHit2d(
    val id: String,
    val x: Double,
    val y: Double,
    val nx: Double,
    val ny: Double,
    val distance: Double,
)

internal data class RaycastHit3d(
    val id: String,
    val x: Double,
    val y: Double,
    val z: Double,
    val nx: Double,
    val ny: Double,
    val nz: Double,
    val distance: Double,
)

internal data class BodyState3d(
    val x: Double,
    val y: Double,
    val z: Double,
    val vx: Double,
    val vy: Double,
    val vz: Double,
)

internal data class MoveResult3d(val x: Double, val y: Double, val z: Double, val grounded: Boolean)

internal class Mesh3dData(
    val positions: DoubleArray,
    val indices: IntArray,
    val minX: Double,
    val maxX: Double,
    val minY: Double,
    val maxY: Double,
    val minZ: Double,
    val maxZ: Double,
    val renderVertices: FloatArray = FloatArray(0),
    val renderUvs: FloatArray = FloatArray(0),
    val renderVertexCount: Int = 0,
)

internal data class MaterialData(
    val shader: String,
    val color: String,
    val albedo: String,
    val cutoff: Double,
    val blend: String,
)

internal data class MeshSkinBone(val inverseBind: DoubleArray)

internal data class MeshSkinData(
    val bones: List<MeshSkinBone>,
    val joints: List<IntArray>,
    val weights: List<DoubleArray>,
)

internal fun fillPhysicsShapes(node: WorldNode) {
    val body3d = node.components.firstOrNull { it.type == "body3d" }
    val mesh3d = node.components.firstOrNull { it.type == "mesh3d" }
    if (node.components.any { it.type == "body2d" } && body3d != null) {
        throw IllegalArgumentException("Node '${node.id}' has both body2d and body3d.")
    }
    if (mesh3d != null) {
        val motion = body3d?.stored?.get("motion") as? String ?: "dynamic"
        if (body3d == null || motion != "static") throw IllegalArgumentException("mesh3d requires a static body.")
    }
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

