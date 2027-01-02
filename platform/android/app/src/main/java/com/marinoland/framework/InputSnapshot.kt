package com.marinoland.framework

import android.view.InputDevice
import android.view.MotionEvent
import org.json.JSONArray
import org.json.JSONObject
import org.mozilla.javascript.NativeArray
import org.mozilla.javascript.Scriptable
import org.mozilla.javascript.ScriptableObject
import org.mozilla.javascript.Undefined
import kotlin.math.abs
import kotlin.math.max

/* One rendered frame of keys, pointers, the wheel, and named actions.
 * Events queue until beginFrame, which runs before fixed steps. */
data class ControlActionReading(
    val button: Boolean, val active: Boolean, val x: Double, val y: Double, val value: Double,
)

class InputSnapshot internal constructor(private val controlReading: (String) -> ControlActionReading? = { null }) {
    private val pending = ArrayList<Pending>()
    private val downKeys = HashSet<String>()
    private val rawDown = HashSet<String>()
    private val pressedKeys = HashSet<String>()
    private val releasedKeys = HashSet<String>()
    private val pointers = HashMap<Int, PointerSample>()
    private var wheelX = 0.0
    private var wheelY = 0.0
    private var opened = false
    private var maps = emptyList<InputMap>()
    private var active = 0
    private val actionWas = HashMap<String, Boolean>()
    private val actionPressed = HashSet<String>()
    private val actionReleased = HashSet<String>()
    private val pendingControlPress = HashSet<String>()
    private val lock = Any()
    private var padConnected = false
    private var padName = ""
    private val padLevel = HashMap<String, Boolean>()
    private val padRaw = HashMap<String, Double>()
    private val padAxes = HashMap<String, Double>()
    private var sensorReader: (() -> SensorSample?)? = null

    fun prepareFrame() {
        synchronized(lock) { opened = false }
    }

    fun beginFrame() {
        synchronized(lock) {
            if (opened) return
            opened = true
            pressedKeys.clear()
            releasedKeys.clear()
            wheelX = 0.0
            wheelY = 0.0
            for (event in pending) apply(event)
            pending.clear()
            applyPad()
            noteEdges()
        }
    }

    fun gamepad(): Scriptable {
        val sample = synchronized(lock) {
            refreshPad()
            padConnected to padName
        }
        return jsObject("connected" to sample.first, "name" to sample.second)
    }

    internal fun attachSensor(reader: (() -> SensorSample?)?) {
        synchronized(lock) { sensorReader = reader }
    }

    fun notePadButton(code: String, isDown: Boolean) {
        if (code.isEmpty()) return
        synchronized(lock) { padLevel[code] = isDown }
    }

    fun notePadMotion(event: MotionEvent) {
        synchronized(lock) {
            padConnected = true
            padName = event.device?.name ?: ""
            padRaw["PadLeftX"] = event.getAxisValue(MotionEvent.AXIS_X).toDouble()
            padRaw["PadLeftY"] = -event.getAxisValue(MotionEvent.AXIS_Y).toDouble()
            padRaw["PadRightX"] = event.getAxisValue(MotionEvent.AXIS_Z).toDouble()
            padRaw["PadRightY"] = -event.getAxisValue(MotionEvent.AXIS_RZ).toDouble()
            padRaw["PadLeftTrigger"] = triggerAxis(event, MotionEvent.AXIS_LTRIGGER, MotionEvent.AXIS_BRAKE)
            padRaw["PadRightTrigger"] = triggerAxis(event, MotionEvent.AXIS_RTRIGGER, MotionEvent.AXIS_GAS)
            val device = event.device
            if (device != null && device.getMotionRange(MotionEvent.AXIS_HAT_X) != null) {
                val hatX = event.getAxisValue(MotionEvent.AXIS_HAT_X).toDouble()
                val hatY = event.getAxisValue(MotionEvent.AXIS_HAT_Y).toDouble()
                padLevel["PadLeft"] = hatX < -0.5
                padLevel["PadRight"] = hatX > 0.5
                padLevel["PadUp"] = hatY < -0.5
                padLevel["PadDown"] = hatY > 0.5
            }
        }
    }

    fun noteKey(code: String, isDown: Boolean, visible: Boolean) {
        if (code.isEmpty()) return
        synchronized(lock) { pending.add(Pending.Key(code, isDown, visible)) }
    }

    internal fun noteControlPress(name: String) {
        if (name.isNotEmpty()) synchronized(lock) { pendingControlPress.add(name) }
    }

    fun notePointer(index: Int, x: Double, y: Double, isDown: Boolean) {
        if (index < 0) return
        synchronized(lock) { pending.add(Pending.Pointer(index, x, y, isDown)) }
    }

    fun noteWheel(x: Double, y: Double) {
        synchronized(lock) { pending.add(Pending.Wheel(x, y)) }
    }

    fun down(code: Any?): Boolean {
        val name = jsString(code) ?: return false
        synchronized(lock) { return downKeys.contains(name) }
    }

    fun pressed(name: Any?): Boolean {
        val label = jsString(name) ?: return false
        synchronized(lock) {
            val map = maps.getOrNull(active)
            if (map != null && map.actions.any { it.name == label }) return actionPressed.contains(label)
            return pressedKeys.contains(label)
        }
    }

    fun released(name: Any?): Boolean {
        val label = jsString(name) ?: return false
        synchronized(lock) {
            val map = maps.getOrNull(active)
            if (map != null && map.actions.any { it.name == label }) return actionReleased.contains(label)
            return releasedKeys.contains(label)
        }
    }

    fun pointer(index: Any?): Scriptable {
        val slot = wholeIndex(index)
        val sample = synchronized(lock) { if (slot < 0) null else pointers[slot] }
        if (sample == null) return jsObject("x" to 0.0, "y" to 0.0, "down" to false)
        return jsObject("x" to sample.x, "y" to sample.y, "down" to sample.down)
    }

    fun wheel(): Scriptable {
        val sample = synchronized(lock) { wheelX to wheelY }
        return jsObject("x" to sample.first, "y" to sample.second)
    }

    fun action(name: Any?): Scriptable {
        val label = jsString(name) ?: ""
        val result = synchronized(lock) {
            val virtual = controlReading(label)
            val found = maps.getOrNull(active)?.actions?.find { it.name == label }
            if (virtual != null && virtual.active) {
                if (virtual.button) ButtonResult(if (virtual.value != 0.0) 1 else 0)
                else AxisResult(clampAxis(virtual.x), clampAxis(virtual.y))
            } else if (found != null && found.kind == BUTTON) {
                ButtonResult(buttonValue(found))
            } else if (found != null) {
                val (x, y) = axisValue(found)
                AxisResult(x, y)
            } else if (virtual != null && virtual.button) {
                ButtonResult(0)
            } else if (virtual != null) {
                AxisResult(0.0, 0.0)
            } else {
                throw IllegalArgumentException("Unknown action '$label'.")
            }
        }
        return when (result) {
            is ButtonResult -> jsObject("value" to result.value)
            is AxisResult -> jsObject("x" to result.x, "y" to result.y)
        }
    }

    fun map(name: Any?) {
        val label = jsString(name) ?: ""
        synchronized(lock) {
            val index = maps.indexOfFirst { it.name == label }
            if (index < 0) throw IllegalArgumentException("Unknown map '$label'.")
            active = index
            actionWas.clear()
        }
    }

    fun load(document: Any?) {
        val root = when (val parsed = jsonValue(document)) {
            is JSONObject -> parsed
            else -> throw IllegalArgumentException("input must be an object.")
        }
        val loaded = parseMaps(root)
        synchronized(lock) {
            maps = loaded
            active = 0
            actionWas.clear()
        }
    }

    private fun apply(event: Pending) {
        when (event) {
            is Pending.Key -> {
                if (event.down) {
                    rawDown.add(event.code)
                    if (event.visible && !downKeys.contains(event.code)) pressedKeys.add(event.code)
                    if (event.visible) downKeys.add(event.code)
                } else {
                    if (downKeys.contains(event.code)) releasedKeys.add(event.code)
                    downKeys.remove(event.code)
                    rawDown.remove(event.code)
                }
            }
            is Pending.Wheel -> {
                wheelX += event.x
                wheelY += event.y
            }
            is Pending.Pointer -> {
                pointers[event.index] = PointerSample(event.x, event.y, event.down)
            }
        }
    }

    private fun held(code: String, global: Boolean): Boolean {
        if (code.isEmpty()) return false
        return (if (global) rawDown else downKeys).contains(code)
    }

    private fun findAction(name: String): InputAction {
        val map = maps.getOrNull(active) ?: throw IllegalArgumentException("Unknown action '$name'.")
        return map.actions.find { it.name == name }
            ?: throw IllegalArgumentException("Unknown action '$name'.")
    }

    private fun buttonValue(action: InputAction): Int {
        var value = 0
        for (binding in action.bindings) {
            if (held(binding.code, binding.global)) value = 1
        }
        return value
    }

    private fun axisValue(action: InputAction): Pair<Double, Double> {
        var x = 0.0
        var y = 0.0
        for (binding in action.bindings) {
            x -= sideValue(binding.negativeX, -1, binding.global)
            x += sideValue(binding.positiveX, 1, binding.global)
            y -= sideValue(binding.negativeY, -1, binding.global)
            y += sideValue(binding.positiveY, 1, binding.global)
            val sample = sensorValue(binding)
            if (binding.sensorAxis == "y") y += sample
            else if (binding.sensor.isNotEmpty()) x += sample
        }
        return clampAxis(x) to clampAxis(y)
    }

    private fun sideValue(code: String, sign: Int, global: Boolean): Double {
        if (code.isEmpty()) return 0.0
        val axis = padAxes[code]
        if (axis != null) return if (sign < 0) max(0.0, -axis) else max(0.0, axis)
        return if (held(code, global)) 1.0 else 0.0
    }

    private fun sensorValue(binding: Binding): Double {
        if (binding.sensor != "accelerometer") return 0.0
        val reading = sensorReader?.invoke() ?: return 0.0
        if (!reading.available) return 0.0
        val raw = when (binding.sensorAxis) {
            "y" -> reading.y
            "z" -> reading.z
            else -> reading.x
        }
        if (!raw.isFinite()) return 0.0
        return clampAxis(raw / 9.81)
    }

    private fun applyPad() {
        refreshPad()
        padAxes.clear()
        if (padConnected) {
            for ((code, value) in padRaw) {
                padAxes[code] = if (code.endsWith("Trigger")) clampTrigger(value) else deadZone(value)
            }
        }
        for (code in PAD_BUTTONS) {
            val now = padConnected && padLevel[code] == true
            val was = downKeys.contains(code)
            if (now && !was) pressedKeys.add(code)
            if (!now && was) releasedKeys.add(code)
            if (now) {
                downKeys.add(code)
                rawDown.add(code)
            } else {
                downKeys.remove(code)
                rawDown.remove(code)
            }
        }
    }

    private fun refreshPad() {
        var found: InputDevice? = null
        for (id in InputDevice.getDeviceIds()) {
            val device = InputDevice.getDevice(id) ?: continue
            val sources = device.sources
            val joystick = (sources and InputDevice.SOURCE_JOYSTICK) != 0
            val gamepad = (sources and InputDevice.SOURCE_GAMEPAD) != 0
            if (joystick || gamepad) {
                found = device
                break
            }
        }
        if (found == null) {
            padConnected = false
            padName = ""
            padLevel.clear()
            padRaw.clear()
            return
        }
        padConnected = true
        if (padName.isEmpty()) padName = found.name ?: ""
    }

    private fun triggerAxis(event: MotionEvent, primary: Int, alternate: Int): Double {
        val device = event.device
        val axis = if (device?.getMotionRange(primary) != null) primary else alternate
        return event.getAxisValue(axis).toDouble()
    }

    private fun noteEdges() {
        actionPressed.clear()
        actionReleased.clear()
        val actions = maps.getOrNull(active)?.actions ?: emptyList()
        for (action in actions) {
            if (action.kind != BUTTON) continue
            val virtual = controlReading(action.name)
            val now = if (virtual != null && virtual.active && virtual.button) {
                virtual.value != 0.0
            } else {
                buttonValue(action) == 1
            }
            val was = actionWas[action.name] == true
            if (now && !was) actionPressed.add(action.name)
            if (!now && was) actionReleased.add(action.name)
            if (!now && !was && pendingControlPress.contains(action.name)) {
                actionPressed.add(action.name)
                actionReleased.add(action.name)
            }
            actionWas[action.name] = now
        }
        pendingControlPress.clear()
    }

    private fun parseMaps(document: JSONObject): List<InputMap> {
        val mapsValue = document.opt("maps")
        if (mapsValue !is JSONArray || mapsValue.length() == 0) {
            throw IllegalArgumentException("input maps must be an array.")
        }
        val loaded = ArrayList<InputMap>()
        val seenMaps = HashSet<String>()
        for (index in 0 until mapsValue.length()) {
            val map = jsonObject(mapsValue.opt(index), "an input map must be an object.")
            val name = map.opt("name")
            if (name !is String || name.isEmpty()) throw IllegalArgumentException("an input map needs a name.")
            if (!seenMaps.add(name)) throw IllegalArgumentException("input map '$name' is listed twice.")
            val actionsValue = map.opt("actions")
            if (actionsValue !is JSONArray) throw IllegalArgumentException("input actions must be an array.")
            val actions = ArrayList<InputAction>()
            val seenActions = HashSet<String>()
            for (actionIndex in 0 until actionsValue.length()) {
                actions.add(parseAction(actionsValue.opt(actionIndex), seenActions))
            }
            loaded.add(InputMap(name, actions))
        }
        return loaded
    }

    private fun parseAction(value: Any?, seen: HashSet<String>): InputAction {
        val action = jsonObject(value, "an input action must be an object.")
        val name = action.opt("name")
        if (name !is String || name.isEmpty()) throw IllegalArgumentException("an input action needs a name.")
        if (!seen.add(name)) throw IllegalArgumentException("action '$name' is listed twice.")
        val kindValue = action.opt("kind")
        if (kindValue != BUTTON && kindValue != AXIS2) {
            throw IllegalArgumentException("an action kind must be button or axis2.")
        }
        val kind = kindValue as String
        val bindingsValue = action.opt("bindings")
        if (bindingsValue !is JSONArray || bindingsValue.length() == 0) {
            throw IllegalArgumentException("an action needs bindings.")
        }
        val bindings = ArrayList<Binding>(bindingsValue.length())
        for (index in 0 until bindingsValue.length()) {
            bindings.add(copyBinding(bindingsValue.opt(index), kind))
        }
        return InputAction(name, kind, bindings)
    }

    private fun copyBinding(value: Any?, kind: String): Binding {
        val binding = jsonObject(value, "a binding must be an object.")
        val global = binding.opt("global") == true
        if (kind == BUTTON) {
            val code = binding.opt("code")
            if (code !is String || code.isEmpty()) {
                throw IllegalArgumentException("a button binding needs a code.")
            }
            return Binding(global, code, "", "", "", "")
        }
        var sensor = ""
        var sensorAxis = ""
        if (binding.has("sensor") || binding.has("axis")) {
            if (binding.opt("sensor") != "accelerometer") {
                throw IllegalArgumentException("a sensor binding must be accelerometer.")
            }
            val axis = binding.opt("axis") as? String
            if (axis != "x" && axis != "y" && axis != "z") {
                throw IllegalArgumentException("a sensor axis must be x, y, or z.")
            }
            sensor = "accelerometer"
            sensorAxis = axis
        }
        return Binding(
            global,
            "",
            axisField(binding, "negativeX"),
            axisField(binding, "positiveX"),
            axisField(binding, "negativeY"),
            axisField(binding, "positiveY"),
            sensor,
            sensorAxis,
        )
    }

    private fun axisField(binding: JSONObject, name: String): String {
        if (!binding.has(name)) return ""
        val value = binding.opt(name)
        if (value !is String) throw IllegalArgumentException("$name must be a string.")
        return value
    }

    private fun jsonObject(value: Any?, message: String): JSONObject {
        if (value is JSONObject) return value
        throw IllegalArgumentException(message)
    }

    private fun jsonValue(value: Any?): Any? {
        if (value == null || value is Undefined || value === Scriptable.NOT_FOUND || value === JSONObject.NULL) {
            return null
        }
        if (value is JSONObject || value is JSONArray || value is Boolean || value is String || value is Number) {
            return value
        }
        val text = jsString(value)
        if (text != null) {
            val typeName = value.javaClass.name
            if (value is CharSequence ||
                typeName == "org.mozilla.javascript.NativeString" ||
                typeName == "org.mozilla.javascript.ConsString"
            ) {
                return text
            }
        }
        if (value is NativeArray) {
            val array = JSONArray()
            val length = value.length.toInt()
            for (index in 0 until length) array.put(jsonValue(value.get(index, value)) ?: JSONObject.NULL)
            return array
        }
        if (value is Scriptable) {
            val obj = JSONObject()
            for (id in value.ids) {
                val key = id as? String ?: continue
                val prop = value.get(key, value)
                if (prop === Scriptable.NOT_FOUND || prop is Undefined) continue
                obj.put(key, jsonValue(prop) ?: JSONObject.NULL)
            }
            return obj
        }
        return value
    }

    private fun wholeIndex(value: Any?): Int {
        val number = value as? Number ?: return -1
        val slot = number.toDouble()
        if (!slot.isFinite() || slot % 1.0 != 0.0 || slot < 0.0 || slot > Int.MAX_VALUE) return -1
        return slot.toInt()
    }

    private fun jsObject(vararg pairs: Pair<String, Any>): Scriptable {
        val result = org.mozilla.javascript.NativeObject()
        for ((key, item) in pairs) ScriptableObject.putProperty(result, key, item)
        return result
    }

    private sealed class Pending {
        class Key(val code: String, val down: Boolean, val visible: Boolean) : Pending()
        class Pointer(val index: Int, val x: Double, val y: Double, val down: Boolean) : Pending()
        class Wheel(val x: Double, val y: Double) : Pending()
    }
    private class PointerSample(val x: Double, val y: Double, val down: Boolean)
    private class InputMap(val name: String, val actions: List<InputAction>)
    private class InputAction(val name: String, val kind: String, val bindings: List<Binding>)
    private class Binding(
        val global: Boolean,
        val code: String,
        val negativeX: String,
        val positiveX: String,
        val negativeY: String,
        val positiveY: String,
        val sensor: String = "",
        val sensorAxis: String = "",
    )
    private sealed class ActionResult
    private class ButtonResult(val value: Int) : ActionResult()
    private class AxisResult(val x: Double, val y: Double) : ActionResult()

    companion object {
        private const val BUTTON = "button"
        private const val AXIS2 = "axis2"

        private val PAD_BUTTONS = arrayOf(
            "PadA", "PadB", "PadX", "PadY", "PadLeft", "PadRight", "PadUp", "PadDown",
            "PadStart", "PadBack", "PadLeftShoulder", "PadRightShoulder",
        )

        private fun clampAxis(value: Double): Double {
            if (value > 1.0) return 1.0
            if (value < -1.0) return -1.0
            return value
        }

        private fun deadZone(value: Double): Double {
            if (!value.isFinite()) return 0.0
            val clamped = clampAxis(value)
            if (abs(clamped) < 0.15) return 0.0
            return clamped
        }

        private fun clampTrigger(value: Double): Double {
            if (!value.isFinite()) return 0.0
            if (value < 0.0) return 0.0
            if (value > 1.0) return 1.0
            return value
        }
    }
}

internal class SensorSample(val x: Double, val y: Double, val z: Double, val available: Boolean)
