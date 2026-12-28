package org.marino.starter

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
    val loaded = loadScene(parseGraphicsDocument(sceneText, "Scene", scenePath), scenePath) { path ->
        textFor(files, path)
    }
    val world = GraphicsWorld("fixture")
    world.clipResource = { path -> textFor(files, path) }
    val calls = ArrayList<String>()
    defineSprites(world, fixture)
    if (fixture.opt("deferClips") != true) defineFileClips(world, files)
    placeLoaded(world, loaded, calls)
    if (steps != null) {
        for (index in 0 until steps.length()) {
            val step = steps.opt(index) as? JSONObject
                ?: throw IllegalArgumentException("A fixture step must be an object.")
            applyStep(world, files, scenePath, step, calls)
            world.checkSprites()
        }
    }
    world.checkSprites()
    val result = JSONObject()
        .put("calls", JSONArray(calls))
        .put("nodes", snapshotNodes(world))
        .put("alpha", world.alpha())
    if (fixture.opt("recordActions") == true) result.put("actions", actionSnapshot(world))
    return result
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
    world.stepTimers { call -> record(call, calls) }
}

private fun applyStep(
    world: GraphicsWorld,
    files: JSONObject,
    scenePath: String,
    step: JSONObject,
    calls: MutableList<String>,
) {
    val op = step.opt("op") as? String ?: throw IllegalArgumentException("Unknown fixture op ''.")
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
            world.visuals().filter { it.id.startsWith("$id#particle") }.forEach {
                calls.add("particle:$id:${jsNumber(it.x)}:${jsNumber(it.y)}:${jsNumber(it.width)}")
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
        "move2d" -> {
            val id = step.opt("id") as? String ?: ""
            val moved = world.move2d(id, finite(step.opt("dx"), "dx"), finite(step.opt("dy"), "dy"))
            calls.add("move2d:$id:${jsNumber(moved.x)}:${jsNumber(moved.y)}:${moved.grounded}")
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
        "pointer" -> offerStepPointer(world, step)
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
