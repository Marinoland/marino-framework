package com.marinoland.framework

import org.json.JSONArray
import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.hypot
import kotlin.math.sqrt

/* Tilemaps and navmesh. Absent when graphics-tilemap is excluded. */

internal fun GraphicsWorld.defineNavDocTilemap(path: String, document: Map<String, Any?>) {
    if (path.isEmpty()) throw IllegalArgumentException("Navmesh path must be a string.")
    val cell = if (document.containsKey("cell")) finite(document["cell"], "cell") else 0.0
    val list = if (document.containsKey("polygons")) {
        document["polygons"] as? List<*> ?: throw IllegalArgumentException("polygons must be an array.")
    } else emptyList<Any?>()
    val polygons = ArrayList<NavPolygon>()
    for ((index, value) in list.withIndex()) {
        val poly = value as? Map<*, *> ?: throw IllegalArgumentException("a nav polygon must be an object.")
        val center = poly["center"] as? Map<*, *> ?: throw IllegalArgumentException("a nav polygon needs a center.")
        fun axis(name: String) = if (center.containsKey(name)) finite(center[name], name) else 0.0
        val rawNeighbors = (poly["neighbors"] as? List<*>) ?: emptyList<Any?>()
        val neighbors = ArrayList<Int>()
        for (item in rawNeighbors) {
            val number = finite(item, "neighbor")
            if (number != floor(number) || number < 0 || number >= list.size) {
                throw IllegalArgumentException("invalid neighbor at polygon $index.")
            }
            neighbors.add(number.toInt())
        }
        val blocked = poly["blocked"] as? Boolean ?: false
        polygons.add(NavPolygon(axis("x"), axis("y"), axis("z"), neighbors, blocked))
    }
    navs[path] = NavDoc(cell, polygons)
}

private fun navDistance(a: NavPolygon, x: Double, z: Double): Double {
    val dx = a.x - x
    val dz = a.z - z
    return kotlin.math.sqrt(dx * dx + dz * dz)
}

private fun nearestNav(doc: NavDoc, x: Double, z: Double): Int {
    var best = -1
    var distance = Double.POSITIVE_INFINITY
    for ((index, poly) in doc.polygons.withIndex()) {
        if (poly.blocked) continue
        val candidate = navDistance(poly, x, z)
        if (candidate < distance) { best = index; distance = candidate }
    }
    return if (distance <= doc.cell * 2.0) best else -1
}

private fun GraphicsWorld.ensureNav(path: String): NavDoc? {
    navs[path]?.let { return it }
    val text = try { clipResource?.invoke(path) } catch (error: Exception) { null } ?: return null
    val document = parseGraphicsDocument(text, "Navmesh", path)
    defineNavDocTilemap(path, document)
    return navs[path]
}

internal fun GraphicsWorld.navPathJsonTilemap(path: String, fx: Double, fz: Double, tx: Double, tz: Double): String {
    val doc = ensureNav(path) ?: return "null"
    val start = nearestNav(doc, fx, fz)
    val goal = nearestNav(doc, tx, tz)
    if (start < 0 || goal < 0) return "null"
    val open = ArrayList<Pair<Int, Double>>()
    val costs = HashMap<Int, Double>()
    val came = HashMap<Int, Int>()
    val seen = HashSet<Int>()
    open.add(start to 0.0)
    costs[start] = 0.0
    while (open.isNotEmpty()) {
        open.sortBy { it.second }
        val (index, cost) = open.removeAt(0)
        if (!seen.add(index)) continue
        if (index == goal) {
            val route = ArrayList<Int>()
            var walk: Int? = goal
            while (walk != null) {
                route.add(walk)
                walk = came[walk]
            }
            route.reverse()
            val out = StringBuilder("[")
            for ((i, p) in route.withIndex()) {
                if (i > 0) out.append(',')
                val poly = doc.polygons[p]
                out.append("{\"x\":").append(jsNum(poly.x))
                    .append(",\"y\":").append(jsNum(poly.y))
                    .append(",\"z\":").append(jsNum(poly.z)).append('}')
            }
            return out.append(']').toString()
        }
        val poly = doc.polygons[index]
        for (next in poly.neighbors) {
            val target = doc.polygons[next]
            if (target.blocked || seen.contains(next)) continue
            val nextCost = cost + navDistance(poly, target.x, target.z)
            val known = costs[next]
            if (known != null && nextCost >= known - 1e-9) continue
            costs[next] = nextCost
            came[next] = index
            open.add(next to nextCost + navDistance(target, doc.polygons[goal].x, doc.polygons[goal].z))
        }
    }
    return "null"
}

private fun jsNum(value: Double): String {
    if (value == 0.0) return "0"
    if (value == floor(value) && kotlin.math.abs(value) < 1e15) return value.toLong().toString()
    return value.toString()
}

internal fun GraphicsWorld.navBlockTilemap(path: String, x: Double, z: Double, radius: Double) {
    if (!x.isFinite() || !z.isFinite() || !radius.isFinite() || radius < 0.0) {
        throw IllegalArgumentException("navBlock requires finite coordinates and a non-negative radius.")
    }
    val doc = ensureNav(path) ?: return
    for (poly in doc.polygons) if (navDistance(poly, x, z) <= radius) poly.blocked = true
}

internal fun GraphicsWorld.navClearTilemap(path: String) {
    val doc = ensureNav(path) ?: return
    for (poly in doc.polygons) poly.blocked = false
}

internal fun GraphicsWorld.defineTilesetTilemap(path: String, document: Map<String, Any?>) {
    val atlas = document["atlas"] as? String ?: ""
    val frames = HashMap<Double, String>()
    val solids = HashSet<Double>()
    val tiles = document["tiles"] as? List<*> ?: emptyList<Any?>()
    for (value in tiles) {
        val tile = value as? Map<*, *> ?: throw IllegalArgumentException("a tile must be an object.")
        val id = finite(tile["id"], "id")
        if (tile.containsKey("frame")) frames[id] = tile["frame"] as? String ?: ""
        if (id != 0.0 && tile["solid"] == true) solids.add(id)
    }
    tilesets[path] = TileSetAsset(atlas, frames, solids)
}

private fun GraphicsWorld.tilemapOf(id: String, label: String): Pair<WorldNode, WorldComponent> {
    val node = nodes[id]
    if (node == null || node.removing) throw IllegalArgumentException("No graphics object with id '$id'.")
    val map = node.components.firstOrNull { it.type == "tilemap" }
        ?: throw IllegalArgumentException("Graphics object '$id' has no tilemap.")
    if (map.tileData.isEmpty() && map.tileDataFile.isNotEmpty()) {
        val text = clipResource?.invoke(map.tileDataFile)
        if (text != null) {
            val array = try { JSONArray(text) } catch (error: Exception) {
                throw IllegalArgumentException("Tile data '${map.tileDataFile}' is not valid JSON.")
            }
            for (index in 0 until array.length()) {
                val tile = finite(array.get(index), "data")
                if (tile != floor(tile)) throw IllegalArgumentException("data must be integers.")
                map.tileData.add(tile)
            }
        }
    }
    return node to map
}

private fun tileIndex(map: WorldComponent, column: Double, row: Double): Int {
    if (!column.isFinite() || !row.isFinite() || column != floor(column) || row != floor(row) ||
        column < 0.0 || row < 0.0 || column >= map.tileColumns || row >= map.tileRows) {
        throw IllegalArgumentException("Tile coordinate is outside the map.")
    }
    return row.toInt() * map.tileColumns + column.toInt()
}

internal fun GraphicsWorld.tileTilemap(id: String, column: Double, row: Double): Double {
    val (_, map) = tilemapOf(id, "tile")
    val index = tileIndex(map, column, row)
    return if (index < map.tileData.size) map.tileData[index] else 0.0
}

internal fun GraphicsWorld.setTileTilemap(id: String, column: Double, row: Double, tile: Double) {
    val (_, map) = tilemapOf(id, "setTile")
    val index = tileIndex(map, column, row)
    if (!tile.isFinite()) throw IllegalArgumentException("tile must be a finite number.")
    if (tile != floor(tile)) throw IllegalArgumentException("tile must be an integer.")
    while (map.tileData.size <= index) map.tileData.add(0.0)
    map.tileData[index] = tile
}

internal fun GraphicsWorld.tilePathJsonTilemap(id: String, fromColumn: Double, fromRow: Double,
                                       toColumn: Double, toRow: Double): String {
    val (_, map) = tilemapOf(id, "path")
    fun inside(c: Double, r: Double) = c.isFinite() && r.isFinite() && c == floor(c) && r == floor(r) &&
        c >= 0.0 && r >= 0.0 && c < map.tileColumns && r < map.tileRows
    if (!inside(fromColumn, fromRow) || !inside(toColumn, toRow)) return "null"
    val solidIds = tilesets[map.tileSet]?.solids ?: emptySet()
    fun blocked(c: Int, r: Int): Boolean {
        val index = r * map.tileColumns + c
        val tile = if (index < map.tileData.size) map.tileData[index] else 0.0
        return solidIds.contains(tile)
    }
    val fc = fromColumn.toInt(); val fr = fromRow.toInt()
    val tc = toColumn.toInt(); val tr = toRow.toInt()
    if (blocked(fc, fr) || blocked(tc, tr)) return "null"
    data class Cell(val c: Int, val r: Int)
    val open = ArrayList<Pair<Cell, Double>>()
    val came = HashMap<Cell, Cell>()
    val cost = HashMap<Cell, Double>()
    val seen = HashSet<Cell>()
    val dirs = listOf(
        Triple(1, 0, 1.0), Triple(-1, 0, 1.0), Triple(0, 1, 1.0), Triple(0, -1, 1.0),
        Triple(1, 1, 1.414), Triple(1, -1, 1.414), Triple(-1, 1, 1.414), Triple(-1, -1, 1.414),
    )
    val start = Cell(fc, fr); val goal = Cell(tc, tr)
    open.add(start to 0.0); cost[start] = 0.0
    while (open.isNotEmpty()) {
        open.sortBy { it.second }
        val (current, g) = open.removeAt(0)
        if (!seen.add(current)) continue
        if (current == goal) {
            val route = ArrayList<Cell>()
            var walk: Cell? = goal
            while (walk != null) { route.add(walk); walk = came[walk] }
            route.reverse()
            val out = StringBuilder("[")
            for ((i, cell) in route.withIndex()) {
                if (i > 0) out.append(',')
                out.append("{\"column\":").append(cell.c).append(",\"row\":").append(cell.r).append('}')
            }
            return out.append(']').toString()
        }
        val expanded = seen.size
        if (expanded > map.tileColumns * map.tileRows) return "null"
        for (dir in dirs) {
            val c = current.c + dir.first; val r = current.r + dir.second
            if (!inside(c.toDouble(), r.toDouble()) || blocked(c, r)) continue
            if (dir.first != 0 && dir.second != 0 && (blocked(current.c + dir.first, current.r) || blocked(current.c, current.r + dir.second))) continue
            val next = Cell(c, r)
            val nextCost = g + dir.third
            val known = cost[next]
            if (known != null && nextCost >= known - 1e-9) continue
            cost[next] = nextCost
            came[next] = current
            open.add(next to nextCost + kotlin.math.hypot((tc - c).toDouble(), (tr - r).toDouble()))
        }
    }
    return "null"
}

internal fun installGraphicsTilemap() {
    SimHooks.defineTileset = { world, path, document -> world.defineTilesetTilemap(path, document) }
    SimHooks.tile = { world, id, column, row -> world.tileTilemap(id, column, row) }
    SimHooks.setTile = { world, id, column, row, tile -> world.setTileTilemap(id, column, row, tile) }
    SimHooks.tilePathJson = { world, id, fromColumn, fromRow, toColumn, toRow ->
        world.tilePathJsonTilemap(id, fromColumn, fromRow, toColumn, toRow)
    }
    SimHooks.defineNavDoc = { world, path, document -> world.defineNavDocTilemap(path, document) }
    SimHooks.navPathJson = { world, path, fx, fz, tx, tz -> world.navPathJsonTilemap(path, fx, fz, tx, tz) }
    SimHooks.navBlock = { world, path, x, z, radius -> world.navBlockTilemap(path, x, z, radius) }
    SimHooks.navClear = { world, path -> world.navClearTilemap(path) }
}
