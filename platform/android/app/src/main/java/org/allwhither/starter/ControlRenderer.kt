package org.allwhither.starter

import android.app.Activity
import android.content.res.ColorStateList
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import android.graphics.drawable.BitmapDrawable
import android.graphics.drawable.ColorDrawable
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.LayerDrawable
import android.os.Build
import android.text.method.PasswordTransformationMethod
import android.util.TypedValue
import kotlin.math.pow
import kotlin.math.roundToInt
import android.view.Gravity
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.view.inputmethod.EditorInfo
import android.text.InputType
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
    private val centeredParents = HashSet<LinearLayout>()
    private val aspectGroups = HashSet<LinearLayout>()
    private val aspectTargets = HashMap<LinearLayout, Pair<Double, ChildLayoutSpec>>()
    private val aspectPosted = HashSet<View>()
    private val aspectViewportListening = HashSet<View>()
    private val responsiveGroups = mutableListOf<ResponsiveGroup>()
    private val childLayoutSpecs = mutableMapOf<LinearLayout, MutableList<ChildLayoutSpec>>()
    private val responsiveCallbacks = mutableListOf<Pair<String, () -> Unit>>()
    private var currentWidthDp = activity.resources.configuration.screenWidthDp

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
        val controlRoot = LinearLayout(activity).apply {
            orientation = LinearLayout.VERTICAL
        }
        val type = uiConfiguration.requiredString(control, "type")
        var percentHeightTarget: View? = null
        var passwordField: EditText? = null
        var passwordToggle: ImageButton? = null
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
                if (icon == "edit") {
                    controlRoot.addView(ImageButton(activity).apply {
                        val name = uiConfiguration.requiredString(control, "text", allowWhitespace = true)
                        scaleType = ImageView.ScaleType.CENTER_INSIDE
                        contentDescription = name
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
                val label = uiConfiguration.requiredString(control, "label")
                controlRoot.addView(fieldLabel(label), matchWrap())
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
                        status?.text = "$label: $value"
                        actionRuntime.invoke(controlId, "change")
                    }
                }, matchWrap())
            }
            "textField" -> {
                val label = uiConfiguration.requiredString(control, "label")
                val isPassword = uiConfiguration.optionalBoolean(control, "password")
                controlRoot.addView(fieldLabel(label), matchWrap())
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
                        status?.text = if (hidden) "$label: hidden" else "$label: $value"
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
                controlRoot.addView(fieldLabel(label), matchWrap())
                controlRoot.addView(EditText(activity).apply {
                    setSingleLine(false)
                    inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_MULTI_LINE
                    gravity = Gravity.TOP or Gravity.START
                    minLines = 3
                    setText(uiConfiguration.stringValue(control, "value", allowEmpty = true))
                    addTextChangedListener(SimpleTextWatcher { value ->
                        status?.text = "$label: $value"
                        actionRuntime.invoke(controlId, "input")
                    })
                }, matchWrap())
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
                controlRoot.addView(ListView(activity).apply {
                    adapter = optionAdapter(
                        options,
                        android.R.layout.simple_list_item_activated_1,
                        optionPalette
                    )
                    tag = optionPalette
                    choiceMode = ListView.CHOICE_MODE_SINGLE
                    setItemChecked(uiConfiguration.requiredInt(control, "selectedIndex"), true)
                    setOnItemClickListener { _, _, position, _ ->
                        val item = adapter?.getItem(position)?.toString() ?: return@setOnItemClickListener
                        status?.text = "$label: $item"
                        actionRuntime.invoke(controlId, "change")
                    }
                    // The window itself scrolls. A list still has to scroll its own
                    // rows, or records below the viewport cannot be reached.
                    setOnTouchListener { view, event ->
                        if (event.actionMasked == MotionEvent.ACTION_DOWN) {
                            val scrollingList = view as ListView
                            val canScroll = scrollingList.canScrollVertically(1) ||
                                scrollingList.canScrollVertically(-1)
                            scrollingList.parent?.requestDisallowInterceptTouchEvent(canScroll)
                        }
                        false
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
            else -> throw IllegalArgumentException("Unsupported control type.")
        }

        controlRoot.tag = controlViewMarker
        if (palette != null) {
            applyColors(controlRoot, palette.background, palette.foreground)
        } else if (textColor != null) {
            applyInheritedTextColor(controlRoot, textColor)
        }
        if (type == "button" && uiConfiguration.optionalString(control, "icon") == "edit") {
            val imageButton = controlRoot.getChildAt(0) as? ImageButton
            if (imageButton != null) {
                val color = palette?.foreground ?: textColor ?: Color.WHITE
                imageButton.setImageDrawable(editIcon(color, dp(22)))
                imageButton.imageTintList = null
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
            fillsFromChildren = fillsFromChildren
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
                continue
            }
            val newOrientation = uiConfiguration.orientationFor(group.layout, widthDp)
            val shouldPack = newOrientation == LinearLayout.HORIZONTAL && !group.spread
            val packChanged = if (shouldPack) packedParents.add(group.view) else packedParents.remove(group.view)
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
            heightPercent != null && !parentHorizontal -> (heightPercent / 100.0).toFloat()
            spec.fillsFromChildren && !parentHorizontal -> 1f
            spec.widthDimension == null && parentHorizontal && !spec.isCentered && !parentPacksChildren -> 1f
            else -> 0f
        }
        spec.baseWidth = width
        spec.baseWeight = weight
        val gravity = if (spec.isCentered) Gravity.CENTER_HORIZONTAL else -1
        if (attachOnly) {
            return LinearLayout.LayoutParams(width, height, weight).apply {
                this.gravity = gravity
                setMargins(spec.margin, spec.margin, spec.margin, spec.margin)
            }
        }
        val params = (spec.view.layoutParams as? LinearLayout.LayoutParams)
            ?: LinearLayout.LayoutParams(width, height, weight)
        var changed = params !== spec.view.layoutParams
        if (params.width != width) {
            params.width = width
            changed = true
        }
        if (params.height != height) {
            params.height = height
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
            if (view.visibility != visibility) view.visibility = visibility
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
        view.addOnAttachStateChangeListener(object : View.OnAttachStateChangeListener {
            override fun onViewAttachedToWindow(attached: View) {
                ensureAspectViewportWatch(attached)
                scheduleAspect(view, ratio, spec)
            }
            override fun onViewDetachedFromWindow(detached: View) = Unit
        })
        scheduleAspect(view, ratio, spec)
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

    private fun applyAspect(view: LinearLayout, ratio: Double, spec: ChildLayoutSpec) {
        val parentView = view.parent as? View ?: return
        val viewport = findViewport(view) ?: return
        val parentWidth = parentView.width - parentView.paddingLeft - parentView.paddingRight
        val viewportHeight = viewport.height
        if (parentWidth <= 0 || viewportHeight <= 0) return
        val margin = spec.margin
        var widthCap = parentWidth - margin * 2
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
        val width: Int
        val height: Int
        if (byWidth <= heightCap) {
            width = widthCap
            height = byWidth.roundToInt().coerceAtLeast(1)
        } else {
            height = heightCap
            width = (height * ratio).roundToInt().coerceAtLeast(1)
        }
        val params = view.layoutParams as? LinearLayout.LayoutParams ?: return
        var changed = false
        if (params.width != width) {
            params.width = width
            changed = true
        }
        if (params.height != height) {
            params.height = height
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
        if (view is EditText) {
            paintInput(view, palette)
            return
        }
        if (view is Spinner) {
            paintSpinner(view)
            return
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

    private fun paintInput(editText: EditText, palette: OptionPalette?) {
        val fill = palette?.background ?: Color.WHITE
        val ink = readableInk(fill, palette?.foreground)
        editText.background = GradientDrawable().apply {
            setColor(fill)
            setStroke(dp(1).coerceAtLeast(1), mixColor(ink, fill, 0.35f))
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
        val fill = stored?.background ?: Color.WHITE
        val ink = stored?.foreground ?: readableInk(fill, null)
        val stroke = mixColor(ink, fill, 0.45f)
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

    private fun editIcon(color: Int, size: Int): BitmapDrawable {
        val bitmap = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            this.color = color
            style = Paint.Style.STROKE
            strokeWidth = size / 10f
            strokeCap = Paint.Cap.ROUND
            strokeJoin = Paint.Join.ROUND
        }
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
