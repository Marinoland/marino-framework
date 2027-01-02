package com.marinoland.framework

import android.view.ViewGroup
import android.widget.LinearLayout

internal object GraphicsUi {
    fun install() {
        GraphicsUiHook.mount = GraphicsUiMount { activity, controlId, control, parent, background ->
            val host = activity.graphicsHost
                ?: throw IllegalStateException("Graphics is unavailable.")
            val scene = if (control.has("scene")) control.optString("scene", "") else ""
            val surface = host.createView(controlId, background, scene.ifEmpty { null })
            parent.addView(surface, LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT
            ))
        }
    }
}
