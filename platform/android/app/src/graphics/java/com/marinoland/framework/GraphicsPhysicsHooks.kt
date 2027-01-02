package com.marinoland.framework

/* Result records stay with the world so stage methods compile when a solver
 * file is omitted. The solver files register these hooks. */

internal object PhysicsHooks {
    var normalize2d: ((Map<String, Any?>, String) -> WorldComponent)? = null
    var step2d: ((GraphicsWorld, Double) -> Unit)? = null
    var hasDynamic2d: ((GraphicsWorld) -> Boolean)? = null
    var setGravity: ((GraphicsWorld, Double, Double) -> Unit)? = null
    var setPhysicsMatrix: ((GraphicsWorld, List<*>) -> Unit)? = null
    var setVelocity: ((GraphicsWorld, String, Double, Double) -> Unit)? = null
    var bodyState: ((GraphicsWorld, String) -> BodyState2d)? = null
    var raycast2d: ((GraphicsWorld, Double, Double, Double, Double, Long) -> RaycastHit2d?)? = null
    var overlap2d: ((GraphicsWorld, Double, Double, Double, Long) -> List<String>)? = null
    var move2d: ((GraphicsWorld, String, Double, Double) -> CharacterMove2d)? = null
    var step3d: ((GraphicsWorld, Double) -> Unit)? = null
    var setVelocity3d: ((GraphicsWorld, String, Double, Double, Double) -> Unit)? = null
    var bodyState3d: ((GraphicsWorld, String) -> BodyState3d)? = null
    var move3d: ((GraphicsWorld, String, Double, Double, Double) -> MoveResult3d)? = null
    var raycast3d: ((GraphicsWorld, Double, Double, Double, Double, Double, Double, Long) -> RaycastHit3d?)? = null
}

internal fun GraphicsWorld.setGravity(x: Double, y: Double) {
    val hook = PhysicsHooks.setGravity ?: throw IllegalArgumentException("2D physics is not in this build.")
    hook(this, x, y)
}

internal fun GraphicsWorld.setPhysicsMatrix(rows: List<*>) {
    val hook = PhysicsHooks.setPhysicsMatrix ?: throw IllegalArgumentException("2D physics is not in this build.")
    hook(this, rows)
}

internal fun GraphicsWorld.setVelocity(id: String, vx: Double, vy: Double) {
    val hook = PhysicsHooks.setVelocity ?: throw IllegalArgumentException("2D physics is not in this build.")
    hook(this, id, vx, vy)
}

internal fun GraphicsWorld.bodyState(id: String): BodyState2d {
    val hook = PhysicsHooks.bodyState ?: throw IllegalArgumentException("2D physics is not in this build.")
    return hook(this, id)
}

internal fun GraphicsWorld.raycast2d(
    x: Double,
    y: Double,
    dx: Double,
    dy: Double,
    mask: Long = 0xffffffffL,
): RaycastHit2d? {
    val hook = PhysicsHooks.raycast2d ?: throw IllegalArgumentException("2D physics is not in this build.")
    return hook(this, x, y, dx, dy, mask)
}

internal fun GraphicsWorld.overlap2d(
    x: Double,
    y: Double,
    radius: Double,
    mask: Long = 0xffffffffL,
): List<String> {
    val hook = PhysicsHooks.overlap2d ?: throw IllegalArgumentException("2D physics is not in this build.")
    return hook(this, x, y, radius, mask)
}

internal fun GraphicsWorld.move2d(id: String, deltaX: Double, deltaY: Double): CharacterMove2d {
    val hook = PhysicsHooks.move2d ?: throw IllegalArgumentException("2D physics is not in this build.")
    return hook(this, id, deltaX, deltaY)
}

internal fun GraphicsWorld.setVelocity3d(id: String, vx: Double, vy: Double, vz: Double) {
    val hook = PhysicsHooks.setVelocity3d ?: throw IllegalArgumentException("3D physics is not in this build.")
    hook(this, id, vx, vy, vz)
}

internal fun GraphicsWorld.bodyState3d(id: String): BodyState3d {
    val hook = PhysicsHooks.bodyState3d ?: throw IllegalArgumentException("3D physics is not in this build.")
    return hook(this, id)
}

internal fun GraphicsWorld.move3d(id: String, dx: Double, dy: Double, dz: Double): MoveResult3d {
    val hook = PhysicsHooks.move3d ?: throw IllegalArgumentException("3D physics is not in this build.")
    return hook(this, id, dx, dy, dz)
}

internal fun GraphicsWorld.raycast3d(
    ox: Double,
    oy: Double,
    oz: Double,
    dx: Double,
    dy: Double,
    dz: Double,
    mask: Long,
): RaycastHit3d? {
    val hook = PhysicsHooks.raycast3d ?: throw IllegalArgumentException("3D physics is not in this build.")
    return hook(this, ox, oy, oz, dx, dy, dz, mask)
}
