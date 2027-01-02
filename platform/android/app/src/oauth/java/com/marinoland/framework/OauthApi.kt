package com.marinoland.framework

import android.content.Intent
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.util.Base64
import org.mozilla.javascript.Context
import org.mozilla.javascript.Scriptable
import org.mozilla.javascript.ScriptableObject
import org.mozilla.javascript.Undefined
import java.io.BufferedReader
import java.io.InputStreamReader
import java.net.InetSocketAddress
import java.net.ServerSocket
import java.net.SocketTimeoutException
import java.net.URLDecoder
import java.security.SecureRandom
import java.util.concurrent.Executors

class OauthApi(private val activity: MainActivity) : OauthSession {
    private val mainHandler = Handler(Looper.getMainLooper())
    private val executor = Executors.newSingleThreadExecutor()
    private lateinit var scope: Scriptable
    private val gate = Any()
    private var server: ServerSocket? = null
    private var callbackWaiter: JsThenable? = null
    private var callbackTimeout: Runnable? = null

    fun attach(scope: Scriptable) {
        this.scope = scope
    }

    fun random(size: Any?): String {
        val requested = (size as? Number)?.toInt() ?: 32
        val count = requested.coerceIn(32, 64)
        val bytes = ByteArray(count)
        SecureRandom().nextBytes(bytes)
        return Base64.encodeToString(bytes, Base64.URL_SAFE or Base64.NO_WRAP or Base64.NO_PADDING)
    }

    fun begin(): JsThenable {
        val redirect = BuildConfig.OAUTH_REDIRECT_URI
        if (redirect.isNotEmpty()) {
            val pending = newThenable()
            pending.resolve(redirect)
            return pending
        }
        val pending = newThenable()
        executor.execute {
            try {
                closeServer()
                val socket = ServerSocket()
                socket.reuseAddress = true
                socket.bind(InetSocketAddress("127.0.0.1", 0))
                synchronized(gate) { server = socket }
                pending.resolve("http://127.0.0.1:${socket.localPort}/")
            } catch (exception: Exception) {
                pending.reject(exception.message ?: "Could not wait for Google sign-in.")
            }
        }
        return pending
    }

    fun finish(url: Any?): JsThenable = finish(url, null)

    fun finish(url: Any?, ignored: Any?): JsThenable {
        if (BuildConfig.OAUTH_REDIRECT_URI.isNotEmpty()) return finishAppRedirect(url)
        val pending = newThenable()
        val address = asString(url)
        val socket = synchronized(gate) { server }
        if (address.isNullOrEmpty() || socket == null) {
            pending.reject("Google sign-in is not ready.")
            return pending
        }
        mainHandler.post {
            try {
                activity.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(address)))
            } catch (exception: Exception) {
                pending.reject("Could not open the browser for Google sign-in.")
                return@post
            }
            executor.execute {
                try {
                    pending.resolve(acceptCallback(socket))
                } catch (exception: Exception) {
                    pending.reject(messageFor(exception))
                } finally {
                    closeServer()
                }
            }
        }
        return pending
    }

    override fun deliver(uri: Uri) {
        val expected = Uri.parse(BuildConfig.OAUTH_REDIRECT_URI)
        if (expected.scheme.isNullOrEmpty() || uri.scheme != expected.scheme) return
        val waiter = takeWaiter() ?: return
        waiter.resolve(OauthCallback(
            parameter(uri, "code"),
            parameter(uri, "state"),
            parameter(uri, "error"),
            parameter(uri, "picked_file_ids")
        ))
    }

    override fun cancel() {
        takeWaiter()
        closeServer()
    }

    private fun finishAppRedirect(url: Any?): JsThenable {
        val pending = newThenable()
        val address = asString(url)
        if (address.isNullOrEmpty()) {
            pending.reject("Google sign-in is not ready.")
            return pending
        }
        val previous = synchronized(gate) {
            val current = callbackWaiter
            callbackWaiter = pending
            val oldTimeout = callbackTimeout
            val timeout = Runnable {
                val waiter = synchronized(gate) {
                    if (callbackWaiter !== pending) {
                        null
                    } else {
                        callbackWaiter = null
                        callbackTimeout = null
                        pending
                    }
                }
                waiter?.reject("Google sign-in was canceled or timed out.")
            }
            callbackTimeout = timeout
            mainHandler.postDelayed(timeout, 180_000)
            if (oldTimeout != null) mainHandler.removeCallbacks(oldTimeout)
            current
        }
        previous?.reject("Google sign-in was canceled or timed out.")
        mainHandler.post {
            try {
                activity.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(address)))
            } catch (exception: Exception) {
                val waiter = takeWaiter()
                waiter?.reject("Could not open the browser for Google sign-in.")
            }
        }
        return pending
    }

    private fun takeWaiter(): JsThenable? {
        val waiter: JsThenable?
        val timeout: Runnable?
        synchronized(gate) {
            waiter = callbackWaiter
            callbackWaiter = null
            timeout = callbackTimeout
            callbackTimeout = null
        }
        if (timeout != null) mainHandler.removeCallbacks(timeout)
        return waiter
    }

    fun takeResult(): JsThenable {
        val pending = newThenable()
        pending.resolve(null)
        return pending
    }

    private fun acceptCallback(socket: ServerSocket): OauthCallback {
        socket.soTimeout = 180000
        val client = socket.accept()
        client.soTimeout = 10000
        client.use { connection ->
            if (connection.inetAddress?.isLoopbackAddress != true) {
                throw IllegalStateException("Google sign-in was canceled or timed out.")
            }
            val reader = BufferedReader(InputStreamReader(connection.getInputStream(), Charsets.ISO_8859_1))
            val request = reader.readLine() ?: throw IllegalStateException("Google sign-in was canceled or timed out.")
            val path = request.split(" ").getOrNull(1) ?: "/"
            val query = path.substringAfter("?", "")
            val params = linkedMapOf<String, String>()
            if (query.isNotEmpty()) {
                for (part in query.split("&")) {
                    val bits = part.split("=", limit = 2)
                    if (bits.size == 2) {
                        params[decode(bits[0])] = decode(bits[1])
                    }
                }
            }
            val page = "<!DOCTYPE html><html><body><p>Signed in. You can close this window.</p></body></html>"
            val body = page.toByteArray(Charsets.UTF_8)
            val response = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: ${body.size}\r\n\r\n$page"
            connection.getOutputStream().write(response.toByteArray(Charsets.UTF_8))
            connection.getOutputStream().flush()
            return OauthCallback(
                params["code"] ?: "",
                params["state"] ?: "",
                params["error"] ?: "",
                params["picked_file_ids"] ?: ""
            )
        }
    }

    private fun closeServer() {
        val socket = synchronized(gate) {
            val current = server
            server = null
            current
        }
        try {
            socket?.close()
        } catch (ignored: Exception) {
        }
    }

    private fun newThenable(): JsThenable =
        JsThenable(scope, { runnable -> mainHandler.post(runnable) }) { context, result ->
            when (result) {
                is OauthCallback -> {
                    val obj = context.newObject(scope)
                    ScriptableObject.putProperty(obj, "code", result.code)
                    ScriptableObject.putProperty(obj, "state", result.state)
                    ScriptableObject.putProperty(obj, "error", result.error)
                    ScriptableObject.putProperty(obj, "pickedFileIds", result.pickedFileIds)
                    obj
                }
                else -> result
            }
        }

    private fun asString(value: Any?): String? {
        if (value == null || value is Undefined) return null
        val text = Context.toString(value)
        if (text.isNullOrEmpty() || text == "undefined") return null
        return text
    }

    private fun decode(value: String): String = URLDecoder.decode(value, "UTF-8")

    private fun messageFor(exception: Exception): String {
        if (exception is SocketTimeoutException) return "Google sign-in was canceled or timed out."
        return exception.message ?: "Google sign-in was canceled or timed out."
    }

    private fun parameter(uri: Uri, name: String): String {
        uri.getQueryParameter(name)?.let { return it }
        val fragment = uri.encodedFragment ?: return ""
        for (part in fragment.split("&")) {
            val bits = part.split("=", limit = 2)
            if (bits.size == 2 && decode(bits[0]) == name) return decode(bits[1])
        }
        return ""
    }

    private data class OauthCallback(
        val code: String,
        val state: String,
        val error: String,
        val pickedFileIds: String
    )
}
