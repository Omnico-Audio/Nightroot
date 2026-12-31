// 46_scope.h  Kick-locked beat scope: audio thread bins stems into min/max columns, UI reads whole frames.
// C++17, no JUCE, no allocation, wait-free. Needs 40_groove_io.h (Mailbox).
#pragma once
#include "Mailbox.h"
namespace scope {
constexpr int kCols = 768;
struct MinMax { float lo = 0, hi = 0; };
struct Frame {                                   // one beat, starting exactly at a beat line
    std::array<MinMax, kCols> kick {}, bass {}, sum {};
    double beatMs = 0;
    float  kickEndMs = -1, firstBassMs = -1;     // from the solver, not measured; -1 = none in this beat
    float  lossDb = 0;                           // worst sub level lost to phase in this beat (21/29), <= 0
    uint32_t serial = 0;
};
class Capture {
public:
    // Call at each beat's first sample, also when the kick is muted: the picture then shows the hole.
    void beginBeat (double beatSamples, double sampleRate, float kickEndMs, float firstBassMs, float lossDb) noexcept {
        finish();
        cur_ = Frame {}; pos_ = 0; open_ = true; dirty_ = -1;
        step_ = kCols / std::max (1.0, beatSamples);
        cur_.beatMs = 1000.0 * beatSamples / sampleRate;
        cur_.kickEndMs = kickEndMs; cur_.firstBassMs = firstBassMs; cur_.lossDb = lossDb;
    }
    void push (const float* kick, const float* bass, int n) noexcept {
        if (! open_) return;
        for (int i = 0; i < n; ++i, ++pos_) {
            const int c = (int) ((double) pos_ * step_);
            if (c >= kCols) { finish(); return; }
            const float k = kick[i], b = bass[i], s = k + b;
            if (c != dirty_) {                   // a column can be skipped only if a beat has < kCols samples
                for (int j = dirty_ + 1; j <= c; ++j) { cur_.kick[(size_t) j] = {k, k}; cur_.bass[(size_t) j] = {b, b}; cur_.sum[(size_t) j] = {s, s}; }
                dirty_ = c;
            } else { grow (cur_.kick[(size_t) c], k); grow (cur_.bass[(size_t) c], b); grow (cur_.sum[(size_t) c], s); }
        }
    }
    void abort() noexcept { open_ = false; }     // jump or stop: drop the partial beat, keep the old picture
    // UI thread, once per display refresh. True if there is a new picture to draw.
    bool fetch() noexcept { return box_.fetch(); }
    const Frame& frame() const noexcept { return box_.get(); }
private:
    static void grow (MinMax& m, float v) noexcept { if (v < m.lo) m.lo = v; if (v > m.hi) m.hi = v; }
    void finish() noexcept { if (! open_) return; open_ = false; if (dirty_ < kCols / 2) return; cur_.serial = ++serial_; box_.publish (cur_); }
    Frame cur_ {}; gio::Mailbox<Frame> box_; double step_ = 0; int64_t pos_ = 0; int dirty_ = -1; uint32_t serial_ = 0; bool open_ = false;
};
} // namespace scope
