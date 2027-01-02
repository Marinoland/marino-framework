package com.marinoland.framework

import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.os.Build
import android.view.Surface
import org.mozilla.javascript.Context
import org.mozilla.javascript.Scriptable
import org.mozilla.javascript.ScriptableObject

class AccelerometerApi(private val activity: MainActivity) : SensorEventListener, AccelerometerSession {
    private val sensorManager = activity.getSystemService(SensorManager::class.java)
    private val sensor = sensorManager?.getDefaultSensor(Sensor.TYPE_ACCELEROMETER)
    private val samples = Any()
    private lateinit var scope: Scriptable
    private var listening = false
    private var closed = false
    private var hasSample = false
    private var x = 0.0
    private var y = 0.0
    private var z = 0.0

    fun attach(scope: Scriptable) {
        this.scope = scope
    }

    override fun start() {
        if (closed || listening) return
        val manager = sensorManager ?: return
        val hardware = sensor ?: return
        listening = try {
            manager.registerListener(this, hardware, SensorManager.SENSOR_DELAY_GAME)
        } catch (_: RuntimeException) {
            false
        }
    }

    override fun stop() {
        if (!listening) return
        sensorManager?.unregisterListener(this)
        listening = false
    }

    override fun close() {
        stop()
        closed = true
    }

    internal fun sample(): SensorSample {
        synchronized(samples) {
            return SensorSample(x, y, z, hasSample)
        }
    }

    fun reading(): Scriptable {
        val context = Context.getCurrentContext()
            ?: throw IllegalStateException("reading must be called from JavaScript.")
        val sampleX: Double
        val sampleY: Double
        val sampleZ: Double
        val available: Boolean
        synchronized(samples) {
            sampleX = x
            sampleY = y
            sampleZ = z
            available = hasSample
        }
        val reading = context.newObject(scope)
        ScriptableObject.putProperty(reading, "x", sampleX)
        ScriptableObject.putProperty(reading, "y", sampleY)
        ScriptableObject.putProperty(reading, "z", sampleZ)
        ScriptableObject.putProperty(reading, "available", available)
        return reading
    }

    override fun onSensorChanged(event: SensorEvent) {
        if (event.sensor.type != Sensor.TYPE_ACCELEROMETER || event.values.size < 3) return
        val deviceX = event.values[0].toDouble()
        val deviceY = event.values[1].toDouble()
        val deviceZ = event.values[2].toDouble()
        if (!deviceX.isFinite() || !deviceY.isFinite() || !deviceZ.isFinite()) return
        // Device axes stay in the natural orientation. Screen axes are +x right,
        // +y toward the top, and +z out of the screen. Z is unchanged by these turns.
        val screenX: Double
        val screenY: Double
        when (screenRotation()) {
            Surface.ROTATION_90 -> {
                screenX = -deviceY
                screenY = deviceX
            }
            Surface.ROTATION_180 -> {
                screenX = -deviceX
                screenY = -deviceY
            }
            Surface.ROTATION_270 -> {
                screenX = deviceY
                screenY = -deviceX
            }
            else -> {
                screenX = deviceX
                screenY = deviceY
            }
        }
        synchronized(samples) {
            x = screenX
            y = screenY
            z = deviceZ
            hasSample = true
        }
    }

    override fun onAccuracyChanged(sensor: Sensor?, accuracy: Int) = Unit

    private fun screenRotation(): Int {
        val display = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            activity.display
        } else {
            @Suppress("DEPRECATION")
            activity.windowManager.defaultDisplay
        }
        return display?.rotation ?: Surface.ROTATION_0
    }
}
