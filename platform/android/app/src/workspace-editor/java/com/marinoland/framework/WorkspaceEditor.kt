package com.marinoland.framework

import android.content.Intent
import android.net.Uri
import android.provider.OpenableColumns
import java.io.File

internal fun WorkspaceApi.editorBuild(project: Any?, platform: Any?, onOutput: Any?): Any = submit {
        val projectDirectory = projectDir(text(project))
        val platformName = requirePlatform(text(platform))
        val repo = frameworkRoot()
        val script = marinoScript(repo, "Build is unavailable.")
        synchronized(buildLock) {
            if (buildRunning) throw IllegalStateException("A build is already running.")
            buildRunning = true
        }
        try {
            transportRunBuild(repo, script, projectDirectory.absolutePath, platformName, onOutput)
        } finally {
            synchronized(buildLock) { buildRunning = false }
        }
    }

internal fun WorkspaceApi.editorRun(project: Any?, platform: Any?, onOutput: Any?): Any = submit {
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
            val built = transportRunCommand(repo, script, "build", projectName, platformName, "--no-serve", "Build failed.", "Build is unavailable.", onOutput)
            val launched = transportRunCommand(repo, script, "run", projectName, platformName, "--detach", "Run failed.", "Run is unavailable.", onOutput)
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

internal fun WorkspaceApi.editorPreview(project: Any?, uiPath: Any?, onOutput: Any?): Any = submit {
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
            val output = transportRunCommand(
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

internal fun WorkspaceApi.editorStop(project: Any?, platform: Any?, onOutput: Any?): Any = submit {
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
            val output = transportRunCommand(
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

internal fun WorkspaceApi.editorImport(project: Any?, directory: Any?): Any {
        val pending = newThenable()
        try {
            val projectName = projectDir(text(project)).absolutePath
            val folder = relative(text(directory), true)
            mainHandler.post {
                activity.openFileCallback = { uri ->
                    if (uri == null) {
                        pending.resolve(WorkspaceImport(ok = false, canceled = true, name = null, path = null))
                    } else {
                        WorkspaceApi.executor.execute {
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

internal fun WorkspaceApi.copyImport(project: String, folderRel: String, uri: Uri): WorkspaceImport {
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

internal fun WorkspaceApi.displayName(uri: Uri): String {
        var name = ""
        activity.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
            val index = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
            if (index >= 0 && cursor.moveToFirst()) name = cursor.getString(index) ?: ""
        }
        return name.substringAfterLast('/').substringAfterLast('\\')
    }


internal fun installWorkspaceEditor() {
    WorkspaceHooks.build = { api, project, platform, onOutput -> api.editorBuild(project, platform, onOutput) }
    WorkspaceHooks.run = { api, project, platform, onOutput -> api.editorRun(project, platform, onOutput) }
    WorkspaceHooks.stop = { api, project, platform, onOutput -> api.editorStop(project, platform, onOutput) }
    WorkspaceHooks.preview = { api, project, uiPath, onOutput -> api.editorPreview(project, uiPath, onOutput) }
    WorkspaceHooks.importFile = { api, project, directory -> api.editorImport(project, directory) }
}
