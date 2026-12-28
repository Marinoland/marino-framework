package android.view

class InputDevice {
    val sources: Int = 0
    val name: String = ""
    fun getMotionRange(axis: Int): Any? = null

    companion object {
        const val SOURCE_JOYSTICK = 1
        const val SOURCE_GAMEPAD = 2
        @JvmStatic fun getDeviceIds(): IntArray = intArrayOf()
        @JvmStatic fun getDevice(id: Int): InputDevice? = null
    }
}
