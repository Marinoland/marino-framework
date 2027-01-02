package com.marinoland.framework

import android.app.Activity
import android.app.ActivityManager
import android.graphics.BitmapFactory
import android.graphics.Color
import android.os.Build
import android.util.Base64
import android.view.MenuItem
import android.view.View
import android.view.ViewGroup
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.EditText
import android.widget.ImageButton
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ListView
import android.widget.RadioButton
import android.widget.RadioGroup
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.Spinner
import android.widget.TextView
import org.json.JSONArray
import org.json.JSONException
import org.json.JSONObject
import org.mozilla.javascript.Function
import org.mozilla.javascript.NativeArray
import org.mozilla.javascript.NativeJavaObject
import org.mozilla.javascript.Scriptable
import org.mozilla.javascript.ScriptableObject
import org.mozilla.javascript.Undefined
import java.util.WeakHashMap

class UiDom(
    private val activity: Activity,
    private val controls: JSONObject,
    private val status: TextView?
) {
    private val elements = mutableMapOf<String, View>()
    private val pendingVisibility = linkedMapOf<String, Boolean>()
    private val pendingCenteredParents = linkedSetOf<LinearLayout>()
    private var layoutSuspendCount = 0
    private var applyingVisibilityBatch = false
    private val menuGroups = mutableMapOf<String, MutableList<MenuItem>>()
    private val menuCommands = mutableMapOf<String, MutableList<MenuItem>>()
    private val mutatedText = mutableSetOf<String>()
    private var actionOpen = false
    var viKeys: Boolean = false
        private set
    private val plainKeyIds = mutableSetOf<String>()
    private var mountParent: LinearLayout? = null
    private var renderer: ControlRenderer? = null

    fun register(id: String, view: View) {
        elements[id] = view
    }

    fun registerMenuItem(group: String, item: MenuItem) {
        menuGroups.getOrPut(group) { mutableListOf() }.add(item)
    }

    fun registerMenuCommand(text: String, item: MenuItem) {
        menuCommands.getOrPut(text) { mutableListOf() }.add(item)
    }

    fun setMenuEnabled(text: String, enabled: Boolean) {
        val items = menuCommands[text] ?: return
        for (item in items) item.isEnabled = enabled
    }

    fun setMenuChoice(group: String, text: String) {
        val items = menuGroups[group] ?: return
        if (items.none { it.title == text }) return
        for (item in items) item.isChecked = item.title == text
    }

    internal fun attach(parent: LinearLayout, controlRenderer: ControlRenderer) {
        mountParent = parent
        renderer = controlRenderer
    }

    fun isRegistered(id: String): Boolean = elements.containsKey(id)

    fun getText(id: String): String {
        val control = definition(id)
        if (control.getString("type") == "label" || control.getString("type") == "button") {
            return findView<TextView>(id)?.text?.toString() ?: ""
        }
        val type = control.getString("type")
        if (type == "checkbox") return findView<android.widget.CheckBox>(id)?.text?.toString() ?: ""
        return findViews<TextView>(element(id))
            .firstOrNull { it !is EditText }
            ?.text?.toString()
            ?: control.optString("label", "")
    }

    fun beginAction() {
        mutatedText.clear()
        actionOpen = true
    }

    fun endAction() {
        actionOpen = false
    }

    fun finishClick(id: String) {
        actionOpen = false
        val control = controls.optJSONObject(id) ?: return
        if (control.optString("type") != "button") return
        if (control.optString("icon").isNotEmpty()) return
        if (mutatedText.contains(id)) return
        findView<Button>(id)?.text = control.optString("clickedText")
    }

    fun setIcon(id: String, name: Any?) {
        if (name !is String) {
            throw IllegalArgumentException("setIcon requires a control id and an icon name.")
        }
        val control = definition(id)
        if (control.optString("type") == "button") {
            val image = findView<ImageButton>(id)
                ?: throw IllegalArgumentException("Control '$id' does not display an icon.")
            val controlRenderer = renderer
                ?: throw IllegalArgumentException("The window is not ready.")
            controlRenderer.setButtonIcon(image, name)
            return
        }
        if (control.optString("type") != "group") {
            throw IllegalArgumentException("Control '$id' does not display an icon.")
        }
        val controlRenderer = renderer
            ?: throw IllegalArgumentException("The window is not ready.")
        controlRenderer.setGroupIcon(element(id), name)
    }

    fun setBackground(id: String, color: Any?) = paintChannel(id, color, background = true)

    fun setForeground(id: String, color: Any?) = paintChannel(id, color, background = false)

    private fun paintChannel(id: String, color: Any?, background: Boolean) {
        val usage = if (background) {
            "setBackground requires a control id and a #RRGGBB color."
        } else {
            "setForeground requires a control id and a #RRGGBB color."
        }
        if (color !is String) throw IllegalArgumentException(usage)
        val parsed = when {
            color.isEmpty() -> null
            color.matches(Regex("#[0-9A-Fa-f]{6}")) -> Color.parseColor(color)
            else -> throw IllegalArgumentException("Color must be #RRGGBB.")
        }
        val view = element(id)
        val controlRenderer = renderer
            ?: throw IllegalArgumentException("The window is not ready.")
        if (background) {
            controlRenderer.overlayColor(view, updateBackground = true, background = parsed,
                updateForeground = false, foreground = null)
        } else {
            controlRenderer.overlayColor(view, updateBackground = false, background = null,
                updateForeground = true, foreground = parsed)
        }
    }

    fun setImage(id: String, data: String?) {
        val type = definition(id).optString("type")
        val view = findViews<ImageView>(element(id)).firstOrNull { it !is ImageButton }
        if (type != "image" || view == null) {
            throw IllegalArgumentException("Control '$id' does not display an image.")
        }
        val text = data?.trim().orEmpty()
        if (text.isEmpty()) {
            view.setImageDrawable(null)
            return
        }
        val bytes = try {
            imageBytes(text)
        } catch (error: IllegalArgumentException) {
            throw IllegalArgumentException("image must be a JPEG, PNG, or GIF file.")
        }
        val bitmap = BitmapFactory.decodeByteArray(bytes, 0, bytes.size)
            ?: throw IllegalArgumentException("image must be a JPEG, PNG, or GIF file.")
        view.setImageBitmap(bitmap)
    }

    fun setWireframe(id: String, json: String?) {
        val type = definition(id).optString("type")
        val view = findViews<WireframeView>(element(id)).firstOrNull()
        if (type != "wireframe" || view == null) {
            throw IllegalArgumentException("Control '$id' does not display a wireframe.")
        }
        val picture = parseWireframe(json)
        view.canvasWidth = picture.width
        view.canvasHeight = picture.height
        view.boxes = picture.boxes
        view.invalidate()
    }

    private data class WirePicture(val width: Float, val height: Float, val boxes: List<WireBox>)

    private fun parseWireframe(json: String?): WirePicture {
        val text = json?.trim().orEmpty()
        if (text.isEmpty()) return WirePicture(800f, 600f, emptyList())
        val root = try {
            JSONObject(text)
        } catch (error: JSONException) {
            throw IllegalArgumentException("setWireframe requires a JSON picture.")
        }
        if (root.has("boxes") && root.opt("boxes") !is JSONArray) {
            throw IllegalArgumentException("setWireframe requires a JSON picture.")
        }
        val source = root.optJSONArray("boxes")
        val boxes = mutableListOf<WireBox>()
        if (source != null) {
            for (index in 0 until source.length()) {
                if (boxes.size >= 400) break
                val box = source.optJSONObject(index) ?: continue
                if (!box.has("x") || !box.has("y") || !box.has("w") || !box.has("h")) continue
                val x = box.optDouble("x")
                val y = box.optDouble("y")
                val w = box.optDouble("w")
                val h = box.optDouble("h")
                if (!x.isFinite() || !y.isFinite() || !w.isFinite() || !h.isFinite()) continue
                if (w <= 0.0 || h <= 0.0 || w > 100000.0 || h > 100000.0) continue
                var label = box.optString("text", "")
                if (label.length > 80) label = label.substring(0, 80)
                boxes.add(WireBox(x.toFloat(), y.toFloat(), w.toFloat(), h.toFloat(), label, box.optBoolean("hot", false)))
            }
        }
        return WirePicture(wireCanvas(root, "width"), wireCanvas(root, "height"), boxes)
    }

    private fun wireCanvas(root: JSONObject, name: String): Float {
        if (!root.has(name)) return 800f
        val number = root.optDouble(name)
        return if (number.isFinite() && number > 0.0 && number <= 100000.0) number.toFloat() else 800f
    }

    private fun imageBytes(data: String): ByteArray {
        var payload = data.trim()
        val marker = payload.indexOf("base64,")
        if (payload.startsWith("data:") && marker >= 0) payload = payload.substring(marker + 7)
        return Base64.decode(payload, Base64.DEFAULT)
    }

    fun setText(id: String, text: String) {
        val type = definition(id).getString("type")
        if (actionOpen) mutatedText.add(id)
        if (type == "button" && definition(id).optString("icon").isNotEmpty()) {
            val image = findView<ImageButton>(id)
                ?: throw IllegalArgumentException("Control '$id' has no text.")
            image.contentDescription = text
            if (Build.VERSION.SDK_INT >= 26) image.tooltipText = text
            return
        }
        if (type == "label" || type == "button") {
            val target = if (type == "button") findView<Button>(id) else findView<TextView>(id)
            (target ?: throw IllegalArgumentException("Control '$id' has no text.")).text = text
            return
        }
        val caption = findViews<TextView>(element(id))
            .firstOrNull { it !is EditText }
            ?: throw IllegalArgumentException("Control '$id' does not expose writable text.")
        caption.text = text
    }

    fun getValue(id: String): String? {
        val root = element(id)
        val control = definition(id)
        return when (control.getString("type")) {
            "textField", "textArea" -> findViews<EditText>(root).firstOrNull()?.text?.toString()
            "comboBox" -> findViews<Spinner>(root).firstOrNull()?.selectedItem?.toString()
            "list" -> findViews<ListView>(root).firstOrNull()?.let { list ->
                val position = list.checkedItemPosition
                if (position < 0) null else list.adapter?.getItem(position)?.toString()
            }
            "slider" -> findViews<SeekBar>(root).firstOrNull()?.progress?.let {
                (it + control.getInt("min")).toString()
            }
            "radioGroup" -> findViews<RadioGroup>(root).firstOrNull()?.let { group ->
                group.findViewById<RadioButton>(group.checkedRadioButtonId)?.text?.toString()
            }
            else -> null
        }
    }

    fun setValue(id: String, value: String) {
        val root = element(id)
        val control = definition(id)
        when (control.getString("type")) {
            "textField", "textArea" -> {
                val editor = findViews<EditText>(root).firstOrNull() ?: missingValue(id)
                editor.setText(value)
                if (control.optBoolean("followEnd", false)) {
                    val end = editor.text?.length ?: 0
                    editor.setSelection(end)
                    editor.post { editor.setSelection(editor.text?.length ?: 0) }
                }
            }
            "comboBox" -> {
                val spinner = findViews<Spinner>(root).firstOrNull() ?: missingValue(id)
                val index = (0 until spinner.count).firstOrNull {
                    spinner.getItemAtPosition(it).toString() == value
                } ?: throw IllegalArgumentException("Value '$value' is not an option of '$id'.")
                spinner.setSelection(index)
            }
            "list" -> {
                val list = findViews<ListView>(root).firstOrNull() ?: missingValue(id)
                val index = (0 until (list.adapter?.count ?: 0)).firstOrNull {
                    list.adapter?.getItem(it).toString() == value
                } ?: throw IllegalArgumentException("Value '$value' is not an option of '$id'.")
                list.setItemChecked(index, true)
            }
            "slider" -> {
                val slider = findViews<SeekBar>(root).firstOrNull() ?: missingValue(id)
                val parsed = value.toIntOrNull()
                    ?: throw IllegalArgumentException("Slider value must be an integer.")
                slider.progress = (parsed - control.getInt("min")).coerceIn(0, slider.max)
            }
            "radioGroup" -> {
                val group = findViews<RadioGroup>(root).firstOrNull() ?: missingValue(id)
                val radio = findViews<RadioButton>(group)
                    .firstOrNull { it.text.toString() == value }
                    ?: throw IllegalArgumentException("Value '$value' is not an option of '$id'.")
                group.check(radio.id)
            }
            else -> missingValue(id)
        }
    }

    fun reviseText(id: String, value: String) {
        val control = definition(id)
        val type = control.getString("type")
        if (type != "textField" && type != "textArea") {
            setValue(id, value)
            return
        }
        val editor = findViews<EditText>(element(id)).firstOrNull() ?: missingValue(id)
        if (editor.text?.toString() == value) return
        val start = editor.selectionStart.coerceAtLeast(0)
        val end = editor.selectionEnd.coerceAtLeast(0)
        val scrollX = editor.scrollX
        val scrollY = editor.scrollY
        editor.setText(value)
        val length = editor.text?.length ?: 0
        val caret = start.coerceIn(0, length)
        val bound = end.coerceIn(0, length)
        editor.setSelection(minOf(caret, bound), maxOf(caret, bound))
        editor.post { restoreEditorScroll(editor, scrollX, scrollY, 0) }
    }

    fun getSelection(id: String): String {
        val editor = textEditor(id)
        val text = editor.text?.toString() ?: ""
        val start = editor.selectionStart
        val end = editor.selectionEnd
        if (start < 0 || end < 0 || start == end) return ""
        val from = minOf(start, end).coerceIn(0, text.length)
        val to = maxOf(start, end).coerceIn(0, text.length)
        return text.substring(from, to)
    }

    fun setSelection(id: String, start: Any?, end: Any?) {
        val editor = textEditor(id)
        val fromIndex = readOffset(start)
        val toIndex = readOffset(end)
        val length = editor.text?.length ?: 0
        val from = minOf(fromIndex, toIndex).coerceIn(0, length)
        val to = maxOf(fromIndex, toIndex).coerceIn(0, length)
        editor.requestFocus()
        editor.setSelection(from, to)
        editor.post { scrollEditorTo(editor, from, 0) }
    }

    private fun textEditor(id: String): EditText {
        val type = definition(id).getString("type")
        if (type != "textField" && type != "textArea") {
            throw IllegalArgumentException("Control '$id' does not expose a selection.")
        }
        return findViews<EditText>(element(id)).firstOrNull()
            ?: throw IllegalArgumentException("Control '$id' does not expose a selection.")
    }

    private fun readOffset(value: Any?): Int {
        val number = when (value) {
            is Number -> value.toDouble()
            else -> org.mozilla.javascript.Context.toNumber(value)
        }
        if (number.isNaN() || number < 0.0 || number > Int.MAX_VALUE || number % 1.0 != 0.0) {
            throw IllegalArgumentException("Selection indexes must be zero or greater.")
        }
        return number.toInt()
    }

    private fun scrollEditorTo(editor: EditText, offset: Int, attempt: Int) {
        val layout = editor.layout
        val textLength = editor.text?.length ?: 0
        if (layout == null && attempt < 8) {
            editor.post { scrollEditorTo(editor, offset, attempt + 1) }
            return
        }
        if (layout == null) return
        val safe = offset.coerceIn(0, textLength)
        val top = layout.getLineTop(layout.getLineForOffset(safe))
        val visible = (editor.height - editor.compoundPaddingTop - editor.compoundPaddingBottom)
            .coerceAtLeast(1)
        val maxY = (layout.height - visible).coerceAtLeast(0)
        editor.scrollTo(editor.scrollX, (top - visible / 3).coerceIn(0, maxY))
        var parent = editor.parent
        while (parent is View) {
            if (parent is ScrollView) {
                val editorAt = IntArray(2)
                val parentAt = IntArray(2)
                editor.getLocationInWindow(editorAt)
                parent.getLocationInWindow(parentAt)
                val y = editorAt[1] - parentAt[1] + parent.scrollY + top
                parent.scrollTo(0, (y - parent.height / 3).coerceAtLeast(0))
                break
            }
            parent = parent.parent
        }
    }

    private fun restoreEditorScroll(editor: EditText, scrollX: Int, scrollY: Int, attempt: Int) {
        val layout = editor.layout
        val visible = (editor.height - editor.compoundPaddingTop - editor.compoundPaddingBottom)
            .coerceAtLeast(1)
        val content = layout?.height ?: 0
        if ((layout == null || (scrollY > 0 && content <= visible)) && attempt < 8) {
            editor.post { restoreEditorScroll(editor, scrollX, scrollY, attempt + 1) }
            return
        }
        val maxY = (content - visible).coerceAtLeast(0)
        editor.scrollTo(scrollX.coerceAtLeast(0), scrollY.coerceIn(0, maxY))
    }

    fun setScriptIndent(useTabs: Any?, spaces: Any?) {
        val tabs = useTabs as? Boolean
            ?: throw IllegalArgumentException(
                "setScriptIndent requires a boolean and a space count from 1 to 8."
            )
        val count = when (spaces) {
            is Number -> spaces.toDouble()
            else -> org.mozilla.javascript.Context.toNumber(spaces)
        }
        if (count.isNaN() || count < 1.0 || count > 8.0 || count % 1.0 != 0.0) {
            throw IllegalArgumentException(
                "setScriptIndent requires a boolean and a space count from 1 to 8."
            )
        }
        JavaScriptHighlight.configure(tabs, count.toInt())
    }

    fun setViKeys(enabled: Any?) {
        viKeys = enabled as? Boolean
            ?: throw IllegalArgumentException("setViKeys requires a boolean.")
    }

    fun setPlainKeys(id: String, enabled: Any?) {
        val type = definition(id).getString("type")
        if (type != "textField" && type != "textArea") {
            throw IllegalArgumentException("Control '$id' does not accept plain keys.")
        }
        val flag = enabled as? Boolean
            ?: throw IllegalArgumentException("setPlainKeys requires a boolean.")
        if (flag) plainKeyIds.add(id) else plainKeyIds.remove(id)
    }

    fun hasPlainKeys(id: String): Boolean = plainKeyIds.contains(id)

    fun selectionRange(id: String): String {
        val editor = textEditor(id)
        val start = editor.selectionStart.coerceAtLeast(0)
        val end = editor.selectionEnd.coerceAtLeast(0)
        return "$start $end"
    }

    fun editorPage(id: String): Int {
        val editor = textEditor(id)
        val layout = editor.layout
        val line = if (layout != null && layout.lineCount > 0) {
            (layout.getLineBottom(0) - layout.getLineTop(0)).coerceAtLeast(1)
        } else {
            editor.lineHeight.coerceAtLeast(1)
        }
        val visible = (editor.height - editor.paddingTop - editor.paddingBottom).coerceAtLeast(0)
        val lines = if (line < 1) 1 else visible / line
        return if (lines < 1) 1 else lines
    }

    fun setHighlight(id: String, language: String) {
        if (language != "javascript" && language != "text") {
            throw IllegalArgumentException(
                "setHighlight language must be \"javascript\" or \"text\"."
            )
        }
        val editor = findViews<EditText>(element(id)).firstOrNull() as? JavascriptEditor
            ?: throw IllegalArgumentException("Highlight is not supported by control '$id'.")
        editor.highlightLanguage = language
    }

    fun setVisible(id: String, visible: Boolean) {
        if (layoutSuspendCount > 0) {
            if (!elements.containsKey(id) && renderer?.hasDialog(id) != true) {
                throw IllegalArgumentException("Unknown or unrendered control id: $id")
            }
            pendingVisibility[id] = visible
            return
        }
        applyVisible(id, visible)
    }

    fun suspendLayout() {
        if (layoutSuspendCount++ == 0 && Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            (activity.window.decorView as? ViewGroup)?.suppressLayout(true)
        }
    }

    fun resumeLayout() {
        if (layoutSuspendCount == 0) {
            throw IllegalStateException("resumeLayout requires a matching suspendLayout.")
        }
        layoutSuspendCount--
        if (layoutSuspendCount > 0) return

        val hadVisibilityChanges = pendingVisibility.isNotEmpty()
        applyingVisibilityBatch = true
        try {
            for ((id, visible) in pendingVisibility) {
                applyVisible(id, visible)
            }
        } finally {
            pendingVisibility.clear()
            applyingVisibilityBatch = false
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                (activity.window.decorView as? ViewGroup)?.suppressLayout(false)
            }
        }
        for (parent in pendingCenteredParents) {
            parent.post { renderer?.refreshCenteredChildren(parent) }
        }
        pendingCenteredParents.clear()
        if (hadVisibilityChanges) {
            renderer?.refitAspect()
            activity.window.decorView.post {
                (activity.window.decorView as? ViewGroup)?.let { root ->
                    root.requestLayout()
                    root.invalidate()
                }
            }
        }
    }

    private fun applyVisible(id: String, visible: Boolean) {
        if (renderer?.setDialogVisible(id, visible) == true) return
        val view = element(id)
        val target = if (visible) View.VISIBLE else View.GONE
        if (view.visibility != target) {
            view.visibility = target
            val parent = view.parent as? LinearLayout
            if (applyingVisibilityBatch) {
                if (parent != null) pendingCenteredParents.add(parent)
            } else {
                parent?.let { it.post { renderer?.refreshCenteredChildren(it) } }
                renderer?.refitAspect()
            }
        }
    }

    fun getChecked(id: String): Boolean {
        if (definition(id).getString("type") != "checkbox") {
            throw IllegalArgumentException("Control '$id' does not expose a checked state.")
        }
        val checkBox = findViews<android.widget.CheckBox>(element(id)).firstOrNull()
            ?: throw IllegalArgumentException("Control '$id' is unavailable.")
        return checkBox.isChecked
    }

    fun setChecked(id: String, checked: Boolean) {
        if (definition(id).getString("type") != "checkbox") {
            throw IllegalArgumentException("Control '$id' does not expose a checked state.")
        }
        val checkBox = findViews<android.widget.CheckBox>(element(id)).firstOrNull()
            ?: throw IllegalArgumentException("Control '$id' is unavailable.")
        checkBox.isChecked = checked
    }

    fun setSecure(id: String, secure: Boolean) {
        val editText = findViews<EditText>(element(id)).firstOrNull()
            ?: throw IllegalArgumentException("Control '$id' does not expose a secure state.")
        val toggle = findViews<ImageButton>(element(id)).firstOrNull { it.tag == PasswordToggle.TAG }
        PasswordToggle.setHidden(editText, toggle, secure)
    }

    fun getSecure(id: String): Boolean {
        val editText = findViews<EditText>(element(id)).firstOrNull() ?: return false
        return editText.transformationMethod is android.text.method.PasswordTransformationMethod
    }

    fun hasStatus(): Boolean = status != null

    fun setStatus(text: String) {
        status?.text = text
    }

    fun setTitle(text: String) {
        val title = windowTitle(text)
        activity.title = title
        @Suppress("DEPRECATION")
        activity.setTaskDescription(ActivityManager.TaskDescription(title))
    }

    private fun windowTitle(text: String): String {
        val out = StringBuilder(text.length)
        for (ch in text) {
            out.append(if (ch == '\n' || ch == '\r' || ch == '\t') ' ' else ch)
        }
        return out.toString()
    }

    fun addPanel(id: String) {
        if (definition(id).getString("type") != "panel") {
            throw IllegalArgumentException("Control '$id' is not a panel.")
        }
        if (elements.containsKey(id)) {
            throw IllegalArgumentException("Panel '$id' is already shown.")
        }
        val parent = mountParent
        val controlRenderer = renderer
            ?: throw IllegalArgumentException("The window is not ready to add a panel.")
        if (parent == null) {
            throw IllegalArgumentException("The window is not ready to add a panel.")
        }
        controlRenderer.render(id, parent)
    }

    fun removePanel(id: String) {
        if (definition(id).getString("type") != "panel") {
            throw IllegalArgumentException("Control '$id' is not a panel.")
        }
        val view = elements[id] ?: throw IllegalArgumentException("Panel '$id' is not shown.")
        unregisterTree(id)
        (view.parent as? ViewGroup)?.removeView(view)
    }

    fun setDropMark(id: String, index: Int, place: String?) {
        if (definition(id).getString("type") != "list") {
            throw IllegalArgumentException("Control '$id' is not a list.")
        }
        val list = findViews<ListView>(element(id)).firstOrNull()
            ?: throw IllegalArgumentException("Control '$id' is not a list.")
        val where = place ?: ""
        if (index < 0 || where.isEmpty()) {
            ListReorder.setMark(list, -1, "")
            return
        }
        if (where != "before" && where != "after" && where != "into") {
            throw IllegalArgumentException("setDropMark place must be before, after, or into.")
        }
        val count = list.adapter?.count ?: 0
        if (index >= count) {
            throw IllegalArgumentException("Drop mark index is out of range.")
        }
        ListReorder.setMark(list, index, where)
    }

    fun setDragSource(id: String, index: Int) {
        if (definition(id).getString("type") != "list") {
            throw IllegalArgumentException("Control '$id' is not a list.")
        }
        val list = findViews<ListView>(element(id)).firstOrNull()
            ?: throw IllegalArgumentException("Control '$id' is not a list.")
        if (!ListReorder.tracked(list)) {
            throw IllegalArgumentException("Control '$id' does not expose a drag source.")
        }
        val count = list.adapter?.count ?: 0
        if (index < 0 || index >= count) {
            throw IllegalArgumentException("Drag source index is out of range.")
        }
        ListReorder.setSource(list, index)
    }

    fun setContextMenu(id: String, items: Any?) {
        if (definition(id).getString("type") != "list") {
            throw IllegalArgumentException("Control '$id' is not a list.")
        }
        val list = findViews<ListView>(element(id)).firstOrNull()
            ?: throw IllegalArgumentException("Control '$id' is not a list.")
        if (!ListContextMenus.has(list)) {
            throw IllegalArgumentException("Control '$id' does not show a context menu.")
        }
        ListContextMenus.replace(list, contextMenuItems(items))
    }

    fun setOptions(id: String, options: Any?) = applyOptions(id, options, null)

    fun setOptions(id: String, options: Any?, selectedIndex: Any?) =
        applyOptions(id, options, readIndex(selectedIndex))

    fun focused(): String {
        var bestId = ""
        var bestDepth = -1
        for ((id, view) in elements) {
            if (view.findFocus() == null) continue
            var depth = 0
            var parent = view.parent
            while (parent != null) {
                depth += 1
                parent = parent.parent
            }
            if (depth > bestDepth) {
                bestDepth = depth
                bestId = id
            }
        }
        return bestId
    }

    fun getSelectedIndex(id: String): Int {
        val root = element(id)
        return when (definition(id).getString("type")) {
            "list" -> findViews<ListView>(root).firstOrNull()?.checkedItemPosition ?: -1
            "comboBox" -> findViews<Spinner>(root).firstOrNull()?.selectedItemPosition ?: -1
            "tabs" -> renderer?.tabIndex(root)?.takeIf { it >= 0 }
                ?: throw IllegalArgumentException(
                    "Control '$id' does not expose a selection index."
                )
            else -> throw IllegalArgumentException(
                "Control '$id' does not expose a selection index."
            )
        }
    }

    fun setSelectedIndex(id: String, index: Any?) {
        val root = element(id)
        if (definition(id).optString("type") != "tabs") {
            throw IllegalArgumentException("Control '$id' is not a tabs control.")
        }
        val controlRenderer = renderer
            ?: throw IllegalArgumentException("The window is not ready.")
        val page = readIndex(index)
        if (page < 0 || !controlRenderer.selectTab(root, page, false)) {
            throw IllegalArgumentException("selectedIndex is out of range.")
        }
    }

    private fun applyOptions(id: String, options: Any?, selectedIndex: Int?) {
        val type = definition(id).getString("type")
        if (type != "list" && type != "comboBox") {
            throw IllegalArgumentException("Control '$id' does not expose options.")
        }
        val values = readOptionList(options)
        val index = when {
            values.isEmpty() -> {
                if (selectedIndex != null && selectedIndex != -1) {
                    throw IllegalArgumentException("selectedIndex is out of range.")
                }
                -1
            }
            selectedIndex == null -> 0
            selectedIndex in values.indices -> selectedIndex
            else -> throw IllegalArgumentException("selectedIndex is out of range.")
        }
        val root = element(id)
        if (type == "list") {
            val list = findViews<ListView>(root).firstOrNull()
                ?: throw IllegalArgumentException("Control '$id' does not expose options.")
            list.clearChoices()
            val palette = list.tag as? OptionPalette
            list.adapter = when {
                ListReorder.tracked(list) -> ReorderArrayAdapter(list.context, values, palette)
                palette == null -> ArrayAdapter(
                    list.context,
                    android.R.layout.simple_list_item_activated_1,
                    values.toMutableList()
                )
                else -> ColoredOptionAdapter(
                    list.context,
                    android.R.layout.simple_list_item_activated_1,
                    values,
                    palette
                )
            }
            if (index >= 0) list.setItemChecked(index, true)
            return
        }
        val spinner = findViews<Spinner>(root).firstOrNull()
            ?: throw IllegalArgumentException("Control '$id' does not expose options.")
        val palette = spinner.tag as? OptionPalette
        spinner.adapter = if (palette == null) {
            ArrayAdapter(
                spinner.context,
                android.R.layout.simple_spinner_item,
                values
            )
        } else {
            ColoredOptionAdapter(
                spinner.context,
                android.R.layout.simple_spinner_item,
                values,
                palette
            )
        }.also { it.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item) }
        if (index >= 0) spinner.setSelection(index)
    }

    private fun readOptionList(options: Any?): List<String> {
        val scriptable = options as? Scriptable
            ?: throw IllegalArgumentException("options must be an array of strings.")
        val rawLength = scriptable.get("length", scriptable)
        if (rawLength == Scriptable.NOT_FOUND) {
            throw IllegalArgumentException("options must be an array of strings.")
        }
        val length = when (rawLength) {
            is Number -> rawLength.toInt()
            else -> org.mozilla.javascript.Context.toNumber(rawLength).toInt()
        }
        if (length < 0) {
            throw IllegalArgumentException("options must be an array of strings.")
        }
        return (0 until length).map { index ->
            val item = scriptable.get(index, scriptable)
            if (item == Scriptable.NOT_FOUND) {
                throw IllegalArgumentException("options must be non-empty strings.")
            }
            val text = org.mozilla.javascript.Context.toString(item)
            if (text.isBlank()) {
                throw IllegalArgumentException("options must be non-empty strings.")
            }
            text
        }
    }

    private fun readIndex(value: Any?): Int {
        val number = when (value) {
            is Number -> value.toDouble()
            else -> org.mozilla.javascript.Context.toNumber(value)
        }
        if (number.isNaN() || number % 1.0 != 0.0) {
            throw IllegalArgumentException("selectedIndex is out of range.")
        }
        return number.toInt()
    }

    private fun unregisterTree(id: String) {
        renderer?.releaseDialog(id)
        val control = controls.optJSONObject(id)
        if (control != null) {
            val type = control.optString("type")
            if (type == "panel" || type == "scrollPanel" || type == "group" ||
                type == "dialog" || type == "tabs") {
                val children = control.optJSONArray("children")
                if (children != null) {
                    for (index in 0 until children.length()) {
                        unregisterTree(children.getString(index))
                    }
                }
                val leading = if (type == "tabs") control.optJSONArray("leading") else null
                if (leading != null) {
                    for (index in 0 until leading.length()) {
                        unregisterTree(leading.getString(index))
                    }
                }
            }
        }
        elements.remove(id)
    }

    private fun definition(id: String): JSONObject =
        controls.optJSONObject(id) ?: throw IllegalArgumentException("Unknown control id: $id")

    private fun element(id: String): View =
        elements[id] ?: throw IllegalArgumentException("Control '$id' has not been rendered.")

    private inline fun <reified T : View> findView(id: String): T? =
        findViews<T>(element(id)).firstOrNull()

    private inline fun <reified T : View> findViews(root: View): List<T> {
        val found = mutableListOf<T>()
        val pending = java.util.ArrayDeque<View>()
        pending.push(root)
        while (pending.isNotEmpty()) {
            val view = pending.pop()
            if (view is T) found += view
            if (view is ViewGroup) {
                for (index in view.childCount - 1 downTo 0) {
                    pending.push(view.getChildAt(index))
                }
            }
        }
        return found
    }

    private fun missingValue(id: String): Nothing =
        throw IllegalArgumentException("Control '$id' does not expose a writable value.")

    private fun contextMenuItems(items: Any?): JSONArray {
        val array = menuArray(items, nested = false)
        return copyMenuItems(array, nested = false, groups = mutableMapOf())
    }

    private fun menuArray(value: Any?, nested: Boolean): NativeArray {
        val raw = unwrapJs(value)
        if (raw !is NativeArray) {
            throw IllegalArgumentException(
                if (nested) "menu.items must contain at least one item."
                else "setContextMenu requires an array of menu items."
            )
        }
        return raw
    }

    private fun copyMenuItems(
        list: NativeArray,
        nested: Boolean,
        groups: MutableMap<String, MutableSet<String>>
    ): JSONArray {
        val length = menuLength(list)
        if (nested && length == 0) {
            throw IllegalArgumentException("menu.items must contain at least one item.")
        }
        val out = JSONArray()
        for (index in 0 until length) {
            out.put(copyMenuItem(list.get(index, list), groups))
        }
        return out
    }

    private fun copyMenuItem(
        rawItem: Any?,
        groups: MutableMap<String, MutableSet<String>>
    ): JSONObject {
        if (rawItem == null || rawItem == Scriptable.NOT_FOUND || rawItem is Undefined) {
            throw IllegalArgumentException("menu item must be an object.")
        }
        val item = unwrapJs(rawItem)
        if (item !is Scriptable || item is NativeArray || item is Function) {
            throw IllegalArgumentException("menu item must be an object.")
        }
        val text = menuText(menuValue(item, "text"), "menu item.text")
        val json = JSONObject()
        json.put("text", text)
        if (menuDefined(item, "items")) {
            if (menuDefined(item, "action") || menuDefined(item, "group")) {
                throw IllegalArgumentException("A submenu cannot have an action or a group.")
            }
            if (menuDefined(item, "message")) {
                json.put("message", menuText(menuValue(item, "message"), "menu item.message"))
            }
            val children = menuArray(menuValue(item, "items"), nested = true)
            json.put("items", copyMenuItems(children, nested = true, groups))
            return json
        }
        json.put("message", menuText(menuValue(item, "message"), "menu item.message"))
        if (menuDefined(item, "action")) {
            val action = unwrapJs(menuValue(item, "action"))
            if (action !is Scriptable || action is NativeArray || action is Function) {
                throw IllegalArgumentException("menu action must specify a function.")
            }
            val function = menuText(menuValue(action, "function"), "menu action.function")
            json.put("action", JSONObject().put("function", function))
        }
        if (menuDefined(item, "group")) {
            val group = menuText(menuValue(item, "group"), "menu item.group")
            val seen = groups.getOrPut(group) { mutableSetOf() }
            if (!seen.add(text)) {
                throw IllegalArgumentException("Menu group '$group' repeats '$text'.")
            }
            json.put("group", group)
        }
        return json
    }

    private fun menuDefined(source: Scriptable, name: String): Boolean {
        if (!ScriptableObject.hasProperty(source, name)) return false
        val value = ScriptableObject.getProperty(source, name)
        return value != Scriptable.NOT_FOUND && value !is Undefined
    }

    private fun menuValue(source: Scriptable, name: String): Any? {
        if (!ScriptableObject.hasProperty(source, name)) return null
        val value = ScriptableObject.getProperty(source, name)
        if (value == Scriptable.NOT_FOUND || value is Undefined) return null
        return value
    }

    private fun menuText(value: Any?, name: String): String {
        val text = jsString(unwrapJs(value))
            ?: throw IllegalArgumentException("$name must be a non-empty string.")
        if (text.trim().isEmpty()) {
            throw IllegalArgumentException("$name must be a non-empty string.")
        }
        return text
    }

    private fun menuLength(list: Scriptable): Int {
        val raw = list.get("length", list)
        val number = when (raw) {
            is Number -> raw.toDouble()
            else -> return 0
        }
        if (!number.isFinite() || number < 0.0 || number % 1.0 != 0.0) return 0
        return number.toInt()
    }

    private fun unwrapJs(value: Any?): Any? {
        var current = value
        while (current is NativeJavaObject) {
            val next = current.unwrap()
            if (next === current) break
            current = next
        }
        return current
    }
}

internal object ListContextMenus {
    private val stored = WeakHashMap<ListView, JSONArray>()

    fun seed(list: ListView, items: JSONArray) {
        stored[list] = items
    }

    fun has(list: ListView): Boolean = stored.containsKey(list)

    fun items(list: ListView): JSONArray? = stored[list]

    fun replace(list: ListView, items: JSONArray) {
        stored[list] = items
    }
}
