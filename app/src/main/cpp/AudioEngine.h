#pragma once
#include <oboe/Oboe.h>
#include <memory>
#include <mutex>
#include <atomic>
#include "MultiTrackLooper.h"

class AudioEngine : public oboe::AudioStreamDataCallback, public oboe::AudioStreamErrorCallback {
public:
    AudioEngine();
    ~AudioEngine();

    bool start(int32_t inputDeviceId = oboe::kUnspecified,
               int32_t outputDeviceId = oboe::kUnspecified,
               int32_t sampleRate = 48000,
               int32_t framesPerBurst = 192);
    void stop();
    void restart(int32_t inputDeviceId, int32_t outputDeviceId);

    void selectTrack(int index);
    void toggleRecord(int index);
    void toggleLoop(int index);
    void clearTrack(int index);
    void trimTrack(int index);
    void toggleMute(int index);
    void toggleSolo(int index);
    void stopAll();

    void setInputGain(float gain);
    void setOutputVolume(float volume);
    void setOutputMuted(bool muted);
    void setInputMonitorEnabled(bool enabled);

    float inputGain() const { return inputGain_.load(std::memory_order_relaxed); }
    float outputVolume() const { return outputVolume_.load(std::memory_order_relaxed); }
    bool outputMuted() const { return looper_.outputMuted(); }
    bool inputMonitorEnabled() const { return looper_.inputMonitor(); }

    int32_t trackCount() const { return MultiTrackLooper::kTrackCount; }
    int32_t selectedTrack() const { return looper_.selectedTrack(); }
    int32_t trackState(int index) const { return static_cast<int32_t>(looper_.trackState(index)); }
    int64_t trackLengthFrames(int index) const { return looper_.trackLength(index); }
    bool trackMuted(int index) const { return looper_.trackMuted(index); }
    bool trackSolo(int index) const { return looper_.trackSolo(index); }
    bool trackLoopEnabled(int index) const { return looper_.trackLoopEnabled(index); }
    bool trackHasContent(int index) const { return looper_.trackHasContent(index); }

    int64_t masterLengthFrames() const { return looper_.masterLengthFrames(); }
    int64_t playPositionFrames() const { return looper_.playPositionFrames(); }
    int32_t sampleRate() const { return sampleRate_; }

    oboe::DataCallbackResult onAudioReady(oboe::AudioStream *oboeStream,
                                          void *audioData,
                                          int32_t numFrames) override;
    void onErrorAfterClose(oboe::AudioStream *oboeStream, oboe::Result error) override;

private:
    bool openStreams(int32_t inputDeviceId, int32_t outputDeviceId);
    void closeStreams();

    std::mutex lock_;
    std::shared_ptr<oboe::AudioStream> inputStream_;
    std::shared_ptr<oboe::AudioStream> outputStream_;
    std::unique_ptr<float[]> inputScratch_;
    std::unique_ptr<float[]> inputReadScratch_;
    int32_t scratchFrames_ = 0;

    MultiTrackLooper looper_;
    std::atomic<int32_t> sampleRate_{48000};
    std::atomic<int32_t> channelCount_{2};
    std::atomic<int32_t> inputChannelCount_{1};
    std::atomic<int32_t> framesPerBurst_{192};

    std::atomic<int32_t> requestedInputDevice_{oboe::kUnspecified};
    std::atomic<int32_t> requestedOutputDevice_{oboe::kUnspecified};
    std::atomic<float> inputGain_{1.0f};
    std::atomic<float> outputVolume_{1.0f};
};
