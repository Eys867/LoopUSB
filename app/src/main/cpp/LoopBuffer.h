#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <cmath>

enum class LoopState : int32_t {
    Empty = 0,
    Recording = 1,
    Playing = 2,
    Overdubbing = 3,
    Stopped = 4
};

// Single-track looper buffer.
// Audio is interleaved float frames (channelCount samples per frame).
class LoopBuffer {
public:
    void configure(int32_t sampleRate, int32_t channelCount, int32_t maxSeconds) {
        sampleRate_ = sampleRate;
        channelCount_ = channelCount;
        maxFrames_ = sampleRate * maxSeconds;
        buffer_.assign(static_cast<size_t>(maxFrames_) * channelCount_, 0.0f);
        undoBuffer_.assign(static_cast<size_t>(maxFrames_) * channelCount_, 0.0f);
        reset();
    }

    void reset() {
        std::fill(buffer_.begin(), buffer_.end(), 0.0f);
        std::fill(undoBuffer_.begin(), undoBuffer_.end(), 0.0f);
        writePos_ = 0;
        playPos_ = 0;
        loopLength_ = 0;
        hasUndo_ = false;
        hasRedo_ = false;
        state_.store(LoopState::Empty, std::memory_order_release);
    }

    LoopState state() const { return state_.load(std::memory_order_acquire); }
    int64_t loopLengthFrames() const { return loopLength_; }
    int64_t playPositionFrames() const { return playPos_; }
    bool hasUndo() const { return hasUndo_; }

    // Main transport control. Called from UI thread, atomics make state visible to audio thread.
    void onTapRecordPlayOverdub() {
        auto s = state();
        if (s == LoopState::Empty || s == LoopState::Stopped) {
            if (loopLength_ == 0) {
                // Fresh recording: start from zero.
                writePos_ = 0;
                playPos_ = 0;
                state_.store(LoopState::Recording, std::memory_order_release);
            } else {
                // Had content, was stopped: resume playback.
                playPos_ = 0;
                state_.store(LoopState::Playing, std::memory_order_release);
            }
        } else if (s == LoopState::Recording) {
            // Finalize first loop length.
            loopLength_ = writePos_;
            if (loopLength_ <= 0) {
                reset();
                return;
            }
            applyEdgeFades(buffer_.data(), loopLength_);
            playPos_ = 0;
            hasUndo_ = false;
            hasRedo_ = false;
            state_.store(LoopState::Playing, std::memory_order_release);
        } else if (s == LoopState::Playing) {
            // Start overdub: snapshot for undo.
            snapshotUndo();
            overdubStartPos_ = playPos_;
            overdubWrapped_ = false;
            state_.store(LoopState::Overdubbing, std::memory_order_release);
        } else if (s == LoopState::Overdubbing) {
            // Finish overdub layer.
            applyEdgeFades(buffer_.data(), loopLength_);
            state_.store(LoopState::Playing, std::memory_order_release);
        }
    }

    void onStop() {
        auto s = state();
        if (s == LoopState::Recording) {
            // Treat stop during first recording as finalize+stop.
            loopLength_ = writePos_;
            if (loopLength_ > 0) applyEdgeFades(buffer_.data(), loopLength_);
        }
        if (s == LoopState::Overdubbing) {
            applyEdgeFades(buffer_.data(), loopLength_);
        }
        playPos_ = 0;
        if (loopLength_ > 0) {
            state_.store(LoopState::Stopped, std::memory_order_release);
        } else {
            state_.store(LoopState::Empty, std::memory_order_release);
        }
    }

    void onClear() {
        reset();
    }

    void onUndoRedo() {
        auto s = state();
        if (s == LoopState::Recording || s == LoopState::Empty) return;
        if (loopLength_ <= 0) return;
        if (hasUndo_) {
            // Swap buffer and undoBuffer.
            swapBuffers();
            hasUndo_ = false;
            hasRedo_ = true;
        } else if (hasRedo_) {
            swapBuffers();
            hasRedo_ = false;
            hasUndo_ = true;
        }
    }

    // Called from audio callback. input and output are interleaved float frames.
    // numFrames is frame count (not samples).
    void process(const float* input, float* output, int32_t numFrames) {
        const auto s = state_.load(std::memory_order_acquire);
        const int32_t ch = channelCount_;

        if (s == LoopState::Empty) {
            // Pass-through for monitoring.
            copyInterleaved(input, output, numFrames, ch);
            return;
        }

        if (s == LoopState::Recording) {
            for (int32_t i = 0; i < numFrames; ++i) {
                if (writePos_ < maxFrames_) {
                    for (int32_t c = 0; c < ch; ++c) {
                        float in = input ? input[i * ch + c] : 0.0f;
                        buffer_[static_cast<size_t>(writePos_) * ch + c] = in;
                        output[i * ch + c] = in; // monitor
                    }
                    ++writePos_;
                } else {
                    // Buffer full: auto-finalize.
                    loopLength_ = maxFrames_;
                    applyEdgeFades(buffer_.data(), loopLength_);
                    playPos_ = 0;
                    state_.store(LoopState::Playing, std::memory_order_release);
                    // Render remaining as playback.
                    renderPlayback(input, output, i, numFrames);
                    return;
                }
            }
            return;
        }

        if (s == LoopState::Stopped) {
            // Silent output but keep monitoring input quietly? For guitar we pass through.
            copyInterleaved(input, output, numFrames, ch);
            return;
        }

        // Playing or Overdubbing.
        for (int32_t i = 0; i < numFrames; ++i) {
            if (loopLength_ <= 0) {
                for (int32_t c = 0; c < ch; ++c) output[i * ch + c] = 0.0f;
                continue;
            }
            const size_t idx = static_cast<size_t>(playPos_) * ch;
            for (int32_t c = 0; c < ch; ++c) {
                float in = input ? input[i * ch + c] : 0.0f;
                float loopSample = buffer_[idx + c];
                float mixed = loopSample + in;
                if (s == LoopState::Overdubbing) {
                    // Store unclipped sum in float buffer; clipping is applied on output.
                    // This preserves headroom across layers better than clipping in-place.
                    buffer_[idx + c] = mixed;
                }
                output[i * ch + c] = softClip(mixed);
            }
            playPos_++;
            if (playPos_ >= loopLength_) {
                playPos_ = 0;
            }
        }
    }

private:
    static float softClip(float x) {
        // Fast soft clip: keeps signal in [-1.5, 1.5] range mapped smoothly to [-1,1].
        const float a = std::fabs(x);
        if (a <= 1.0f) return x;
        return std::copysign(1.0f - (1.0f / ((a - 1.0f) * 2.0f + 2.0f)), x);
    }

    static void copyInterleaved(const float* in, float* out, int32_t frames, int32_t ch) {
        const int32_t n = frames * ch;
        if (in) {
            for (int32_t i = 0; i < n; ++i) out[i] = in[i];
        } else {
            for (int32_t i = 0; i < n; ++i) out[i] = 0.0f;
        }
    }

    void renderPlayback(const float* input, float* output, int32_t startFrame, int32_t numFrames) {
        const int32_t ch = channelCount_;
        for (int32_t i = startFrame; i < numFrames; ++i) {
            const size_t idx = static_cast<size_t>(playPos_) * ch;
            for (int32_t c = 0; c < ch; ++c) {
                float in = input ? input[i * ch + c] : 0.0f;
                float loopSample = (loopLength_ > 0) ? buffer_[idx + c] : 0.0f;
                output[i * ch + c] = softClip(loopSample + in);
            }
            if (loopLength_ > 0) {
                playPos_++;
                if (playPos_ >= loopLength_) playPos_ = 0;
            }
        }
    }

    void snapshotUndo() {
        if (loopLength_ <= 0) return;
        const size_t n = static_cast<size_t>(loopLength_) * channelCount_;
        std::copy(buffer_.begin(), buffer_.begin() + n, undoBuffer_.begin());
        hasUndo_ = true;
        hasRedo_ = false;
    }

    void swapBuffers() {
        const size_t n = static_cast<size_t>(loopLength_) * channelCount_;
        for (size_t i = 0; i < n; ++i) std::swap(buffer_[i], undoBuffer_[i]);
    }

    void applyEdgeFades(float* data, int64_t lengthFrames) {
        // Small fade at start and end to reduce clicks at loop seam.
        const int32_t fadeFrames = std::min<int32_t>(256, static_cast<int32_t>(lengthFrames / 10));
        if (fadeFrames <= 1) return;
        for (int32_t i = 0; i < fadeFrames; ++i) {
            float gIn = static_cast<float>(i) / static_cast<float>(fadeFrames);
            float gOut = static_cast<float>(fadeFrames - 1 - i) / static_cast<float>(fadeFrames);
            for (int32_t c = 0; c < channelCount_; ++c) {
                data[static_cast<size_t>(i) * channelCount_ + c] *= gIn;
                size_t endIdx = static_cast<size_t>(lengthFrames - 1 - i) * channelCount_ + c;
                data[endIdx] *= gOut;
            }
        }
    }

    std::vector<float> buffer_;
    std::vector<float> undoBuffer_;
    int32_t sampleRate_ = 48000;
    int32_t channelCount_ = 2;
    int64_t maxFrames_ = 0;
    int64_t writePos_ = 0;
    int64_t playPos_ = 0;
    int64_t loopLength_ = 0;
    int64_t overdubStartPos_ = 0;
    bool overdubWrapped_ = false;
    bool hasUndo_ = false;
    bool hasRedo_ = false;
    std::atomic<LoopState> state_{LoopState::Empty};
};
