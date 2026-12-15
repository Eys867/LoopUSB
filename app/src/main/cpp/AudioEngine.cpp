#include "AudioEngine.h"
#include <android/log.h>
#include <algorithm>
#include <cmath>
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
        oboe::AudioStreamBuilder fallback = outBuilder;
        fallback.setSharingMode(oboe::SharingMode::Shared);
        r = fallback.openStream(outputStream_);
        if (r != oboe::Result::OK || outputStream_ == nullptr) {
            LOGE("Failed to open output stream (shared fallback): %s", oboe::convertToText(r));
            return false;
        }
    }

    sampleRate_ = outputStream_->getSampleRate();
    channelCount_ = outputStream_->getChannelCount();
    int32_t burst = outputStream_->getFramesPerBurst();
    if (burst > 0) framesPerBurst_ = burst;

    // 4 tracks * 10 minutes max each.
    looper_.configure(sampleRate_, channelCount_, 10 * 60);

    oboe::AudioStreamBuilder inBuilder;
    inBuilder.setDirection(oboe::Direction::Input)
            ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
            ->setSharingMode(oboe::SharingMode::Exclusive)
            ->setFormat(oboe::AudioFormat::Float)
            ->setChannelCount(channelCount_)
            ->setSampleRate(sampleRate_)
            ->setInputPreset(oboe::InputPreset::VoiceRecognition)
            ->setSampleRateConversionQuality(oboe::SampleRateConversionQuality::Medium);

    if (inputDeviceId != oboe::kUnspecified) {
        inBuilder.setDeviceId(inputDeviceId);
    }

    r = inBuilder.openStream(inputStream_);
    if (r != oboe::Result::OK || inputStream_ == nullptr) {
        LOGE("Failed to open input stream: %s", oboe::convertToText(r));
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

    int32_t capacity = std::max(framesPerBurst_ * 4, 1024);
    scratchFrames_ = capacity;
    inputReadScratch_ = std::make_unique<float[]>((size_t)capacity * (size_t)inputChannelCount_);
    inputScratch_ = std::make_unique<float[]>((size_t)capacity * (size_t)channelCount_);

    auto setBuf = [](const std::shared_ptr<oboe::AudioStream>& s, int32_t frames) {
        if (!s) return;
        auto res = s->setBufferSizeInFrames(frames);
        if (!res) {
            LOGI("setBufferSizeInFrames failed: %s", oboe::convertToText(res.error()));
        } else {
            LOGI("Buffer size set to %d", res.value());
        }
    };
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

    LOGI("Audio started. sr=%d ch=%d inCh=%d burst=%d inDev=%d outDev=%d",
         sampleRate_.load(), channelCount_.load(), inputChannelCount_.load(), framesPerBurst_.load(),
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

void AudioEngine::selectTrack(int index) { looper_.selectTrack(index); }
void AudioEngine::toggleRecord(int index) { looper_.toggleRecord(index); }
void AudioEngine::toggleLoop(int index) { looper_.toggleLoop(index); }
void AudioEngine::clearTrack(int index) { looper_.clearTrack(index); }
void AudioEngine::trimTrack(int index) { looper_.trimTrack(index); }
void AudioEngine::toggleMute(int index) { looper_.toggleMute(index); }
void AudioEngine::toggleSolo(int index) { looper_.toggleSolo(index); }
void AudioEngine::stopAll() { looper_.stopAll(); }

void AudioEngine::setInputGain(float gain) {
    if (!std::isfinite(gain)) gain = 1.0f;
    inputGain_.store(std::clamp(gain, 0.0f, 4.0f), std::memory_order_relaxed);
}

void AudioEngine::setOutputVolume(float volume) {
    if (!std::isfinite(volume)) volume = 1.0f;
    outputVolume_.store(std::clamp(volume, 0.0f, 2.0f), std::memory_order_relaxed);
}

void AudioEngine::setOutputMuted(bool muted) {
    looper_.setOutputMuted(muted);
}

void AudioEngine::setInputMonitorEnabled(bool enabled) {
    looper_.setInputMonitor(enabled);
}

oboe::DataCallbackResult AudioEngine::onAudioReady(oboe::AudioStream * /*oboeStream*/,
                                                   void *audioData,
                                                   int32_t numFrames) {
    auto *out = static_cast<float *>(audioData);
    const int32_t outCh = channelCount_;
    const int32_t inCh = inputChannelCount_;
    const float inGain = inputGain_.load(std::memory_order_relaxed);
    const float outVol = outputVolume_.load(std::memory_order_relaxed);

    if (numFrames > scratchFrames_) {
        std::fill(out, out + static_cast<size_t>(numFrames) * (size_t)outCh, 0.0f);
        return oboe::DataCallbackResult::Continue;
    }

    int32_t framesRead = 0;
    if (inputStream_) {
        auto res = inputStream_->read(inputReadScratch_.get(), numFrames, 0);
        if (res) {
            framesRead = res.value();
            if (framesRead < 0) framesRead = 0;
        }
    }

    for (int32_t i = 0; i < numFrames; ++i) {
        for (int32_t c = 0; c < outCh; ++c) {
            float sample = 0.0f;
            if (i < framesRead) {
                if (inCh == outCh) {
                    sample = inputReadScratch_[(size_t)i * (size_t)inCh + (size_t)c];
                } else if (inCh == 1) {
                    sample = inputReadScratch_[(size_t)i * (size_t)inCh];
                } else {
                    sample = inputReadScratch_[(size_t)i * (size_t)inCh + (size_t)std::min(c, inCh - 1)];
                }
            }
            // IMPORTANT: when no input frames were read, sample stays 0.0f.
            // This avoids feeding stale garbage into the looper/output.
            inputScratch_[(size_t)i * (size_t)outCh + (size_t)c] = sample * inGain;
        }
    }

    looper_.process(inputScratch_.get(), out, numFrames);

    if (outVol != 1.0f) {
        const size_t total = (size_t)numFrames * (size_t)outCh;
        for (size_t i = 0; i < total; ++i) out[i] *= outVol;
    }
    return oboe::DataCallbackResult::Continue;
}

void AudioEngine::onErrorAfterClose(oboe::AudioStream *oboeStream, oboe::Result error) {
    LOGE("Stream error after close: %s", oboe::convertToText(error));
    if (error == oboe::Result::ErrorDisconnected) {
        std::thread([this]() {
            restart(oboe::kUnspecified, oboe::kUnspecified);
        }).detach();
    }
    (void)oboeStream;
}
