plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

val allwhitherProject = providers.gradleProperty("allwhitherProject").orElse("example").get()
val repoDir = rootProject.layout.projectDirectory.dir("../..")
val pythonExe = if (System.getProperty("os.name").startsWith("Windows")) "python" else "python3"
val projectEntry = repoDir.file("apps/$allwhitherProject/$allwhitherProject.json").asFile
require(allwhitherProject.matches(Regex("^[A-Za-z0-9][A-Za-z0-9._-]*$"))) {
    "allwhitherProject must be a project directory name."
}
require(projectEntry.isFile) {
    "Missing ${projectEntry.path}."
}
val generateEmbeddedResources = tasks.register<Exec>("generateEmbeddedResources") {
    val embedScript = repoDir.file("tools/embed_resources.py")
    val projectDirectory = repoDir.dir("apps/$allwhitherProject")
    val generatedFile = layout.buildDirectory.file(
        "generated/allwhitherEmbedded/org/allwhither/starter/EmbeddedResourceData.kt")
    inputs.file(embedScript)
    inputs.dir(projectDirectory)
    outputs.file(generatedFile)
    doFirst {
        generatedFile.get().asFile.parentFile.mkdirs()
        layout.buildDirectory.dir("generated/allwhitherAssets").get().asFile.deleteRecursively()
    }
    commandLine(
        pythonExe,
        embedScript.asFile.absolutePath,
        "--platform", "kotlin",
        "--project-dir", projectDirectory.asFile.absolutePath,
        "--output", generatedFile.get().asFile.absolutePath
    )
}

val applicationIdentifier = run {
    val script = repoDir.file("tools/make_icon.py").asFile
    val projectDirectory = repoDir.dir("apps/$allwhitherProject").asFile
    val process = ProcessBuilder(
        pythonExe,
        script.absolutePath,
        "--print-application-id",
        "--project-dir",
        projectDirectory.absolutePath
    ).start()
    val text = process.inputStream.bufferedReader().readText().trim()
    val errors = process.errorStream.bufferedReader().readText().trim()
    val code = process.waitFor()
    if (code != 0 || text.isEmpty()) {
        throw GradleException(errors.ifBlank { "Could not read the application id." })
    }
    text
}

val androidOauthClientId = run {
    val file = repoDir.file("apps/$allwhitherProject/oauth-client.js").asFile
    if (!file.isFile) {
        ""
    } else {
        val match = Regex("""android\s*:\s*"([^"]+)"""").find(file.readText())
        val clientId = match?.groupValues?.get(1)?.trim().orEmpty()
        if (clientId.endsWith(".apps.googleusercontent.com")) clientId else ""
    }
}
val oauthRedirectScheme = if (androidOauthClientId.isEmpty()) {
    ""
} else {
    "com.googleusercontent.apps." +
        androidOauthClientId.removeSuffix(".apps.googleusercontent.com")
}
val oauthRedirectUri = if (oauthRedirectScheme.isEmpty()) {
    ""
} else {
    "$oauthRedirectScheme:/oauth2redirect"
}

val hasLauncherIcon = run {
    val script = repoDir.file("tools/make_icon.py").asFile
    val projectDirectory = repoDir.dir("apps/$allwhitherProject").asFile
    val process = ProcessBuilder(
        pythonExe,
        script.absolutePath,
        "--print-icon",
        "--project-dir",
        projectDirectory.absolutePath
    ).start()
    val text = process.inputStream.bufferedReader().readText().trim()
    val errors = process.errorStream.bufferedReader().readText().trim()
    val code = process.waitFor()
    if (code != 0) {
        throw GradleException(errors.ifBlank { "Could not read application.icon." })
    }
    text.isNotEmpty()
}

val generateLauncherIcon = tasks.register<Exec>("generateLauncherIcon") {
    val script = repoDir.file("tools/make_icon.py")
    val projectDirectory = repoDir.dir("apps/$allwhitherProject")
    val generatedDir = layout.buildDirectory.dir("generated/allwhitherIcons")
    inputs.file(script)
    inputs.dir(projectDirectory)
    inputs.property("oauthRedirectScheme", oauthRedirectScheme)
    outputs.dir(generatedDir)
    if (hasLauncherIcon) {
        outputs.file(layout.buildDirectory.file(
            "generated/allwhitherIconManifest/AndroidManifest.xml"))
    }
    commandLine(
        pythonExe,
        script.asFile.absolutePath,
        "--platform", "android",
        "--project-dir", projectDirectory.asFile.absolutePath,
        "--output", generatedDir.get().asFile.absolutePath
    )
    doLast {
        val manifestDir = layout.buildDirectory.dir(
            "generated/allwhitherIconManifest").get().asFile
        val manifest = manifestDir.resolve("AndroidManifest.xml")
        if (hasLauncherIcon) {
            manifestDir.mkdirs()
            val oauthActivity = if (oauthRedirectScheme.isEmpty()) {
                ""
            } else {
                """
        <activity
            android:name="org.allwhither.starter.MainActivity"
            android:launchMode="singleTask">
            <intent-filter>
                <action android:name="android.intent.action.VIEW" />
                <category android:name="android.intent.category.DEFAULT" />
                <category android:name="android.intent.category.BROWSABLE" />
                <data android:scheme="$oauthRedirectScheme" />
            </intent-filter>
        </activity>
"""
            }
            manifest.writeText(
                """<?xml version="1.0" encoding="utf-8"?>
<manifest xmlns:android="http://schemas.android.com/apk/res/android">
    <application
        android:icon="@mipmap/ic_launcher"
        android:roundIcon="@mipmap/ic_launcher_round">
$oauthActivity    </application>
</manifest>
"""
            )
        } else if (manifest.exists()) {
            manifest.delete()
        }
    }
}

val generateOauthRedirect = tasks.register("generateOauthRedirect") {
    val manifest = layout.buildDirectory.file(
        "generated/allwhitherOauthManifest/AndroidManifest.xml")
    val clientFile = repoDir.file("apps/$allwhitherProject/oauth-client.js").asFile
    if (clientFile.isFile) inputs.file(clientFile)
    outputs.file(manifest)
    doLast {
        val file = manifest.get().asFile
        if (oauthRedirectScheme.isEmpty()) {
            if (file.exists()) file.delete()
            return@doLast
        }
        file.parentFile.mkdirs()
        file.writeText(
            """
            <?xml version="1.0" encoding="utf-8"?>
            <manifest xmlns:android="http://schemas.android.com/apk/res/android">
                <application>
                    <activity
                        android:name="org.allwhither.starter.MainActivity"
                        android:launchMode="singleTask">
                        <intent-filter>
                            <action android:name="android.intent.action.VIEW" />
                            <category android:name="android.intent.category.DEFAULT" />
                            <category android:name="android.intent.category.BROWSABLE" />
                            <data android:scheme="$oauthRedirectScheme" />
                        </intent-filter>
                    </activity>
                </application>
            </manifest>
            """.trimIndent() + "\n"
        )
    }
}

val generateAppName = tasks.register<Exec>("generateAppName") {
    val embedScript = repoDir.file("tools/embed_resources.py")
    val projectDirectory = repoDir.dir("apps/$allwhitherProject")
    val generatedFile = layout.buildDirectory.file(
        "generated/allwhitherRes/values/strings.xml")
    inputs.file(embedScript)
    inputs.dir(projectDirectory)
    outputs.file(generatedFile)
    doFirst {
        generatedFile.get().asFile.parentFile.mkdirs()
    }
    commandLine(
        pythonExe,
        embedScript.asFile.absolutePath,
        "--platform", "android",
        "--project-dir", projectDirectory.asFile.absolutePath,
        "--output", generatedFile.get().asFile.absolutePath
    )
}

android {
    namespace = "org.allwhither.starter"
    compileSdk = 35

    kotlinOptions {
        jvmTarget = "1.8"
    }

    buildFeatures {
        buildConfig = true
    }

    defaultConfig {
        applicationId = applicationIdentifier
        minSdk = 23
        targetSdk = 35
        versionCode = 1
        versionName = "1.0"
        buildConfigField("String", "ALLWHITHER_PROJECT", "\"$allwhitherProject\"")
        buildConfigField("String", "OAUTH_REDIRECT_URI", "\"$oauthRedirectUri\"")
    }

    // Each build type accepts one manifest overlay. The launcher icon already
    // uses that slot and includes the redirect filter when this project has both.
    if (oauthRedirectScheme.isNotEmpty() && !hasLauncherIcon) {
        val oauthManifest = layout.buildDirectory.file(
            "generated/allwhitherOauthManifest/AndroidManifest.xml")
        listOf("debug", "release").forEach { buildType ->
            sourceSets.getByName(buildType).manifest.srcFile(oauthManifest.get().asFile)
        }
    }

    if (hasLauncherIcon) {
        val iconManifest = layout.buildDirectory.file(
            "generated/allwhitherIconManifest/AndroidManifest.xml")
        listOf("debug", "release").forEach { buildType ->
            sourceSets.getByName(buildType).manifest.srcFile(iconManifest.get().asFile)
        }
    }

    sourceSets {
        getByName("main") {
            java.srcDir(layout.buildDirectory.dir("generated/allwhitherEmbedded"))
            res.srcDir(layout.buildDirectory.dir("generated/allwhitherRes"))
            res.srcDir(layout.buildDirectory.dir("generated/allwhitherIcons"))
        }
    }

}

tasks.named("preBuild").configure {
    dependsOn(generateEmbeddedResources, generateAppName, generateLauncherIcon, generateOauthRedirect)
}

tasks.configureEach {
    if (name != "generateEmbeddedResources" &&
        name != "generateAppName" &&
        (name.contains("Kotlin") || name.contains("JavaCompile"))
    ) {
        dependsOn(generateEmbeddedResources, generateAppName)
    }
}

android.applicationVariants.configureEach {
    val projectOutputName = "$allwhitherProject-${name}.apk"
    outputs.configureEach {
        (this as com.android.build.gradle.internal.api.BaseVariantOutputImpl).outputFileName =
            projectOutputName
    }
}

dependencies {
    implementation("org.mozilla:rhino:1.7.15")
}
