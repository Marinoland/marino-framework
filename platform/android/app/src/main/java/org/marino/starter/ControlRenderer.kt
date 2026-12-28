package org.marino.starter

import android.app.Activity
import android.app.Dialog
import android.content.res.ColorStateList
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Typeface
import android.graphics.Path
import android.graphics.RectF
import android.graphics.drawable.BitmapDrawable
import android.graphics.drawable.ColorDrawable
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.LayerDrawable
import android.os.Build
import android.text.method.PasswordTransformationMethod
import android.util.TypedValue
import kotlin.math.min
import kotlin.math.pow
import kotlin.math.roundToInt
import android.view.GestureDetector
import android.view.Gravity
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.view.inputmethod.EditorInfo
import android.text.Editable
import android.text.InputType
import android.text.TextWatcher
import android.widget.AdapterView
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.CheckBox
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
import org.json.JSONObject

private class GroupLayout(context: android.content.Context) : LinearLayout(context) {
    /**
     * Vertical LinearLayout shrinks wrap-content parents to the widest non-MATCH_PARENT
     * child when mixed with MATCH_PARENT children. Measure mixed MATCH_PARENT children
     * at their natural width first, then re-measure at the resolved width.
     */
    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        if (orientation == VERTICAL && MeasureSpec.getMode(widthMeasureSpec) != MeasureSpec.EXACTLY) {
            var visibleCount = 0
            var matchChildren: MutableList<Pair<ViewGroup.LayoutParams, Int>>? = null
            for (index in 0 until childCount) {
                val child = getChildAt(index)
                if (child.visibility == View.GONE) continue
                visibleCount++
                val params = child.layoutParams
                if (params != null && params.width == ViewGroup.LayoutParams.MATCH_PARENT) {
                    if (matchChildren == null) matchChildren = mutableListOf()
                    matchChildren.add(params to params.width)
                }
            }
            if (matchChildren != null && matchChildren.size < visibleCount) {
                for ((params, _) in matchChildren) {
                    params.width = ViewGroup.LayoutParams.WRAP_CONTENT
                }
                super.onMeasure(widthMeasureSpec, heightMeasureSpec)
                for ((params, originalWidth) in matchChildren) {
                    params.width = originalWidth
                }
                val resolvedWidth = MeasureSpec.makeMeasureSpec(measuredWidth, MeasureSpec.EXACTLY)
                super.onMeasure(resolvedWidth, heightMeasureSpec)
                return
            }
        }
        super.onMeasure(widthMeasureSpec, heightMeasureSpec)
    }
}

internal class ControlRenderer(
    private val activity: Activity,
    private val status: TextView?,
    private val controls: JSONObject,
    private val uiConfiguration: UiConfiguration,
    private val dom: UiDom,
    private val actionRuntime: JavaScriptActionRuntime,
    private val themeBackground: Int? = null,
    private val themeForeground: Int? = null,
    private val chromeForeground: Int? = null
) {
    private data class ResponsiveGroup(
        val controlId: String,
        val view: LinearLayout,
        val layout: JSONObject?,
        val spread: Boolean
    )

    private data class ChildLayoutSpec(
        val controlId: String,
        val view: View,
        val parent: LinearLayout,
        val type: String,
        val centered: Boolean,
        val isCentered: Boolean,
        val widthDimension: UiDimension?,
        val heightDimension: UiDimension?,
        val maxWidth: Int?,
        val margin: Int,
        val fillsFromChildren: Boolean,
        val matchField: Boolean = false,
        var matchedSide: Int = 0,
        var baseWidth: Int = 0,
        var baseWeight: Float = 0f
    )

    private val controlViewMarker = Any()
    private data class BasePaint(val background: Int?, val foreground: Int?)
    private data class OverlayPaint(var background: Int? = null, var foreground: Int? = null)
    private val basePaint = mutableMapOf<View, BasePaint>()
    private val overlayPaint = mutableMapOf<View, OverlayPaint>()

    internal fun overlayColor(
        view: View,
        updateBackground: Boolean,
        background: Int?,
        updateForeground: Boolean,
        foreground: Int?
    ) {
        if (view !in basePaint) {
            basePaint[view] = BasePaint(null, null)
        }
        val state = overlayPaint.getOrPut(view) { OverlayPaint() }
        if (updateBackground) state.background = background
        if (updateForeground) state.foreground = foreground
        val base = basePaint[view] ?: BasePaint(null, null)
        applyColors(
            view,
            state.background ?: base.background,
            state.foreground ?: base.foreground,
            replace = true
        )
    }
    private val packedParents = HashSet<LinearLayout>()
    private val groupIcons = mutableMapOf<View, String>()
    private class TabStrip(
        val pages: List<View>,
        val tabs: List<Button>,
        var index: Int
    )

    private val buttonIconInk = mutableMapOf<ImageButton, Int>()
    private val tabStrips = mutableMapOf<View, TabStrip>()
    private val drawnGroupIcons = mutableMapOf<View, String>()
    private val groupedParents = HashSet<LinearLayout>()
    private val groupAlign = HashMap<LinearLayout, String>()
    private val centeredParents = HashSet<LinearLayout>()
    private val aspectGroups = HashSet<LinearLayout>()
    private val aspectTargets = HashMap<LinearLayout, Pair<Double, ChildLayoutSpec>>()
    private val aspectPosted = HashSet<View>()
    private val aspectFitParentWidth = HashMap<View, Int>()
    private val aspectFitReserve = HashMap<View, Int>()
    private val aspectOverflow = HashMap<View, Int>()
    private val aspectAppliedOverflow = HashMap<View, Int>()
    private val aspectViewportListening = HashSet<View>()
    private val responsiveGroups = mutableListOf<ResponsiveGroup>()
    private val childLayoutSpecs = mutableMapOf<LinearLayout, MutableList<ChildLayoutSpec>>()
    private val responsiveCallbacks = mutableListOf<Pair<String, () -> Unit>>()
    private val modalDialogs = HashMap<String, Dialog>()
    private var currentWidthDp = activity.resources.configuration.screenWidthDp

    private fun showContextMenu(list: ListView, anchor: View) {
        val items = ListContextMenus.items(list) ?: return
        if (items.length() == 0) return
        MenuRenderer(activity, status, uiConfiguration, dom, actionRuntime)
            .showPopup(anchor, items)
    }

    fun render(
        controlId: String,
        parent: LinearLayout,
        centered: Boolean = false,
        inheritedForeground: Int? = chromeForeground
    ) {
        val control = controls.getJSONObject(controlId)
        val palette = paletteFor(control)
        // A control with no color of its own keeps the parent text color. Web, Linux,
        // and Windows do this by inheritance; Android text does not inherit.
        val textColor = palette?.foreground ?: inheritedForeground
        val optionPalette = when {
            palette != null -> OptionPalette(
                palette.background,
                palette.foreground,
                if (palette.background == null) readableInk(Color.WHITE, palette.foreground)
                else palette.foreground
            )
            textColor != null -> OptionPalette(null, textColor, readableInk(Color.WHITE, textColor))
            else -> null
        }
        val controlRoot = GroupLayout(activity).apply {
            orientation = LinearLayout.VERTICAL
        }
        val type = uiConfiguration.requiredString(control, "type")
        var percentHeightTarget: View? = null
        var passwordField: EditText? = null
        var passwordToggle: ImageButton? = null
        var dialogTitle: String? = null
        when (type) {
            "label" -> {
                val fillsHeight = control.has("height")
                controlRoot.addView(TextView(activity).apply {
                    text = uiConfiguration.requiredString(control, "text")
                    if (fillsHeight) {
                        gravity = Gravity.CENTER_VERTICAL or Gravity.START
                    } else if (centered) {
                        gravity = Gravity.CENTER_HORIZONTAL
                        textAlignment = View.TEXT_ALIGNMENT_CENTER
                    }
                }, if (fillsHeight) {
                    LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT,
                        ViewGroup.LayoutParams.MATCH_PARENT
                    )
                } else if (centered) {
                    wrapWrap()
                } else {
                    matchWrap()
                })
            }
            "button" -> {
                val icon = uiConfiguration.optionalString(control, "icon")
                val flexButton = parent in aspectGroups ||
                    (control.has("padding") &&
                        uiConfiguration.nonNegativeInt(control, "padding") == 0 &&
                        (control.has("height") || control.has("width")))
                val buttonParams = when {
                    parent in aspectGroups ||
                        (control.has("width") && control.has("height")) ||
                        (flexButton && control.has("height")) -> LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT,
                        ViewGroup.LayoutParams.MATCH_PARENT
                    )
                    control.has("width") -> matchWrap()
                    else -> wrapWrap()
                }
                if (icon.isNotEmpty()) {
                    controlRoot.addView(ImageButton(activity).apply {
                        val name = uiConfiguration.requiredString(control, "text", allowWhitespace = true)
                        scaleType = ImageView.ScaleType.CENTER_INSIDE
                        contentDescription = name
                        if (Build.VERSION.SDK_INT >= 26) tooltipText = name
                        minimumWidth = 0
                        minimumHeight = 0
                        setPadding(dp(10), dp(10), dp(10), dp(10))
                        setOnClickListener {
                            status?.text = uiConfiguration.requiredString(
                                control, "clickedText", allowWhitespace = true)
                            actionRuntime.invoke(controlId, "click")
                        }
                    }, buttonParams)
                } else {
                    controlRoot.addView(Button(activity).apply {
                        text = uiConfiguration.requiredString(control, "text", allowWhitespace = true)
                        if (flexButton) {
                            minWidth = 0
                            minHeight = 0
                            minimumWidth = 0
                            minimumHeight = 0
                            setPadding(0, 0, 0, 0)
                            gravity = Gravity.CENTER
                            includeFontPadding = false
                            stateListAnimator = null
                            elevation = 0f
                            if (parent in aspectGroups) {
                                background = ColorDrawable(palette?.background ?: Color.TRANSPARENT)
                            }
                        }
                        setOnClickListener {
                            status?.text = uiConfiguration.requiredString(
                                control, "clickedText", allowWhitespace = true)
                            actionRuntime.invoke(controlId, "click")
                        }
                    }, buttonParams)
                }
            }
            "comboBox" -> {
                val label = if (control.has("label")) {
                    uiConfiguration.requiredString(control, "label")
                } else {
                    ""
                }
                val statusLabel = if (label.isEmpty()) controlId else label
                if (label.isNotEmpty()) {
                    controlRoot.addView(fieldLabel(label), matchWrap())
                }
                val options = uiConfiguration.stringArray(control.getJSONArray("options"))
                val fieldFill = palette?.background ?: Color.WHITE
                val fieldInk = readableInk(fieldFill, palette?.foreground ?: textColor)
                val fieldPalette = OptionPalette(fieldFill, fieldInk, fieldInk)
                controlRoot.addView(Spinner(activity).apply {
                    adapter = optionAdapter(
                        options,
                        android.R.layout.simple_spinner_item,
                        fieldPalette
                    ).also {
                        it.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item)
                    }
                    tag = fieldPalette
                    setSelection(uiConfiguration.requiredInt(control, "selectedIndex"))
                    onItemSelectedListener = itemListener { value ->
                        status?.text = "$statusLabel: $value"
                        actionRuntime.invoke(controlId, "change")
                    }
                }, matchWrap())
            }
            "textField" -> {
                val label = if (control.has("label")) {
                    uiConfiguration.requiredString(control, "label")
                } else {
                    ""
                }
                val statusLabel = if (label.isEmpty()) controlId else label
                val isPassword = uiConfiguration.optionalBoolean(control, "password")
                if (label.isNotEmpty()) {
                    controlRoot.addView(fieldLabel(label), matchWrap())
                }
                val editText = EditText(activity).apply {
                    setSingleLine(true)
                    if (isPassword) {
                        inputType = InputType.TYPE_CLASS_TEXT or
                            InputType.TYPE_TEXT_VARIATION_PASSWORD or
                            InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
                        transformationMethod = PasswordTransformationMethod.getInstance()
                        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                            imeOptions = imeOptions or EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING
                        }
                    }
                    setText(uiConfiguration.stringValue(control, "value", allowEmpty = true))
                    hint = uiConfiguration.optionalString(control, "placeholder")
                    if (control.optJSONObject("actions")?.has("enter") == true) {
                        imeOptions = (imeOptions and EditorInfo.IME_MASK_ACTION.inv()) or EditorInfo.IME_ACTION_DONE
                        setOnEditorActionListener { _, actionId, event ->
                            val enterPressed =
                                actionId == EditorInfo.IME_ACTION_DONE ||
                                    (event?.keyCode == KeyEvent.KEYCODE_ENTER &&
                                        event.action == KeyEvent.ACTION_UP)
                            if (enterPressed) {
                                actionRuntime.invoke(controlId, "enter")
                            }
                            enterPressed
                        }
                    }
                    addTextChangedListener(SimpleTextWatcher { value ->
                        if (isPassword && PasswordToggle.isSuppressed(this@apply)) {
                            return@SimpleTextWatcher
                        }
                        val hidden = transformationMethod is PasswordTransformationMethod
                        status?.text = if (hidden) "$statusLabel: hidden" else "$statusLabel: $value"
                        actionRuntime.invoke(controlId, "input")
                    })
                }
                if (isPassword) {
                    val toggle = ImageButton(activity).apply {
                        tag = PasswordToggle.TAG
                        scaleType = ImageView.ScaleType.CENTER_INSIDE
                        setPadding(dp(10), dp(10), dp(10), dp(10))
                        contentDescription = "Show password"
                        setOnClickListener {
                            val hidden = editText.transformationMethod is PasswordTransformationMethod
                            PasswordToggle.setHidden(editText, this, !hidden)
                        }
                    }
                    val row = LinearLayout(activity).apply {
                        orientation = LinearLayout.HORIZONTAL
                        gravity = Gravity.CENTER_VERTICAL
                    }
                    row.addView(
                        editText,
                        LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
                    )
                    row.addView(
                        toggle,
                        LinearLayout.LayoutParams(dp(48), dp(48))
                    )
                    controlRoot.addView(row, matchWrap())
                    passwordField = editText
                    passwordToggle = toggle
                } else {
                    controlRoot.addView(editText, matchWrap())
                }
            }
            "textArea" -> {
                val label = uiConfiguration.requiredString(control, "label")
                val areaHeight = uiConfiguration.optionalDimension(control, "height")
                val fillsHeight = areaHeight?.percent != null
                val fixedHeight = areaHeight?.pixels != null
                val readOnly = uiConfiguration.optionalBoolean(control, "readOnly")
                val highlight = control.optString("highlight", "") == "javascript"
                controlRoot.addView(fieldLabel(label), matchWrap())
                var syntaxMessage: TextView? = null
                val edit = (if (highlight) JavascriptEditor(activity) else EditText(activity)).apply {
                    setSingleLine(false)
                    var input = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_MULTI_LINE
                    if (highlight) input = input or InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
                    inputType = input
                    gravity = Gravity.TOP or Gravity.START
                    minLines = if (fillsHeight || fixedHeight) 1 else 3
                    if (highlight || readOnly) typeface = Typeface.MONOSPACE
                    if (readOnly) {
                        keyListener = null
                        isCursorVisible = false
                        setTextIsSelectable(true)
                    }
                    setText(uiConfiguration.stringValue(control, "value", allowEmpty = true))
                    if (highlight) {
                        val editor = this
                        val issue = JavaScriptHighlight.check(text?.toString().orEmpty())
                        JavaScriptHighlight.apply(editor, text, issue)
                        val message = TextView(activity).apply {
                            setTextColor(0xFFD32F2F.toInt())
                            setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
                            setPadding(0, dp(2), 0, 0)
                            val description = JavaScriptHighlight.describe(issue)
                            text = description
                            visibility = if (description.isEmpty()) View.GONE else View.VISIBLE
                        }
                        syntaxMessage = message
                        var latest = issue
                        var busy = false
                        val codeEditor = editor as JavascriptEditor
                        fun publish(next: JavaScriptHighlight.SyntaxIssue?) {
                            val description = JavaScriptHighlight.describe(next)
                            message.text = description
                            message.visibility =
                                if (description.isEmpty()) View.GONE else View.VISIBLE
                        }
                        fun refresh() {
                            val editable = codeEditor.text ?: return
                            if (busy) return
                            if (codeEditor.highlightLanguage != "javascript") {
                                busy = true
                                try {
                                    JavaScriptHighlight.apply(codeEditor, editable, null, false)
                                } finally {
                                    busy = false
                                }
                                publish(null)
                                return
                            }
                            val next = JavaScriptHighlight.check(editable.toString())
                            latest = next
                            busy = true
                            try {
                                JavaScriptHighlight.apply(codeEditor, editable, next)
                            } finally {
                                busy = false
                            }
                            publish(next)
                        }
                        val recheck = Runnable { refresh() }
                        codeEditor.refreshHighlight = { refresh() }
                        addTextChangedListener(object : TextWatcher {
                            override fun beforeTextChanged(
                                s: CharSequence?, start: Int, count: Int, after: Int
                            ) = Unit
                            override fun onTextChanged(
                                s: CharSequence?, start: Int, before: Int, count: Int
                            ) {
                                if (readOnly) return
                                val value = s?.toString().orEmpty()
                                status?.text = "$label: $value"
                                actionRuntime.invoke(controlId, "input")
                            }
                            override fun afterTextChanged(s: Editable?) {
                                if (busy || s == null) return
                                if (codeEditor.highlightLanguage != "javascript") {
                                    busy = true
                                    try {
                                        JavaScriptHighlight.apply(codeEditor, s, null, false)
                                    } finally {
                                        busy = false
                                    }
                                    publish(null)
                                    codeEditor.removeCallbacks(recheck)
                                    return
                                }
                                busy = true
                                try {
                                    JavaScriptHighlight.apply(codeEditor, s, latest)
                                } finally {
                                    busy = false
                                }
                                codeEditor.removeCallbacks(recheck)
                                codeEditor.postDelayed(recheck, 40)
                            }
                        })
                    } else {
                        if (!readOnly) {
                            addTextChangedListener(SimpleTextWatcher { value ->
                                status?.text = "$label: $value"
                                actionRuntime.invoke(controlId, "input")
                            })
                        }
                    }
                }
                controlRoot.addView(edit, LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    if (fillsHeight || fixedHeight) 0 else ViewGroup.LayoutParams.WRAP_CONTENT,
                    if (fillsHeight || fixedHeight) 1f else 0f
                ))
                syntaxMessage?.let { controlRoot.addView(it, matchWrap()) }
            }
            "checkbox" -> controlRoot.addView(CheckBox(activity).apply {
                text = uiConfiguration.requiredString(control, "label")
                isChecked = uiConfiguration.requiredBoolean(control, "checked")
                setOnCheckedChangeListener { _, checked ->
                    status?.text = "${control.getString("label")}: ${if (checked) "on" else "off"}"
                    actionRuntime.invoke(controlId, "change")
                }
            }, wrapWrap())
            "radioGroup" -> {
                val label = uiConfiguration.requiredString(control, "label")
                controlRoot.addView(fieldLabel(label), matchWrap())
                val options = uiConfiguration.stringArray(control.getJSONArray("options"))
                val selected = uiConfiguration.requiredInt(control, "selectedIndex")
                controlRoot.addView(RadioGroup(activity).apply {
                    orientation = RadioGroup.VERTICAL
                    options.forEachIndexed { index, option ->
                        addView(RadioButton(activity).apply {
                            text = option
                            id = View.generateViewId()
                            isChecked = index == selected
                        }, wrapWrap())
                    }
                    setOnCheckedChangeListener { group, checkedId ->
                        status?.text =
                            "$label: ${group.findViewById<RadioButton>(checkedId).text}"
                        actionRuntime.invoke(controlId, "change")
                    }
                }, matchWrap())
            }
            "slider" -> {
                val label = uiConfiguration.requiredString(control, "label")
                val min = uiConfiguration.requiredInt(control, "min")
                val max = uiConfiguration.requiredInt(control, "max")
                val initialValue = uiConfiguration.requiredInt(control, "value")
                controlRoot.addView(fieldLabel("$label: $initialValue"), matchWrap())
                controlRoot.addView(SeekBar(activity).apply {
                    this.max = max - min
                    progress = initialValue - min
                    setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                        override fun onProgressChanged(
                            seekBar: SeekBar,
                            progress: Int,
                            fromUser: Boolean
                        ) {
                            status?.text = "$label: ${progress + min}"
                            if (fromUser) actionRuntime.invoke(controlId, "input")
                        }

                        override fun onStartTrackingTouch(seekBar: SeekBar) = Unit
                        override fun onStopTrackingTouch(seekBar: SeekBar) = Unit
                    })
                }, matchWrap())
            }
            "list" -> {
                val label = uiConfiguration.requiredString(control, "label")
                controlRoot.addView(fieldLabel(label), matchWrap())
                val options = uiConfiguration.stringArray(control.getJSONArray("options"))
                val fillsHeight = uiConfiguration.optionalDimension(control, "height") != null
                val listHeight = if (fillsHeight) 0 else dp(160)
                val listWeight = if (fillsHeight) 1f else 0f
                val canReorder = control.optJSONObject("actions")?.has("reorder") == true
                controlRoot.addView(ListView(activity).apply {
                    if (canReorder) ListReorder.track(this)
                    if (control.has("contextMenu")) {
                        ListContextMenus.seed(this, control.getJSONArray("contextMenu"))
                    }
                    adapter = if (canReorder) {
                        ReorderArrayAdapter(activity, options, optionPalette)
                    } else {
                        optionAdapter(
                            options,
                            android.R.layout.simple_list_item_activated_1,
                            optionPalette
                        )
                    }
                    tag = optionPalette
                    choiceMode = ListView.CHOICE_MODE_SINGLE
                    setItemChecked(uiConfiguration.requiredInt(control, "selectedIndex"), true)
                    setOnItemClickListener { _, _, position, _ ->
                        val item = adapter?.getItem(position)?.toString() ?: return@setOnItemClickListener
                        status?.text = "$label: $item"
                        actionRuntime.invoke(controlId, "change")
                    }
                    val emptyPress = if (control.has("contextMenu")) {
                        GestureDetector(activity, object : GestureDetector.SimpleOnGestureListener() {
                            override fun onLongPress(event: MotionEvent) {
                                val position = this@apply.pointToPosition(event.x.toInt(), event.y.toInt())
                                if (position != AdapterView.INVALID_POSITION) return
                                // Empty space stays index -1 and does not change the selected row.
                                actionRuntime.invoke(controlId, "context", index = -1)
                                showContextMenu(this@apply, this@apply)
                            }
                        })
                    } else {
                        null
                    }
                    if (control.has("contextMenu")) {
                        setOnItemLongClickListener { _, view, position, _ ->
                            setItemChecked(position, true)
                            actionRuntime.invoke(controlId, "context", index = position)
                            showContextMenu(this, view)
                            true
                        }
                    }
                    // The window itself scrolls. A list without reorder still has to
                    // scroll its own rows, or records below the viewport cannot be
                    // reached. A reorder list uses the drag to move a row instead.
                    setOnTouchListener { view, event ->
                        val scrollingList = view as ListView
                        val secondary = event.actionMasked == MotionEvent.ACTION_DOWN &&
                            event.buttonState and MotionEvent.BUTTON_SECONDARY != 0
                        if (secondary && control.has("contextMenu")) {
                            val position = scrollingList.pointToPosition(
                                event.x.toInt(), event.y.toInt())
                            val index = if (position == AdapterView.INVALID_POSITION) -1 else position
                            if (index >= 0) scrollingList.setItemChecked(index, true)
                            actionRuntime.invoke(controlId, "context", index = index)
                            val row = if (index >= 0) {
                                scrollingList.getChildAt(index - scrollingList.firstVisiblePosition)
                            } else {
                                null
                            }
                            showContextMenu(scrollingList, row ?: scrollingList)
                            return@setOnTouchListener true
                        }
                        if (emptyPress != null) emptyPress.onTouchEvent(event)
                        if (canReorder) {
                            return@setOnTouchListener ListReorder.onTouch(
                                scrollingList, event, controlId, actionRuntime)
                        }
                        if (event.actionMasked == MotionEvent.ACTION_DOWN) {
                            val canScroll = scrollingList.canScrollVertically(1) ||
                                scrollingList.canScrollVertically(-1)
                            scrollingList.parent?.requestDisallowInterceptTouchEvent(canScroll)
                        }
                        false
                    }
                    if (canReorder) {
                        setOnKeyListener { _, keyCode, event ->
                            if (keyCode == KeyEvent.KEYCODE_ESCAPE &&
                                event.action == KeyEvent.ACTION_UP &&
                                ListReorder.state(this)?.armed == true) {
                                ListReorder.cancel(this, controlId, actionRuntime)
                                true
                            } else {
                                false
                            }
                        }
                    }
                    if (fillsHeight) {
                        addOnLayoutChangeListener { view, _, _, _, _, _, _, _, _ ->
                            stretchPercentHeightList(view as ListView)
                        }
                    }
                }, LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    listHeight,
                    listWeight
                ))
            }
            "tabs" -> {
                val header = LinearLayout(activity).apply {
                    orientation = LinearLayout.HORIZONTAL
                    gravity = Gravity.CENTER_VERTICAL
                }
                val pageBox = LinearLayout(activity).apply {
                    orientation = LinearLayout.VERTICAL
                }
                val pageViews = mutableListOf<View>()
                val tabButtons = mutableListOf<Button>()
                if (control.has("leading")) {
                    val leading = control.getJSONArray("leading")
                    for (index in 0 until leading.length()) {
                        render(leading.getString(index), header, inheritedForeground = textColor)
                    }
                }
                val children = control.getJSONArray("children")
                for (index in 0 until children.length()) {
                    val childId = children.getString(index)
                    val title = tabTitle(controls.getJSONObject(childId), childId)
                    val before = pageBox.childCount
                    render(childId, pageBox, inheritedForeground = textColor)
                    val page = if (pageBox.childCount > before) {
                        pageBox.getChildAt(pageBox.childCount - 1)
                    } else {
                        View(activity).also { pageBox.addView(it, LinearLayout.LayoutParams(0, 0)) }
                    }
                    val tab = Button(activity).apply {
                        text = title
                        isAllCaps = false
                        minWidth = 0
                        minimumWidth = 0
                        minHeight = 0
                        minimumHeight = 0
                        setPadding(dp(12), dp(6), dp(12), dp(6))
                        setBackgroundColor(Color.TRANSPARENT)
                        setOnClickListener {
                            selectTab(controlRoot, index, true)
                            status?.text = title
                            actionRuntime.invoke(controlId, "change")
                        }
                    }
                    header.addView(tab, wrapWrap())
                    pageViews.add(page)
                    tabButtons.add(tab)
                }
                controlRoot.addView(header, matchWrap())
                controlRoot.addView(pageBox, matchWrap())
                tabStrips[controlRoot] = TabStrip(pageViews, tabButtons, 0)
                selectTab(
                    controlRoot,
                    uiConfiguration.requiredInt(control, "selectedIndex"),
                    true
                )
            }
            "panel" -> {
                val children = control.getJSONArray("children")
                for (index in 0 until children.length()) {
                    render(children.getString(index), controlRoot, inheritedForeground = textColor)
                }
            }
            "group" -> {
                val layout = control.optJSONObject("layout")
                if (control.has("aspectRatio") || parent in aspectGroups) {
                    aspectGroups.add(controlRoot)
                    controlRoot.minimumWidth = 0
                    controlRoot.minimumHeight = 0
                    controlRoot.isBaselineAligned = false
                }
                controlRoot.orientation = uiConfiguration.orientationFor(
                    layout, activity.resources.configuration.screenWidthDp
                )
                val spread = layout?.let {
                    uiConfiguration.optionalBoolean(it, "spread", defaultValue = true)
                } ?: true
                groupedParents.add(controlRoot)
                val align = layout?.let { uiConfiguration.optionalString(it, "align") }.orEmpty()
                if (align.isNotEmpty()) {
                    groupAlign[controlRoot] = align
                }
                if (controlRoot.orientation == LinearLayout.HORIZONTAL) {
                    // Baseline alignment ignores vertical gravity, so a button
                    // would stay on the caption instead of the field.
                    controlRoot.isBaselineAligned = false
                }
                if (controlRoot.orientation == LinearLayout.HORIZONTAL && !spread) {
                    packedParents.add(controlRoot)
                }
                if (layout?.has("media") == true) {
                    responsiveGroups.add(ResponsiveGroup(controlId, controlRoot, layout, spread))
                }
                val children = control.getJSONArray("children")
                for (index in 0 until children.length()) {
                    render(children.getString(index), controlRoot, inheritedForeground = textColor)
                }
                if (control.optJSONObject("actions")?.has("click") == true) {
                    controlRoot.isClickable = true
                    controlRoot.isFocusable = true
                    controlRoot.contentDescription = "Choose color"
                    controlRoot.setOnClickListener { actionRuntime.invoke(controlId, "click") }
                }
            }
            "scrollPanel" -> {
                val label = uiConfiguration.requiredString(control, "label")
                val panelHeight = uiConfiguration.requiredDimension(control, "height")
                controlRoot.addView(fieldLabel(label), matchWrap())
                val childList = LinearLayout(activity).apply {
                    orientation = LinearLayout.VERTICAL
                    setPadding(dp(8), dp(4), dp(8), dp(4))
                }
                val children = control.getJSONArray("children")
                for (index in 0 until children.length()) {
                    render(children.getString(index), childList, inheritedForeground = textColor)
                }
                val scrollView = ScrollView(activity).apply {
                    isFillViewport = true
                    addView(childList, ViewGroup.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT,
                        ViewGroup.LayoutParams.WRAP_CONTENT
                    ))
                }
                controlRoot.addView(scrollView, LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    panelHeight.pixels?.let(::dp) ?: 0
                ))
                percentHeightTarget = scrollView
            }
            "image" -> {
                controlRoot.addView(ImageView(activity).apply {
                    scaleType = ImageView.ScaleType.FIT_CENTER
                    adjustViewBounds = false
                }, LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.MATCH_PARENT
                ))
            }
            "wireframe" -> {
                controlRoot.addView(WireframeView(activity), LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.MATCH_PARENT
                ))
            }
            "graphics" -> {
                val host = (activity as MainActivity).graphicsHost
                    ?: throw IllegalStateException("Graphics is unavailable.")
                val background = palette?.background ?: 0xFF101418.toInt()
                val scene = if (control.has("scene")) control.optString("scene", "") else ""
                val surface = host.createView(controlId, background, scene.ifEmpty { null })
                controlRoot.addView(surface, LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.MATCH_PARENT
                ))
            }
            "dialog" -> {
                dialogTitle = uiConfiguration.requiredString(control, "label")
                val children = control.getJSONArray("children")
                for (index in 0 until children.length()) {
                    render(children.getString(index), controlRoot, inheritedForeground = textColor)
                }
            }
            else -> throw IllegalArgumentException("Unsupported control type.")
        }

        controlRoot.tag = controlViewMarker
        if (palette != null) {
            applyColors(controlRoot, palette.background, palette.foreground)
        } else if (textColor != null) {
            applyInheritedTextColor(controlRoot, textColor)
        }
        val iconName = if (type == "button") uiConfiguration.optionalString(control, "icon") else ""
        if (iconName.isNotEmpty()) {
            val imageButton = controlRoot.getChildAt(0) as? ImageButton
            if (imageButton != null) {
                val color = palette?.foreground ?: textColor ?: Color.WHITE
                imageButton.setImageDrawable(buttonIcon(iconName, color, dp(22)))
                imageButton.imageTintList = null
                buttonIconInk[imageButton] = color
            }
        }
        // The Material underline is transparent, so on a dark panel the field
        // and its hint disappear. A solid face keeps the entry readable.
        paintInputs(controlRoot, palette)
        val revealedField = passwordField
        val revealedToggle = passwordToggle
        if (revealedField != null && revealedToggle != null) {
            PasswordToggle.setHidden(revealedField, revealedToggle, true)
        }
        if (control.has("fontSize")) {
            applyFontSize(controlRoot, uiConfiguration.fontSize(control))
        }
        applyBorder(
            control,
            if (type == "button") controlRoot.getChildAt(0) else controlRoot
        )
        dom.register(controlId, controlRoot)
        if ((type == "textField" || type == "textArea") && control.opt("plainKeys") == true) {
            dom.setPlainKeys(controlId, true)
        }
        val title = dialogTitle
        if (title != null) {
            // A dialog is its own window. Adding it to the parent would leave a
            // hole in the page, and hiding that hole would not present it modally.
            val pad = dp(16)
            controlRoot.setPadding(pad, pad, pad, pad)
            val fill = palette?.background
            val dialogStyle = if (fill != null && luminance(fill) < 0.4) {
                android.R.style.Theme_Material_Dialog
            } else {
                android.R.style.Theme_Material_Light_Dialog
            }
            val dialog = Dialog(activity, dialogStyle)
            dialog.setTitle(title)
            dialog.setCancelable(true)
            dialog.setCanceledOnTouchOutside(false)
            dialog.setContentView(controlRoot, ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ))
            modalDialogs[controlId] = dialog
            return
        }
        val widthDimension = uiConfiguration.optionalDimension(control, "width")
        val heightDimension = if (type == "scrollPanel") {
            null
        } else {
            uiConfiguration.optionalDimension(control, "height")
        }
        val isCentered = uiConfiguration.optionalBoolean(control, "center")
        val maxWidth = if (control.has("maxWidth")) {
            uiConfiguration.positiveInt(control, "maxWidth")
        } else {
            null
        }
        if (isCentered) controlRoot.gravity = Gravity.CENTER_HORIZONTAL
        val fillsFromChildren = heightDimension == null && containsPercentHeight(control)
        val margin = if (control.has("margin")) {
            dp(uiConfiguration.nonNegativeInt(control, "margin"))
        } else {
            0
        }
        val spec = ChildLayoutSpec(
            controlId = controlId,
            view = controlRoot,
            parent = parent,
            type = type,
            centered = centered,
            isCentered = isCentered,
            widthDimension = widthDimension,
            heightDimension = heightDimension,
            maxWidth = maxWidth,
            margin = margin,
            fillsFromChildren = fillsFromChildren,
            matchField = uiConfiguration.optionalBoolean(control, "matchField")
        )
        val params = applyChildLayoutParams(spec, attachOnly = true)
        val requestedPadding = if (control.has("padding")) {
            dp(uiConfiguration.nonNegativeInt(control, "padding"))
        } else {
            0
        }
        // The border is a background stroke. Children are drawn on top of it, so a
        // group needs padding at least as thick as the stroke or the cells cover
        // the line. Buttons draw the stroke on the button itself.
        val padding = if (type == "button") {
            requestedPadding
        } else {
            maxOf(requestedPadding, borderThickness(control))
        }
        if (control.has("padding") || padding > 0) {
            controlRoot.setPadding(padding, padding, padding, padding)
        }
        val siblingSpecs = childLayoutSpecs.getOrPut(parent) { mutableListOf() }
        siblingSpecs.removeAll { !dom.isRegistered(it.controlId) }
        siblingSpecs.add(spec)
        parent.addView(controlRoot, params)
        if (spec.matchField) {
            val listener = View.OnLayoutChangeListener { _, _, _, _, _, _, _, _, _ ->
                syncMatchField(spec)
            }
            spec.view.addOnLayoutChangeListener(listener)
            spec.parent.addOnLayoutChangeListener(listener)
            spec.parent.post { syncMatchField(spec) }
        }
        if (control.has("media")) {
            observeResponsiveVisibility(
                controlId, controlRoot, parent, control.getJSONArray("media")
            )
        }
        val fittedRatio = if (control.has("aspectRatio")) {
            uiConfiguration.aspectRatio(control)
        } else {
            null
        }
        if (fittedRatio != null) {
            aspectTargets[controlRoot] = fittedRatio to spec
            observeAspect(controlRoot, fittedRatio, spec)
        } else {
            if (isCentered) observeHorizontalCentering(spec)
            observePercentDimensions(controlId, controlRoot, parent, widthDimension, heightDimension, maxWidth, spec)
        }
        percentHeightTarget?.let { target ->
            observePercentDimensions(
                controlId,
                target,
                parent,
                null,
                uiConfiguration.requiredDimension(control, "height")
            )
        }
    }

    internal fun setDialogVisible(id: String, visible: Boolean): Boolean {
        val dialog = modalDialogs[id] ?: return false
        if (visible) {
            if (!dialog.isShowing) {
                dialog.show()
                val screen = activity.resources.displayMetrics.widthPixels
                val available = (screen - dp(32)).coerceAtLeast(dp(200))
                dialog.window?.setLayout(
                    minOf(dp(360), available),
                    ViewGroup.LayoutParams.WRAP_CONTENT
                )
            }
        } else if (dialog.isShowing) {
            dialog.dismiss()
        }
        return true
    }

    internal fun hasDialog(id: String): Boolean = modalDialogs.containsKey(id)

    internal fun releaseDialog(id: String) {
        val dialog = modalDialogs.remove(id) ?: return
        if (dialog.isShowing) dialog.dismiss()
    }

    fun updateResponsiveLayout(widthDp: Int, changedRootParent: LinearLayout? = null) {
        currentWidthDp = widthDp
        val changedParents = HashSet<LinearLayout>()
        if (changedRootParent != null) {
            changedParents.add(changedRootParent)
        }

        val groupIterator = responsiveGroups.iterator()
        while (groupIterator.hasNext()) {
            val group = groupIterator.next()
            if (!dom.isRegistered(group.controlId)) {
                groupIterator.remove()
                childLayoutSpecs.remove(group.view)
                packedParents.remove(group.view)
                groupedParents.remove(group.view)
                groupAlign.remove(group.view)
                continue
            }
            val newOrientation = uiConfiguration.orientationFor(group.layout, widthDp)
            val shouldPack = newOrientation == LinearLayout.HORIZONTAL && !group.spread
            val packChanged = if (shouldPack) packedParents.add(group.view) else packedParents.remove(group.view)
            if (newOrientation == LinearLayout.HORIZONTAL) {
                group.view.isBaselineAligned = false
            }
            if (group.view.orientation != newOrientation || packChanged) {
                group.view.orientation = newOrientation
                changedParents.add(group.view)
            }
        }

        for (parent in changedParents) {
            val specs = childLayoutSpecs[parent] ?: continue
            val specIterator = specs.iterator()
            while (specIterator.hasNext()) {
                val spec = specIterator.next()
                if (!dom.isRegistered(spec.controlId)) {
                    specIterator.remove()
                    continue
                }
                applyChildLayoutParams(spec, attachOnly = false)
            }
        }

        val callbackIterator = responsiveCallbacks.iterator()
        while (callbackIterator.hasNext()) {
            val (controlId, callback) = callbackIterator.next()
            if (!dom.isRegistered(controlId)) {
                callbackIterator.remove()
                continue
            }
            callback()
        }

        val centeredIterator = centeredParents.iterator()
        while (centeredIterator.hasNext()) {
            val parent = centeredIterator.next()
            val hasRegistered = childLayoutSpecs[parent]?.any { dom.isRegistered(it.controlId) } == true
            if (!hasRegistered) {
                centeredIterator.remove()
                continue
            }
            refreshCenteredChildren(parent)
        }
        refitAspect()
    }

    // Rotation and shown or hidden columns change the width left for the square.
    internal fun refitAspect() {
        for ((target, fitted) in aspectTargets) {
            if (target.isAttachedToWindow) scheduleAspect(target, fitted.first, fitted.second)
        }
    }

    internal fun trackLayout(view: LinearLayout, layout: JSONObject?) {
        groupedParents.add(view)
        val align = layout?.let { uiConfiguration.optionalString(it, "align") }.orEmpty()
        if (align.isNotEmpty()) {
            groupAlign[view] = align
        }
        if (view.orientation == LinearLayout.HORIZONTAL) {
            view.isBaselineAligned = false
        }
    }

    private fun crossAlign(parent: LinearLayout): String {
        if (parent !in groupedParents) return ""
        val explicit = groupAlign[parent]
        if (!explicit.isNullOrEmpty()) return explicit
        return if (parent.orientation == LinearLayout.HORIZONTAL) "center" else ""
    }

    private fun childGravity(
        spec: ChildLayoutSpec,
        parentHorizontal: Boolean,
        width: Int,
        height: Int
    ): Int {
        val align = crossAlign(spec.parent)
        val stretchesHeight = height == ViewGroup.LayoutParams.MATCH_PARENT
        val stretchesWidth = width == ViewGroup.LayoutParams.MATCH_PARENT || width == 0
        var vertical = 0
        var horizontal = if (spec.isCentered) Gravity.CENTER_HORIZONTAL else 0
        if (parentHorizontal && !stretchesHeight && align.isNotEmpty()) {
            vertical = when (align) {
                "end" -> Gravity.BOTTOM
                "start" -> Gravity.TOP
                "center" -> Gravity.CENTER_VERTICAL
                else -> 0
            }
        } else if (!parentHorizontal && !stretchesWidth && !spec.isCentered && align.isNotEmpty()) {
            horizontal = when (align) {
                "end" -> Gravity.END
                "start" -> Gravity.START
                "center" -> Gravity.CENTER_HORIZONTAL
                else -> 0
            }
        }
        return if (vertical == 0 && horizontal == 0) -1 else vertical or horizontal
    }

    private fun applyChildLayoutParams(spec: ChildLayoutSpec, attachOnly: Boolean): LinearLayout.LayoutParams {
        val parentHorizontal = spec.parent.orientation == LinearLayout.HORIZONTAL
        val parentPacksChildren = spec.parent in packedParents
        val heightPercent = spec.heightDimension?.percent
        val width = spec.widthDimension?.pixels?.let(::dp)
            ?: if (spec.widthDimension?.percent != null) 0
            else if (spec.centered && spec.type == "label") ViewGroup.LayoutParams.WRAP_CONTENT
            else if (parentHorizontal && !spec.isCentered && !parentPacksChildren) 0
            else if (parentHorizontal && !spec.isCentered) ViewGroup.LayoutParams.WRAP_CONTENT
            else if (spec.isCentered) ViewGroup.LayoutParams.WRAP_CONTENT
            else ViewGroup.LayoutParams.MATCH_PARENT
        val height = when {
            spec.heightDimension?.pixels != null -> dp(spec.heightDimension.pixels)
            heightPercent != null && parentHorizontal -> ViewGroup.LayoutParams.MATCH_PARENT
            heightPercent != null -> 0
            spec.fillsFromChildren && parentHorizontal -> ViewGroup.LayoutParams.MATCH_PARENT
            spec.fillsFromChildren -> 0
            else -> ViewGroup.LayoutParams.WRAP_CONTENT
        }
        val weight = when {
            spec.matchField -> 0f
            heightPercent != null && !parentHorizontal -> (heightPercent / 100.0).toFloat()
            spec.fillsFromChildren && !parentHorizontal -> 1f
            spec.widthDimension == null && parentHorizontal && !spec.isCentered && !parentPacksChildren -> 1f
            else -> 0f
        }
        val square = if (spec.matchField && spec.matchedSide > 0) spec.matchedSide else 0
        spec.baseWidth = width
        spec.baseWeight = weight
        val laidWidth = if (square > 0) square else width
        val laidHeight = if (square > 0) square else height
        val gravity = childGravity(spec, parentHorizontal, laidWidth, laidHeight)
        if (attachOnly) {
            return LinearLayout.LayoutParams(laidWidth, laidHeight, weight).apply {
                this.gravity = gravity
                setMargins(spec.margin, spec.margin, spec.margin, spec.margin)
            }
        }
        val params = (spec.view.layoutParams as? LinearLayout.LayoutParams)
            ?: LinearLayout.LayoutParams(laidWidth, laidHeight, weight)
        var changed = params !== spec.view.layoutParams
        if (params.width != laidWidth) {
            params.width = laidWidth
            changed = true
        }
        if (params.height != laidHeight) {
            params.height = laidHeight
            changed = true
        }
        if (params.weight != weight) {
            params.weight = weight
            changed = true
        }
        if (params.gravity != gravity) {
            params.gravity = gravity
            changed = true
        }
        if (params.leftMargin != spec.margin || params.topMargin != spec.margin ||
            params.rightMargin != spec.margin || params.bottomMargin != spec.margin
        ) {
            params.setMargins(spec.margin, spec.margin, spec.margin, spec.margin)
            changed = true
        }
        if (changed) {
            spec.view.layoutParams = params
        }
        return params
    }

    private fun syncMatchField(spec: ChildLayoutSpec) {
        if (!spec.matchField || spec.parent.orientation != LinearLayout.HORIZONTAL) return
        val specs = childLayoutSpecs[spec.parent] ?: return
        var target = 0
        for (sibling in specs) {
            if (sibling.matchField || sibling.view.visibility != View.VISIBLE) continue
            if (sibling.view.height > target) target = sibling.view.height
        }
        if (target <= 0) return
        if (spec.matchedSide != target) {
            spec.matchedSide = target
            val params = spec.view.layoutParams as? LinearLayout.LayoutParams
            if (params != null &&
                (params.width != target || params.height != target || params.weight != 0f)
            ) {
                params.width = target
                params.height = target
                params.weight = 0f
                spec.view.layoutParams = params
            }
        }
        syncGroupIcon(spec.view)
    }

    internal fun selectTab(root: View, index: Int, reveal: Boolean): Boolean {
        val strip = tabStrips[root] ?: return false
        if (index !in strip.pages.indices) return false
        val open = reveal || strip.pages.any { it.visibility == View.VISIBLE }
        strip.index = index
        strip.pages.forEachIndexed { pageIndex, page ->
            val selected = pageIndex == index
            page.visibility = if (open && selected) View.VISIBLE else View.GONE
            val tab = strip.tabs[pageIndex]
            tab.setTypeface(null, if (selected) Typeface.BOLD else Typeface.NORMAL)
            val ink = tab.currentTextColor
            tab.setBackgroundColor(
                if (selected) Color.argb(40, Color.red(ink), Color.green(ink), Color.blue(ink))
                else Color.TRANSPARENT
            )
        }
        return true
    }

    internal fun tabIndex(root: View): Int = tabStrips[root]?.index ?: -1

    internal fun setButtonIcon(button: ImageButton, name: String) {
        if (name.isEmpty() || name !in uiConfiguration.buttonIconNames) {
            throw IllegalArgumentException(
                "Icon must be add, apply, assets, back, delete, design, down, edit, embed, forward, import, open, preview, save, script, settings, or up."
            )
        }
        val color = buttonIconInk[button] ?: Color.WHITE
        button.setImageDrawable(buttonIcon(name, color, dp(22)))
        button.imageTintList = null
        buttonIconInk[button] = color
    }

    private fun tabTitle(page: JSONObject, id: String): String {
        val title = uiConfiguration.optionalString(page, "title")
        if (title.isNotEmpty()) return title
        val label = uiConfiguration.optionalString(page, "label")
        if (label.isNotEmpty()) return label
        val text = uiConfiguration.optionalString(page, "text")
        if (text.isNotEmpty()) return text
        return id
    }

    internal fun setGroupIcon(view: View, name: String) {
        if (name.isNotEmpty() && name !in uiConfiguration.buttonIconNames) {
            throw IllegalArgumentException(
                "Icon must be add, apply, assets, back, delete, design, down, edit, embed, forward, import, open, preview, save, script, settings, or up."
            )
        }
        if (name.isEmpty()) groupIcons.remove(view) else groupIcons[view] = name
        syncGroupIcon(view)
    }

    private fun groupInk(view: View): Int {
        val overlay = overlayPaint[view]
        val base = basePaint[view]
        return overlay?.foreground ?: base?.foreground ?: Color.WHITE
    }

    private fun syncGroupIcon(view: View) {
        val name = groupIcons[view]
        val existing = view.findViewWithTag<ImageView>("marino-icon")
        if (name.isNullOrEmpty()) {
            drawnGroupIcons.remove(view)
            if (existing != null && view is ViewGroup) view.removeView(existing)
            return
        }
        if (view !is ViewGroup) return
        val content = (view.height - view.paddingTop - view.paddingBottom).coerceAtLeast(0)
        if (content < 8) return
        if (existing != null && drawnGroupIcons[view] == "$name:$content") return
        val image = existing ?: ImageView(activity).also {
            it.tag = "marino-icon"
            it.scaleType = ImageView.ScaleType.FIT_CENTER
            view.addView(it)
        }
        val params = (image.layoutParams as? LinearLayout.LayoutParams)
            ?: LinearLayout.LayoutParams(content, content)
        if (params.width != content || params.height != content || params.gravity != Gravity.CENTER) {
            params.width = content
            params.height = content
            params.gravity = Gravity.CENTER
            image.layoutParams = params
        }
        image.setImageDrawable(buttonIcon(name, groupInk(view), content))
        drawnGroupIcons[view] = "$name:$content"
    }

    private fun observeHorizontalCentering(spec: ChildLayoutSpec) {
        val parent = spec.parent
        spec.view.addOnLayoutChangeListener { _, _, _, _, _, _, _, _, _ ->
            refreshCenteredChildren(parent)
        }
        if (centeredParents.add(parent)) {
            parent.addOnLayoutChangeListener { _, _, _, _, _, _, _, _, _ ->
                refreshCenteredChildren(parent)
            }
        }
        parent.post { refreshCenteredChildren(parent) }
    }

    internal fun refreshCenteredChildren(parent: LinearLayout) {
        val specs = childLayoutSpecs[parent]?.filter { dom.isRegistered(it.controlId) } ?: return
        if (parent.orientation != LinearLayout.HORIZONTAL) {
            for (spec in specs) {
                if (!spec.isCentered || spec.view in aspectTargets) continue
                val params = spec.view.layoutParams as? LinearLayout.LayoutParams ?: continue
                if (params.leftMargin != spec.margin || params.rightMargin != spec.margin) {
                    params.setMargins(spec.margin, params.topMargin, spec.margin, params.bottomMargin)
                    spec.view.layoutParams = params
                }
            }
            return
        }
        val available = parent.width - parent.paddingLeft - parent.paddingRight
        if (available <= 0) return
        val visibleSpecs = specs.filter { it.view.visibility != View.GONE }
        val visibleCentered = visibleSpecs.filter { it.isCentered && it.view !in aspectTargets }
        if (visibleCentered.isEmpty()) return
        val hasFlexibleChild = visibleSpecs.any {
            !it.isCentered && it.baseWeight > 0f && it.maxWidth == null
        }
        var usedWidth = 0
        for (spec in visibleSpecs) {
            val contentWidth = childContentWidth(spec)
            if (contentWidth <= 0) return
            usedWidth += contentWidth + spec.margin * 2
        }
        val remaining = if (hasFlexibleChild) 0 else (available - usedWidth).coerceAtLeast(0)
        val extra = remaining / (2 * visibleCentered.size)
        for (spec in visibleCentered) {
            val params = spec.view.layoutParams as? LinearLayout.LayoutParams ?: continue
            val left = spec.margin + extra
            val right = spec.margin + extra
            if (params.leftMargin != left || params.rightMargin != right) {
                params.setMargins(left, params.topMargin, right, params.bottomMargin)
                spec.view.layoutParams = params
            }
        }
    }

    private fun childContentWidth(spec: ChildLayoutSpec): Int {
        val laidOut = spec.view.width
        if (laidOut > 0) return laidOut
        val paramWidth = (spec.view.layoutParams as? ViewGroup.LayoutParams)?.width ?: 0
        if (paramWidth > 0) return paramWidth
        return spec.view.measuredWidth
    }

    private fun observeResponsiveVisibility(
        controlId: String,
        view: View,
        parent: ViewGroup,
        media: JSONArray
    ) {
        fun apply(widthDp: Int) {
            val visibility = if (
                uiConfiguration.resolveControlVisibility(media, widthDp)
            ) View.VISIBLE else View.GONE
            if (view.visibility == visibility) return
            view.visibility = visibility
            refitAspect()
        }
        parent.addOnLayoutChangeListener { _, _, _, _, _, _, _, _, _ ->
            apply(activity.resources.configuration.screenWidthDp)
        }
        responsiveCallbacks.add(controlId to { apply(currentWidthDp) })
        parent.post { apply(activity.resources.configuration.screenWidthDp) }
    }

    private fun findViewport(view: View): View? {
        var node = view.parent as? View
        while (node != null) {
            if (node is ScrollView) return node
            node = node.parent as? View
        }
        return view.rootView
    }

    private fun aspectUsedHeight(view: View, viewport: View): Int {
        var used = 0
        var node: View = view
        while (node !== viewport) {
            val parent = node.parent as? View ?: break
            if (node !== view) {
                val own = node.layoutParams as? ViewGroup.MarginLayoutParams
                used += (own?.topMargin ?: 0) + (own?.bottomMargin ?: 0)
            }
            if (parent === viewport) break
            used += parent.paddingTop + parent.paddingBottom
            if (parent is LinearLayout && parent.orientation == LinearLayout.VERTICAL) {
                for (index in 0 until parent.childCount) {
                    val child = parent.getChildAt(index)
                    if (child.visibility == View.GONE || child === node) continue
                    val margins = child.layoutParams as? ViewGroup.MarginLayoutParams
                    val height = if (child.height > 0) child.height else child.measuredHeight
                    used += height + (margins?.topMargin ?: 0) + (margins?.bottomMargin ?: 0)
                }
            }
            node = parent
        }
        return used
    }

    private fun observeAspect(view: LinearLayout, ratio: Double, spec: ChildLayoutSpec) {
        view.addOnLayoutChangeListener { _, left, top, right, bottom, oldLeft, oldTop, oldRight, oldBottom ->
            if (left == oldLeft && top == oldTop && right == oldRight && bottom == oldBottom) return@addOnLayoutChangeListener
            scheduleAspect(view, ratio, spec)
        }
        val parent = view.parent
        if (parent is LinearLayout) {
            parent.addOnLayoutChangeListener { _, _, _, _, _, _, _, _, _ ->
                val overflow = horizontalOverflow(parent)
                val canShrink = overflow > 1 && view.width > overflow &&
                    aspectAppliedOverflow[view] != overflow
                if (canShrink) aspectOverflow[view] = overflow
                if (canShrink || aspectInputsChanged(view, parent)) {
                    scheduleAspect(view, ratio, spec)
                }
            }
        }
        view.addOnAttachStateChangeListener(object : View.OnAttachStateChangeListener {
            override fun onViewAttachedToWindow(attached: View) {
                ensureAspectViewportWatch(attached)
                scheduleAspect(view, ratio, spec)
            }
            override fun onViewDetachedFromWindow(detached: View) = Unit
        })
        scheduleAspect(view, ratio, spec)
    }

    private fun aspectInputsChanged(view: View, parent: LinearLayout): Boolean {
        val parentWidth = parent.width - parent.paddingLeft - parent.paddingRight
        if (parentWidth <= 0 || view.width <= 0) return false
        val reserve = if (parent.orientation == LinearLayout.HORIZONTAL) {
            horizontalSiblingWidth(view)
        } else {
            0
        }
        val previousWidth = aspectFitParentWidth[view] ?: return true
        val previousReserve = aspectFitReserve[view] ?: return true
        return kotlin.math.abs(parentWidth - previousWidth) > 1 ||
            kotlin.math.abs(reserve - previousReserve) > 1
    }

    // How far the row draws past its parent. A wrap-content column keeps its
    // real width even when that width starts past the right edge.
    private fun horizontalOverflow(parent: LinearLayout): Int {
        if (parent.orientation != LinearLayout.HORIZONTAL || parent.width <= 0) return 0
        var edge = 0
        for (index in 0 until parent.childCount) {
            val child = parent.getChildAt(index)
            if (child.visibility == View.GONE) continue
            val margins = child.layoutParams as? ViewGroup.MarginLayoutParams
            val right = child.right + (margins?.rightMargin ?: 0)
            if (right > edge) edge = right
        }
        return edge - (parent.width - parent.paddingRight)
    }

    private fun scheduleAspect(view: LinearLayout, ratio: Double, spec: ChildLayoutSpec) {
        ensureAspectViewportWatch(view)
        if (!aspectPosted.add(view)) return
        view.post {
            aspectPosted.remove(view)
            if (!view.isAttachedToWindow) return@post
            applyAspect(view, ratio, spec)
        }
    }

    private fun ensureAspectViewportWatch(origin: View) {
        val viewport = findViewport(origin) ?: return
        if (!aspectViewportListening.add(viewport)) return
        viewport.addOnLayoutChangeListener { _, left, top, right, bottom, oldLeft, oldTop, oldRight, oldBottom ->
            if (left == oldLeft && top == oldTop && right == oldRight && bottom == oldBottom) return@addOnLayoutChangeListener
            for ((target, fitted) in aspectTargets) {
                if (target.isAttachedToWindow) scheduleAspect(target, fitted.first, fitted.second)
            }
        }
    }

    // Leave room for the columns beside a square. Explicit widths are used so a
    // column that was hidden during the last measure still keeps its buttons
    // on screen once it is shown. Measuring here reported that column as 0.
    private fun horizontalSiblingWidth(view: View): Int {
        val parent = view.parent as? LinearLayout ?: return 0
        if (parent.orientation != LinearLayout.HORIZONTAL) return 0
        var used = 0
        for (index in 0 until parent.childCount) {
            val child = parent.getChildAt(index)
            if (child === view || child.visibility == View.GONE) continue
            val walked = outerWidth(child)
            val laid = if (child.width > 0) child.width + horizontalMargins(child) else 0
            used += maxOf(walked, laid)
        }
        return used
    }

    private fun horizontalMargins(view: View): Int {
        val margins = view.layoutParams as? ViewGroup.MarginLayoutParams ?: return 0
        return margins.leftMargin + margins.rightMargin
    }

    private fun outerWidth(view: View): Int {
        if (view.visibility == View.GONE) return 0
        return contentWidth(view) + horizontalMargins(view)
    }

    private fun contentWidth(view: View): Int {
        val explicit = view.layoutParams?.width ?: 0
        if (explicit > 0) return explicit
        if (view is ViewGroup) {
            val horizontal = view is LinearLayout &&
                view.orientation == LinearLayout.HORIZONTAL
            var total = 0
            for (index in 0 until view.childCount) {
                val childWidth = outerWidth(view.getChildAt(index))
                if (horizontal) total += childWidth else if (childWidth > total) total = childWidth
            }
            if (total > 0) return total + view.paddingLeft + view.paddingRight
        }
        return if (view.width > 0) view.width else 0
    }

    private fun applyAspect(view: LinearLayout, ratio: Double, spec: ChildLayoutSpec) {
        val parentView = view.parent as? View ?: return
        val viewport = findViewport(view) ?: return
        val parentWidth = parentView.width - parentView.paddingLeft - parentView.paddingRight
        val viewportHeight = viewport.height
        if (parentWidth <= 0 || viewportHeight <= 0) return
        val margin = spec.margin
        val reserve = if (parentView is LinearLayout &&
            parentView.orientation == LinearLayout.HORIZONTAL
        ) {
            horizontalSiblingWidth(view)
        } else {
            0
        }
        var widthCap = parentWidth - margin * 2 - reserve
        spec.widthDimension?.let { dimension ->
            widthCap = minOf(widthCap, dimension.resolve(parentWidth))
        }
        spec.maxWidth?.let { widthCap = minOf(widthCap, dp(it)) }
        var heightCap = viewportHeight - aspectUsedHeight(view, viewport) - margin * 2
        spec.heightDimension?.let { dimension ->
            val cap = if (dimension.percent != null) {
                dimension.resolve(viewportHeight)
            } else {
                dp(dimension.pixels ?: 0)
            }
            heightCap = minOf(heightCap, cap)
        }
        if (heightCap > dp(4)) heightCap -= dp(4)
        widthCap = widthCap.coerceAtLeast(1)
        heightCap = heightCap.coerceAtLeast(1)
        val byWidth = widthCap / ratio
        var fittedWidth: Int
        var fittedHeight: Int
        if (byWidth <= heightCap) {
            fittedWidth = widthCap
            fittedHeight = byWidth.roundToInt().coerceAtLeast(1)
        } else {
            fittedHeight = heightCap
            fittedWidth = (fittedHeight * ratio).roundToInt().coerceAtLeast(1)
        }
        val overflow = aspectOverflow[view] ?: 0
        if (overflow > 1 && view.width > 1) {
            val squeezed = (view.width - overflow).coerceAtLeast(1)
            if (squeezed < fittedWidth) {
                fittedWidth = squeezed
                fittedHeight = (fittedWidth / ratio).roundToInt().coerceAtLeast(1)
            }
        }
        aspectOverflow[view] = 0
        if (overflow > 1) aspectAppliedOverflow[view] = overflow
        val params = view.layoutParams as? LinearLayout.LayoutParams ?: return
        val priorWidth = aspectFitParentWidth[view]
        val priorReserve = aspectFitReserve[view]
        val inputsSame = priorWidth != null && priorReserve != null &&
            kotlin.math.abs(priorWidth - parentWidth) <= 1 &&
            kotlin.math.abs(priorReserve - reserve) <= 1
        if (inputsSame && params.width > 1 && fittedWidth > params.width) {
            fittedWidth = params.width
            if (params.height > 1) fittedHeight = params.height
        }
        var changed = false
        if (kotlin.math.abs(params.width - fittedWidth) > 1) {
            params.width = fittedWidth
            changed = true
        }
        if (kotlin.math.abs(params.height - fittedHeight) > 1) {
            params.height = fittedHeight
            changed = true
        }
        if (params.weight != 0f) {
            params.weight = 0f
            changed = true
        }
        if (params.gravity != Gravity.CENTER_HORIZONTAL) {
            params.gravity = Gravity.CENTER_HORIZONTAL
            changed = true
        }
        if (params.leftMargin != margin || params.topMargin != margin ||
            params.rightMargin != margin || params.bottomMargin != margin
        ) {
            params.setMargins(margin, margin, margin, margin)
            changed = true
        }
        if (changed) view.layoutParams = params
        aspectFitParentWidth[view] = parentWidth
        aspectFitReserve[view] = reserve
        if (fillAspectGroup(view)) {
            view.requestLayout()
        }
    }

    // Equal shares on the group's axis. Other groups keep their own spread.
    private fun fillAspectGroup(view: LinearLayout): Boolean {
        if (view !in aspectGroups) return false
        var changed = false
        val vertical = view.orientation == LinearLayout.VERTICAL
        for (index in 0 until view.childCount) {
            val child = view.getChildAt(index)
            if (child.visibility == View.GONE) continue
            val params = child.layoutParams as? LinearLayout.LayoutParams ?: continue
            val width = if (vertical) ViewGroup.LayoutParams.MATCH_PARENT else 0
            val height = if (vertical) 0 else ViewGroup.LayoutParams.MATCH_PARENT
            var childChanged = false
            if (params.width != width) {
                params.width = width
                childChanged = true
            }
            if (params.height != height) {
                params.height = height
                childChanged = true
            }
            if (params.weight != 1f) {
                params.weight = 1f
                childChanged = true
            }
            if (childChanged) {
                child.layoutParams = params
                changed = true
            }
            if (child is LinearLayout && child in aspectGroups) {
                if (fillAspectGroup(child)) changed = true
            } else if (stretchAspectLeaf(child)) {
                changed = true
            }
        }
        return changed
    }

    private fun stretchAspectLeaf(view: View): Boolean {
        if (view !is ViewGroup) return false
        var changed = false
        for (index in 0 until view.childCount) {
            val child = view.getChildAt(index)
            val params = child.layoutParams ?: continue
            if (params.width != ViewGroup.LayoutParams.MATCH_PARENT ||
                params.height != ViewGroup.LayoutParams.MATCH_PARENT
            ) {
                params.width = ViewGroup.LayoutParams.MATCH_PARENT
                params.height = ViewGroup.LayoutParams.MATCH_PARENT
                child.layoutParams = params
                changed = true
            }
            if (child is TextView) {
                child.gravity = Gravity.CENTER
                child.minWidth = 0
                child.minHeight = 0
                child.minimumWidth = 0
                child.minimumHeight = 0
                child.includeFontPadding = false
            }
        }
        return changed
    }

    private fun observePercentDimensions(
        controlId: String,
        view: View,
        parent: ViewGroup,
        width: UiDimension?,
        height: UiDimension?,
        maxWidth: Int? = null,
        spec: ChildLayoutSpec? = null
    ) {
        if (width?.percent == null && height?.percent == null && maxWidth == null) return
        val initialParams = view.layoutParams as? LinearLayout.LayoutParams ?: return
        val initialWidth = initialParams.width
        val initialWeight = initialParams.weight
        val initialHorizontalMargins = initialParams.leftMargin + initialParams.rightMargin
        fun update() {
            val params = view.layoutParams as? LinearLayout.LayoutParams ?: return
            val baseWidth = spec?.baseWidth ?: initialWidth
            val baseWeight = spec?.baseWeight ?: initialWeight
            val horizontalMargins = spec?.let { it.margin * 2 } ?: initialHorizontalMargins
            var changed = false
            val availableWidth = parent.width - parent.paddingLeft - parent.paddingRight
            if (width?.percent != null) {
                if (availableWidth > 0) {
                    val target = width.resolve(availableWidth)
                    if (params.width != target) {
                        params.width = target
                        changed = true
                    }
                }
            }
            if (maxWidth != null && availableWidth > 0) {
                val available = (availableWidth - horizontalMargins).coerceAtLeast(1)
                val requestedWidth = when {
                    width?.pixels != null -> dp(width.pixels)
                    width?.percent != null -> width.resolve(availableWidth)
                    baseWeight > 0f || baseWidth == ViewGroup.LayoutParams.MATCH_PARENT ->
                        available
                    else -> baseWidth
                }
                val target = minOf(dp(maxWidth), available, requestedWidth.takeIf { it > 0 } ?: available)
                if (params.width != target) {
                    params.width = target
                    changed = true
                }
                if (parent is LinearLayout &&
                    parent.orientation == LinearLayout.HORIZONTAL &&
                    params.weight != 0f
                ) {
                    params.weight = 0f
                    changed = true
                }
            }
            if (height?.percent != null) {
                val available = parent.height - parent.paddingTop - parent.paddingBottom
                if (available > 0) {
                    val target = height.resolve(available)
                    if (params.height != target) {
                        params.height = target
                        changed = true
                    }
                }
            }
            if (changed) view.layoutParams = params
        }
        parent.addOnLayoutChangeListener { _, _, _, _, _, _, _, _, _ -> update() }
        responsiveCallbacks.add(controlId to ::update)
        parent.post { update() }
    }

    // A percentage-height list inside the window ScrollView can be measured as a
    // single row. Grow it to the column, and to at least the screen, so the rows
    // below the fold are inside the list's own scrolling viewport.
    private fun stretchPercentHeightList(list: ListView) {
        var scroll: ScrollView? = null
        var ancestor = list.parent
        while (ancestor != null) {
            if (ancestor is ScrollView) {
                scroll = ancestor
                break
            }
            ancestor = (ancestor as? View)?.parent
        }
        if (scroll == null) return
        val viewport = scroll.height - scroll.paddingTop - scroll.paddingBottom
        if (viewport <= 0) return
        val host = list.parent as? LinearLayout ?: return
        val column = host.parent as? View ?: return
        if (column.height in 1 until viewport) {
            val columnParams = column.layoutParams ?: return
            if (columnParams.height != viewport) {
                columnParams.height = viewport
                (columnParams as? LinearLayout.LayoutParams)?.weight = 0f
                column.layoutParams = columnParams
            }
        }
        val columnInner = column.height - column.paddingTop - column.paddingBottom
        if (host.height + 1 < columnInner) {
            val hostParams = host.layoutParams as? LinearLayout.LayoutParams
            if (hostParams != null &&
                (hostParams.height != ViewGroup.LayoutParams.MATCH_PARENT || hostParams.weight != 0f)
            ) {
                hostParams.height = ViewGroup.LayoutParams.MATCH_PARENT
                hostParams.weight = 0f
                host.layoutParams = hostParams
            }
        }
        val labelSpace = (0 until host.childCount).sumOf { index ->
            val child = host.getChildAt(index)
            if (child === list || child.visibility == View.GONE) {
                0
            } else {
                val params = child.layoutParams as? ViewGroup.MarginLayoutParams
                child.height + (params?.topMargin ?: 0) + (params?.bottomMargin ?: 0)
            }
        }
        val target = columnInner - host.paddingTop - host.paddingBottom - labelSpace
        if (target <= list.height + 1 || target <= 0) return
        val params = list.layoutParams as? LinearLayout.LayoutParams ?: return
        if (params.height == target && params.weight == 0f) return
        params.height = target
        params.weight = 0f
        list.layoutParams = params
    }

    private fun paletteFor(control: JSONObject): OptionPalette? {
        val background = uiConfiguration.backgroundColor(control) ?: themeBackground
        val explicit = uiConfiguration.foregroundColor(control) ?: themeForeground
        val foreground = explicit ?: background?.let { uiConfiguration.contrastForeground(it) }
        if (background == null && foreground == null) return null
        return OptionPalette(background, foreground)
    }

    private fun borderThickness(control: JSONObject): Int {
        if (!control.has("borderStyle") &&
            !control.has("borderColor") &&
            !control.has("borderWidth")) return 0
        val style = if (control.has("borderStyle")) {
            uiConfiguration.optionalString(control, "borderStyle")
        } else {
            "solid"
        }
        if (style == "none") return 0
        val borderUnits = if (control.has("borderWidth")) {
            uiConfiguration.nonNegativeInt(control, "borderWidth")
        } else {
            1
        }
        if (borderUnits == 0) return 0
        return dp(borderUnits).coerceAtLeast(1)
    }

    private fun applyBorder(control: JSONObject, view: View) {
        val width = borderThickness(control)
        if (width == 0) return
        val style = if (control.has("borderStyle")) {
            uiConfiguration.optionalString(control, "borderStyle")
        } else {
            "solid"
        }
        val color = uiConfiguration.borderColor(control) ?: Color.BLACK
        val stroke = GradientDrawable().apply {
            setColor(Color.TRANSPARENT)
            when (style) {
                "dashed" -> setStroke(width, color, width * 4f, width * 2f)
                "dotted" -> setStroke(width, color, width.toFloat(), width.toFloat())
                else -> setStroke(width, color)
            }
        }
        val background = view.background
        view.background = if (background == null) {
            stroke
        } else {
            LayerDrawable(arrayOf(background, stroke))
        }
    }

    private fun applyFontSize(view: View, size: UiConfiguration.FontSize) {
        if (view is TextView) {
            view.setTextSize(TypedValue.COMPLEX_UNIT_DIP, size.cssPixels())
        }
        if (view is ViewGroup) {
            for (index in 0 until view.childCount) {
                val child = view.getChildAt(index)
                if (child.tag !== controlViewMarker) {
                    applyFontSize(child, size)
                }
            }
        }
    }

    private fun optionAdapter(
        items: List<String>,
        layout: Int,
        palette: OptionPalette?
    ): ArrayAdapter<String> =
        if (palette == null) ArrayAdapter(activity, layout, items)
        else ColoredOptionAdapter(activity, layout, items, palette)

    private fun applyColors(
        view: View,
        background: Int?,
        foreground: Int?,
        replace: Boolean = false
    ) {
        if (view is GraphicsPointerTarget) return
        if (view.tag === controlViewMarker && view !in basePaint) {
            basePaint[view] = BasePaint(background, foreground)
        }
        if (background != null) {
            when (val drawable = view.background?.mutate()) {
                null -> view.setBackgroundColor(background)
                is ColorDrawable -> drawable.setColor(background)
                is LayerDrawable -> {
                    val bottom = drawable.getDrawable(0)?.mutate()
                    if (bottom is ColorDrawable) bottom.setColor(background)
                    else view.backgroundTintList = ColorStateList.valueOf(background)
                }
                else -> view.backgroundTintList = ColorStateList.valueOf(background)
            }
        } else if (replace) {
            view.backgroundTintList = null
        }
        if (foreground != null && view is TextView) {
            view.setTextColor(foreground)
            if (view is EditText) view.setHintTextColor(foreground)
        }
        if (view is ViewGroup) {
            for (index in 0 until view.childCount) {
                val child = view.getChildAt(index)
                if (child.tag !== controlViewMarker) {
                    applyColors(child, background, foreground, replace)
                }
            }
        }
    }

    private fun applyInheritedTextColor(view: View, color: Int) {
        if (view is TextView) {
            view.setTextColor(color)
        }
        if (view is ViewGroup) {
            for (index in 0 until view.childCount) {
                val child = view.getChildAt(index)
                if (child.tag !== controlViewMarker) {
                    applyInheritedTextColor(child, color)
                }
            }
        }
    }

    private fun paintInputs(view: View, palette: OptionPalette?) {
        val panel = palette?.background
        val dark = panel != null && uiConfiguration.contrastForeground(panel) == Color.WHITE
        if (view is EditText) {
            paintInput(view, palette)
            return
        }
        if (view is Spinner) {
            paintSpinner(view)
            return
        }
        if (dark && panel != null) {
            val ink = palette.foreground ?: uiConfiguration.contrastForeground(panel)
            val fill = mixColor(panel, Color.WHITE, 0.16f)
            val edge = mixColor(panel, ink, 0.58f)
            when (view) {
                is CheckBox, is RadioButton -> view.buttonTintList = ColorStateList.valueOf(edge)
                is ImageButton -> {
                    view.background = raisedFace(fill, edge)
                    view.backgroundTintList = null
                }
                is Button -> paintRaised(view, fill, edge, ink)
                is ListView -> paintList(view, fill, edge)
                is SeekBar -> {
                    view.progressTintList = ColorStateList.valueOf(edge)
                    view.thumbTintList = ColorStateList.valueOf(ink)
                }
            }
        }
        if (view is ViewGroup) {
            for (index in 0 until view.childCount) {
                val child = view.getChildAt(index)
                if (child.tag !== controlViewMarker) {
                    paintInputs(child, palette)
                }
            }
        }
    }

    private fun raisedFace(fill: Int, edge: Int) = GradientDrawable().apply {
        setColor(fill)
        setStroke(dp(1).coerceAtLeast(1), edge)
        cornerRadius = dp(4).toFloat()
    }

    private fun paintRaised(view: TextView, fill: Int, edge: Int, ink: Int) {
        view.background = raisedFace(fill, edge)
        view.backgroundTintList = null
        view.setTextColor(ink)
    }

    private fun paintList(list: ListView, fill: Int, edge: Int) {
        list.setBackgroundColor(fill)
        list.divider = ColorDrawable(edge)
        list.dividerHeight = dp(1).coerceAtLeast(1)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            list.foreground = GradientDrawable().apply {
                setColor(Color.TRANSPARENT)
                setStroke(dp(1).coerceAtLeast(1), edge)
            }
        }
    }

    private fun paintInput(editText: EditText, palette: OptionPalette?) {
        val panel = palette?.background ?: Color.WHITE
        val dark = uiConfiguration.contrastForeground(panel) == Color.WHITE
        val fill = if (dark) mixColor(panel, Color.WHITE, 0.16f) else panel
        val ink = readableInk(fill, palette?.foreground)
        val stroke = if (dark) mixColor(panel, ink, 0.58f) else mixColor(ink, fill, 0.35f)
        editText.background = GradientDrawable().apply {
            setColor(fill)
            setStroke(dp(1).coerceAtLeast(1), stroke)
            cornerRadius = dp(4).toFloat()
        }
        editText.backgroundTintList = null
        val padH = dp(10)
        val padV = dp(8)
        editText.setPadding(padH, padV, padH, padV)
        editText.setTextColor(ink)
        editText.setHintTextColor(mixColor(ink, fill, 0.42f))
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            editText.setTextCursorDrawable(GradientDrawable().apply {
                setColor(ink)
                setSize(dp(2).coerceAtLeast(2), dp(22))
            })
        }
    }

    // A Material spinner is a faint underline. On a gray panel that does not
    // read as a control, so the closed value sits in the same filled face as a
    // text field, with a chevron, and the opened list uses that face too.
    private fun paintSpinner(spinner: Spinner) {
        val stored = spinner.tag as? OptionPalette
        val panel = stored?.background ?: Color.WHITE
        val dark = uiConfiguration.contrastForeground(panel) == Color.WHITE
        val fill = if (dark) mixColor(panel, Color.WHITE, 0.16f) else panel
        val ink = stored?.foreground ?: readableInk(fill, null)
        val stroke = if (dark) mixColor(panel, ink, 0.58f) else mixColor(ink, fill, 0.45f)
        val box = GradientDrawable().apply {
            setColor(fill)
            setStroke(dp(2).coerceAtLeast(2), stroke)
            cornerRadius = dp(4).toFloat()
        }
        val arrowSize = dp(14).coerceAtLeast(14)
        val arrow = BitmapDrawable(activity.resources, dropdownChevron(arrowSize, ink))
        val layers = LayerDrawable(arrayOf(box, arrow))
        layers.setLayerGravity(1, Gravity.CENTER_VERTICAL or Gravity.END)
        layers.setLayerWidth(1, arrowSize)
        layers.setLayerHeight(1, arrowSize)
        layers.setLayerInsetEnd(1, dp(12))
        spinner.background = layers
        spinner.backgroundTintList = null
        val padH = dp(12)
        val padV = dp(12)
        spinner.setPadding(padH, padV, padH + arrowSize + dp(10), padV)
        spinner.minimumHeight = dp(48)
        spinner.setPopupBackgroundDrawable(GradientDrawable().apply {
            setColor(fill)
            setStroke(dp(2).coerceAtLeast(2), stroke)
            cornerRadius = dp(4).toFloat()
        })
        spinner.dropDownVerticalOffset = padV
        spinner.dropDownWidth = ViewGroup.LayoutParams.MATCH_PARENT
    }

    private fun dropdownChevron(size: Int, color: Int): Bitmap {
        val bitmap = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            this.color = color
            style = Paint.Style.FILL
        }
        canvas.drawPath(Path().apply {
            moveTo(size * 0.18f, size * 0.32f)
            lineTo(size * 0.82f, size * 0.32f)
            lineTo(size * 0.50f, size * 0.76f)
            close()
        }, paint)
        return bitmap
    }

    // Inherited panel text is often white. That color only stays if it still
    // reads on the field face; otherwise the face picks black or white.
    private fun readableInk(fill: Int, requested: Int?): Int {
        if (requested != null && contrastRatio(requested, fill) >= 3.0) return requested
        return uiConfiguration.contrastForeground(fill)
    }

    private fun mixColor(ink: Int, fill: Int, towardFill: Float): Int {
        val t = towardFill.coerceIn(0f, 1f)
        fun channel(from: Int, to: Int) = (from + (to - from) * t).toInt().coerceIn(0, 255)
        return Color.rgb(
            channel(Color.red(ink), Color.red(fill)),
            channel(Color.green(ink), Color.green(fill)),
            channel(Color.blue(ink), Color.blue(fill))
        )
    }

    private fun contrastRatio(first: Int, second: Int): Double {
        val lighter = maxOf(luminance(first), luminance(second))
        val darker = minOf(luminance(first), luminance(second))
        return (lighter + 0.05) / (darker + 0.05)
    }

    private fun luminance(color: Int): Double {
        fun linear(channel: Int): Double {
            val value = channel / 255.0
            return if (value <= 0.04045) value / 12.92 else ((value + 0.055) / 1.055).pow(2.4)
        }
        return 0.2126 * linear(Color.red(color)) +
            0.7152 * linear(Color.green(color)) +
            0.0722 * linear(Color.blue(color))
    }

    private fun containsPercentHeight(control: JSONObject): Boolean {
        if (!control.has("children")) return false
        val children = control.getJSONArray("children")
        for (index in 0 until children.length()) {
            val child = controls.getJSONObject(children.getString(index))
            if (uiConfiguration.optionalDimension(child, "height")?.percent != null) return true
            if (containsPercentHeight(child)) return true
        }
        return false
    }

    private fun fieldLabel(text: String) = TextView(activity).apply {
        this.text = text
        setPadding(0, dp(8), 0, dp(2))
    }

    private fun matchWrap() = LinearLayout.LayoutParams(
        ViewGroup.LayoutParams.MATCH_PARENT,
        ViewGroup.LayoutParams.WRAP_CONTENT
    )

    private fun wrapWrap() = LinearLayout.LayoutParams(
        ViewGroup.LayoutParams.WRAP_CONTENT,
        ViewGroup.LayoutParams.WRAP_CONTENT
    )

    private fun buttonIcon(name: String, color: Int, size: Int): BitmapDrawable {
        val bitmap = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            this.color = color
            style = Paint.Style.STROKE
            strokeWidth = size / 10f
            strokeCap = Paint.Cap.ROUND
            strokeJoin = Paint.Join.ROUND
        }
        fun p(unit: Float) = size * unit / 24f
        fun line(x1: Float, y1: Float, x2: Float, y2: Float) {
            canvas.drawLine(p(x1), p(y1), p(x2), p(y2), paint)
        }
        fun chain(vararg xy: Float) {
            val path = Path()
            path.moveTo(p(xy[0]), p(xy[1]))
            var index = 2
            while (index < xy.size) {
                path.lineTo(p(xy[index]), p(xy[index + 1]))
                index += 2
            }
            canvas.drawPath(path, paint)
        }
        fun box(x: Float, y: Float, w: Float, h: Float) {
            canvas.drawRect(p(x), p(y), p(x + w), p(y + h), paint)
        }
        fun oval(x: Float, y: Float, w: Float, h: Float) {
            canvas.drawOval(p(x), p(y), p(x + w), p(y + h), paint)
        }
        when (name) {
            "edit" -> {
                val body = Path().apply {
                    moveTo(size * 0.20f, size * 0.64f)
                    lineTo(size * 0.58f, size * 0.26f)
                    lineTo(size * 0.74f, size * 0.42f)
                    lineTo(size * 0.36f, size * 0.80f)
                    close()
                }
                canvas.drawPath(body, paint)
                canvas.drawLine(size * 0.20f, size * 0.64f, size * 0.14f, size * 0.86f, paint)
                canvas.drawLine(size * 0.36f, size * 0.80f, size * 0.14f, size * 0.86f, paint)
            }
            "design" -> {
                box(3f, 3f, 7f, 7f)
                box(14f, 3f, 7f, 7f)
                box(3f, 14f, 7f, 7f)
                box(14f, 14f, 7f, 7f)
            }
            "preview" -> {
                oval(2f, 6f, 20f, 12f)
                oval(9f, 9f, 6f, 6f)
            }
            "script" -> {
                box(5f, 3f, 14f, 18f)
                line(8f, 8f, 16f, 8f)
                line(8f, 12f, 16f, 12f)
                line(8f, 16f, 13f, 16f)
            }
            "assets" -> {
                box(3f, 5f, 18f, 14f)
                oval(6.5f, 7.5f, 3f, 3f)
                chain(5f, 16f, 10f, 11f, 14f, 15f, 19f, 10f)
            }
            "save" -> {
                chain(12f, 4f, 12f, 14f, 8f, 10f)
                chain(12f, 14f, 16f, 10f)
                line(5f, 19f, 19f, 19f)
                line(5f, 15f, 5f, 19f)
                line(19f, 15f, 19f, 19f)
            }
            "add" -> {
                line(12f, 5f, 12f, 19f)
                line(5f, 12f, 19f, 12f)
            }
            "open" -> chain(3f, 7f, 9f, 7f, 11f, 9f, 21f, 9f, 21f, 18f, 3f, 18f, 3f, 7f)
            "back" -> {
                line(19f, 12f, 5f, 12f)
                chain(10f, 7f, 5f, 12f, 10f, 17f)
            }
            "forward" -> {
                line(5f, 12f, 19f, 12f)
                chain(14f, 7f, 19f, 12f, 14f, 17f)
            }
            "up" -> chain(6f, 14f, 12f, 8f, 18f, 14f)
            "down" -> chain(6f, 10f, 12f, 16f, 18f, 10f)
            "delete" -> {
                line(4f, 7f, 20f, 7f)
                line(10f, 4f, 14f, 4f)
                line(10f, 4f, 10f, 7f)
                line(14f, 4f, 14f, 7f)
                box(6f, 7f, 12f, 13f)
                line(10f, 11f, 10f, 17f)
                line(14f, 11f, 14f, 17f)
            }
            "apply" -> chain(5f, 12f, 10f, 17f, 19f, 7f)
            "import" -> {
                line(12f, 3f, 12f, 13f)
                chain(8f, 9f, 12f, 13f, 16f, 9f)
                line(4f, 16f, 4f, 20f)
                line(4f, 20f, 20f, 20f)
                line(20f, 20f, 20f, 16f)
            }
            "embed" -> chain(
                15f, 6f, 10f, 6f, 8f, 8f, 8f, 16f, 11f, 19f, 15f, 19f,
                17f, 17f, 17f, 10f, 14f, 8f, 12f, 8f, 11f, 11f, 11f, 15f,
            )
            "settings" -> {
                oval(9f, 9f, 6f, 6f)
                line(12f, 2f, 12f, 6f)
                line(12f, 18f, 12f, 22f)
                line(2f, 12f, 6f, 12f)
                line(18f, 12f, 22f, 12f)
                line(4.9f, 4.9f, 7.8f, 7.8f)
                line(16.2f, 16.2f, 19.1f, 19.1f)
                line(19.1f, 4.9f, 16.2f, 7.8f)
                line(7.8f, 16.2f, 4.9f, 19.1f)
            }
            else -> throw IllegalArgumentException(
                "button.icon must be add, apply, assets, back, delete, design, down, edit, embed, forward, import, open, preview, save, script, settings, or up."
            )
        }
        return BitmapDrawable(activity.resources, bitmap)
    }

    private fun dp(value: Int): Int =
        (value * activity.resources.displayMetrics.density).toInt()

    private fun itemListener(onSelected: (String) -> Unit) =
        object : android.widget.AdapterView.OnItemSelectedListener {
            override fun onItemSelected(
                parent: android.widget.AdapterView<*>,
                view: View?,
                position: Int,
                id: Long
            ) {
                onSelected(parent.getItemAtPosition(position).toString())
            }

            override fun onNothingSelected(parent: android.widget.AdapterView<*>) = Unit
        }
}

internal object PasswordToggle {
    const val TAG = "password-toggle"
    private val suppressed = mutableSetOf<EditText>()

    fun isSuppressed(editText: EditText): Boolean = editText in suppressed

    fun setHidden(editText: EditText, button: ImageButton?, hidden: Boolean) {
        val alreadyHidden = editText.transformationMethod is PasswordTransformationMethod
        if (alreadyHidden != hidden) {
            suppressed.add(editText)
            try {
                val cursor = editText.selectionStart.coerceAtLeast(0)
                editText.transformationMethod = if (hidden) {
                    PasswordTransformationMethod.getInstance()
                } else {
                    null
                }
                val length = editText.text?.length ?: 0
                if (cursor <= length) {
                    editText.setSelection(cursor)
                }
            } finally {
                suppressed.remove(editText)
            }
        }
        if (button != null) {
            sync(button, editText, hidden)
        }
    }

    private fun sync(button: ImageButton, editText: EditText, hidden: Boolean) {
        val size = (24 * editText.resources.displayMetrics.density).toInt().coerceAtLeast(24)
        button.setImageDrawable(eyeDrawable(editText, size, hidden))
        button.contentDescription = if (hidden) "Show password" else "Hide password"
    }

    private fun eyeDrawable(editText: EditText, size: Int, hidden: Boolean): BitmapDrawable {
        val bitmap = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = editText.currentTextColor
            style = Paint.Style.STROKE
            strokeWidth = size / 10f
            strokeCap = Paint.Cap.ROUND
        }
        val inset = size * 0.12f
        canvas.drawOval(RectF(inset, size * 0.28f, size - inset, size * 0.72f), paint)
        paint.style = Paint.Style.FILL
        canvas.drawCircle(size / 2f, size / 2f, size * 0.1f, paint)
        if (!hidden) {
            paint.style = Paint.Style.STROKE
            canvas.drawLine(size * 0.18f, size * 0.82f, size * 0.82f, size * 0.18f, paint)
        }
        return BitmapDrawable(editText.resources, bitmap)
    }
}

internal class WireBox(
    val x: Float,
    val y: Float,
    val w: Float,
    val h: Float,
    val text: String,
    val hot: Boolean
)

internal class WireframeView(context: android.content.Context) : View(context) {
    var canvasWidth = 800f
    var canvasHeight = 600f
    var boxes: List<WireBox> = emptyList()

    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL }
    private val strokePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = 1f
    }
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFF1C2430.toInt()
    }

    init {
        setWillNotDraw(false)
    }

    override fun onDraw(canvas: Canvas) {
        val viewWidth = width.toFloat()
        val viewHeight = height.toFloat()
        if (viewWidth < 2f || viewHeight < 2f) return
        fillPaint.color = 0xFFF7F9FC.toInt()
        canvas.drawRect(0f, 0f, viewWidth, viewHeight, fillPaint)
        val frameWidth = if (canvasWidth > 0f) canvasWidth else 800f
        val frameHeight = if (canvasHeight > 0f) canvasHeight else 600f
        val scale = min(viewWidth / frameWidth, viewHeight / frameHeight)
        if (!scale.isFinite() || scale <= 0f) return
        val originX = (viewWidth - frameWidth * scale) / 2f
        val originY = (viewHeight - frameHeight * scale) / 2f
        fillPaint.color = Color.WHITE
        canvas.drawRect(originX, originY, originX + frameWidth * scale, originY + frameHeight * scale, fillPaint)
        strokePaint.color = 0xFFD0D7E2.toInt()
        strokePaint.strokeWidth = 1f
        canvas.drawRect(originX, originY, originX + frameWidth * scale, originY + frameHeight * scale, strokePaint)
        for (box in boxes) {
            val rx = originX + box.x * scale
            val ry = originY + box.y * scale
            val rw = box.w * scale
            val rh = box.h * scale
            if (rw < 2f || rh < 2f) continue
            fillPaint.color = Color.WHITE
            canvas.drawRect(rx, ry, rx + rw, ry + rh, fillPaint)
            strokePaint.color = if (box.hot) 0xFF2A6FDB.toInt() else 0xFF6B7C90.toInt()
            strokePaint.strokeWidth = if (box.hot) 2f else 1f
            canvas.drawRect(rx, ry, rx + rw, ry + rh, strokePaint)
            if (box.text.isEmpty() || rh < 14f) continue
            textPaint.textSize = if (rh < 18f) 10f else 12f
            var shown = box.text
            val max = (rw - 8f).coerceAtLeast(0f)
            while (shown.length > 1 && textPaint.measureText(shown) > max) {
                shown = shown.dropLast(1)
            }
            if (shown != box.text && shown.length > 1) shown = shown.dropLast(1) + "..."
            canvas.save()
            canvas.clipRect(rx + 2f, ry + 2f, rx + rw - 2f, ry + rh - 2f)
            val baseline = ry + 4f - textPaint.fontMetrics.ascent
            canvas.drawText(shown, rx + 4f, baseline, textPaint)
            canvas.restore()
        }
    }
}
