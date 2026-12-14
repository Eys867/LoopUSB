#include "AudioEngine.h"
#include <android/log.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <thread>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "UsbLooper", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "UsbLooper", __VA_ARGS__)

AudioEngine::AudioEngine() = default;

AudioEngine::~AudioEngine() {
    stop();
}

bool AudioEngine::start(int32_t inputDeviceId, int32_t outputDeviceId,
                        int32_t sampleRate, int32_t framesPerBurst) {
    std::lock_guard<std::mutex> g(lock_);
    requestedInputDevice_ = inputDeviceId;
    requestedOutputDevice_ = outputDeviceId;
    sampleRate_ = sampleRate;
    framesPerBurst_ = framesPerBurst;
    return openStreams(inputDeviceId, outputDeviceId);
}

void AudioEngine::stop() {
    std::lock_guard<std::mutex> g(lock_);
    closeStreams();
}

void AudioEngine::restart(int32_t inputDeviceId, int32_t outputDeviceId) {
    std::lock_guard<std::mutex> g(lock_);
    closeStreams();
    requestedInputDevice_ = inputDeviceId;
    requestedOutputDevice_ = outputDeviceId;
    openStreams(inputDeviceId, outputDeviceId);
}

bool AudioEngine::openStreams(int32_t inputDeviceId, int32_t outputDeviceId) {
    closeStreams();

    oboe::AudioStreamBuilder outBuilder;
    outBuilder.setDirection(oboe::Direction::Output)
            ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
            ->setSharingMode(oboe::SharingMode::Exclusive)
            ->setFormat(oboe::AudioFormat::Float)
            ->setChannelCount(oboe::ChannelCount::Stereo)
            ->setSampleRate(sampleRate_)
            ->setDataCallback(this)
            ->setErrorCallback(this);

    if (outputDeviceId != oboe::kUnspecified) {
        outBuilder.setDeviceId(outputDeviceId);
    }

    oboe::Result r = outBuilder.openStream(outputStream_);
    if (r != oboe::Result::OK || outputStream_ == nullptr) {
        LOGE("Failed to open output stream: %s", oboe::convertToText(r));
        // Fallback to shared mode.
        oboe::AudioStreamBuilder fallback = outBuilder;
        fallback.setSharingMode(oboe::SharingMode::Shared);
        r = fallback.openStream(outputStream_);
        if (r != oboe::Result::OK || outputStream_ == nullptr) {
            LOGE("Failed to open output stream (shared fallback): %s", oboe::convertToText(r));
            return false;
        }
    }

    // Adopt actual output config.
    sampleRate_ = outputStream_->getSampleRate();
    channelCount_ = outputStream_->getChannelCount();
    int32_t burst = outputStream_->getFramesPerBurst();
    if (burst > 0) framesPerBurst_ = burst;

    // Configure loop buffer for 10 minutes max (enough for practice).
    loop_.configure(sampleRate_, channelCount_, 10 * 60);

    // Input stream. Prefer same device/sample rate/channels as output.
    oboe::AudioStreamBuilder inBuilder;
    inBuilder.setDirection(oboe::Direction::Input)
            ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
            ->setSharingMode(oboe::SharingMode::Exclusive)
            ->setFormat(oboe::AudioFormat::Float)
            ->setChannelCount(channelCount_)
            ->setSampleRate(sampleRate_)
            ->setInputPreset(oboe::InputPreset::VoiceRecognition) // tends to be less processed than MIC on some devices
            ->setSampleRateConversionQuality(oboe::SampleRateConversionQuality::Medium);

    if (inputDeviceId != oboe::kUnspecified) {
        inBuilder.setDeviceId(inputDeviceId);
    }

    r = inBuilder.openStream(inputStream_);
    if (r != oboe::Result::OK || inputStream_ == nullptr) {
        LOGE("Failed to open input stream: %s", oboe::convertToText(r));
        // Try shared as fallback.
        oboe::AudioStreamBuilder fb = inBuilder;
        fb.setSharingMode(oboe::SharingMode::Shared);
        r = fb.openStream(inputStream_);
        if (r != oboe::Result::OK || inputStream_ == nullptr) {
            LOGE("Failed to open input stream (shared fallback): %s", oboe::convertToText(r));
            closeStreams();
            return false;
        }
    }

    inputChannelCount_ = inputStream_->getChannelCount();

    // Size scratch buffers.
    int32_t capacity = std::max(framesPerBurst_ * 4, 1024);
    scratchFrames_ = capacity;
    inputReadScratch_ = std::make_unique<float[]>(static_cast<size_t>(capacity) * inputChannelCount_);
    inputScratch_ = std::make_unique<float[]>(static_cast<size_t>(capacity) * channelCount_);

    // Set buffer sizes for low latency.
    auto setBuf = [](const std::shared_ptr<oboe::AudioStream>& s, int32_t frames) {
        if (!s) return;
        auto res = s->setBufferSizeInFrames(frames);
        if (!res) {
            LOGI("setBufferSizeInFrames failed: %s", oboe::convertToText(res.error()));
        } else {
            LOGI("Buffer size set to %d", res.value());
        }
    };
    // Use 2 bursts as a reasonable low-latency starting point.
    setBuf(outputStream_, framesPerBurst_ * 2);
    setBuf(inputStream_, framesPerBurst_ * 2);

    r = inputStream_->requestStart();
    if (r != oboe::Result::OK) {
        LOGE("Failed to start input: %s", oboe::convertToText(r));
        closeStreams();
        return false;
    }
    r = outputStream_->requestStart();
    if (r != oboe::Result::OK) {
        LOGE("Failed to start output: %s", oboe::convertToText(r));
        closeStreams();
        return false;
    }

    LOGI("Audio started. sr=%d ch=%d burst=%d inDev=%d outDev=%d",
         sampleRate_.load(), channelCount_.load(), framesPerBurst_.load(),
         inputStream_->getDeviceId(), outputStream_->getDeviceId());
    return true;
}

void AudioEngine::closeStreams() {
    if (outputStream_) {
        outputStream_->requestStop();
        outputStream_->close();
        outputStream_.reset();
    }
    if (inputStream_) {
        inputStream_->requestStop();
        inputStream_->close();
        inputStream_.reset();
    }
    inputScratch_.reset();
    inputReadScratch_.reset();
    scratchFrames_ = 0;
}

void AudioEngine::tapRecordPlayOverdub() { loop_.onTapRecordPlayOverdub(); }
void AudioEngine::tapStop() { loop_.onStop(); }
void AudioEngine::tapClear() { loop_.onClear(); }
void AudioEngine::tapUndoRedo() { loop_.onUndoRedo(); }

void AudioEngine::setInputGain(float gain) {
    if (!std::isfinite(gain)) gain = 1.0f;
    inputGain_.store(std::clamp(gain, 0.0f, 4.0f), std::memory_order_relaxed);
}

void AudioEngine::setOutputVolume(float volume) {
    if (!std::isfinite(volume)) volume = 1.0f;
    outputVolume_.store(std::clamp(volume, 0.0f, 2.0f), std::memory_order_relaxed);
}
LoopState AudioEngine::state() const { return loop_.state(); }
int64_t AudioEngine::loopLengthFrames() const { return loop_.loopLengthFrames(); }
int64_t AudioEngine::playPositionFrames() const { return loop_.playPositionFrames(); }
bool AudioEngine::hasUndo() const { return loop_.hasUndo(); }

oboe::DataCallbackResult AudioEngine::onAudioReady(oboe::AudioStream * /*oboeStream*/,
                                                   void *audioData,
                                                   int32_t numFrames) {
    auto *out = static_cast<float *>(audioData);
    const int32_t outCh = channelCount_;
    const int32_t inCh = inputChannelCount_;
    const float inGain = inputGain_.load(std::memory_order_relaxed);
    const float outVol = outputVolume_.load(std::memory_order_relaxed);

    // Ensure scratch is big enough.
    if (numFrames > scratchFrames_) {
        std::fill(out, out + static_cast<size_t>(numFrames) * outCh, 0.0f);
        return oboe::DataCallbackResult::Continue;
    }

    // Read input (non-blocking). If not enough frames, we still run the looper with what we have.
    int32_t framesRead = 0;
    if (inputStream_) {
        auto res = inputStream_->read(inputReadScratch_.get(), numFrames, 0 /*timeout ns*/);
        if (res) {
            framesRead = res.value();
            if (framesRead < 0) framesRead = 0;
        } else {
            framesRead = 0;
        }
    }

    // Convert input to output channel count and zero-fill missing frames.
    for (int32_t i = 0; i < numFrames; ++i) {
        for (int32_t c = 0; c < outCh; ++c) {
            float sample = 0.0f;
            if (i < framesRead) {
                if (inCh == outCh) {
                    sample = inputReadScratch_[static_cast<size_t>(i) * inCh + c];
                } else if (inCh == 1) {
                    sample = inputReadScratch_[static_cast<size_t>(i) * inCh];
                } else {
                    // Downmix: take first channel for simplicity.
                    sample = inputReadScratch_[static_cast<size_t>(i) * inCh + std::min(c, inCh - 1)];
                }
            }
            inputScratch_[static_cast<size_t>(i) * outCh + c] = sample * inGain;
        }
    }

    loop_.process(inputScratch_.get(), out, numFrames);

    if (outVol != 1.0f) {
        const size_t total = static_cast<size_t>(numFrames) * static_cast<size_t>(outCh);
        for (size_t i = 0; i < total; ++i) out[i] *= outVol;
    }
    return oboe::DataCallbackResult::Continue;
}

void AudioEngine::onErrorAfterClose(oboe::AudioStream *oboeStream, oboe::Result error) {
    LOGE("Stream error after close: %s", oboe::convertToText(error));
    if (error == oboe::Result::ErrorDisconnected) {
        // Device (USB) disconnected or changed. Restart on default route.
        // Note: restart locks mutex; callback is on its own thread but stream is already closed.
        // We must not call into the same closed stream. Schedule restart by spawning a thread.
        // Simple approach: detach a thread that restarts.
        std::thread([this]() {
            restart(oboe::kUnspecified, oboe::kUnspecified);
        }).detach();
    }
}
