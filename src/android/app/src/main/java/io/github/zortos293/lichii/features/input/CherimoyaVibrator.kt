// SPDX-License-Identifier: GPL-2.0-or-later

package io.github.zortos293.lichii.features.input

import android.content.Context
import android.os.Build
import android.os.CombinedVibration
import android.os.VibrationEffect
import android.os.Vibrator
import android.os.VibratorManager
import android.view.InputDevice
import androidx.annotation.Keep
import androidx.annotation.RequiresApi
import io.github.zortos293.lichii.CherimoyaApplication

@Keep
@Suppress("DEPRECATION")
interface CherimoyaVibrator {
    fun supportsVibration(): Boolean

    fun vibrate(intensity: Float)

    companion object {
        fun getControllerVibrator(device: InputDevice): CherimoyaVibrator =
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                CherimoyaVibratorManager(device.vibratorManager)
            } else {
                CherimoyaVibratorManagerCompat(device.vibrator)
            }

        fun getSystemVibrator(): CherimoyaVibrator =
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                val vibratorManager = CherimoyaApplication.appContext
                    .getSystemService(Context.VIBRATOR_MANAGER_SERVICE) as VibratorManager
                CherimoyaVibratorManager(vibratorManager)
            } else {
                val vibrator = CherimoyaApplication.appContext
                    .getSystemService(Context.VIBRATOR_SERVICE) as Vibrator
                CherimoyaVibratorManagerCompat(vibrator)
            }

        fun getVibrationEffect(intensity: Float): VibrationEffect? {
            if (intensity > 0f) {
                return VibrationEffect.createOneShot(
                    50,
                    (255.0 * intensity).toInt().coerceIn(1, 255)
                )
            }
            return null
        }
    }
}

@RequiresApi(Build.VERSION_CODES.S)
class CherimoyaVibratorManager(private val vibratorManager: VibratorManager) : CherimoyaVibrator {
    override fun supportsVibration(): Boolean {
        return vibratorManager.vibratorIds.isNotEmpty()
    }

    override fun vibrate(intensity: Float) {
        val vibration = CherimoyaVibrator.getVibrationEffect(intensity) ?: return
        vibratorManager.vibrate(CombinedVibration.createParallel(vibration))
    }
}

class CherimoyaVibratorManagerCompat(private val vibrator: Vibrator) : CherimoyaVibrator {
    override fun supportsVibration(): Boolean {
        return vibrator.hasVibrator()
    }

    override fun vibrate(intensity: Float) {
        val vibration = CherimoyaVibrator.getVibrationEffect(intensity) ?: return
        vibrator.vibrate(vibration)
    }
}
