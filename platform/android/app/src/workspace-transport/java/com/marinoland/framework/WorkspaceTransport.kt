package com.marinoland.framework

import java.io.File
import java.nio.charset.StandardCharsets

internal fun WorkspaceApi.marinoScriptBody(repo: File, missing: String): File {
        val script = File(repo, "bin/marino")
        if (!script.isFile) throw IllegalStateException(missing)
        return script
    }

internal fun WorkspaceApi.runBuild(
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

internal fun WorkspaceApi.runCommand(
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


internal fun installWorkspaceTransport() {
    WorkspaceHooks.marinoScript = { api, repo, missing -> api.marinoScriptBody(repo, missing) }
    WorkspaceHooks.runBuild = { api, repo, script, project, platform, onOutput ->
        api.runBuild(repo, script, project, platform, onOutput)
    }
    WorkspaceHooks.runCommand = { api, repo, script, action, project, platform, flag, failedLabel, unavailable, onOutput ->
        api.runCommand(repo, script, action, project, platform, flag, failedLabel, unavailable, onOutput)
    }
}
