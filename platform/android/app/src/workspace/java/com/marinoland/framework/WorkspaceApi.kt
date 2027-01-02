package com.marinoland.framework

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

internal object WorkspaceHooks {
    var projects: ((WorkspaceApi) -> Any)? = null
    var list: ((WorkspaceApi, Any?, Any?, Any?) -> Any)? = null
    var read: ((WorkspaceApi, Any?, Any?) -> Any)? = null
    var readBytes: ((WorkspaceApi, Any?, Any?) -> Any)? = null
    var write: ((WorkspaceApi, Any?, Any?, Any?) -> Any)? = null
    var writeBytes: ((WorkspaceApi, Any?, Any?, Any?) -> Any)? = null
    var remove: ((WorkspaceApi, Any?, Any?) -> Any)? = null
    var mkdir: ((WorkspaceApi, Any?, Any?) -> Any)? = null
    var rename: ((WorkspaceApi, Any?, Any?, Any?) -> Any)? = null
    var create: ((WorkspaceApi, Any?) -> Any)? = null
    var build: ((WorkspaceApi, Any?, Any?, Any?) -> Any)? = null
    var run: ((WorkspaceApi, Any?, Any?, Any?) -> Any)? = null
    var stop: ((WorkspaceApi, Any?, Any?, Any?) -> Any)? = null
    var preview: ((WorkspaceApi, Any?, Any?, Any?) -> Any)? = null
    var importFile: ((WorkspaceApi, Any?, Any?) -> Any)? = null
    var marinoScript: ((WorkspaceApi, File, String) -> File)? = null
    var runBuild: ((WorkspaceApi, File, File, String, String, Any?) -> WorkspaceBuild)? = null
    var runCommand: ((WorkspaceApi, File, File, String, String, String, String, String, String, Any?) -> String)? = null
}

internal fun WorkspaceApi.marinoScript(repo: File, missing: String): File {
    val hook = WorkspaceHooks.marinoScript
        ?: throw IllegalStateException("Workspace transport is not in this build.")
    return hook(this, repo, missing)
}

internal fun WorkspaceApi.transportRunBuild(
    repo: File,
    script: File,
    project: String,
    platform: String,
    onOutput: Any?
): WorkspaceBuild {
    val hook = WorkspaceHooks.runBuild
        ?: throw IllegalStateException("Workspace transport is not in this build.")
    return hook(this, repo, script, project, platform, onOutput)
}

internal fun WorkspaceApi.transportRunCommand(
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
    val hook = WorkspaceHooks.runCommand
        ?: throw IllegalStateException("Workspace transport is not in this build.")
    return hook(this, repo, script, action, project, platform, flag, failedLabel, unavailable, onOutput)
}

class WorkspaceApi(internal val activity: MainActivity) {
    internal val mainHandler = Handler(Looper.getMainLooper())
    internal val buildLock = Any()
    internal var buildRunning = false
    private lateinit var scope: Scriptable
    internal val namePattern = Regex("^[A-Za-z0-9][A-Za-z0-9._-]*$")
    internal val importExtensions = setOf("png", "jpg", "jpeg", "gif", "wav", "js", "json", "mfproj", "ui", "scene", "component")

    fun attach(scope: Scriptable) {
        this.scope = scope
    }

    private fun unavailable(message: String): Any {
        val pending = newThenable()
        pending.reject(message)
        return pending
    }

    fun projects(): Any = WorkspaceHooks.projects?.invoke(this)
        ?: unavailable("Workspace documents are not in this build.")

    fun list(project: Any?): Any = list(project, "")
    fun list(project: Any?, path: Any?): Any = list(project, path, null)
    fun list(project: Any?, path: Any?, hidden: Any?): Any = WorkspaceHooks.list?.invoke(this, project, path, hidden)
        ?: unavailable("Workspace documents are not in this build.")

    fun read(project: Any?, path: Any?): Any = WorkspaceHooks.read?.invoke(this, project, path)
        ?: unavailable("Workspace documents are not in this build.")

    fun readBytes(project: Any?, path: Any?): Any = WorkspaceHooks.readBytes?.invoke(this, project, path)
        ?: unavailable("Workspace documents are not in this build.")

    fun write(project: Any?, path: Any?, content: Any?): Any =
        WorkspaceHooks.write?.invoke(this, project, path, content)
            ?: unavailable("Workspace documents are not in this build.")

    fun writeBytes(project: Any?, path: Any?, data: Any?): Any =
        WorkspaceHooks.writeBytes?.invoke(this, project, path, data)
            ?: unavailable("Workspace documents are not in this build.")

    fun remove(project: Any?, path: Any?): Any = WorkspaceHooks.remove?.invoke(this, project, path)
        ?: unavailable("Workspace documents are not in this build.")

    fun mkdir(project: Any?, path: Any?): Any = WorkspaceHooks.mkdir?.invoke(this, project, path)
        ?: unavailable("Workspace documents are not in this build.")

    fun rename(project: Any?, from: Any?, to: Any?): Any =
        WorkspaceHooks.rename?.invoke(this, project, from, to)
            ?: unavailable("Workspace documents are not in this build.")

    fun create(name: Any?): Any = WorkspaceHooks.create?.invoke(this, name)
        ?: unavailable("Workspace documents are not in this build.")

    fun build(project: Any?, platform: Any?): Any = build(project, platform, null)
    fun build(project: Any?, platform: Any?, onOutput: Any?): Any =
        WorkspaceHooks.build?.invoke(this, project, platform, onOutput)
            ?: unavailable("Workspace editor is not in this build.")

    fun run(project: Any?, platform: Any?): Any = run(project, platform, null)
    fun run(project: Any?, platform: Any?, onOutput: Any?): Any =
        WorkspaceHooks.run?.invoke(this, project, platform, onOutput)
            ?: unavailable("Workspace editor is not in this build.")

    fun stop(project: Any?, platform: Any?): Any = stop(project, platform, null)
    fun stop(project: Any?, platform: Any?, onOutput: Any?): Any =
        WorkspaceHooks.stop?.invoke(this, project, platform, onOutput)
            ?: unavailable("Workspace editor is not in this build.")

    fun preview(project: Any?, uiPath: Any?): Any = preview(project, uiPath, null)
    fun preview(project: Any?, uiPath: Any?, onOutput: Any?): Any =
        WorkspaceHooks.preview?.invoke(this, project, uiPath, onOutput)
            ?: unavailable("Workspace editor is not in this build.")

    fun importFile(project: Any?, directory: Any?): Any =
        WorkspaceHooks.importFile?.invoke(this, project, directory)
            ?: unavailable("Workspace editor is not in this build.")

    internal fun submit(block: () -> Any?): JsThenable {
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

    internal fun newThenable(): JsThenable =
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

    internal fun appsRoot(): File {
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

    internal fun frameworkRoot(): File {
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

    internal fun requirePlatform(platform: String): String {
        val name = platform.trim()
        if (name.isEmpty()) throw IllegalArgumentException("A platform is required.")
        if (name != "linux" && name != "windows" && name != "android" && name != "web") {
            throw IllegalArgumentException("Platform must be linux, windows, android, or web.")
        }
        return name
    }

    internal fun textTail(text: String, limit: Int): String {
        return if (text.length <= limit) text else text.substring(text.length - limit)
    }

    internal fun commandFailure(label: String, output: String): String {
        val trimmed = output.trim()
        if (trimmed.isEmpty()) return label
        return "$label\n${textTail(trimmed, 1500)}"
    }

    internal fun mergeOutput(first: String, second: String): String {
        if (first.isEmpty()) return second
        if (second.isEmpty()) return first
        return if (first.endsWith("\n")) first + second else first + "\n" + second
    }

    internal fun emitOutput(onOutput: Any?, text: String) {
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

    

    

    

    internal fun requireName(name: String): String {
        val trimmed = name.trim()
        if (trimmed.isEmpty()) throw IllegalArgumentException("A project name is required.")
        if (!namePattern.matches(trimmed)) {
            throw IllegalArgumentException("Project name must be a single path segment.")
        }
        return trimmed
    }

    internal fun relative(input: String, allowEmpty: Boolean): String {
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

    internal fun confine(root: File, candidate: File): File {
        val realRoot = root.canonicalFile
        val real = candidate.canonicalFile
        val rootPath = realRoot.path
        val childPath = real.path
        if (childPath != rootPath && !childPath.startsWith(rootPath + File.separator)) {
            throw IllegalArgumentException("Path escapes the workspace.")
        }
        return real
    }

    internal fun projectDir(input: String): File {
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

    internal fun child(project: File, relativePath: String, allowEmpty: Boolean): File {
        val rel = relative(relativePath, allowEmpty)
        val candidate = if (rel.isEmpty()) project else File(project, rel)
        return confine(project, candidate)
    }

    internal fun assertSize(size: Long, binary: Boolean) {
        val cap = if (binary) BINARY_MAX_BYTES else TEXT_MAX_BYTES
        if (size > cap) {
            throw IllegalArgumentException(
                if (binary) "File is larger than 64 MB." else "File is larger than 8 MB."
            )
        }
    }

    internal fun decodeBase64(data: String): ByteArray {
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

    

    

    

    

    

    

    

    

    
    

    

    

    

    

    

    internal fun text(value: Any?): String = when (value) {
        null -> ""
        is String -> value
        else -> Context.toString(value) ?: ""
    }

    
    
    
    companion object {
        private const val TEXT_MAX_BYTES = 8L * 1024L * 1024L
        private const val BINARY_MAX_BYTES = 64L * 1024L * 1024L
        internal val STARTER_SCRIPT = """
            var app = new function() {
              this.start = function() {
              };
            }();

            api.onReady(function() {
              app.start();
            });
        """.trimIndent() + "\n"
        internal val executor: ExecutorService = Executors.newCachedThreadPool { runnable ->
            Thread(runnable, "marino-workspace").apply { isDaemon = true }
        }
    }
}
