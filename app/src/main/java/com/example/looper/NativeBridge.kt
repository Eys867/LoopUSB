package com.example.looper

object NativeBridge {
    init {
        System.loadLibrary("usblooper")
    }

    external fun nativeCreate()
    external fun nativeStart(inputDeviceId: Int, outputDeviceId: Int, sampleRate: Int, framesPerBurst: Int): Boolean
    external fun nativeStop()
    external fun nativeRestart(inputDeviceId: Int, outputDeviceId: Int)

    external fun nativeSelectTrack(index: Int)
    external fun nativeToggleRecord(index: Int)
    external fun nativeToggleLoop(index: Int)
    external fun nativeClearTrack(index: Int)
    external fun nativeTrimTrack(index: Int)
    external fun nativeToggleMute(index: Int)
    external fun nativeToggleSolo(index: Int)
    external fun nativeStopAll()

    external fun nativeSetInputGain(gain: Float)
    external fun nativeSetOutputVolume(volume: Float)
    external fun nativeSetOutputMuted(muted: Boolean)
    external fun nativeIsOutputMuted(): Boolean
    external fun nativeSetInputMonitor(enabled: Boolean)
    external fun nativeIsInputMonitorEnabled(): Boolean

    external fun nativeGetInputGain(): Float
    external fun nativeGetOutputVolume(): Float

    external fun nativeGetTrackCount(): Int
    external fun nativeGetSelectedTrack(): Int
    external fun nativeGetTrackState(index: Int): Int
    external fun nativeGetTrackLengthFrames(index: Int): Long
    external fun nativeIsTrackMuted(index: Int): Boolean
    external fun nativeIsTrackSolo(index: Int): Boolean
    external fun nativeIsTrackLoopEnabled(index: Int): Boolean
    external fun nativeTrackHasContent(index: Int): Boolean

    external fun nativeGetMasterLengthFrames(): Long
    external fun nativeGetPlayPosFrames(): Long
    external fun nativeGetSampleRate(): Int
}

enum class TrackState(val code: Int) {
    EMPTY(0), RECORDING(1), PLAYING(2), STOPPED(3);

    companion object {
        fun from(code: Int) = entries.firstOrNull { it.code == code } ?: EMPTY
    }
}
