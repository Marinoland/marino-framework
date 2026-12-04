package org.allwhither.starter

import android.app.AlertDialog
import android.os.Handler
import android.os.Looper
import android.util.Log
import org.mozilla.javascript.Context
import org.mozilla.javascript.Function
import org.mozilla.javascript.RhinoException
import org.mozilla.javascript.Scriptable
import org.mozilla.javascript.Undefined

class NativeApi(private val activity: MainActivity) {
    val http = HttpClientApi()
    val file = FileApi(activity)
    val crypto = CryptoApi()
    val oauth = OauthApi(activity)
    val sound = SoundApi()
    private val keyHandlers = mutableListOf<Function>()
    private val mainHandler = Handler(Looper.getMainLooper())
    private lateinit var scope: Scriptable
    private val readyHandlers = mutableListOf<Function>()
    private var readyNotified = false

    fun attach(scope: Scriptable) {
        this.scope = scope
        http.attach(scope)
        file.attach(scope)
        crypto.attach(scope)
        oauth.attach(scope)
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
            Log.w("allwhither", "JavaScript startup failed", exception)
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
                Log.w("allwhither", "JavaScript back handler failed", exception)
                messageBox("Script", "JavaScript back handler failed: ${exception.message}")
                true
            } finally {
                Context.exit()
            }
        }
    }

    fun encrypt(plaintext: Any?, password: Any?): Any = crypto.encrypt(plaintext, password)
    fun decrypt(ciphertext: Any?, password: Any?): Any = crypto.decrypt(ciphertext, password)

    fun platform(): String = "android"

    fun setBusy(message: Any?) {
        activity.setServerBusy(jsText(message).trim())
    }

    fun messageBox(title: Any?) {
        presentMessageBox(title, null, false)
    }

    fun messageBox(title: Any?, message: Any?) {
        presentMessageBox(title, message, true)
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
}
