plugins {
    kotlin("jvm") version "2.0.21"
    application
}

dependencies {
    implementation("org.json:json:20240303")
    testImplementation(kotlin("test"))
    testImplementation("org.mozilla:rhino:1.7.15")
}

kotlin {
    jvmToolchain(21)
}

application {
    mainClass.set("com.marinoland.framework.WorldFixtureKt")
}

val includePhysics2d = (findProperty("marinoPhysics2d") ?: "true").toString() != "false"
val includePhysics3d = (findProperty("marinoPhysics3d") ?: "true").toString() != "false"
val includeFx = (findProperty("marinoFx") ?: "true").toString() != "false"
val includeMotion = (findProperty("marinoMotion") ?: "true").toString() != "false"
val includeTilemap = (findProperty("marinoTilemap") ?: "true").toString() != "false"
val includeAssets = (findProperty("marinoAssets") ?: "true").toString() != "false"
val includeSnapshot = (findProperty("marinoSnapshot") ?: "true").toString() != "false"

val stageWorld = tasks.register<Sync>("stageWorld") {
    from("../app/src/graphics/java/com/marinoland/framework/GraphicsWorld.kt")
    from("../app/src/graphics/java/com/marinoland/framework/GraphicsMotion.kt")
    from("../app/src/graphics/java/com/marinoland/framework/GraphicsSimHooks.kt")
    from("../app/src/graphics/java/com/marinoland/framework/GraphicsPhysicsHooks.kt")
    from("../app/src/graphics/java/com/marinoland/framework/GraphicsPhysicsTypes.kt")
    if (includePhysics2d) {
        from("../app/src/graphics-physics2d/java/com/marinoland/framework/GraphicsPhysics2d.kt")
    }
    if (includePhysics3d) {
        from("../app/src/graphics-physics3d/java/com/marinoland/framework/GraphicsPhysics3d.kt")
    }
    from("../app/src/graphics/java/com/marinoland/framework/GraphicsHud.kt")
    from("../app/src/graphics/java/com/marinoland/framework/GraphicsParticles.kt")
    if (includeAssets) {
        from("../app/src/graphics-assets/java/com/marinoland/framework/GraphicsAssets.kt")
    }
    if (includeSnapshot) {
        from("../app/src/graphics-snapshot/java/com/marinoland/framework/GraphicsSnapshot.kt")
    }
    from("../app/src/graphics/java/com/marinoland/framework/GraphicsProjection.kt")
    from("../app/src/graphics/java/com/marinoland/framework/GraphicsSchema.kt")
    from("../app/src/audio-core/java/com/marinoland/framework/AudioCore.kt")
    from("../app/src/graphics/java/com/marinoland/framework/GraphicsExtras.kt")
    if (includeFx) {
        from("../app/src/graphics-fx/java/com/marinoland/framework/GraphicsFx.kt")
    }
    if (includeMotion) {
        from("../app/src/graphics-motion/java/com/marinoland/framework/GraphicsMotionUnit.kt")
    }
    if (includeTilemap) {
        from("../app/src/graphics-tilemap/java/com/marinoland/framework/GraphicsTilemap.kt")
    }
    into(layout.buildDirectory.dir("world-src/com/marinoland/framework"))
}

val stageInputTest = tasks.register<Copy>("stageInputTest") {
    from("../app/src/main/java/com/marinoland/framework/InputSnapshot.kt")
    from("../app/src/main/java/com/marinoland/framework/JsValues.kt")
    into(layout.buildDirectory.dir("input-test-src/com/marinoland/framework"))
}

sourceSets {
    main {
        kotlin {
            srcDir("src/main/kotlin")
            srcDir(layout.buildDirectory.dir("world-src"))
        }
    }
    test {
        kotlin.srcDir(layout.buildDirectory.dir("input-test-src"))
    }
}

tasks.named("compileKotlin") {
    dependsOn(stageWorld)
}

tasks.named("compileTestKotlin") {
    dependsOn(stageInputTest)
}

tasks.register("installFixture") {
    dependsOn("installDist")
    doLast {
        val launcher = layout.projectDirectory.file("world-fixture").asFile
        launcher.writeText(
            """
            #!/bin/sh
            here=${'$'}(CDPATH= cd -- "${'$'}(dirname "${'$'}0")" && pwd)
            exec "${'$'}here/build/install/world-fixture/bin/world-fixture" "${'$'}@"
            """.trimIndent() + "\n",
        )
        launcher.setExecutable(true)
    }
}
