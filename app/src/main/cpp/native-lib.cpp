#include <jni.h>
#include <memory>
#include "AudioEngine.h"

static std::unique_ptr<AudioEngine> gEngine;

extern "C" {

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeCreate(JNIEnv*, jobject) {
    if (!gEngine) gEngine = std::make_unique<AudioEngine>();
}

JNIEXPORT jboolean JNICALL
Java_com_example_looper_NativeBridge_nativeStart(JNIEnv*, jobject,
                                                 jint inputDeviceId,
                                                 jint outputDeviceId,
                                                 jint sampleRate,
                                                 jint framesPerBurst) {
    if (!gEngine) gEngine = std::make_unique<AudioEngine>();
    return gEngine->start(inputDeviceId, outputDeviceId, sampleRate, framesPerBurst) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeStop(JNIEnv*, jobject) {
    if (gEngine) gEngine->stop();
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeRestart(JNIEnv*, jobject,
                                                   jint inputDeviceId,
                                                   jint outputDeviceId) {
    if (gEngine) gEngine->restart(inputDeviceId, outputDeviceId);
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeTap(JNIEnv*, jobject) {
    if (gEngine) gEngine->tapRecordPlayOverdub();
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeStopLoop(JNIEnv*, jobject) {
    if (gEngine) gEngine->tapStop();
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeClear(JNIEnv*, jobject) {
    if (gEngine) gEngine->tapClear();
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeUndoRedo(JNIEnv*, jobject) {
    if (gEngine) gEngine->tapUndoRedo();
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeSetInputGain(JNIEnv*, jobject, jfloat gain) {
    if (!gEngine) gEngine = std::make_unique<AudioEngine>();
    gEngine->setInputGain(gain);
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeSetOutputVolume(JNIEnv*, jobject, jfloat volume) {
    if (!gEngine) gEngine = std::make_unique<AudioEngine>();
    gEngine->setOutputVolume(volume);
}

JNIEXPORT jfloat JNICALL
Java_com_example_looper_NativeBridge_nativeGetInputGain(JNIEnv*, jobject) {
    if (!gEngine) return 1.0f;
    return gEngine->inputGain();
}

JNIEXPORT jfloat JNICALL
Java_com_example_looper_NativeBridge_nativeGetOutputVolume(JNIEnv*, jobject) {
    if (!gEngine) return 1.0f;
    return gEngine->outputVolume();
}

JNIEXPORT jint JNICALL
Java_com_example_looper_NativeBridge_nativeGetState(JNIEnv*, jobject) {
    if (!gEngine) return 0;
    return static_cast<jint>(gEngine->state());
}

JNIEXPORT jlong JNICALL
Java_com_example_looper_NativeBridge_nativeGetLoopLengthFrames(JNIEnv*, jobject) {
    if (!gEngine) return 0;
    return static_cast<jlong>(gEngine->loopLengthFrames());
}

JNIEXPORT jlong JNICALL
Java_com_example_looper_NativeBridge_nativeGetPlayPosFrames(JNIEnv*, jobject) {
    if (!gEngine) return 0;
    return static_cast<jlong>(gEngine->playPositionFrames());
}

JNIEXPORT jint JNICALL
Java_com_example_looper_NativeBridge_nativeGetSampleRate(JNIEnv*, jobject) {
    if (!gEngine) return 48000;
    return gEngine->sampleRate();
}

JNIEXPORT jboolean JNICALL
Java_com_example_looper_NativeBridge_nativeHasUndo(JNIEnv*, jobject) {
    if (!gEngine) return JNI_FALSE;
    return gEngine->hasUndo() ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"
