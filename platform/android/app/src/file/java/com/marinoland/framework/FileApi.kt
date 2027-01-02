package com.marinoland.framework

import android.content.Intent
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.provider.OpenableColumns
import android.util.Log
import org.mozilla.javascript.Context
import org.mozilla.javascript.Scriptable
import org.mozilla.javascript.ScriptableObject
import org.mozilla.javascript.Undefined
import java.io.File
import java.io.IOException
import java.nio.charset.StandardCharsets
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors

data class FileOpenResult(
    val ok: Boolean,
    val canceled: Boolean,
    val name: String?,
    val content: String?,
    val path: String?
)

data class FileSaveResult(
    val ok: Boolean,
    val canceled: Boolean,
    val name: String?,
    val path: String?
)

data class FileStorageWriteResult(
    val ok: Boolean,
    val path: String
)

data class FileStorageDeleteResult(
    val ok: Boolean
)

internal object FilePickerHooks {
    var open: ((FileApi, Any?) -> Any)? = null
    var save: ((FileApi, Any?, Boolean) -> Any)? = null
}

class FileApi(internal val activity: MainActivity) {
    private val mainHandler = Handler(Looper.getMainLooper())
    private lateinit var scope: Scriptable
    val storage = FileStorageApi(activity)

    fun attach(scope: Scriptable) {
        this.scope = scope
        storage.attach(scope)
    }

    fun open(): Any = open(null)

    fun open(options: Any?): Any = FilePickerHooks.open?.invoke(this, options) ?: pickerMissing()

    fun save(): Any = save(null)

    fun save(options: Any?): Any = savePicked(options, false)

    fun saveAs(): Any = saveAs(null)

    fun saveAs(options: Any?): Any = savePicked(options, true)

    private fun savePicked(options: Any?, forceSaveAs: Boolean): Any =
        FilePickerHooks.save?.invoke(this, options, forceSaveAs) ?: pickerMissing()

    private fun pickerMissing(): Any {
        val pending = newThenable()
        pending.reject("File pickers are not in this build.")
        return pending
    }

    internal fun newThenable(): JsThenable =
        JsThenable(scope, { runnable -> mainHandler.post(runnable) }) { context, result ->
            presentFile(context, result)
        }

    private fun presentFile(context: Context, result: Any?): Any? = when (result) {
        is FileOpenResult -> {
            val obj = context.newObject(scope)
            ScriptableObject.putProperty(obj, "ok", result.ok)
            ScriptableObject.putProperty(obj, "canceled", result.canceled)
            ScriptableObject.putProperty(obj, "name", result.name)
            ScriptableObject.putProperty(obj, "content", result.content)
            ScriptableObject.putProperty(obj, "path", result.path)
            obj
        }
        is FileSaveResult -> {
            val obj = context.newObject(scope)
            ScriptableObject.putProperty(obj, "ok", result.ok)
            ScriptableObject.putProperty(obj, "canceled", result.canceled)
            ScriptableObject.putProperty(obj, "name", result.name)
            ScriptableObject.putProperty(obj, "path", result.path)
            obj
        }
        is FileStorageWriteResult -> {
            val obj = context.newObject(scope)
            ScriptableObject.putProperty(obj, "ok", result.ok)
            ScriptableObject.putProperty(obj, "path", result.path)
            obj
        }
        is FileStorageDeleteResult -> {
            val obj = context.newObject(scope)
            ScriptableObject.putProperty(obj, "ok", result.ok)
            obj
        }
        is List<*> -> context.newArray(scope, result.map { it?.toString() ?: "" }.toTypedArray())
        else -> Context.javaToJS(result, scope)
    }

    fun read(path: Any?): Any = storage.read(path)
    fun write(path: Any?, content: Any?): Any = storage.write(path, content)
    fun delete(path: Any?): Any = storage.delete(path)
    fun exists(path: Any?): Any = storage.exists(path)
    fun list(): Any = storage.list(null)
    fun list(path: Any?): Any = storage.list(path)

    inner class FileStorageApi(private val activity: MainActivity) {
        private lateinit var scope: Scriptable
        private val storageRoot: File
            get() = File(activity.filesDir, "storage").apply { if (!exists()) mkdirs() }

        fun attach(scope: Scriptable) {
            this.scope = scope
        }

        private fun resolvePath(rel: String): File {
            if (rel.isBlank()) throw IllegalArgumentException("A valid file path is required.")
            val clean = rel.replace('\\', '/').trimStart('/')
            if (clean.contains("..")) throw SecurityException("Path traversal is not allowed.")
            val target = File(storageRoot, clean).canonicalFile
            if (!target.path.startsWith(storageRoot.canonicalPath)) {
                throw SecurityException("Path traversal is not allowed.")
            }
            return target
        }

        fun read(path: Any?): Any {
            val pending = newThenable()
            executor.execute {
                try {
                    val pathStr = path as? String ?: throw IllegalArgumentException("A file path string is required.")
                    val file = resolvePath(pathStr)
                    if (!file.exists() || !file.isFile) {
                        pending.reject("File not found: $pathStr")
                    } else {
                        val content = file.readText(StandardCharsets.UTF_8)
                        pending.resolve(content)
                    }
                } catch (e: Exception) {
                    pending.reject(e.message ?: "Storage read failed.")
                }
            }
            return pending
        }

        fun write(path: Any?, content: Any?): Any {
            val pending = newThenable()
            executor.execute {
                try {
                    val pathStr = path as? String ?: throw IllegalArgumentException("A file path string is required.")
                    val data = when (content) {
                        is String -> content
                        null -> ""
                        else -> content.toString()
                    }
                    val file = resolvePath(pathStr)
                    file.parentFile?.mkdirs()
                    file.writeText(data, StandardCharsets.UTF_8)
                    pending.resolve(FileStorageWriteResult(ok = true, path = pathStr))
                } catch (e: Exception) {
                    pending.reject(e.message ?: "Storage write failed.")
                }
            }
            return pending
        }

        fun delete(path: Any?): Any {
            val pending = newThenable()
            executor.execute {
                try {
                    val pathStr = path as? String ?: throw IllegalArgumentException("A file path string is required.")
                    val file = resolvePath(pathStr)
                    if (file.exists()) {
                        file.deleteRecursively()
                    }
                    pending.resolve(FileStorageDeleteResult(ok = true))
                } catch (e: Exception) {
                    pending.reject(e.message ?: "Storage delete failed.")
                }
            }
            return pending
        }

        fun exists(path: Any?): Any {
            val pending = newThenable()
            executor.execute {
                try {
                    val pathStr = path as? String ?: ""
                    val file = resolvePath(pathStr)
                    pending.resolve(file.exists())
                } catch (_: Exception) {
                    pending.resolve(false)
                }
            }
            return pending
        }

        fun list(): Any = list(null)

        fun list(path: Any?): Any {
            val pending = newThenable()
            executor.execute {
                try {
                    val pathStr = path as? String
                    val dir = if (pathStr.isNullOrBlank()) storageRoot else resolvePath(pathStr)
                    val entries = if (dir.exists() && dir.isDirectory) {
                        dir.list()?.toList() ?: emptyList()
                    } else {
                        emptyList()
                    }
                    pending.resolve(entries)
                } catch (e: Exception) {
                    pending.reject(e.message ?: "Storage list failed.")
                }
            }
            return pending
        }
    }

    companion object {
        internal val executor: ExecutorService = Executors.newCachedThreadPool { runnable ->
            Thread(runnable, "marino-file").apply { isDaemon = true }
        }
    }
}
