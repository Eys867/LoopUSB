#pragma once
#include <atomic>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <cmath>

enum class TrackState : int32_t {
    Empty = 0,
    Recording = 1,
    Playing = 2,
    Stopped = 3
};

struct Track {
    std::vector<float> buffer;
    std::atomic<int64_t> lengthFrames{0};
    std::atomic<int64_t> playPos{0};
    int64_t writePos = 0;
    std::atomic<int32_t> stateInt{(int32_t)TrackState::Empty};
    std::atomic<bool> muted{false};
    std::atomic<bool> solo{false};
    std::atomic<bool> loopEnabled{true};
    bool hasContent = false;

    TrackState state() const { return (TrackState)stateInt.load(std::memory_order_acquire); }
    void setState(TrackState s) { stateInt.store((int32_t)s, std::memory_order_release); }
};

// 4-track looper. Master loop length is defined by first recorded track.
class MultiTrackLooper {
public:
    static constexpr int kTrackCount = 4;

    void configure(int32_t sampleRate, int32_t channelCount, int32_t maxSeconds) {
        sampleRate_ = sampleRate;
        channelCount_ = channelCount;
        maxFrames_ = (int64_t)sampleRate * maxSeconds;
        tracks_.assign(kTrackCount, Track{});
        for (auto &t : tracks_) {
            t.buffer.assign((size_t)maxFrames_ * (size_t)channelCount_, 0.0f);
            resetTrackState(t);
        }
        masterLength_.store(0, std::memory_order_release);
        selectedTrack_.store(0, std::memory_order_release);
        globalPlayPos_.store(0, std::memory_order_release);
        outputMuted_.store(false, std::memory_order_release);
        inputMonitor_.store(false, std::memory_order_release);
    }

    void resetTrackState(Track &t) {
        std::fill(t.buffer.begin(), t.buffer.end(), 0.0f);
        t.lengthFrames.store(0, std::memory_order_release);
        t.playPos.store(0, std::memory_order_release);
        t.writePos = 0;
        t.setState(TrackState::Empty);
        t.muted.store(false, std::memory_order_release);
        t.solo.store(false, std::memory_order_release);
        t.loopEnabled.store(true, std::memory_order_release);
        t.hasContent = false;
    }

    int trackCount() const { return kTrackCount; }
    int selectedTrack() const { return selectedTrack_.load(std::memory_order_acquire); }
    void selectTrack(int idx) {
        if (idx < 0 || idx >= kTrackCount) return;
        selectedTrack_.store(idx, std::memory_order_release);
    }

    TrackState trackState(int idx) const {
        if (idx < 0 || idx >= kTrackCount) return TrackState::Empty;
        return tracks_[idx].state();
    }
    int64_t trackLength(int idx) const {
        if (idx < 0 || idx >= kTrackCount) return 0;
        return tracks_[idx].lengthFrames.load(std::memory_order_acquire);
    }
    bool trackMuted(int idx) const { return (idx>=0&&idx<kTrackCount) ? tracks_[idx].muted.load(std::memory_order_acquire) : false; }
    bool trackSolo(int idx) const { return (idx>=0&&idx<kTrackCount) ? tracks_[idx].solo.load(std::memory_order_acquire) : false; }
    bool trackLoopEnabled(int idx) const { return (idx>=0&&idx<kTrackCount) ? tracks_[idx].loopEnabled.load(std::memory_order_acquire) : true; }
    bool trackHasContent(int idx) const { return (idx>=0&&idx<kTrackCount) ? tracks_[idx].hasContent : false; }

    int64_t masterLengthFrames() const { return masterLength_.load(std::memory_order_acquire); }
    int64_t playPositionFrames() const { return globalPlayPos_.load(std::memory_order_acquire); }

    void setOutputMuted(bool m) { outputMuted_.store(m, std::memory_order_release); }
    bool outputMuted() const { return outputMuted_.load(std::memory_order_acquire); }
    void setInputMonitor(bool m) { inputMonitor_.store(m, std::memory_order_release); }
    bool inputMonitor() const { return inputMonitor_.load(std::memory_order_acquire); }

    void toggleRecord(int idx) {
        if (idx < 0 || idx >= kTrackCount) return;
        Track &t = tracks_[idx];
        auto s = t.state();
        const int64_t master = masterLength_.load(std::memory_order_acquire);

        if (s == TrackState::Recording) {
            finalizeRecording(t);
            return;
        }

        // Stop any other recording track first (one recording at a time).
        for (int i = 0; i < kTrackCount; ++i) {
            if (i == idx) continue;
            if (tracks_[i].state() == TrackState::Recording) finalizeRecording(tracks_[i]);
        }

        if (master <= 0) {
            // This track becomes master length source.
            std::fill(t.buffer.begin(), t.buffer.end(), 0.0f);
            t.lengthFrames.store(0, std::memory_order_release);
            t.playPos.store(0, std::memory_order_release);
            t.writePos = 0;
            t.hasContent = false;
            globalPlayPos_.store(0, std::memory_order_release);
            t.setState(TrackState::Recording);
        } else {
            // Record/overdub into this track aligned to master.
            if (!t.hasContent) {
                std::fill(t.buffer.begin(), t.buffer.end(), 0.0f);
                t.lengthFrames.store(master, std::memory_order_release);
            } else {
                if (t.lengthFrames.load(std::memory_order_acquire) != master) {
                    t.lengthFrames.store(master, std::memory_order_release);
                }
            }
            t.writePos = 0; // globalPlayPos drives alignment when master exists
            t.setState(TrackState::Recording);
        }
    }

    void toggleLoop(int idx) {
        if (idx < 0 || idx >= kTrackCount) return;
        Track &t = tracks_[idx];
        bool newVal = !t.loopEnabled.load(std::memory_order_acquire);
        t.loopEnabled.store(newVal, std::memory_order_release);
        if (newVal && t.state() == TrackState::Stopped && t.hasContent) {
            t.playPos.store(0, std::memory_order_release);
            t.setState(TrackState::Playing);
        }
    }

    void toggleMute(int idx) {
        if (idx < 0 || idx >= kTrackCount) return;
        tracks_[idx].muted.store(!tracks_[idx].muted.load(std::memory_order_acquire), std::memory_order_release);
    }

    void toggleSolo(int idx) {
        if (idx < 0 || idx >= kTrackCount) return;
        tracks_[idx].solo.store(!tracks_[idx].solo.load(std::memory_order_acquire), std::memory_order_release);
    }

    void clearTrack(int idx) {
        if (idx < 0 || idx >= kTrackCount) return;
        Track &t = tracks_[idx];
        const bool wasMasterDefiner = (masterLength_.load(std::memory_order_acquire) > 0 &&
                                       t.lengthFrames.load(std::memory_order_acquire) == masterLength_.load(std::memory_order_acquire) &&
                                       wasFirstMasterTrack(idx));
        std::fill(t.buffer.begin(), t.buffer.end(), 0.0f);
        t.lengthFrames.store(0, std::memory_order_release);
        t.playPos.store(0, std::memory_order_release);
        t.writePos = 0;
        t.setState(TrackState::Empty);
        t.hasContent = false;
        if (wasMasterDefiner) recomputeMasterLength();
        if (masterLength_.load(std::memory_order_acquire) <= 0) globalPlayPos_.store(0, std::memory_order_release);
    }

    void trimTrack(int idx) {
        if (idx < 0 || idx >= kTrackCount) return;
        Track &t = tracks_[idx];
        if (t.state() == TrackState::Recording) {
            finalizeRecording(t);
            return;
        }
        const int64_t master = masterLength_.load(std::memory_order_acquire);
        int64_t len = t.lengthFrames.load(std::memory_order_acquire);
        if (len <= 0 || master <= 0) return;
        if (len > master) {
            t.lengthFrames.store(master, std::memory_order_release);
            applyEdgeFades(t.buffer.data(), master);
            if (t.playPos.load(std::memory_order_acquire) >= master) t.playPos.store(0, std::memory_order_release);
        }
    }

    void stopAll() {
        for (int i = 0; i < kTrackCount; ++i) {
            Track &t = tracks_[i];
            if (t.state() == TrackState::Recording) finalizeRecording(t);
            if (t.state() == TrackState::Playing) t.setState(TrackState::Stopped);
            t.playPos.store(0, std::memory_order_release);
        }
        globalPlayPos_.store(0, std::memory_order_release);
    }

    void clearAll() {
        for (auto &t : tracks_) resetTrackState(t);
        masterLength_.store(0, std::memory_order_release);
        globalPlayPos_.store(0, std::memory_order_release);
    }

    void process(const float* input, float* output, int32_t numFrames) {
        const int32_t ch = channelCount_;
        const int64_t master = masterLength_.load(std::memory_order_relaxed);
        const bool outMuted = outputMuted_.load(std::memory_order_relaxed);
        const bool monitor = inputMonitor_.load(std::memory_order_relaxed);
        const bool anySolo = hasAnySolo();

        std::fill(output, output + (size_t)numFrames * (size_t)ch, 0.0f);

        for (int32_t i = 0; i < numFrames; ++i) {
            const int64_t gpos = globalPlayPos_.load(std::memory_order_relaxed);
            float mixL = 0.0f;
            float mixR = 0.0f;

            for (int ti = 0; ti < kTrackCount; ++ti) {
                Track &t = tracks_[ti];
                const auto s = t.state();

                if (s == TrackState::Recording) {
                    int64_t w = (master > 0) ? (gpos % std::max<int64_t>(1, master)) : t.writePos;
                    if (w < 0) w = 0;
                    if (w < maxFrames_) {
                        for (int32_t c = 0; c < ch; ++c) {
                            const float in = input ? input[(size_t)i * (size_t)ch + c] : 0.0f;
                            const size_t idx = (size_t)w * (size_t)ch + (size_t)c;
                            if (master > 0 && t.hasContent) {
                                t.buffer[idx] = t.buffer[idx] + in; // overdub
                            } else {
                                t.buffer[idx] = in;
                            }
                        }
                        // Monitor input while recording only when input monitor is enabled.
                        // Default OFF prevents mic->speaker feedback loops.
                        if (monitor && !outMuted) {
                            for (int32_t c = 0; c < ch; ++c) {
                                const float in = input ? input[(size_t)i * (size_t)ch + c] : 0.0f;
                                float existing = 0.0f;
                                if (master > 0 && t.hasContent) {
                                    existing = t.buffer[(size_t)w * (size_t)ch + (size_t)c] - in;
                                }
                                const float mon = in + existing;
                                if (c == 0) mixL += mon;
                                else if (c == 1) mixR += mon;
                                else mixL += mon;
                            }
                        }
                        if (master <= 0) {
                            t.writePos = w + 1;
                            if (t.writePos >= maxFrames_) {
                                t.writePos = maxFrames_;
                                t.lengthFrames.store(t.writePos, std::memory_order_release);
                                t.hasContent = t.writePos > 0;
                                applyEdgeFades(t.buffer.data(), t.writePos);
                                masterLength_.store(t.writePos, std::memory_order_release);
                                globalPlayPos_.store(0, std::memory_order_release);
                                t.playPos.store(0, std::memory_order_release);
                                t.setState(TrackState::Playing);
                            }
                        }
                    }
                    continue;
                }

                if (s != TrackState::Playing) continue;
                const int64_t len = t.lengthFrames.load(std::memory_order_relaxed);
                if (len <= 0 || !t.hasContent) continue;
                if (t.muted.load(std::memory_order_relaxed)) continue;
                if (anySolo && !t.solo.load(std::memory_order_relaxed)) continue;

                int64_t pos = (master > 0) ? (gpos % len) : t.playPos.load(std::memory_order_relaxed);
                if (pos >= len) {
                    if (t.loopEnabled.load(std::memory_order_relaxed) && len > 0) pos %= len;
                    else {
                        t.setState(TrackState::Stopped);
                        t.playPos.store(0, std::memory_order_relaxed);
                        continue;
                    }
                }

                const size_t base = (size_t)pos * (size_t)ch;
                if (ch == 1) {
                    mixL += t.buffer[base];
                } else {
                    mixL += t.buffer[base];
                    mixR += t.buffer[base + 1];
                    for (int32_t c = 2; c < ch; ++c) mixL += t.buffer[base + c];
                }

                if (master <= 0) {
                    int64_t next = pos + 1;
                    if (next >= len) {
                        if (t.loopEnabled.load(std::memory_order_relaxed)) next = 0;
                        else {
                            t.playPos.store(0, std::memory_order_release);
                            t.setState(TrackState::Stopped);
                            continue;
                        }
                    }
                    t.playPos.store(next, std::memory_order_relaxed);
                } else {
                    t.playPos.store(pos, std::memory_order_relaxed);
                }
            }

            // Optional input monitor. OFF by default to prevent speaker->mic feedback.
            if (monitor && !outMuted) {
                bool anyRecording = false;
                for (auto &t : tracks_) { if (t.state() == TrackState::Recording) { anyRecording = true; break; } }
                if (!anyRecording) {
                    for (int32_t c = 0; c < ch; ++c) {
                        const float in = input ? input[(size_t)i * (size_t)ch + c] : 0.0f;
                        if (c == 0) mixL += in;
                        else if (c == 1) mixR += in;
                        else mixL += in;
                    }
                }
            }

            if (outMuted) {
                for (int32_t c = 0; c < ch; ++c) output[(size_t)i * (size_t)ch + c] = 0.0f;
            } else {
                if (ch == 1) {
                    output[(size_t)i] = softClip(mixL);
                } else {
                    output[(size_t)i * (size_t)ch] = softClip(mixL);
                    output[(size_t)i * (size_t)ch + 1] = softClip(mixR);
                    for (int32_t c = 2; c < ch; ++c) output[(size_t)i * (size_t)ch + c] = softClip(mixL);
                }
            }

            const int64_t m = masterLength_.load(std::memory_order_relaxed);
            if (m > 0) {
                int64_t next = gpos + 1;
                if (next >= m) next = 0;
                globalPlayPos_.store(next, std::memory_order_relaxed);
            } else {
                bool anyRecordingMaster = false;
                for (auto &t : tracks_) {
                    if (t.state() == TrackState::Recording) { anyRecordingMaster = true; break; }
                }
                if (anyRecordingMaster) globalPlayPos_.store(gpos + 1, std::memory_order_relaxed);
                else globalPlayPos_.store(0, std::memory_order_relaxed);
            }
        }
    }

private:
    static float softClip(float x) {
        const float a = std::fabs(x);
        if (a <= 1.0f) return x;
        return std::copysign(1.0f - (1.0f / ((a - 1.0f) * 2.0f + 2.0f)), x);
    }

    bool hasAnySolo() const {
        for (const auto &t : tracks_) {
            if (t.solo.load(std::memory_order_acquire)) return true;
        }
        return false;
    }

    bool wasFirstMasterTrack(int idx) const {
        const int64_t master = masterLength_.load(std::memory_order_acquire);
        if (master <= 0) return false;
        for (int i = 0; i < kTrackCount; ++i) {
            if (i == idx) continue;
            if (tracks_[i].lengthFrames.load(std::memory_order_acquire) == master && tracks_[i].hasContent) return false;
        }
        return true;
    }

    void finalizeRecording(Track &t) {
        const int64_t master = masterLength_.load(std::memory_order_acquire);
        if (master <= 0) {
            int64_t len = t.writePos;
            if (len <= 0) {
                t.setState(TrackState::Empty);
                t.hasContent = false;
                t.lengthFrames.store(0, std::memory_order_release);
                globalPlayPos_.store(0, std::memory_order_release);
                return;
            }
            if (len > maxFrames_) len = maxFrames_;
            t.lengthFrames.store(len, std::memory_order_release);
            t.hasContent = true;
            applyEdgeFades(t.buffer.data(), len);
            masterLength_.store(len, std::memory_order_release);
            globalPlayPos_.store(0, std::memory_order_release);
            t.playPos.store(0, std::memory_order_release);
            t.setState(TrackState::Playing);
        } else {
            t.lengthFrames.store(master, std::memory_order_release);
            t.hasContent = true;
            applyEdgeFades(t.buffer.data(), master);
            t.playPos.store(globalPlayPos_.load(std::memory_order_acquire) % std::max<int64_t>(1, master), std::memory_order_release);
            t.setState(TrackState::Playing);
        }
    }

    void recomputeMasterLength() {
        int64_t newMaster = 0;
        for (auto &t : tracks_) {
            if (t.hasContent) {
                int64_t l = t.lengthFrames.load(std::memory_order_acquire);
                if (l > 0) { newMaster = l; break; }
            }
        }
        if (newMaster == 0) {
            for (auto &t : tracks_) {
                int64_t l = t.lengthFrames.load(std::memory_order_acquire);
                if (l > 0) { newMaster = l; break; }
            }
        }
        masterLength_.store(newMaster, std::memory_order_release);
        if (newMaster <= 0) {
            globalPlayPos_.store(0, std::memory_order_release);
        } else {
            for (auto &t : tracks_) {
                if (t.hasContent && t.lengthFrames.load(std::memory_order_acquire) != newMaster) {
                    if (t.lengthFrames.load(std::memory_order_acquire) > newMaster) {
                        t.lengthFrames.store(newMaster, std::memory_order_release);
                    }
                }
                if (t.playPos.load(std::memory_order_acquire) >= newMaster) t.playPos.store(0, std::memory_order_release);
            }
            if (globalPlayPos_.load(std::memory_order_acquire) >= newMaster) globalPlayPos_.store(0, std::memory_order_release);
        }
    }

    void applyEdgeFades(float* data, int64_t lengthFrames) {
        const int32_t fadeFrames = std::min<int32_t>(128, (int32_t)std::max<int64_t>(1, lengthFrames / 40));
        if (fadeFrames <= 1 || lengthFrames <= 1) return;
        const int32_t ch = channelCount_;
        for (int32_t i = 0; i < fadeFrames; ++i) {
            const float gIn = static_cast<float>(i) / static_cast<float>(fadeFrames);
            const float gOut = static_cast<float>(fadeFrames - 1 - i) / static_cast<float>(fadeFrames);
            for (int32_t c = 0; c < ch; ++c) {
                const size_t inIdx = (size_t)i * (size_t)ch + (size_t)c;
                const size_t outIdx = (size_t)(lengthFrames - 1 - i) * (size_t)ch + (size_t)c;
                data[inIdx] *= gIn;
                data[outIdx] *= gOut;
            }
        }
    }

    std::vector<Track> tracks_;
    int32_t sampleRate_ = 48000;
    int32_t channelCount_ = 2;
    int64_t maxFrames_ = 0;
    std::atomic<int64_t> masterLength_{0};
    std::atomic<int64_t> globalPlayPos_{0};
    std::atomic<int32_t> selectedTrack_{0};
    std::atomic<bool> outputMuted_{false};
    std::atomic<bool> inputMonitor_{false};
};

