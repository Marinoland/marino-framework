package com.marinoland.framework

import android.app.Activity
import android.content.Intent
import android.content.pm.ActivityInfo
import android.content.res.Configuration
import android.graphics.BitmapFactory
import android.graphics.Color
import android.graphics.Insets
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.view.Gravity
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.view.WindowInsets
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Spinner
import android.text.TextUtils
import android.widget.TextView
import android.window.OnBackInvokedCallback
import android.window.OnBackInvokedDispatcher
import org.json.JSONArray
import org.json.JSONObject
import org.json.JSONTokener

internal interface OauthSession {
    fun deliver(uri: Uri)
    fun cancel()
}

internal interface AdsSession {
    fun close()
    fun onConfigurationChanged()
}

internal interface GraphicsHost {
    fun createView(controlId: String, background: Int, scene: String?): View
    fun controlReading(name: String): ControlActionReading?
    fun setSafeInsets(left: Double, top: Double, right: Double, bottom: Double) {}
    fun close()
}

internal interface GraphicsPointerTarget

internal interface AccelerometerSession {
    fun start()
    fun stop()
    fun close()
}

/* The status row stays one line. A text area must not stretch it over the window. */
private class StatusLine(context: android.content.Context) : TextView(context) {
    override fun setText(text: CharSequence?, type: BufferType?) {
        super.setText(oneLine(text), BufferType.NORMAL)
    }

    private fun oneLine(text: CharSequence?): String {
        val raw = text?.toString() ?: ""
        val limit = minOf(raw.length, 240)
        val out = StringBuilder(limit)
        for (index in 0 until limit) {
            val ch = raw[index]
            out.append(if (ch == '\n' || ch == '\r' || ch == '\t') ' ' else ch)
        }
        return out.toString()
    }
}

class MainActivity : Activity() {
    internal var openFileCallback: ((Uri?) -> Unit)? = null
    internal var saveFileCallback: ((Uri?) -> Unit)? = null
    private var uiConfiguration: UiConfiguration? = null
    private var windowLayout: JSONObject? = null
    private var controlListView: LinearLayout? = null
    private var controlRenderer: ControlRenderer? = null
    private var rootHostView: View? = null
    private var busyCover: FrameLayout? = null
    private var busyBackCallback: Any? = null
    private var isFullscreen = false
    private var backHandler: (() -> Boolean)? = null
    private var backInvokedCallback: Any? = null
    private var oauthApi: OauthSession? = null
    private var adsSession: AdsSession? = null
    private var accelerometerSession: AccelerometerSession? = null
    private var activityResumed = false
    internal var graphicsHost: GraphicsHost? = null
    private var actionRuntime: JavaScriptActionRuntime? = null
    private var editorDom: UiDom? = null
    private var viConsumedKey: Int = -1
    private var contentColumn: LinearLayout? = null
    private var contentStage: LinearLayout? = null
    private var contentScroll: ScrollView? = null
    private var statusView: TextView? = null
    private var bannerSlot: FrameLayout? = null
    private var bannerAnchor: String = "bottom"
    internal var adsConfiguration: JSONObject? = null
    private var preparedInputNanos = Long.MIN_VALUE

    internal fun prepareInputFrame(nanos: Long) {
        if (nanos == preparedInputNanos) return
        preparedInputNanos = nanos
        actionRuntime?.input()?.prepareFrame()
    }

    internal fun beginInputFrame() {
        actionRuntime?.input()?.beginFrame()
    }

    internal fun noteControlPress(name: String) {
        actionRuntime?.input()?.noteControlPress(name)
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        noteInputKey(event)
        val focus = currentFocus
        val dom = editorDom
        val plainKeys = dom != null && focus is EditText && dom.hasPlainKeys(dom.focused())
        if ((dom?.viKeys == true || plainKeys) && focus is EditText &&
            !event.isCtrlPressed && !event.isAltPressed && !event.isMetaPressed) {
            if (event.action == KeyEvent.ACTION_DOWN) {
                val editor = editorKey(event)
                if (editor != null && actionRuntime?.deliverKey(editor) == true) {
                    viConsumedKey = event.keyCode
                    return true
                }
                viConsumedKey = -1
            } else if (event.action == KeyEvent.ACTION_UP && event.keyCode == viConsumedKey) {
                viConsumedKey = -1
                return true
            }
        }
        if (event.action == KeyEvent.ACTION_DOWN) {
            val named = keyName(event.keyCode)
            val ctrl = event.isCtrlPressed && !event.isAltPressed && !event.isMetaPressed
            val alt = event.isAltPressed && !event.isCtrlPressed && !event.isMetaPressed
            val text = focus is EditText || focus is Spinner
            val bare = !text && !event.isCtrlPressed && !event.isAltPressed && !event.isMetaPressed
            if (named != null && (ctrl || alt || bare)) {
                val key = when {
                    ctrl && event.isShiftPressed -> "ctrl+shift+$named"
                    ctrl -> "ctrl+$named"
                    alt && event.isShiftPressed -> "alt+shift+$named"
                    alt -> "alt+$named"
                    else -> named
                }
                if (actionRuntime?.deliverKey(key) == true) return true
            }
        }
        return super.dispatchKeyEvent(event)
    }

    override fun dispatchTouchEvent(event: MotionEvent): Boolean {
        noteMotion(event)
        return super.dispatchTouchEvent(event)
    }

    override fun dispatchGenericMotionEvent(event: MotionEvent): Boolean {
        if (isJoystick(event)) {
            actionRuntime?.input()?.notePadMotion(event)
            return super.dispatchGenericMotionEvent(event)
        }
        noteMotion(event)
        if (event.actionMasked == MotionEvent.ACTION_BUTTON_PRESS) {
            val name = when (event.actionButton) {
                MotionEvent.BUTTON_BACK -> "MouseBack"
                MotionEvent.BUTTON_FORWARD -> "MouseForward"
                else -> null
            }
            if (name != null && actionRuntime?.deliverKey(name) == true) return true
        }
        return super.dispatchGenericMotionEvent(event)
    }

    private fun noteInputKey(event: KeyEvent) {
        if (event.action != KeyEvent.ACTION_DOWN && event.action != KeyEvent.ACTION_UP) return
        val pad = padCode(event.keyCode)
        if (pad != null && event.fromPad()) {
            actionRuntime?.input()?.notePadButton(pad, event.action == KeyEvent.ACTION_DOWN)
            return
        }
        val code = inputCode(event.keyCode) ?: return
        actionRuntime?.input()?.noteKey(code, event.action == KeyEvent.ACTION_DOWN, inputVisible(event))
    }

    private fun inputVisible(event: KeyEvent): Boolean {
        if (currentFocus !is EditText) return true
        if (event.isCtrlPressed || event.isAltPressed) return true
        return plainKeysTake(event)
    }

    private fun plainKeysTake(event: KeyEvent): Boolean {
        val dom = editorDom ?: return false
        if (currentFocus !is EditText) return false
        if (event.isCtrlPressed || event.isAltPressed || event.isMetaPressed) return false
        return dom.viKeys || dom.hasPlainKeys(dom.focused())
    }

    private fun inputCode(code: Int): String? = when (code) {
        KeyEvent.KEYCODE_SPACE -> "Space"
        KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_NUMPAD_ENTER -> "Enter"
        KeyEvent.KEYCODE_TAB -> "Tab"
        KeyEvent.KEYCODE_SHIFT_LEFT, KeyEvent.KEYCODE_SHIFT_RIGHT -> "Shift"
        KeyEvent.KEYCODE_CTRL_LEFT, KeyEvent.KEYCODE_CTRL_RIGHT -> "Control"
        KeyEvent.KEYCODE_ALT_LEFT, KeyEvent.KEYCODE_ALT_RIGHT -> "Alt"
        else -> keyName(code)
    }

    private fun noteMotion(event: MotionEvent) {
        val input = actionRuntime?.input() ?: return
        val action = event.actionMasked
        if (action == MotionEvent.ACTION_SCROLL) {
            // AXIS_VSCROLL is positive upward, away from the user.
            input.noteWheel(
                event.getAxisValue(MotionEvent.AXIS_HSCROLL).toDouble(),
                event.getAxisValue(MotionEvent.AXIS_VSCROLL).toDouble(),
            )
        }
        if (action == MotionEvent.ACTION_BUTTON_PRESS || action == MotionEvent.ACTION_BUTTON_RELEASE) {
            val code = mouseButton(event.actionButton)
            if (code != null) input.noteKey(code, action == MotionEvent.ACTION_BUTTON_PRESS, true)
        } else if (isMouse(event) && event.actionButton == 0) {
            val primary = (event.buttonState and MotionEvent.BUTTON_PRIMARY) != 0
            if (action == MotionEvent.ACTION_DOWN && primary) input.noteKey("MouseLeft", true, true)
            if ((action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) && !primary) {
                input.noteKey("MouseLeft", false, true)
            }
        }
        when (action) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN ->
                notePointerAt(input, event, event.actionIndex, true)
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP, MotionEvent.ACTION_CANCEL ->
                notePointerAt(input, event, event.actionIndex, false)
            MotionEvent.ACTION_MOVE -> {
                val mouse = isMouse(event)
                for (index in 0 until event.pointerCount) {
                    val down = if (mouse) event.buttonState != 0 else true
                    notePointerAt(input, event, index, down)
                }
            }
            MotionEvent.ACTION_HOVER_MOVE ->
                notePointerAt(input, event, 0, event.buttonState != 0)
            MotionEvent.ACTION_BUTTON_PRESS ->
                notePointerAt(input, event, 0, true)
            MotionEvent.ACTION_BUTTON_RELEASE -> {
                val released = event.actionButton
                val stillDown = event.buttonState != 0 && event.buttonState != released
                notePointerAt(input, event, 0, stillDown)
            }
        }
    }

    private fun notePointerAt(input: InputSnapshot, event: MotionEvent, index: Int, down: Boolean) {
        if (index < 0 || index >= event.pointerCount) return
        val point = graphicsPixels(event, index)
        input.notePointer(index, point.first, point.second, down)
    }

    private fun graphicsPixels(event: MotionEvent, index: Int): Pair<Double, Double> {
        val rawX = rawPointer(event, index, horizontal = true)
        val rawY = rawPointer(event, index, horizontal = false)
        val root = rootHostView
        val target = if (root == null) {
            null
        } else {
            graphicsOf(hitView(root, rawX, rawY)) ?: firstGraphics(root)
        }
        val density = (target?.resources ?: resources).displayMetrics.density.coerceAtLeast(0.01f)
        if (target == null) return (rawX / density).toDouble() to (rawY / density).toDouble()
        val location = IntArray(2)
        target.getLocationOnScreen(location)
        return ((rawX - location[0]) / density).toDouble() to ((rawY - location[1]) / density).toDouble()
    }

    private fun rawPointer(event: MotionEvent, index: Int, horizontal: Boolean): Float {
        if (Build.VERSION.SDK_INT >= 29) {
            return if (horizontal) event.getRawX(index) else event.getRawY(index)
        }
        return if (horizontal) {
            event.rawX + (event.getX(index) - event.x)
        } else {
            event.rawY + (event.getY(index) - event.y)
        }
    }

    private fun hitView(view: View, rawX: Float, rawY: Float): View? {
        if (!view.isShown || view.width <= 0 || view.height <= 0) return null
        val location = IntArray(2)
        view.getLocationOnScreen(location)
        val localX = rawX - location[0]
        val localY = rawY - location[1]
        if (localX < 0f || localY < 0f || localX >= view.width || localY >= view.height) return null
        if (view is ViewGroup) {
            for (child in view.childCount - 1 downTo 0) {
                val hit = hitView(view.getChildAt(child), rawX, rawY)
                if (hit != null) return hit
            }
        }
        return view
    }

    private fun graphicsOf(hit: View?): View? {
        var current = hit
        while (current != null) {
            if (current is GraphicsPointerTarget) return current
            current = current.parent as? View
        }
        return null
    }

    private fun firstGraphics(view: View): View? {
        if (view is GraphicsPointerTarget) return view
        if (view is ViewGroup) {
            for (index in 0 until view.childCount) {
                val found = firstGraphics(view.getChildAt(index))
                if (found != null) return found
            }
        }
        return null
    }

    private fun isJoystick(event: MotionEvent): Boolean {
        val source = event.source
        return (source and InputDevice.SOURCE_JOYSTICK) != 0 || (source and InputDevice.SOURCE_GAMEPAD) != 0
    }

    private fun KeyEvent.fromPad(): Boolean {
        val source = device?.sources ?: return false
        return (source and InputDevice.SOURCE_GAMEPAD) != 0 || (source and InputDevice.SOURCE_JOYSTICK) != 0
    }

    private fun padCode(code: Int): String? = when (code) {
        KeyEvent.KEYCODE_BUTTON_A -> "PadA"
        KeyEvent.KEYCODE_BUTTON_B -> "PadB"
        KeyEvent.KEYCODE_BUTTON_X -> "PadX"
        KeyEvent.KEYCODE_BUTTON_Y -> "PadY"
        KeyEvent.KEYCODE_BUTTON_L1 -> "PadLeftShoulder"
        KeyEvent.KEYCODE_BUTTON_R1 -> "PadRightShoulder"
        KeyEvent.KEYCODE_BUTTON_START -> "PadStart"
        KeyEvent.KEYCODE_BUTTON_SELECT -> "PadBack"
        KeyEvent.KEYCODE_DPAD_LEFT -> "PadLeft"
        KeyEvent.KEYCODE_DPAD_RIGHT -> "PadRight"
        KeyEvent.KEYCODE_DPAD_UP -> "PadUp"
        KeyEvent.KEYCODE_DPAD_DOWN -> "PadDown"
        else -> null
    }

    private fun isMouse(event: MotionEvent): Boolean {
        if (event.isFromSource(InputDevice.SOURCE_MOUSE)) return true
        return event.pointerCount > 0 && event.getToolType(0) == MotionEvent.TOOL_TYPE_MOUSE
    }

    private fun loadProjectInput(application: JSONObject, runtime: JavaScriptActionRuntime) {
        if (!application.has("input")) return
        val value = application.opt("input")
        if (value !is String || value.isEmpty()) return
        val parsed = JSONTokener(EmbeddedResources.readText(value)).nextValue()
        if (parsed !is JSONObject) throw IllegalArgumentException("input must be an object.")
        runtime.input().load(parsed)
    }

    private fun mouseButton(button: Int): String? = when (button) {
        MotionEvent.BUTTON_PRIMARY -> "MouseLeft"
        MotionEvent.BUTTON_TERTIARY -> "MouseMiddle"
        MotionEvent.BUTTON_SECONDARY -> "MouseRight"
        MotionEvent.BUTTON_BACK -> "MouseBack"
        MotionEvent.BUTTON_FORWARD -> "MouseForward"
        else -> null
    }

    private fun editorKey(event: KeyEvent): String? {
        when (event.keyCode) {
            KeyEvent.KEYCODE_ESCAPE -> return "Escape"
            KeyEvent.KEYCODE_DEL -> return "Backspace"
            KeyEvent.KEYCODE_FORWARD_DEL -> return "Delete"
            KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_NUMPAD_ENTER -> return "Enter"
            KeyEvent.KEYCODE_TAB -> return "Tab"
            KeyEvent.KEYCODE_DPAD_LEFT -> return "ArrowLeft"
            KeyEvent.KEYCODE_DPAD_RIGHT -> return "ArrowRight"
            KeyEvent.KEYCODE_DPAD_UP -> return "ArrowUp"
            KeyEvent.KEYCODE_DPAD_DOWN -> return "ArrowDown"
        }
        val ch = event.unicodeChar
        if (ch < 32 || ch == 127) return null
        return String(Character.toChars(ch))
    }

    private fun keyName(code: Int): String? = when (code) {
        in KeyEvent.KEYCODE_0..KeyEvent.KEYCODE_9 ->
            ('0' + (code - KeyEvent.KEYCODE_0)).toString()
        in KeyEvent.KEYCODE_NUMPAD_0..KeyEvent.KEYCODE_NUMPAD_9 ->
            ('0' + (code - KeyEvent.KEYCODE_NUMPAD_0)).toString()
        in KeyEvent.KEYCODE_A..KeyEvent.KEYCODE_Z ->
            ('a' + (code - KeyEvent.KEYCODE_A)).toString()
        KeyEvent.KEYCODE_DPAD_LEFT -> "ArrowLeft"
        KeyEvent.KEYCODE_DPAD_RIGHT -> "ArrowRight"
        KeyEvent.KEYCODE_DPAD_UP -> "ArrowUp"
        KeyEvent.KEYCODE_DPAD_DOWN -> "ArrowDown"
        KeyEvent.KEYCODE_DEL -> "Backspace"
        KeyEvent.KEYCODE_FORWARD_DEL -> "Delete"
        KeyEvent.KEYCODE_ESCAPE -> "Escape"
        else -> null
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        try {
            val configuration = UiConfiguration(BuildConfig.MARINO_PROJECT)
            val application = configuration.load()
            val ui = application.getJSONObject("ui")
            val window = ui.getJSONObject("window")
            val layout = window.getJSONObject("layout")
            val layoutType = configuration.requiredString(layout, "type")
            val title = configuration.requiredString(window, "title")
            val fullscreen = configuration.optionalBoolean(window, "fullscreen")
            val showStatus = configuration.optionalBoolean(window, "status", true)
            when (configuration.optionalOrientation(window)) {
                "landscape" ->
                    requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
                "portrait" ->
                    requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT
            }
            val fullscreenCenter = fullscreen && layoutType == "center"
            val controls = ui.getJSONObject("controls")
            val menus = ui.getJSONArray("menus")
            val theme = configuration.theme(ui)
            val chrome = configuration.chromeColors(window)

            this.uiConfiguration = configuration
            this.windowLayout = layout
            this.isFullscreen = fullscreen
            this.title = title
            val status: TextView? = if (showStatus) {
                StatusLine(this).apply {
                    text = "Ready"
                    isSingleLine = true
                    ellipsize = TextUtils.TruncateAt.END
                    contentDescription = "Status"
                    setPadding(0, dp(8), 0, 0)
                    chrome.foreground?.let { setTextColor(it) }
                }
            } else {
                null
            }
            if (fullscreen) {
                applyFullscreenFlags()
            }
            val root = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                chrome.background?.let { setBackgroundColor(it) }
            }
            val dom = UiDom(this, controls, status)
            this.editorDom = dom
            this.adsConfiguration = application.optJSONObject("ads")
            this.contentColumn = root
            this.statusView = status
            val actionRuntime = JavaScriptActionRuntime(this, controls, dom, menus)
            this.actionRuntime = actionRuntime
            loadProjectInput(application, actionRuntime)
            if (!fullscreenCenter && menus.length() > 0) {
                val menuBar = LinearLayout(this).apply {
                    orientation = LinearLayout.HORIZONTAL
                    gravity = Gravity.START
                }
                MenuRenderer(this, status, configuration, dom, actionRuntime)
                    .addTo(menuBar, menus, chrome)
                root.addView(menuBar, matchWrap())
            }

            val controlList = LinearLayout(this).apply {
                orientation = configuration.orientationFor(layout, resources.configuration.screenWidthDp)
                gravity = if (layoutType == "center") Gravity.CENTER else Gravity.TOP
            }
            val renderer = ControlRenderer(
                this, status, controls, configuration, dom, actionRuntime,
                theme.background, theme.foreground, chrome.foreground
            )
            this.controlListView = controlList
            this.controlRenderer = renderer
            renderer.trackLayout(controlList, layout)
            val children = layout.getJSONArray("children")
            for (index in 0 until children.length()) {
                renderer.render(
                    children.getString(index),
                    controlList,
                    centered = layoutType == "center"
                )
            }
            dom.attach(controlList, renderer)
            val controlScroll = ScrollView(this).apply {
                isFillViewport = true
                addView(controlList, ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT
                ))
            }
            val stage = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
            }
            stage.addView(controlScroll, LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                0,
                1f
            ))
            root.addView(stage, LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                0,
                1f
            ))
            this.contentStage = stage
            this.contentScroll = controlScroll
            if (!fullscreenCenter && status != null) root.addView(status, matchWrap())
            actionRuntime.notifyReady()
            val host = FrameLayout(this)
            host.addView(root, matchParent())
            val splash = configuration.splash(ui)
            if (splash != null) {
                val bytes = EmbeddedResources.readBytes(splash.image)
                val bitmap = BitmapFactory.decodeByteArray(bytes, 0, bytes.size)
                    ?: throw IllegalArgumentException("splash.image could not be decoded.")
                val background = splash.background ?: chrome.background ?: Color.BLACK
                val cover = FrameLayout(this).apply {
                    setBackgroundColor(background)
                    isClickable = true
                    val image = ImageView(this@MainActivity).apply {
                        setImageBitmap(bitmap)
                        scaleType = ImageView.ScaleType.FIT_CENTER
                        val inset = dp(24)
                        setPadding(inset, inset, inset, inset)
                    }
                    addView(image, matchParent())
                }
                if (!fullscreen) keepContentInsideSystemBars(cover)
                host.addView(cover, matchParent())
                cover.postDelayed({
                    (cover.parent as? ViewGroup)?.removeView(cover)
                    bitmap.recycle()
                }, splash.duration.toLong())
            }
            if (!fullscreen) keepContentInsideSystemBars(root)
            this.rootHostView = host
            // The activity frame is owned by the system. There is no free window
            // position or size for the app to save and restore across sessions.
            setContentView(host, matchParent())
        } catch (exception: Exception) {
            val error = TextView(this).apply {
                text = "Invalid UI definition: ${exception.message}"
                setPadding(dp(16), dp(16), dp(16), dp(16))
            }
            keepContentInsideSystemBars(error)
            this.rootHostView = error
            setContentView(error)
        }
    }

    fun setServerBusy(message: String) {
        runOnUiThread {
            val host = rootHostView as? ViewGroup ?: return@runOnUiThread
            if (message.isEmpty()) {
                busyCover?.let { host.removeView(it) }
                busyCover = null
                setBusyBackBlocked(false)
                return@runOnUiThread
            }
            val cover = busyCover ?: FrameLayout(this).apply {
                setBackgroundColor(Color.parseColor("#0c121e"))
                isClickable = true
                isFocusable = true
                isFocusableInTouchMode = true
                val label = TextView(this@MainActivity).apply {
                    setTextColor(Color.WHITE)
                    gravity = Gravity.CENTER
                    textSize = 18f
                    setPadding(dp(24), dp(24), dp(24), dp(24))
                }
                addView(label, matchParent())
            }.also {
                host.addView(it, matchParent())
                busyCover = it
            }
            (cover.getChildAt(0) as? TextView)?.text = message
            cover.bringToFront()
            cover.requestFocus()
            setBusyBackBlocked(true)
        }
    }

    private fun setBusyBackBlocked(blocked: Boolean) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) return
        val existing = busyBackCallback as? OnBackInvokedCallback
        if (!blocked) {
            if (existing != null) {
                onBackInvokedDispatcher.unregisterOnBackInvokedCallback(existing)
                busyBackCallback = null
            }
            return
        }
        if (existing != null) return
        val callback = OnBackInvokedCallback { }
        onBackInvokedDispatcher.registerOnBackInvokedCallback(
            OnBackInvokedDispatcher.PRIORITY_OVERLAY,
            callback
        )
        busyBackCallback = callback
    }

    internal fun attachOauth(api: OauthSession) {
        oauthApi = api
        deliverOauthIntent(intent)
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        deliverOauthIntent(intent)
    }

    private fun deliverOauthIntent(intent: Intent?) {
        val data = intent?.data ?: return
        if (intent.action != Intent.ACTION_VIEW) return
        oauthApi?.deliver(data)
    }

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        val configuration = uiConfiguration ?: return
        val layout = windowLayout ?: return
        val rootList = controlListView ?: return
        val renderer = controlRenderer ?: return

        val widthDp = newConfig.screenWidthDp
        val newOrientation = configuration.orientationFor(layout, widthDp)
        val orientationChanged = rootList.orientation != newOrientation
        if (orientationChanged) {
            rootList.orientation = newOrientation
        }
        renderer.trackLayout(rootList, layout)
        renderer.updateResponsiveLayout(widthDp, if (orientationChanged) rootList else null)
        if (isFullscreen) {
            applyFullscreenFlags()
        }
        rootHostView?.requestApplyInsets()
        adsSession?.onConfigurationChanged()
    }

    @Suppress("DEPRECATION")
    private fun applyFullscreenFlags() {
        window.decorView.systemUiVisibility =
            View.SYSTEM_UI_FLAG_FULLSCREEN or
            View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or
            View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or
            View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION or
            View.SYSTEM_UI_FLAG_LAYOUT_STABLE
    }

    // Target SDK 35 is edge-to-edge on Android 15 and later, so the status bar
    // covers the control margin the other hosts show inside the window. Earlier
    // releases already keep the window below the system bars.
    private fun keepContentInsideSystemBars(view: View) {
        if (Build.VERSION.SDK_INT < 35) return
        val baseLeft = view.paddingLeft
        val baseTop = view.paddingTop
        val baseRight = view.paddingRight
        val baseBottom = view.paddingBottom
        view.setOnApplyWindowInsetsListener { target, insets ->
            val bars = WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout()
            val system = insets.getInsets(bars)
            val density = resources.displayMetrics.density.coerceAtLeast(0.01f).toDouble()
            graphicsHost?.setSafeInsets(
                system.left / density,
                system.top / density,
                system.right / density,
                system.bottom / density,
            )
            target.setPadding(
                baseLeft + system.left,
                baseTop + system.top,
                baseRight + system.right,
                baseBottom + system.bottom
            )
            WindowInsets.Builder(insets).setInsets(bars, Insets.NONE).build()
        }
        view.post { view.requestApplyInsets() }
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQUEST_CODE_OPEN_FILE) {
            val callback = openFileCallback
            openFileCallback = null
            if (resultCode == Activity.RESULT_OK) {
                callback?.invoke(data?.data)
            } else {
                callback?.invoke(null)
            }
        } else if (requestCode == REQUEST_CODE_SAVE_FILE) {
            val callback = saveFileCallback
            saveFileCallback = null
            if (resultCode == Activity.RESULT_OK) {
                callback?.invoke(data?.data)
            } else {
                callback?.invoke(null)
            }
        }
    }

    override fun onResume() {
        super.onResume()
        activityResumed = true
        accelerometerSession?.start()
    }

    override fun onPause() {
        activityResumed = false
        accelerometerSession?.stop()
        super.onPause()
    }

    override fun onDestroy() {
        actionRuntime?.close()
        accelerometerSession?.close()
        graphicsHost?.close()
        adsSession?.close()
        oauthApi?.cancel()
        setBusyBackBlocked(false)
        setBackHandler(null)
        super.onDestroy()
    }

    internal fun attachAds(api: AdsSession) {
        adsSession = api
    }

    internal fun attachAccelerometer(session: AccelerometerSession) {
        accelerometerSession = session
        if (activityResumed) session.start()
    }

    internal fun attachGraphics(host: GraphicsHost) {
        graphicsHost = host
    }

    internal fun placeBanner(view: View, position: String = "bottom") {
        if (contentStage == null) {
            throw IllegalStateException("The window is not ready to add a banner.")
        }
        if (bannerSlot != null) {
            throw IllegalStateException("A banner is already shown.")
        }
        bannerAnchor = if (position == "top") "top" else "bottom"
        val slot = FrameLayout(this)
        slot.clipChildren = true
        slot.addView(view, FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT,
            ViewGroup.LayoutParams.WRAP_CONTENT,
            Gravity.CENTER_HORIZONTAL
        ))
        bannerSlot = slot
        arrangeBanner()
    }

    // A top banner uses the short side of a landscape window, so it moves left
    // and becomes a tall, narrow column.
    internal fun arrangeBanner() {
        val slot = bannerSlot ?: return
        val column = contentColumn ?: return
        (slot.parent as? ViewGroup)?.removeView(slot)
        resetStage()
        val landscape = resources.configuration.screenWidthDp >
            resources.configuration.screenHeightDp
        if (bannerAnchor == "top" && landscape) {
            val stage = contentStage ?: return
            val scroll = contentScroll ?: return
            stage.orientation = LinearLayout.HORIZONTAL
            val scrollParams = scroll.layoutParams as? LinearLayout.LayoutParams
                ?: LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1f)
            scrollParams.width = 0
            scrollParams.height = ViewGroup.LayoutParams.MATCH_PARENT
            scrollParams.weight = 1f
            scroll.layoutParams = scrollParams
            val width = (bannerAdWidthDp("top") * resources.displayMetrics.density).toInt()
                .coerceAtLeast(1)
            fitBannerChild(fullHeight = true)
            stage.addView(slot, 0, LinearLayout.LayoutParams(
                width,
                ViewGroup.LayoutParams.MATCH_PARENT
            ))
            return
        }
        fitBannerChild(fullHeight = false)
        if (bannerAnchor == "top") {
            val stage = contentStage ?: return
            stage.addView(slot, 0, matchWrap())
            return
        }
        val statusIndex = statusView?.let { column.indexOfChild(it) } ?: -1
        val index = if (statusIndex >= 0) statusIndex else column.childCount
        column.addView(slot, index, matchWrap())
    }

    internal fun bannerAdWidthDp(anchor: String): Int {
        val config = resources.configuration
        val screenWidth = config.screenWidthDp.coerceAtLeast(1)
        if (anchor == "top" && screenWidth > config.screenHeightDp) {
            return minOf(120, screenWidth / 5).coerceAtLeast(80).coerceAtMost(screenWidth)
        }
        return (resources.displayMetrics.widthPixels / resources.displayMetrics.density)
            .toInt()
            .coerceAtLeast(1)
    }

    // Landscape side banners ask for the full window height. Portrait returns 0
    // so the anchored adaptive size keeps its own short height.
    internal fun bannerAdHeightDp(anchor: String): Int {
        val config = resources.configuration
        if (anchor == "top" && config.screenWidthDp > config.screenHeightDp) {
            return config.screenHeightDp.coerceAtLeast(1)
        }
        return 0
    }

    internal fun removeBanner() {
        val slot = bannerSlot ?: return
        bannerSlot = null
        bannerAnchor = "bottom"
        (slot.parent as? ViewGroup)?.removeView(slot)
        resetStage()
    }

    private fun resetStage() {
        val stage = contentStage ?: return
        val scroll = contentScroll ?: return
        stage.orientation = LinearLayout.VERTICAL
        if (scroll.parent !== stage) {
            (scroll.parent as? ViewGroup)?.removeView(scroll)
            stage.addView(scroll)
        }
        val params = scroll.layoutParams as? LinearLayout.LayoutParams
            ?: LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                0,
                1f
            )
        params.width = ViewGroup.LayoutParams.MATCH_PARENT
        params.height = 0
        params.weight = 1f
        scroll.layoutParams = params
    }

    fun setBackHandler(handler: (() -> Boolean)?) {
        val apply = Runnable {
            backHandler = handler
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                val existing = backInvokedCallback as? OnBackInvokedCallback
                if (handler == null) {
                    if (existing != null) {
                        onBackInvokedDispatcher.unregisterOnBackInvokedCallback(existing)
                        backInvokedCallback = null
                    }
                } else if (existing == null) {
                    val callback = OnBackInvokedCallback {
                        if (busyCover != null) return@OnBackInvokedCallback
                        if (backHandler?.invoke() != true) {
                            setBackHandler(null)
                            finish()
                        }
                    }
                    onBackInvokedDispatcher.registerOnBackInvokedCallback(
                        OnBackInvokedDispatcher.PRIORITY_DEFAULT,
                        callback
                    )
                    backInvokedCallback = callback
                }
            }
        }
        if (android.os.Looper.myLooper() == android.os.Looper.getMainLooper()) {
            apply.run()
        } else {
            runOnUiThread(apply)
        }
    }

    @Deprecated("Deprecated in Java")
    override fun onBackPressed() {
        if (busyCover != null) return
        if (backHandler?.invoke() == true) {
            return
        }
        @Suppress("DEPRECATION")
        super.onBackPressed()
    }

    private fun matchWrap() = LinearLayout.LayoutParams(
        ViewGroup.LayoutParams.MATCH_PARENT,
        ViewGroup.LayoutParams.WRAP_CONTENT
    )

    private fun fitBannerChild(fullHeight: Boolean) {
        val slot = bannerSlot ?: return
        val child = slot.getChildAt(0) ?: return
        val height = if (fullHeight) ViewGroup.LayoutParams.MATCH_PARENT
            else ViewGroup.LayoutParams.WRAP_CONTENT
        val params = child.layoutParams as? FrameLayout.LayoutParams
            ?: FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, height)
        params.width = ViewGroup.LayoutParams.MATCH_PARENT
        params.height = height
        params.gravity = Gravity.CENTER_HORIZONTAL
        child.layoutParams = params
    }

    private fun matchParent() = FrameLayout.LayoutParams(
        ViewGroup.LayoutParams.MATCH_PARENT,
        ViewGroup.LayoutParams.MATCH_PARENT
    )

    private fun dp(value: Int): Int =
        (value * resources.displayMetrics.density).toInt()

    companion object {
        internal const val REQUEST_CODE_OPEN_FILE = 2001
        internal const val REQUEST_CODE_SAVE_FILE = 2002
    }
}
