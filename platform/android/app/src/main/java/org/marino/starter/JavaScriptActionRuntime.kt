package org.marino.starter

import org.json.JSONArray
import org.json.JSONObject
import org.mozilla.javascript.Context
import org.mozilla.javascript.Function
import org.mozilla.javascript.RhinoException
import org.mozilla.javascript.Scriptable
import org.mozilla.javascript.ScriptableObject

internal class JavaScriptActionRuntime(
    private val activity: MainActivity,
    private val controls: JSONObject,
    private val dom: UiDom,
    private val scripts: JSONArray = JSONArray(),
    private val menus: JSONArray = JSONArray()
) {
    private val api = EnabledNativeApi(activity)
    private lateinit var scope: Scriptable
    private val actions = mutableMapOf<Pair<String, String>, Function>()
    private val loadedFiles = mutableSetOf<String>()
    private var invoking = false

    init {
        val context = enterJavaScript()
        try {
            scope = context.initStandardObjects()
            api.attach(scope)
            api.connect(activity)
            val apiObject = Context.javaToJS(api, scope)
            ScriptableObject.putProperty(scope, "dom", Context.javaToJS(dom, scope))
            ScriptableObject.putProperty(scope, "api", apiObject)
            for (index in 0 until scripts.length()) {
                val file = scripts.get(index)
                if (file !is String || file.isBlank()) {
                    throw IllegalArgumentException("scripts must contain non-empty paths.")
                }
                evaluate(context, file)
            }
            val ids = controls.keys()
            while (ids.hasNext()) {
                val control = controls.getJSONObject(ids.next())
                val actionSet = control.optJSONObject("actions") ?: continue
                val eventTypes = actionSet.keys()
                while (eventTypes.hasNext()) {
                    val action = actionSet.getJSONObject(eventTypes.next())
                    load(context, action.getString("file"), action.getString("function"))
                }
            }
            for (menuIndex in 0 until menus.length()) {
                val items = menus.optJSONObject(menuIndex)?.optJSONArray("items") ?: continue
                loadMenuItems(context, items)
            }
        } finally {
            Context.exit()
        }
    }

    fun notifyReady() {
        api.notifyReady()
    }

    fun invokeAction(file: String, source: String) {
        if (invoking) return
        val function = actions[file to source] ?: return
        val context = enterJavaScript()
        var succeeded = false
        dom.beginAction()
        invoking = true
        try {
            val event = context.newObject(scope)
            ScriptableObject.putProperty(event, "type", "menu")
            ScriptableObject.putProperty(event, "targetId", "")
            ScriptableObject.putProperty(event, "text", "")
            ScriptableObject.putProperty(event, "value", null)
            ScriptableObject.putProperty(event, "checked", null)
            function.call(context, scope, scope, arrayOf(event))
            dom.endAction()
            succeeded = true
        } catch (exception: RhinoException) {
            val message = "JavaScript action failed: ${exception.message}"
            if (dom.hasStatus()) {
                dom.setStatus(message)
            } else {
                api.messageBox("Script", message)
            }
        } finally {
            invoking = false
            if (!succeeded) dom.endAction()
            Context.exit()
        }
    }

    fun invoke(controlId: String, eventType: String) {
        if (invoking || !dom.isRegistered(controlId)) return
        val control = controls.getJSONObject(controlId)
        val action = control.optJSONObject("actions")?.optJSONObject(eventType) ?: return
        val file = action.getString("file")
        val source = action.getString("function")
        val function = actions[file to source] ?: return
        val context = enterJavaScript()
        var succeeded = false
        dom.beginAction()
        invoking = true
        try {
            val event = context.newObject(scope)
            ScriptableObject.putProperty(event, "type", eventType)
            ScriptableObject.putProperty(event, "targetId", controlId)
            ScriptableObject.putProperty(event, "text", dom.getText(controlId))
            ScriptableObject.putProperty(
                event,
                "value",
                Context.javaToJS(dom.getValue(controlId), scope)
            )
            ScriptableObject.putProperty(
                event,
                "checked",
                Context.javaToJS(
                    if (control.getString("type") == "checkbox") dom.getChecked(controlId)
                    else null,
                    scope
                )
            )
            function.call(context, scope, scope, arrayOf(event))
            if (eventType == "click") dom.finishClick(controlId) else dom.endAction()
            succeeded = true
        } catch (exception: RhinoException) {
            val message = "JavaScript action failed: ${exception.message}"
            if (dom.hasStatus()) {
                dom.setStatus(message)
            } else {
                api.messageBox("Script", message)
            }
        } finally {
            invoking = false
            if (!succeeded) dom.endAction()
            Context.exit()
        }
    }

    fun deliverKey(key: String): Boolean {
        val handlers = api.registeredKeys()
        if (handlers.isEmpty()) return false
        var consumed = false
        val context = enterJavaScript()
        try {
            for (callback in handlers) {
                try {
                    val event = context.newObject(scope)
                    ScriptableObject.putProperty(event, "type", "key")
                    ScriptableObject.putProperty(event, "key", key)
                    val result = callback.call(context, scope, scope, arrayOf(event))
                    if (result == true) consumed = true
                } catch (exception: RhinoException) {
                    val message = "JavaScript action failed: ${exception.message}"
                    if (dom.hasStatus()) dom.setStatus(message)
                    else api.messageBox("Script", message)
                }
            }
        } finally {
            Context.exit()
        }
        return consumed
    }

    private fun loadMenuItems(context: Context, items: JSONArray) {
        for (index in 0 until items.length()) {
            val item = items.optJSONObject(index) ?: continue
            val children = item.optJSONArray("items")
            if (children != null) {
                loadMenuItems(context, children)
                continue
            }
            val action = item.optJSONObject("action") ?: continue
            load(context, action.getString("file"), action.getString("function"))
        }
    }

    private fun load(context: Context, file: String, source: String) {
        if (actions.containsKey(file to source)) return
        evaluate(context, file)
        val wrapper = "(function(event) {\n$source\n})"
        val function = try {
            context.evaluateString(scope, wrapper, file, 1, null) as? Function
        } catch (exception: RhinoException) {
            throw IllegalArgumentException(
                "Action script in $file is not valid JavaScript: ${exception.message}"
            )
        } ?: throw IllegalArgumentException(
            "Action script in $file is not valid JavaScript."
        )
        actions[file to source] = function
    }

    private fun evaluate(context: Context, file: String) {
        if (!loadedFiles.add(file)) return
        val source = EmbeddedResources.readText(file)
        context.evaluateString(scope, source, file, 1, null)
    }
}

internal fun enterJavaScript(): Context {
    val context = Context.enter()
    context.optimizationLevel = -1
    // Rhino's default wrap turns a returned java.lang.String into a
    // NativeJavaObject. App code then fails `value === "Medium"`.
    context.wrapFactory.isJavaPrimitiveWrap = false
    return context
}
