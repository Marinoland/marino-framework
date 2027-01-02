package com.marinoland.framework

import android.app.AlertDialog
import android.content.ClipData
import android.content.ClipboardManager
import android.os.Handler
import android.os.Looper
import android.util.Log
import org.mozilla.javascript.Context
import org.mozilla.javascript.Function
import org.mozilla.javascript.RhinoException
import org.mozilla.javascript.Scriptable
import org.mozilla.javascript.Undefined

open class NativeApi(private val activity: MainActivity) {
    private val keyHandlers = mutableListOf<Function>()
    private val mainHandler = Handler(Looper.getMainLooper())
    private lateinit var scope: Scriptable
    private val readyHandlers = mutableListOf<Function>()
    private var readyNotified = false
    private val intervals = mutableMapOf<Int, Runnable>()
    private val intervalLock = Any()
    private var nextIntervalId = 1
    private var intervalsClosed = false
    val clipboard = ClipboardApi()
    val input = InputSnapshot { name -> activity.graphicsHost?.controlReading(name) }

    open fun attach(scope: Scriptable) {
        this.scope = scope
    }

    fun setInterval(handler: Any?, milliseconds: Any?): Int {
        val callback = handler as? Function
            ?: throw IllegalArgumentException("setInterval requires a function.")
        val delay = intervalDelay(milliseconds)
        val id = synchronized(intervalLock) {
            val assigned = nextIntervalId
            nextIntervalId = assigned + 1
            assigned
        }
        val task = object : Runnable {
            override fun run() {
                if (!intervalRuntimeReady()) {
                    synchronized(intervalLock) { intervals.remove(id) }
                    return
                }
                val active = synchronized(intervalLock) { intervals.containsKey(id) }
                if (!active) return
                val context = enterJavaScript()
                try {
                    callback.call(context, scope, scope, emptyArray())
                } catch (exception: RhinoException) {
                    Log.w("marino", "JavaScript action failed", exception)
                    messageBox("Script", "JavaScript action failed: ${exception.message}")
                } finally {
                    Context.exit()
                }
                if (synchronized(intervalLock) { intervals.containsKey(id) } && intervalRuntimeReady()) {
                    mainHandler.postDelayed(this, delay)
                }
            }
        }
        synchronized(intervalLock) {
            if (!intervalRuntimeReady()) return id
            intervals[id] = task
        }
        mainHandler.postDelayed(task, delay)
        return id
    }

    fun clearInterval(id: Any?) {
        val key = intervalKey(id) ?: return
        val task = synchronized(intervalLock) { intervals.remove(key) } ?: return
        mainHandler.removeCallbacks(task)
    }

    internal fun cancelIntervals() {
        intervalsClosed = true
        val tasks = synchronized(intervalLock) {
            val copy = intervals.values.toList()
            intervals.clear()
            copy
        }
        for (task in tasks) mainHandler.removeCallbacks(task)
    }

    fun onKey(handler: Any?) {
        val callback = handler as? Function
            ?: throw IllegalArgumentException("onKey requires a function.")
        keyHandlers.add(callback)
    }

    internal fun registeredKeys(): List<Function> = keyHandlers.toList()

    fun onReady(handler: Any?) {
        val callback = handler as? Function
            ?: throw IllegalArgumentException("onReady requires a function.")
        if (readyNotified) {
            invokeReady(callback)
            return
        }
        readyHandlers.add(callback)
    }

    fun notifyReady() {
        if (readyNotified) return
        readyNotified = true
        val pending = readyHandlers.toList()
        readyHandlers.clear()
        for (callback in pending) {
            invokeReady(callback)
        }
    }

    private fun invokeReady(callback: Function) {
        val context = enterJavaScript()
        try {
            callback.call(context, scope, scope, emptyArray())
        } catch (exception: RhinoException) {
            Log.w("marino", "JavaScript startup failed", exception)
            messageBox("Script", "JavaScript startup failed: ${exception.message}")
        } finally {
            Context.exit()
        }
    }

    fun onBack(handler: Any?) {
        if (handler == null || handler is Undefined) {
            activity.setBackHandler(null)
            return
        }
        val callback = handler as? Function
            ?: throw IllegalArgumentException("onBack requires a function or null.")
        activity.setBackHandler {
            val context = enterJavaScript()
            try {
                val result = callback.call(context, scope, scope, emptyArray())
                Context.toBoolean(result)
            } catch (exception: RhinoException) {
                Log.w("marino", "JavaScript back handler failed", exception)
                messageBox("Script", "JavaScript back handler failed: ${exception.message}")
                true
            } finally {
                Context.exit()
            }
        }
    }

    fun platform(): String = "android"

    fun quit() {
        runOnMain {
            if (!activity.isFinishing && !activity.isDestroyed) {
                activity.finish()
            }
        }
    }

    fun setBusy(message: Any?) {
        activity.setServerBusy(jsText(message).trim())
    }

    fun log(message: Any?) {
        Log.i("marino", jsText(message).replace('\n', ' ').replace('\r', ' '))
    }

    fun messageBox(title: Any?) {
        presentMessageBox(title, null, false)
    }

    fun messageBox(title: Any?, message: Any?) {
        presentMessageBox(title, message, true)
    }

    fun pickColor(): Any = pickColor(null)

    fun pickColor(color: Any?): Any {
        if (color != null && color !is Undefined && color !is String) {
            throw IllegalArgumentException("pickColor requires a color.")
        }
        val pending = JsThenable(scope, { runnable -> mainHandler.post(runnable) }) { _, value -> value }
        val initial = jsText(color)
        runOnMain {
            if (activity.isFinishing || activity.isDestroyed) {
                pending.resolve(null)
                return@runOnMain
            }
            ColorPicker.show(activity, initial) { chosen -> pending.resolve(chosen) }
        }
        return pending
    }

    fun confirm(title: Any?): Any = confirmDialog(title, null, false, null, null)

    fun confirm(title: Any?, message: Any?): Any = confirmDialog(title, message, true, null, null)

    fun confirm(title: Any?, message: Any?, positiveText: Any?, negativeText: Any?): Any =
        confirmDialog(title, message, true, positiveText, negativeText)

    private fun confirmDialog(
        title: Any?,
        message: Any?,
        hasMessage: Boolean,
        positiveText: Any?,
        negativeText: Any?
    ): Any {
        val pending = JsThenable(scope, { runnable -> mainHandler.post(runnable) }) { _, value -> value }
        val (caption, body) = dialogText(title, message, hasMessage, "Confirm")
        val confirmLabel = jsText(positiveText).ifEmpty { "OK" }
        val cancelLabel = jsText(negativeText).ifEmpty { "Cancel" }
        runOnMain {
            if (activity.isFinishing || activity.isDestroyed) {
                pending.resolve(false)
                return@runOnMain
            }
            AlertDialog.Builder(activity)
                .setTitle(caption)
                .setMessage(body)
                .setPositiveButton(confirmLabel) { _, _ -> pending.resolve(true) }
                .setNegativeButton(cancelLabel) { _, _ -> pending.resolve(false) }
                .setOnCancelListener { pending.resolve(false) }
                .show()
        }
        return pending
    }

    private fun presentMessageBox(title: Any?, message: Any?, hasMessage: Boolean) {
        val (caption, body) = dialogText(title, message, hasMessage, "Message")
        runOnMain {
            if (activity.isFinishing || activity.isDestroyed) {
                return@runOnMain
            }
            AlertDialog.Builder(activity)
                .setTitle(caption)
                .setMessage(body)
                .setPositiveButton("OK", null)
                .setCancelable(true)
                .show()
        }
    }

    private fun dialogText(
        title: Any?,
        message: Any?,
        hasMessage: Boolean,
        defaultTitle: String
    ): Pair<String, String> =
        if (!hasMessage || message == null || message is Undefined) {
            defaultTitle to jsText(title)
        } else {
            val heading = jsText(title)
            (if (heading.isEmpty()) defaultTitle else heading) to jsText(message)
        }

    private fun runOnMain(action: () -> Unit) {
        if (Looper.myLooper() == Looper.getMainLooper()) {
            action()
        } else {
            activity.runOnUiThread(action)
        }
    }

    private fun jsText(value: Any?): String {
        if (value == null || value is Undefined) {
            return ""
        }
        val context = Context.getCurrentContext() ?: return value.toString()
        return Context.toString(value)
    }

    private fun intervalRuntimeReady(): Boolean =
        !intervalsClosed && !activity.isDestroyed && ::scope.isInitialized

    private fun intervalDelay(value: Any?): Long {
        val number = value as? Number
            ?: throw IllegalArgumentException(
                "setInterval requires a millisecond count of 100 or more."
            )
        val delay = number.toDouble()
        if (!delay.isFinite() || delay % 1.0 != 0.0 || delay < 100.0) {
            throw IllegalArgumentException(
                "setInterval requires a millisecond count of 100 or more."
            )
        }
        return delay.toLong()
    }

    private fun intervalKey(value: Any?): Int? {
        val number = (value as? Number)?.toDouble() ?: return null
        if (!number.isFinite() || number % 1.0 != 0.0 || number < 1.0 || number > Int.MAX_VALUE) {
            return null
        }
        return number.toInt()
    }

    private fun promise(): JsThenable? {
        if (!::scope.isInitialized) return null
        return JsThenable(scope, { runnable -> mainHandler.post(runnable) }) { _, value -> value }
    }

    private fun unavailable(method: String): JsThenable {
        val context = enterJavaScript()
        try {
            val fallback = if (::scope.isInitialized) scope else context.initStandardObjects()
            val pending = JsThenable(
                fallback,
                { runnable -> mainHandler.post(runnable) }
            ) { _, value -> value }
            pending.reject("clipboard.$method is unavailable.")
            return pending
        } finally {
            Context.exit()
        }
    }

    inner class ClipboardApi {
        fun write(text: Any?): JsThenable {
            val pending = promise() ?: return unavailable("write")
            val content = jsString(text)
            if (content == null) {
                pending.reject("clipboard.write requires a string.")
                return pending
            }
            runOnMain {
                if (activity.isFinishing || activity.isDestroyed) {
                    pending.reject("clipboard.write is unavailable.")
                    return@runOnMain
                }
                try {
                    val manager = activity.getSystemService(ClipboardManager::class.java)
                    if (manager == null) {
                        pending.reject("clipboard.write is unavailable.")
                        return@runOnMain
                    }
                    manager.setPrimaryClip(ClipData.newPlainText("marino", content))
                    pending.resolve(null)
                } catch (exception: Exception) {
                    Log.w("marino", "clipboard.write failed", exception)
                    pending.reject("clipboard.write is unavailable.")
                }
            }
            return pending
        }

        fun read(): JsThenable {
            val pending = promise() ?: return unavailable("read")
            runOnMain {
                if (activity.isFinishing || activity.isDestroyed) {
                    pending.reject("clipboard.read is unavailable.")
                    return@runOnMain
                }
                try {
                    val manager = activity.getSystemService(ClipboardManager::class.java)
                    val clip = manager?.primaryClip
                    if (manager == null) {
                        pending.reject("clipboard.read is unavailable.")
                        return@runOnMain
                    }
                    if (clip == null || clip.itemCount == 0) {
                        pending.resolve("")
                        return@runOnMain
                    }
                    val text = clip.getItemAt(0).coerceToText(activity)?.toString() ?: ""
                    pending.resolve(text)
                } catch (exception: Exception) {
                    Log.w("marino", "clipboard.read failed", exception)
                    pending.reject("clipboard.read is unavailable.")
                }
            }
            return pending
        }
    }
}
