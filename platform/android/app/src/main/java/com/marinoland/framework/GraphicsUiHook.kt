package com.marinoland.framework

import android.widget.LinearLayout
import org.json.JSONObject

internal fun interface GraphicsUiMount {
    fun mount(
        activity: MainActivity,
        controlId: String,
        control: JSONObject,
        parent: LinearLayout,
        background: Int
    )
}

internal object GraphicsUiHook {
    var mount: GraphicsUiMount? = null
}
