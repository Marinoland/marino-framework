package com.marinoland.framework

import java.io.FileNotFoundException
import java.nio.charset.StandardCharsets

data class PlayerQuality(
    val msaa: Int = 1,
    val grade: Boolean = false,
    val contrast: Float = 1f,
    val brightness: Float = 0f,
    val saturate: Float = 1f,
)

internal object EmbeddedResources {
    fun readBytes(relativePath: String): ByteArray {
        val normalized = normalize(relativePath)
        val data = EmbeddedResourceData.files[normalized]
            ?: throw FileNotFoundException("Embedded resource '$normalized' was not found.")
        return decode(data)
    }

    fun readText(relativePath: String): String =
        String(readBytes(relativePath), StandardCharsets.UTF_8)

    fun playerQuality(): PlayerQuality {
        val project = EmbeddedResourceData.files.keys.firstOrNull { name ->
            !name.contains("/") && name.endsWith(".mfproj")
        } ?: return PlayerQuality()
        val root = try {
            org.json.JSONObject(readText(project))
        } catch (_: Exception) {
            return PlayerQuality()
        }
        val player = root.optJSONObject("player") ?: return PlayerQuality()
        val quality = player.optJSONObject("quality")
        val grade = player.optJSONObject("grade")
        val msaa = quality?.optInt("msaa", 1) ?: 1
        return PlayerQuality(
            msaa = if (msaa == 1 || msaa == 2 || msaa == 4) msaa else 1,
            grade = quality?.optBoolean("grade", false) ?: false,
            contrast = (grade?.optDouble("contrast", 1.0) ?: 1.0).toFloat(),
            brightness = (grade?.optDouble("brightness", 0.0) ?: 0.0).toFloat(),
            saturate = (grade?.optDouble("saturate", 1.0) ?: 1.0).toFloat(),
        )
    }

    fun sceneListError(path: String): String? {
        val project = EmbeddedResourceData.files.keys.firstOrNull { name ->
            !name.contains("/") && name.endsWith(".mfproj")
        } ?: return null
        val root = try {
            org.json.JSONObject(readText(project))
        } catch (_: Exception) {
            return null
        }
        val player = root.optJSONObject("player") ?: return null
        if (!player.has("scenes")) return null
        val scenes = player.optJSONArray("scenes") ?: return null
        for (index in 0 until scenes.length()) {
            if (scenes.optString(index) == path) return null
        }
        return "Scene '$path' is not in the build."
    }

    fun resolve(currentResource: String, relativePath: String): String {
        val normalizedCurrent = normalize(currentResource)
        val slash = normalizedCurrent.lastIndexOf('/')
        val parent = if (slash == -1) "" else normalizedCurrent.substring(0, slash)
        val combined = if (parent.isEmpty()) relativePath else "$parent/$relativePath"
        return normalize(combined)
    }

    fun normalize(relativePath: String): String {
        if (relativePath.isEmpty()) {
            throw IllegalArgumentException("Resource path must be a non-empty relative path.")
        }
        val slashPath = relativePath.replace('\\', '/')
        if (slashPath[0] == '/' ||
            (slashPath.length >= 2 && slashPath[0].isLetter() && slashPath[1] == ':')
        ) {
            throw IllegalArgumentException(
                "Resource path '$relativePath' must stay inside the project.")
        }
        val parts = mutableListOf<String>()
        for (segment in slashPath.split('/')) {
            if (segment.isEmpty() || segment == ".") continue
            if (segment == "..") {
                if (parts.isEmpty()) {
                    throw IllegalArgumentException(
                        "Resource path '$relativePath' must stay inside the project.")
                }
                parts.removeAt(parts.lastIndex)
                continue
            }
            parts.add(segment)
        }
        if (parts.isEmpty()) {
            throw IllegalArgumentException("Resource path must be a non-empty relative path.")
        }
        return parts.joinToString("/")
    }

    private fun decode(data: ByteArray): ByteArray {
        val key = EmbeddedResourceData.key
        val plain = ByteArray(data.size)
        for (index in data.indices) {
            val mask = (key[index % key.size].toInt() and 0xFF) xor ((index * 13 + 7) and 0xFF)
            plain[index] = ((data[index].toInt() and 0xFF) xor mask).toByte()
        }
        return plain
    }
}
