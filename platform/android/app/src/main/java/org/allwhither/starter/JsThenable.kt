package org.allwhither.starter

import android.util.Log
import org.mozilla.javascript.Context
import org.mozilla.javascript.Function
import org.mozilla.javascript.NativeJavaObject
import org.mozilla.javascript.Scriptable

// Host operations settle on a background thread. Scripts chain with
// then/catch and may return another thenable from a callback, matching the
// promise shape used by the other hosts.
class JsThenable(
    private val scope: Scriptable,
    private val post: (Runnable) -> Unit,
    private val present: (Context, Any?) -> Any?
) {
    private val lock = Any()
    private var settled = false
    private var failed = false
    private var value: Any? = null
    private val waiters = mutableListOf<(Context) -> Unit>()

    fun resolve(result: Any?) = settle(false, result)

    fun reject(message: String) = settle(true, message)

    fun then(onFulfilled: Any?): JsThenable = then(onFulfilled, null)

    fun then(onFulfilled: Any?, onRejected: Any?): JsThenable {
        val next = chained()
        val fulfilled = onFulfilled as? Function
        val rejected = onRejected as? Function
        listen { context ->
            try {
                if (failed) {
                    if (rejected != null) {
                        next.adopt(rejected.call(context, scope, scope, arrayOf(failureText())))
                    } else {
                        next.reject(failureText())
                    }
                } else if (fulfilled != null) {
                    val argument = present(context, value)
                    next.adopt(fulfilled.call(context, scope, scope, arrayOf(argument)))
                } else {
                    next.resolve(present(context, value))
                }
            } catch (exception: Exception) {
                Log.w("allwhither", "JavaScript callback failed", exception)
                next.reject(exception.message ?: "JavaScript callback failed.")
            }
        }
        return next
    }

    fun `catch`(onRejected: Any?): JsThenable = then(null, onRejected)

    private fun chained(): JsThenable = JsThenable(scope, post) { _, raw -> raw }

    private fun adopt(returned: Any?) {
        var candidate = returned
        while (candidate is NativeJavaObject) {
            val unwrapped = candidate.unwrap()
            if (unwrapped === candidate) break
            candidate = unwrapped
        }
        val thenable = candidate as? JsThenable
        if (thenable != null) {
            if (thenable === this) {
                reject("A thenable cannot wait on itself.")
                return
            }
            thenable.forwardTo(this)
            return
        }
        resolve(returned)
    }

    private fun forwardTo(target: JsThenable) {
        listen { context ->
            try {
                if (failed) {
                    target.reject(failureText())
                } else {
                    target.resolve(present(context, value))
                }
            } catch (exception: Exception) {
                Log.w("allwhither", "JavaScript callback failed", exception)
                target.reject(exception.message ?: "JavaScript callback failed.")
            }
        }
    }

    private fun failureText(): String = value as? String ?: "The operation failed."

    private fun settle(isFailure: Boolean, result: Any?) {
        val jobs = synchronized(lock) {
            if (settled) return
            settled = true
            failed = isFailure
            value = result
            val copy = waiters.toList()
            waiters.clear()
            copy
        }
        if (jobs.isEmpty()) return
        post { run(jobs) }
    }

    private fun listen(job: (Context) -> Unit) {
        val ready = synchronized(lock) {
            if (!settled) {
                waiters.add(job)
                false
            } else {
                true
            }
        }
        if (ready) post { run(listOf(job)) }
    }

    private fun run(jobs: List<(Context) -> Unit>) {
        val context = enterJavaScript()
        try {
            for (job in jobs) {
                job(context)
            }
        } finally {
            Context.exit()
        }
    }
}
