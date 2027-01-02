package com.marinoland.framework

import android.content.Context
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.ArrayAdapter
import android.widget.TextView

internal data class OptionPalette(
    val background: Int?,
    val foreground: Int?,
    val dropdownForeground: Int? = foreground
)

internal class ColoredOptionAdapter(
    context: Context,
    resource: Int,
    items: List<String>,
    private val palette: OptionPalette
) : ArrayAdapter<String>(context, resource, items) {
    override fun getView(position: Int, convertView: View?, parent: ViewGroup): View =
        paint(super.getView(position, convertView, parent), dropdown = false)

    override fun getDropDownView(position: Int, convertView: View?, parent: ViewGroup): View =
        paint(super.getDropDownView(position, convertView, parent), dropdown = true)

    private fun paint(view: View, dropdown: Boolean): View {
        if (view is TextView) {
            val ink = if (dropdown) palette.dropdownForeground else palette.foreground
            ink?.let(view::setTextColor)
            if (dropdown) {
                palette.background?.let(view::setBackgroundColor)
                val density = view.resources.displayMetrics.density
                val padH = (16 * density).toInt()
                val padV = (14 * density).toInt()
                view.setPadding(padH, padV, padH, padV)
                view.minHeight = (48 * density).toInt()
                view.includeFontPadding = true
                view.gravity = Gravity.CENTER_VERTICAL or Gravity.START
                // The platform dropdown row is a fixed ~48dp. Padding on that
                // height clips descenders, so the row has to grow with the text.
                view.layoutParams?.let { params ->
                    params.height = ViewGroup.LayoutParams.WRAP_CONTENT
                }
            }
        }
        return view
    }
}
