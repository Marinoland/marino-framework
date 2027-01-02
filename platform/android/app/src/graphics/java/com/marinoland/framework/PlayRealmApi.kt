package com.marinoland.framework

import org.json.JSONObject
import org.mozilla.javascript.Context
import org.mozilla.javascript.Function
import org.mozilla.javascript.NativeArray
import org.mozilla.javascript.RhinoException
import org.mozilla.javascript.Scriptable
import org.mozilla.javascript.ScriptableObject
import org.mozilla.javascript.Undefined

/* Studio play realm on Android: a second Rhino scope with the game api surface
 * and a play stage bound to the application's scene-stage view. */
class PlayRealmApi(
    private val activity: MainActivity,
    private val graphics: GraphicsApi
) {
    fun create(sceneText: Any?, viewId: Any?, components: Any?): PlayRealmHandle {
        if (sceneText !is String) {
            throw IllegalArgumentException("playRealm requires scene text.")
        }
        val id = (viewId as? String)?.takeIf { it.isNotEmpty() } ?: "scene-stage"
        val surface = graphics.playSurface(id)
            ?: throw IllegalArgumentException("No graphics control with id '$id'.")
        val context = enterJavaScript()
        var stage: GraphicsStage? = null
        try {
            val scope = context.initStandardObjects()
            stage = surface.beginPlay(scope)
            ScriptableObject.putProperty(scope, "__marinoStage", Context.javaToJS(stage, scope))
            val extras = StringBuilder()
            if (components is NativeArray) {
                for (index in 0 until components.length.toInt()) {
                    val item = components.get(index, components) as? String ?: continue
                    if (item == "accelerometer" || item == "http" || item == "net") {
                        extras.append(item).append(": {}, ")
                    }
                }
            }
            val quoted = id.replace("\\", "\\\\").replace("'", "\\'")
            val bootstrap = "var api = (function(stage) { " +
                "var api = { " +
                "graphics: { view: function(id) { " +
                "if (id !== '$quoted') throw new Error(\"No graphics control with id '\" + id + \"'. Call api.graphics.view from onReady.\"); " +
                "return stage; } }, " +
                "sound: { play: function() {} }, input: {}, file: {}, " +
                extras.toString() +
                "log: function(message) {}, " +
                "platform: function() { return 'android'; }, " +
                "onReady: function(fn) { if (typeof fn === 'function') fn(); } " +
                "}; return api; })(__marinoStage); " +
                "delete __marinoStage; " +
                "var dom = { setText: function() {}, setStatus: function() {} };"
            context.evaluateString(scope, bootstrap, "<play>", 1, null)
            return PlayRealmHandle(surface, stage, scope)
        } catch (error: RuntimeException) {
            if (stage != null) {
                surface.endPlay(stage)
                stage.retirePlay()
            }
            throw error
        } finally {
            Context.exit()
        }
    }
}

class PlayRealmHandle internal constructor(
    private val surface: GraphicsSurface,
    private val stage: GraphicsStage,
    private val scope: Scriptable
) {
    private var destroyed = false
    private val viewId = stage.id

    private fun quote(text: String): String = JSONObject.quote(text)

    fun eval(source: Any?): String {
        if (destroyed) return "Play realm is not active."
        if (source !is String) return "Script must be a string."
        val context = enterJavaScript()
        return try {
            context.evaluateString(scope, source, "<play>", 1, null)
            ""
        } catch (error: RhinoException) {
            error.message ?: "Unknown error."
        } catch (error: RuntimeException) {
            error.message ?: "Unknown error."
        } finally {
            Context.exit()
        }
    }

    fun advance(dt: Any?, force: Any?) {
    }

    fun pause(value: Any?) {
        if (destroyed) return
        val paused = when (value) {
            is Boolean -> value
            is Number -> value.toDouble() != 0.0
            else -> false
        }
        try {
            stage.setPause(paused)
        } catch (error: RuntimeException) {
        }
    }

    fun timeScale(value: Any?) {
        if (destroyed) return
        val number = (value as? Number)?.toDouble() ?: return
        if (!number.isFinite() || number < 0.0) return
        try {
            stage.setTimeScale(number)
        } catch (error: RuntimeException) {
        }
    }

    fun query(id: Any?): String? {
        if (destroyed) return null
        val name = id as? String ?: return null
        if (name.isEmpty()) return null
        val context = enterJavaScript()
        return try {
            val source = "JSON.stringify(api.graphics.view(${quote(viewId)}).get(${quote(name)}))"
            Context.toString(context.evaluateString(scope, source, "<play>", 1, null))
        } catch (error: RuntimeException) {
            null
        } finally {
            Context.exit()
        }
    }

    fun set(id: Any?, fieldsJson: Any?): String {
        if (destroyed) return "Play realm is not active."
        val name = id as? String ?: return "set requires a graphics object id."
        val fields = fieldsJson as? String ?: return "Fields must be an object."
        val context = enterJavaScript()
        return try {
            val source = "api.graphics.view(${quote(viewId)}).set(${quote(name)}, $fields);"
            context.evaluateString(scope, source, "<play>", 1, null)
            ""
        } catch (error: RhinoException) {
            error.message ?: "Unknown error."
        } catch (error: RuntimeException) {
            error.message ?: "Unknown error."
        } finally {
            Context.exit()
        }
    }

    fun stats(): String {
        if (destroyed) return "{}"
        val context = enterJavaScript()
        return try {
            val source = "JSON.stringify(api.graphics.view(${quote(viewId)}).stats())"
            Context.toString(context.evaluateString(scope, source, "<play>", 1, null))
        } catch (error: RuntimeException) {
            "{}"
        } finally {
            Context.exit()
        }
    }

    fun destroy() {
        if (destroyed) return
        destroyed = true
        surface.endPlay(stage)
        stage.retirePlay()
    }
}
