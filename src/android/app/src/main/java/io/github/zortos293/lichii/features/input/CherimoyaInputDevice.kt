// SPDX-License-Identifier: GPL-2.0-or-later

package io.github.zortos293.lichii.features.input

import android.view.InputDevice
import androidx.annotation.Keep
import io.github.zortos293.lichii.CherimoyaApplication
import io.github.zortos293.lichii.R
import io.github.zortos293.lichii.utils.InputHandler.getGUID

@Keep
interface CherimoyaInputDevice {
    fun getName(): String

    fun getGUID(): String

    fun getPort(): Int

    fun getSupportsVibration(): Boolean

    fun vibrate(intensity: Float)

    fun getAxes(): Array<Int> = arrayOf()
    fun hasKeys(keys: IntArray): BooleanArray = BooleanArray(0)
}

class CherimoyaPhysicalDevice(
    private val device: InputDevice,
    private val port: Int,
    useSystemVibrator: Boolean
) : CherimoyaInputDevice {
    private val vibrator = if (useSystemVibrator) {
        CherimoyaVibrator.getSystemVibrator()
    } else {
        CherimoyaVibrator.getControllerVibrator(device)
    }

    override fun getName(): String {
        return device.name
    }

    override fun getGUID(): String {
        return device.getGUID()
    }

    override fun getPort(): Int {
        return port
    }

    override fun getSupportsVibration(): Boolean {
        return vibrator.supportsVibration()
    }

    override fun vibrate(intensity: Float) {
        vibrator.vibrate(intensity)
    }

    override fun getAxes(): Array<Int> = device.motionRanges.map { it.axis }.toTypedArray()
    override fun hasKeys(keys: IntArray): BooleanArray = device.hasKeys(*keys)
}

class CherimoyaInputOverlayDevice(
    private val vibration: Boolean,
    private val port: Int
) : CherimoyaInputDevice {
    private val vibrator = CherimoyaVibrator.getSystemVibrator()

    override fun getName(): String {
        return CherimoyaApplication.appContext.getString(R.string.input_overlay)
    }

    override fun getGUID(): String {
        return "00000000000000000000000000000000"
    }

    override fun getPort(): Int {
        return port
    }

    override fun getSupportsVibration(): Boolean {
        if (vibration) {
            return vibrator.supportsVibration()
        }
        return false
    }

    override fun vibrate(intensity: Float) {
        if (vibration) {
            vibrator.vibrate(intensity)
        }
    }
}
