plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

import java.util.Properties

val marinoProjectProperty = providers.gradleProperty("marinoProject")
val marinoProject = if (marinoProjectProperty.isPresent) {
    marinoProjectProperty.get()
} else {
    throw GradleException("Pass -PmarinoProject with the project directory name.")
}
val repoDir = rootProject.layout.projectDirectory.dir("../..")
val marinoProjectDir = providers.gradleProperty("marinoProjectDir").orNull
    ?: throw GradleException("Pass -PmarinoProjectDir with the project path.")
val projectDirectory = File(marinoProjectDir).canonicalFile
val pythonExe = if (System.getProperty("os.name").startsWith("Windows")) "python" else "python3"
val projectEntry = File(projectDirectory, "$marinoProject.mfproj")
require(marinoProject.matches(Regex("^[A-Za-z0-9][A-Za-z0-9._-]*$"))) {
    "marinoProject must be a project directory name."
}
require(projectEntry.isFile) {
    "Missing ${projectEntry.path}."
}
val capabilityScript = repoDir.file("tools/capabilities.py").asFile
val enabledCapabilities = run {
    val process = ProcessBuilder(
        pythonExe,
        capabilityScript.absolutePath,
        "--project-dir",
        projectDirectory.absolutePath
    ).start()
    val text = process.inputStream.bufferedReader().readText()
    val errors = process.errorStream.bufferedReader().readText().trim()
    val code = process.waitFor()
    if (code != 0) {
        throw GradleException(errors.ifBlank { "Could not read components." })
    }
    text.lineSequence().map { it.trim() }.filter { it.isNotEmpty() }.toSet()
}

fun capabilityEnabled(name: String) = name in enabledCapabilities

val generateEmbeddedResources = tasks.register<Exec>("generateEmbeddedResources") {
    val embedScript = repoDir.file("tools/embed_resources.py")
    val generatedFile = layout.buildDirectory.file(
        "generated/marinoEmbedded/com/marinoland/framework/EmbeddedResourceData.kt")
    inputs.file(embedScript)
    inputs.files(fileTree(projectDirectory) {
        exclude("build/**")
        exclude("android-signing.properties")
        exclude("*.keystore")
        exclude("**/*.keystore")
        exclude("*.jks")
        exclude("**/*.jks")
    })
    outputs.file(generatedFile)
    doFirst {
        generatedFile.get().asFile.parentFile.mkdirs()
        layout.buildDirectory.dir("generated/marinoAssets").get().asFile.deleteRecursively()
    }
    commandLine(
        pythonExe,
        embedScript.asFile.absolutePath,
        "--platform", "kotlin",
        "--project-dir", projectDirectory.absolutePath,
        "--output", generatedFile.get().asFile.absolutePath
    )
}

val applicationIdentifier = run {
    val script = repoDir.file("tools/make_icon.py").asFile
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

fun readAppVersion(flag: String): String {
    val script = repoDir.file("tools/app_version.py").asFile
    val process = ProcessBuilder(
        pythonExe,
        script.absolutePath,
        flag,
        "--project-dir",
        projectDirectory.absolutePath
    ).start()
    val text = process.inputStream.bufferedReader().readText().trim()
    val errors = process.errorStream.bufferedReader().readText().trim()
    val code = process.waitFor()
    if (code != 0 || text.isEmpty()) {
        throw GradleException(errors.ifBlank { "Could not read application version." })
    }
    return text
}

val applicationVersion = readAppVersion("--print-version")
val applicationVersionCode = readAppVersion("--print-version-code").toIntOrNull()
    ?: throw GradleException("application.versionCode must be a positive integer.")

val androidOauthClientId = if (!capabilityEnabled("oauth")) {
    ""
} else run {
    val file = File(projectDirectory, "oauth-client.js")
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
    val generatedDir = layout.buildDirectory.dir("generated/marinoIcons")
    inputs.file(script)
    inputs.files(fileTree(projectDirectory) {
        exclude("build/**")
        exclude("android-signing.properties")
        exclude("*.keystore")
        exclude("**/*.keystore")
        exclude("*.jks")
        exclude("**/*.jks")
    })
    inputs.property("oauthRedirectScheme", oauthRedirectScheme)
    outputs.dir(generatedDir)
    if (hasLauncherIcon) {
        outputs.file(layout.buildDirectory.file(
            "generated/marinoIconManifest/AndroidManifest.xml"))
    }
    commandLine(
        pythonExe,
        script.asFile.absolutePath,
        "--platform", "android",
        "--project-dir", projectDirectory.absolutePath,
        "--output", generatedDir.get().asFile.absolutePath
    )
    doLast {
        val manifestDir = layout.buildDirectory.dir(
            "generated/marinoIconManifest").get().asFile
        val manifest = manifestDir.resolve("AndroidManifest.xml")
        if (hasLauncherIcon) {
            manifestDir.mkdirs()
            val oauthActivity = if (oauthRedirectScheme.isEmpty()) {
                ""
            } else {
                """
        <activity
            android:name="com.marinoland.framework.MainActivity"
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

val generateCapabilities = tasks.register<Exec>("generateCapabilities") {
    val generatedFile = layout.buildDirectory.file(
        "generated/marinoCapabilities/com/marinoland/framework/EnabledNativeApi.kt")
    inputs.file(capabilityScript)
    inputs.files(fileTree(projectDirectory) {
        exclude("build/**")
        exclude("android-signing.properties")
        exclude("*.keystore")
        exclude("**/*.keystore")
        exclude("*.jks")
        exclude("**/*.jks")
    })
    outputs.file(generatedFile)
    doFirst {
        generatedFile.get().asFile.parentFile.mkdirs()
    }
    commandLine(
        pythonExe,
        capabilityScript.absolutePath,
        "--project-dir", projectDirectory.absolutePath,
        "--kotlin", generatedFile.get().asFile.absolutePath
    )
}

val generateOauthRedirect = tasks.register("generateOauthRedirect") {
    val manifest = layout.buildDirectory.file(
        "generated/marinoOauthManifest/AndroidManifest.xml")
    val clientFile = File(projectDirectory, "oauth-client.js")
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
                        android:name="com.marinoland.framework.MainActivity"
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
    val generatedFile = layout.buildDirectory.file(
        "generated/marinoRes/values/strings.xml")
    inputs.file(embedScript)
    inputs.files(fileTree(projectDirectory) {
        exclude("build/**")
        exclude("android-signing.properties")
        exclude("*.keystore")
        exclude("**/*.keystore")
        exclude("*.jks")
        exclude("**/*.jks")
    })
    outputs.file(generatedFile)
    doFirst {
        generatedFile.get().asFile.parentFile.mkdirs()
    }
    commandLine(
        pythonExe,
        embedScript.asFile.absolutePath,
        "--platform", "android",
        "--project-dir", projectDirectory.absolutePath,
        "--output", generatedFile.get().asFile.absolutePath
    )
}

fun envSet(name: String) = System.getenv(name) != null

val androidSigningNames = listOf(
    "MARINO_ANDROID_KEYSTORE",
    "MARINO_ANDROID_KEYSTORE_PASSWORD",
    "MARINO_ANDROID_KEY_ALIAS",
    "MARINO_ANDROID_KEY_PASSWORD"
)
val androidSigningFile = File(projectDirectory, "android-signing.properties")
val androidSigningProperties = Properties().apply {
    if (androidSigningFile.isFile) {
        androidSigningFile.inputStream().use { load(it) }
    }
}
val androidEnvProvided = androidSigningNames.count { envSet(it) }

fun signingText(envName: String, propertyName: String): String? {
    if (androidEnvProvided > 0) return System.getenv(envName)
    return androidSigningProperties.getProperty(propertyName)
}

fun absoluteSigningPath(path: String): String {
    if (path.isEmpty()) return ""
    val file = File(path)
    return (if (file.isAbsolute) file else File(projectDirectory, path)).absolutePath
}

val androidKeystore = absoluteSigningPath(signingText("MARINO_ANDROID_KEYSTORE", "storeFile")?.trim().orEmpty())
val androidKeyAlias = signingText("MARINO_ANDROID_KEY_ALIAS", "keyAlias")?.trim().orEmpty()
val androidKeystorePassword = signingText("MARINO_ANDROID_KEYSTORE_PASSWORD", "storePassword")
val androidKeyPassword = signingText("MARINO_ANDROID_KEY_PASSWORD", "keyPassword")
val androidSigningProvided = if (androidEnvProvided > 0) {
    androidEnvProvided
} else {
    listOf("storeFile", "storePassword", "keyAlias", "keyPassword")
        .count { androidSigningProperties.getProperty(it) != null }
}
val androidReleaseSigning = androidSigningProvided == 4 &&
    androidKeystore.isNotEmpty() &&
    androidKeyAlias.isNotEmpty() &&
    androidKeystorePassword != null &&
    androidKeyPassword != null
val androidReleaseRequested = gradle.startParameter.taskNames.any { taskName ->
    val leaf = taskName.substringAfterLast(':')
    leaf.equals("assemble", ignoreCase = true) ||
        leaf.equals("build", ignoreCase = true) ||
        leaf.equals("bundle", ignoreCase = true) ||
        leaf.contains("Release", ignoreCase = true)
}
if (androidReleaseRequested && androidSigningProvided != 0 && !androidReleaseSigning) {
    throw GradleException(
        "Android release signing needs storeFile, storePassword, keyAlias, and " +
            "keyPassword in android-signing.properties, or MARINO_ANDROID_KEYSTORE, " +
            "MARINO_ANDROID_KEYSTORE_PASSWORD, MARINO_ANDROID_KEY_ALIAS, and " +
            "MARINO_ANDROID_KEY_PASSWORD."
    )
}
if (androidReleaseRequested && androidReleaseSigning && !File(androidKeystore).isFile) {
    throw GradleException("Android keystore not found: $androidKeystore")
}

android {
    namespace = "com.marinoland.framework"
    compileSdk = 36

    kotlinOptions {
        jvmTarget = "1.8"
    }

    buildFeatures {
        buildConfig = true
    }

    defaultConfig {
        applicationId = applicationIdentifier
        minSdk = if (capabilityEnabled("ads")) 24 else 23
        targetSdk = 36
        versionCode = applicationVersionCode
        versionName = applicationVersion
        buildConfigField("String", "MARINO_PROJECT", "\"$marinoProject\"")
        buildConfigField("String", "OAUTH_REDIRECT_URI", "\"$oauthRedirectUri\"")
    }

    if (androidReleaseSigning) {
        val storePassword = androidKeystorePassword ?: ""
        val keyPassword = androidKeyPassword ?: ""
        signingConfigs {
            create("release") {
                storeFile = File(androidKeystore)
                this.storePassword = storePassword
                this.keyAlias = androidKeyAlias
                this.keyPassword = keyPassword
            }
        }
        buildTypes {
            release {
                signingConfig = signingConfigs.getByName("release")
            }
        }
    }

    // Each build type accepts one manifest overlay. The launcher icon already
    // uses that slot and includes the redirect filter when this project has both.
    if (oauthRedirectScheme.isNotEmpty() && !hasLauncherIcon) {
        val oauthManifest = layout.buildDirectory.file(
            "generated/marinoOauthManifest/AndroidManifest.xml")
        listOf("debug", "release").forEach { buildType ->
            sourceSets.getByName(buildType).manifest.srcFile(oauthManifest.get().asFile)
        }
    }

    if (hasLauncherIcon) {
        val iconManifest = layout.buildDirectory.file(
            "generated/marinoIconManifest/AndroidManifest.xml")
        listOf("debug", "release").forEach { buildType ->
            sourceSets.getByName(buildType).manifest.srcFile(iconManifest.get().asFile)
        }
    }

    sourceSets {
        getByName("main") {
            java.srcDir(layout.buildDirectory.dir("generated/marinoEmbedded"))
            java.srcDir(layout.buildDirectory.dir("generated/marinoCapabilities"))
            if (capabilityEnabled("crypto")) java.srcDir("src/crypto/java")
            if (capabilityEnabled("file")) java.srcDir("src/file/java")
            if (capabilityEnabled("file") && capabilityEnabled("file-picker")) {
                java.srcDir("src/file-picker/java")
            }
            if (capabilityEnabled("http")) java.srcDir("src/http/java")
            if (capabilityEnabled("oauth")) java.srcDir("src/oauth/java")
            if (capabilityEnabled("sound")) java.srcDir("src/sound/java")
            if (capabilityEnabled("net")) java.srcDir("src/net/java")
            if (capabilityEnabled("accelerometer")) java.srcDir("src/accelerometer/java")
            if (capabilityEnabled("ads")) java.srcDir("src/ads/java")
            if (capabilityEnabled("audio-core")) java.srcDir("src/audio-core/java")
            if (capabilityEnabled("graphics")) java.srcDir("src/graphics/java")
            if (capabilityEnabled("graphics") && capabilityEnabled("graphics-physics2d")) {
                java.srcDir("src/graphics-physics2d/java")
            }
            if (capabilityEnabled("graphics") && capabilityEnabled("graphics-physics3d")) {
                java.srcDir("src/graphics-physics3d/java")
            }
            if (capabilityEnabled("graphics") && capabilityEnabled("graphics-fx")) {
                java.srcDir("src/graphics-fx/java")
            }
            if (capabilityEnabled("graphics") && capabilityEnabled("graphics-motion")) {
                java.srcDir("src/graphics-motion/java")
            }
            if (capabilityEnabled("graphics") && capabilityEnabled("graphics-tilemap")) {
                java.srcDir("src/graphics-tilemap/java")
            }
            if (capabilityEnabled("graphics") && capabilityEnabled("graphics-assets")) {
                java.srcDir("src/graphics-assets/java")
            }
            if (capabilityEnabled("graphics") && capabilityEnabled("graphics-snapshot")) {
                java.srcDir("src/graphics-snapshot/java")
            }
            if (capabilityEnabled("graphics-ui")) java.srcDir("src/graphics-ui/java")
            if (capabilityEnabled("workspace")) java.srcDir("src/workspace/java")
            if (capabilityEnabled("workspace") && capabilityEnabled("workspace-core")) {
                java.srcDir("src/workspace-core/java")
            }
            if (capabilityEnabled("workspace") && capabilityEnabled("workspace-editor")) {
                java.srcDir("src/workspace-editor/java")
            }
            if (capabilityEnabled("workspace") && capabilityEnabled("workspace-transport")) {
                java.srcDir("src/workspace-transport/java")
            }
            res.srcDir(layout.buildDirectory.dir("generated/marinoRes"))
            res.srcDir(layout.buildDirectory.dir("generated/marinoIcons"))
        }
    }

}

tasks.named("preBuild").configure {
    dependsOn(
        generateEmbeddedResources,
        generateAppName,
        generateLauncherIcon,
        generateOauthRedirect,
        generateCapabilities
    )
}

tasks.configureEach {
    if (name != "generateEmbeddedResources" &&
        name != "generateAppName" &&
        name != "generateCapabilities" &&
        (name.contains("Kotlin") || name.contains("JavaCompile"))
    ) {
        dependsOn(generateEmbeddedResources, generateAppName, generateCapabilities)
    }
}

android.applicationVariants.configureEach {
    val projectOutputName = "$marinoProject-${name}.apk"
    outputs.configureEach {
        (this as com.android.build.gradle.internal.api.BaseVariantOutputImpl).outputFileName =
            projectOutputName
    }
}

dependencies {
    implementation("org.mozilla:rhino:1.7.15")
    if (capabilityEnabled("ads")) {
        implementation("com.google.android.libraries.ads.mobile.sdk:ads-mobile-sdk:1.7.0")
    }
}
