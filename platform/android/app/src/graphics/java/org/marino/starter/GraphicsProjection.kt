package org.marino.starter

import kotlin.math.max
import kotlin.math.sqrt
import kotlin.math.tan

internal data class SpritePixels(val x: Double, val y: Double, val width: Double, val height: Double)

internal fun graphicsLookAt(
    eyeX: Double, eyeY: Double, eyeZ: Double, targetX: Double, targetY: Double, targetZ: Double,
): FloatArray {
    var fx = targetX - eyeX
    var fy = targetY - eyeY
    var fz = targetZ - eyeZ
    val length = sqrt(fx * fx + fy * fy + fz * fz)
    if (length < 1e-8) throw IllegalArgumentException("The camera position and target must differ.")
    fx /= length
    fy /= length
    fz /= length
    var sx = -fz
    var sz = fx
    val side = sqrt(sx * sx + sz * sz)
    if (side < 1e-6) throw IllegalArgumentException("The camera cannot look straight along the vertical axis.")
    sx /= side
    sz /= side
    val ux = -sz * fy
    val uy = sz * fx - sx * fz
    val uz = sx * fy
    return floatArrayOf(
        sx.toFloat(), ux.toFloat(), (-fx).toFloat(), 0f,
        0f, uy.toFloat(), (-fy).toFloat(), 0f,
        sz.toFloat(), uz.toFloat(), (-fz).toFloat(), 0f,
        (-(sx * eyeX + sz * eyeZ)).toFloat(), (-(ux * eyeX + uy * eyeY + uz * eyeZ)).toFloat(),
        (fx * eyeX + fy * eyeY + fz * eyeZ).toFloat(), 1f,
    )
}

internal fun spritePixels(
    view: FloatArray, projection: String, size: Double, fov: Double,
    x: Double, y: Double, z: Double, width: Double, height: Double,
    viewportWidth: Double, viewportHeight: Double,
): SpritePixels? {
    val px = view[0] * x + view[4] * y + view[8] * z + view[12]
    val py = view[1] * x + view[5] * y + view[9] * z + view[13]
    val pz = view[2] * x + view[6] * y + view[10] * z + view[14]
    val aspect = viewportWidth / max(1.0, viewportHeight)
    val ndcX: Double
    val ndcY: Double
    val pixelsPerUnit: Double
    if (projection == "orthographic") {
        val halfHeight = if (size > 0) size else 5.0
        ndcX = px / (halfHeight * aspect)
        ndcY = py / halfHeight
        pixelsPerUnit = viewportHeight / (2 * halfHeight)
    } else {
        val depth = -pz
        if (!(depth > 0.05)) return null
        val focal = 1 / tan(Math.toRadians(if (fov > 0) fov else 45.0) / 2)
        ndcX = focal / aspect * px / depth
        ndcY = focal * py / depth
        pixelsPerUnit = viewportHeight / 2 * focal / depth
    }
    return SpritePixels((ndcX * 0.5 + 0.5) * viewportWidth, (0.5 - ndcY * 0.5) * viewportHeight,
        width * pixelsPerUnit, height * pixelsPerUnit)
}

internal fun orthographic(size: Double, aspect: Float): FloatArray {
    val halfHeight = if (size > 0) size else 5.0
    return FloatArray(16).also {
        it[0] = (1 / (halfHeight * aspect)).toFloat()
        it[5] = (1 / halfHeight).toFloat()
        it[10] = (-2 / (100.0 - 0.1)).toFloat()
        it[14] = (-(100.0 + 0.1) / (100.0 - 0.1)).toFloat()
        it[15] = 1f
    }
}
