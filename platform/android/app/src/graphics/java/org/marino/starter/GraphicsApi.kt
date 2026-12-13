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
import kotlin.math.sqrt
import kotlin.math.tan
import java.io.FileNotFoundException
import org.json.JSONException
import org.json.JSONObject
import org.json.JSONTokener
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
out vec2 v_uv;
void main() {
  vec2 local = (a_corner - u_anchor) * u_rect.zw;
  float c = cos(u_rotation);
  float s = sin(u_rotation);
  vec2 rotated = vec2(c * local.x - s * local.y, s * local.x + c * local.y);
  vec2 pixel = (u_rect.xy + rotated) * u_scale;
  vec2 clip = vec2(pixel.x / u_resolution.x * 2.0 - 1.0, 1.0 - pixel.y / u_resolution.y * 2.0);
  gl_Position = vec4(clip, 0.0, 1.0);
  v_uv = a_corner;
}
"""

private const val SPRITE_FS = """#version 300 es
precision mediump float;
uniform sampler2D u_image;
uniform vec4 u_color;
uniform float u_circle;
in vec2 v_uv;
out vec4 fragColor;
void main() {
  if (u_circle > 0.5) {
    vec2 d = v_uv - vec2(0.5);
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
): FloatArray {
    var fx = targetX - eyeX
    var fy = targetY - eyeY
    var fz = targetZ - eyeZ
    val length = sqrt(fx * fx + fy * fy + fz * fz)
    if (length < 1e-8) throw IllegalArgumentException("The camera position and target must differ.")
    fx /= length
    fy /= length
    fz /= length
    var sx = fy * 0 - fz * 1
    var sy = fz * 0 - fx * 0
    var sz = fx * 1 - fy * 0
    val side = sqrt(sx * sx + sy * sy + sz * sz)
    if (side < 1e-6) {
        throw IllegalArgumentException("The camera cannot look straight along the vertical axis.")
    }
    sx /= side
    sy /= side
    sz /= side
    val ux = sy * fz - sz * fy
    val uy = sz * fx - sx * fz
    val uz = sx * fy - sy * fx
    val out = identity()
    out[0] = sx.toFloat()
    out[1] = ux.toFloat()
    out[2] = (-fx).toFloat()
    out[4] = sy.toFloat()
    out[5] = uy.toFloat()
    out[6] = (-fy).toFloat()
    out[8] = sz.toFloat()
    out[9] = uz.toFloat()
    out[10] = (-fz).toFloat()
    out[12] = (-(sx * eyeX + sy * eyeY + sz * eyeZ)).toFloat()
    out[13] = (-(ux * eyeX + uy * eyeY + uz * eyeZ)).toFloat()
    out[14] = (fx * eyeX + fy * eyeY + fz * eyeZ).toFloat()
    return out
}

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

private class SceneNode(
    val id: String,
    val mesh: Boolean,
    var x: Double = 0.0,
    var y: Double = 0.0,
    var z: Double = 0.0,
    var width: Double = 1.0,
    var height: Double = 1.0,
    var depth: Double = 1.0,
    var rotation: Double = 0.0,
    var rotationX: Double = 0.0,
    var rotationY: Double = 0.0,
    var rotationZ: Double = 0.0,
    var anchorX: Double = 0.5,
    var anchorY: Double = 0.5,
    var circle: Boolean = false,
    var color: FloatArray = floatArrayOf(1f, 1f, 1f, 1f),
    var image: String = ""
)

private class CpuImage(val width: Int, val height: Int, val rgba: ByteBuffer)

private object SpriteImages {
    private val lock = Any()
    private val images = HashMap<String, CpuImage>()

    fun load(path: String): String {
        val normalized = try {
            EmbeddedResources.normalize(path)
        } catch (error: IllegalArgumentException) {
            throw IllegalArgumentException(error.message)
        }
        val extension = normalized.substringAfterLast('.', "").lowercase()
        if (extension != "png" && extension != "jpg" && extension != "jpeg" && extension != "gif") {
            throw IllegalArgumentException("image must be a JPEG, PNG, or GIF file.")
        }
        synchronized(lock) {
            if (images.containsKey(normalized)) return normalized
        }
        val bytes = try {
            EmbeddedResources.readBytes(normalized)
        } catch (error: java.io.FileNotFoundException) {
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
        return normalized
    }

    fun pixels(path: String): CpuImage? = synchronized(lock) { images[path] }
}

class GraphicsApi(private val activity: MainActivity) : GraphicsHost {
    private lateinit var scope: Scriptable
    private val surfaces = HashMap<String, GraphicsSurface>()
    private var reported = false

    fun attach(scope: Scriptable) {
        this.scope = scope
    }

    override fun createView(controlId: String, background: Int, scene: String?): View {
        val surface = GraphicsSurface(activity, this, background, scene)
        surfaces[controlId] = surface
        return surface
    }

    override fun close() {
        val open = surfaces.values.toList()
        surfaces.clear()
        for (surface in open) surface.close()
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
}

class GraphicsStage internal constructor(
    private val api: GraphicsApi,
    private val surface: GraphicsSurface
) {
    private val nodes = HashMap<String, SceneNode>()
    private val order = ArrayList<SceneNode>()
    private var cameraX = 0.0
    private var cameraY = 1.2
    private var cameraZ = 3.4
    private var targetX = 0.0
    private var targetY = 0.0
    private var targetZ = 0.0
    private var fov = 45.0
    private var frameHandler: Function? = null
    private var pointerHandler: Function? = null

    fun sprite(description: Any?) {
        guard()
        val source = requireObject(description, "sprite")
        val id = requireId(source)
        if (nodes.containsKey(id)) {
            throw IllegalArgumentException("A graphics object with id '$id' already exists.")
        }
        val node = SceneNode(
            id = id,
            mesh = false,
            x = optionalNumber(source, "x") ?: 0.0,
            y = optionalNumber(source, "y") ?: 0.0,
            width = positive(optionalNumber(source, "width"), 32.0, "width"),
            height = positive(optionalNumber(source, "height"), 32.0, "height"),
            rotation = optionalNumber(source, "rotation") ?: 0.0,
            anchorX = optionalNumber(source, "anchorX") ?: 0.5,
            anchorY = optionalNumber(source, "anchorY") ?: 0.5,
            circle = optionalBoolean(source, "circle") ?: false,
            color = colorOf(source, "#ffffff"),
            image = optionalImage(source) ?: ""
        )
        synchronized(surface.sceneLock) {
            nodes[id] = node
            order.add(node)
        }
        surface.requestRender()
    }

    fun mesh(description: Any?) {
        guard()
        val source = requireObject(description, "mesh")
        val id = requireId(source)
        if (nodes.containsKey(id)) {
            throw IllegalArgumentException("A graphics object with id '$id' already exists.")
        }
        var shape = "box"
        if (ScriptableObject.hasProperty(source, "shape")) {
            val value = ScriptableObject.getProperty(source, "shape")
            if (value != Scriptable.NOT_FOUND && value !is Undefined) {
                shape = value as? String ?: ""
            }
        }
        if (shape != "box") throw IllegalArgumentException("shape must be \"box\".")
        val node = SceneNode(
            id = id,
            mesh = true,
            x = optionalNumber(source, "x") ?: 0.0,
            y = optionalNumber(source, "y") ?: 0.0,
            z = optionalNumber(source, "z") ?: 0.0,
            width = positive(optionalNumber(source, "width"), 1.0, "width"),
            height = positive(optionalNumber(source, "height"), 1.0, "height"),
            depth = positive(optionalNumber(source, "depth"), 1.0, "depth"),
            rotationX = optionalNumber(source, "rotationX") ?: 0.0,
            rotationY = optionalNumber(source, "rotationY") ?: 0.0,
            rotationZ = optionalNumber(source, "rotationZ") ?: 0.0,
            color = colorOf(source, "#ffffff")
        )
        synchronized(surface.sceneLock) {
            nodes[id] = node
            order.add(node)
        }
        surface.requestRender()
    }

    fun camera(description: Any?) {
        guard()
        val source = requireObject(description, "camera")
        val x = optionalNumber(source, "x") ?: cameraX
        val y = optionalNumber(source, "y") ?: cameraY
        val z = optionalNumber(source, "z") ?: cameraZ
        val nextTargetX = optionalNumber(source, "targetX") ?: targetX
        val nextTargetY = optionalNumber(source, "targetY") ?: targetY
        val nextTargetZ = optionalNumber(source, "targetZ") ?: targetZ
        val nextFov = optionalNumber(source, "fov") ?: fov
        if (!(nextFov > 0.0 && nextFov < 180.0)) {
            throw IllegalArgumentException("fov must be between 0 and 180 degrees.")
        }
        lookAt(x, y, z, nextTargetX, nextTargetY, nextTargetZ)
        synchronized(surface.sceneLock) {
            cameraX = x
            cameraY = y
            cameraZ = z
            targetX = nextTargetX
            targetY = nextTargetY
            targetZ = nextTargetZ
            fov = nextFov
        }
        surface.requestRender()
    }

    fun set(id: Any?, description: Any?) {
        guard()
        val name = id as? String
        if (name.isNullOrEmpty()) {
            throw IllegalArgumentException("set requires a graphics object id.")
        }
        val node = nodes[name] ?: throw IllegalArgumentException("No graphics object with id '$name'.")
        val source = requireObject(description, "set")
        val image = if (node.mesh) null else optionalImage(source)
        synchronized(surface.sceneLock) {
            if (!node.mesh) {
                optionalNumber(source, "x")?.let { node.x = it }
                optionalNumber(source, "y")?.let { node.y = it }
                optionalNumber(source, "rotation")?.let { node.rotation = it }
                optionalNumber(source, "anchorX")?.let { node.anchorX = it }
                optionalNumber(source, "anchorY")?.let { node.anchorY = it }
                if (present(source, "width")) node.width = positive(optionalNumber(source, "width"), 0.0, "width")
                if (present(source, "height")) node.height = positive(optionalNumber(source, "height"), 0.0, "height")
                optionalBoolean(source, "circle")?.let { node.circle = it }
                if (image != null) node.image = image
            } else {
                optionalNumber(source, "x")?.let { node.x = it }
                optionalNumber(source, "y")?.let { node.y = it }
                optionalNumber(source, "z")?.let { node.z = it }
                optionalNumber(source, "rotationX")?.let { node.rotationX = it }
                optionalNumber(source, "rotationY")?.let { node.rotationY = it }
                optionalNumber(source, "rotationZ")?.let { node.rotationZ = it }
                if (present(source, "width")) node.width = positive(optionalNumber(source, "width"), 0.0, "width")
                if (present(source, "height")) node.height = positive(optionalNumber(source, "height"), 0.0, "height")
                if (present(source, "depth")) node.depth = positive(optionalNumber(source, "depth"), 0.0, "depth")
            }
            if (present(source, "color")) node.color = colorOf(source, "")
        }
        surface.requestRender()
    }

    fun get(id: Any?): Scriptable {
        guard()
        val name = id as? String
        if (name.isNullOrEmpty()) {
            throw IllegalArgumentException("get requires a graphics object id.")
        }
        val node = nodes[name] ?: throw IllegalArgumentException("No graphics object with id '$name'.")
        val result = NativeObject()
        result.parentScope = api.scope()
        fun put(key: String, value: Any?) {
            ScriptableObject.putProperty(result, key, value)
        }
        put("kind", if (node.mesh) "mesh" else "sprite")
        put("x", node.x)
        put("y", node.y)
        put("z", node.z)
        put("width", node.width)
        put("height", node.height)
        put("color", formatColor(node.color))
        if (node.mesh) {
            put("shape", "box")
            put("depth", node.depth)
            put("rotationX", node.rotationX)
            put("rotationY", node.rotationY)
            put("rotationZ", node.rotationZ)
        } else {
            put("rotation", node.rotation)
            put("anchorX", node.anchorX)
            put("anchorY", node.anchorY)
            put("circle", node.circle)
            put("image", node.image)
        }
        return result
    }

    private fun formatColor(color: FloatArray): String {
        fun channel(value: Float): String {
            val byte = (value * 255f).roundToInt().coerceIn(0, 255)
            return "%02x".format(byte)
        }
        val hex = channel(color[0]) + channel(color[1]) + channel(color[2])
        val alpha = channel(color[3])
        return if (alpha == "ff") "#$hex" else "#$hex$alpha"
    }

    fun remove(id: Any?) {
        guard()
        val name = if (id is String) id else Context.toString(id)
        val node = if (id is String && name.isNotEmpty()) nodes.remove(name) else null
        if (node == null) throw IllegalArgumentException("No graphics object with id '$name'.")
        synchronized(surface.sceneLock) { order.remove(node) }
        surface.requestRender()
    }

    fun onFrame(handler: Any?) {
        guard()
        if (handler == null || handler is Undefined) {
            frameHandler = null
            surface.setAnimating(false)
            return
        }
        val function = handler as? Function
            ?: throw IllegalArgumentException("onFrame requires a function.")
        frameHandler = function
        surface.setAnimating(true)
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

    internal fun deliverFrame(time: Double, width: Int, height: Int) {
        val handler = frameHandler ?: return
        val context = enterJavaScript()
        try {
            val frame = context.newObject(api.scope())
            frame.put("time", frame, time)
            frame.put("width", frame, width)
            frame.put("height", frame, height)
            handler.call(context, api.scope(), api.scope(), arrayOf(frame))
        } catch (exception: RhinoException) {
            frameHandler = null
            surface.setAnimating(false)
            api.report(exception.message ?: "Script error")
        } finally {
            Context.exit()
        }
    }

    internal fun deliverPointer(type: String, x: Float, y: Float, pointerId: Int) {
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

    internal fun snapshot(): Array<DrawNode> {
        synchronized(surface.sceneLock) {
            return Array(order.size) { index ->
                val node = order[index]
                DrawNode(
                    node.mesh, node.x.toFloat(), node.y.toFloat(), node.z.toFloat(),
                    node.width.toFloat(), node.height.toFloat(), node.depth.toFloat(),
                    node.rotation.toFloat(), node.rotationX.toFloat(), node.rotationY.toFloat(),
                    node.rotationZ.toFloat(), node.anchorX.toFloat(), node.anchorY.toFloat(),
                    node.circle, node.color.copyOf(), node.image
                )
            }
        }
    }

    internal fun cameraSnapshot(): FloatArray = synchronized(surface.sceneLock) {
        floatArrayOf(
            cameraX.toFloat(), cameraY.toFloat(), cameraZ.toFloat(),
            targetX.toFloat(), targetY.toFloat(), targetZ.toFloat(), fov.toFloat()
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
        val value = if (ScriptableObject.hasProperty(source, "id")) {
            ScriptableObject.getProperty(source, "id")
        } else {
            null
        }
        val id = value as? String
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

    private fun optionalNumber(source: Scriptable, name: String): Double? {
        if (!present(source, name)) return null
        val value = ScriptableObject.getProperty(source, name)
        val number = value as? Number ?: throw IllegalArgumentException("$name must be a finite number.")
        val result = number.toDouble()
        if (!result.isFinite()) throw IllegalArgumentException("$name must be a finite number.")
        return result
    }

    private fun optionalImage(source: Scriptable): String? {
        if (!present(source, "image")) return null
        val value = ScriptableObject.getProperty(source, "image")
        val text = value as? String ?: throw IllegalArgumentException("image must be a string.")
        if (text.isEmpty()) return ""
        return SpriteImages.load(text)
    }

    private fun optionalBoolean(source: Scriptable, name: String): Boolean? {
        if (!present(source, name)) return null
        val value = ScriptableObject.getProperty(source, name)
        return value as? Boolean ?: throw IllegalArgumentException("$name must be a boolean.")
    }

    private fun positive(value: Double?, fallback: Double, name: String): Double {
        val number = value ?: fallback
        if (!(number > 0.0)) throw IllegalArgumentException("$name must be greater than 0.")
        return number
    }

    private fun colorOf(source: Scriptable, fallback: String): FloatArray {
        val text = if (present(source, "color")) {
            val value = ScriptableObject.getProperty(source, "color")
            value as? String ?: ""
        } else {
            fallback
        }
        if (!Regex("^#(?:[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$").matches(text)) {
            throw IllegalArgumentException("color must be #RRGGBB or #RRGGBBAA.")
        }
        val red = text.substring(1, 3).toInt(16) / 255f
        val green = text.substring(3, 5).toInt(16) / 255f
        val blue = text.substring(5, 7).toInt(16) / 255f
        val alpha = if (text.length == 9) text.substring(7, 9).toInt(16) / 255f else 1f
        return floatArrayOf(red, green, blue, alpha)
    }
}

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
    val image: String
)

private object SceneFiles {
    private val componentFields = listOf(
        "shape", "x", "y", "z", "width", "height", "depth", "rotation",
        "rotationX", "rotationY", "rotationZ", "anchorX", "anchorY", "color", "circle", "image"
    )
    private val instanceFields = listOf(
        "x", "y", "z", "rotation", "rotationX", "rotationY", "rotationZ",
        "width", "height", "depth", "color", "circle", "image"
    )
    private val cameraFields = listOf("x", "y", "z", "targetX", "targetY", "targetZ", "fov")

    fun apply(stage: GraphicsStage, api: GraphicsApi, scenePath: String) {
        val root = parseObject(readText(scenePath), "Scene", scenePath)
        val created = ArrayList<String>()
        try {
            if (root.has("objects")) {
                val objects = root.optJSONArray("objects")
                    ?: throw IllegalArgumentException("Scene objects must be an array.")
                val seen = HashSet<String>()
                for (index in 0 until objects.length()) {
                    val instance = objects.optJSONObject(index)
                        ?: throw IllegalArgumentException("A scene object must be an object.")
                    val id = requiredText(instance, "id", "A scene object requires a non-empty id.")
                    if (!seen.add(id)) {
                        throw IllegalArgumentException("A graphics object with id '$id' already exists.")
                    }
                    val component = requiredText(instance, "component", "Scene object '$id' requires a component.")
                    val componentPath = resolve(scenePath, component)
                    val source = parseObject(readText(componentPath), "Component", componentPath)
                    val description = merge(api, source, instance, id, componentPath)
                    val kind = ScriptableObject.getProperty(description, "kind") as? String
                    if (kind == "sprite") stage.sprite(description) else stage.mesh(description)
                    created.add(id)
                }
            }
            if (root.has("camera")) {
                val camera = root.optJSONObject("camera")
                    ?: throw IllegalArgumentException("Scene camera must be an object.")
                stage.camera(scriptObject(api, camera, cameraFields))
            }
        } catch (error: RuntimeException) {
            for (id in created) stage.remove(id)
            throw error
        }
    }

    private fun merge(
        api: GraphicsApi,
        component: JSONObject,
        instance: JSONObject,
        id: String,
        componentPath: String
    ): NativeObject {
        val kind = if (component.has("kind")) component.opt("kind") as? String else null
        if (kind != "sprite" && kind != "mesh") {
            throw IllegalArgumentException("Component '$componentPath' kind must be \"sprite\" or \"mesh\".")
        }
        val description = NativeObject()
        description.parentScope = api.scope()
        ScriptableObject.putProperty(description, "kind", kind)
        ScriptableObject.putProperty(description, "id", id)
        copyOnto(component, description, componentFields)
        copyOnto(instance, description, instanceFields)
        return description
    }

    private fun scriptObject(api: GraphicsApi, source: JSONObject, names: List<String>): NativeObject {
        val description = NativeObject()
        description.parentScope = api.scope()
        copyOnto(source, description, names)
        return description
    }

    private fun copyOnto(source: JSONObject, target: NativeObject, names: List<String>) {
        for (name in names) {
            if (!source.has(name) || source.isNull(name)) continue
            val value = source.get(name)
            when (name) {
                "color", "image", "shape" -> {
                    val text = value as? String ?: throw IllegalArgumentException(
                        if (name == "color") "color must be #RRGGBB or #RRGGBBAA." else "$name must be a string."
                    )
                    ScriptableObject.putProperty(target, name, text)
                }
                "circle" -> {
                    val flag = value as? Boolean
                        ?: throw IllegalArgumentException("circle must be a boolean.")
                    ScriptableObject.putProperty(target, name, flag)
                }
                else -> {
                    val number = (value as? Number)?.toDouble()
                    if (number == null || !number.isFinite()) {
                        throw IllegalArgumentException("$name must be a finite number.")
                    }
                    ScriptableObject.putProperty(target, name, number)
                }
            }
        }
    }

    private fun requiredText(source: JSONObject, name: String, message: String): String {
        val text = if (source.has(name)) source.opt(name) as? String else null
        if (text.isNullOrEmpty()) throw IllegalArgumentException(message)
        return text
    }

    private fun readText(path: String): String {
        try {
            return EmbeddedResources.readText(path)
        } catch (error: FileNotFoundException) {
            throw IllegalArgumentException(error.message)
        }
    }

    private fun resolve(scenePath: String, component: String): String = EmbeddedResources.resolve(scenePath, component)

    private fun parseObject(text: String, label: String, path: String): JSONObject {
        try {
            val value = JSONTokener(text).nextValue()
            return value as? JSONObject
                ?: throw IllegalArgumentException("$label file '$path' must be an object.")
        } catch (error: JSONException) {
            throw IllegalArgumentException("$label file '$path' is not valid JSON.")
        } catch (error: IllegalArgumentException) {
            throw error
        }
    }
}

internal class GraphicsSurface(
    private val activity: MainActivity,
    private val api: GraphicsApi,
    background: Int,
    private val scenePath: String?
) : TextureView(activity), TextureView.SurfaceTextureListener {
    val sceneLock = Any()
    val stage = GraphicsStage(api, this)
    private var sceneLoaded = scenePath.isNullOrEmpty()

    fun ensureScene() {
        if (sceneLoaded) return
        val path = scenePath ?: return
        SceneFiles.apply(stage, api, path)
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
        animating = value
        if (value) {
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
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP, MotionEvent.ACTION_CANCEL -> {
                val index = event.actionIndex
                stage.deliverPointer(
                    "up", event.getX(index) / density, event.getY(index) / density,
                    event.getPointerId(index)
                )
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
        if (layoutWidth >= 1 && layoutHeight >= 1) {
            stage.deliverFrame((nanos - startNanos) / 1_000_000_000.0, layoutWidth, layoutHeight)
        }
        requestRender()
        if (animating && running && !failed) {
            Choreographer.getInstance().postFrameCallback(frameCallback)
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
        whiteTexture = uploadTexture(1, 1, white)
        return whiteTexture != 0
    }

    private fun uploadTexture(width: Int, height: Int, rgba: ByteBuffer): Int {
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
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MIN_FILTER, GLES30.GL_LINEAR)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MAG_FILTER, GLES30.GL_LINEAR)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_S, GLES30.GL_CLAMP_TO_EDGE)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_T, GLES30.GL_CLAMP_TO_EDGE)
        return id
    }

    private fun spriteTexture(path: String): Int {
        if (path.isEmpty()) return whiteTexture
        spriteTextures[path]?.let { return it }
        val image = SpriteImages.pixels(path) ?: return whiteTexture
        val id = uploadTexture(image.width, image.height, image.rgba)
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
        val projection = perspective(camera[6].toDouble(), aspect)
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
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0)
        GLES30.glUniform1i(GLES30.glGetUniformLocation(spriteProgram, "u_image"), 0)
        for (node in nodes) {
            if (node.mesh) continue
            GLES30.glUniform4f(rect, node.x, node.y, node.width, node.height)
            GLES30.glUniform2f(anchor, node.anchorX, node.anchorY)
            GLES30.glUniform1f(rotation, Math.toRadians(node.rotation.toDouble()).toFloat())
            GLES30.glUniform1f(circle, if (node.circle) 1f else 0f)
            GLES30.glUniform4fv(color, 1, node.color, 0)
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
