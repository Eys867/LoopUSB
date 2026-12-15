#include <jni.h>
#include <memory>
#include "AudioEngine.h"

static std::unique_ptr<AudioEngine> gEngine;

static AudioEngine* engine() {
    if (!gEngine) gEngine = std::make_unique<AudioEngine>();
    return gEngine.get();
}

extern "C" {

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeCreate(JNIEnv*, jobject) {
    engine();
}

JNIEXPORT jboolean JNICALL
Java_com_example_looper_NativeBridge_nativeStart(JNIEnv*, jobject,
                                                 jint inputDeviceId,
                                                 jint outputDeviceId,
                                                 jint sampleRate,
                                                 jint framesPerBurst) {
    return engine()->start(inputDeviceId, outputDeviceId, sampleRate, framesPerBurst) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeStop(JNIEnv*, jobject) {
    if (gEngine) gEngine->stop();
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeRestart(JNIEnv*, jobject,
                                                   jint inputDeviceId,
                                                   jint outputDeviceId) {
    engine()->restart(inputDeviceId, outputDeviceId);
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeSelectTrack(JNIEnv*, jobject, jint index) {
    engine()->selectTrack(index);
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeToggleRecord(JNIEnv*, jobject, jint index) {
    engine()->toggleRecord(index);
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeToggleLoop(JNIEnv*, jobject, jint index) {
    engine()->toggleLoop(index);
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeClearTrack(JNIEnv*, jobject, jint index) {
    engine()->clearTrack(index);
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeTrimTrack(JNIEnv*, jobject, jint index) {
    engine()->trimTrack(index);
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeToggleMute(JNIEnv*, jobject, jint index) {
    engine()->toggleMute(index);
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeToggleSolo(JNIEnv*, jobject, jint index) {
    engine()->toggleSolo(index);
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeStopAll(JNIEnv*, jobject) {
    engine()->stopAll();
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeSetInputGain(JNIEnv*, jobject, jfloat gain) {
    engine()->setInputGain(gain);
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeSetOutputVolume(JNIEnv*, jobject, jfloat volume) {
    engine()->setOutputVolume(volume);
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeSetOutputMuted(JNIEnv*, jobject, jboolean muted) {
    engine()->setOutputMuted(muted == JNI_TRUE);
}

JNIEXPORT jboolean JNICALL
Java_com_example_looper_NativeBridge_nativeIsOutputMuted(JNIEnv*, jobject) {
    if (!gEngine) return JNI_FALSE;
    return gEngine->outputMuted() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_example_looper_NativeBridge_nativeSetInputMonitor(JNIEnv*, jobject, jboolean enabled) {
    engine()->setInputMonitorEnabled(enabled == JNI_TRUE);
}

JNIEXPORT jboolean JNICALL
Java_com_example_looper_NativeBridge_nativeIsInputMonitorEnabled(JNIEnv*, jobject) {
    if (!gEngine) return JNI_FALSE;
    return gEngine->inputMonitorEnabled() ? JNI_TRUE : JNI_FALSE;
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
Java_com_example_looper_NativeBridge_nativeGetTrackCount(JNIEnv*, jobject) {
    return engine()->trackCount();
}

JNIEXPORT jint JNICALL
Java_com_example_looper_NativeBridge_nativeGetSelectedTrack(JNIEnv*, jobject) {
    if (!gEngine) return 0;
    return gEngine->selectedTrack();
}

JNIEXPORT jint JNICALL
Java_com_example_looper_NativeBridge_nativeGetTrackState(JNIEnv*, jobject, jint index) {
    if (!gEngine) return 0;
    return gEngine->trackState(index);
}

JNIEXPORT jlong JNICALL
Java_com_example_looper_NativeBridge_nativeGetTrackLengthFrames(JNIEnv*, jobject, jint index) {
    if (!gEngine) return 0;
    return (jlong)gEngine->trackLengthFrames(index);
}

JNIEXPORT jboolean JNICALL
Java_com_example_looper_NativeBridge_nativeIsTrackMuted(JNIEnv*, jobject, jint index) {
    if (!gEngine) return JNI_FALSE;
    return gEngine->trackMuted(index) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_example_looper_NativeBridge_nativeIsTrackSolo(JNIEnv*, jobject, jint index) {
    if (!gEngine) return JNI_FALSE;
    return gEngine->trackSolo(index) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_example_looper_NativeBridge_nativeIsTrackLoopEnabled(JNIEnv*, jobject, jint index) {
    if (!gEngine) return JNI_TRUE;
    return gEngine->trackLoopEnabled(index) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_example_looper_NativeBridge_nativeTrackHasContent(JNIEnv*, jobject, jint index) {
    if (!gEngine) return JNI_FALSE;
    return gEngine->trackHasContent(index) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jlong JNICALL
Java_com_example_looper_NativeBridge_nativeGetMasterLengthFrames(JNIEnv*, jobject) {
    if (!gEngine) return 0;
    return (jlong)gEngine->masterLengthFrames();
}

JNIEXPORT jlong JNICALL
Java_com_example_looper_NativeBridge_nativeGetPlayPosFrames(JNIEnv*, jobject) {
    if (!gEngine) return 0;
    return (jlong)gEngine->playPositionFrames();
}

JNIEXPORT jint JNICALL
Java_com_example_looper_NativeBridge_nativeGetSampleRate(JNIEnv*, jobject) {
    if (!gEngine) return 48000;
    return gEngine->sampleRate();
}

} // extern "C"
