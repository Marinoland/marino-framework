package com.marinoland.framework

import android.app.Activity
import android.app.AlertDialog
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Shader
import android.text.Editable
import android.text.InputType
import android.text.TextWatcher
import android.view.MotionEvent
import android.view.View
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.TextView

internal object ColorPicker {
    fun show(activity: Activity, initial: String, deliver: (String?) -> Unit) {
        val hsv = FloatArray(3)
        Color.colorToHSV(parseHex(initial), hsv)
        var updating = false
        val square = SquareView(activity)
        val hueBar = HueView(activity)
        val preview = View(activity)
        val hex = EditText(activity).apply {
            inputType = InputType.TYPE_CLASS_TEXT
            setSingleLine()
            hint = "#000000"
        }
        val channels = Array(3) {
            EditText(activity).apply {
                inputType = InputType.TYPE_CLASS_NUMBER
                setSingleLine()
            }
        }
        fun currentColor(): Int = Color.HSVToColor(floatArrayOf(hsv[0], hsv[1], hsv[2]))
        fun paint() {
            updating = true
            val color = currentColor()
            square.hue = hsv[0]
            square.saturation = hsv[1]
            square.value = hsv[2]
            square.invalidate()
            hueBar.hue = hsv[0]
            hueBar.invalidate()
            preview.setBackgroundColor(color)
            val text = hexOf(color)
            if (hex.text?.toString() != text) hex.setText(text)
            val red = Color.red(color).toString()
            val green = Color.green(color).toString()
            val blue = Color.blue(color).toString()
            if (channels[0].text?.toString() != red) channels[0].setText(red)
            if (channels[1].text?.toString() != green) channels[1].setText(green)
            if (channels[2].text?.toString() != blue) channels[2].setText(blue)
            updating = false
        }
        fun apply(color: Int) {
            Color.colorToHSV(color, hsv)
            paint()
        }
        square.onChanged = { saturation, value ->
            hsv[1] = saturation
            hsv[2] = value
            paint()
        }
        hueBar.onChanged = { hue ->
            hsv[0] = hue
            paint()
        }
        hex.addTextChangedListener(object : TextWatcher {
            override fun beforeTextChanged(s: CharSequence?, start: Int, count: Int, after: Int) {}
            override fun onTextChanged(s: CharSequence?, start: Int, before: Int, count: Int) {}
            override fun afterTextChanged(s: Editable?) {
                if (updating) return
                val color = parseHexOrNull(s?.toString() ?: return) ?: return
                apply(color)
            }
        })
        channels.forEach { field ->
            field.addTextChangedListener(object : TextWatcher {
                override fun beforeTextChanged(s: CharSequence?, start: Int, count: Int, after: Int) {}
                override fun onTextChanged(s: CharSequence?, start: Int, before: Int, count: Int) {}
                override fun afterTextChanged(s: Editable?) {
                    if (updating) return
                    val numbers = channels.map { it.text?.toString()?.toIntOrNull() }
                    if (numbers.any { it == null || it !in 0..255 }) return
                    apply(Color.rgb(numbers[0]!!, numbers[1]!!, numbers[2]!!))
                }
            })
        }
        val density = activity.resources.displayMetrics.density
        fun dp(value: Int) = (value * density).toInt()
        val stage = LinearLayout(activity).apply {
            orientation = LinearLayout.HORIZONTAL
            addView(square, LinearLayout.LayoutParams(dp(196), dp(196)))
            addView(hueBar, LinearLayout.LayoutParams(dp(20), dp(196)).apply {
                marginStart = dp(12)
            })
        }
        val channelRow = LinearLayout(activity).apply {
            orientation = LinearLayout.HORIZONTAL
            val names = arrayOf("R", "G", "B")
            names.forEachIndexed { index, name ->
                addView(TextView(activity).apply {
                    text = name
                    setPadding(if (index == 0) 0 else dp(8), 0, dp(4), 0)
                })
                addView(channels[index], LinearLayout.LayoutParams(dp(56), LinearLayout.LayoutParams.WRAP_CONTENT))
            }
        }
        val root = LinearLayout(activity).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(8), dp(20), dp(4))
            addView(stage)
            addView(preview, LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(36)
            ).apply { topMargin = dp(12) })
            addView(labeled(activity, "Hex", hex), LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { topMargin = dp(8) })
            addView(channelRow, LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { topMargin = dp(8) })
        }
        var settled = false
        fun finish(dialog: AlertDialog, value: String?) {
            if (settled) return
            settled = true
            deliver(value)
            dialog.dismiss()
        }
        val dialog = AlertDialog.Builder(activity)
            .setTitle("Pick a Color")
            .setView(root)
            .setPositiveButton("OK", null)
            .setNegativeButton("Cancel") { dialog, _ ->
                finish(dialog as AlertDialog, null)
            }
            .setOnCancelListener { dialog ->
                finish(dialog as AlertDialog, null)
            }
            .create()
        dialog.setOnShowListener {
            dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener {
                finish(dialog, hexOf(currentColor()))
            }
        }
        paint()
        dialog.show()
    }

    private fun labeled(activity: Activity, name: String, field: EditText): LinearLayout =
        LinearLayout(activity).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = android.view.Gravity.CENTER_VERTICAL
            addView(TextView(activity).apply {
                text = name
                setPadding(0, 0, (8 * activity.resources.displayMetrics.density).toInt(), 0)
            })
            addView(field, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        }

    private fun parseHex(text: String): Int = parseHexOrNull(text) ?: Color.BLACK

    private fun parseHexOrNull(text: String): Int? {
        val value = text.trim()
        if (value.length != 7 || value[0] != '#') return null
        val rgb = value.substring(1).toIntOrNull(16) ?: return null
        return Color.rgb((rgb shr 16) and 255, (rgb shr 8) and 255, rgb and 255)
    }

    private fun hexOf(color: Int): String =
        String.format("#%02x%02x%02x", Color.red(color), Color.green(color), Color.blue(color))

    private class SquareView(activity: Activity) : View(activity) {
        var hue = 0f
        var saturation = 1f
        var value = 1f
        var onChanged: ((Float, Float) -> Unit)? = null
        private val paint = Paint(Paint.ANTI_ALIAS_FLAG)

        init {
            contentDescription = "Saturation and brightness"
        }

        override fun onDraw(canvas: Canvas) {
            val width = width.toFloat()
            val height = height.toFloat()
            if (width <= 0f || height <= 0f) return
            val hueColor = Color.HSVToColor(floatArrayOf(hue, 1f, 1f))
            paint.style = Paint.Style.FILL
            paint.shader = LinearGradient(0f, 0f, width, 0f, Color.WHITE, hueColor, Shader.TileMode.CLAMP)
            canvas.drawRect(0f, 0f, width, height, paint)
            paint.shader = LinearGradient(
                0f, 0f, 0f, height, Color.TRANSPARENT, Color.BLACK, Shader.TileMode.CLAMP
            )
            canvas.drawRect(0f, 0f, width, height, paint)
            paint.shader = null
            paint.style = Paint.Style.STROKE
            paint.strokeWidth = resources.displayMetrics.density * 2f
            paint.color = if (value > 0.6f && saturation < 0.4f) Color.BLACK else Color.WHITE
            canvas.drawCircle(saturation * width, (1f - value) * height, 6f * resources.displayMetrics.density, paint)
        }

        override fun onTouchEvent(event: MotionEvent): Boolean {
            if (event.actionMasked != MotionEvent.ACTION_DOWN &&
                event.actionMasked != MotionEvent.ACTION_MOVE) {
                return super.onTouchEvent(event)
            }
            val nextSaturation = (event.x / width).coerceIn(0f, 1f)
            val nextValue = (1f - event.y / height).coerceIn(0f, 1f)
            saturation = nextSaturation
            value = nextValue
            parent?.requestDisallowInterceptTouchEvent(true)
            onChanged?.invoke(nextSaturation, nextValue)
            return true
        }
    }

    private class HueView(activity: Activity) : View(activity) {
        var hue = 0f
        var onChanged: ((Float) -> Unit)? = null
        private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
        private val colors = intArrayOf(
            Color.RED, Color.YELLOW, Color.GREEN, Color.CYAN, Color.BLUE, Color.MAGENTA, Color.RED
        )

        init {
            contentDescription = "Hue"
        }

        override fun onDraw(canvas: Canvas) {
            val width = width.toFloat()
            val height = height.toFloat()
            if (width <= 0f || height <= 0f) return
            paint.style = Paint.Style.FILL
            paint.shader = LinearGradient(0f, 0f, 0f, height, colors, null, Shader.TileMode.CLAMP)
            canvas.drawRect(0f, 0f, width, height, paint)
            paint.shader = null
            paint.style = Paint.Style.STROKE
            paint.strokeWidth = resources.displayMetrics.density * 2f
            paint.color = Color.WHITE
            val y = (hue / 360f).coerceIn(0f, 1f) * height
            val mark = 3f * resources.displayMetrics.density
            canvas.drawRect(1f, (y - mark).coerceAtLeast(1f), width - 1f, y + mark, paint)
        }

        override fun onTouchEvent(event: MotionEvent): Boolean {
            if (event.actionMasked != MotionEvent.ACTION_DOWN &&
                event.actionMasked != MotionEvent.ACTION_MOVE) {
                return super.onTouchEvent(event)
            }
            val next = ((event.y / height).coerceIn(0f, 1f) * 360f).let {
                if (it >= 360f) 0f else it
            }
            hue = next
            parent?.requestDisallowInterceptTouchEvent(true)
            onChanged?.invoke(next)
            return true
        }
    }
}
