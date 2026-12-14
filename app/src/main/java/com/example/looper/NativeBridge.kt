package com.example.looper

object NativeBridge {
    init {
        System.loadLibrary("usblooper")
    }

    external fun nativeCreate()
    external fun nativeStart(inputDeviceId: Int, outputDeviceId: Int, sampleRate: Int, framesPerBurst: Int): Boolean
    external fun nativeStop()
    external fun nativeRestart(inputDeviceId: Int, outputDeviceId: Int)
    external fun nativeTap()
    external fun nativeStopLoop()
    external fun nativeClear()
    external fun nativeUndoRedo()
    external fun nativeSetInputGain(gain: Float)
    external fun nativeSetOutputVolume(volume: Float)
    external fun nativeGetInputGain(): Float
    external fun nativeGetOutputVolume(): Float
    external fun nativeGetState(): Int
    external fun nativeGetLoopLengthFrames(): Long
    external fun nativeGetPlayPosFrames(): Long
    external fun nativeGetSampleRate(): Int
    external fun nativeHasUndo(): Boolean
}

enum class LoopState(val code: Int) {
    EMPTY(0), RECORDING(1), PLAYING(2), OVERDUBBING(3), STOPPED(4);

    companion object {
        fun from(code: Int) = entries.firstOrNull { it.code == code } ?: EMPTY
    }
}
