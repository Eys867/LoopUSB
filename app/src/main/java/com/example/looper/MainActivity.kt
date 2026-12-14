package com.example.looper

import android.Manifest
import android.content.Context
import android.content.pm.PackageManager
import android.media.AudioDeviceCallback
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.Spinner
import android.widget.TextView
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat

class MainActivity : AppCompatActivity() {

    private lateinit var audioManager: AudioManager
    private lateinit var statusText: TextView
    private lateinit var timingText: TextView
    private lateinit var inputSpinner: Spinner
    private lateinit var outputSpinner: Spinner
    private lateinit var btnTap: Button
    private lateinit var btnStop: Button
    private lateinit var btnUndo: Button
    private lateinit var btnClear: Button

    private var inputDevices: List<AudioDeviceInfo> = emptyList()
    private var outputDevices: List<AudioDeviceInfo> = emptyList()

    private val uiHandler = Handler(Looper.getMainLooper())
    private val uiTicker = object : Runnable {
        override fun run() {
            updateUi()
            uiHandler.postDelayed(this, 50)
        }
    }

    private val permLauncher = registerForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { granted ->
        if (granted) startEngineWithSelection() else statusText.text = "Microphone/USB input permission denied"
    }

    private val deviceCallback = object : AudioDeviceCallback() {
        override fun onAudioDevicesAdded(addedDevices: Array<out AudioDeviceInfo>) { refreshDevices() }
        override fun onAudioDevicesRemoved(removedDevices: Array<out AudioDeviceInfo>) { refreshDevices() }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        audioManager = getSystemService(Context.AUDIO_SERVICE) as AudioManager

        statusText = findViewById(R.id.statusText)
        timingText = findViewById(R.id.timingText)
        inputSpinner = findViewById(R.id.inputSpinner)
        outputSpinner = findViewById(R.id.outputSpinner)
        btnTap = findViewById(R.id.btnTap)
        btnStop = findViewById(R.id.btnStop)
        btnUndo = findViewById(R.id.btnUndo)
        btnClear = findViewById(R.id.btnClear)

        NativeBridge.nativeCreate()

        btnTap.setOnClickListener { NativeBridge.nativeTap() }
        btnStop.setOnClickListener { NativeBridge.nativeStopLoop() }
        btnUndo.setOnClickListener { NativeBridge.nativeUndoRedo() }
        btnClear.setOnClickListener { NativeBridge.nativeClear() }

        findViewById<Button>(R.id.btnRestart).setOnClickListener {
            startEngineWithSelection()
        }

        refreshDevices()
    }

    override fun onResume() {
        super.onResume()
        audioManager.registerAudioDeviceCallback(deviceCallback, null)
        refreshDevices()
        ensurePermissionAndStart()
        uiHandler.post(uiTicker)
    }

    override fun onPause() {
        super.onPause()
        uiHandler.removeCallbacks(uiTicker)
        audioManager.unregisterAudioDeviceCallback(deviceCallback)
        // Keep engine running? For a looper it's safer to stop when leaving.
        NativeBridge.nativeStop()
    }

    private fun ensurePermissionAndStart() {
        val granted = ContextCompat.checkSelfPermission(this, Manifest.permission.RECORD_AUDIO) ==
            PackageManager.PERMISSION_GRANTED
        if (granted) startEngineWithSelection() else permLauncher.launch(Manifest.permission.RECORD_AUDIO)
    }

    private fun refreshDevices() {
        val devices = audioManager.getDevices(AudioManager.GET_DEVICES_ALL)
        inputDevices = devices.filter { it.isSource && isRelevantInput(it) }
        outputDevices = devices.filter { it.isSink && isRelevantOutput(it) }

        val inLabels = listOf("Auto (prefer USB)") + inputDevices.map { describeDevice(it) }
        val outLabels = listOf("Auto (prefer USB)") + outputDevices.map { describeDevice(it) }

        inputSpinner.adapter = ArrayAdapter(this, android.R.layout.simple_spinner_dropdown_item, inLabels)
        outputSpinner.adapter = ArrayAdapter(this, android.R.layout.simple_spinner_dropdown_item, outLabels)

        // Preselect USB if present.
        val usbInIndex = inputDevices.indexOfFirst { isUsb(it) }
        if (usbInIndex >= 0) inputSpinner.setSelection(usbInIndex + 1)
        val usbOutIndex = outputDevices.indexOfFirst { isUsb(it) }
        if (usbOutIndex >= 0) outputSpinner.setSelection(usbOutIndex + 1)
    }

    private fun startEngineWithSelection() {
        val inDev = selectedInputId()
        val outDev = selectedOutputId()
        val sampleRate = preferredSampleRate(outDev)
        val burst = 192
        val ok = NativeBridge.nativeStart(inDev, outDev, sampleRate, burst)
        statusText.text = if (ok) "Engine running" else "Failed to start audio engine"
        updateUi()
    }

    private fun selectedInputId(): Int {
        val pos = inputSpinner.selectedItemPosition
        return if (pos <= 0) {
            inputDevices.firstOrNull { isUsb(it) }?.id ?: 0
        } else {
            inputDevices.getOrNull(pos - 1)?.id ?: 0
        }
    }

    private fun selectedOutputId(): Int {
        val pos = outputSpinner.selectedItemPosition
        return if (pos <= 0) {
            outputDevices.firstOrNull { isUsb(it) }?.id ?: 0
        } else {
            outputDevices.getOrNull(pos - 1)?.id ?: 0
        }
    }

    private fun preferredSampleRate(outputDeviceId: Int): Int {
        // Try to honor device's native sample rate when possible.
        val dev = outputDevices.firstOrNull { it.id == outputDeviceId }
        val rates = dev?.sampleRates ?: intArrayOf()
        return when {
            rates.contains(48000) -> 48000
            rates.contains(44100) -> 44100
            rates.isNotEmpty() -> rates.maxOrNull() ?: 48000
            else -> 48000
        }
    }

    private fun updateUi() {
        val state = LoopState.from(NativeBridge.nativeGetState())
        val sr = NativeBridge.nativeGetSampleRate().coerceAtLeast(1)
        val lenFrames = NativeBridge.nativeGetLoopLengthFrames()
        val posFrames = NativeBridge.nativeGetPlayPosFrames()
        val lenSec = lenFrames.toDouble() / sr
        val posSec = posFrames.toDouble() / sr

        btnTap.text = when (state) {
            LoopState.EMPTY, LoopState.STOPPED -> if (lenFrames == 0L) "REC" else "PLAY"
            LoopState.RECORDING -> "PLAY (set loop)"
            LoopState.PLAYING -> "OVERDUB"
            LoopState.OVERDUBBING -> "PLAY"
        }

        statusText.text = "State: ${state.name} | sr=$sr | in=${selectedDeviceLabel(inputSpinner, inputDevices)} | out=${selectedDeviceLabel(outputSpinner, outputDevices)}"
        timingText.text = if (lenFrames > 0) {
            "Loop: ${"%.2f".format(lenSec)} s  Pos: ${"%.2f".format(posSec)} s"
        } else {
            "Loop: not set (first REC defines length)"
        }
        btnUndo.text = if (NativeBridge.nativeHasUndo()) "UNDO" else "REDO/UNDO"
    }

    private fun selectedDeviceLabel(spinner: Spinner, list: List<AudioDeviceInfo>): String {
        val pos = spinner.selectedItemPosition
        return if (pos <= 0) "auto" else describeDevice(list[pos - 1])
    }

    private fun isUsb(dev: AudioDeviceInfo): Boolean {
        return when (dev.type) {
            AudioDeviceInfo.TYPE_USB_DEVICE,
            AudioDeviceInfo.TYPE_USB_HEADSET,
            AudioDeviceInfo.TYPE_USB_ACCESSORY -> true
            else -> false
        }
    }

    private fun isRelevantInput(dev: AudioDeviceInfo): Boolean = when (dev.type) {
        AudioDeviceInfo.TYPE_USB_DEVICE,
        AudioDeviceInfo.TYPE_USB_HEADSET,
        AudioDeviceInfo.TYPE_USB_ACCESSORY,
        AudioDeviceInfo.TYPE_BUILTIN_MIC,
        AudioDeviceInfo.TYPE_WIRED_HEADSET,
        AudioDeviceInfo.TYPE_BLUETOOTH_SCO,
        AudioDeviceInfo.TYPE_TELEPHONY -> true
        else -> false
    }

    private fun isRelevantOutput(dev: AudioDeviceInfo): Boolean = when (dev.type) {
        AudioDeviceInfo.TYPE_USB_DEVICE,
        AudioDeviceInfo.TYPE_USB_HEADSET,
        AudioDeviceInfo.TYPE_USB_ACCESSORY,
        AudioDeviceInfo.TYPE_BUILTIN_SPEAKER,
        AudioDeviceInfo.TYPE_WIRED_HEADPHONES,
        AudioDeviceInfo.TYPE_WIRED_HEADSET,
        AudioDeviceInfo.TYPE_BLUETOOTH_A2DP,
        AudioDeviceInfo.TYPE_BLUETOOTH_SCO -> true
        else -> false
    }

    private fun describeDevice(dev: AudioDeviceInfo): String {
        val type = when (dev.type) {
            AudioDeviceInfo.TYPE_USB_DEVICE -> "USB"
            AudioDeviceInfo.TYPE_USB_HEADSET -> "USB headset"
            AudioDeviceInfo.TYPE_USB_ACCESSORY -> "USB acc"
            AudioDeviceInfo.TYPE_BUILTIN_MIC -> "Mic"
            AudioDeviceInfo.TYPE_BUILTIN_SPEAKER -> "Speaker"
            AudioDeviceInfo.TYPE_WIRED_HEADPHONES -> "Wired"
            AudioDeviceInfo.TYPE_WIRED_HEADSET -> "Wired headset"
            AudioDeviceInfo.TYPE_BLUETOOTH_A2DP -> "BT A2DP"
            AudioDeviceInfo.TYPE_BLUETOOTH_SCO -> "BT SCO"
            else -> "Type ${dev.type}"
        }
        val name = dev.productName?.toString()?.ifBlank { "" } ?: ""
        return "$type #${dev.id} $name".trim()
    }
}
