package com.marinoland.framework

import org.json.JSONObject
import kotlin.math.max
import kotlin.math.min

internal data class SafeArea(val left: Double, val top: Double, val right: Double, val bottom: Double)
internal data class HudRect(val x: Double, val y: Double, val width: Double, val height: Double, val yDown: Boolean = true)
internal data class HudGlyph(
    val x: Double,
    val y: Double,
    val width: Double,
    val height: Double,
    val u0: Double,
    val v0: Double,
    val u1: Double,
    val v1: Double,
)
internal data class FontGlyph(
    val advance: Double,
    val width: Double,
    val height: Double,
    val u0: Double,
    val v0: Double,
    val u1: Double,
    val v1: Double,
)
internal data class FontAsset(
    val size: Double,
    val lineHeight: Double,
    val glyphs: Map<String, FontGlyph>,
)

private fun hudNumber(map: Map<*, *>?, name: String): Double? {
    val raw = map?.get(name) ?: return null
    val num = (raw as? Number)?.toDouble() ?: return null
    return if (num.isFinite()) num else null
}

private fun hudNumberOr(map: Map<*, *>?, name: String, fallback: Double): Double =
    hudNumber(map, name) ?: fallback

private fun hudBoolOr(map: Map<*, *>?, name: String, fallback: Boolean): Boolean {
    val raw = map?.get(name) ?: return fallback
    return raw as? Boolean ?: fallback
}

private fun hudStringOr(map: Map<*, *>?, name: String, fallback: String): String {
    val raw = map?.get(name) ?: return fallback
    return raw as? String ?: fallback
}

private fun hudPoint(map: Map<*, *>?, name: String, dx: Double, dy: Double): Pair<Double, Double> {
    val obj = map?.get(name) as? Map<*, *> ?: return dx to dy
    return hudNumberOr(obj, "x", dx) to hudNumberOr(obj, "y", dy)
}

private fun hudActionSource(map: Map<*, *>?, name: String): String? {
    val raw = map?.get(name) ?: return null
    if (raw is String) return raw.ifEmpty { null }
    if (raw is Map<*, *>) {
        val fn = raw["function"] as? String
        if (!fn.isNullOrEmpty()) return "$fn()"
    }
    return null
}

private fun isWidgetType(type: String): Boolean =
    type == "button" || type == "slider" || type == "toggle"

private fun hudLayoutRect(parent: HudRect, rect: WorldComponent, yDown: Boolean): HudRect {
    val stored = rect.stored
    val (minX, minY) = hudPoint(stored, "anchorMin", 0.0, 0.0)
    val (maxX, maxY) = hudPoint(stored, "anchorMax", 0.0, 0.0)
    val (pivotX, pivotY) = hudPoint(stored, "pivot", 0.5, 0.5)
    val left = hudNumberOr(stored, "left", 0.0)
    val right = hudNumberOr(stored, "right", 0.0)
    val top = hudNumberOr(stored, "top", 0.0)
    val bottom = hudNumberOr(stored, "bottom", 0.0)
    val width = hudNumberOr(stored, "width", 100.0)
    val height = hudNumberOr(stored, "height", 100.0)
    if (minX == maxX && minY == maxY) {
        val anchorX = parent.x + minX * parent.width
        val anchorY = parent.y + minY * parent.height
        val px = anchorX + left
        val py = if (yDown) anchorY - bottom else anchorY + bottom
        return HudRect(
            x = px - pivotX * width,
            y = if (yDown) py - pivotY * height else py - (1.0 - pivotY) * height,
            width = width,
            height = height,
            yDown = yDown,
        )
    }
    val x0 = parent.x + minX * parent.width + left
    val x1 = parent.x + maxX * parent.width - right
    val y0 = parent.y + minY * parent.height + if (yDown) top else bottom
    val y1 = parent.y + maxY * parent.height - if (yDown) bottom else top
    return HudRect(x0, y0, x1 - x0, y1 - y0, yDown)
}

internal fun GraphicsWorld.setViewport(width: Double, height: Double) {
    viewportWidth = if (width > 0.0) width else 0.0
    viewportHeight = if (height > 0.0) height else 0.0
}

internal fun GraphicsWorld.setSafeInsets(left: Double, top: Double, right: Double, bottom: Double) {
    safeLeft = if (left.isFinite()) left else 0.0
    safeTop = if (top.isFinite()) top else 0.0
    safeRight = if (right.isFinite()) right else 0.0
    safeBottom = if (bottom.isFinite()) bottom else 0.0
}

internal fun GraphicsWorld.safeArea(): SafeArea = SafeArea(safeLeft, safeTop, safeRight, safeBottom)

internal fun fontImagePath(path: String): String {
    if (path.isEmpty()) return ""
    val lower = path.lowercase()
    if (lower.endsWith(".json")) return path.substring(0, path.length - 5) + ".png"
    if (lower.endsWith(".png")) return path
    return if (path.startsWith("imported/")) "$path.png" else "imported/$path.png"
}

private fun fontMetadataPath(path: String): String {
    val lower = path.lowercase()
    if (lower.endsWith(".json")) return path
    if (lower.endsWith(".png")) return path.substring(0, path.length - 4) + ".json"
    return if (path.startsWith("imported/")) "$path.json" else "imported/$path.json"
}

/* Loads a cooked font JSON from embedded resources once. A missing or bad
 * font is remembered so the draw list does not read it again each frame. */
internal fun GraphicsWorld.fontFor(path: String): FontAsset? {
    if (path.isEmpty()) return null
    fonts[path]?.let { return it }
    if (missingFonts.contains(path)) return null
    val read = fontResource
    if (read != null) {
        val candidates = listOf(path, fontMetadataPath(path)).distinct()
        for (candidate in candidates) {
            val text = try { read(candidate) } catch (_: Exception) { continue }
            try {
                defineFont(path, text)
                return fonts[path]
            } catch (_: Exception) {
                // Try the next resource path.
            }
        }
    }
    missingFonts.add(path)
    return null
}

internal fun GraphicsWorld.defineFont(path: String, jsonText: String) {
    if (path.isEmpty()) throw IllegalArgumentException("a font requires a path.")
    val root = try {
        JSONObject(jsonText)
    } catch (_: Exception) {
        throw IllegalArgumentException("Font '$path' is not valid JSON.")
    }
    val sizeRaw = root.optDouble("size", 16.0)
    val size = if (sizeRaw.isFinite() && sizeRaw > 0.0) sizeRaw else 16.0
    val lineRaw = root.optDouble("lineHeight", size)
    val lineHeight = if (lineRaw.isFinite() && lineRaw > 0.0) lineRaw else size
    val glyphsObj = root.optJSONObject("glyphs")
    val glyphs = HashMap<String, FontGlyph>()
    if (glyphsObj != null) {
        val keys = glyphsObj.keys()
        while (keys.hasNext()) {
            val key = keys.next()
            val g = glyphsObj.optJSONObject(key) ?: continue
            glyphs[key] = FontGlyph(
                advance = g.optDouble("advance", 0.0).let { if (it.isFinite()) it else 0.0 },
                width = g.optDouble("width", 0.0).let { if (it.isFinite()) it else 0.0 },
                height = g.optDouble("height", 0.0).let { if (it.isFinite()) it else 0.0 },
                u0 = g.optDouble("u0", 0.0).let { if (it.isFinite()) it else 0.0 },
                v0 = g.optDouble("v0", 0.0).let { if (it.isFinite()) it else 0.0 },
                u1 = g.optDouble("u1", 0.0).let { if (it.isFinite()) it else 0.0 },
                v1 = g.optDouble("v1", 0.0).let { if (it.isFinite()) it else 0.0 },
            )
        }
    }
    fonts[path] = FontAsset(size, lineHeight, glyphs)
    missingFonts.remove(path)
}

internal fun layoutTextRecords(
    text: String,
    font: FontAsset,
    requestedSize: Double,
    align: String,
    anchorX: Double?,
    anchorY: Double?,
): List<HudGlyph> {
    val fontSize = if (font.size > 0.0) font.size else 16.0
    val scale = (if (requestedSize > 0.0) requestedSize else fontSize) / fontSize
    val lineHeight = (if (font.lineHeight > 0.0) font.lineHeight else fontSize) * scale
    val lines = text.split("\n")
    val widths = DoubleArray(lines.size)
    var blockWidth = 0.0
    for (i in lines.indices) {
        var w = 0.0
        for (ch in lines[i]) {
            val glyph = font.glyphs[ch.toString()]
            val adv = if (glyph != null && glyph.advance != 0.0) glyph.advance else fontSize * 0.5
            w += adv * scale
        }
        widths[i] = w
        if (w > blockWidth) blockWidth = w
    }
    val blockHeight = lines.size * lineHeight
    val ax = anchorX ?: when (align) {
        "center" -> 0.5
        "right" -> 1.0
        else -> 0.0
    }
    val ay = anchorY ?: 0.0
    val originX = if (ax == 0.0) 0.0 else -ax * blockWidth
    val originY = if (ay == 0.0) 0.0 else -ay * blockHeight
    val records = ArrayList<HudGlyph>()
    for (i in lines.indices) {
        var x = originX
        if (align == "center") x += (blockWidth - widths[i]) / 2.0
        else if (align == "right") x += blockWidth - widths[i]
        val y = originY + i * lineHeight
        for (ch in lines[i]) {
            val glyph = font.glyphs[ch.toString()]
            val adv = if (glyph != null && glyph.advance != 0.0) glyph.advance else fontSize * 0.5
            if (glyph != null && glyph.u1 > glyph.u0) {
                records.add(
                    HudGlyph(
                        x = x,
                        y = y,
                        width = glyph.width * scale,
                        height = glyph.height * scale,
                        u0 = glyph.u0,
                        v0 = glyph.v0,
                        u1 = glyph.u1,
                        v1 = glyph.v1,
                    ),
                )
            }
            x += adv * scale
        }
    }
    return records
}

private fun GraphicsWorld.canvasFrame(canvas: WorldComponent): HudRect {
    val sizeObj = canvas.stored["size"] as? Map<*, *>
    val sw = hudNumber(sizeObj, "width")
    val sh = hudNumber(sizeObj, "height")
    var x = 0.0
    var y = 0.0
    var width = if (sw != null && sw > 0.0) sw else viewportWidth
    var height = if (sh != null && sh > 0.0) sh else viewportHeight
    val mode = hudStringOr(canvas.stored, "mode", "overlay")
    val safe = hudBoolOr(canvas.stored, "safe", false)
    if (safe && mode != "world") {
        x += safeLeft
        y += safeTop
        width -= safeLeft + safeRight
        height -= safeTop + safeBottom
    }
    return HudRect(x, y, width, height, mode != "world")
}

internal fun GraphicsWorld.layoutNode(node: WorldNode): HudRect? {
    var owner: WorldNode? = null
    var canvas: WorldComponent? = null
    var current: WorldNode? = node
    while (current != null) {
        val found = current.components.firstOrNull { it.type == "canvas" && it.enabled }
        if (found != null) {
            owner = current
            canvas = found
            break
        }
        current = if (current.parentId.isEmpty()) null else nodes[current.parentId]
    }
    if (owner == null || canvas == null) return null
    val chain = ArrayList<WorldNode>()
    current = node
    while (current != null) {
        chain.add(current)
        if (current === owner) break
        current = if (current.parentId.isEmpty()) null else nodes[current.parentId]
    }
    chain.reverse()
    var parent = canvasFrame(canvas)
    var result: HudRect? = null
    for (item in chain) {
        val rect = item.components.firstOrNull { it.type == "rect" && it.enabled } ?: continue
        result = hudLayoutRect(parent, rect, parent.yDown)
        parent = result
    }
    return result
}

internal fun GraphicsWorld.layoutOf(id: String): HudRect? {
    val node = nodes[id] ?: return null
    if (node.removing) return null
    return layoutNode(node)
}

private fun pointInHudRect(rect: HudRect, x: Double, y: Double): Boolean =
    x >= rect.x && x <= rect.x + rect.width && y >= rect.y && y <= rect.y + rect.height

private fun GraphicsWorld.frontWidget(x: Double, y: Double): Triple<WorldNode, Int, HudRect>? {
    var found: Triple<WorldNode, Int, HudRect>? = null
    for (id in order) {
        val node = nodes[id] ?: continue
        if (node.removing || !active(node)) continue
        val widgetIndex = node.components.indexOfFirst { it.enabled && isWidgetType(it.type) }
        if (widgetIndex < 0) continue
        val rect = layoutNode(node) ?: continue
        if (pointInHudRect(rect, x, y)) found = Triple(node, widgetIndex, rect)
    }
    return found
}

private fun GraphicsWorld.writeSlider(node: WorldNode, widget: WorldComponent, rect: HudRect, x: Double) {
    val span = rect.width
    val ratio = if (span == 0.0) 0.0 else (x - rect.x) / span
    val clamped = max(0.0, min(1.0, ratio))
    val minVal = hudNumberOr(widget.stored, "min", 0.0)
    val maxVal = hudNumberOr(widget.stored, "max", 1.0)
    val value = minVal + (maxVal - minVal) * clamped
    widget.stored["value"] = value
    val source = hudActionSource(widget.stored, "change") ?: return
    calls.add(eventCall(source, false, "change", node.id, value = value))
}

internal fun GraphicsWorld.offerHudPointer(type: String, x: Double, y: Double, pointerId: Int): Pair<Boolean, Boolean> {
    if (type == "down") {
        val hit = frontWidget(x, y) ?: return false to false
        val (node, widgetIndex, rect) = hit
        val widget = node.components[widgetIndex]
        if (widget.type == "button") {
            val source = hudActionSource(widget.stored, "click")
            if (source != null) calls.add(eventCall(source, false, "click", node.id))
        } else if (widget.type == "slider") {
            writeSlider(node, widget, rect, x)
        }
        val blocks = hudBoolOr(widget.stored, "blocks", true)
        if (blocks) {
            hudGrabs[pointerId] = node.id to widgetIndex
            return true to true
        }
        return true to false
    }
    val grab = hudGrabs[pointerId] ?: return false to false
    val node = nodes[grab.first]
    val widget = if (node == null || node.removing || !active(node) || grab.second !in node.components.indices) null
    else node.components[grab.second]
    if (node == null || widget == null || !widget.enabled) {
        hudGrabs.remove(pointerId)
        return true to true
    }
    val rect = layoutNode(node)
    if (rect != null && type == "move" && widget.type == "slider") {
        writeSlider(node, widget, rect, x)
    }
    if (rect != null && type == "up" && widget.type == "toggle" && pointInHudRect(rect, x, y)) {
        val checked = !hudBoolOr(widget.stored, "checked", false)
        widget.stored["checked"] = checked
        val source = hudActionSource(widget.stored, "change")
        if (source != null) calls.add(eventCall(source, false, "change", node.id, value = checked))
    }
    if (type == "up" || type == "cancel") hudGrabs.remove(pointerId)
    return true to true
}

internal fun GraphicsWorld.appendHudVisuals(
    node: WorldNode,
    pose: Pose,
    hasSprite: Boolean,
    sprites: MutableList<SpriteDraw>,
    sceneStart: Int,
): Int {
    var scene = sceneStart
    val text = node.components.firstOrNull { it.enabled && it.type == "text" }
    if (text != null) {
        val fontPath = hudStringOr(text.stored, "font", "")
        val font = fontFor(fontPath)
        if (font != null) {
            val align = hudStringOr(text.stored, "align", "left")
            val glyphs = layoutTextRecords(
                hudStringOr(text.stored, "text", ""),
                font,
                hudNumberOr(text.stored, "size", 0.0),
                align,
                hudNumber(text.stored, "anchorX"),
                hudNumber(text.stored, "anchorY"),
            )
            val color = hudStringOr(text.stored, "color", "#ffffff")
            val space = if (hudStringOr(text.stored, "space", "screen") == "world") "world" else "screen"
            val layer = hudNumberOr(text.stored, "sortingLayer", 0.0).toInt()
            val order = hudNumberOr(text.stored, "order", 0.0)
            glyphs.forEachIndexed { index, glyph ->
                sprites.add(
                    SpriteDraw(
                        Visual(
                            id = "${node.id}#glyph$index",
                            kind = "sprite",
                            x = pose.x + glyph.x,
                            y = pose.y + glyph.y,
                            z = pose.z,
                            width = glyph.width,
                            height = glyph.height,
                            depth = 0.0,
                            rotation = 0.0,
                            rotationX = 0.0,
                            rotationY = 0.0,
                            rotationZ = 0.0,
                            anchorX = 0.0,
                            anchorY = 0.0,
                            circle = false,
                            color = color,
                            image = fontPath,
                            shape = "box",
                            space = space,
                            u0 = glyph.u0,
                            v0 = glyph.v0,
                            u1 = glyph.u1,
                            v1 = glyph.v1,
                            hasUv = true,
                        ),
                        layer = layer,
                        order = order,
                        scene = scene++,
                    ),
                )
            }
        }
    }
    if (!hasSprite) {
        for (widget in node.components) {
            if (!widget.enabled || !isWidgetType(widget.type)) continue
            val rect = layoutNode(node) ?: continue
            if (rect.width <= 0.0 || rect.height <= 0.0) continue
            fun box(suffix: String, bx: Double, by: Double, bw: Double, bh: Double, color: String) {
                sprites.add(
                    SpriteDraw(
                        Visual(
                            id = "${node.id}#widget-$suffix",
                            kind = "sprite",
                            x = bx,
                            y = by,
                            z = pose.z,
                            width = bw,
                            height = bh,
                            depth = 0.0,
                            rotation = 0.0,
                            rotationX = 0.0,
                            rotationY = 0.0,
                            rotationZ = 0.0,
                            anchorX = 0.0,
                            anchorY = 0.0,
                            circle = false,
                            color = color,
                            image = "",
                            shape = "box",
                            space = "screen",
                        ),
                        layer = 0,
                        order = 0.0,
                        scene = scene++,
                    ),
                )
            }
            when (widget.type) {
                "button" -> {
                    val bg = hudStringOr(widget.stored, "background", "#3d4856")
                    box("background", rect.x, rect.y, rect.width, rect.height, bg)
                    val label = hudStringOr(widget.stored, "text", "")
                    val fontPath = hudStringOr(widget.stored, "font", "")
                    val font = fontFor(fontPath)
                    if (label.isNotEmpty() && font != null) {
                        val color = hudStringOr(widget.stored, "color", "#ffffff")
                        val glyphs = layoutTextRecords(label, font, 0.0, "center", null, 0.5)
                        glyphs.forEachIndexed { index, glyph ->
                            sprites.add(
                                SpriteDraw(
                                    Visual(
                                        id = "${node.id}#widget-label#glyph$index",
                                        kind = "sprite",
                                        x = rect.x + glyph.x,
                                        y = rect.y + glyph.y,
                                        z = pose.z,
                                        width = glyph.width,
                                        height = glyph.height,
                                        depth = 0.0,
                                        rotation = 0.0,
                                        rotationX = 0.0,
                                        rotationY = 0.0,
                                        rotationZ = 0.0,
                                        anchorX = 0.0,
                                        anchorY = 0.0,
                                        circle = false,
                                        color = color,
                                        image = fontPath,
                                        shape = "box",
                                        space = "screen",
                                        u0 = glyph.u0,
                                        v0 = glyph.v0,
                                        u1 = glyph.u1,
                                        v1 = glyph.v1,
                                        hasUv = true,
                                    ),
                                    layer = 0,
                                    order = 0.0,
                                    scene = scene++,
                                ),
                            )
                        }
                    }
                }
                "slider" -> {
                    val minVal = hudNumberOr(widget.stored, "min", 0.0)
                    val maxVal = hudNumberOr(widget.stored, "max", 1.0)
                    val value = hudNumberOr(widget.stored, "value", 0.0)
                    val fraction = if (maxVal == minVal) 0.0 else max(0.0, min(1.0, (value - minVal) / (maxVal - minVal)))
                    val trackHeight = min(8.0, rect.height * 0.25)
                    val fillWidth = rect.width * fraction
                    val thumbWidth = min(rect.width, max(1.0, min(rect.height * 0.35, 12.0)))
                    val thumbX = max(0.0, min(rect.width - thumbWidth, fillWidth - thumbWidth / 2.0))
                    box("track", rect.x, rect.y + (rect.height - trackHeight) / 2.0, rect.width, trackHeight, "#3d4856")
                    if (fraction > 0.0) {
                        box("fill", rect.x, rect.y + (rect.height - trackHeight) / 2.0, fillWidth, trackHeight, "#3ddc97")
                    }
                    box("thumb", rect.x + thumbX, rect.y, thumbWidth, rect.height, "#ffffff")
                }
                "toggle" -> {
                    val checked = hudBoolOr(widget.stored, "checked", false)
                    box("background", rect.x, rect.y, rect.width, rect.height, "#3d4856")
                    if (checked) {
                        box("check", rect.x + rect.width * 0.2, rect.y + rect.height * 0.2, rect.width * 0.6, rect.height * 0.6, "#3ddc97")
                    }
                }
            }
        }
    }
    return scene
}
