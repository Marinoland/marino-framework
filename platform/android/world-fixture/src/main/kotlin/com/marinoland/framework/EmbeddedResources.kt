package com.marinoland.framework

/* Path join used by GraphicsWorld. The app's EmbeddedResources also reads
 * the generated resource table, which this JVM fixture does not link.
 */

internal object EmbeddedResources {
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
}
