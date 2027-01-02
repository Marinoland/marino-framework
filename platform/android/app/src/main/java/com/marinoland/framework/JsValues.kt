package com.marinoland.framework

import org.mozilla.javascript.NativeJavaObject
import org.mozilla.javascript.Scriptable
import org.mozilla.javascript.Undefined

internal fun jsString(value: Any?): String? {
    if (value == null || value === Scriptable.NOT_FOUND || value is Undefined) {
        return null
    }
    if (value is String) return value
    if (value is CharSequence) return value.toString()
    if (value is NativeJavaObject) {
        val unwrapped = value.unwrap()
        return if (unwrapped === value) null else jsString(unwrapped)
    }
    // NativeString is package-private, so match it by name. Its toString is the text.
    val typeName = value.javaClass.name
    if (typeName == "org.mozilla.javascript.NativeString" ||
        typeName == "org.mozilla.javascript.ConsString"
    ) {
        return value.toString()
    }
    return null
}
