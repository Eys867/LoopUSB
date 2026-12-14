package com.example.looper

import android.Manifest
import android.content.Context
import android.content.Intent
import android.content.SharedPreferences
import android.content.pm.PackageManager
import android.media.AudioDeviceCallback
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.view.KeyEvent
import android.support.v4.media.session.MediaSessionCompat
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.SeekBar
import android.widget.Spinner
import android.widget.TextView
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat
import androidx.core.content.IntentCompat

class MainActivity : AppCompatActivity() {

    private lateinit var prefs: SharedPreferences
    private lateinit var mediaSession: MediaSessionCompat

    private lateinit var audioManager: AudioManager
    private lateinit var statusText: TextView
    private lateinit var timingText: TextView
    private lateinit var inputSpinner: Spinner
    private lateinit var outputSpinner: Spinner
    private lateinit var btnRestart: Button
    private lateinit var btnTap: Button
    private lateinit var btnStop: Button
    private lateinit var btnUndo: Button
    private lateinit var btnClear: Button
    private lateinit var inputGainSeek: SeekBar
    private lateinit var inputGainValue: TextView
    private lateinit var outputVolumeSeek: SeekBar
    private lateinit var outputVolumeValue: TextView
    private lateinit var btnBt: Button
    private lateinit var btStatusText: TextView

    private var inputDevices: List<AudioDeviceInfo> = emptyList()
    private var outputDevices: List<AudioDeviceInfo> = emptyList()
    private var btPedalEnabled = false
    private var lastPedalMs = 0L

    private val uiHandler = Handler(Looper.getMainLooper())
    private val uiTicker = object : Runnable {
        override fun run() {
            updateUi()
            uiHandler.postDelayed(this, 50)
        }
    }

    private val pedalKeys = setOf(
        KeyEvent.KEYCODE_HEADSETHOOK,
        KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE,
        KeyEvent.KEYCODE_MEDIA_NEXT,
        KeyEvent.KEYCODE_MEDIA_PREVIOUS,
        KeyEvent.KEYCODE_BUTTON_A,
        KeyEvent.KEYCODE_BUTTON_1,
        KeyEvent.KEYCODE_CAMERA,
        KeyEvent.KEYCODE_ENTER,
        KeyEvent.KEYCODE_SPACE,
        KeyEvent.KEYCODE_F1
    )

    private val permLauncher = registerForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { granted ->
        if (granted) startEngineWithSelection() else statusText.text = "MIC PERMISSION DENIED"
    }

    private val deviceCallback = object : AudioDeviceCallback() {
        override fun onAudioDevicesAdded(addedDevices: Array<out AudioDeviceInfo>) { refreshDevices() }
        override fun onAudioDevicesRemoved(removedDevices: Array<out AudioDeviceInfo>) { refreshDevices() }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        prefs = getSharedPreferences("looper_v2", MODE_PRIVATE)
        audioManager = getSystemService(Context.AUDIO_SERVICE) as AudioManager

        statusText = findViewById(R.id.statusText)
        timingText = findViewById(R.id.timingText)
        inputSpinner = findViewById(R.id.inputSpinner)
        outputSpinner = findViewById(R.id.outputSpinner)
        btnRestart = findViewById(R.id.btnRestart)
        btnTap = findViewById(R.id.btnTap)
        btnStop = findViewById(R.id.btnStop)
        btnUndo = findViewById(R.id.btnUndo)
        btnClear = findViewById(R.id.btnClear)
        inputGainSeek = findViewById(R.id.inputGainSeek)
        inputGainValue = findViewById(R.id.inputGainValue)
        outputVolumeSeek = findViewById(R.id.outputVolumeSeek)
        outputVolumeValue = findViewById(R.id.outputVolumeValue)
        btnBt = findViewById(R.id.btnBt)
        btStatusText = findViewById(R.id.btStatusText)

        NativeBridge.nativeCreate()

        val inputGain = prefs.getFloat(PREF_INPUT_GAIN, 1f)
        val outputVolume = prefs.getFloat(PREF_OUTPUT_VOLUME, 1f)
        btPedalEnabled = prefs.getBoolean(PREF_BT_PEDAL, false)

        inputGainSeek.progress = (inputGain * 100f).toInt().coerceIn(0, 200)
        outputVolumeSeek.progress = (outputVolume * 100f).toInt().coerceIn(0, 200)
        inputGainValue.text = "${inputGainSeek.progress}%"
        outputVolumeValue.text = "${outputVolumeSeek.progress}%"
        NativeBridge.nativeSetInputGain(inputGain)
        NativeBridge.nativeSetOutputVolume(outputVolume)

        mediaSession = MediaSessionCompat(this, "UsbLooperV2").apply {
            setFlags(MediaSessionCompat.FLAG_HANDLES_MEDIA_BUTTONS or
                MediaSessionCompat.FLAG_HANDLES_TRANSPORT_CONTROLS)
            setCallback(object : MediaSessionCompat.Callback() {
                override fun onMediaButtonEvent(mediaButtonEvent: Intent): Boolean {
                    val key = IntentCompat.getParcelableExtra(
                        mediaButtonEvent,
                        Intent.EXTRA_KEY_EVENT,
                        KeyEvent::class.java
                    )
                    return if (key != null && handlePedalKey(key.keyCode, "MEDIA")) {
                        true
                    } else {
                        super.onMediaButtonEvent(mediaButtonEvent)
                    }
                }
            })
        }

        setupControls()
        updateBtUi()
        refreshDevices()

        btnTap.setOnClickListener { NativeBridge.nativeTap() }
        btnStop.setOnClickListener { NativeBridge.nativeStopLoop() }
        btnUndo.setOnClickListener { NativeBridge.nativeUndoRedo() }
        btnClear.setOnClickListener { NativeBridge.nativeClear() }
        btnRestart.setOnClickListener { startEngineWithSelection() }
    }

    private fun setupControls() {
        inputGainSeek.setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(seekBar: SeekBar?, progress: Int, fromUser: Boolean) {
                val gain = progress / 100f
                inputGainValue.text = "$progress%"
                NativeBridge.nativeSetInputGain(gain)
                if (fromUser) prefs.edit().putFloat(PREF_INPUT_GAIN, gain).apply()
            }
            override fun onStartTrackingTouch(seekBar: SeekBar?) = Unit
            override fun onStopTrackingTouch(seekBar: SeekBar?) = Unit
        })

        outputVolumeSeek.setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(seekBar: SeekBar?, progress: Int, fromUser: Boolean) {
                val volume = progress / 100f
                outputVolumeValue.text = "$progress%"
                NativeBridge.nativeSetOutputVolume(volume)
                if (fromUser) prefs.edit().putFloat(PREF_OUTPUT_VOLUME, volume).apply()
            }
            override fun onStartTrackingTouch(seekBar: SeekBar?) = Unit
            override fun onStopTrackingTouch(seekBar: SeekBar?) = Unit
        })

        btnBt.setOnClickListener {
            btPedalEnabled = !btPedalEnabled
            mediaSession.setActive(btPedalEnabled)
            prefs.edit().putBoolean(PREF_BT_PEDAL, btPedalEnabled).apply()
            updateBtUi()
        }
    }

    private fun updateBtUi() {
        btnBt.text = if (btPedalEnabled) "BT PEDAL // ARMED" else "BT PEDAL // OFF"
        btnBt.setBackgroundResource(
            if (btPedalEnabled) R.drawable.dc_button else R.drawable.dc_button_secondary
        )
        btnBt.setTextColor(
            ContextCompat.getColor(
                this,
                if (btPedalEnabled) R.color.dc_void else R.color.dc_steel
            )
        )
        btStatusText.text = if (btPedalEnabled) {
            "ARMED // waiting for HID or media key"
        } else {
            "Disabled"
        }
        btStatusText.setTextColor(
            ContextCompat.getColor(
                this,
                if (btPedalEnabled) R.color.dc_blood_bright else R.color.dc_dim
            )
        )
    }

    private fun handlePedalKey(keyCode: Int, source: String): Boolean {
        if (!btPedalEnabled || keyCode !in pedalKeys) return false
        val now = SystemClock.elapsedRealtime()
        if (now - lastPedalMs < 160) return true
        lastPedalMs = now
        NativeBridge.nativeTap()
        btStatusText.text = "$source TRIGGER // ${KeyEvent.keyCodeToString(keyCode)}"
        updateUi()
        return true
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent?): Boolean {
        if (handlePedalKey(keyCode, "KEY")) return true
        return super.onKeyDown(keyCode, event)
    }

    override fun onResume() {
        super.onResume()
        audioManager.registerAudioDeviceCallback(deviceCallback, null)
        refreshDevices()
        ensurePermissionAndStart()
        mediaSession.setActive(btPedalEnabled)
        uiHandler.post(uiTicker)
    }

    override fun onPause() {
        super.onPause()
        uiHandler.removeCallbacks(uiTicker)
        audioManager.unregisterAudioDeviceCallback(deviceCallback)
        mediaSession.setActive(false)
        NativeBridge.nativeStop()
    }

    override fun onDestroy() {
        mediaSession.release()
        super.onDestroy()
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
        statusText.text = if (ok) "ENGINE RUNNING" else "ENGINE START FAILED"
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
            LoopState.RECORDING -> "PLAY / SET LENGTH"
            LoopState.PLAYING -> "OVERDUB"
            LoopState.OVERDUBBING -> "PLAY"
        }

        statusText.text =
            "STATE ${state.name} | SR $sr | IN ${selectedDeviceLabel(inputSpinner, inputDevices)} | OUT ${selectedDeviceLabel(outputSpinner, outputDevices)}"
        timingText.text = if (lenFrames > 0) {
            "LOOP ${"%.2f".format(lenSec)}s  POS ${"%.2f".format(posSec)}s  GAIN ${inputGainSeek.progress}%  VOL ${outputVolumeSeek.progress}%"
        } else {
            "LOOP NOT SET // FIRST REC DEFINES LENGTH"
        }
        btnUndo.text = if (NativeBridge.nativeHasUndo()) "UNDO" else "REDO/UNDO"
    }

    private fun selectedDeviceLabel(spinner: Spinner, list: List<AudioDeviceInfo>): String {
        val pos = spinner.selectedItemPosition
        return if (pos <= 0) "AUTO" else describeDevice(list[pos - 1])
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
            AudioDeviceInfo.TYPE_USB_HEADSET -> "USB-HS"
            AudioDeviceInfo.TYPE_USB_ACCESSORY -> "USB-ACC"
            AudioDeviceInfo.TYPE_BUILTIN_MIC -> "MIC"
            AudioDeviceInfo.TYPE_BUILTIN_SPEAKER -> "SPK"
            AudioDeviceInfo.TYPE_WIRED_HEADPHONES -> "WIRED"
            AudioDeviceInfo.TYPE_WIRED_HEADSET -> "HS"
            AudioDeviceInfo.TYPE_BLUETOOTH_A2DP -> "BT-A2DP"
            AudioDeviceInfo.TYPE_BLUETOOTH_SCO -> "BT-SCO"
            else -> "T${dev.type}"
        }
        val name = dev.productName?.toString()?.ifBlank { "" } ?: ""
        return "$type#${dev.id} $name".trim()
    }

    companion object {
        private const val PREF_INPUT_GAIN = "input_gain"
        private const val PREF_OUTPUT_VOLUME = "output_volume"
        private const val PREF_BT_PEDAL = "bt_pedal"
    }
}
