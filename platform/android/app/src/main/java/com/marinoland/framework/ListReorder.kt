package com.marinoland.framework

import android.graphics.Canvas
import android.graphics.Color
import android.graphics.ColorFilter
import android.graphics.Paint
import android.graphics.PixelFormat
import android.graphics.drawable.Drawable
import android.view.MotionEvent
import android.view.View
import android.widget.AdapterView
import android.widget.ArrayAdapter
import android.widget.ListView
import android.widget.TextView
import java.util.WeakHashMap

internal class ListReorderState {
    var armed = false
    var tracking = false
    var source = -1
    var mark = -1
    var place = ""
    var pressX = 0f
    var pressY = 0f
    var lastY = 0f
    var lastKey = ""
    var scroll: Runnable? = null
}

internal object ListReorder {
    private val states = WeakHashMap<ListView, ListReorderState>()

    fun track(list: ListView): ListReorderState =
        states.getOrPut(list) { ListReorderState() }

    fun state(list: ListView): ListReorderState? = states[list]

    fun tracked(list: ListView): Boolean = states.containsKey(list)

    fun rebind(list: ListView) {
        val mark = states[list] ?: return
        val first = list.firstVisiblePosition
        for (index in 0 until list.childCount) {
            paint(list.getChildAt(index), first + index, mark)
        }
    }

    fun setMark(list: ListView, index: Int, place: String) {
        val mark = states[list] ?: return
        mark.mark = index
        mark.place = place
        rebind(list)
    }

    fun setSource(list: ListView, index: Int) {
        val mark = states[list] ?: return
        mark.source = index
        rebind(list)
    }

    fun paint(view: View, position: Int, mark: ListReorderState) {
        view.alpha = if (mark.armed && position == mark.source) 0.45f else 1f
        val show = position == mark.mark && mark.place.isNotEmpty()
        if (!show) {
            if (view.foreground is DropMarkDrawable) view.foreground = null
            return
        }
        val density = view.resources.displayMetrics.density
        val thickness = (3 * density).toInt().coerceAtLeast(2)
        view.foreground = DropMarkDrawable(mark.place, Color.parseColor("#62A0EA"), thickness)
    }

    fun onTouch(
        list: ListView,
        event: MotionEvent,
        controlId: String,
        runtime: JavaScriptActionRuntime
    ): Boolean {
        val mark = state(list) ?: return false
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                mark.tracking = true
                mark.armed = false
                mark.pressX = event.x
                mark.pressY = event.y
                mark.lastY = event.y
                mark.source = list.pointToPosition(event.x.toInt(), event.y.toInt())
                mark.lastKey = ""
                list.parent?.requestDisallowInterceptTouchEvent(true)
                return false
            }
            MotionEvent.ACTION_MOVE -> {
                if (!mark.tracking) return false
                val dx = event.x - mark.pressX
                val dy = event.y - mark.pressY
                mark.lastY = event.y
                if (!mark.armed) {
                    if (dx * dx + dy * dy < 64f) return false
                    if (mark.source == AdapterView.INVALID_POSITION) return false
                    if (!runtime.invoke(controlId, "reorder", mark.source, mark.source, "start")) {
                        mark.tracking = false
                        return false
                    }
                    mark.armed = true
                    rebind(list)
                    startScroll(list, controlId, runtime)
                }
                report(list, mark, event.x, event.y, controlId, runtime)
                return true
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                val cancel = event.actionMasked == MotionEvent.ACTION_CANCEL
                val armed = mark.armed
                stop(list, mark)
                if (!armed) return false
                runtime.invoke(
                    controlId,
                    "reorder",
                    mark.source,
                    -1,
                    if (cancel) "cancel" else "drop"
                )
                return true
            }
        }
        return false
    }

    fun cancel(list: ListView, controlId: String, runtime: JavaScriptActionRuntime) {
        val mark = state(list) ?: return
        if (!mark.armed) return
        val source = mark.source
        stop(list, mark)
        runtime.invoke(controlId, "reorder", source, -1, "cancel")
    }

    private fun stop(list: ListView, mark: ListReorderState) {
        mark.scroll?.let { list.removeCallbacks(it) }
        mark.scroll = null
        mark.tracking = false
        mark.armed = false
        mark.mark = -1
        mark.place = ""
        rebind(list)
    }

    private fun startScroll(
        list: ListView,
        controlId: String,
        runtime: JavaScriptActionRuntime
    ) {
        val mark = state(list) ?: return
        val tick = object : Runnable {
            override fun run() {
                val current = state(list) ?: return
                if (!current.armed) return
                val density = list.resources.displayMetrics.density
                val edge = 24f * density
                val step = (12f * density).toInt().coerceAtLeast(1)
                val delta = when {
                    current.lastY < edge -> -step
                    current.lastY > list.height - edge -> step
                    else -> 0
                }
                if (delta == 0) return
                list.scrollListBy(delta)
                report(list, current, list.width / 2f, current.lastY, controlId, runtime)
                list.postDelayed(this, 50)
            }
        }
        mark.scroll = tick
        list.postDelayed(tick, 50)
    }

    private fun report(
        list: ListView,
        mark: ListReorderState,
        x: Float,
        y: Float,
        controlId: String,
        runtime: JavaScriptActionRuntime
    ) {
        val hit = placeAt(list, x, y) ?: return
        val key = "${hit.first}:${hit.second}"
        if (key == mark.lastKey) return
        mark.lastKey = key
        runtime.invoke(controlId, "reorder", mark.source, hit.first, hit.second)
    }

    private fun placeAt(list: ListView, x: Float, y: Float): Pair<Int, String>? {
        val count = list.adapter?.count ?: 0
        if (count == 0) return null
        val position = list.pointToPosition(x.toInt(), y.toInt())
        if (position == AdapterView.INVALID_POSITION) {
            val first = list.getChildAt(0)
            return if (first != null && y < first.top + first.height / 2f) {
                list.firstVisiblePosition to "before"
            } else {
                (count - 1) to "after"
            }
        }
        val child = list.getChildAt(position - list.firstVisiblePosition)
        if (child == null || child.height <= 0) return position to "into"
        val fraction = (y - child.top) / child.height.toFloat()
        val place = when {
            fraction < 0.28f -> "before"
            fraction > 0.72f -> "after"
            else -> "into"
        }
        return position to place
    }
}

internal class DropMarkDrawable(
    private val place: String,
    color: Int,
    private val thickness: Int
) : Drawable() {
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        this.color = color
        style = Paint.Style.FILL
    }

    override fun draw(canvas: Canvas) {
        val area = bounds
        when (place) {
            "before" -> canvas.drawRect(
                area.left.toFloat(),
                area.top.toFloat(),
                area.right.toFloat(),
                (area.top + thickness).toFloat(),
                paint
            )
            "after" -> canvas.drawRect(
                area.left.toFloat(),
                (area.bottom - thickness).toFloat(),
                area.right.toFloat(),
                area.bottom.toFloat(),
                paint
            )
            "into" -> {
                paint.style = Paint.Style.STROKE
                paint.strokeWidth = thickness.toFloat()
                val inset = thickness / 2f
                canvas.drawRect(
                    area.left + inset,
                    area.top + inset,
                    area.right - inset,
                    area.bottom - inset,
                    paint
                )
                paint.style = Paint.Style.FILL
            }
        }
    }

    override fun setAlpha(alpha: Int) {
        paint.alpha = alpha
    }

    override fun setColorFilter(colorFilter: ColorFilter?) {
        paint.colorFilter = colorFilter
    }

    @Deprecated("Deprecated in Java")
    override fun getOpacity(): Int = PixelFormat.TRANSLUCENT
}

internal class ReorderArrayAdapter(
    context: android.content.Context,
    items: List<String>,
    private val palette: OptionPalette?
) : ArrayAdapter<String>(context, android.R.layout.simple_list_item_activated_1, items) {
    override fun getView(position: Int, convertView: View?, parent: android.view.ViewGroup): View {
        val view = super.getView(position, convertView, parent)
        if (view is TextView) palette?.foreground?.let(view::setTextColor)
        val list = parent as? ListView
        val mark = list?.let { ListReorder.state(it) }
        if (list != null && mark != null) ListReorder.paint(view, position, mark)
        return view
    }
}
