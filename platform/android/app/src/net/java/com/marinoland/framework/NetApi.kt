package com.marinoland.framework

import org.mozilla.javascript.Function
import org.mozilla.javascript.Scriptable

class NetApi {
    private val limit = 64 * 1024
    var url: String = ""
    private var messageHandler: Function? = null
    private var closeHandler: Function? = null

    fun attach(scope: Scriptable) {
        this.scope = scope
    }

    fun host(port: Any?) {
        url = "ws://127.0.0.1:$port"
    }

    fun join(address: Any?) {
        url = address as? String ?: ""
    }

    fun send(text: Any?) {
        val message = text as? String
            ?: throw IllegalArgumentException("Net message must be a string.")
        if (message.toByteArray(Charsets.UTF_8).size > limit) {
            throw IllegalArgumentException("Net message exceeds 64 KB.")
        }
    }

    fun onMessage(handler: Any?) {
        messageHandler = handler as? Function
    }

    fun onClose(handler: Any?) {
        closeHandler = handler as? Function
    }

    private var scope: Scriptable? = null
}
