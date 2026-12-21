package org.marino.starter

import android.graphics.Color
import java.io.File
import kotlin.math.pow
import kotlin.math.roundToInt
import org.json.JSONArray
import org.json.JSONObject

internal data class ThemeColors(val background: Int?, val foreground: Int?)
internal data class UiDimension(val pixels: Int?, val percent: Double?) {
    fun resolve(available: Int): Int =
        percent?.let { (available * it / 100.0).roundToInt() } ?: (pixels ?: 0)
}

internal class UiConfiguration(
    private val project: String
) {
    internal fun applicationName(application: JSONObject): String {
        val definition = application.optJSONObject("application")
            ?: throw IllegalArgumentException("application must be an object.")
        return requiredString(definition, "name")
    }

    fun load(): JSONObject {
        val application = loadConfiguration("$project.mfproj")
        applicationName(application)
        val ui = application.getJSONObject("ui")
        normalizeControlTree(ui)
        val window = ui.getJSONObject("window")
        val layout = window.getJSONObject("layout")
        validateLayout(layout, allowCenter = true, name = "window.layout")
        val layoutType = layout.getString("type")
        optionalBoolean(window, "fullscreen")
        optionalOrientation(window)
        positiveInt(window, "width")
        positiveInt(window, "height")
        theme(ui)
        chromeColors(window)
        val controls = ui.getJSONObject("controls")
        val children = layout.getJSONArray("children")
        validateMenus(ui.getJSONArray("menus"))
        validateControlTree(controls, children)
        return application
    }

    private fun loadConfiguration(
        path: String,
        includeStack: MutableSet<String> = mutableSetOf()
    ): JSONObject {
        val normalized = EmbeddedResources.normalize(path)
        if (!includeStack.add(normalized)) {
            throw IllegalArgumentException("Configuration include cycle at: $normalized")
        }
        val config = JSONObject(EmbeddedResources.readText(normalized))
        val merged = JSONObject()
        val scripts = JSONArray()
        collectDeclaredScripts(scripts, config, normalized)
        if (config.has("includes")) {
            val includes = config.getJSONArray("includes")
            for (index in 0 until includes.length()) {
                val include = requiredNonEmptyString(includes.get(index), "includes")
                val includePath = EmbeddedResources.resolve(normalized, include)
                val included = loadConfiguration(includePath, includeStack)
                collectMergedScripts(scripts, included)
                mergeInto(merged, included)
            }
        }
        mergeInto(merged, config)
        merged.put("scripts", scripts)
        includeStack.remove(normalized)
        return merged
    }

    private fun collectMergedScripts(target: JSONArray, included: JSONObject) {
        val declared = included.optJSONArray("scripts") ?: return
        for (index in 0 until declared.length()) {
            appendScript(target, declared.getString(index))
        }
    }

    private fun collectDeclaredScripts(target: JSONArray, source: JSONObject, basePath: String) {
        if (!source.has("scripts")) return
        val declared = source.get("scripts") as? JSONArray
            ?: throw IllegalArgumentException("scripts must be an array.")
        for (index in 0 until declared.length()) {
            val item = declared.get(index)
            if (item !is String || item.isBlank()) {
                throw IllegalArgumentException("scripts must contain non-empty paths.")
            }
            val resolved = EmbeddedResources.resolve(basePath, item)
            if (!resolved.endsWith(".js", ignoreCase = true)) {
                throw IllegalArgumentException(
                    "Script files must be relative .js paths without parent segments.")
            }
            appendScript(target, resolved)
        }
    }

    private fun appendScript(target: JSONArray, path: String) {
        for (index in 0 until target.length()) {
            if (target.getString(index) == path) return
        }
        target.put(path)
    }

    private fun mergeInto(target: JSONObject, source: JSONObject) {
        val keys = source.keys()
        while (keys.hasNext()) {
            val key = keys.next()
            if (key == "includes" || key == "scripts") continue
            val value = source.get(key)
            val existing = if (target.has(key)) target.get(key) else null
            if (value is JSONObject && existing is JSONObject) {
                mergeInto(existing, value)
            } else {
                target.put(key, value)
            }
        }
    }

    private fun normalizeControlTree(ui: JSONObject) {
        val window = ui.optJSONObject("window")
            ?: throw IllegalArgumentException("window must be an object.")
        val layout = window.optJSONObject("layout")
            ?: throw IllegalArgumentException("window.layout must be an object.")
        val order = layout.optJSONArray("children")
            ?: throw IllegalArgumentException("window.layout.children must be an array.")
        val flat = JSONObject()
        if (ui.has("controls") && !ui.isNull("controls")) {
            val controls = ui.optJSONObject("controls")
                ?: throw IllegalArgumentException("controls must be an object.")
            val ids = mutableListOf<String>()
            val keys = controls.keys()
            while (keys.hasNext()) {
                ids.add(keys.next())
            }
            for (id in ids) {
                val spec = controls.optJSONObject(id)
                    ?: throw IllegalArgumentException("Control '$id' must be an object.")
                registerControl(flat, id, JSONObject(spec.toString()))
            }
        }
        val normalized = JSONArray()
        for (index in 0 until order.length()) {
            when (val child = order.get(index)) {
                is String -> {
                    if (child.isBlank()) {
                        throw IllegalArgumentException("Control references must be non-empty strings.")
                    }
                    normalized.put(child)
                }
                is JSONObject -> {
                    val spec = JSONObject(child.toString())
                    val id = nestedControlId(spec, "window.layout.children[$index]")
                    registerControl(flat, id, spec)
                    normalized.put(id)
                }
                else -> throw IllegalArgumentException(
                    "window.layout.children entries must be control ids or control objects.")
            }
        }
        layout.put("children", normalized)
        ui.put("controls", flat)
    }

    private fun registerControl(flat: JSONObject, id: String, spec: JSONObject) {
        if (id.isBlank()) {
            throw IllegalArgumentException("control.id must be a non-empty string.")
        }
        if (spec.has("id") && !spec.isNull("id")) {
            val declared = spec.opt("id")
            if (declared !is String || declared != id) {
                throw IllegalArgumentException("Control '$id' has a mismatched id.")
            }
            spec.remove("id")
        }
        if (spec.has("children")) {
            val children = spec.optJSONArray("children")
                ?: throw IllegalArgumentException("Control '$id' children must be an array.")
            val childIds = JSONArray()
            for (index in 0 until children.length()) {
                when (val child = children.get(index)) {
                    is String -> {
                        if (child.isBlank()) {
                            throw IllegalArgumentException("Control references must be non-empty strings.")
                        }
                        childIds.put(child)
                    }
                    is JSONObject -> {
                        val nested = JSONObject(child.toString())
                        val childId = nestedControlId(nested, "$id.children[$index]")
                        registerControl(flat, childId, nested)
                        childIds.put(childId)
                    }
                    else -> throw IllegalArgumentException(
                        "Control '$id' children must be control objects.")
                }
            }
            spec.put("children", childIds)
        }
        if (spec.has("leading")) {
            val leading = spec.optJSONArray("leading")
                ?: throw IllegalArgumentException("Control '$id' leading must be an array.")
            val leadingIds = JSONArray()
            for (index in 0 until leading.length()) {
                when (val child = leading.get(index)) {
                    is String -> {
                        if (child.isBlank()) {
                            throw IllegalArgumentException("Control references must be non-empty strings.")
                        }
                        leadingIds.put(child)
                    }
                    is JSONObject -> {
                        val nested = JSONObject(child.toString())
                        val childId = nestedControlId(nested, "$id.leading[$index]")
                        registerControl(flat, childId, nested)
                        leadingIds.put(childId)
                    }
                    else -> throw IllegalArgumentException(
                        "Control '$id' leading must be control objects.")
                }
            }
            spec.put("leading", leadingIds)
        }
        if (flat.has(id)) {
            throw IllegalArgumentException("Control id is declared more than once: $id")
        }
        flat.put(id, spec)
    }

    private fun nestedControlId(spec: JSONObject, name: String): String {
        val id = if (spec.has("id") && !spec.isNull("id")) spec.opt("id") else null
        if (id !is String || id.isBlank()) {
            throw IllegalArgumentException("$name must include a non-empty id.")
        }
        return id
    }

    private fun validateControlTree(controls: JSONObject, order: JSONArray) {
        val visited = mutableSetOf<String>()
        val visiting = mutableSetOf<String>()
        for (index in 0 until order.length()) {
            visitControl(requiredControlId(order.get(index)), controls, visited, visiting)
        }
        val deferred = controls.keys()
        while (deferred.hasNext()) {
            val id = deferred.next()
            if (id !in visited && controls.getJSONObject(id).optString("type") == "panel") {
                visitControl(id, controls, visited, visiting)
            }
        }
        val ids = controls.keys()
        while (ids.hasNext()) {
            val id = ids.next()
            if (id !in visited) {
                throw IllegalArgumentException(
                    "Control '$id' is not reachable from window.layout.children.")
            }
        }
    }

    private fun visitControl(
        id: String,
        controls: JSONObject,
        visited: MutableSet<String>,
        visiting: MutableSet<String>
    ) {
        if (!controls.has(id)) throw IllegalArgumentException("Unknown control id: $id")
        if (id in visiting) {
            throw IllegalArgumentException("Control hierarchy contains a cycle at: $id")
        }
        if (!visited.add(id)) {
            throw IllegalArgumentException("Control id is referenced more than once: $id")
        }
        visiting.add(id)
        val control = controls.getJSONObject(id)
        validateControl(control)
        if (control.getString("type") in setOf("scrollPanel", "panel", "group", "dialog", "tabs")) {
            val children = control.getJSONArray("children")
            for (index in 0 until children.length()) {
                visitControl(requiredControlId(children.get(index)), controls, visited, visiting)
            }
        }
        if (control.getString("type") == "tabs" && control.has("leading")) {
            val leading = control.getJSONArray("leading")
            for (index in 0 until leading.length()) {
                visitControl(requiredControlId(leading.get(index)), controls, visited, visiting)
            }
        }
        visiting.remove(id)
    }

    private fun validateControl(control: JSONObject) {
        backgroundColor(control)
        foregroundColor(control)
        validateActions(control)
        if (control.has("contextMenu")) {
            if (requiredString(control, "type") != "list") {
                throw IllegalArgumentException("Only a list can have a contextMenu.")
            }
            validateMenuItems(control.getJSONArray("contextMenu"), mutableMapOf())
        }
        if (control.has("margin")) {
            nonNegativeInt(control, "margin")
        }
        if (control.has("padding")) {
            nonNegativeInt(control, "padding")
        }
        if (control.has("fontSize")) {
            fontSize(control)
        }
        if (control.has("maxWidth")) {
            positiveInt(control, "maxWidth")
        }
        if (control.has("aspectRatio")) {
            aspectRatio(control)
        }
        if (control.has("media")) {
            validateControlMedia(control.optJSONArray("media"), "control.media")
        }
        if (control.has("borderStyle")) {
            val style = optionalString(control, "borderStyle")
            if (style !in setOf("solid", "dashed", "dotted", "none")) {
                throw IllegalArgumentException(
                    "borderStyle must be solid, dashed, dotted, or none."
                )
            }
        }
        if (control.has("borderWidth")) {
            nonNegativeInt(control, "borderWidth")
        }
        borderColor(control)
        optionalBoolean(control, "center")
        optionalBoolean(control, "matchField")
        if (control.has("title")) requiredString(control, "title")
        listOf("width", "height").forEach { optionalDimension(control, it) }
        when (requiredString(control, "type")) {
            "label" -> requiredString(control, "text")
            "button" -> {
                requiredString(control, "text", allowWhitespace = true)
                requiredString(control, "clickedText", allowWhitespace = true)
                if (control.has("icon")) {
                    val icon = optionalString(control, "icon")
                    if (icon !in buttonIconNames) {
                        throw IllegalArgumentException(
                            "button.icon must be add, apply, assets, back, delete, design, down, edit, embed, forward, import, open, preview, save, script, settings, or up."
                        )
                    }
                }
            }
            "comboBox" -> {
                if (control.has("label")) requiredString(control, "label")
                validateSelection(control)
            }
            "radioGroup", "list" -> {
                requiredString(control, "label")
                validateSelection(control)
            }
            "textField" -> {
                if (control.has("label")) requiredString(control, "label")
                stringValue(control, "value", allowEmpty = true)
                if (control.has("placeholder")) optionalString(control, "placeholder")
                if (control.has("autocomplete")) optionalString(control, "autocomplete")
                if (control.has("plainKeys") && control.opt("plainKeys") !is Boolean) {
                    throw IllegalArgumentException("textField.plainKeys must be a boolean.")
                }
            }
            "textArea" -> {
                requiredString(control, "label")
                stringValue(control, "value", allowEmpty = true)
                if (control.has("highlight")) {
                    val highlight = stringValue(control, "highlight", allowEmpty = false)
                    if (highlight != "javascript") {
                        throw IllegalArgumentException("textArea.highlight must be \"javascript\".")
                    }
                }
                if (control.has("readOnly") && control.opt("readOnly") !is Boolean) {
                    throw IllegalArgumentException("textArea.readOnly must be a boolean.")
                }
                if (control.has("followEnd") && control.opt("followEnd") !is Boolean) {
                    throw IllegalArgumentException("textArea.followEnd must be a boolean.")
                }
                if (control.has("plainKeys") && control.opt("plainKeys") !is Boolean) {
                    throw IllegalArgumentException("textArea.plainKeys must be a boolean.")
                }
            }
            "checkbox" -> {
                requiredString(control, "label")
                requiredBoolean(control, "checked")
            }
            "slider" -> {
                requiredString(control, "label")
                val min = requiredInt(control, "min")
                val max = requiredInt(control, "max")
                val value = requiredInt(control, "value")
                if (min >= max || value !in min..max ||
                    max.toLong() - min > Int.MAX_VALUE.toLong()) {
                    throw IllegalArgumentException("slider range or value is invalid.")
                }
            }
            "scrollPanel" -> {
                requiredString(control, "label")
                requiredDimension(control, "height")
                val children = control.getJSONArray("children")
                for (index in 0 until children.length()) {
                    requiredControlId(children.get(index))
                }
            }
            "tabs" -> {
                val children = control.getJSONArray("children")
                if (children.length() == 0) {
                    throw IllegalArgumentException("tabs.children must contain a page.")
                }
                for (index in 0 until children.length()) {
                    requiredControlId(children.get(index))
                }
                val selected = requiredInt(control, "selectedIndex")
                if (selected < 0 || selected >= children.length()) {
                    throw IllegalArgumentException("tabs.selectedIndex is out of range.")
                }
                if (control.has("leading")) {
                    val leading = control.optJSONArray("leading")
                        ?: throw IllegalArgumentException("tabs.leading must be an array.")
                    for (index in 0 until leading.length()) {
                        requiredControlId(leading.get(index))
                    }
                }
            }
            "group" -> {
                if (control.has("layout")) {
                    validateLayout(control.opt("layout"), allowCenter = false, name = "group.layout")
                }
                val children = control.getJSONArray("children")
                for (index in 0 until children.length()) {
                    requiredControlId(children.get(index))
                }
            }
            "dialog" -> {
                requiredString(control, "label")
                val children = control.getJSONArray("children")
                for (index in 0 until children.length()) {
                    requiredControlId(children.get(index))
                }
            }
            "panel" -> {
                val children = control.getJSONArray("children")
                for (index in 0 until children.length()) {
                    requiredControlId(children.get(index))
                }
            }
            "image", "wireframe" -> Unit
            "graphics" -> {
                if (!MarinoCapabilities.graphics) {
                    throw IllegalArgumentException("Unsupported control type.")
                }
                if (control.has("scene")) {
                    val scene = control.opt("scene") as? String
                    if (scene.isNullOrEmpty()) {
                        throw IllegalArgumentException("graphics.scene must be a non-empty relative path.")
                    }
                    EmbeddedResources.normalize(scene)
                }
            }
            else -> throw IllegalArgumentException("Unsupported control type.")
        }
    }

    internal fun validateLayout(layout: Any?, allowCenter: Boolean, name: String) {
        val types = if (allowCenter) listOf("vertical", "horizontal", "center")
            else listOf("vertical", "horizontal")
        val definition = layout as? JSONObject
        val type = definition?.opt("type") as? String
        if (definition == null || type !in types) {
            throw IllegalArgumentException("$name.type must be one of: ${types.joinToString(", ")}.")
        }
        if (definition.has("spread") && definition.opt("spread") !is Boolean) {
            throw IllegalArgumentException("$name.spread must be a boolean.")
        }
        if (definition.has("align")) {
            val align = definition.opt("align") as? String
            if (align != "start" && align != "center" && align != "end") {
                throw IllegalArgumentException("$name.align must be start, center, or end.")
            }
        }
        if (!definition.has("media")) return
        if (type == "center") {
            throw IllegalArgumentException("$name.media is not supported for a center layout.")
        }
        val media = definition.opt("media") as? JSONArray
            ?: throw IllegalArgumentException("$name.media must be an array.")
        for (index in 0 until media.length()) {
            val ruleName = "$name.media[$index]"
            val rule = media.opt(index) as? JSONObject
            val ruleType = rule?.opt("type") as? String
            if (rule == null || (ruleType != "vertical" && ruleType != "horizontal")) {
                throw IllegalArgumentException("$ruleName.type must be 'vertical' or 'horizontal'.")
            }
            for (key in listOf("minWidth", "maxWidth")) {
                if (rule.has(key) && ((rule.opt(key) as? Int) ?: -1) < 0) {
                    throw IllegalArgumentException("$ruleName.$key must be a non-negative integer.")
                }
            }
            if (!rule.has("minWidth") && !rule.has("maxWidth")) {
                throw IllegalArgumentException("$ruleName needs minWidth or maxWidth.")
            }
        }
    }

    internal fun resolveLayoutType(layout: JSONObject?, widthDp: Int): String {
        var type = layout?.optString("type").takeUnless { it.isNullOrEmpty() } ?: "vertical"
        val media = layout?.optJSONArray("media") ?: return type
        for (index in 0 until media.length()) {
            val rule = media.getJSONObject(index)
            if (widthDp >= rule.optInt("minWidth", 0) &&
                widthDp <= rule.optInt("maxWidth", Int.MAX_VALUE)) {
                type = rule.getString("type")
            }
        }
        return type
    }

    private fun validateControlMedia(media: JSONArray?, name: String) {
        if (media == null) {
            throw IllegalArgumentException("$name must be an array.")
        }
        for (index in 0 until media.length()) {
            val ruleName = "$name[$index]"
            val rule = media.opt(index) as? JSONObject
                ?: throw IllegalArgumentException("$ruleName must be an object.")
            val hasMin = rule.has("minWidth")
            val hasMax = rule.has("maxWidth")
            if (!hasMin && !hasMax) {
                throw IllegalArgumentException("$ruleName needs minWidth or maxWidth.")
            }
            for (key in listOf("minWidth", "maxWidth")) {
                if (rule.has(key) && ((rule.opt(key) as? Int) ?: -1) < 0) {
                    throw IllegalArgumentException("$ruleName.$key must be a non-negative integer.")
                }
            }
            if (rule.opt("visible") !is Boolean) {
                throw IllegalArgumentException("$ruleName.visible must be a boolean.")
            }
        }
    }

    internal fun resolveControlVisibility(media: JSONArray, widthDp: Int): Boolean {
        var visible = true
        for (index in 0 until media.length()) {
            val rule = media.getJSONObject(index)
            if (widthDp >= rule.optInt("minWidth", 0) &&
                widthDp <= rule.optInt("maxWidth", Int.MAX_VALUE)) {
                visible = rule.getBoolean("visible")
            }
        }
        return visible
    }

    internal fun orientationFor(layout: JSONObject?, widthDp: Int): Int =
        if (resolveLayoutType(layout, widthDp) == "horizontal") android.widget.LinearLayout.HORIZONTAL
        else android.widget.LinearLayout.VERTICAL

    private fun validateActions(control: JSONObject) {
        if (!control.has("actions")) return
        val actions = control.getJSONObject("actions")
        val supportedEvents = when (requiredString(control, "type")) {
            "button", "group" -> setOf("click")
            "comboBox", "checkbox", "radioGroup" -> setOf("change")
            "list" -> setOf("change", "reorder", "context")
            "tabs" -> setOf("change")
            "textField" -> setOf("input", "enter")
            "textArea", "slider" -> setOf("input")
            else -> emptySet()
        }
        val eventTypes = actions.keys()
        while (eventTypes.hasNext()) {
            val eventType = eventTypes.next()
            if (eventType !in supportedEvents) {
                throw IllegalArgumentException(
                    "${control.getString("type")} does not support the '$eventType' action event.")
            }
            validateActionObject(actions.getJSONObject(eventType))
        }
    }

    private fun validateActionObject(action: JSONObject) {
        requiredString(action, "function")
    }

    private fun validateSelection(control: JSONObject) {
        val options = stringArray(control.getJSONArray("options"))
        val selected = requiredInt(control, "selectedIndex")
        if (selected !in options.indices) {
            throw IllegalArgumentException("${control.getString("type")}.selectedIndex is out of range.")
        }
    }

    private fun validateMenus(menus: JSONArray) {
        val groups = mutableMapOf<String, MutableSet<String>>()
        for (menuIndex in 0 until menus.length()) {
            val menu = menus.getJSONObject(menuIndex)
            requiredString(menu, "label")
            validateMenuItems(menu.getJSONArray("items"), groups)
        }
    }

    private fun validateMenuItems(
        items: JSONArray,
        groups: MutableMap<String, MutableSet<String>>
    ) {
        if (items.length() == 0) throw IllegalArgumentException("Menu cannot be empty.")
        for (index in 0 until items.length()) {
            val item = items.getJSONObject(index)
            val text = requiredString(item, "text")
            if (item.has("items")) {
                if (item.has("action") || item.has("group")) {
                    throw IllegalArgumentException("A submenu cannot have an action or a group.")
                }
                if (item.has("message")) requiredString(item, "message")
                validateMenuItems(item.getJSONArray("items"), groups)
                continue
            }
            requiredString(item, "message")
            if (item.has("action")) {
                val action = item.optJSONObject("action")
                    ?: throw IllegalArgumentException("Menu action must be an object.")
                validateActionObject(action)
            }
            if (item.has("group")) {
                val group = requiredString(item, "group")
                val seen = groups.getOrPut(group) { mutableSetOf() }
                if (!seen.add(text)) {
                    throw IllegalArgumentException("Menu group '$group' repeats '$text'.")
                }
            }
        }
    }

    internal fun theme(ui: JSONObject): ThemeColors {
        if (!ui.has("theme")) return ThemeColors(null, null)
        val theme = ui.optJSONObject("theme")
            ?: throw IllegalArgumentException("theme must be an object.")
        return ThemeColors(
            optionalColor(theme, "backgroundColor", "theme.backgroundColor"),
            optionalColor(theme, "foregroundColor", "theme.foregroundColor")
        )
    }

    internal class Splash(
        val image: String,
        val duration: Int,
        val background: Int?,
    )

    internal fun splash(ui: JSONObject): Splash? {
        if (!ui.has("splash")) return null
        val splash = ui.optJSONObject("splash")
            ?: throw IllegalArgumentException("splash must be an object.")
        val duration = if (splash.has("duration")) {
            val value = splash.opt("duration")
            if (value !is Int || value <= 0) {
                throw IllegalArgumentException("splash.duration must be a positive integer.")
            }
            value
        } else {
            2000
        }
        val rawImage = splash.opt("image")
        if (rawImage !is String || rawImage.isBlank()) {
            throw IllegalArgumentException(
                "splash.image must be a non-empty path inside the project.")
        }
        return Splash(
            splashImage(rawImage.trim()),
            duration,
            optionalColor(splash, "backgroundColor", "splash.backgroundColor"),
        )
    }

    private fun splashImage(image: String): String {
        val normalized = try {
            EmbeddedResources.normalize(image)
        } catch (exception: IllegalArgumentException) {
            throw IllegalArgumentException("splash.image must stay inside the project.")
        }
        val extension = normalized.substringAfterLast('.', "").lowercase()
        if (extension !in setOf("jpg", "jpeg", "png", "gif")) {
            throw IllegalArgumentException("splash.image must be a JPEG, PNG, or GIF file.")
        }
        return normalized
    }

    internal fun chromeColors(window: JSONObject): ThemeColors {
        val background = optionalColor(window, "backgroundColor", "window.backgroundColor")
        val explicit = optionalColor(window, "foregroundColor", "window.foregroundColor")
        val foreground = explicit ?: background?.let { contrastForeground(it) }
        return ThemeColors(background, foreground)
    }

    internal fun backgroundColor(control: JSONObject): Int? =
        optionalColor(control, "backgroundColor", "control.backgroundColor")

    internal fun foregroundColor(control: JSONObject): Int? =
        optionalColor(control, "foregroundColor", "control.foregroundColor")

    internal fun borderColor(control: JSONObject): Int? =
        optionalColor(control, "borderColor", "control.borderColor")

    internal fun contrastForeground(color: Int): Int {
        fun linear(channel: Int): Double {
            val value = channel / 255.0
            return if (value <= 0.04045) value / 12.92 else ((value + 0.055) / 1.055).pow(2.4)
        }
        val luminance = 0.2126 * linear(Color.red(color)) +
            0.7152 * linear(Color.green(color)) +
            0.0722 * linear(Color.blue(color))
        val black = (luminance + 0.05) / 0.05
        val white = 1.05 / (luminance + 0.05)
        return if (black >= white) Color.BLACK else Color.WHITE
    }

    private fun optionalColor(source: JSONObject, key: String, label: String): Int? {
        if (!source.has(key)) return null
        val value = source.opt(key)
        if (value !is String || !value.matches(Regex("#[0-9A-Fa-f]{6}"))) {
            throw IllegalArgumentException("$label must be a #RRGGBB color.")
        }
        return Color.parseColor(value)
    }

    internal fun stringArray(array: JSONArray): List<String> =
        (0 until array.length()).map { index ->
            (array.get(index) as? String)?.takeIf { it.isNotBlank() }
                ?: throw IllegalArgumentException("Options must be non-empty strings.")
        }.also {
            if (it.isEmpty()) throw IllegalArgumentException("At least one option is required.")
        }

    internal fun requiredString(
        objectValue: JSONObject,
        key: String,
        allowWhitespace: Boolean = false,
    ): String = requiredNonEmptyString(objectValue.opt(key), key, allowWhitespace)

    private fun requiredNonEmptyString(
        value: Any?,
        name: String,
        allowWhitespace: Boolean = false,
    ): String {
        val text = value as? String
            ?: throw IllegalArgumentException("$name must be a non-empty string.")
        val missing = if (allowWhitespace) text.isEmpty() else text.isBlank()
        if (missing) throw IllegalArgumentException("$name must be a non-empty string.")
        return text
    }

    internal fun requiredControlId(value: Any?): String =
        requiredNonEmptyString(value, "Control references")

    internal fun stringValue(objectValue: JSONObject, key: String, allowEmpty: Boolean): String {
        val value = objectValue.opt(key) as? String
            ?: throw IllegalArgumentException("$key must be a string.")
        if (!allowEmpty && value.isBlank()) {
            throw IllegalArgumentException("$key must not be empty.")
        }
        return value
    }

    internal val buttonIconNames = setOf(
        "add", "apply", "assets", "back", "delete", "design", "down",
        "edit", "embed", "forward", "import", "open", "preview", "save", "script", "settings", "up",
    )

    internal fun optionalString(objectValue: JSONObject, key: String): String =
        if (objectValue.has(key) && !objectValue.isNull(key)) {
            stringValue(objectValue, key, allowEmpty = true)
        } else {
            ""
        }

    internal fun requiredInt(objectValue: JSONObject, key: String): Int =
        objectValue.opt(key) as? Int
            ?: throw IllegalArgumentException("$key must be an integer.")

    internal fun requiredBoolean(objectValue: JSONObject, key: String): Boolean =
        objectValue.opt(key) as? Boolean
            ?: throw IllegalArgumentException("$key must be a boolean.")

    internal fun optionalBoolean(
        objectValue: JSONObject,
        key: String,
        defaultValue: Boolean = false
    ): Boolean {
        if (!objectValue.has(key)) return defaultValue
        return objectValue.opt(key) as? Boolean
            ?: throw IllegalArgumentException("$key must be a boolean.")
    }

    internal fun optionalOrientation(window: JSONObject): String {
        if (!window.has("orientation")) return ""
        val value = window.opt("orientation") as? String
        if (value == "landscape" || value == "portrait") return value
        throw IllegalArgumentException(
            "window.orientation must be \"landscape\" or \"portrait\"."
        )
    }

    internal class FontSize(val value: Double, val points: Boolean) {
        fun cssPixels(): Float {
            val pixels = if (points) value * 96.0 / 72.0 else value
            return pixels.toFloat()
        }
    }

    internal fun fontSize(control: JSONObject): FontSize {
        val raw = control.opt("fontSize")
        if (raw is Int && raw > 0) {
            return FontSize(raw.toDouble(), points = false)
        }
        if (raw is String) {
            val match = Regex("^(\\d+(?:\\.\\d+)?)(px|pt)$").matchEntire(raw)
            val size = match?.groupValues?.get(1)?.toDoubleOrNull()
            if (match != null && size != null && size > 0.0 && size.isFinite()) {
                return FontSize(size, points = match.groupValues[2] == "pt")
            }
        }
        throw IllegalArgumentException(
            "fontSize must be a positive pixel count or a px or pt size."
        )
    }

    internal fun aspectRatio(control: JSONObject): Double {
        val number = when (val value = control.opt("aspectRatio")) {
            is Int -> value.toDouble()
            is Long -> value.toDouble()
            is Double -> value
            else -> throw IllegalArgumentException("aspectRatio must be a positive number.")
        }
        if (!number.isFinite() || number <= 0.0) {
            throw IllegalArgumentException("aspectRatio must be a positive number.")
        }
        return number
    }

    internal fun positiveInt(objectValue: JSONObject, key: String): Int =
        requiredInt(objectValue, key).takeIf { it > 0 }
            ?: throw IllegalArgumentException("$key must be a positive integer.")

    internal fun nonNegativeInt(objectValue: JSONObject, key: String): Int =
        requiredInt(objectValue, key).takeIf { it >= 0 }
            ?: throw IllegalArgumentException("$key must be a non-negative integer.")

    internal fun requiredDimension(objectValue: JSONObject, key: String): UiDimension =
        optionalDimension(objectValue, key)
            ?: throw IllegalArgumentException("$key must be a positive pixel value or percentage.")

    internal fun optionalDimension(objectValue: JSONObject, key: String): UiDimension? {
        if (!objectValue.has(key)) return null
        val value = objectValue.opt(key)
        if (value is Int && value > 0) return UiDimension(value, null)
        if (value is String) {
            val match = Regex("^(\\d+(?:\\.\\d+)?)%$").matchEntire(value)
            val percent = match?.groupValues?.get(1)?.toDoubleOrNull()
            if (percent != null && percent > 0 && percent <= 100) {
                return UiDimension(null, percent)
            }
        }
        throw IllegalArgumentException(
            "$key must be a positive pixel value or a percentage greater than 0% and at most 100."
        )
    }
}
