#pragma once
#include <oboe/Oboe.h>
#include <memory>
#include <mutex>
#include <atomic>
#include "LoopBuffer.h"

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

    void tapRecordPlayOverdub();
    void tapStop();
    void tapClear();
    void tapUndoRedo();

    void setInputGain(float gain);
    void setOutputVolume(float volume);
    float inputGain() const { return inputGain_.load(std::memory_order_relaxed); }
    float outputVolume() const { return outputVolume_.load(std::memory_order_relaxed); }

    LoopState state() const;
    int64_t loopLengthFrames() const;
    int64_t playPositionFrames() const;
    int32_t sampleRate() const { return sampleRate_; }
    bool hasUndo() const;

    // Oboe callbacks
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
    std::unique_ptr<float[]> inputScratch_;      // converted to loop/output channel count
    std::unique_ptr<float[]> inputReadScratch_;  // raw input as read from input stream
    int32_t scratchFrames_ = 0;

    LoopBuffer loop_;
    std::atomic<int32_t> sampleRate_{48000};
    std::atomic<int32_t> channelCount_{2}; // output/loop channel count
    std::atomic<int32_t> inputChannelCount_{1};
    std::atomic<int32_t> framesPerBurst_{192};

    std::atomic<int32_t> requestedInputDevice_{oboe::kUnspecified};
    std::atomic<int32_t> requestedOutputDevice_{oboe::kUnspecified};
    std::atomic<float> inputGain_{1.0f};
    std::atomic<float> outputVolume_{1.0f};
};
