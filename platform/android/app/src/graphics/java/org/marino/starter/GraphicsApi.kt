package org.marino.starter

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Color
import android.opengl.EGL14
import android.opengl.EGLConfig
import android.opengl.EGLContext
import android.opengl.EGLDisplay
import android.opengl.EGLSurface
import android.opengl.GLES30
import android.util.Log
import android.view.MotionEvent
import android.view.Surface
import android.view.TextureView
import android.view.View
import android.graphics.SurfaceTexture
import android.view.Choreographer
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.FloatBuffer
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.math.cos
import kotlin.math.roundToInt
import kotlin.math.sin
import kotlin.math.tan
import java.io.FileNotFoundException
import org.json.JSONException
import org.json.JSONObject
import org.mozilla.javascript.Context
import org.mozilla.javascript.Function
import org.mozilla.javascript.NativeArray
import org.mozilla.javascript.NativeObject
import org.mozilla.javascript.RhinoException
import org.mozilla.javascript.Scriptable
import org.mozilla.javascript.ScriptableObject
import org.mozilla.javascript.Undefined

private const val SPRITE_VS = """#version 300 es
layout(location = 0) in vec2 a_corner;
uniform vec2 u_resolution;
uniform vec4 u_rect;
uniform vec2 u_anchor;
uniform float u_rotation;
uniform float u_scale;
uniform vec4 u_uv;
out vec2 v_uv;
out vec2 v_local;
void main() {
  vec2 local = (a_corner - u_anchor) * u_rect.zw;
  float c = cos(u_rotation);
  float s = sin(u_rotation);
  vec2 rotated = vec2(c * local.x - s * local.y, s * local.x + c * local.y);
  vec2 pixel = (u_rect.xy + rotated) * u_scale;
  vec2 clip = vec2(pixel.x / u_resolution.x * 2.0 - 1.0, 1.0 - pixel.y / u_resolution.y * 2.0);
  gl_Position = vec4(clip, 0.0, 1.0);
  v_local = a_corner;
  v_uv = mix(u_uv.xy, u_uv.zw, a_corner);
}
"""

private const val SPRITE_FS = """#version 300 es
precision mediump float;
uniform sampler2D u_image;
uniform vec4 u_color;
uniform float u_circle;
in vec2 v_uv;
in vec2 v_local;
out vec4 fragColor;
void main() {
  if (u_circle > 0.5) {
    vec2 d = v_local - vec2(0.5);
    if (dot(d, d) > 0.25) discard;
  }
  fragColor = u_color * texture(u_image, v_uv);
}
"""

private const val MESH_VS = """#version 300 es
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_normal;
uniform mat4 u_mvp;
uniform mat4 u_model;
out vec3 v_normal;
void main() {
  gl_Position = u_mvp * vec4(a_position, 1.0);
  v_normal = mat3(u_model) * a_normal;
}
"""

private const val MESH_FS = """#version 300 es
precision mediump float;
uniform vec4 u_color;
in vec3 v_normal;
out vec4 fragColor;
float marinoPointAttenuation(float distance, float range) {
  return 1.0 / (1.0 + (distance * distance) / (range * range));
}
void main() {
  vec3 normal = normalize(v_normal);
  vec3 light = normalize(vec3(0.4, 0.8, 0.5));
  float shade = 0.25 + 0.75 * max(dot(normal, light), 0.0);
  fragColor = vec4(u_color.rgb * shade, u_color.a);
}
"""

private fun identity(): FloatArray = floatArrayOf(
    1f, 0f, 0f, 0f,
    0f, 1f, 0f, 0f,
    0f, 0f, 1f, 0f,
    0f, 0f, 0f, 1f
)

private fun multiply(left: FloatArray, right: FloatArray): FloatArray {
    val out = FloatArray(16)
    for (column in 0 until 4) {
        for (row in 0 until 4) {
            out[column * 4 + row] =
                left[row] * right[column * 4] +
                left[4 + row] * right[column * 4 + 1] +
                left[8 + row] * right[column * 4 + 2] +
                left[12 + row] * right[column * 4 + 3]
        }
    }
    return out
}

private fun translation(x: Float, y: Float, z: Float): FloatArray {
    val out = identity()
    out[12] = x
    out[13] = y
    out[14] = z
    return out
}

private fun scaling(x: Float, y: Float, z: Float): FloatArray {
    val out = identity()
    out[0] = x
    out[5] = y
    out[10] = z
    return out
}

private fun rotationX(degrees: Float): FloatArray {
    val radians = Math.toRadians(degrees.toDouble())
    val c = cos(radians).toFloat()
    val s = sin(radians).toFloat()
    val out = identity()
    out[5] = c
    out[6] = s
    out[9] = -s
    out[10] = c
    return out
}

private fun rotationY(degrees: Float): FloatArray {
    val radians = Math.toRadians(degrees.toDouble())
    val c = cos(radians).toFloat()
    val s = sin(radians).toFloat()
    val out = identity()
    out[0] = c
    out[2] = -s
    out[8] = s
    out[10] = c
    return out
}

private fun rotationZ(degrees: Float): FloatArray {
    val radians = Math.toRadians(degrees.toDouble())
    val c = cos(radians).toFloat()
    val s = sin(radians).toFloat()
    val out = identity()
    out[0] = c
    out[1] = s
    out[4] = -s
    out[5] = c
    return out
}

private fun lookAt(
    eyeX: Double, eyeY: Double, eyeZ: Double,
    targetX: Double, targetY: Double, targetZ: Double
): FloatArray = graphicsLookAt(eyeX, eyeY, eyeZ, targetX, targetY, targetZ)

private fun perspective(fov: Double, aspect: Float): FloatArray {
    val f = (1.0 / tan(Math.toRadians(fov) / 2.0)).toFloat()
    val near = 0.1f
    val far = 100f
    val out = FloatArray(16)
    out[0] = f / aspect
    out[5] = f
    out[10] = (far + near) / (near - far)
    out[11] = -1f
    out[14] = (2f * far * near) / (near - far)
    return out
}

private fun quad(): FloatArray = floatArrayOf(
    0f, 0f, 1f, 0f, 1f, 1f,
    0f, 0f, 1f, 1f, 0f, 1f
)

private fun box(): FloatArray {
    val faces = arrayOf(
        floatArrayOf(
            0.5f, -0.5f, 0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, -0.5f,
            0.5f, -0.5f, 0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 1f, 0f, 0f
        ),
        floatArrayOf(
            -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0.5f,
            -0.5f, -0.5f, -0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0.5f, -0.5f, -1f, 0f, 0f
        ),
        floatArrayOf(
            -0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
            -0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, -0.5f, 0f, 1f, 0f
        ),
        floatArrayOf(
            -0.5f, -0.5f, 0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f, -0.5f,
            -0.5f, -0.5f, 0.5f, 0.5f, -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0f, -1f, 0f
        ),
        floatArrayOf(
            -0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
            -0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0f, 0f, 1f
        ),
        floatArrayOf(
            0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f,
            0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0f, 0f, -1f
        )
    )
    val data = FloatArray(36 * 6)
    var cursor = 0
    for (face in faces) {
        for (vertex in 0 until 6) {
            val offset = vertex * 3
            data[cursor++] = face[offset]
            data[cursor++] = face[offset + 1]
            data[cursor++] = face[offset + 2]
            data[cursor++] = face[18]
            data[cursor++] = face[19]
            data[cursor++] = face[20]
        }
    }
    return data
}

private class CpuImage(val width: Int, val height: Int, val rgba: ByteBuffer)

private class UvWindow(val u0: Float, val v0: Float, val u1: Float, val v1: Float)

internal class DrawNode(
    val mesh: Boolean,
    val x: Float,
    val y: Float,
    val z: Float,
    val width: Float,
    val height: Float,
    val depth: Float,
    val rotation: Float,
    val rotationX: Float,
    val rotationY: Float,
    val rotationZ: Float,
    val anchorX: Float,
    val anchorY: Float,
    val circle: Boolean,
    val color: FloatArray,
    val image: String,
    val u0: Float,
    val v0: Float,
    val u1: Float,
    val v1: Float,
    val space: String,
)

private object SpriteImages {
    private val lock = Any()
    private val images = HashMap<String, CpuImage>()

    fun load(path: String): String {
        val hash = path.indexOf('#')
        val file = if (hash < 0) path else path.substring(0, hash)
        val suffix = if (hash < 0) "" else path.substring(hash)
        val normalized = try {
            EmbeddedResources.normalize(file)
        } catch (error: IllegalArgumentException) {
            throw IllegalArgumentException(error.message)
        }
        val extension = normalized.substringAfterLast('.', "").lowercase()
        if (extension != "png" && extension != "jpg" && extension != "jpeg" && extension != "gif") {
            throw IllegalArgumentException("image must be a JPEG, PNG, or GIF file.")
        }
        val stored = normalized + suffix
        val cached = synchronized(lock) { images.containsKey(normalized) }
        if (!cached) {
            val bytes = try {
                EmbeddedResources.readBytes(normalized)
            } catch (error: FileNotFoundException) {
                throw IllegalArgumentException(error.message)
            }
            val options = BitmapFactory.Options()
            options.inPreferredConfig = Bitmap.Config.ARGB_8888
            val bitmap = BitmapFactory.decodeByteArray(bytes, 0, bytes.size, options)
                ?: throw IllegalArgumentException("image must be a JPEG, PNG, or GIF file.")
            val width = bitmap.width
            val height = bitmap.height
            val pixels = IntArray(width * height)
            bitmap.getPixels(pixels, 0, width, 0, 0, width, height)
            bitmap.recycle()
            val rgba = ByteBuffer.allocateDirect(width * height * 4).order(ByteOrder.nativeOrder())
            for (pixel in pixels) {
                rgba.put((pixel shr 16 and 0xFF).toByte())
                rgba.put((pixel shr 8 and 0xFF).toByte())
                rgba.put((pixel and 0xFF).toByte())
                rgba.put((pixel ushr 24 and 0xFF).toByte())
            }
            rgba.flip()
            synchronized(lock) { images[normalized] = CpuImage(width, height, rgba) }
        }
        if (hash >= 0) SpriteSheets.window(stored)
        return stored
    }

    fun pixels(path: String): CpuImage? = synchronized(lock) { images[path] }
}

/* imported/<file>.json supplies filter, wrap, and sprite UV. Keys stay as written. */
private object SpriteSheets {
    private val full = UvWindow(0f, 0f, 1f, 1f)
    private val lock = Any()
    private val documents = HashMap<String, JSONObject?>()

    fun full(): UvWindow = full

    fun window(image: String): UvWindow {
        val hash = image.indexOf('#')
        if (hash < 0) return full
        val path = image.substring(0, hash)
        val name = image.substring(hash + 1)
        val document = document(path)
        val rect = if (document == null) null else match(document, path, name)
        if (rect == null) throw IllegalArgumentException("Sprite '$name' was not found in '$path'.")
        return rect
    }

    fun nearest(path: String): Boolean = document(path)?.optString("filter") == "nearest"

    fun repeat(path: String): Boolean = document(path)?.optString("wrap") == "repeat"

    private fun document(file: String): JSONObject? {
        val normalized = try {
            EmbeddedResources.normalize(file)
        } catch (error: IllegalArgumentException) {
            return null
        }
        synchronized(lock) {
            if (documents.containsKey(normalized)) return documents[normalized]
            val parsed = read(normalized)
            documents[normalized] = parsed
            return parsed
        }
    }

    private fun read(normalized: String): JSONObject? {
        val text = try {
            EmbeddedResources.readText("imported/$normalized.json")
        } catch (error: FileNotFoundException) {
            return null
        } catch (error: IllegalArgumentException) {
            return null
        }
        return try {
            JSONObject(text)
        } catch (error: JSONException) {
            null
        }
    }

    private fun match(document: JSONObject, path: String, name: String): UvWindow? {
        val sprites = document.optJSONArray("sprites")
        if (sprites != null) {
            for (index in 0 until sprites.length()) {
                val sprite = sprites.optJSONObject(index) ?: continue
                if (sprite.opt("name") != name) continue
                readUv(sprite)?.let { return it }
            }
        }
        val table = document.optJSONObject("table") ?: return null
        readUv(table.optJSONObject("$path#$name"))?.let { return it }
        val normalized = try {
            EmbeddedResources.normalize(path)
        } catch (error: IllegalArgumentException) {
            return null
        }
        if (normalized != path) return readUv(table.optJSONObject("$normalized#$name"))
        return null
    }

    private fun readUv(sprite: JSONObject?): UvWindow? {
        if (sprite == null) return null
        if (!sprite.has("u0") || !sprite.has("v0") || !sprite.has("u1") || !sprite.has("v1")) return null
        val u0 = sprite.optDouble("u0", Double.NaN)
        val v0 = sprite.optDouble("v0", Double.NaN)
        val u1 = sprite.optDouble("u1", Double.NaN)
        val v1 = sprite.optDouble("v1", Double.NaN)
        if (!u0.isFinite() || !v0.isFinite() || !u1.isFinite() || !v1.isFinite()) return null
        return UvWindow(u0.toFloat(), v0.toFloat(), u1.toFloat(), v1.toFloat())
    }
}

class GraphicsApi(private val activity: MainActivity) : GraphicsHost {
    private lateinit var scope: Scriptable
    private val surfaces = HashMap<String, GraphicsSurface>()
    private val scriptReports = HashSet<String>()
    private var reported = false

    fun attach(scope: Scriptable) {
        this.scope = scope
    }

    override fun createView(controlId: String, background: Int, scene: String?): View {
        val surface = GraphicsSurface(activity, this, controlId, background, scene)
        surfaces[controlId] = surface
        return surface
    }

    override fun close() {
        val open = surfaces.values.toList()
        surfaces.clear()
        for (surface in open) surface.close()
    }

    override fun controlReading(name: String): ControlActionReading? {
        var idle: ControlActionReading? = null
        for (surface in surfaces.values) {
            val reading = surface.stage.controlReading(name) ?: continue
            if (reading.active) return reading
            if (idle == null) idle = reading
        }
        return idle
    }

    fun view(id: Any?): GraphicsStage {
        val name = id as? String
        if (name.isNullOrEmpty()) {
            throw IllegalArgumentException("view requires a graphics control id.")
        }
        val surface = surfaces[name]
            ?: throw IllegalArgumentException(
                "No graphics control with id '$name'. Call api.graphics.view from onReady."
            )
        if (surface.failed) throw IllegalArgumentException("Graphics is unavailable.")
        surface.ensureScene()
        return surface.stage
    }

    internal fun scope(): Scriptable = scope

    internal fun report(message: String) {
        if (reported) return
        reported = true
        activity.runOnUiThread {
            if (activity.isFinishing || activity.isDestroyed) return@runOnUiThread
            android.app.AlertDialog.Builder(activity)
                .setTitle("Script")
                .setMessage(message)
                .setPositiveButton("OK", null)
                .show()
        }
    }

    internal fun beginInputFrame() {
        activity.beginInputFrame()
    }

    internal fun noteControlPress(name: String) {
        activity.noteControlPress(name)
    }

    internal fun reportScript(source: String, message: String) {
        Log.e("marino", message)
        if (!scriptReports.add(source)) return
        val held = reported
        reported = false
        report(message)
        reported = held
    }
}

class GraphicsStage internal constructor(
    private val api: GraphicsApi,
    private val surface: GraphicsSurface,
    controlId: String,
    scenePath: String?,
) {
    private val world = GraphicsWorld(controlId).also { it.clipResource = ::readResourceText }
    private val sceneBase = if (scenePath.isNullOrEmpty()) "app.scene" else scenePath
    private val behaviors = HashMap<String, Function>()
    private var frameHandler: Function? = null
    private var pointerHandler: Function? = null
    private var primed = false
    private var lastStepNanos = 0L

    fun sprite(description: Any?) {
        guard()
        val source = requireObject(description, "sprite")
        val spec = visualSpec("sprite", source)
        synchronized(surface.sceneLock) { world.place(spec) }
        surface.requestRender()
    }

    fun mesh(description: Any?) {
        guard()
        val source = requireObject(description, "mesh")
        val spec = visualSpec("mesh", source)
        synchronized(surface.sceneLock) { world.place(spec) }
        surface.requestRender()
    }

    fun camera(description: Any?) {
        guard()
        val source = requireObject(description, "camera")
        val fields = LinkedHashMap<String, Any?>()
        for (name in graphicsCameraKeys) {
            if (present(source, name)) fields[name] = scriptValue(source, name)
        }
        val next = synchronized(surface.sceneLock) {
            world.setCamera(fields)
            world.cameras().first()
        }
        lookAt(next.x, next.y, next.z, next.targetX, next.targetY, next.targetZ)
        surface.requestRender()
    }

    fun set(id: Any?, description: Any?) {
        guard()
        val name = id as? String
        if (name.isNullOrEmpty()) {
            throw IllegalArgumentException("set requires a graphics object id.")
        }
        if (!synchronized(surface.sceneLock) { world.exists(name) }) {
            throw IllegalArgumentException("No graphics object with id '$name'.")
        }
        val source = requireObject(description, "set")
        val fields = LinkedHashMap<String, Any?>()
        for (key in graphicsPoseKeys + graphicsSpriteKeys + graphicsMeshKeys) {
            if (present(source, key) && !fields.containsKey(key)) fields[key] = scriptValue(source, key)
        }
        if (present(source, "image")) {
            val image = jsString(fields["image"]) ?: throw IllegalArgumentException("image must be a string.")
            fields["image"] = if (image.isEmpty()) "" else SpriteImages.load(image)
        }
        if (present(source, "parent")) fields["parent"] = scriptValue(source, "parent")
        if (present(source, "keepWorld")) fields["keepWorld"] = scriptValue(source, "keepWorld")
        if (present(source, "tag")) fields["tag"] = scriptValue(source, "tag")
        if (present(source, "layer")) fields["layer"] = scriptValue(source, "layer")
        synchronized(surface.sceneLock) { world.setFields(name, fields) }
        preloadImages()
        surface.requestRender()
    }

    fun get(id: Any?): Scriptable {
        guard()
        val name = id as? String
        if (name.isNullOrEmpty()) {
            throw IllegalArgumentException("get requires a graphics object id.")
        }
        val visual = synchronized(surface.sceneLock) { world.visual(name) }
        return visualObject(visual)
    }

    fun node(id: Any?): Scriptable {
        guard()
        val name = id as? String
        if (name.isNullOrEmpty()) {
            throw IllegalArgumentException("node requires a graphics object id.")
        }
        val view = synchronized(surface.sceneLock) { world.nodeView(name) }
        return nodeObject(view)
    }

    fun instantiate(description: Any?): String {
        guard()
        val source = requireObject(description, "instantiate")
        val map = linkedMap(scriptableToKotlin(source))
        if (!map.containsKey("id") || map["id"] == "") {
            map["id"] = synchronized(surface.sceneLock) { world.uniqueId() }
        }
        val loaded = loadScene(mapOf("objects" to listOf(map)), sceneBase) { path -> readResourceText(path) }
        val created = loaded.placements[0].id
        val before = synchronized(surface.sceneLock) { world.orderSnapshot().toSet() }
        try {
            synchronized(surface.sceneLock) {
                world.place(loaded.placements[0])
                world.drain { invokeCall(it) }
            }
            preloadImages()
        } catch (error: RuntimeException) {
            synchronized(surface.sceneLock) { discardFresh(before) }
            refreshAnimation()
            throw error
        }
        surface.requestRender()
        refreshAnimation()
        return created
    }

    fun pool(path: Any?, count: Any?): String {
        guard()
        val number = (count as? Number)?.toDouble()
        if (number == null || !number.isFinite() || number != kotlin.math.floor(number) || number < 1 || number > 200) {
            throw IllegalArgumentException("count must be from 1 through 200.")
        }
        val componentPath = path as? String
        if (componentPath.isNullOrEmpty()) throw IllegalArgumentException("pool requires a component path.")
        val id = synchronized(surface.sceneLock) {
            val created = world.pool(componentPath, number.toInt()) { readResourceText(it) }
            world.drain { invokeCall(it) }
            created
        }
        preloadImages()
        refreshAnimation()
        surface.requestRender()
        return id
    }

    fun acquire(poolId: Any?, x: Any?, y: Any?, z: Any?): String {
        guard()
        val name = poolId as? String ?: throw IllegalArgumentException("acquire requires a pool id.")
        val id = synchronized(surface.sceneLock) {
            val created = world.acquire(name, (x as? Number)?.toDouble() ?: Double.NaN,
                (y as? Number)?.toDouble() ?: Double.NaN, (z as? Number)?.toDouble() ?: Double.NaN)
            world.drain { invokeCall(it) }
            created
        }
        preloadImages()
        refreshAnimation()
        surface.requestRender()
        return id
    }

    fun release(id: Any?) {
        guard()
        synchronized(surface.sceneLock) {
            if (id is String) world.release(id)
            world.drain { invokeCall(it) }
        }
        refreshAnimation()
        surface.requestRender()
    }

    fun emit(id: Any?, count: Any?) {
        guard()
        val name = id as? String
        if (name.isNullOrEmpty()) throw IllegalArgumentException("emit requires a graphics object id.")
        synchronized(surface.sceneLock) { world.emit(name, (count as? Number)?.toDouble() ?: Double.NaN) }
        preloadImages()
        refreshAnimation()
        surface.requestRender()
    }

    fun move2d(id: Any?, dx: Any?, dy: Any?): Scriptable {
        guard()
        val name = id as? String
        if (name.isNullOrEmpty()) throw IllegalArgumentException("move2d requires a graphics object id.")
        val moved = synchronized(surface.sceneLock) {
            world.move2d(name, (dx as? Number)?.toDouble() ?: Double.NaN, (dy as? Number)?.toDouble() ?: Double.NaN)
        }
        surface.requestRender()
        val result = newObject()
        put(result, "x", moved.x)
        put(result, "y", moved.y)
        put(result, "grounded", moved.grounded)
        return result
    }

    fun setComponentEnabled(id: Any?, index: Any?, enabled: Any?) {
        guard()
        val name = id as? String
        if (name.isNullOrEmpty()) {
            throw IllegalArgumentException("setComponentEnabled requires a graphics object id.")
        }
        val number = (index as? Number)?.toDouble()
        if (number == null || !number.isFinite() || number != kotlin.math.floor(number)) {
            throw IllegalArgumentException("setComponentEnabled requires a component index.")
        }
        if (enabled !is Boolean) {
            throw IllegalArgumentException("setComponentEnabled requires a boolean.")
        }
        synchronized(surface.sceneLock) { world.setComponentEnabled(name, number.toInt(), enabled) }
        surface.requestRender()
    }

    fun addComponent(id: Any?, component: Any?): Int {
        guard()
        val name = id as? String
        if (name.isNullOrEmpty()) {
            throw IllegalArgumentException("addComponent requires a graphics object id.")
        }
        if (component !is Scriptable || component is NativeArray) {
            throw IllegalArgumentException("A component must be an object.")
        }
        val converted = scriptableToKotlin(component) as? Map<*, *>
            ?: throw IllegalArgumentException("A component must be an object.")
        val map = LinkedHashMap<String, Any?>()
        for ((key, item) in converted) {
            if (key is String) map[key] = item
        }
        val index = synchronized(surface.sceneLock) {
            val stored = world.addComponent(name, map)
            world.drain { invokeCall(it) }
            stored
        }
        surface.requestRender()
        refreshAnimation()
        return index
    }

    fun removeComponent(id: Any?, index: Any?) {
        guard()
        val name = id as? String
        if (name.isNullOrEmpty()) {
            throw IllegalArgumentException("removeComponent requires a graphics object id.")
        }
        val number = (index as? Number)?.toDouble()
        if (number == null || !number.isFinite() || number != kotlin.math.floor(number)) {
            throw IllegalArgumentException("removeComponent requires a component index.")
        }
        synchronized(surface.sceneLock) {
            world.removeComponent(name, number.toInt())
            world.drain { invokeCall(it) }
        }
        surface.requestRender()
        refreshAnimation()
    }

    fun components(id: Any?, type: Any?): Scriptable {
        guard()
        val name = id as? String
        if (name.isNullOrEmpty()) {
            throw IllegalArgumentException("components requires a graphics object id.")
        }
        if (type !is String) throw IllegalArgumentException("components requires a string.")
        val found = synchronized(surface.sceneLock) { world.components(name, type) }
        val values = arrayOfNulls<Any>(found.size)
        found.forEachIndexed { position, item ->
            val obj = componentObject(item.component)
            put(obj, "index", item.index.toDouble())
            values[position] = obj
        }
        return NativeArray(values)
    }

    fun field(id: Any?, index: Any?, name: Any?): Any? {
        guard()
        val objectId = id as? String
        if (objectId.isNullOrEmpty()) throw IllegalArgumentException("field requires a graphics object id.")
        val number = (index as? Number)?.toDouble()
        if (number == null || !number.isFinite() || number != kotlin.math.floor(number)) {
            throw IllegalArgumentException("field requires a component index.")
        }
        val fieldName = name as? String ?: ""
        val value = synchronized(surface.sceneLock) { world.field(objectId, number.toInt(), fieldName) }
        return valueToScript(value)
    }

    fun setField(id: Any?, index: Any?, name: Any?, value: Any?) {
        guard()
        val objectId = id as? String
        if (objectId.isNullOrEmpty()) throw IllegalArgumentException("setField requires a graphics object id.")
        val number = (index as? Number)?.toDouble()
        if (number == null || !number.isFinite() || number != kotlin.math.floor(number)) {
            throw IllegalArgumentException("setField requires a component index.")
        }
        val fieldName = name as? String ?: ""
        synchronized(surface.sceneLock) {
            world.setField(objectId, number.toInt(), fieldName, scriptableToKotlin(value))
        }
    }

    fun setParameter(id: Any?, index: Any?, name: Any?, value: Any?) {
        guard()
        val objectId = motionId(id, "setParameter")
        val component = motionIndex(index, "setParameter")
        val parameter = name as? String ?: ""
        val kotlin = scriptableToKotlin(value)
        synchronized(surface.sceneLock) {
            world.setParameter(objectId, component, parameter, kotlin is Boolean, kotlin == true,
                (kotlin as? Number)?.toDouble() ?: Double.NaN)
        }
    }

    fun setTrigger(id: Any?, index: Any?, name: Any?) {
        guard()
        synchronized(surface.sceneLock) {
            world.setTrigger(motionId(id, "setTrigger"), motionIndex(index, "setTrigger"), name as? String ?: "")
        }
    }

    fun animator(id: Any?): Map<String, Any?> {
        guard()
        val objectId = motionId(id, "animator")
        val found = synchronized(surface.sceneLock) { world.components(objectId, "animator") }
        val item = found.firstOrNull() ?: throw IllegalArgumentException("Graphics object '$objectId' has no animator.")
        return linkedMapOf("state" to item.component.animStateName, "time" to item.component.animTime)
    }

    private fun motionId(id: Any?, label: String): String {
        val objectId = id as? String
        if (objectId.isNullOrEmpty()) throw IllegalArgumentException("$label requires a graphics object id.")
        return objectId
    }

    private fun motionIndex(index: Any?, label: String): Int {
        val number = (index as? Number)?.toDouble()
        if (number == null || !number.isFinite() || number != kotlin.math.floor(number)) {
            throw IllegalArgumentException("$label requires a component index.")
        }
        return number.toInt()
    }

    fun setPause(paused: Any?) {
        guard()
        if (paused !is Boolean) throw IllegalArgumentException("setPause requires a boolean.")
        synchronized(surface.sceneLock) { world.setPause(paused) }
        if (paused) {
            primed = false
            surface.setAnimating(false)
        } else {
            refreshAnimation()
        }
    }

    fun setTimeScale(scale: Any?) {
        guard()
        synchronized(surface.sceneLock) { world.setTimeScale(scale) }
    }

    fun setFixedStep(seconds: Any?) {
        guard()
        synchronized(surface.sceneLock) { world.setFixedStep(seconds) }
    }

    fun alpha(): Double {
        guard()
        return synchronized(surface.sceneLock) { world.alpha() }
    }

    fun time(): Double {
        guard()
        return synchronized(surface.sceneLock) { world.timeValue() }
    }

    fun find(id: Any?): String {
        guard()
        return synchronized(surface.sceneLock) { world.find(scriptableToKotlin(id)) }
    }

    fun findTag(tag: Any?): Scriptable {
        guard()
        val found = synchronized(surface.sceneLock) { world.findTag(scriptableToKotlin(tag)) }
        return stringArray(found)
    }

    fun findLayer(layer: Any?): Scriptable {
        guard()
        val found = synchronized(surface.sceneLock) { world.findLayer(scriptableToKotlin(layer)) }
        return stringArray(found)
    }

    fun broadcast(name: Any?, extra: Any?) {
        guard()
        val broadcastName = scriptableToKotlin(name)
        val payload = scriptableToKotlin(extra)
        synchronized(surface.sceneLock) {
            world.broadcast(broadcastName, payload)
            world.drain { invokeCall(it) }
        }
        preloadImages()
        refreshAnimation()
        surface.requestRender()
    }

    fun after(seconds: Any?, source: Any?): Int {
        guard()
        val id = synchronized(surface.sceneLock) {
            world.after(scriptableToKotlin(seconds), scriptableToKotlin(source))
        }
        refreshAnimation()
        return id
    }

    fun every(seconds: Any?, source: Any?): Int {
        guard()
        val id = synchronized(surface.sceneLock) {
            world.every(scriptableToKotlin(seconds), scriptableToKotlin(source))
        }
        refreshAnimation()
        return id
    }

    fun cancel(id: Any?) {
        guard()
        synchronized(surface.sceneLock) { world.cancel(scriptableToKotlin(id)) }
        refreshAnimation()
    }

    fun load(path: Any?) {
        guard()
        replaceScene(path, true)
    }

    fun loadAdditive(path: Any?) {
        guard()
        replaceScene(path, false)
    }

    fun unload(path: Any?) {
        guard()
        val scenePath = scriptableToKotlin(path) as? String ?: ""
        synchronized(surface.sceneLock) {
            world.unload(scenePath)
            world.drain { invokeCall(it) }
        }
        preloadImages()
        refreshAnimation()
        surface.requestRender()
    }

    private fun replaceScene(path: Any?, replacing: Boolean) {
        val scenePath = scriptableToKotlin(path) as? String
        if (scenePath.isNullOrEmpty()) {
            throw IllegalArgumentException(
                if (replacing) "load requires a scene path." else "loadAdditive requires a scene path."
            )
        }
        val rejected = EmbeddedResources.sceneListError(scenePath)
        if (rejected != null) throw IllegalArgumentException(rejected)
        val document = parseGraphicsDocument(readResourceText(scenePath), "Scene", scenePath)
        val loaded = loadScene(document, scenePath) { resourcePath -> readResourceText(resourcePath) }
        synchronized(surface.sceneLock) {
            if (replacing) world.loadScene(loaded, scenePath) { invokeCall(it) }
            else {
                world.addScene(loaded, scenePath)
                world.drain { invokeCall(it) }
            }
        }
        preloadImages()
        refreshAnimation()
        surface.requestRender()
    }

    fun remove(id: Any?) {
        guard()
        val name = if (id is String) id else Context.toString(id)
        if (id !is String || name.isEmpty()) {
            throw IllegalArgumentException("No graphics object with id '$name'.")
        }
        synchronized(surface.sceneLock) {
            world.remove(name)
            world.drain { invokeCall(it) }
        }
        surface.requestRender()
        refreshAnimation()
    }

    fun onFrame(handler: Any?) {
        guard()
        if (handler == null || handler is Undefined) {
            frameHandler = null
        } else {
            frameHandler = handler as? Function
                ?: throw IllegalArgumentException("onFrame requires a function.")
        }
        refreshAnimation()
    }

    fun onPointer(handler: Any?) {
        guard()
        if (handler == null || handler is Undefined) {
            pointerHandler = null
            return
        }
        pointerHandler = handler as? Function
            ?: throw IllegalArgumentException("onPointer requires a function.")
    }

    internal fun adopt(loaded: LoadedScene) {
        val before = synchronized(surface.sceneLock) { world.orderSnapshot().toSet() }
        try {
            synchronized(surface.sceneLock) {
                for (placement in loaded.placements) world.place(placement)
                world.drain { invokeCall(it) }
                if (loaded.camera != null) world.setCamera(loaded.camera)
            }
            preloadImages()
            refreshAnimation()
            surface.requestRender()
        } catch (error: RuntimeException) {
            synchronized(surface.sceneLock) { discardFresh(before) }
            refreshAnimation()
            throw error
        }
    }

    internal fun deliverFrame(time: Double, width: Int, height: Int, nanos: Long) {
        stepWorld(nanos)
        val handler = frameHandler
        val paused = synchronized(surface.sceneLock) { world.isPaused() }
        if (handler != null && !paused) {
            val context = enterJavaScript()
            try {
                val frame = context.newObject(api.scope())
                frame.put("time", frame, time)
                frame.put("width", frame, width)
                frame.put("height", frame, height)
                handler.call(context, api.scope(), api.scope(), arrayOf(frame))
            } catch (exception: RhinoException) {
                frameHandler = null
                api.report(exception.message ?: "Script error")
            } finally {
                Context.exit()
            }
        }
        refreshAnimation()
    }

    internal fun deliverPointer(type: String, x: Float, y: Float, pointerId: Int) {
        val (consumed, pressed) = synchronized(surface.sceneLock) {
            val consumed = world.offerPointer(type, x.toDouble(), y.toDouble(), pointerId)
            consumed to if (consumed && type == "down") world.pointerButtonAction(pointerId) else null
        }
        if (pressed != null) api.noteControlPress(pressed)
        surface.requestRender()
        if (consumed) return
        val handler = pointerHandler ?: return
        val context = enterJavaScript()
        try {
            val event = context.newObject(api.scope())
            event.put("type", event, type)
            event.put("x", event, x.toDouble())
            event.put("y", event, y.toDouble())
            event.put("pointerId", event, pointerId)
            handler.call(context, api.scope(), api.scope(), arrayOf(event))
        } catch (exception: RhinoException) {
            pointerHandler = null
            api.report(exception.message ?: "Script error")
        } finally {
            Context.exit()
        }
    }

    internal fun controlReading(name: String): ControlActionReading? = synchronized(surface.sceneLock) {
        world.actionReading(name)?.let { ControlActionReading(it.button, it.active, it.x, it.y, it.value) }
    }

    internal fun snapshot(): Array<DrawNode> = synchronized(surface.sceneLock) {
        val visuals = world.visuals()
        Array(visuals.size) { index ->
            val visual = visuals[index]
            val raw = if (visual.kind == "sprite") visual.image else ""
            val hash = raw.indexOf('#')
            val file = if (hash < 0) raw else raw.substring(0, hash)
            val uv = if (raw.isEmpty()) SpriteSheets.full() else SpriteSheets.window(raw)
            val image = if (file.isEmpty()) {
                ""
            } else {
                try {
                    EmbeddedResources.normalize(file)
                } catch (error: IllegalArgumentException) {
                    ""
                }
            }
            DrawNode(
                visual.kind == "mesh",
                visual.x.toFloat(), visual.y.toFloat(), visual.z.toFloat(),
                visual.width.toFloat(), visual.height.toFloat(), visual.depth.toFloat(),
                visual.rotation.toFloat(), visual.rotationX.toFloat(), visual.rotationY.toFloat(),
                visual.rotationZ.toFloat(), visual.anchorX.toFloat(), visual.anchorY.toFloat(),
                visual.circle, colorFloats(visual.color), image,
                uv.u0, uv.v0, uv.u1, uv.v1, visual.space,
            )
        }
    }

    internal fun cameraSnapshot(): FloatArray = synchronized(surface.sceneLock) {
        val camera = world.cameras().firstOrNull()
        if (camera == null) {
            floatArrayOf(0f, 1.2f, 3.4f, 0f, 0f, 0f, 45f, 0f, 5f)
        } else {
            floatArrayOf(
                camera.x.toFloat(), camera.y.toFloat(), camera.z.toFloat(),
                camera.targetX.toFloat(), camera.targetY.toFloat(), camera.targetZ.toFloat(),
                camera.fov.toFloat(),
                if (camera.projection == "orthographic") 1f else 0f, camera.size.toFloat(),
            )
        }
    }

    private fun stepWorld(nanos: Long) {
        api.beginInputFrame()
        synchronized(surface.sceneLock) {
            if (world.isPaused()) return
            val dt = if (!primed) 0.0 else (nanos - lastStepNanos) / 1_000_000_000.0
            primed = true
            lastStepNanos = nanos
            world.beginFrame(if (dt < 0.0) 0.0 else dt)
            world.drain { invokeCall(it) }
            world.stepFixed { invokeCall(it) }
            world.queuePhase("update")
            world.drain { invokeCall(it) }
            world.sampleAnimation()
            world.drain { invokeCall(it) }
            world.queuePhase("lateUpdate")
            world.drain { invokeCall(it) }
            world.stepTimers { invokeCall(it) }
        }
    }

    private fun refreshAnimation() {
        val run = synchronized(surface.sceneLock) {
            !world.isPaused() && (frameHandler != null || world.hasMotion())
        }
        if (!run) primed = false
        surface.setAnimating(run)
    }

    private fun preloadImages() {
        val paths = synchronized(surface.sceneLock) {
            world.visuals().mapNotNull { visual ->
                if (visual.kind == "sprite" && visual.image.isNotEmpty()) visual.image else null
            }
        }
        for (path in paths) SpriteImages.load(path)
    }

    private fun discardFresh(before: Set<String>) {
        for (id in world.orderSnapshot()) {
            if (!before.contains(id)) world.discard(id)
        }
    }

    private fun invokeCall(call: ScriptCall) {
        if (call.source.isEmpty()) return
        val cached = behaviors[call.source]
        val handler = if (cached != null) {
            cached
        } else {
            val compiled = try {
                compileAction(call.source)
            } catch (exception: RuntimeException) {
                api.reportScript(call.source, "JavaScript action failed (${callLabel(call)}): ${exception.message ?: "Script error"}")
                return
            }
            behaviors[call.source] = compiled
            compiled
        }
        val context = enterJavaScript()
        try {
            handler.call(context, api.scope(), api.scope(), arrayOf(eventObject(context, call)))
        } catch (exception: RhinoException) {
            api.reportScript(call.source, "JavaScript action failed (${callLabel(call)}): ${exception.message ?: "Script error"}")
        } finally {
            Context.exit()
        }
    }

    private fun callLabel(call: ScriptCall): String {
        if (call.timerId != 0) return "timer ${call.timerId}"
        return call.targetId
    }

    private fun compileAction(source: String): Function {
        val context = enterJavaScript()
        try {
            val wrapper = "(function(event) {\n$source\n})"
            return context.evaluateString(api.scope(), wrapper, "<action>", 1, null) as? Function
                ?: throw IllegalArgumentException("Action script is not valid JavaScript.")
        } finally {
            Context.exit()
        }
    }

    private fun eventObject(context: Context, call: ScriptCall): Scriptable {
        val event = context.newObject(api.scope())
        ScriptableObject.putProperty(event, "type", call.type)
        ScriptableObject.putProperty(event, "targetId", call.targetId)
        ScriptableObject.putProperty(event, "view", call.view)
        ScriptableObject.putProperty(event, "time", call.time)
        ScriptableObject.putProperty(event, "dt", call.dt)
        ScriptableObject.putProperty(event, "text", call.text)
        ScriptableObject.putProperty(event, "value", call.value)
        ScriptableObject.putProperty(event, "checked", call.checked)
        ScriptableObject.putProperty(event, "from", call.from)
        ScriptableObject.putProperty(event, "index", call.index)
        ScriptableObject.putProperty(event, "place", call.place)
        ScriptableObject.putProperty(event, "fields", fieldsObject(call.fields))
        return event
    }

    private fun fieldsObject(fields: Map<String, Any?>): Scriptable {
        val result = newObject()
        for ((key, value) in fields) put(result, key, valueToScript(value))
        return result
    }

    private fun valueToScript(value: Any?): Any? = when (value) {
        is List<*> -> NativeArray(value.map { valueToScript(it) }.toTypedArray())
        else -> value
    }

    private fun visualSpec(kind: String, source: Scriptable): Placement {
        val id = requireId(source)
        val fields = LinkedHashMap<String, Any?>()
        fields["type"] = kind
        val names = if (kind == "sprite") graphicsSpriteKeys else graphicsMeshKeys
        for (name in names) {
            if (name == "enabled" || !present(source, name)) continue
            fields[name] = scriptValue(source, name)
        }
        if (fields.containsKey("image")) {
            val image = jsString(fields["image"]) ?: throw IllegalArgumentException("image must be a string.")
            fields["image"] = if (image.isEmpty()) "" else SpriteImages.load(image)
        }
        val poseFields = LinkedHashMap<String, Any?>()
        for (name in graphicsPoseKeys) {
            if (present(source, name)) poseFields[name] = scriptValue(source, name)
        }
        var parent = ""
        if (present(source, "parent")) {
            parent = jsString(ScriptableObject.getProperty(source, "parent"))
                ?: throw IllegalArgumentException("parent must be a string.")
        }
        val enabled = if (present(source, "enabled")) {
            scriptValue(source, "enabled") as? Boolean
                ?: throw IllegalArgumentException("enabled must be a boolean.")
        } else {
            true
        }
        val tag = if (present(source, "tag")) {
            scriptValue(source, "tag") as? String
                ?: throw IllegalArgumentException("tag must be a string.")
        } else {
            ""
        }
        val layer = if (present(source, "layer")) {
            val number = scriptValue(source, "layer") as? Number
            val value = number?.toDouble()
            if (value == null || !value.isFinite() || value != kotlin.math.floor(value) || value < 0.0 || value > 31.0) {
                throw IllegalArgumentException("layer must be an integer from 0 through 31.")
            }
            value.toInt()
        } else {
            0
        }
        return Placement(
            id, parent, poseFromFields(poseFields), listOf(compileComponent(fields)), emptyList(),
            enabled, tag, layer,
        )
    }

    private fun guard() {
        if (surface.failed) throw IllegalArgumentException("Graphics is unavailable.")
    }

    private fun requireObject(value: Any?, name: String): Scriptable {
        if (value !is Scriptable || value is NativeArray) {
            throw IllegalArgumentException("$name requires an object.")
        }
        return value
    }

    private fun requireId(source: Scriptable): String {
        if (!ScriptableObject.hasProperty(source, "id")) {
            throw IllegalArgumentException("A graphics object requires a non-empty id.")
        }
        val id = jsString(ScriptableObject.getProperty(source, "id"))
        if (id.isNullOrEmpty()) {
            throw IllegalArgumentException("A graphics object requires a non-empty id.")
        }
        return id
    }

    private fun present(source: Scriptable, name: String): Boolean {
        if (!ScriptableObject.hasProperty(source, name)) return false
        val value = ScriptableObject.getProperty(source, name)
        return value != Scriptable.NOT_FOUND && value !is Undefined
    }

    private fun scriptValue(source: Scriptable, name: String): Any? =
        scriptableToKotlin(ScriptableObject.getProperty(source, name))

    private fun visualObject(visual: Visual): Scriptable {
        val result = newObject()
        put(result, "kind", visual.kind)
        put(result, "x", visual.x)
        put(result, "y", visual.y)
        put(result, "z", visual.z)
        put(result, "width", visual.width)
        put(result, "height", visual.height)
        put(result, "color", visual.color)
        if (visual.kind == "mesh") {
            put(result, "shape", visual.shape)
            put(result, "depth", visual.depth)
            put(result, "rotationX", visual.rotationX)
            put(result, "rotationY", visual.rotationY)
            put(result, "rotationZ", visual.rotationZ)
        } else {
            put(result, "rotation", visual.rotation)
            put(result, "anchorX", visual.anchorX)
            put(result, "anchorY", visual.anchorY)
            put(result, "circle", visual.circle)
            put(result, "image", visual.image)
        }
        return result
    }

    private fun nodeObject(view: NodeView): Scriptable {
        val result = newObject()
        put(result, "id", view.id)
        put(result, "parent", view.parent)
        put(result, "children", stringArray(view.children))
        put(result, "x", view.pose.x)
        put(result, "y", view.pose.y)
        put(result, "z", view.pose.z)
        put(result, "rotation", view.pose.rotation)
        put(result, "rotationX", view.pose.rotationX)
        put(result, "rotationY", view.pose.rotationY)
        put(result, "rotationZ", view.pose.rotationZ)
        put(result, "scaleX", view.pose.scaleX)
        put(result, "scaleY", view.pose.scaleY)
        put(result, "scaleZ", view.pose.scaleZ)
        put(result, "worldX", view.world.x)
        put(result, "worldY", view.world.y)
        put(result, "worldZ", view.world.z)
        put(result, "worldRotation", view.world.rotation)
        put(result, "worldRotationX", view.world.rotationX)
        put(result, "worldRotationY", view.world.rotationY)
        put(result, "worldRotationZ", view.world.rotationZ)
        put(result, "worldScaleX", view.world.scaleX)
        put(result, "worldScaleY", view.world.scaleY)
        put(result, "worldScaleZ", view.world.scaleZ)
        put(result, "enabled", view.enabled)
        put(result, "active", view.active)
        put(result, "tag", view.tag)
        put(result, "layer", view.layer)
        put(result, "scene", view.scene)
        val components = arrayOfNulls<Any>(view.components.size)
        view.components.forEachIndexed { index, component -> components[index] = componentObject(component) }
        put(result, "components", NativeArray(components))
        return result
    }

    private fun componentObject(component: WorldComponent): Scriptable {
        val result = newObject()
        put(result, "type", component.type)
        when (component.type) {
            "sprite" -> {
                put(result, "width", component.width)
                put(result, "height", component.height)
                put(result, "anchorX", component.anchorX)
                put(result, "anchorY", component.anchorY)
                put(result, "circle", component.circle)
                put(result, "color", component.color)
                put(result, "image", component.image)
            }
            "mesh" -> {
                put(result, "shape", component.shape)
                put(result, "width", component.width)
                put(result, "height", component.height)
                put(result, "depth", component.depth)
                put(result, "color", component.color)
            }
            "camera" -> {
                put(result, "targetX", component.targetX)
                put(result, "targetY", component.targetY)
                put(result, "targetZ", component.targetZ)
                put(result, "fov", component.fov)
            }
            "body2d" -> {
                put(result, "motion", component.physicsMotion)
                put(result, "mass", component.physicsMass)
                put(result, "gravityScale", component.physicsGravityScale)
                put(result, "freezeRotation", component.physicsFreezeRotation)
            }
            "box2d" -> {
                if (!component.physicsWidth.isNaN()) put(result, "width", component.physicsWidth)
                if (!component.physicsHeight.isNaN()) put(result, "height", component.physicsHeight)
                put(result, "trigger", component.physicsTrigger)
            }
            "circle2d" -> {
                if (!component.physicsRadius.isNaN()) put(result, "radius", component.physicsRadius)
                put(result, "trigger", component.physicsTrigger)
            }
            "character2d" -> {
                put(result, "radius", component.physicsRadius)
                put(result, "height", component.physicsHeight)
                put(result, "step", component.physicsStep)
                put(result, "slope", component.physicsSlope)
            }
            "particles" -> {
                put(result, "image", component.image)
                put(result, "frame", component.frame)
                put(result, "rate", component.particleRate)
                put(result, "life", component.particleLife)
                put(result, "speed", component.particleSpeed)
                put(result, "angle", component.particleAngle)
                put(result, "spread", component.particleSpread)
                put(result, "size", component.particleSize)
                put(result, "sizeEnd", component.particleSizeEnd)
                put(result, "color", component.color)
                put(result, "colorEnd", component.particleColorEnd)
                put(result, "max", component.particleMax)
                put(result, "space", component.spaceName)
                put(result, "sortingLayer", component.sortingLayer)
                put(result, "order", component.order)
            }
            "script" -> {
                if (component.awake != null) put(result, "awake", component.awake)
                if (component.start != null) put(result, "start", component.start)
                if (component.update != null) put(result, "update", component.update)
                if (component.fixedUpdate != null) put(result, "fixedUpdate", component.fixedUpdate)
                if (component.lateUpdate != null) put(result, "lateUpdate", component.lateUpdate)
                if (component.onEnable != null) put(result, "onEnable", component.onEnable)
                if (component.onDisable != null) put(result, "onDisable", component.onDisable)
                if (component.onDestroy != null) put(result, "onDestroy", component.onDestroy)
                for ((actionName, action) in component.actions) put(result, actionName, action)
                put(result, "order", component.order)
                if (component.fields.isNotEmpty()) put(result, "fields", fieldsObject(component.fields))
            }
        }
        put(result, "enabled", component.enabled)
        return result
    }

    private fun newObject(): NativeObject {
        val result = NativeObject()
        result.parentScope = api.scope()
        return result
    }

    private fun put(result: Scriptable, key: String, value: Any?) {
        ScriptableObject.putProperty(result, key, value)
    }

    private fun stringArray(values: List<String>): NativeArray {
        val items = arrayOfNulls<Any>(values.size)
        values.forEachIndexed { index, value -> items[index] = value }
        return NativeArray(items)
    }

    private fun scriptableToKotlin(value: Any?): Any? {
        if (value == null || value is Undefined || value === Scriptable.NOT_FOUND) return null
        if (value is Boolean) return value
        if (value is Number) return value.toDouble()
        val text = jsString(value)
        if (text != null) {
            val typeName = value.javaClass.name
            if (value is String ||
                typeName == "org.mozilla.javascript.NativeString" ||
                typeName == "org.mozilla.javascript.ConsString"
            ) {
                return text
            }
        }
        if (value is NativeArray) {
            val list = ArrayList<Any?>()
            val length = value.getLength().toInt()
            for (index in 0 until length) {
                val item = value.get(index, value)
                list.add(scriptableToKotlin(item))
            }
            return list
        }
        if (value is Scriptable && value !is Function) {
            val map = LinkedHashMap<String, Any?>()
            for (id in value.getIds()) {
                val key = id as? String ?: continue
                val prop = value.get(key, value)
                if (prop === Scriptable.NOT_FOUND || prop is Undefined) continue
                map[key] = scriptableToKotlin(prop)
            }
            return map
        }
        return value
    }

    private fun linkedMap(value: Any?): LinkedHashMap<String, Any?> {
        val source = value as? Map<*, *> ?: throw IllegalArgumentException("instantiate requires an object.")
        val map = LinkedHashMap<String, Any?>()
        for ((key, item) in source) {
            if (key is String) map[key] = item
        }
        return map
    }
}

private fun colorFloats(text: String): FloatArray {
    val hex = text.removePrefix("#")
    val red = hex.substring(0, 2).toInt(16) / 255f
    val green = hex.substring(2, 4).toInt(16) / 255f
    val blue = hex.substring(4, 6).toInt(16) / 255f
    val alpha = if (hex.length >= 8) hex.substring(6, 8).toInt(16) / 255f else 1f
    return floatArrayOf(red, green, blue, alpha)
}

private fun readResourceText(path: String): String = try {
    EmbeddedResources.readText(path)
} catch (error: FileNotFoundException) {
    throw IllegalArgumentException(error.message)
}

private object SceneFiles {
    fun apply(stage: GraphicsStage, scenePath: String) {
        val document = parseGraphicsDocument(readResourceText(scenePath), "Scene", scenePath)
        val loaded = loadScene(document, scenePath) { path -> readResourceText(path) }
        stage.adopt(loaded)
    }
}

internal class GraphicsSurface(
    private val activity: MainActivity,
    private val api: GraphicsApi,
    controlId: String,
    background: Int,
    private val scenePath: String?
) : TextureView(activity), TextureView.SurfaceTextureListener, GraphicsPointerTarget {
    val sceneLock = Any()
    val stage = GraphicsStage(api, this, controlId, scenePath)
    private var sceneLoaded = scenePath.isNullOrEmpty()

    fun ensureScene() {
        if (sceneLoaded) return
        val path = scenePath ?: return
        SceneFiles.apply(stage, path)
        sceneLoaded = true
    }
    @Volatile var failed = false
        private set

    private val gate = Object()
    private val clear = floatArrayOf(
        Color.red(background) / 255f,
        Color.green(background) / 255f,
        Color.blue(background) / 255f,
        1f
    )
    private var running = true
    private var destroyed = false
    private var renderRequested = false
    private var animating = false
    private var inFrame = false
    private var textureSurface: SurfaceTexture? = null
    private var releaseLatch: CountDownLatch? = null
    private var display: EGLDisplay = EGL14.EGL_NO_DISPLAY
    private var eglContext: EGLContext = EGL14.EGL_NO_CONTEXT
    private var eglSurface: EGLSurface = EGL14.EGL_NO_SURFACE
    private var windowSurface: Surface? = null
    private var spriteProgram = 0
    private var meshProgram = 0
    private var quadBuffer = 0
    private var boxBuffer = 0
    private var quadVao = 0
    private var boxVao = 0
    private var whiteTexture = 0
    private val spriteTextures = HashMap<String, Int>()
    private var startNanos = 0L
    private val thread = Thread(this::renderLoop, "marino-graphics")
    private val frameCallback = Choreographer.FrameCallback { nanos -> onFrame(nanos) }

    init {
        isOpaque = true
        isClickable = true
        surfaceTextureListener = this
        thread.start()
    }

    fun close() {
        animating = false
        synchronized(gate) {
            running = false
            gate.notifyAll()
        }
        thread.join(2000)
    }

    fun requestRender() {
        synchronized(gate) {
            renderRequested = true
            gate.notifyAll()
        }
    }

    fun setAnimating(value: Boolean) {
        val was = animating
        animating = value
        if (value && !was && !inFrame) {
            Choreographer.getInstance().postFrameCallback(frameCallback)
        }
    }

    override fun onSurfaceTextureAvailable(surface: SurfaceTexture, width: Int, height: Int) {
        surface.setDefaultBufferSize(width.coerceAtLeast(1), height.coerceAtLeast(1))
        synchronized(gate) {
            textureSurface = surface
            gate.notifyAll()
        }
        requestRender()
    }

    override fun onSurfaceTextureSizeChanged(surface: SurfaceTexture, width: Int, height: Int) {
        surface.setDefaultBufferSize(width.coerceAtLeast(1), height.coerceAtLeast(1))
        requestRender()
    }

    override fun onSurfaceTextureDestroyed(surface: SurfaceTexture): Boolean {
        val latch = CountDownLatch(1)
        synchronized(gate) {
            destroyed = true
            textureSurface = null
            releaseLatch = latch
            gate.notifyAll()
        }
        latch.await(2, TimeUnit.SECONDS)
        return true
    }

    override fun onSurfaceTextureUpdated(surface: SurfaceTexture) = Unit

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_DOWN) {
            parent?.requestDisallowInterceptTouchEvent(true)
        }
        if (failed) return true
        val density = resources.displayMetrics.density.coerceAtLeast(0.01f)
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                val index = event.actionIndex
                stage.deliverPointer(
                    "down", event.getX(index) / density, event.getY(index) / density,
                    event.getPointerId(index)
                )
            }
            MotionEvent.ACTION_MOVE -> {
                for (index in 0 until event.pointerCount) {
                    stage.deliverPointer(
                        "move", event.getX(index) / density, event.getY(index) / density,
                        event.getPointerId(index)
                    )
                }
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> {
                val index = event.actionIndex
                stage.deliverPointer(
                    "up", event.getX(index) / density, event.getY(index) / density,
                    event.getPointerId(index)
                )
            }
            MotionEvent.ACTION_CANCEL -> {
                for (index in 0 until event.pointerCount) {
                    stage.deliverPointer(
                        "cancel", event.getX(index) / density, event.getY(index) / density,
                        event.getPointerId(index)
                    )
                }
            }
        }
        return true
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        if (w > 0 && h > 0) surfaceTexture?.setDefaultBufferSize(w, h)
    }

    private fun onFrame(nanos: Long) {
        if (!running || failed) return
        if (startNanos == 0L) startNanos = nanos
        val density = resources.displayMetrics.density.coerceAtLeast(0.01f)
        val layoutWidth = (width / density).roundToInt()
        val layoutHeight = (height / density).roundToInt()
        inFrame = true
        try {
            if (layoutWidth >= 1 && layoutHeight >= 1) {
                activity.prepareInputFrame(nanos)
                try {
                    stage.deliverFrame(
                        (nanos - startNanos) / 1_000_000_000.0,
                        layoutWidth,
                        layoutHeight,
                        nanos,
                    )
                } catch (error: RuntimeException) {
                    setAnimating(false)
                    api.report(error.message ?: "Script error")
                }
            }
        } finally {
            inFrame = false
            requestRender()
            if (animating && running && !failed) {
                Choreographer.getInstance().postFrameCallback(frameCallback)
            }
        }
    }

    private fun renderLoop() {
        try {
            while (true) {
                val texture = synchronized(gate) {
                    while (running && !destroyed && (textureSurface == null || !renderRequested)) {
                        gate.wait()
                    }
                    renderRequested = false
                    if (!running || destroyed) null else textureSurface
                }
                if (texture == null) break
                if (eglSurface == EGL14.EGL_NO_SURFACE && !initEgl(texture)) {
                    markFailed()
                    break
                }
                draw()
                EGL14.eglSwapBuffers(display, eglSurface)
            }
        } catch (exception: Exception) {
            Log.e("marino", "Graphics render failed", exception)
            markFailed()
        } finally {
            releaseEgl()
            releaseLatch?.countDown()
        }
    }

    private fun markFailed() {
        if (failed) return
        failed = true
        activity.runOnUiThread { api.report("Graphics is unavailable.") }
    }

    private fun initEgl(texture: SurfaceTexture): Boolean {
        display = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY)
        if (display == EGL14.EGL_NO_DISPLAY) return false
        val version = IntArray(2)
        if (!EGL14.eglInitialize(display, version, 0, version, 1)) return false
        val attribs = intArrayOf(
            EGL14.EGL_RENDERABLE_TYPE, 0x40,
            EGL14.EGL_RED_SIZE, 8,
            EGL14.EGL_GREEN_SIZE, 8,
            EGL14.EGL_BLUE_SIZE, 8,
            EGL14.EGL_ALPHA_SIZE, 8,
            EGL14.EGL_DEPTH_SIZE, 24,
            EGL14.EGL_NONE
        )
        val configs = arrayOfNulls<EGLConfig>(1)
        val count = IntArray(1)
        if (!EGL14.eglChooseConfig(display, attribs, 0, configs, 0, 1, count, 0) || count[0] == 0) {
            return false
        }
        val chosen = configs[0] ?: return false
        val contextAttribs = intArrayOf(EGL14.EGL_CONTEXT_CLIENT_VERSION, 3, EGL14.EGL_NONE)
        eglContext = EGL14.eglCreateContext(display, chosen, EGL14.EGL_NO_CONTEXT, contextAttribs, 0)
        if (eglContext == EGL14.EGL_NO_CONTEXT) return false
        val window = Surface(texture)
        windowSurface = window
        val surfaceAttribs = intArrayOf(EGL14.EGL_NONE)
        eglSurface = EGL14.eglCreateWindowSurface(display, chosen, window, surfaceAttribs, 0)
        if (eglSurface == EGL14.EGL_NO_SURFACE) return false
        if (!EGL14.eglMakeCurrent(display, eglSurface, eglSurface, eglContext)) return false
        return prepareGl()
    }

    private fun prepareGl(): Boolean {
        spriteProgram = program(SPRITE_VS, SPRITE_FS)
        meshProgram = program(MESH_VS, MESH_FS)
        if (spriteProgram == 0 || meshProgram == 0) return false
        val buffers = IntArray(2)
        val arrays = IntArray(2)
        GLES30.glGenBuffers(2, buffers, 0)
        GLES30.glGenVertexArrays(2, arrays, 0)
        quadBuffer = buffers[0]
        boxBuffer = buffers[1]
        quadVao = arrays[0]
        boxVao = arrays[1]
        upload(quadVao, quadBuffer, quad(), 2, 0)
        upload(boxVao, boxBuffer, box(), 3, 12)
        val white = ByteBuffer.allocateDirect(4).order(ByteOrder.nativeOrder())
        white.put(byteArrayOf(255.toByte(), 255.toByte(), 255.toByte(), 255.toByte()))
        white.flip()
        whiteTexture = uploadTexture(1, 1, white, nearest = false, repeat = false)
        return whiteTexture != 0
    }

    private fun uploadTexture(width: Int, height: Int, rgba: ByteBuffer, nearest: Boolean, repeat: Boolean): Int {
        val ids = IntArray(1)
        GLES30.glGenTextures(1, ids, 0)
        val id = ids[0]
        if (id == 0) return 0
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, id)
        GLES30.glPixelStorei(GLES30.GL_UNPACK_ALIGNMENT, 1)
        rgba.position(0)
        GLES30.glTexImage2D(
            GLES30.GL_TEXTURE_2D, 0, GLES30.GL_RGBA, width, height, 0,
            GLES30.GL_RGBA, GLES30.GL_UNSIGNED_BYTE, rgba
        )
        val filter = if (nearest) GLES30.GL_NEAREST else GLES30.GL_LINEAR
        val wrap = if (repeat) GLES30.GL_REPEAT else GLES30.GL_CLAMP_TO_EDGE
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MIN_FILTER, filter)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MAG_FILTER, filter)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_S, wrap)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_T, wrap)
        return id
    }

    private fun spriteTexture(path: String): Int {
        if (path.isEmpty()) return whiteTexture
        spriteTextures[path]?.let { return it }
        val image = SpriteImages.pixels(path) ?: return whiteTexture
        val id = uploadTexture(
            image.width, image.height, image.rgba,
            SpriteSheets.nearest(path), SpriteSheets.repeat(path),
        )
        if (id == 0) return whiteTexture
        spriteTextures[path] = id
        return id
    }

    private fun upload(vao: Int, buffer: Int, data: FloatArray, strideFloats: Int, normalOffset: Int) {
        val bytes = floatBuffer(data)
        GLES30.glBindVertexArray(vao)
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, buffer)
        GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, data.size * 4, bytes, GLES30.GL_STATIC_DRAW)
        GLES30.glEnableVertexAttribArray(0)
        GLES30.glVertexAttribPointer(0, if (strideFloats == 2) 2 else 3, GLES30.GL_FLOAT, false, strideFloats * 4, 0)
        if (normalOffset > 0) {
            GLES30.glEnableVertexAttribArray(1)
            GLES30.glVertexAttribPointer(1, 3, GLES30.GL_FLOAT, false, strideFloats * 4, normalOffset)
        }
        GLES30.glBindVertexArray(0)
    }

    private fun draw() {
        val width = IntArray(1)
        val height = IntArray(1)
        EGL14.eglQuerySurface(display, eglSurface, EGL14.EGL_WIDTH, width, 0)
        EGL14.eglQuerySurface(display, eglSurface, EGL14.EGL_HEIGHT, height, 0)
        if (width[0] < 1 || height[0] < 1) return
        val density = resources.displayMetrics.density.coerceAtLeast(0.01f)
        GLES30.glViewport(0, 0, width[0], height[0])
        GLES30.glClearColor(clear[0], clear[1], clear[2], 1f)
        GLES30.glEnable(GLES30.GL_DEPTH_TEST)
        GLES30.glClear(GLES30.GL_COLOR_BUFFER_BIT or GLES30.GL_DEPTH_BUFFER_BIT)
        GLES30.glEnable(GLES30.GL_CULL_FACE)
        GLES30.glCullFace(GLES30.GL_BACK)
        GLES30.glFrontFace(GLES30.GL_CCW)
        val camera = stage.cameraSnapshot()
        val view = try {
            lookAt(
                camera[0].toDouble(), camera[1].toDouble(), camera[2].toDouble(),
                camera[3].toDouble(), camera[4].toDouble(), camera[5].toDouble()
            )
        } catch (exception: IllegalArgumentException) {
            return
        }
        val aspect = width[0].toFloat() / height[0].toFloat()
        val projection = if (camera[7] == 1f) orthographic(camera[8].toDouble(), aspect)
            else perspective(camera[6].toDouble(), aspect)
        val viewProjection = multiply(projection, view)
        val nodes = stage.snapshot()
        GLES30.glUseProgram(meshProgram)
        val mvpLocation = GLES30.glGetUniformLocation(meshProgram, "u_mvp")
        val modelLocation = GLES30.glGetUniformLocation(meshProgram, "u_model")
        val meshColor = GLES30.glGetUniformLocation(meshProgram, "u_color")
        GLES30.glBindVertexArray(boxVao)
        for (node in nodes) {
            if (!node.mesh) continue
            val model = multiply(
                translation(node.x, node.y, node.z),
                multiply(
                    rotationZ(node.rotationZ),
                    multiply(rotationY(node.rotationY), multiply(rotationX(node.rotationX), scaling(node.width, node.height, node.depth)))
                )
            )
            GLES30.glUniformMatrix4fv(modelLocation, 1, false, model, 0)
            GLES30.glUniformMatrix4fv(mvpLocation, 1, false, multiply(viewProjection, model), 0)
            GLES30.glUniform4fv(meshColor, 1, node.color, 0)
            GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, 36)
        }
        GLES30.glDisable(GLES30.GL_DEPTH_TEST)
        GLES30.glDisable(GLES30.GL_CULL_FACE)
        GLES30.glEnable(GLES30.GL_BLEND)
        GLES30.glBlendFunc(GLES30.GL_SRC_ALPHA, GLES30.GL_ONE_MINUS_SRC_ALPHA)
        GLES30.glUseProgram(spriteProgram)
        GLES30.glBindVertexArray(quadVao)
        GLES30.glUniform2f(GLES30.glGetUniformLocation(spriteProgram, "u_resolution"), width[0].toFloat(), height[0].toFloat())
        GLES30.glUniform1f(GLES30.glGetUniformLocation(spriteProgram, "u_scale"), density)
        val rect = GLES30.glGetUniformLocation(spriteProgram, "u_rect")
        val anchor = GLES30.glGetUniformLocation(spriteProgram, "u_anchor")
        val rotation = GLES30.glGetUniformLocation(spriteProgram, "u_rotation")
        val color = GLES30.glGetUniformLocation(spriteProgram, "u_color")
        val circle = GLES30.glGetUniformLocation(spriteProgram, "u_circle")
        val uvWindow = GLES30.glGetUniformLocation(spriteProgram, "u_uv")
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0)
        GLES30.glUniform1i(GLES30.glGetUniformLocation(spriteProgram, "u_image"), 0)
        for (node in nodes) {
            if (node.mesh) continue
            val pixels = if (node.space == "world") spritePixels(
                view, if (camera[7] == 1f) "orthographic" else "perspective",
                camera[8].toDouble(), camera[6].toDouble(),
                node.x.toDouble(), node.y.toDouble(), node.z.toDouble(),
                node.width.toDouble(), node.height.toDouble(),
                width[0] / density.toDouble(), height[0] / density.toDouble(),
            ) else SpritePixels(node.x.toDouble(), node.y.toDouble(), node.width.toDouble(), node.height.toDouble())
            if (pixels == null) continue
            GLES30.glUniform4f(rect, pixels.x.toFloat(), pixels.y.toFloat(), pixels.width.toFloat(), pixels.height.toFloat())
            GLES30.glUniform2f(anchor, node.anchorX, node.anchorY)
            GLES30.glUniform1f(rotation, Math.toRadians(node.rotation.toDouble()).toFloat())
            GLES30.glUniform1f(circle, if (node.circle) 1f else 0f)
            GLES30.glUniform4fv(color, 1, node.color, 0)
            GLES30.glUniform4f(uvWindow, node.u0, node.v0, node.u1, node.v1)
            GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, spriteTexture(node.image))
            GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, 6)
        }
        GLES30.glDisable(GLES30.GL_BLEND)
        GLES30.glBindVertexArray(0)
    }

    private fun program(vertexSource: String, fragmentSource: String): Int {
        val vertex = compile(GLES30.GL_VERTEX_SHADER, vertexSource)
        val fragment = compile(GLES30.GL_FRAGMENT_SHADER, fragmentSource)
        if (vertex == 0 || fragment == 0) return 0
        val program = GLES30.glCreateProgram()
        GLES30.glAttachShader(program, vertex)
        GLES30.glAttachShader(program, fragment)
        GLES30.glLinkProgram(program)
        GLES30.glDeleteShader(vertex)
        GLES30.glDeleteShader(fragment)
        val status = IntArray(1)
        GLES30.glGetProgramiv(program, GLES30.GL_LINK_STATUS, status, 0)
        if (status[0] == 0) {
            Log.e("marino", GLES30.glGetProgramInfoLog(program))
            GLES30.glDeleteProgram(program)
            return 0
        }
        return program
    }

    private fun compile(type: Int, source: String): Int {
        val shader = GLES30.glCreateShader(type)
        GLES30.glShaderSource(shader, source)
        GLES30.glCompileShader(shader)
        val status = IntArray(1)
        GLES30.glGetShaderiv(shader, GLES30.GL_COMPILE_STATUS, status, 0)
        if (status[0] == 0) {
            Log.e("marino", GLES30.glGetShaderInfoLog(shader))
            GLES30.glDeleteShader(shader)
            return 0
        }
        return shader
    }

    private fun releaseEgl() {
        if (display != EGL14.EGL_NO_DISPLAY) {
            EGL14.eglMakeCurrent(display, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT)
            if (eglSurface != EGL14.EGL_NO_SURFACE) EGL14.eglDestroySurface(display, eglSurface)
            if (eglContext != EGL14.EGL_NO_CONTEXT) EGL14.eglDestroyContext(display, eglContext)
            EGL14.eglTerminate(display)
        }
        windowSurface?.release()
        eglSurface = EGL14.EGL_NO_SURFACE
        eglContext = EGL14.EGL_NO_CONTEXT
        display = EGL14.EGL_NO_DISPLAY
        windowSurface = null
    }

    private fun floatBuffer(data: FloatArray): FloatBuffer {
        val buffer = ByteBuffer.allocateDirect(data.size * 4).order(ByteOrder.nativeOrder()).asFloatBuffer()
        buffer.put(data)
        buffer.position(0)
        return buffer
    }
}
