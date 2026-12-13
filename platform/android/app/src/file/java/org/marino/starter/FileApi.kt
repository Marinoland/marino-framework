package org.marino.starter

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

class FileApi(private val activity: MainActivity) {
    private val mainHandler = Handler(Looper.getMainLooper())
    private lateinit var scope: Scriptable
    val storage = FileStorageApi(activity)

    fun attach(scope: Scriptable) {
        this.scope = scope
        storage.attach(scope)
    }

    fun open(): Any = open(null)

    fun open(options: Any?): Any {
        val pending = newThenable()
        var title: String? = null
        var mimeTypes: Array<String>? = null

        if (options is Scriptable) {
            title = textOption(options, "title")

            val filtersVal = options.get("filters", options)
            if (filtersVal is Scriptable) {
                val mimes = mutableListOf<String>()
                val length = (filtersVal.get("length", filtersVal) as? Number)?.toInt() ?: 0
                for (i in 0 until length) {
                    val item = filtersVal.get(i, filtersVal) as? Scriptable ?: continue
                    val exts = item.get("extensions", item) as? Scriptable ?: continue
                    val extLen = (exts.get("length", exts) as? Number)?.toInt() ?: 0
                    for (j in 0 until extLen) {
                        val ext = jsString(exts.get(j, exts))?.lowercase()?.removePrefix(".")
                        if (!ext.isNullOrEmpty()) {
                            mimes.add(openMimeFor(ext))
                        }
                    }
                }
                if (mimes.isNotEmpty()) mimeTypes = mimes.distinct().toTypedArray()
            }
        }

        activity.pickOpenFile(title, mimeTypes) { uri ->
            if (uri == null) {
                pending.resolve(FileOpenResult(ok = false, canceled = true, name = null, content = null, path = null))
            } else {
                activity.keepFileAccess(uri)
                executor.execute {
                    try {
                        val (fileName, content) = activity.readUriText(uri)
                        pending.resolve(
                            FileOpenResult(
                                ok = true,
                                canceled = false,
                                name = fileName,
                                content = content,
                                path = uri.toString()
                            )
                        )
                    } catch (e: Exception) {
                        pending.reject("Failed to read file: ${e.message}")
                    }
                }
            }
        }
        return pending
    }

    fun save(): Any = save(null)

    fun save(options: Any?): Any = saveInternal(options, forceSaveAs = false)

    fun saveAs(): Any = saveAs(null)

    fun saveAs(options: Any?): Any = saveInternal(options, forceSaveAs = true)

    private fun saveInternal(options: Any?, forceSaveAs: Boolean): Any {
        val pending = newThenable()
        var content = ""
        var targetPath: String? = null
        var suggestedName = "untitled.txt"

        if (options is Scriptable) {
            val contentValue = options.get("content", options)
            if (contentValue != null && contentValue !== Scriptable.NOT_FOUND && contentValue !is Undefined) {
                val text = jsString(contentValue)
                if (text == null) {
                    pending.reject("File content must be a string.")
                    return pending
                }
                content = text
            }
            targetPath = textOption(options, "path")
            suggestedName = textOption(options, "name") ?: suggestedName
        }

        if (!forceSaveAs && targetPath != null && targetPath.startsWith("content://")) {
            val uri = android.net.Uri.parse(targetPath)
            activity.keepFileAccess(uri)
            executor.execute {
                try {
                    val name = activity.writeUriText(uri, content)
                    pending.resolve(FileSaveResult(ok = true, canceled = false, name = name, path = targetPath))
                } catch (e: Exception) {
                    pending.reject("Failed to write file: ${e.message}")
                }
            }
            return pending
        }

        // DocumentsUI appends ".txt" when CREATE_DOCUMENT is text/plain and the
        // suggested name does not already end in .txt. An extension with no
        // known type uses application/octet-stream so the picker keeps it.
        activity.pickSaveFile(suggestedName, mimeForFileName(suggestedName)) { uri ->
            if (uri == null) {
                pending.resolve(FileSaveResult(ok = false, canceled = true, name = null, path = null))
            } else {
                activity.keepFileAccess(uri)
                executor.execute {
                    try {
                        val name = activity.writeUriText(uri, content)
                        pending.resolve(FileSaveResult(ok = true, canceled = false, name = name, path = uri.toString()))
                    } catch (e: Exception) {
                        pending.reject("Failed to write file: ${e.message}")
                    }
                }
            }
        }
        return pending
    }

    private fun textOption(options: Scriptable, name: String): String? =
        jsString(options.get(name, options))?.takeIf { it.isNotEmpty() }

    private fun openMimeFor(ext: String): String = when (ext) {
        "txt" -> "text/plain"
        "json" -> "application/json"
        "html", "htm" -> "text/html"
        "xml" -> "application/xml"
        "png" -> "image/png"
        "jpg", "jpeg" -> "image/jpeg"
        else -> "*/*"
    }

    private fun mimeForFileName(name: String): String {
        val slash = name.lastIndexOf('/')
        val base = if (slash >= 0) name.substring(slash + 1) else name
        val dot = base.lastIndexOf('.')
        if (dot <= 0 || dot == base.lastIndex) return "text/plain"
        return when (base.substring(dot + 1).lowercase()) {
            "txt", "text", "md", "csv", "log" -> "text/plain"
            "json" -> "application/json"
            "html", "htm" -> "text/html"
            "xml" -> "application/xml"
            "png" -> "image/png"
            "jpg", "jpeg" -> "image/jpeg"
            else -> "application/octet-stream"
        }
    }

    private fun newThenable(): JsThenable =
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
        private val executor: ExecutorService = Executors.newCachedThreadPool { runnable ->
            Thread(runnable, "marino-file").apply { isDaemon = true }
        }
    }
}

internal fun MainActivity.pickOpenFile(
    title: String?,
    mimeTypes: Array<String>?,
    callback: (Uri?) -> Unit
) {
    openFileCallback = callback
    val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
        addCategory(Intent.CATEGORY_OPENABLE)
        addFlags(
            Intent.FLAG_GRANT_READ_URI_PERMISSION or
                Intent.FLAG_GRANT_WRITE_URI_PERMISSION or
                Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION
        )
        type = if (mimeTypes?.size == 1) mimeTypes[0] else "*/*"
        if (!mimeTypes.isNullOrEmpty() && mimeTypes.size > 1) {
            putExtra(Intent.EXTRA_MIME_TYPES, mimeTypes)
        }
        if (!title.isNullOrEmpty()) {
            putExtra(Intent.EXTRA_TITLE, title)
        }
    }
    startActivityForResult(intent, MainActivity.REQUEST_CODE_OPEN_FILE)
}

internal fun MainActivity.pickSaveFile(
    suggestedName: String,
    mimeType: String?,
    callback: (Uri?) -> Unit
) {
    saveFileCallback = callback
    val intent = Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
        addCategory(Intent.CATEGORY_OPENABLE)
        addFlags(
            Intent.FLAG_GRANT_READ_URI_PERMISSION or
                Intent.FLAG_GRANT_WRITE_URI_PERMISSION or
                Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION
        )
        type = mimeType ?: "text/plain"
        putExtra(Intent.EXTRA_TITLE, suggestedName)
    }
    startActivityForResult(intent, MainActivity.REQUEST_CODE_SAVE_FILE)
}

internal fun MainActivity.readUriText(uri: Uri): Pair<String, String> {
    var fileName = "document"
    contentResolver.query(uri, null, null, null, null)?.use { cursor ->
        val nameIndex = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
        if (nameIndex != -1 && cursor.moveToFirst()) {
            cursor.getString(nameIndex)?.let { fileName = it }
        }
    }
    val content = contentResolver.openInputStream(uri)?.use { stream ->
        stream.bufferedReader(StandardCharsets.UTF_8).readText()
    } ?: ""
    return fileName to content
}

internal fun MainActivity.writeUriText(uri: Uri, content: String): String {
    var fileName = "document"
    contentResolver.query(uri, null, null, null, null)?.use { cursor ->
        val nameIndex = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
        if (nameIndex != -1 && cursor.moveToFirst()) {
            cursor.getString(nameIndex)?.let { fileName = it }
        }
    }
    // "w" truncates. Some document providers reject the "wt" mode.
    val stream = contentResolver.openOutputStream(uri, "w")
        ?: throw IOException("Could not open the file for writing.")
    stream.bufferedWriter(StandardCharsets.UTF_8).use { writer ->
        writer.write(content)
    }
    return fileName
}

internal fun MainActivity.keepFileAccess(uri: Uri) {
    try {
        val flags = Intent.FLAG_GRANT_READ_URI_PERMISSION or
            Intent.FLAG_GRANT_WRITE_URI_PERMISSION
        contentResolver.takePersistableUriPermission(uri, flags)
    } catch (exception: Exception) {
        Log.w("marino", "Could not keep file permission", exception)
    }
}
