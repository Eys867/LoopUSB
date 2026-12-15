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

    private lateinit var inputGainKnob: KnobView
    private lateinit var inputGainValue: TextView
    private lateinit var outputVolumeKnob: KnobView
    private lateinit var outputVolumeValue: TextView

    private lateinit var btnOutputMute: Button
    private lateinit var btnInputMonitor: Button

    private lateinit var trackButtons: List<Button>
    private lateinit var trackStatusText: TextView
    private lateinit var btnTrackRecord: Button
    private lateinit var btnTrackLoop: Button
    private lateinit var btnTrackClear: Button
    private lateinit var btnTrackTrim: Button
    private lateinit var btnTrackMute: Button
    private lateinit var btnTrackSolo: Button
    private lateinit var btnStopAll: Button

    private lateinit var btnBt: Button
    private lateinit var btStatusText: TextView

    private var inputDevices: List<AudioDeviceInfo> = emptyList()
    private var outputDevices: List<AudioDeviceInfo> = emptyList()
    private var btPedalEnabled = false
    private var lastPedalMs = 0L
    private var selectedTrack = 0

    private val uiHandler = Handler(Looper.getMainLooper())
    private val uiTicker = object : Runnable {
        override fun run() {
            updateUi()
            uiHandler.postDelayed(this, 60)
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

        prefs = getSharedPreferences("looper_v4", MODE_PRIVATE)
        audioManager = getSystemService(Context.AUDIO_SERVICE) as AudioManager

        statusText = findViewById(R.id.statusText)
        timingText = findViewById(R.id.timingText)
        inputSpinner = findViewById(R.id.inputSpinner)
        outputSpinner = findViewById(R.id.outputSpinner)
        btnRestart = findViewById(R.id.btnRestart)

        inputGainKnob = findViewById(R.id.inputGainKnob)
        inputGainValue = findViewById(R.id.inputGainValue)
        outputVolumeKnob = findViewById(R.id.outputVolumeKnob)
        outputVolumeValue = findViewById(R.id.outputVolumeValue)

        btnOutputMute = findViewById(R.id.btnOutputMute)
        btnInputMonitor = findViewById(R.id.btnInputMonitor)

        trackButtons = listOf(
            findViewById(R.id.track1Btn),
            findViewById(R.id.track2Btn),
            findViewById(R.id.track3Btn),
            findViewById(R.id.track4Btn)
        )
        trackStatusText = findViewById(R.id.trackStatusText)
        btnTrackRecord = findViewById(R.id.btnTrackRecord)
        btnTrackLoop = findViewById(R.id.btnTrackLoop)
        btnTrackClear = findViewById(R.id.btnTrackClear)
        btnTrackTrim = findViewById(R.id.btnTrackTrim)
        btnTrackMute = findViewById(R.id.btnTrackMute)
        btnTrackSolo = findViewById(R.id.btnTrackSolo)
        btnStopAll = findViewById(R.id.btnStopAll)

        btnBt = findViewById(R.id.btnBt)
        btStatusText = findViewById(R.id.btStatusText)

        NativeBridge.nativeCreate()

        val inputGain = prefs.getFloat(PREF_INPUT_GAIN, 1f)
        val outputVolume = prefs.getFloat(PREF_OUTPUT_VOLUME, 1f)
        btPedalEnabled = prefs.getBoolean(PREF_BT_PEDAL, false)
        selectedTrack = prefs.getInt(PREF_SELECTED_TRACK, 0).coerceIn(0, 3)
        val outputMuted = prefs.getBoolean(PREF_OUTPUT_MUTED, false)
        val inputMonitor = prefs.getBoolean(PREF_INPUT_MONITOR, false)

        inputGainKnob.progress = (inputGain * 100f).toInt().coerceIn(0, 200)
        outputVolumeKnob.progress = (outputVolume * 100f).toInt().coerceIn(0, 200)
        inputGainValue.text = "${inputGainKnob.progress}%"
        outputVolumeValue.text = "${outputVolumeKnob.progress}%"
        NativeBridge.nativeSetInputGain(inputGain)
        NativeBridge.nativeSetOutputVolume(outputVolume)
        NativeBridge.nativeSetOutputMuted(outputMuted)
        NativeBridge.nativeSetInputMonitor(inputMonitor)
        NativeBridge.nativeSelectTrack(selectedTrack)

        mediaSession = MediaSessionCompat(this, "UsbLooperV4").apply {
            setFlags(
                MediaSessionCompat.FLAG_HANDLES_MEDIA_BUTTONS or
                    MediaSessionCompat.FLAG_HANDLES_TRANSPORT_CONTROLS
            )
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
        updateUi()
    }

    private fun setupControls() {
        inputGainKnob.onProgressChanged = { progress ->
            val gain = progress / 100f
            inputGainValue.text = "$progress%"
            NativeBridge.nativeSetInputGain(gain)
            prefs.edit().putFloat(PREF_INPUT_GAIN, gain).apply()
        }

        outputVolumeKnob.onProgressChanged = { progress ->
            val volume = progress / 100f
            outputVolumeValue.text = "$progress%"
            NativeBridge.nativeSetOutputVolume(volume)
            prefs.edit().putFloat(PREF_OUTPUT_VOLUME, volume).apply()
        }

        btnOutputMute.setOnClickListener {
            val newMuted = !NativeBridge.nativeIsOutputMuted()
            NativeBridge.nativeSetOutputMuted(newMuted)
            prefs.edit().putBoolean(PREF_OUTPUT_MUTED, newMuted).apply()
            updateUi()
        }

        btnInputMonitor.setOnClickListener {
            val newMon = !NativeBridge.nativeIsInputMonitorEnabled()
            NativeBridge.nativeSetInputMonitor(newMon)
            prefs.edit().putBoolean(PREF_INPUT_MONITOR, newMon).apply()
            updateUi()
        }

        trackButtons.forEachIndexed { index, button ->
            button.setOnClickListener {
                selectedTrack = index
                NativeBridge.nativeSelectTrack(index)
                prefs.edit().putInt(PREF_SELECTED_TRACK, index).apply()
                updateUi()
            }
        }

        btnTrackRecord.setOnClickListener {
            NativeBridge.nativeToggleRecord(selectedTrack)
            updateUi()
        }
        btnTrackLoop.setOnClickListener {
            NativeBridge.nativeToggleLoop(selectedTrack)
            updateUi()
        }
        btnTrackClear.setOnClickListener {
            NativeBridge.nativeClearTrack(selectedTrack)
            updateUi()
        }
        btnTrackTrim.setOnClickListener {
            NativeBridge.nativeTrimTrack(selectedTrack)
            updateUi()
        }
        btnTrackMute.setOnClickListener {
            NativeBridge.nativeToggleMute(selectedTrack)
            updateUi()
        }
        btnTrackSolo.setOnClickListener {
            NativeBridge.nativeToggleSolo(selectedTrack)
            updateUi()
        }
        btnStopAll.setOnClickListener {
            NativeBridge.nativeStopAll()
            updateUi()
        }

        btnRestart.setOnClickListener { startEngineWithSelection() }

        btnBt.setOnClickListener {
            btPedalEnabled = !btPedalEnabled
            mediaSession.isActive = btPedalEnabled
            prefs.edit().putBoolean(PREF_BT_PEDAL, btPedalEnabled).apply()
            updateBtUi()
        }
    }

    private fun updateBtUi() {
        btnBt.text = if (btPedalEnabled) "BT PEDAL // ARMED" else "BT PEDAL // OFF"
        styleButton(btnBt, primary = btPedalEnabled)
        btStatusText.text = if (btPedalEnabled) {
            "ARMED // pedal toggles REC on selected track"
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
        if (now - lastPedalMs < 180) return true
        lastPedalMs = now
        NativeBridge.nativeToggleRecord(selectedTrack)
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
        mediaSession.isActive = btPedalEnabled
        uiHandler.post(uiTicker)
    }

    override fun onPause() {
        super.onPause()
        uiHandler.removeCallbacks(uiTicker)
        audioManager.unregisterAudioDeviceCallback(deviceCallback)
        mediaSession.isActive = false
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

        inputSpinner.adapter = ArrayAdapter(this, R.layout.dc_spinner_item, inLabels).apply {
            setDropDownViewResource(R.layout.dc_spinner_dropdown_item)
        }
        outputSpinner.adapter = ArrayAdapter(this, R.layout.dc_spinner_item, outLabels).apply {
            setDropDownViewResource(R.layout.dc_spinner_dropdown_item)
        }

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

        // Feedback safety: if using built-in mic + built-in speaker, keep input monitor off by default.
        val inInfo = inputDevices.firstOrNull { it.id == inDev }
        val outInfo = outputDevices.firstOrNull { it.id == outDev }
        val risky = isBuiltInMic(inInfo) && isBuiltInSpeaker(outInfo)
        if (risky && NativeBridge.nativeIsInputMonitorEnabled()) {
            NativeBridge.nativeSetInputMonitor(false)
            prefs.edit().putBoolean(PREF_INPUT_MONITOR, false).apply()
        }

        val ok = NativeBridge.nativeStart(inDev, outDev, sampleRate, burst)
        statusText.text = if (ok) "ENGINE RUNNING" else "ENGINE START FAILED"
        if (risky) {
            btStatusText.text = if (btPedalEnabled) {
                "ARMED // pedal toggles REC on selected track (feedback-safe mode)"
            } else {
                "Feedback-safe: mic+speaker route detected, IN MON forced OFF"
            }
        }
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
        val sr = NativeBridge.nativeGetSampleRate().coerceAtLeast(1)
        val masterLen = NativeBridge.nativeGetMasterLengthFrames()
        val posFrames = NativeBridge.nativeGetPlayPosFrames()
        val masterSec = masterLen.toDouble() / sr
        val posSec = posFrames.toDouble() / sr

        val selectedState = TrackState.from(NativeBridge.nativeGetTrackState(selectedTrack))
        val selectedLoop = NativeBridge.nativeIsTrackLoopEnabled(selectedTrack)
        val selectedMuted = NativeBridge.nativeIsTrackMuted(selectedTrack)
        val selectedSolo = NativeBridge.nativeIsTrackSolo(selectedTrack)
        val selectedHas = NativeBridge.nativeTrackHasContent(selectedTrack)

        statusText.text =
            "ENGINE // SR $sr | IN ${selectedDeviceLabel(inputSpinner, inputDevices)} | OUT ${selectedDeviceLabel(outputSpinner, outputDevices)}"
        timingText.text = if (masterLen > 0) {
            "MASTER ${"%.2f".format(masterSec)}s  POS ${"%.2f".format(posSec)}s  GAIN ${inputGainKnob.progress}%  VOL ${outputVolumeKnob.progress}%"
        } else {
            "MASTER LOOP NOT SET // FIRST REC DEFINES LENGTH  GAIN ${inputGainKnob.progress}%  VOL ${outputVolumeKnob.progress}%"
        }

        trackStatusText.text =
            "SELECTED: T${selectedTrack + 1} | ${selectedState.name} | LOOP ${if (selectedLoop) "ON" else "OFF"} | MUTE ${if (selectedMuted) "ON" else "OFF"} | SOLO ${if (selectedSolo) "ON" else "OFF"} | ${if (selectedHas) "HAS AUDIO" else "EMPTY"}"

        trackButtons.forEachIndexed { i, btn ->
            val st = TrackState.from(NativeBridge.nativeGetTrackState(i))
            val has = NativeBridge.nativeTrackHasContent(i)
            val m = NativeBridge.nativeIsTrackMuted(i)
            val s = NativeBridge.nativeIsTrackSolo(i)
            val l = NativeBridge.nativeIsTrackLoopEnabled(i)
            val flags = buildString {
                if (m) append("M")
                if (s) append("S")
                if (!l) append("L-")
            }
            val stateLabel = when (st) {
                TrackState.EMPTY -> "EMPTY"
                TrackState.RECORDING -> "REC"
                TrackState.PLAYING -> "PLAY"
                TrackState.STOPPED -> "STOP"
            }
            btn.text = "T${i + 1}\n$stateLabel${if (flags.isNotEmpty()) " $flags" else ""}${if (has && st == TrackState.EMPTY) " *" else ""}"
            styleButton(btn, primary = i == selectedTrack)
        }

        btnTrackRecord.text = when (selectedState) {
            TrackState.RECORDING -> "STOP REC"
            TrackState.EMPTY -> "REC"
            TrackState.PLAYING -> "OVERDUB"
            TrackState.STOPPED -> "REC"
        }
        styleButton(btnTrackRecord, primary = selectedState != TrackState.RECORDING)

        btnTrackLoop.text = "LOOP: ${if (selectedLoop) "ON" else "OFF"}"
        styleButton(btnTrackLoop, primary = selectedLoop)

        btnTrackMute.text = if (selectedMuted) "MUTE: ON" else "MUTE"
        styleButton(btnTrackMute, primary = !selectedMuted)

        btnTrackSolo.text = if (selectedSolo) "SOLO: ON" else "SOLO"
        styleButton(btnTrackSolo, primary = selectedSolo)

        styleButton(btnTrackClear, primary = false)
        styleButton(btnTrackTrim, primary = false)
        styleButton(btnStopAll, primary = false)

        val outMuted = NativeBridge.nativeIsOutputMuted()
        btnOutputMute.text = if (outMuted) "OUT MUTE: ON" else "OUT MUTE: OFF"
        styleButton(btnOutputMute, primary = !outMuted)

        val inMon = NativeBridge.nativeIsInputMonitorEnabled()
        btnInputMonitor.text = if (inMon) "IN MON: ON" else "IN MON: OFF"
        styleButton(btnInputMonitor, primary = inMon)

        // Extra warning when monitoring on risky route.
        val inInfo = selectedInputDevice()
        val outInfo = selectedOutputDevice()
        if (inMon && isBuiltInMic(inInfo) && isBuiltInSpeaker(outInfo)) {
            btStatusText.text = "WARNING: IN MON + MIC->SPEAKER may cause feedback"
            btStatusText.setTextColor(ContextCompat.getColor(this, R.color.dc_blood_bright))
        } else {
            updateBtStatusOnly()
        }
    }

    private fun updateBtStatusOnly() {
        btStatusText.text = if (btPedalEnabled) {
            "ARMED // pedal toggles REC on selected track"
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

    private fun styleButton(button: Button, primary: Boolean) {
        button.setBackgroundResource(if (primary) R.drawable.dc_button else R.drawable.dc_button_secondary)
        button.setTextColor(ContextCompat.getColor(this, if (primary) R.color.dc_void else R.color.dc_steel))
    }

    private fun selectedInputDevice(): AudioDeviceInfo? {
        val pos = inputSpinner.selectedItemPosition
        return if (pos <= 0) inputDevices.firstOrNull { isUsb(it) } ?: inputDevices.firstOrNull() else inputDevices.getOrNull(pos - 1)
    }

    private fun selectedOutputDevice(): AudioDeviceInfo? {
        val pos = outputSpinner.selectedItemPosition
        return if (pos <= 0) outputDevices.firstOrNull { isUsb(it) } ?: outputDevices.firstOrNull() else outputDevices.getOrNull(pos - 1)
    }

    private fun selectedDeviceLabel(spinner: Spinner, list: List<AudioDeviceInfo>): String {
        val pos = spinner.selectedItemPosition
        return if (pos <= 0) "AUTO" else describeDevice(list[pos - 1])
    }

    private fun isUsb(dev: AudioDeviceInfo?): Boolean {
        if (dev == null) return false
        return when (dev.type) {
            AudioDeviceInfo.TYPE_USB_DEVICE,
            AudioDeviceInfo.TYPE_USB_HEADSET,
            AudioDeviceInfo.TYPE_USB_ACCESSORY -> true
            else -> false
        }
    }

    private fun isBuiltInMic(dev: AudioDeviceInfo?): Boolean {
        if (dev == null) return false
        return dev.type == AudioDeviceInfo.TYPE_BUILTIN_MIC
    }

    private fun isBuiltInSpeaker(dev: AudioDeviceInfo?): Boolean {
        if (dev == null) return false
        return dev.type == AudioDeviceInfo.TYPE_BUILTIN_SPEAKER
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
        private const val PREF_SELECTED_TRACK = "selected_track"
        private const val PREF_OUTPUT_MUTED = "output_muted"
        private const val PREF_INPUT_MONITOR = "input_monitor"
    }
}
