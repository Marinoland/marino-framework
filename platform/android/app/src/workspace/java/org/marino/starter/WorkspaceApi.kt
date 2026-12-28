package org.marino.starter

import android.content.Intent
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.provider.OpenableColumns
import android.util.Base64
import org.mozilla.javascript.Context
import org.mozilla.javascript.Function
import org.mozilla.javascript.Scriptable
import org.mozilla.javascript.ScriptableObject
import org.mozilla.javascript.Undefined
import java.io.File
import java.nio.charset.StandardCharsets
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors

data class WorkspaceEntry(val name: String, val directory: Boolean, val size: Long)
data class WorkspaceStatus(val ok: Boolean, val path: String)
data class WorkspaceRemoved(val ok: Boolean)
data class WorkspaceImport(
    val ok: Boolean,
    val canceled: Boolean,
    val name: String?,
    val path: String?
)
data class WorkspaceBuild(
    val ok: Boolean,
    val project: String,
    val platform: String,
    val output: String
)

class WorkspaceApi(private val activity: MainActivity) {
    private val mainHandler = Handler(Looper.getMainLooper())
    private val buildLock = Any()
    private var buildRunning = false
    private lateinit var scope: Scriptable
    private val namePattern = Regex("^[A-Za-z0-9][A-Za-z0-9._-]*$")
    private val importExtensions = setOf("png", "jpg", "jpeg", "gif", "wav", "js", "json", "mfproj", "ui", "scene", "component")

    fun attach(scope: Scriptable) {
        this.scope = scope
    }

    fun projects(): Any = submit { listProjects() }
    fun list(project: Any?): Any = list(project, "")
    fun list(project: Any?, path: Any?): Any = submit { listDirectory(text(project), text(path)) }
    fun list(project: Any?, path: Any?, hidden: Any?): Any = submit {
        listDirectory(text(project), text(path), listHidden(hidden))
    }
    fun read(project: Any?, path: Any?): Any = submit { readText(text(project), text(path)) }
    fun readBytes(project: Any?, path: Any?): Any = submit { readBytesValue(text(project), text(path)) }
    fun write(project: Any?, path: Any?, content: Any?): Any =
        submit { writeText(text(project), text(path), text(content)) }
    fun writeBytes(project: Any?, path: Any?, data: Any?): Any =
        submit { writeBytesValue(text(project), text(path), text(data)) }
    fun remove(project: Any?, path: Any?): Any = submit { removeEntry(text(project), text(path)) }
    fun mkdir(project: Any?, path: Any?): Any = submit { mkdirEntry(text(project), text(path)) }
    fun rename(project: Any?, from: Any?, to: Any?): Any =
        submit { renameEntry(text(project), text(from), text(to)) }
    fun create(name: Any?): Any = submit { createProject(text(name)) }

    fun build(project: Any?, platform: Any?): Any = build(project, platform, null)

    fun build(project: Any?, platform: Any?, onOutput: Any?): Any = submit {
        val projectDirectory = projectDir(text(project))
        val platformName = requirePlatform(text(platform))
        val repo = frameworkRoot()
        val script = marinoScript(repo, "Build is unavailable.")
        synchronized(buildLock) {
            if (buildRunning) throw IllegalStateException("A build is already running.")
            buildRunning = true
        }
        try {
            runBuild(repo, script, projectDirectory.absolutePath, platformName, onOutput)
        } finally {
            synchronized(buildLock) { buildRunning = false }
        }
    }

    fun run(project: Any?, platform: Any?): Any = run(project, platform, null)

    fun run(project: Any?, platform: Any?, onOutput: Any?): Any = submit {
        val projectDirectory = projectDir(text(project))
        val platformName = requirePlatform(text(platform))
        val projectName = projectDirectory.absolutePath
        val repo = frameworkRoot()
        val script = marinoScript(repo, "Build is unavailable.")
        synchronized(buildLock) {
            if (buildRunning) throw IllegalStateException("A build is already running.")
            buildRunning = true
        }
        try {
            val built = runCommand(repo, script, "build", projectName, platformName, "--no-serve", "Build failed.", "Build is unavailable.", onOutput)
            val launched = runCommand(repo, script, "run", projectName, platformName, "--detach", "Run failed.", "Run is unavailable.", onOutput)
            WorkspaceBuild(
                ok = true,
                project = projectName,
                platform = platformName,
                output = textTail(mergeOutput(built, launched), 8000)
            )
        } finally {
            synchronized(buildLock) { buildRunning = false }
        }
    }

    fun stop(project: Any?, platform: Any?): Any = stop(project, platform, null)

    fun preview(project: Any?, uiPath: Any?): Any = preview(project, uiPath, null)

    fun preview(project: Any?, uiPath: Any?, onOutput: Any?): Any = submit {
        val projectDirectory = projectDir(text(project))
        val relative = relative(text(uiPath), false)
        if (!relative.endsWith(".ui", ignoreCase = true)) {
            throw IllegalArgumentException("Select an interface.")
        }
        val repo = frameworkRoot()
        val script = marinoScript(repo, "Preview is unavailable.")
        synchronized(buildLock) {
            if (buildRunning) throw IllegalStateException("A build is already running.")
            buildRunning = true
        }
        try {
            val output = runCommand(
                repo,
                script,
                "preview",
                projectDirectory.absolutePath,
                "android",
                relative,
                "Preview failed.",
                "Preview is unavailable.",
                onOutput
            )
            WorkspaceBuild(
                ok = true,
                project = projectDirectory.absolutePath,
                platform = "android",
                output = textTail(output, 8000)
            )
        } finally {
            synchronized(buildLock) { buildRunning = false }
        }
    }

    fun stop(project: Any?, platform: Any?, onOutput: Any?): Any = submit {
        val projectDirectory = projectDir(text(project))
        val platformName = requirePlatform(text(platform))
        val projectName = projectDirectory.absolutePath
        val repo = frameworkRoot()
        val launch = marinoScript(repo, "Run is unavailable.")
        synchronized(buildLock) {
            if (buildRunning) throw IllegalStateException("A build is already running.")
            buildRunning = true
        }
        try {
            val output = runCommand(
                repo, launch, "run", projectName, platformName, "--stop", "Stop failed.", "Run is unavailable.", onOutput
            )
            WorkspaceBuild(
                ok = true,
                project = projectName,
                platform = platformName,
                output = textTail(output, 8000)
            )
        } finally {
            synchronized(buildLock) { buildRunning = false }
        }
    }

    fun importFile(project: Any?, directory: Any?): Any {
        val pending = newThenable()
        try {
            val projectName = projectDir(text(project)).absolutePath
            val folder = relative(text(directory), true)
            mainHandler.post {
                activity.openFileCallback = { uri ->
                    if (uri == null) {
                        pending.resolve(WorkspaceImport(ok = false, canceled = true, name = null, path = null))
                    } else {
                        executor.execute {
                            try {
                                pending.resolve(copyImport(projectName, folder, uri))
                            } catch (error: Exception) {
                                pending.reject(error.message ?: "Workspace is unavailable.")
                            }
                        }
                    }
                }
                val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
                    addCategory(Intent.CATEGORY_OPENABLE)
                    addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                    type = "*/*"
                    putExtra(
                        Intent.EXTRA_MIME_TYPES,
                        arrayOf(
                            "image/png",
                            "image/jpeg",
                            "image/gif",
                            "audio/wav",
                            "audio/x-wav",
                            "text/javascript",
                            "application/json",
                            "text/plain",
                            "application/octet-stream"
                        )
                    )
                    putExtra(Intent.EXTRA_TITLE, "Import asset")
                }
                activity.startActivityForResult(intent, MainActivity.REQUEST_CODE_OPEN_FILE)
            }
        } catch (error: Exception) {
            pending.reject(error.message ?: "Workspace is unavailable.")
        }
        return pending
    }

    private fun submit(block: () -> Any?): JsThenable {
        val pending = newThenable()
        executor.execute {
            try {
                pending.resolve(block())
            } catch (error: Exception) {
                pending.reject(error.message ?: "Workspace is unavailable.")
            }
        }
        return pending
    }

    private fun newThenable(): JsThenable =
        JsThenable(scope, { runnable -> mainHandler.post(runnable) }) { context, result ->
            present(context, result)
        }

    private fun present(context: Context, result: Any?): Any? = when (result) {
        is String -> result
        is WorkspaceStatus -> {
            val obj = context.newObject(scope)
            ScriptableObject.putProperty(obj, "ok", result.ok)
            ScriptableObject.putProperty(obj, "path", result.path)
            obj
        }
        is WorkspaceRemoved -> {
            val obj = context.newObject(scope)
            ScriptableObject.putProperty(obj, "ok", result.ok)
            obj
        }
        is WorkspaceImport -> {
            val obj = context.newObject(scope)
            ScriptableObject.putProperty(obj, "ok", result.ok)
            ScriptableObject.putProperty(obj, "canceled", result.canceled)
            ScriptableObject.putProperty(obj, "name", result.name ?: "")
            ScriptableObject.putProperty(obj, "path", result.path ?: "")
            obj
        }
        is WorkspaceBuild -> {
            val obj = context.newObject(scope)
            ScriptableObject.putProperty(obj, "ok", result.ok)
            ScriptableObject.putProperty(obj, "project", result.project)
            ScriptableObject.putProperty(obj, "platform", result.platform)
            ScriptableObject.putProperty(obj, "output", result.output)
            obj
        }
        is List<*> -> {
            val values = result.map { item ->
                when (item) {
                    is WorkspaceEntry -> {
                        val obj = context.newObject(scope)
                        ScriptableObject.putProperty(obj, "name", item.name)
                        ScriptableObject.putProperty(obj, "directory", item.directory)
                        ScriptableObject.putProperty(obj, "size", item.size.toDouble())
                        obj
                    }
                    else -> item?.toString() ?: ""
                }
            }.toTypedArray()
            context.newArray(scope, values)
        }
        else -> Context.javaToJS(result, scope)
    }

    private fun appsRoot(): File {
        val env = System.getenv("MARINO_APPS")
        if (!env.isNullOrBlank()) {
            val dir = File(env)
            if (!dir.isDirectory) throw IllegalStateException("Workspace is unavailable.")
            return dir
        }
        val dir = File(activity.filesDir, "marino_apps")
        if (!dir.exists() && !dir.mkdirs()) throw IllegalStateException("Workspace is unavailable.")
        return dir
    }

    private fun frameworkRoot(): File {
        val configured = System.getenv("MARINO_FRAMEWORK_HOME")
        if (configured.isNullOrBlank()) {
            throw IllegalStateException("Marino Framework is unavailable. Set MARINO_FRAMEWORK_HOME.")
        }
        val root = File(configured).canonicalFile
        if (!File(root, "bin/marino").isFile) {
            throw IllegalStateException("Marino Framework is unavailable. Set MARINO_FRAMEWORK_HOME.")
        }
        return root
    }

    private fun requirePlatform(platform: String): String {
        val name = platform.trim()
        if (name.isEmpty()) throw IllegalArgumentException("A platform is required.")
        if (name != "linux" && name != "windows" && name != "android" && name != "web") {
            throw IllegalArgumentException("Platform must be linux, windows, android, or web.")
        }
        return name
    }

    private fun textTail(text: String, limit: Int): String {
        return if (text.length <= limit) text else text.substring(text.length - limit)
    }

    private fun commandFailure(label: String, output: String): String {
        val trimmed = output.trim()
        if (trimmed.isEmpty()) return label
        return "$label\n${textTail(trimmed, 1500)}"
    }

    private fun mergeOutput(first: String, second: String): String {
        if (first.isEmpty()) return second
        if (second.isEmpty()) return first
        return if (first.endsWith("\n")) first + second else first + "\n" + second
    }

    private fun emitOutput(onOutput: Any?, text: String) {
        val function = onOutput as? Function ?: return
        if (text.isEmpty()) return
        mainHandler.post {
            try {
                val context = enterJavaScript()
                try {
                    function.call(context, scope, scope, arrayOf(text))
                } finally {
                    Context.exit()
                }
            } catch (_: Exception) {
                // A listener must not fail the build.
            }
        }
    }

    private fun marinoScript(repo: File, missing: String): File {
        val script = File(repo, "bin/marino")
        if (!script.isFile) throw IllegalStateException(missing)
        return script
    }

    private fun runBuild(
        repo: File,
        script: File,
        project: String,
        platform: String,
        onOutput: Any?
    ): WorkspaceBuild {
        val output = runCommand(
            repo, script, "build", project, platform, "--no-serve", "Build failed.", "Build is unavailable.", onOutput
        )
        return WorkspaceBuild(ok = true, project = project, platform = platform, output = output)
    }

    private fun runCommand(
        repo: File,
        script: File,
        action: String,
        project: String,
        platform: String,
        flag: String,
        failedLabel: String,
        unavailable: String,
        onOutput: Any?
    ): String {
        val process = try {
            ProcessBuilder(script.absolutePath, action, platform, project, flag)
                .directory(repo)
                .redirectErrorStream(true)
                .apply {
                    val home = System.getenv("HOME")
                    if (!home.isNullOrBlank()) {
                        val dotnet = File(home, ".dotnet")
                        if (dotnet.isDirectory) {
                            val current = System.getenv("PATH") ?: ""
                            environment()["PATH"] = if (current.isEmpty()) {
                                dotnet.absolutePath
                            } else {
                                dotnet.absolutePath + File.pathSeparator + current
                            }
                        }
                    }
                }
                .start()
        } catch (error: Exception) {
            throw IllegalStateException(unavailable)
        }
        try {
            val collected = StringBuilder()
            process.inputStream.bufferedReader(StandardCharsets.UTF_8).use { reader ->
                val buffer = CharArray(4096)
                while (true) {
                    val count = reader.read(buffer)
                    if (count < 0) break
                    val chunk = String(buffer, 0, count)
                    collected.append(chunk)
                    if (collected.length > 200000) {
                        collected.delete(0, collected.length - 200000)
                    }
                    emitOutput(onOutput, chunk)
                }
            }
            val output = collected.toString()
            val code = process.waitFor()
            if (code != 0) throw IllegalStateException(commandFailure(failedLabel, output))
            return textTail(output, 8000)
        } finally {
            process.destroy()
        }
    }

    private fun requireName(name: String): String {
        val trimmed = name.trim()
        if (trimmed.isEmpty()) throw IllegalArgumentException("A project name is required.")
        if (!namePattern.matches(trimmed)) {
            throw IllegalArgumentException("Project name must be a single path segment.")
        }
        return trimmed
    }

    private fun relative(input: String, allowEmpty: Boolean): String {
        val raw = input.trim()
        if (raw.isEmpty()) {
            if (allowEmpty) return ""
            throw IllegalArgumentException("A file path is required.")
        }
        if (raw.startsWith("/") || raw.startsWith("\\") || Regex("^[A-Za-z]:").containsMatchIn(raw)) {
            throw IllegalArgumentException("Path escapes the workspace.")
        }
        val parts = ArrayList<String>()
        for (segment in raw.replace('\\', '/').split('/')) {
            if (segment.isEmpty() || segment == ".") continue
            if (segment == "..") throw IllegalArgumentException("Path escapes the workspace.")
            parts.add(segment)
        }
        if (parts.isEmpty()) {
            if (allowEmpty) return ""
            throw IllegalArgumentException("A file path is required.")
        }
        return parts.joinToString("/")
    }

    private fun confine(root: File, candidate: File): File {
        val realRoot = root.canonicalFile
        val real = candidate.canonicalFile
        val rootPath = realRoot.path
        val childPath = real.path
        if (childPath != rootPath && !childPath.startsWith(rootPath + File.separator)) {
            throw IllegalArgumentException("Path escapes the workspace.")
        }
        return real
    }

    private fun projectDir(input: String): File {
        val value = input.trim()
        if (value.isEmpty()) throw IllegalArgumentException("A project path is required.")
        val root = appsRoot()
        val hasPath = File(value).isAbsolute || value.contains('/') || value.contains('\\')
        val candidate = if (hasPath) File(value) else File(root, requireName(value))
        val dir = candidate.canonicalFile
        val name = dir.name
        if (!namePattern.matches(name) || !dir.isDirectory || !File(dir, "$name.mfproj").isFile) {
            throw IllegalArgumentException("Unknown project '$value'.")
        }
        return dir
    }

    private fun child(project: File, relativePath: String, allowEmpty: Boolean): File {
        val rel = relative(relativePath, allowEmpty)
        val candidate = if (rel.isEmpty()) project else File(project, rel)
        return confine(project, candidate)
    }

    private fun assertSize(size: Long, binary: Boolean) {
        val cap = if (binary) BINARY_MAX_BYTES else TEXT_MAX_BYTES
        if (size > cap) {
            throw IllegalArgumentException(
                if (binary) "File is larger than 64 MB." else "File is larger than 8 MB."
            )
        }
    }

    private fun decodeBase64(data: String): ByteArray {
        val clean = data.replace(Regex("\\s+"), "")
        if (clean.length % 4 == 1 || !Regex("^[A-Za-z0-9+/]*={0,2}$").matches(clean)) {
            throw IllegalArgumentException("The file data is not valid base64.")
        }
        val bytes = try {
            Base64.decode(clean, Base64.DEFAULT)
        } catch (error: IllegalArgumentException) {
            throw IllegalArgumentException("The file data is not valid base64.")
        }
        assertSize(bytes.size.toLong(), true)
        return bytes
    }

    private fun listProjects(): List<String> {
        val root = appsRoot()
        val names = root.listFiles()?.mapNotNull { dir ->
            if (!dir.isDirectory || !namePattern.matches(dir.name)) return@mapNotNull null
            val entry = File(dir, "${dir.name}.mfproj")
            if (entry.isFile) dir.canonicalPath else null
        }?.sorted() ?: emptyList()
        return names
    }

    private fun listDirectory(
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

    private fun listHidden(value: Any?): Boolean {
        if (value is Undefined) return false
        return value as? Boolean
            ?: throw IllegalArgumentException("list hidden must be a boolean.")
    }

    private fun readText(project: String, relativePath: String): String {
        val full = child(projectDir(project), relativePath, false)
        if (!full.isFile) throw IllegalArgumentException("File not found.")
        assertSize(full.length(), false)
        return full.readText(StandardCharsets.UTF_8)
    }

    private fun readBytesValue(project: String, relativePath: String): String {
        val full = child(projectDir(project), relativePath, false)
        if (!full.isFile) throw IllegalArgumentException("File not found.")
        assertSize(full.length(), true)
        val bytes = full.readBytes()
        return Base64.encodeToString(bytes, Base64.NO_WRAP)
    }

    private fun prepareWrite(project: String, relativePath: String): Pair<File, String> {
        val rel = relative(relativePath, false)
        val full = child(projectDir(project), rel, false)
        if (full.isDirectory) throw IllegalArgumentException("That path is a directory.")
        val parent = full.parentFile ?: throw IllegalStateException("Workspace is unavailable.")
        if (!parent.exists() && !parent.mkdirs()) throw IllegalStateException("Workspace is unavailable.")
        return full to rel
    }

    private fun writeText(project: String, relativePath: String, content: String): WorkspaceStatus {
        assertSize(content.toByteArray(StandardCharsets.UTF_8).size.toLong(), false)
        val (full, rel) = prepareWrite(project, relativePath)
        full.writeText(content, StandardCharsets.UTF_8)
        return WorkspaceStatus(ok = true, path = rel)
    }

    private fun writeBytesValue(project: String, relativePath: String, data: String): WorkspaceStatus {
        val bytes = decodeBase64(data)
        val (full, rel) = prepareWrite(project, relativePath)
        full.writeBytes(bytes)
        return WorkspaceStatus(ok = true, path = rel)
    }

    private fun canonicalOrAbsolute(file: File): String =
        try {
            file.canonicalPath
        } catch (_: java.io.IOException) {
            file.absolutePath
        }

    private fun renameEntry(project: String, fromRelative: String, toRelative: String): WorkspaceStatus {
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

    private fun mkdirEntry(project: String, relativePath: String): WorkspaceStatus {
        val rel = relative(relativePath, false)
        val full = child(projectDir(project), rel, false)
        if (full.exists()) throw IllegalArgumentException("That file already exists.")
        if (!full.mkdirs()) throw IllegalStateException("Workspace is unavailable.")
        return WorkspaceStatus(ok = true, path = rel)
    }

    private fun removeEntry(project: String, relativePath: String): WorkspaceRemoved {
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

    private fun createProject(name: String): WorkspaceStatus {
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
        File(interfaceDir, "$project.js").writeText(STARTER_SCRIPT, StandardCharsets.UTF_8)
        File(dir, "README.md").writeText(starterReadme(project), StandardCharsets.UTF_8)
        return WorkspaceStatus(ok = true, path = dir.canonicalPath)
    }

    private fun copyImport(project: String, folderRel: String, uri: Uri): WorkspaceImport {
        val name = displayName(uri)
        if (name.isEmpty() || name.startsWith(".") || name.contains('/') || name.contains('\\')) {
            throw IllegalArgumentException("Path escapes the workspace.")
        }
        val extension = name.substringAfterLast('.', "").lowercase()
        if (extension.isEmpty() || !importExtensions.contains(extension) || !name.contains('.')) {
            throw IllegalArgumentException("That file type cannot be imported.")
        }
        val bytes = activity.contentResolver.openInputStream(uri)?.use { it.readBytes() }
            ?: throw IllegalArgumentException("File not found.")
        assertSize(bytes.size.toLong(), true)
        val folder = child(projectDir(project), folderRel, true)
        if (folder.exists() && !folder.isDirectory) throw IllegalArgumentException("File not found.")
        if (!folder.exists() && !folder.mkdirs()) throw IllegalStateException("Workspace is unavailable.")
        val dest = confine(projectDir(project), File(folder, name))
        if (dest.exists()) throw IllegalArgumentException("Asset already exists.")
        dest.writeBytes(bytes)
        val stored = if (folderRel.isEmpty()) name else "$folderRel/$name"
        return WorkspaceImport(ok = true, canceled = false, name = name, path = stored)
    }

    private fun displayName(uri: Uri): String {
        var name = ""
        activity.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
            val index = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
            if (index >= 0 && cursor.moveToFirst()) name = cursor.getString(index) ?: ""
        }
        return name.substringAfterLast('/').substringAfterLast('\\')
    }

    private fun text(value: Any?): String = when (value) {
        null -> ""
        is String -> value
        else -> Context.toString(value) ?: ""
    }

    private fun starterReadme(name: String): String = """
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

    private fun starterProject(name: String): String = """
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

    private fun starterUi(name: String): String = """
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

    companion object {
        private const val TEXT_MAX_BYTES = 8L * 1024L * 1024L
        private const val BINARY_MAX_BYTES = 64L * 1024L * 1024L
        private val STARTER_SCRIPT = """
            var app = new function() {
              this.start = function() {
              };
            }();

            api.onReady(function() {
              app.start();
            });
        """.trimIndent() + "\n"
        private val executor: ExecutorService = Executors.newCachedThreadPool { runnable ->
            Thread(runnable, "marino-workspace").apply { isDaemon = true }
        }
    }
}
