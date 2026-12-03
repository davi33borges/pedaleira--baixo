package com.rarodoce.sonarbass

import android.content.Context
import android.media.AudioDeviceCallback
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.os.Handler
import android.os.Looper

data class AudioDev(val id: Int, val name: String, val type: Int, val channels: Int, val isInput: Boolean) {
    val key get() = "$type:$name"
    val isUsb get() = type in USB
    val typeLabel get() = when (type) {
        AudioDeviceInfo.TYPE_USB_DEVICE, AudioDeviceInfo.TYPE_USB_ACCESSORY -> "Placa USB"
        AudioDeviceInfo.TYPE_USB_HEADSET -> "Placa/fone USB"
        AudioDeviceInfo.TYPE_BUILTIN_MIC -> "Microfone do aparelho"
        AudioDeviceInfo.TYPE_BUILTIN_SPEAKER -> "Alto-falante do aparelho"
        AudioDeviceInfo.TYPE_WIRED_HEADSET -> "Fone com microfone (P2)"
        AudioDeviceInfo.TYPE_WIRED_HEADPHONES -> "Fone (P2)"
        AudioDeviceInfo.TYPE_BLUETOOTH_A2DP, AudioDeviceInfo.TYPE_BLUETOOTH_SCO -> "Bluetooth (atraso alto)"
        else -> "Áudio"
    }
    companion object {
        val USB = setOf(AudioDeviceInfo.TYPE_USB_DEVICE, AudioDeviceInfo.TYPE_USB_HEADSET, AudioDeviceInfo.TYPE_USB_ACCESSORY)
        private val OUT_OK = USB + setOf(AudioDeviceInfo.TYPE_BUILTIN_SPEAKER, AudioDeviceInfo.TYPE_WIRED_HEADPHONES,
            AudioDeviceInfo.TYPE_WIRED_HEADSET, AudioDeviceInfo.TYPE_BLUETOOTH_A2DP)
        private val IN_OK = USB + setOf(AudioDeviceInfo.TYPE_BUILTIN_MIC, AudioDeviceInfo.TYPE_WIRED_HEADSET)
        fun from(d: AudioDeviceInfo, input: Boolean): AudioDev? {
            if (d.type !in (if (input) IN_OK else OUT_OK)) return null
            return AudioDev(d.id, d.productName?.toString()?.ifBlank { null } ?: "Áudio", d.type,
                d.channelCounts.maxOrNull() ?: 2, input)
        }
    }
}

/** Lista entradas e saídas de áudio e avisa quando uma placa é plugada ou removida. */
class AudioDevices(context: Context, private val onChange: () -> Unit) {
    private val am = context.getSystemService(Context.AUDIO_SERVICE) as AudioManager
    private val cb = object : AudioDeviceCallback() {
        override fun onAudioDevicesAdded(a: Array<out AudioDeviceInfo>) = onChange()
        override fun onAudioDevicesRemoved(r: Array<out AudioDeviceInfo>) = onChange()
    }
    fun inputs() = am.getDevices(AudioManager.GET_DEVICES_INPUTS).mapNotNull { AudioDev.from(it, true) }
        .distinctBy { it.key }.sortedByDescending { it.isUsb }
    fun outputs() = am.getDevices(AudioManager.GET_DEVICES_OUTPUTS).mapNotNull { AudioDev.from(it, false) }
        .distinctBy { it.key }.sortedByDescending { it.isUsb }
    /** Nome de um aparelho pelo id (o que o Android abriu de verdade). */
    fun nameOf(id: Int, input: Boolean): String? = am.getDevices(if (input) AudioManager.GET_DEVICES_INPUTS else AudioManager.GET_DEVICES_OUTPUTS)
        .firstOrNull { it.id == id }?.let { d -> (AudioDev.from(d, input)?.let { "${it.name} (${it.typeLabel})" }) ?: (d.productName?.toString() ?: "Áudio") }
    fun start() = am.registerAudioDeviceCallback(cb, Handler(Looper.getMainLooper()))
    fun stop() = am.unregisterAudioDeviceCallback(cb)
}
