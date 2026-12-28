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
    mainClass.set("org.marino.starter.WorldFixtureKt")
}

val stageWorld = tasks.register<Copy>("stageWorld") {
    from("../app/src/graphics/java/org/marino/starter/GraphicsWorld.kt")
    from("../app/src/graphics/java/org/marino/starter/GraphicsMotion.kt")
    from("../app/src/graphics/java/org/marino/starter/GraphicsPhysics2d.kt")
    from("../app/src/graphics/java/org/marino/starter/GraphicsPool.kt")
    from("../app/src/graphics/java/org/marino/starter/GraphicsParticles.kt")
    from("../app/src/graphics/java/org/marino/starter/GraphicsProjection.kt")
    into(layout.buildDirectory.dir("world-src/org/marino/starter"))
}

val stageInputTest = tasks.register<Copy>("stageInputTest") {
    from("../app/src/main/java/org/marino/starter/InputSnapshot.kt")
    from("../app/src/main/java/org/marino/starter/JsValues.kt")
    into(layout.buildDirectory.dir("input-test-src/org/marino/starter"))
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
