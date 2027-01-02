package com.marinoland.framework

import android.util.Base64
import org.mozilla.javascript.Undefined
import java.io.File
import java.nio.charset.StandardCharsets

internal fun WorkspaceApi.listProjects(): List<String> {
        val root = appsRoot()
        val names = root.listFiles()?.mapNotNull { dir ->
            if (!dir.isDirectory || !namePattern.matches(dir.name)) return@mapNotNull null
            val entry = File(dir, "${dir.name}.mfproj")
            if (entry.isFile) dir.canonicalPath else null
        }?.sorted() ?: emptyList()
        return names
    }

internal fun WorkspaceApi.listDirectory(
        project: String,
        relativePath: String,
        hidden: Boolean = false
    ): List<WorkspaceEntry> {
        val full = child(projectDir(project), relativePath, true)
        if (!full.isDirectory) throw IllegalArgumentException("File not found.")
        val entries = full.listFiles()?.mapNotNull { file ->
            val name = file.name
            if (name == "." || name == "..") return@mapNotNull null
            if (!hidden && name.startsWith(".")) return@mapNotNull null
            when {
                file.isDirectory -> WorkspaceEntry(name, directory = true, size = 0)
                file.isFile -> WorkspaceEntry(name, directory = false, size = file.length())
                else -> null
            }
        } ?: emptyList()
        return entries.sortedWith(compareBy<WorkspaceEntry> { !it.directory }.thenBy { it.name })
    }

internal fun WorkspaceApi.listHidden(value: Any?): Boolean {
        if (value is Undefined) return false
        return value as? Boolean
            ?: throw IllegalArgumentException("list hidden must be a boolean.")
    }

internal fun WorkspaceApi.readText(project: String, relativePath: String): String {
        val full = child(projectDir(project), relativePath, false)
        if (!full.isFile) throw IllegalArgumentException("File not found.")
        assertSize(full.length(), false)
        return full.readText(StandardCharsets.UTF_8)
    }

internal fun WorkspaceApi.readBytesValue(project: String, relativePath: String): String {
        val full = child(projectDir(project), relativePath, false)
        if (!full.isFile) throw IllegalArgumentException("File not found.")
        assertSize(full.length(), true)
        val bytes = full.readBytes()
        return Base64.encodeToString(bytes, Base64.NO_WRAP)
    }

internal fun WorkspaceApi.prepareWrite(project: String, relativePath: String): Pair<File, String> {
        val rel = relative(relativePath, false)
        val full = child(projectDir(project), rel, false)
        if (full.isDirectory) throw IllegalArgumentException("That path is a directory.")
        val parent = full.parentFile ?: throw IllegalStateException("Workspace is unavailable.")
        if (!parent.exists() && !parent.mkdirs()) throw IllegalStateException("Workspace is unavailable.")
        return full to rel
    }

internal fun WorkspaceApi.writeText(project: String, relativePath: String, content: String): WorkspaceStatus {
        assertSize(content.toByteArray(StandardCharsets.UTF_8).size.toLong(), false)
        val (full, rel) = prepareWrite(project, relativePath)
        full.writeText(content, StandardCharsets.UTF_8)
        return WorkspaceStatus(ok = true, path = rel)
    }

internal fun WorkspaceApi.writeBytesValue(project: String, relativePath: String, data: String): WorkspaceStatus {
        val bytes = decodeBase64(data)
        val (full, rel) = prepareWrite(project, relativePath)
        full.writeBytes(bytes)
        return WorkspaceStatus(ok = true, path = rel)
    }

internal fun WorkspaceApi.canonicalOrAbsolute(file: File): String =
        try {
            file.canonicalPath
        } catch (_: java.io.IOException) {
            file.absolutePath
        }

internal fun WorkspaceApi.renameEntry(project: String, fromRelative: String, toRelative: String): WorkspaceStatus {
        val root = projectDir(project)
        val fromRel = relative(fromRelative, false)
        val toRel = relative(toRelative, false)
        val from = child(root, fromRel, false)
        val to = child(root, toRel, false)
        if (!from.exists()) throw IllegalArgumentException("File not found.")
        val fromCanonical = canonicalOrAbsolute(from)
        val toCanonical = canonicalOrAbsolute(to)
        val sameFile = fromCanonical == toCanonical
        if (sameFile && fromRel == toRel) return WorkspaceStatus(ok = true, path = toRel)
        if (!sameFile && to.exists()) throw IllegalArgumentException("That file already exists.")
        val fromPrefix = fromCanonical.trimEnd('/') + "/"
        if (!sameFile && toCanonical.startsWith(fromPrefix)) {
            throw IllegalArgumentException("The new path is inside the old path.")
        }
        val parent = to.parentFile ?: throw IllegalStateException("Workspace is unavailable.")
        if (!parent.exists() && !parent.mkdirs()) throw IllegalStateException("Workspace is unavailable.")
        if (sameFile) {
            val temp = File(parent, to.name + ".marino-rename")
            if (!from.renameTo(temp) || !temp.renameTo(to)) {
                throw IllegalStateException("Workspace is unavailable.")
            }
        } else if (!from.renameTo(to)) {
            throw IllegalStateException("Workspace is unavailable.")
        }
        return WorkspaceStatus(ok = true, path = toRel)
    }

internal fun WorkspaceApi.mkdirEntry(project: String, relativePath: String): WorkspaceStatus {
        val rel = relative(relativePath, false)
        val full = child(projectDir(project), rel, false)
        if (full.exists()) throw IllegalArgumentException("That file already exists.")
        if (!full.mkdirs()) throw IllegalStateException("Workspace is unavailable.")
        return WorkspaceStatus(ok = true, path = rel)
    }

internal fun WorkspaceApi.removeEntry(project: String, relativePath: String): WorkspaceRemoved {
        val full = child(projectDir(project), relativePath, false)
        if (!full.exists()) throw IllegalArgumentException("File not found.")
        if (full.isDirectory) {
            val children = full.list()
            if (children == null || children.isNotEmpty()) {
                throw IllegalArgumentException("Directory is not empty.")
            }
            if (!full.delete()) throw IllegalStateException("Workspace is unavailable.")
        } else if (!full.delete()) {
            throw IllegalStateException("Workspace is unavailable.")
        }
        return WorkspaceRemoved(ok = true)
    }

internal fun WorkspaceApi.createProject(name: String): WorkspaceStatus {
        val project = requireName(name)
        val dir = File(appsRoot(), project)
        if (dir.exists()) throw IllegalArgumentException("Project already exists.")
        if (!dir.mkdirs()) throw IllegalStateException("Workspace is unavailable.")
        val interfaceDir = File(dir, "ui/$project")
        if (!interfaceDir.mkdirs() || !File(dir, "assets").mkdirs()) {
            throw IllegalStateException("Workspace is unavailable.")
        }
        File(dir, "$project.mfproj").writeText(starterProject(project), StandardCharsets.UTF_8)
        File(interfaceDir, "$project.ui").writeText(starterUi(project), StandardCharsets.UTF_8)
        File(interfaceDir, "$project.js").writeText(WorkspaceApi.STARTER_SCRIPT, StandardCharsets.UTF_8)
        File(dir, "README.md").writeText(starterReadme(project), StandardCharsets.UTF_8)
        return WorkspaceStatus(ok = true, path = dir.canonicalPath)
    }

internal fun WorkspaceApi.starterReadme(name: String): String = """
        # $name

        $name is a Marino Framework application. The window is `ui/$name/$name.ui` and its behavior starts in `ui/$name/$name.js`.

        ## Building

        This repository describes the application. It does not contain a native toolkit. [Marino Framework](https://github.com/Marinoland/marino-framework) reads `$name.mfproj` and builds the Linux, Windows, Android, and Web applications from these files. Clone that repository and set `MARINO_FRAMEWORK_HOME` to it.

        From the framework directory:

        ```sh
        ./bin/marino build "${'$'}HOME/code/marino_apps/$name" linux
        ./bin/marino run "${'$'}HOME/code/marino_apps/$name" linux
        ```

        Use `windows`, `android`, or `web` in place of `linux`. On Windows, run `bin\marino.bat build` and `bin\marino.bat run` the same way.
    """.trimIndent() + "\n"

internal fun WorkspaceApi.starterProject(name: String): String = """
        {
          "application": {
            "id": "org.marino.$name",
            "name": "$name"
          },
          "platforms": [
            "linux",
            "windows",
            "android",
            "web"
          ],
          "includes": [
            "ui/$name/$name.ui"
          ]
        }
    """.trimIndent() + "\n"

internal fun WorkspaceApi.starterUi(name: String): String = """
        {
          "ui": {
            "window": {
              "title": "$name",
              "width": 800,
              "height": 600,
              "layout": {
                "type": "vertical",
                "spread": false,
                "children": [
                  {
                    "id": "title",
                    "type": "label",
                    "text": "$name"
                  }
                ]
              }
            },
            "menus": []
          }
        }
    """.trimIndent() + "\n"


internal fun installWorkspaceCore() {
    WorkspaceHooks.projects = { api -> api.submit { api.listProjects() } }
    WorkspaceHooks.list = { api, project, path, hidden ->
        api.submit {
            val showHidden = if (hidden == null) false else api.listHidden(hidden)
            api.listDirectory(api.text(project), api.text(path), showHidden)
        }
    }
    WorkspaceHooks.read = { api, project, path ->
        api.submit { api.readText(api.text(project), api.text(path)) }
    }
    WorkspaceHooks.readBytes = { api, project, path ->
        api.submit { api.readBytesValue(api.text(project), api.text(path)) }
    }
    WorkspaceHooks.write = { api, project, path, content ->
        api.submit { api.writeText(api.text(project), api.text(path), api.text(content)) }
    }
    WorkspaceHooks.writeBytes = { api, project, path, data ->
        api.submit { api.writeBytesValue(api.text(project), api.text(path), api.text(data)) }
    }
    WorkspaceHooks.remove = { api, project, path ->
        api.submit { api.removeEntry(api.text(project), api.text(path)) }
    }
    WorkspaceHooks.mkdir = { api, project, path ->
        api.submit { api.mkdirEntry(api.text(project), api.text(path)) }
    }
    WorkspaceHooks.rename = { api, project, from, to ->
        api.submit { api.renameEntry(api.text(project), api.text(from), api.text(to)) }
    }
    WorkspaceHooks.create = { api, name -> api.submit { api.createProject(api.text(name)) } }
}
