// 40_groove_io.h  Pattern text codec, Standard MIDI File export, live MIDI-out note tracker,
// parameter smoother, SPSC latest-value mailbox. C++17, no JUCE. Written from scratch.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace gio {

//======================= Pattern =======================
struct Step {                       // one 16th
    bool    on = false;
    uint8_t accent = 1;             // 0 soft, 1 normal, 2 strong
    uint8_t gatePct = 60;           // 5..100 % of the slot
    int8_t  semis = 0;              // offset from root, -24..24
    uint8_t roll = 1;               // 1, 2 (32nds), 3 (16th in 3)
    bool operator== (const Step& o) const {
        return on == o.on && (! on || (accent == o.accent && gatePct == o.gatePct && semis == o.semis && roll == o.roll));
    }
};
struct Bar {
    uint16_t kick = 0x1111;         // bit n = step n
    std::array<Step, 16> bass {};
    bool operator== (const Bar& o) const { return kick == o.kick && bass == o.bass; }
};

// Text form of one bar: "1:1111:----,a60+0x1,..."; version first, kick mask in hex, 16 comma-separated steps.
inline std::string encode (const Bar& b) {
    char t[32]; std::snprintf (t, sizeof t, "1:%04x:", b.kick); std::string s = t;
    for (int i = 0; i < 16; ++i) {
        if (i) s += ',';
        const auto& n = b.bass[(size_t) i];
        if (! n.on) { s += '-'; continue; }
        std::snprintf (t, sizeof t, "%c%d%+dx%d", 'a' + n.accent, n.gatePct, n.semis, n.roll); s += t;
    }
    return s;
}
// Strict: returns false and leaves `out` untouched on anything malformed or out of range.
inline bool decode (const std::string& s, Bar& out) {
    Bar b; unsigned k = 0; int used = 0;
    if (s.size() > 512 || std::sscanf (s.c_str(), "1:%4x:%n", &k, &used) != 1 || used == 0) return false;
    b.kick = (uint16_t) k;
    size_t p = (size_t) used;
    for (int i = 0; i < 16; ++i) {
        const size_t e = i < 15 ? s.find (',', p) : s.size();
        if (e == std::string::npos) return false;
        const std::string f = s.substr (p, e - p); p = e + 1;
        if (f == "-") continue;
        char a = 0; int g = 0, st = 0, r = 0, n = 0;
        if (f.size() > 16 || std::sscanf (f.c_str(), "%c%3d%4dx%2d%n", &a, &g, &st, &r, &n) != 4 || (size_t) n != f.size()) return false;
        if (a < 'a' || a > 'c' || g < 5 || g > 100 || st < -24 || st > 24 || r < 1 || r > 3) return false;
        b.bass[(size_t) i] = { true, (uint8_t) (a - 'a'), (uint8_t) g, (int8_t) st, (uint8_t) r };
    }
    out = b; return true;
}

//======================= MIDI notes =======================
struct ExportOptions {
    int  rootNote = 30;             // F#1 = 46.25 Hz (C4 = 60 = 261.6 Hz)
    int  kickNote = 36;
    bool kickAtRoot = false;        // true: kick track uses the kick's tuned note
    int  kickChannel = 0, bassChannel = 1;          // zero-based
    std::array<uint8_t, 3> velocity { 70, 100, 120 };
    double bpm = 150.0;             // used for ms offsets and, if enabled, the tempo event
    double bassOffsetMs = 0.0;      // fixed lane offset
    bool writeTempo = false;
};
constexpr int kPPQ = 960, kStep = kPPQ / 4, kBar = kPPQ * 4;   // 16th 240, 32nd 120, 16th/3 80: all exact

struct Note { int on, off; uint8_t ch, key, vel; };

inline std::vector<Note> notesFor (const std::vector<Bar>& bars, const ExportOptions& o, bool kickLane) {
    std::vector<Note> v;
    const int total = (int) bars.size() * kBar;
    const int ofs = kickLane ? 0 : (int) std::lround (o.bassOffsetMs * o.bpm * kPPQ / 60000.0);
    auto add = [&] (int on, int len, int ch, int key, int vel) {
        on = std::clamp (on, 0, total - 1);
        v.push_back ({ on, std::clamp (on + std::max (1, len), on + 1, total), (uint8_t) ch, (uint8_t) std::clamp (key, 0, 127), (uint8_t) vel });
    };
    for (size_t b = 0; b < bars.size(); ++b)
        for (int i = 0; i < 16; ++i) {
            const int t = (int) b * kBar + i * kStep;
            if (kickLane) {
                if (bars[b].kick >> i & 1) add (t, kStep / 2, o.kickChannel, o.kickAtRoot ? o.rootNote : o.kickNote, 110);
            } else if (const auto& n = bars[b].bass[(size_t) i]; n.on)
                for (int r = 0; r < n.roll; ++r) {
                    const int slot = kStep / n.roll;
                    add (t + ofs + r * slot, slot * n.gatePct / 100, o.bassChannel, o.rootNote + n.semis, o.velocity[n.accent]);
                }
        }
    std::stable_sort (v.begin(), v.end(), [] (const Note& a, const Note& b) { return a.on < b.on; });
    for (size_t i = 1; i < v.size(); ++i)              // monophonic lane: never overlap the next onset
        v[i - 1].off = std::max (v[i - 1].on + 1, std::min (v[i - 1].off, v[i].on));
    return v;
}

//======================= SMF writer =======================
namespace detail {
    using Bytes = std::vector<uint8_t>;
    inline void be (Bytes& b, uint32_t v, int n) { for (int s = (n - 1) * 8; s >= 0; s -= 8) b.push_back ((uint8_t) (v >> s)); }
    inline void varlen (Bytes& b, uint32_t v) {
        uint8_t tmp[5]; int n = 0;
        do { tmp[n++] = (uint8_t) (v & 0x7f); v >>= 7; } while (v);
        while (n--) b.push_back ((uint8_t) (tmp[n] | (n ? 0x80 : 0)));
    }
    inline void meta (Bytes& b, uint8_t type, const std::string& d) {
        varlen (b, 0); b.push_back (0xff); b.push_back (type); varlen (b, (uint32_t) d.size()); b.insert (b.end(), d.begin(), d.end());
    }
    inline void chunk (Bytes& out, const Bytes& body) {
        for (char c : { 'M', 'T', 'r', 'k' }) out.push_back ((uint8_t) c);
        be (out, (uint32_t) body.size(), 4); out.insert (out.end(), body.begin(), body.end());
    }
    inline Bytes track (const std::vector<Note>& notes, const std::string& name, int total, const std::string& tempo) {
        struct E { int t; int order; uint8_t s, k, v; };
        std::vector<E> ev;
        for (auto& n : notes) {
            ev.push_back ({ n.on,  1, (uint8_t) (0x90 | n.ch), n.key, n.vel });
            ev.push_back ({ n.off, 0, (uint8_t) (0x80 | n.ch), n.key, 0 });       // off before on at equal ticks
        }
        std::stable_sort (ev.begin(), ev.end(), [] (const E& a, const E& b) { return a.t != b.t ? a.t < b.t : a.order < b.order; });
        Bytes b; meta (b, 0x03, name); meta (b, 0x58, std::string ("\x04\x02\x18\x08", 4));
        if (! tempo.empty()) meta (b, 0x51, tempo);
        int last = 0;
        for (auto& e : ev) { varlen (b, (uint32_t) (e.t - last)); last = e.t; b.insert (b.end(), { e.s, e.k, e.v }); }   // no running status
        varlen (b, (uint32_t) (total - last)); b.insert (b.end(), { 0xff, 0x2f, 0x00 });   // end of track AT the loop end
        return b;
    }
}
enum class Lanes { both, kick, bass };

// `both` gives a format 1 file with two tracks; one lane gives format 0 (single clip in every host).
inline std::vector<uint8_t> writeSmf (const std::vector<Bar>& bars, const ExportOptions& o, Lanes lanes) {
    using namespace detail;
    std::string tempo;
    if (o.writeTempo) { const auto us = (uint32_t) std::lround (6.0e7 / o.bpm); for (int s : { 16, 8, 0 }) tempo.push_back ((char) (us >> s & 0xff)); }
    const int total = (int) bars.size() * kBar;
    std::vector<uint8_t> f;
    for (char c : { 'M', 'T', 'h', 'd' }) f.push_back ((uint8_t) c);
    be (f, 6, 4); be (f, lanes == Lanes::both ? 1 : 0, 2); be (f, lanes == Lanes::both ? 2 : 1, 2); be (f, kPPQ, 2);
    if (lanes != Lanes::bass) { chunk (f, track (notesFor (bars, o, true), "Kick", total, tempo)); tempo.clear(); }
    if (lanes != Lanes::kick)   chunk (f, track (notesFor (bars, o, false), "Bass", total, tempo));
    return f;
}

//======================= Live MIDI out =======================
// One per lane. Guarantees every note-on gets its note-off across blocks, loops, stop and bypass.
// emit(offset, status, key, velocity)
class NoteTracker {
public:
    template <class Emit> void noteOn (int offset, int lengthSamples, int ch, int key, int vel, Emit&& emit) {
        release (offset, emit);                                        // off before the new on
        emit (offset, 0x90 | ch, key, vel); ch_ = ch; key_ = key; left_ = offset + std::max (1, lengthSamples);
    }
    // Call before each noteOn (limit = its offset), then once at block end (limit = numSamples).
    template <class Emit> void flushUntil (int limit, Emit&& emit) { if (key_ >= 0 && left_ < limit) release (left_, emit); }
    void endBlock (int numSamples) { if (key_ >= 0) left_ -= numSamples; }
    template <class Emit> void release (int offset, Emit&& emit) { if (key_ >= 0) { emit (offset, 0x80 | ch_, key_, 0); key_ = -1; } }
    bool active() const { return key_ >= 0; }
private:
    int ch_ = 0, key_ = -1, left_ = 0;
};

//======================= Smoother =======================
// Linear ramp to a target; retargeting restarts from the current value, so it is always continuous.
class Ramp {
public:
    void prepare (double sr, double ms) { len_ = std::max (1, (int) std::lround (sr * ms * 0.001)); snap (target_); }
    void snap (float v) { cur_ = target_ = v; left_ = 0; }                    // after state load, prepare, transport start
    void set (float v) { if (v == target_ || ! std::isfinite (v)) return; target_ = v; left_ = len_; inc_ = (v - cur_) / (float) len_; }
    float next() { if (left_ == 0) return target_; if (--left_ == 0) cur_ = target_; else cur_ += inc_; return cur_; }
    bool moving() const { return left_ > 0; }
private:
    float cur_ = 0, target_ = 0, inc_ = 0; int len_ = 1, left_ = 0;
};

//======================= Latest-value mailbox =======================
// Message thread publishes whole structs; audio thread picks up the newest. Wait-free, one writer, one reader.
// If several threads may write (state load + UI), guard publish() with a mutex on the writer side only.
template <class T> class Mailbox {
public:
    void publish (const T& v) { buf_[w_] = v; w_ = mid_.exchange (w_ | 4u, std::memory_order_acq_rel) & 3u; }
    bool fetch() { if (! (mid_.load (std::memory_order_relaxed) & 4u)) return false; r_ = mid_.exchange (r_, std::memory_order_acq_rel) & 3u; return true; }
    const T& get() const { return buf_[r_]; }
private:
    std::array<T, 3> buf_ {}; unsigned w_ = 0, r_ = 2; std::atomic<unsigned> mid_ { 1u };
};
} // namespace gio
