package android.view

class MotionEvent {
    val device: InputDevice? = null
    fun getAxisValue(axis: Int): Float = 0f

    companion object {
        const val AXIS_X = 0
        const val AXIS_Y = 1
        const val AXIS_Z = 2
        const val AXIS_RZ = 3
        const val AXIS_LTRIGGER = 4
        const val AXIS_BRAKE = 5
        const val AXIS_RTRIGGER = 6
        const val AXIS_GAS = 7
        const val AXIS_HAT_X = 8
        const val AXIS_HAT_Y = 9
    }
}
