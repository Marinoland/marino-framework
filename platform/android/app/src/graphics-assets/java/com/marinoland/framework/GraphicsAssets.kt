package com.marinoland.framework

import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sqrt

internal fun GraphicsWorld.defineMesh3dAssets(path: String, bytes: ByteArray) {
    if (path.isEmpty()) throw IllegalArgumentException("mesh requires a path.")
    fun invalid(): Nothing = throw IllegalArgumentException("Mesh '$path' is not a Marino mesh.")
    if (bytes.size < 20) invalid()
    val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
    val magic = String(bytes, 0, 4, Charsets.US_ASCII)
    if (magic != "MMSH" || buffer.getInt(4) != 1) invalid()
    val vertices = buffer.getInt(8)
    val indexCount = buffer.getInt(12)
    val flags = buffer.getInt(16)
    if (vertices <= 0 || vertices > 65535 || indexCount <= 0 || indexCount % 3 != 0 || (flags and 1.inv()) != 0) invalid()
    val normals = (flags and 1) != 0
    val stride = if (normals) 32 else 20
    val payload = vertices.toLong() * stride + indexCount.toLong() * 2
    val header = when (bytes.size.toLong()) {
        payload + 20L -> 20
        payload + 24L -> 24
        else -> 0
    }
    if (header == 0) invalid()
    val source = FloatArray(vertices * 6)
    val sourceUvs = FloatArray(vertices * 2)
    val positions = DoubleArray(vertices * 3)
    var offset = header
    var minX = 0.0; var maxX = 0.0; var minY = 0.0; var maxY = 0.0; var minZ = 0.0; var maxZ = 0.0
    for (index in 0 until vertices) {
        for (axis in 0 until 3) {
            val value = buffer.getFloat(offset + axis * 4)
            if (!value.isFinite()) invalid()
            source[index * 6 + axis] = value
            positions[index * 3 + axis] = value.toDouble()
        }
        if (normals) {
            for (axis in 0 until 3) {
                val value = buffer.getFloat(offset + 12 + axis * 4)
                if (!value.isFinite()) invalid()
                source[index * 6 + 3 + axis] = value
            }
        }
        for (axis in 0 until 2) {
            val value = buffer.getFloat(offset + (if (normals) 24 else 12) + axis * 4)
            if (!value.isFinite()) invalid()
            sourceUvs[index * 2 + axis] = value
        }
        val x = source[index * 6].toDouble(); val y = source[index * 6 + 1].toDouble(); val z = source[index * 6 + 2].toDouble()
        if (index == 0) { minX = x; maxX = x; minY = y; maxY = y; minZ = z; maxZ = z }
        else {
            minX = min(minX, x); maxX = max(maxX, x)
            minY = min(minY, y); maxY = max(maxY, y)
            minZ = min(minZ, z); maxZ = max(maxZ, z)
        }
        offset += stride
    }
    val indices = IntArray(indexCount)
    val renderVertices = FloatArray(indexCount * 6)
    val renderUvs = FloatArray(indexCount * 2)
    for (index in 0 until indexCount) {
        val value = buffer.getShort(offset).toInt() and 0xffff
        if (value >= vertices) invalid()
        indices[index] = value
        System.arraycopy(source, value * 6, renderVertices, index * 6, 6)
        System.arraycopy(sourceUvs, value * 2, renderUvs, index * 2, 2)
        offset += 2
    }
    if (!normals) {
        var index = 0
        while (index + 2 < indexCount) {
            val a = index * 6; val b = (index + 1) * 6; val c = (index + 2) * 6
            val ax = (renderVertices[b] - renderVertices[a]).toDouble()
            val ay = (renderVertices[b + 1] - renderVertices[a + 1]).toDouble()
            val az = (renderVertices[b + 2] - renderVertices[a + 2]).toDouble()
            val bx = (renderVertices[c] - renderVertices[a]).toDouble()
            val by = (renderVertices[c + 1] - renderVertices[a + 1]).toDouble()
            val bz = (renderVertices[c + 2] - renderVertices[a + 2]).toDouble()
            var nx = ay * bz - az * by; var ny = az * bx - ax * bz; var nz = ax * by - ay * bx
            val length = kotlin.math.sqrt(nx * nx + ny * ny + nz * nz)
            if (length > 1e-20) { nx /= length; ny /= length; nz /= length } else { nx = 0.0; ny = 1.0; nz = 0.0 }
            for (vertex in 0 until 3) {
                val target = (index + vertex) * 6
                renderVertices[target + 3] = nx.toFloat(); renderVertices[target + 4] = ny.toFloat(); renderVertices[target + 5] = nz.toFloat()
            }
            index += 3
        }
    }
    meshes3d[path] = Mesh3dData(positions, indices, minX, maxX, minY, maxY, minZ, maxZ,
        renderVertices, renderUvs, indexCount)
}

internal fun GraphicsWorld.defineMeshMetaAssets(path: String, document: Map<String, Any?>) {
        val skin = document["skin"] as? Map<*, *> ?: return
        val rawBones = skin["bones"] as? List<*> ?: emptyList<Any?>()
        if (rawBones.size > 64) throw IllegalArgumentException("Skin '$path' exceeds 64 bones.")
        val bones = ArrayList<MeshSkinBone>()
        for (item in rawBones) {
            val map = item as? Map<*, *> ?: continue
            val inverse = DoubleArray(16) { index -> if (index % 5 == 0) 1.0 else 0.0 }
            val values = map["inverseBind"] as? List<*> ?: emptyList<Any?>()
            for (index in 0 until minOf(16, values.size)) {
                inverse[index] = (values[index] as? Number)?.toDouble() ?: 0.0
            }
            bones.add(MeshSkinBone(inverse))
        }
        val joints = ArrayList<IntArray>()
        for (row in (skin["joints"] as? List<*> ?: emptyList<Any?>())) {
            val four = IntArray(4)
            val values = row as? List<*> ?: emptyList<Any?>()
            for (index in 0 until minOf(4, values.size)) four[index] = (values[index] as? Number)?.toInt() ?: 0
            joints.add(four)
        }
        val weights = ArrayList<DoubleArray>()
        for (row in (skin["weights"] as? List<*> ?: emptyList<Any?>())) {
            val four = doubleArrayOf(1.0, 0.0, 0.0, 0.0)
            val values = row as? List<*> ?: emptyList<Any?>()
            for (index in 0 until minOf(4, values.size)) four[index] = (values[index] as? Number)?.toDouble() ?: 0.0
            weights.add(four)
        }
        meshSkins[path] = MeshSkinData(bones, joints, weights)
    }

internal fun GraphicsWorld.defineMaterialAssets(path: String, document: Map<String, Any?>) {
        val shader: Any? = document["shader"]
        if (shader !is String || (shader != "lit" && shader != "unlit")) {
            throw IllegalArgumentException("shader must be lit or unlit.")
        }
        val blend: Any? = if (document.containsKey("blend")) document["blend"] else "opaque"
        if (blend !is String || (blend != "opaque" && blend != "alpha")) {
            throw IllegalArgumentException("blend must be \"opaque\" or \"alpha\".")
        }
        var cutoff = 0.0
        if (document.containsKey("cutoff")) {
            val raw = document["cutoff"] as? Number
            if (raw == null) throw IllegalArgumentException("cutoff must be from 0 through 1.")
            cutoff = raw.toDouble()
            if (!cutoff.isFinite() || cutoff < 0.0 || cutoff > 1.0) {
                throw IllegalArgumentException("cutoff must be from 0 through 1.")
            }
        }
        val colorRaw = document["color"]
        val color = if (colorRaw is String) hexColor(colorRaw) else "#ffffff"
        val albedo = document["albedo"] as? String ?: ""
        materials[path] = MaterialData(shader, color, albedo, cutoff, blend)
    }

internal fun installGraphicsAssets() {
    SimHooks.defineMesh3d = { world, path, bytes -> world.defineMesh3dAssets(path, bytes) }
    SimHooks.defineMeshMeta = { world, path, document -> world.defineMeshMetaAssets(path, document) }
    SimHooks.defineMaterial = { world, path, document -> world.defineMaterialAssets(path, document) }
}
