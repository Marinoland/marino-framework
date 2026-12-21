plugins {
    id("com.android.application") version "8.9.3" apply false
    id("org.jetbrains.kotlin.android") version "2.0.21" apply false
}

val marinoProjectProperty = providers.gradleProperty("marinoProject")
val marinoProjectDirProperty = providers.gradleProperty("marinoProjectDir")
val marinoProject = if (marinoProjectProperty.isPresent) {
    marinoProjectProperty.get()
} else {
    throw GradleException("Pass -PmarinoProject with the project directory name.")
}
val marinoProjectDir = if (marinoProjectDirProperty.isPresent) {
    File(marinoProjectDirProperty.get()).canonicalFile
} else {
    throw GradleException("Pass -PmarinoProjectDir with the project path.")
}
require(marinoProject.matches(Regex("^[A-Za-z0-9][A-Za-z0-9._-]*$"))) {
    "marinoProject must be a project directory name."
}
require(File(marinoProjectDir, "$marinoProject.mfproj").isFile) {
    "Missing ${marinoProject}.mfproj in ${marinoProjectDir.path}."
}
val marinoBuildDir = marinoProjectDir.resolve("build/android")
rootProject.layout.buildDirectory.set(marinoBuildDir)
subprojects {
    project.layout.buildDirectory.set(marinoBuildDir.resolve(project.name))
}
