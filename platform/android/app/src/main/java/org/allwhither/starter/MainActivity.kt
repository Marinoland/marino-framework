package org.allwhither.starter

import android.app.Activity
import android.content.Intent
import android.content.res.Configuration
import android.graphics.BitmapFactory
import android.graphics.Color
import android.graphics.Insets
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.OpenableColumns
import android.util.Log
import android.view.Gravity
import android.view.KeyEvent
import android.view.View
import android.view.ViewGroup
import android.view.WindowInsets
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Spinner
import android.widget.TextView
import android.window.OnBackInvokedCallback
import android.window.OnBackInvokedDispatcher
import java.io.IOException
import java.nio.charset.StandardCharsets
import org.json.JSONArray
import org.json.JSONObject

class MainActivity : Activity() {
    private var openFileCallback: ((Uri?) -> Unit)? = null
    private var saveFileCallback: ((Uri?) -> Unit)? = null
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
    private var oauthApi: OauthApi? = null
    private var actionRuntime: JavaScriptActionRuntime? = null

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (event.action == KeyEvent.ACTION_DOWN) {
            val focus = currentFocus
            val named = keyName(event.keyCode)
            if (named != null && focus !is EditText && focus !is Spinner &&
                !event.isCtrlPressed && !event.isAltPressed && !event.isMetaPressed &&
                actionRuntime?.deliverKey(named) == true
            ) {
                return true
            }
        }
        return super.dispatchKeyEvent(event)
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
            val configuration = UiConfiguration(BuildConfig.ALLWHITHER_PROJECT)
            val application = configuration.load()
            val ui = application.getJSONObject("ui")
            val window = ui.getJSONObject("window")
            val layout = window.getJSONObject("layout")
            val layoutType = configuration.requiredString(layout, "type")
            val title = configuration.requiredString(window, "title")
            val fullscreen = configuration.optionalBoolean(window, "fullscreen")
            val showStatus = configuration.optionalBoolean(window, "status", true)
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
                TextView(this).apply {
                    text = "Ready"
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
            if (!fullscreenCenter && menus.length() > 0) {
                val menuBar = LinearLayout(this).apply {
                    orientation = LinearLayout.HORIZONTAL
                    gravity = Gravity.START
                }
                MenuRenderer(this, status, configuration).addTo(menuBar, menus, chrome)
                root.addView(menuBar, matchWrap())
            }

            val controlList = LinearLayout(this).apply {
                orientation = configuration.orientationFor(layout, resources.configuration.screenWidthDp)
                gravity = if (layoutType == "center") Gravity.CENTER else Gravity.TOP
            }
            val dom = UiDom(controls, status)
            val scripts = application.optJSONArray("scripts") ?: JSONArray()
            val actionRuntime = JavaScriptActionRuntime(this, controls, dom, scripts)
            this.actionRuntime = actionRuntime
            val renderer = ControlRenderer(
                this, status, controls, configuration, dom, actionRuntime,
                theme.background, theme.foreground, chrome.foreground
            )
            this.controlListView = controlList
            this.controlRenderer = renderer
            val children = layout.getJSONArray("children")
            for (index in 0 until children.length()) {
                renderer.render(
                    children.getString(index),
                    controlList,
                    centered = layoutType == "center"
                )
            }
            dom.attach(controlList, renderer)
            actionRuntime.notifyReady()
            val controlScroll = ScrollView(this).apply {
                isFillViewport = true
                addView(controlList, ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT
                ))
            }
            root.addView(controlScroll, LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                0,
                1f
            ))
            if (!fullscreenCenter && status != null) root.addView(status, matchWrap())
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

    fun attachOauth(api: OauthApi) {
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
        renderer.updateResponsiveLayout(widthDp, if (orientationChanged) rootList else null)
        if (isFullscreen) {
            applyFullscreenFlags()
        }
        rootHostView?.requestApplyInsets()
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

    fun pickOpenFile(title: String?, mimeTypes: Array<String>?, callback: (Uri?) -> Unit) {
        openFileCallback = callback
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            addFlags(
                Intent.FLAG_GRANT_READ_URI_PERMISSION or
                    Intent.FLAG_GRANT_WRITE_URI_PERMISSION or
                    Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION
            )
            type = if (mimeTypes?.size == 1) mimeTypes[0] else "*/*"
            if (!mimeTypes.isNullOrEmpty() && mimeTypes.size > 1) {
                putExtra(Intent.EXTRA_MIME_TYPES, mimeTypes)
            }
            if (!title.isNullOrEmpty()) {
                putExtra(Intent.EXTRA_TITLE, title)
            }
        }
        startActivityForResult(intent, REQUEST_CODE_OPEN_FILE)
    }

    fun pickSaveFile(suggestedName: String, mimeType: String?, callback: (Uri?) -> Unit) {
        saveFileCallback = callback
        val intent = Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            addFlags(
                Intent.FLAG_GRANT_READ_URI_PERMISSION or
                    Intent.FLAG_GRANT_WRITE_URI_PERMISSION or
                    Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION
            )
            type = mimeType ?: "text/plain"
            putExtra(Intent.EXTRA_TITLE, suggestedName)
        }
        startActivityForResult(intent, REQUEST_CODE_SAVE_FILE)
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

    fun readUriText(uri: Uri): Pair<String, String> {
        var fileName = "document"
        contentResolver.query(uri, null, null, null, null)?.use { cursor ->
            val nameIndex = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
            if (nameIndex != -1 && cursor.moveToFirst()) {
                cursor.getString(nameIndex)?.let { fileName = it }
            }
        }
        val content = contentResolver.openInputStream(uri)?.use { stream ->
            stream.bufferedReader(StandardCharsets.UTF_8).readText()
        } ?: ""
        return fileName to content
    }

    fun writeUriText(uri: Uri, content: String): String {
        var fileName = "document"
        contentResolver.query(uri, null, null, null, null)?.use { cursor ->
            val nameIndex = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
            if (nameIndex != -1 && cursor.moveToFirst()) {
                cursor.getString(nameIndex)?.let { fileName = it }
            }
        }
        // "w" truncates. Some document providers reject the "wt" mode.
        val stream = contentResolver.openOutputStream(uri, "w")
            ?: throw IOException("Could not open the file for writing.")
        stream.bufferedWriter(StandardCharsets.UTF_8).use { writer ->
            writer.write(content)
        }
        return fileName
    }

    fun keepFileAccess(uri: Uri) {
        try {
            val flags = Intent.FLAG_GRANT_READ_URI_PERMISSION or
                Intent.FLAG_GRANT_WRITE_URI_PERMISSION
            contentResolver.takePersistableUriPermission(uri, flags)
        } catch (exception: Exception) {
            Log.w("allwhither", "Could not keep file permission", exception)
        }
    }

    override fun onDestroy() {
        oauthApi?.cancel()
        setBusyBackBlocked(false)
        setBackHandler(null)
        super.onDestroy()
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

    private fun matchParent() = FrameLayout.LayoutParams(
        ViewGroup.LayoutParams.MATCH_PARENT,
        ViewGroup.LayoutParams.MATCH_PARENT
    )

    private fun dp(value: Int): Int =
        (value * resources.displayMetrics.density).toInt()

    companion object {
        private const val REQUEST_CODE_OPEN_FILE = 2001
        private const val REQUEST_CODE_SAVE_FILE = 2002
    }
}
