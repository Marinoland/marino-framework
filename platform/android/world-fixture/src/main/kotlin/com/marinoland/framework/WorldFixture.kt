package com.marinoland.framework

import org.json.JSONArray
import org.json.JSONObject
import org.json.JSONTokener
import java.io.File
import kotlin.system.exitProcess

/* Prints the same { calls, nodes } object as platform/web/world-fixture.js. */

fun main(args: Array<String>) {
    if (args.size != 1 || args[0].isEmpty()) {
        System.err.println("Usage: world-fixture <fixture.json>")
        exitProcess(2)
    }
    try {
        val root = JSONTokener(File(args[0]).readText()).nextValue()
        val fixture = root as? JSONObject ?: throw IllegalArgumentException("A fixture must be an object.")
        println(runFixture(fixture).toString())
    } catch (error: Exception) {
        System.err.println(error.message ?: error.toString())
        exitProcess(1)
    }
}

private fun jsNumber(value: Double): String {
    if (value.isNaN()) return "NaN"
    if (value == Double.POSITIVE_INFINITY) return "Infinity"
    if (value == Double.NEGATIVE_INFINITY) return "-Infinity"
    if (value == 0.0) return "0"
    return java.lang.Double.toString(value).removeSuffix(".0")
}

private fun textFor(files: JSONObject, path: String): String {
    if (!files.has(path)) throw IllegalArgumentException("Embedded resource '$path' was not found.")
    val value = files.get(path)
    return if (value is String) value else value.toString()
}

private fun installPhysicsSolvers() {
    val solvers = listOf(
        "com.marinoland.framework.GraphicsPhysics2dKt" to "installGraphicsPhysics2d",
        "com.marinoland.framework.GraphicsPhysics3dKt" to "installGraphicsPhysics3d",
        "com.marinoland.framework.GraphicsFxKt" to "installGraphicsFx",
        "com.marinoland.framework.GraphicsMotionUnitKt" to "installGraphicsMotion",
        "com.marinoland.framework.GraphicsTilemapKt" to "installGraphicsTilemap",
        "com.marinoland.framework.GraphicsAssetsKt" to "installGraphicsAssets",
        "com.marinoland.framework.GraphicsSnapshotKt" to "installGraphicsSnapshot",
    )
    for ((className, methodName) in solvers) {
        try {
            Class.forName(className).getDeclaredMethod(methodName).invoke(null)
        } catch (_: ClassNotFoundException) {
        }
    }
}

private fun runFixture(fixture: JSONObject): JSONObject {
    val files = fixture.opt("files") as? JSONObject
        ?: throw IllegalArgumentException("Fixture files must be an object.")
    val scenePath = fixture.opt("scene") as? String
    if (scenePath.isNullOrEmpty()) throw IllegalArgumentException("Fixture scene must be a non-empty path.")
    val steps = when (val value = if (fixture.has("steps")) fixture.get("steps") else null) {
        null -> null
        is JSONArray -> value
        else -> throw IllegalArgumentException("Fixture steps must be an array.")
    }
    val sceneText = textFor(files, scenePath)
    /* body2d stores motion and shape while the scene loads. */
    installPhysicsSolvers()
    val loaded = loadScene(parseGraphicsDocument(sceneText, "Scene", scenePath), scenePath) { path ->
        textFor(files, path)
    }
    val world = GraphicsWorld("fixture")
    world.clipResource = { path -> textFor(files, path) }
    val calls = ArrayList<String>()
    defineBinaryMeshes(world, fixture)
    defineFileMaterials(world, files)
    defineFileMeshMeta(world, files)
    defineSprites(world, fixture)
    defineFonts(world, fixture)
    defineAudioClips(world, fixture)
    if (fixture.opt("deferClips") != true) defineFileClips(world, files)
    defineFileTimelines(world, files)
    defineFileNavs(world, files)
    defineFileTilesets(world, files)
    world.timelineLog = { message -> calls.add("timelineLog:$message") }
    if (!fixture.has("timelineAudio") || fixture.optBoolean("timelineAudio", true)) {
        world.timelineAudio = { path -> calls.add("timelineAudio:$path") }
    }
    world.timelineScene = { path -> calls.add("timelineLoad:$path") }
    placeLoaded(world, loaded, calls)
    val replication = ReplicationFixture()
    if (steps != null) {
        for (index in 0 until steps.length()) {
            val step = steps.opt(index) as? JSONObject
                ?: throw IllegalArgumentException("A fixture step must be an object.")
            applyStep(world, files, scenePath, step, calls, replication)
            world.updateAudio()
            world.checkSprites()
        }
    }
    world.checkSprites()
    val result = JSONObject()
        .put("calls", JSONArray(calls))
        .put("nodes", snapshotNodes(world))
        .put("draw", snapshotDraw(world))
        .put("alpha", world.alpha())
    if (fixture.opt("recordActions") == true) result.put("actions", actionSnapshot(world))
    return result
}

private fun defineAudioClips(world: GraphicsWorld, fixture: JSONObject) {
    if (!fixture.has("audioClips") || fixture.isNull("audioClips")) return
    val table = fixture.optJSONObject("audioClips")
        ?: throw IllegalArgumentException("audioClips must be an object.")
    val keys = table.keys()
    while (keys.hasNext()) {
        val key = keys.next()
        val definition = table.optJSONObject(key)
            ?: throw IllegalArgumentException("an audio clip must be an object.")
        val samples = definition.optJSONArray("samples") ?: JSONArray()
        val channels = if (definition.has("channels")) definition.get("channels").toString().toIntOrNull() ?: 1 else 1
        val rate = if (definition.has("rate")) definition.get("rate").toString().toDoubleOrNull()?.toInt() ?: 44100 else 44100
        val floats = FloatArray(samples.length()) { index ->
            (samples.opt(index) as? Number)?.toFloat() ?: 0f
        }
        world.defineAudio(key, floats, if (channels == 2) 2 else 1, rate)
    }
}

private fun defineFonts(world: GraphicsWorld, fixture: JSONObject) {
    if (!fixture.has("fonts") || fixture.isNull("fonts")) return
    val table = fixture.optJSONObject("fonts") ?: throw IllegalArgumentException("fonts must be an object.")
    val keys = table.keys()
    while (keys.hasNext()) {
        val key = keys.next()
        val font = table.optJSONObject(key) ?: throw IllegalArgumentException("a font must be an object.")
        world.defineFont(key, font.toString())
    }
}

private fun defineBinaryMeshes(world: GraphicsWorld, fixture: JSONObject) {
    if (!fixture.has("binaryFiles") || fixture.isNull("binaryFiles")) return
    val table = fixture.optJSONObject("binaryFiles")
        ?: throw IllegalArgumentException("binaryFiles must be an object.")
    val keys = table.keys()
    while (keys.hasNext()) {
        val key = keys.next()
        val encoded = table.opt(key) as? String
            ?: throw IllegalArgumentException("binary file '$key' must be base64 text.")
        val bytes = try {
            java.util.Base64.getDecoder().decode(encoded)
        } catch (error: IllegalArgumentException) {
            throw IllegalArgumentException("binary file '$key' is not valid base64.")
        }
        world.defineMesh3d(key, bytes)
    }
}

private fun defineSprites(world: GraphicsWorld, fixture: JSONObject) {
    if (!fixture.has("sprites") || fixture.isNull("sprites")) return
    val sprites = fixture.get("sprites") as? JSONObject
        ?: throw IllegalArgumentException("sprites must be an object.")
    val keys = sprites.keys()
    while (keys.hasNext()) {
        val name = keys.next()
        val rect = sprites.get(name) as? JSONObject
            ?: throw IllegalArgumentException("a sprite rect must be an object.")
        val values = DoubleArray(4)
        val names = arrayOf("u0", "v0", "u1", "v1")
        for (index in names.indices) {
            val number = if (rect.has(names[index]) && !rect.isNull(names[index])) rect.get(names[index]) as? Number else null
            val value = number?.toDouble()
            if (value == null || !value.isFinite()) {
                throw IllegalArgumentException("a sprite rect needs u0, v0, u1, and v1.")
            }
            values[index] = value
        }
        val width = if (rect.has("texWidth") && !rect.isNull("texWidth")) rect.get("texWidth") as? Number else null
        val height = if (rect.has("texHeight") && !rect.isNull("texHeight")) rect.get("texHeight") as? Number else null
        val widthValue = width?.toDouble()
        val heightValue = height?.toDouble()
        val hasSize = widthValue != null && widthValue.isFinite() && heightValue != null && heightValue.isFinite()
        world.defineSprite(
            name,
            values[0],
            values[1],
            values[2],
            values[3],
            hasSize,
            if (widthValue != null && widthValue.isFinite()) widthValue else 0.0,
            if (heightValue != null && heightValue.isFinite()) heightValue else 0.0,
        )
    }
}

private fun defineFileMaterials(world: GraphicsWorld, files: JSONObject) {
    val keys = files.keys()
    while (keys.hasNext()) {
        val key = keys.next()
        if (!key.endsWith(".material.json")) continue
        world.defineMaterial(key, parseGraphicsDocument(textFor(files, key), "Material", key))
    }
}

private fun defineFileMeshMeta(world: GraphicsWorld, files: JSONObject) {
    val keys = files.keys()
    while (keys.hasNext()) {
        val key = keys.next()
        if (!key.endsWith(".json")) continue
        if (key.endsWith(".clip.json") || key.endsWith(".timeline.json") ||
            key.endsWith(".tileset.json") || key.endsWith(".material.json")) continue
        val document = try { parseGraphicsDocument(textFor(files, key), "Mesh", key) } catch (error: Exception) { continue }
        if (document["skin"] !is Map<*, *>) continue
        world.defineMeshMeta(key.removeSuffix(".json") + ".mesh", document)
    }
}

private fun meshDrawCall(world: GraphicsWorld, id: String, calls: MutableList<String>) {
    val visual = world.visuals().firstOrNull { it.id == id }
        ?: throw IllegalArgumentException("Graphics object '$id' has no sprite or mesh.")
    val out = StringBuilder("meshDraw:{\"mesh\":")
    out.append(JSONObject.quote(if (visual.mesh != null) visual.meshPath else ""))
    out.append(",\"shape\":").append(JSONObject.quote(visual.shape))
    out.append(",\"vertices\":")
    val mesh = visual.mesh
    if (mesh != null && mesh.renderVertices.isNotEmpty()) {
        out.append('[')
        mesh.renderVertices.forEachIndexed { index, value ->
            if (index > 0) out.append(',')
            out.append(jsNumber(value.toDouble()))
        }
        out.append(']')
    } else out.append("null")
    out.append(",\"uvs\":")
    if (mesh != null && mesh.renderUvs.isNotEmpty()) {
        out.append('[')
        mesh.renderUvs.forEachIndexed { index, value ->
            if (index > 0) out.append(',')
            out.append(jsNumber(value.toDouble()))
        }
        out.append(']')
    } else out.append("null")
    out.append(",\"materialPath\":").append(JSONObject.quote(visual.materialPath))
    out.append(",\"material\":")
    val material = visual.material
    if (material == null) out.append("null")
    else {
        out.append("{\"shader\":").append(JSONObject.quote(material.shader))
        out.append(",\"color\":").append(JSONObject.quote(material.color))
        out.append(",\"albedo\":").append(JSONObject.quote(material.albedo))
        out.append(",\"cutoff\":").append(jsNumber(material.cutoff))
        out.append(",\"blend\":").append(JSONObject.quote(material.blend)).append('}')
    }
    out.append('}')
    calls.add(out.toString())
}

private fun defineFileTilesets(world: GraphicsWorld, files: JSONObject) {
    val keys = files.keys()
    while (keys.hasNext()) {
        val key = keys.next()
        if (!key.endsWith(".tileset.json")) continue
        world.defineTileset(key, parseGraphicsDocument(textFor(files, key), "Tileset", key))
    }
}

private fun defineFileNavs(world: GraphicsWorld, files: JSONObject) {
    val keys = files.keys()
    while (keys.hasNext()) {
        val key = keys.next()
        if (!key.endsWith(".nav")) continue
        world.defineNavDoc(key, parseGraphicsDocument(textFor(files, key), "Navmesh", key))
    }
}

private fun defineFileTimelines(world: GraphicsWorld, files: JSONObject) {
    val keys = files.keys()
    while (keys.hasNext()) {
        val key = keys.next()
        if (!key.endsWith(".timeline.json")) continue
        world.defineTimeline(key, parseGraphicsDocument(textFor(files, key), "Timeline", key))
    }
}

private fun defineFileClips(world: GraphicsWorld, files: JSONObject) {
    val keys = files.keys()
    while (keys.hasNext()) {
        val key = keys.next()
        if (!key.endsWith(".clip.json")) continue
        world.defineClip(key, parseGraphicsDocument(textFor(files, key), "Clip", key))
    }
}

private fun actionSnapshot(world: GraphicsWorld): JSONObject {
    val actions = JSONObject()
    for (name in world.actionNames()) {
        val reading = world.actionReading(name) ?: continue
        val item = if (reading.button) {
            JSONObject().put("value", reading.value)
        } else {
            JSONObject().put("x", reading.x).put("y", reading.y)
        }
        actions.put(name, item)
    }
    return actions
}

private fun placeLoaded(world: GraphicsWorld, loaded: LoadedScene, calls: MutableList<String>) {
    val before = world.orderSnapshot().filter { world.exists(it) }
    try {
        for (placement in loaded.placements) world.place(placement)
        drain(world, calls)
        val camera = loaded.camera
        if (camera != null) world.setCamera(camera)
        world.fog = loaded.fog
        world.sky = loaded.sky
    } catch (error: RuntimeException) {
        discardFresh(world, before)
        throw error
    }
}

private fun record(call: ScriptCall, calls: MutableList<String>) {
    if (call.source.isEmpty()) return
    var line = "${call.type}:${call.targetId}:${jsNumber(call.dt)}"
    val fields = fieldsJson(call.fields)
    if (fields.isNotEmpty()) line += ":$fields"
    val extra = eventExtrasJson(call)
    if (extra.isNotEmpty()) line += ":$extra"
    calls.add(line)
}

private fun drain(world: GraphicsWorld, calls: MutableList<String>) {
    world.drain { call -> record(call, calls) }
}

private fun frame(world: GraphicsWorld, dt: Double, calls: MutableList<String>) {
    world.beginFrame(dt)
    drain(world, calls)
    world.stepFixed { call -> record(call, calls) }
    world.queuePhase("update")
    drain(world, calls)
    world.sampleAnimation()
    drain(world, calls)
    world.queuePhase("lateUpdate")
    drain(world, calls)
    world.finishFrame()
    world.stepTimers { call -> record(call, calls) }
}

private fun applyStep(
    world: GraphicsWorld,
    files: JSONObject,
    scenePath: String,
    step: JSONObject,
    calls: MutableList<String>,
    replication: ReplicationFixture,
) {
    val op = step.opt("op") as? String ?: throw IllegalArgumentException("Unknown fixture op ''.")
    if (replication.handle(op, step, calls)) return
    when (op) {
        "project" -> {
            val id = step.opt("id") as? String ?: ""
            val visual = world.visual(id)
            val camera = world.cameras().first()
            val view = graphicsLookAt(camera.x, camera.y, camera.z, camera.targetX, camera.targetY, camera.targetZ)
            val width = finite(step.opt("width"), "width")
            val height = finite(step.opt("height"), "height")
            val pixels = if (visual.space == "world") spritePixels(
                view, camera.projection, camera.size, camera.fov, visual.x, visual.y, visual.z,
                visual.width, visual.height, width, height,
            ) else SpritePixels(visual.x, visual.y, visual.width, visual.height)
            if (pixels == null) calls.add("project:$id:hidden")
            else calls.add("project:$id:${jsNumber(pixels.x)}:${jsNumber(pixels.y)}:${jsNumber(pixels.width)}:${jsNumber(pixels.height)}")
        }
        "emit" -> world.emit(step.opt("id") as? String ?: "", finite(step.opt("count"), "count"))
        "particles" -> {
            val id = step.opt("id") as? String ?: ""
            val node = world.nodes[id]
            val emitter = node?.components?.firstOrNull { it.type == "particles" }
            if (node != null && emitter != null && emitter.enabled && world.active(node) && !node.removing) emitter.particles.forEach {
                calls.add("particle:$id:${jsNumber(it.x)}:${jsNumber(it.y)}:${jsNumber(it.size)}")
            }
        }
        "pool" -> {
            val path = step.opt("path") as? String ?: ""
            val number = finite(step.opt("count"), "count")
            if (number != kotlin.math.floor(number) || number < 1 || number > 200)
                throw IllegalArgumentException("count must be from 1 through 200.")
            val id = world.pool(path, number.toInt()) { textFor(files, it) }
            drain(world, calls)
            calls.add("pool:$id")
        }
        "acquire" -> {
            val id = world.acquire(
                step.opt("pool") as? String ?: "",
                finite(step.opt("x"), "x"), finite(step.opt("y"), "y"), finite(step.opt("z"), "z"),
            )
            drain(world, calls)
            calls.add("acquire:$id")
        }
        "release" -> {
            world.release(step.opt("id") as? String ?: "")
            drain(world, calls)
        }
        "setGravity" -> {
            world.setGravity(finite(step.opt("x"), "gravity.x"), finite(step.opt("y"), "gravity.y"))
        }
        "setVelocity" -> {
            world.setVelocity(
                step.opt("id") as? String ?: "",
                finite(step.opt("vx"), "vx"),
                finite(step.opt("vy"), "vy"),
            )
        }
        "setPhysicsMatrix" -> {
            val matrix = step.opt("matrix") as? JSONArray
                ?: throw IllegalArgumentException("physics matrix must be 32 strings.")
            val rows = ArrayList<Any?>(matrix.length())
            for (i in 0 until matrix.length()) rows.add(matrix.opt(i))
            world.setPhysicsMatrix(rows)
        }
        "bodyState" -> {
            val id = step.opt("id") as? String ?: ""
            val state = world.bodyState(id)
            val body = JSONObject()
            body.put("x", state.x)
            body.put("y", state.y)
            body.put("vx", state.vx)
            body.put("vy", state.vy)
            body.put("rotation", state.rotation)
            calls.add("bodyState:$id:$body")
        }
        "raycast2d" -> {
            val mask = if (step.has("mask") && !step.isNull("mask")) {
                finite(step.opt("mask"), "mask").toLong() and 0xffffffffL
            } else 0xffffffffL
            val hit = world.raycast2d(
                finite(step.opt("x"), "x"),
                finite(step.opt("y"), "y"),
                finite(step.opt("dx"), "dx"),
                finite(step.opt("dy"), "dy"),
                mask,
            )
            if (hit == null) {
                calls.add("raycast2d:null")
            } else {
                val obj = JSONObject()
                obj.put("id", hit.id)
                obj.put("x", hit.x)
                obj.put("y", hit.y)
                obj.put("nx", hit.nx)
                obj.put("ny", hit.ny)
                obj.put("distance", hit.distance)
                calls.add("raycast2d:$obj")
            }
        }
        "overlap2d" -> {
            val mask = if (step.has("mask") && !step.isNull("mask")) {
                finite(step.opt("mask"), "mask").toLong() and 0xffffffffL
            } else 0xffffffffL
            val ids = world.overlap2d(
                finite(step.opt("x"), "x"),
                finite(step.opt("y"), "y"),
                finite(step.opt("radius"), "radius"),
                mask,
            )
            val array = JSONArray()
            for (id in ids) array.put(id)
            calls.add("overlap2d:$array")
        }
        "move2d" -> {
            val id = step.opt("id") as? String ?: ""
            val moved = world.move2d(id, finite(step.opt("dx"), "dx"), finite(step.opt("dy"), "dy"))
            calls.add("move2d:$id:${jsNumber(moved.x)}:${jsNumber(moved.y)}:${moved.grounded}")
        }
        "move3d" -> {
            val id = step.opt("id") as? String ?: ""
            val moved = world.move3d(id, finite(step.opt("dx"), "dx"), finite(step.opt("dy"), "dy"), finite(step.opt("dz"), "dz"))
            calls.add("move3d:$id:${moved.grounded}")
        }
        "setVelocity3d" -> {
            world.setVelocity3d(
                step.opt("id") as? String ?: "",
                finite(step.opt("vx"), "vx"),
                finite(step.opt("vy"), "vy"),
                finite(step.opt("vz"), "vz"),
            )
        }
        "bodyState3d" -> {
            val id = step.opt("id") as? String ?: ""
            val state = world.bodyState3d(id)
            calls.add("bodyState3d:$id:{\"x\":${jsNumber(state.x)},\"y\":${jsNumber(state.y)},\"z\":${jsNumber(state.z)},\"vx\":${jsNumber(state.vx)},\"vy\":${jsNumber(state.vy)},\"vz\":${jsNumber(state.vz)}}")
        }
        "raycast3d" -> {
            val mask = if (step.has("mask") && !step.isNull("mask")) {
                finite(step.opt("mask"), "mask").toLong() and 0xffffffffL
            } else 0xffffffffL
            val origin = step.optJSONObject("origin") ?: throw IllegalArgumentException("origin must be an object.")
            val direction = step.optJSONObject("direction") ?: throw IllegalArgumentException("direction must be an object.")
            val hit = world.raycast3d(
                finite(origin.opt("x"), "origin.x"),
                finite(origin.opt("y"), "origin.y"),
                finite(origin.opt("z"), "origin.z"),
                finite(direction.opt("x"), "direction.x"),
                finite(direction.opt("y"), "direction.y"),
                finite(direction.opt("z"), "direction.z"),
                mask,
            )
            if (hit == null) {
                calls.add("raycast3d:null")
            } else {
                val id = JSONObject.quote(hit.id)
                calls.add("raycast3d:{\"id\":$id,\"x\":${jsNumber(hit.x)},\"y\":${jsNumber(hit.y)},\"z\":${jsNumber(hit.z)},\"nx\":${jsNumber(hit.nx)},\"ny\":${jsNumber(hit.ny)},\"nz\":${jsNumber(hit.nz)},\"distance\":${jsNumber(hit.distance)}}")
            }
        }
        "frame" -> {
            if (!step.has("dt")) throw IllegalArgumentException("dt must be a finite number.")
            frame(world, step.getDouble("dt"), calls)
        }
        "set" -> {
            val id = step.opt("id") as? String ?: ""
            val fields = step.opt("fields") as? JSONObject
                ?: throw IllegalArgumentException("set fields must be an object.")
            world.setFields(id, parseGraphicsDocument(fields.toString(), "Fields", id))
            drain(world, calls)
        }
        "phase" -> {
            val type = step.opt("type") as? String ?: ""
            world.queuePhase(type)
            drain(world, calls)
        }
        "pause" -> {
            if (!step.has("paused") || step.get("paused") !is Boolean) {
                throw IllegalArgumentException("setPause requires a boolean.")
            }
            world.setPause(step.getBoolean("paused"))
        }
        "timeScale" -> {
            if (!step.has("scale")) throw IllegalArgumentException("timeScale must be a finite number.")
            world.setTimeScale(step.getDouble("scale"))
        }
        "remove" -> {
            val id = step.opt("id") as? String ?: ""
            world.remove(id)
            drain(world, calls)
        }
        "addComponent" -> {
            val id = step.opt("id") as? String ?: ""
            val component = step.opt("component") as? JSONObject
                ?: throw IllegalArgumentException("A component must be an object.")
            world.addComponent(id, parseGraphicsDocument(component.toString(), "Component", id))
            drain(world, calls)
        }
        "removeComponent" -> {
            val id = step.opt("id") as? String ?: ""
            if (!step.has("index")) {
                throw IllegalArgumentException("removeComponent requires a component index.")
            }
            val indexNumber = (step.get("index") as? Number)?.toDouble()
            if (indexNumber == null || !indexNumber.isFinite() || indexNumber != kotlin.math.floor(indexNumber)) {
                throw IllegalArgumentException("removeComponent requires a component index.")
            }
            world.removeComponent(id, indexNumber.toInt())
            drain(world, calls)
        }
        "setField" -> {
            val id = step.opt("id") as? String ?: ""
            if (!step.has("index")) throw IllegalArgumentException("setField requires a component index.")
            val indexNumber = (step.get("index") as? Number)?.toDouble()
            if (indexNumber == null || !indexNumber.isFinite() || indexNumber != kotlin.math.floor(indexNumber)) {
                throw IllegalArgumentException("setField requires a component index.")
            }
            val name = step.opt("name") as? String ?: ""
            val value = if (step.has("value")) step.get("value") else null
            world.setField(id, indexNumber.toInt(), name, value)
        }
        "broadcast" -> {
            val name = if (step.has("name")) step.get("name") else null
            val extra = if (!step.has("extra") || step.isNull("extra")) null else step.get("extra")
            world.broadcast(name, extra)
            drain(world, calls)
        }
        "after", "every" -> {
            val seconds = if (step.has("seconds")) step.get("seconds") else null
            val source = if (step.has("source")) step.get("source") else null
            if (op == "after") world.after(seconds, source) else world.every(seconds, source)
        }
        "cancel" -> {
            val id = if (step.has("id")) step.get("id") else null
            world.cancel(id)
        }
        "load", "loadAdditive" -> {
            val rawPath = if (step.has("path")) step.get("path") else null
            val path = rawPath as? String
            if (path.isNullOrEmpty()) {
                throw IllegalArgumentException(
                    if (op == "load") "load requires a scene path." else "loadAdditive requires a scene path."
                )
            }
            val loaded = loadScene(
                parseGraphicsDocument(textFor(files, path), "Scene", path),
                path,
            ) { resourcePath ->
                textFor(files, resourcePath)
            }
            if (op == "load") world.loadScene(loaded, path) { call -> record(call, calls) }
            else {
                world.addScene(loaded, path)
                drain(world, calls)
            }
        }
        "unload" -> {
            val rawPath = if (step.has("path")) step.get("path") else null
            world.unload(rawPath)
            drain(world, calls)
        }
        "instantiate" -> instantiate(world, files, scenePath, step, calls)
        "sample" -> {
            val id = step.opt("id") as? String ?: ""
            val clip = if (step.has("clip") && !step.isNull("clip")) step.get("clip") else null
            if (clip !is JSONObject) throw IllegalArgumentException("a clip must be an object.")
            val time = finiteOrNull(step, "time")
            world.applyClip(id, parseGraphicsDocument(clip.toString(), "Clip", ""), time ?: Double.NaN)
        }
        "setParameter" -> setMotion(world, step, true)
        "setTrigger" -> setMotion(world, step, false)
        "viewport" -> {
            world.setViewport(finite(step.opt("width"), "width"), finite(step.opt("height"), "height"))
        }
        "safeInsets" -> {
            world.setSafeInsets(
                if (step.has("left")) finite(step.opt("left"), "left") else 0.0,
                if (step.has("top")) finite(step.opt("top"), "top") else 0.0,
                if (step.has("right")) finite(step.opt("right"), "right") else 0.0,
                if (step.has("bottom")) finite(step.opt("bottom"), "bottom") else 0.0,
            )
        }
        "layout" -> {
            val id = step.opt("id") as? String ?: ""
            val rect = world.layoutOf(id)
            if (rect == null) calls.add("layout:$id:null")
            else calls.add("layout:$id:${jsNumber(rect.x)}:${jsNumber(rect.y)}:${jsNumber(rect.width)}:${jsNumber(rect.height)}")
        }
        "pointer" -> {
            offerStepPointer(world, step)
            drain(world, calls)
        }
        "stats" -> {
            val stat = world.stats()
            calls.add("stats:{\"frameMs\":" + jsNumber(stat.frameMs) + ",\"scriptMs\":" + jsNumber(stat.scriptMs) +
                ",\"fixedSteps\":" + stat.fixedSteps + ",\"nodes\":" + stat.nodes +
                ",\"drawCalls\":" + stat.drawCalls + ",\"batches\":" + stat.batches + "}")
        }
        "capture" -> calls.add("capture:" + world.captureJson())
        "apply" -> world.applyCapture(step.opt("value"))
        "tryApply" -> {
            try { world.applyCapture(step.opt("value")) } catch (error: Exception) { calls.add("applyError:" + (error.message ?: "")) }
        }
        "audio" -> world.audio(stepString(step, "id"), stepString(step, "action"))
        "mix" -> world.mix(stepString(step, "group"), finite(step.opt("volume"), "volume"))
        "legacyPlay" -> world.playLegacy(stepString(step, "clip"))
        "legacyStop" -> world.stopLegacy()
        "decodeWav" -> {
            val bytes = try {
                java.util.Base64.getDecoder().decode(stepString(step, "data"))
            } catch (error: IllegalArgumentException) {
                throw IllegalArgumentException("Audio must be PCM WAV.")
            }
            world.decodeAudioWav(stepString(step, "clip"), bytes)
        }
        "renderAudio" -> {
            val count = finite(step.opt("frames"), "frames")
            if (count != kotlin.math.floor(count) || count < 1.0) {
                throw IllegalArgumentException("frames must be an integer.")
            }
            val output = world.renderAudio(count.toInt())
            val values = JSONArray()
            for (sample in output) values.put(sample.toInt())
            calls.add("renderAudio:$values")
        }
        "setQuality" -> {
            val shadows = step.opt("shadows") as? Boolean
                ?: throw IllegalArgumentException("quality.shadows must be a boolean.")
            world.setQuality(shadows)
        }
        "shadowPasses" -> {
            world.visuals()
            calls.add("shadowPasses:${world.shadowPassesJson()}")
        }
        "meshDraw" -> meshDrawCall(world, stepString(step, "id"), calls)
        "meshCalls" -> calls.add("meshCalls:${world.meshCallsJson()}")
        "fogFactor" -> {
            val distance = finite(step.opt("distance"), "distance")
            calls.add("fogFactor:${jsNumber(distance)}:${jsNumber(world.fogFactor(distance))}")
        }
        "logs" -> {
            world.visuals()
            calls.add("logs:${world.logsJson()}")
        }
        "renderInfo" -> calls.add("renderInfo:${world.renderInfoJson()}")
        "timeline" -> world.timelineControl(stepString(step, "id"), stepString(step, "action"))
        "tile" -> {
            val id = stepString(step, "id")
            calls.add("tile:$id:${jsNumber(world.tile(id, finite(step.opt("column"), "column"), finite(step.opt("row"), "row")))}")
        }
        "setTile" -> world.setTile(
            stepString(step, "id"), finite(step.opt("column"), "column"),
            finite(step.opt("row"), "row"), finite(step.opt("tile"), "tile"),
        )
        "tileDraw" -> {
            val id = stepString(step, "id")
            world.visuals().filter { it.id.startsWith("$id#") && it.tile }.forEach {
                calls.add("tileDraw:${it.id}:${jsNumber(it.x)}:${jsNumber(it.y)}:${jsNumber(it.width)}:${jsNumber(it.height)}")
            }
        }
        "path" -> {
            val id = stepString(step, "id")
            calls.add("path:$id:" + world.tilePathJson(
                id, finite(step.opt("fromColumn"), "fromColumn"), finite(step.opt("fromRow"), "fromRow"),
                finite(step.opt("toColumn"), "toColumn"), finite(step.opt("toRow"), "toRow"),
            ))
        }
        "navPath" -> {
            val from = step.optJSONObject("from") ?: JSONObject()
            val to = step.optJSONObject("to") ?: JSONObject()
            calls.add("navPath:" + world.navPathJson(
                stepString(step, "path"),
                finite(from.opt("x"), "from.x"), finite(from.opt("z"), "from.z"),
                finite(to.opt("x"), "to.x"), finite(to.opt("z"), "to.z"),
            ))
        }
        "navBlock" -> world.navBlock(
            stepString(step, "path"), finite(step.opt("x"), "x"),
            finite(step.opt("z"), "z"), finite(step.opt("radius"), "radius"),
        )
        "navClear" -> world.navClear(stepString(step, "path"))
        "trailSamples" -> {
            val id = stepString(step, "id")
            val node = world.nodeOrThrowFixture(id)
            val trail = node.components.firstOrNull { it.type == "trail" }
                ?: throw IllegalArgumentException("Graphics object '$id' has no trail.")
            val points = JSONArray()
            for (point in trail.ribbonSamples) {
                points.put(JSONObject().put("x", point.x).put("y", point.y).put("z", point.z).put("age", point.age))
            }
            calls.add("trailSamples:$points")
        }
        "ribbonDraw" -> {
            val segments = world.ribbonSegments(stepString(step, "id"))
            val records = JSONArray()
            for (s in segments) {
                records.put(JSONObject()
                    .put("id", s.id).put("x", s.x).put("y", s.y).put("z", s.z)
                    .put("right", JSONArray().put(s.rx).put(s.ry).put(s.rz))
                    .put("down", JSONArray().put(s.dx).put(s.dy).put(s.dz))
                    .put("endDown", JSONArray().put(s.ex).put(s.ey).put(s.ez)))
            }
            calls.add("ribbonDraw:$records")
        }
        "field" -> {
            val readValue = world.field(stepString(step, "id"), stepIndex(step, "field"), stepString(step, "name"))
            calls.add("field:${stepString(step, "name")}:${schemaCanonical(readValue)}")
        }
        "componentField" -> {
            val fieldType = stepString(step, "type")
            val fieldKey = stepString(step, "name")
            val encoded = world.componentField(stepString(step, "id"), fieldType, fieldKey)
            calls.add("componentField:$fieldType:$fieldKey:${encoded ?: "missing"}")
        }
        else -> throw IllegalArgumentException("Unknown fixture op '$op'.")
    }
}

private fun finiteOrNull(step: JSONObject, name: String): Double? {
    if (!step.has(name) || step.isNull(name)) return null
    val number = (step.get(name) as? Number)?.toDouble() ?: return null
    return if (number.isFinite()) number else null
}

private fun stepIndex(step: JSONObject, label: String): Int {
    val number = finiteOrNull(step, "index")
    if (number == null || number != kotlin.math.floor(number)) {
        throw IllegalArgumentException("$label requires a component index.")
    }
    return number.toInt()
}

private fun stepString(step: JSONObject, name: String): String {
    return step.opt(name) as? String ?: ""
}

private fun setMotion(world: GraphicsWorld, step: JSONObject, parameter: Boolean) {
    val id = stepString(step, "id")
    val index = stepIndex(step, if (parameter) "setParameter" else "setTrigger")
    val name = stepString(step, "name")
    if (!parameter) {
        world.setTrigger(id, index, name)
        return
    }
    var isBoolean = false
    var flag = false
    var number = Double.NaN
    if (step.has("value") && !step.isNull("value")) {
        val value = step.get("value")
        when (value) {
            is Boolean -> {
                isBoolean = true
                flag = value
            }
            is Number -> number = value.toDouble()
        }
    }
    world.setParameter(id, index, name, isBoolean, flag, number)
}

private fun offerStepPointer(world: GraphicsWorld, step: JSONObject) {
    val pointerNumber = finiteOrNull(step, "pointerId") ?: return
    if (pointerNumber != kotlin.math.floor(pointerNumber)) return
    world.offerPointer(
        stepString(step, "type"),
        finiteOrNull(step, "x") ?: 0.0,
        finiteOrNull(step, "y") ?: 0.0,
        pointerNumber.toInt(),
    )
}

private fun instantiate(
    world: GraphicsWorld,
    files: JSONObject,
    scenePath: String,
    step: JSONObject,
    calls: MutableList<String>,
) {
    val description = (step.opt("description") as? JSONObject)?.let { JSONObject(it.toString()) }
        ?: throw IllegalArgumentException("instantiate description must be an object.")
    val id = description.opt("id") as? String
    if (id.isNullOrEmpty()) description.put("id", world.uniqueId())
    val scene = JSONObject().put("objects", JSONArray().put(description))
    val loaded = loadScene(parseGraphicsDocument(scene.toString(), "Scene", scenePath), scenePath) { path ->
        textFor(files, path)
    }
    if (loaded.placements.size != 1) {
        throw IllegalArgumentException("instantiate description must be an object.")
    }
    val before = world.orderSnapshot().filter { world.exists(it) }
    try {
        world.place(loaded.placements[0])
        drain(world, calls)
    } catch (error: RuntimeException) {
        discardFresh(world, before)
        throw error
    }
}

private fun discardFresh(world: GraphicsWorld, before: List<String>) {
    val known = before.toHashSet()
    for (id in world.orderSnapshot()) {
        if (!known.contains(id)) world.discard(id)
    }
}

private fun snapshotDraw(world: GraphicsWorld): JSONArray {
    val draw = JSONArray()
    for (visual in world.visuals()) {
        val item = JSONObject()
            .put("kind", visual.kind)
            .put("id", visual.id)
            .put("x", visual.x)
            .put("y", visual.y)
            .put("z", visual.z)
            .put("width", visual.width)
            .put("height", visual.height)
            .put("color", visual.color)
            .put("image", visual.image)
        if (visual.kind == "mesh") {
            item.put("depth", visual.depth)
                .put("rotationX", visual.rotationX)
                .put("rotationY", visual.rotationY)
                .put("rotationZ", visual.rotationZ)
                .put("shape", visual.shape)
        } else {
            item.put("rotation", visual.rotation)
                .put("anchorX", visual.anchorX)
                .put("anchorY", visual.anchorY)
                .put("circle", visual.circle)
                .put("space", visual.space)
                .put("tile", visual.tile)
                .put("u0", visual.u0)
                .put("v0", visual.v0)
                .put("u1", visual.u1)
                .put("v1", visual.v1)
            if (visual.part >= 0) item.put("part", visual.part)
            if (visual.sliced) item.put("sliced", true)
        }
        draw.put(item)
    }
    return draw
}

private fun snapshotNodes(world: GraphicsWorld): JSONArray {
    val nodes = JSONArray()
    val roots = world.orderSnapshot().filter { id ->
        world.exists(id) && world.nodeView(id).parent.isEmpty()
    }
    for (id in roots) walk(world, id, nodes)
    return nodes
}

private fun walk(world: GraphicsWorld, id: String, nodes: JSONArray) {
    val node = world.nodeView(id)
    nodes.put(
        JSONObject()
            .put("id", node.id)
            .put("x", node.world.x)
            .put("y", node.world.y)
            .put("z", node.world.z)
            .put("parent", node.parent)
            .put("tag", node.tag)
            .put("layer", node.layer)
            .put("scene", node.scene),
    )
    for (child in node.children) walk(world, child, nodes)
}

private class ReplNode(
    val id: String,
    var path: String = "",
    var owner: String = "host",
    var x: Double = 0.0,
    var y: Double = 0.0,
    var z: Double = 0.0,
    var rotation: Double = 0.0,
    var rotationX: Double = 0.0,
    var rotationY: Double = 0.0,
    var rotationZ: Double = 0.0,
) {
    var dirty = false
    val fields = JSONObject()
    fun copy(): ReplNode {
        val result = ReplNode(id, path, owner, x, y, z, rotation, rotationX, rotationY, rotationZ)
        result.dirty = dirty
        val keys = fields.keys()
        while (keys.hasNext()) {
            val key = keys.next()
            result.fields.put(key, fields.opt(key))
        }
        return result
    }
}

private class ReplPeer(val id: String, var x: Double = 0.0, var y: Double = 0.0, var z: Double = 0.0) {
    val kinds = ArrayList<String>()
    var calls = 0
    val nodes = HashMap<String, ReplNode>()
}

private class ReplicationFixture {
    private val replicated = HashSet<String>()
    private val nodes = HashMap<String, ReplNode>()
    private val peers = HashMap<String, ReplPeer>()
    private val interest = HashMap<String, Double>()

    private fun number(step: JSONObject, name: String, fallback: Double = 0.0): Double {
        if (!step.has(name)) return fallback
        val value = step.opt(name)
        return if (value is Number) value.toDouble() else fallback
    }

    private fun fieldsText(fields: JSONObject): String {
        val parts = ArrayList<String>()
        val keys = fields.keys()
        while (keys.hasNext()) {
            val key = keys.next()
            val value = fields.opt(key)
            val text = when (value) {
                null, JSONObject.NULL -> "null"
                is Number -> jsNumber(value.toDouble())
                is Boolean -> value.toString()
                else -> JSONObject.quote(value.toString())
            }
            parts.add(JSONObject.quote(key) + ":" + text)
        }
        return "{" + parts.joinToString(",") + "}"
    }

    fun handle(op: String, step: JSONObject, calls: MutableList<String>): Boolean {
        when (op) {
            "replicate" -> {
                replicated.add(stepString(step, "path"))
                return true
            }
            "replPeer" -> {
                val peer = ReplPeer(stepString(step, "id"), number(step, "x"), number(step, "y"), number(step, "z"))
                peers[peer.id] = peer
                return true
            }
            "replMovePeer" -> {
                val peer = peers[stepString(step, "id")] ?: return true
                peer.x = number(step, "x")
                peer.y = number(step, "y")
                peer.z = number(step, "z")
                return true
            }
            "replSpawn" -> {
                val node = ReplNode(
                    stepString(step, "id"),
                    stepString(step, "path"),
                    step.opt("owner") as? String ?: "host",
                    number(step, "x"),
                    number(step, "y"),
                    number(step, "z"),
                )
                nodes[node.id] = node
                for (peer in peers.values) {
                    peer.kinds.add("spawn")
                    peer.nodes[node.id] = ReplNode(node.id, node.path, node.owner, node.x, node.y, node.z)
                }
                return true
            }
            "replMutate" -> {
                val node = nodes[stepString(step, "id")] ?: return true
                val changes = step.optJSONObject("fields")
                if (changes != null) {
                    val keys = changes.keys()
                    while (keys.hasNext()) {
                        val key = keys.next()
                        node.fields.put(key, changes.opt(key))
                    }
                }
                if (step.has("x")) node.x = number(step, "x")
                if (step.has("y")) node.y = number(step, "y")
                if (step.has("z")) node.z = number(step, "z")
                if (step.has("rotation")) node.rotation = number(step, "rotation")
                if (step.has("rotationX")) node.rotationX = number(step, "rotationX")
                if (step.has("rotationY")) node.rotationY = number(step, "rotationY")
                if (step.has("rotationZ")) node.rotationZ = number(step, "rotationZ")
                node.dirty = true
                return true
            }
            "replPublish" -> {
                val changed = ArrayList<ReplNode>()
                for (node in nodes.values) {
                    if (!node.dirty) continue
                    changed.add(node.copy())
                    node.dirty = false
                }
                if (changed.isEmpty()) return true
                for (peer in peers.values) {
                    val visible = changed.filter { node ->
                        val radius = interest[node.id] ?: 0.0
                        if (!(radius > 0.0)) true
                        else {
                            val dx = peer.x - node.x
                            val dy = peer.y - node.y
                            val dz = peer.z - node.z
                            kotlin.math.sqrt(dx * dx + dy * dy + dz * dz) <= radius
                        }
                    }
                    if (visible.isEmpty()) continue
                    peer.kinds.add("state")
                    for (item in visible) {
                        val target = peer.nodes[item.id] ?: ReplNode(item.id).also { peer.nodes[item.id] = it }
                        target.x = item.x
                        target.y = item.y
                        target.z = item.z
                        target.rotation = item.rotation
                        target.rotationX = item.rotationX
                        target.rotationY = item.rotationY
                        target.rotationZ = item.rotationZ
                        val keys = item.fields.keys()
                        while (keys.hasNext()) {
                            val key = keys.next()
                            target.fields.put(key, item.fields.opt(key))
                        }
                    }
                }
                return true
            }
            "replInterest" -> {
                interest[stepString(step, "id")] = number(step, "radius")
                return true
            }
            "replRemote" -> {
                val caller = step.opt("caller") as? String ?: "host"
                val id = stepString(step, "id")
                val node = nodes[id]
                val ok = node != null && (caller == "host" || caller == node.owner)
                if (ok) {
                    for (peer in peers.values) {
                        peer.kinds.add("call")
                        if (peer.nodes.containsKey(id)) peer.calls += 1
                    }
                }
                calls.add("replRemote:$caller:$id:$ok")
                return true
            }
            "replRemove" -> {
                val id = stepString(step, "id")
                nodes.remove(id)
                for (peer in peers.values) {
                    peer.kinds.add("remove")
                    peer.nodes.remove(id)
                }
                return true
            }
            "replNode" -> {
                val peerId = stepString(step, "peer")
                val id = stepString(step, "id")
                val node = peers[peerId]?.nodes?.get(id)
                if (node == null) {
                    calls.add("replNode:$peerId:$id:null")
                } else {
                    calls.add(
                        "replNode:$peerId:$id:{\"x\":${jsNumber(node.x)},\"y\":${jsNumber(node.y)}," +
                            "\"z\":${jsNumber(node.z)},\"fields\":${fieldsText(node.fields)}}"
                    )
                }
                return true
            }
            "replKinds" -> {
                val peerId = stepString(step, "peer")
                val peer = peers[peerId]
                val kinds = "[" + (peer?.kinds?.joinToString(",") { kind -> JSONObject.quote(kind) } ?: "") + "]"
                calls.add("replKinds:$peerId:$kinds")
                return true
            }
            "replCalls" -> {
                val peerId = stepString(step, "peer")
                calls.add("replCalls:$peerId:${peers[peerId]?.calls ?: 0}")
                return true
            }
        }
        return false
    }
}
