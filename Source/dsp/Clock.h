// 36_clock.h - host-synchronised musical clock and exactly-once event scheduler.
// C++17, no JUCE, no allocation, no locks. Written from scratch for report 36.
// Musical positions are doubles in quarter notes ("ppq"). Grid unit: integer tick, 48 per quarter.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace psy
{
constexpr int kTicksPerBeat = 48;

// Plain copy of the PositionInfo fields that matter. Absent optional -> has... = false.
struct HostTime
{
    bool   playing = false;
    bool   hasPpq = false, hasBpm = false, hasLoop = false;
    double ppq = 0, bpm = 0, loopStart = 0, loopEnd = 0;   // hasLoop only if looping AND end > start
};

// A stretch of one block over which musical time is linear.
struct Segment { int start = 0, end = 0; double ppq = 0, beatsPerSample = 0; };

enum class Change { none, started, stopped, jumped };      // what voices must react to

class Clock
{
public:
    static constexpr int maxSegments = 8;
    Segment seg[maxSegments]; int numSegments = 0;
    Change  change = Change::none;
    bool    relocated = false;             // cursors must be re-placed (no fade implied)
    bool    looping = false; double loopStart = 0, loopEnd = 0;
    double  lateBeats = 0;                 // how late an onset may still be fired

    void prepare (double sampleRate) { sr = sampleRate; reset(); }
    void reset() { running = false; held = false; numSegments = 0; }

    void process (const HostTime& h, int n)
    {
        numSegments = 0; change = Change::none; relocated = false;
        if (n <= 0) return;                                    // parameter flush: touch nothing

        if (h.hasBpm && h.bpm >= 20.0 && h.bpm <= 999.0) bpm = h.bpm;
        const double bps = bpm / (60.0 * sr), spb = 1.0 / bps;

        if (! h.playing || ! h.hasPpq || ! (std::abs (h.ppq) < 1e8))
        {
            if (running) change = Change::stopped;
            running = held = false;
            return;
        }

        looping = h.hasLoop && std::abs (h.loopStart) < 1e8 && std::abs (h.loopEnd) < 1e8 && h.loopEnd - h.loopStart > 16 * bps;
        loopStart = h.loopStart; loopEnd = h.loopEnd;
        const double loopLen = loopEnd - loopStart;
        lateBeats = 0.010 * sr * bps;
        double pos = h.ppq;

        if (! running)
        {
            running = true; held = false;
            change = Change::started; relocated = true;
        }
        else
        {
            const double err = (h.ppq - expected) * spb;                // samples
            const double tol = std::max (0.020 * sr, 0.25 * lastN);
            const double errLoop = looping ? (std::abs (err) - loopLen * spb) : 1e18;

            if (std::abs (err) <= 2.0)       { pos = expected + 0.1 * (h.ppq - expected); held = false; }
            else if (std::abs (err) <= tol)  { held = false; }           // trust host, keep cursors
            else if (std::abs (errLoop) <= tol) { relocated = true; held = false; }  // wrap we mispredicted
            else if (std::abs (err) < 0.25 * sr && ! (held && std::abs ((h.ppq - heldPpq) * spb) <= 2.0))
            {
                // Small unexplained jump: coast one block; accept it if the next block confirms it.
                held = true; heldPpq = h.ppq + n * bps;
                pos = expected;
            }
            else
            {
                if (held) lateBeats = std::min (lastN + 0.010 * sr, 0.030 * sr) * bps;
                held = false; change = Change::jumped; relocated = true;
            }
        }

        // Split at the cycle end whether or not the host does.
        int s = 0;
        while (s < n && numSegments < maxSegments)
        {
            Segment& g = seg[numSegments++];
            g = { s, n, pos, bps };
            const bool inside = looping && pos < loopEnd - 1.5 * bps;
            const double w = inside ? s + (loopEnd - pos) * spb : 1e18;  // fractional wrap sample
            if (w < n + 1.5)
            {
                g.end = std::min (n, (int) std::ceil (w - 1e-6));
                pos = loopStart + (g.end - w) * bps;                     // may be 1.5 samples early
                s = g.end;
                if (s >= n) { wrapAtNext = true; break; }
            }
            else { pos += (n - s) * bps; s = n; }
        }
        expected = pos; lastN = n;
    }

    // True when segment i begins just after a predicted cycle wrap.
    bool wrapsBefore (int i) const { return i > 0 || wrappedLast; }
    void endBlock() { wrappedLast = wrapAtNext; wrapAtNext = false; }
    double tempo() const { return bpm; }
    bool isRunning() const { return running; }

private:
    double sr = 48000, bpm = 145, expected = 0, heldPpq = 0;
    int    lastN = 0;
    bool   running = false, held = false, wrapAtNext = false, wrappedLast = false;
};

// One per voice lane (kick, bass). Pattern: bool active (int64 tick, double& offsetBeats)
// must be a pure function of tick; |offset| < half the distance to the lane's neighbouring notes.
// Call order per block: clock.process, every lane.process, clock.endBlock, every lane.endBlock.
// Fire: void (int sample, double frac, int64 tick); frac in [0,1) = samples since the true onset.
class Lane
{
public:
    void prepare (double sampleRate)
    {
        minRefire = (int64_t) (0.030 * sampleRate);
        cursor = total = 0; lastFire = -minRefire; relocatedNow = false;
    }

    template <class Pattern, class Fire>
    void process (const Clock& c, double maxOffsetBeats, Pattern&& active, Fire&& fire)
    {
        for (int i = 0; i < c.numSegments; ++i)
        {
            const Segment& g = c.seg[i];
            if (i == 0 && c.relocated)      locate (g.ppq - c.lateBeats);
            else if (c.wrapsBefore (i) && c.looping) wrap (c);

            const double spb = 1.0 / g.beatsPerSample;
            const double endPpq = g.ppq + (g.end - g.start) * g.beatsPerSample;
            const bool   fold = c.looping && g.ppq < c.loopEnd;
            const int64_t firstAfterLoop = fold ? tickAtOrAfter (c.loopEnd) : INT64_MAX;
            const int64_t last = (int64_t) std::floor ((endPpq + maxOffsetBeats) * kTicksPerBeat);

            for (int64_t t = cursor; t <= last; ++t)
            {
                // An early note of the loop's first step sounds before the cycle end.
                const int64_t src = t >= firstAfterLoop ? t - firstAfterLoop + tickAtOrAfter (c.loopStart) : t;
                double off = 0;
                const bool on = active (src, off);
                const double at = (double) t / kTicksPerBeat + (on ? off : 0.0);
                const double x  = g.start + (at - g.ppq) * spb;
                int smp = (int) std::ceil (std::clamp (x, -1e6, 1e6) - 1e-4);
                if (smp >= g.end) { if (on) break; continue; }           // not yet
                cursor = t + 1;
                if (! on) continue;
                double frac = smp - x;
                if (smp < g.start)                                       // passed by jitter or a late start
                {
                    if (g.start - x > c.lateBeats * spb + 2.0) continue;
                    smp = g.start; frac = 0;                             // full onset, slightly late
                }
                if (relocatedNow && total + smp - lastFire < minRefire) continue;  // same hit, already heard
                lastFire = total + smp;
                fire (smp, std::clamp (frac, 0.0, 0.999999), src);
            }
            relocatedNow = false;
        }
    }
    void endBlock (int n) { total += n; }

private:
    static int64_t tickAtOrAfter (double ppq) { return (int64_t) std::ceil (ppq * kTicksPerBeat - 1e-4); }
    void locate (double ppq) { cursor = tickAtOrAfter (ppq); relocatedNow = true; }
    void wrap (const Clock& c)
    {   // keep early notes that already sounded before the wrap marked as done
        cursor = tickAtOrAfter (c.loopStart) + std::max<int64_t> (0, cursor - tickAtOrAfter (c.loopEnd));
    }
    int64_t cursor = 0, total = 0, minRefire = 1440, lastFire = -1440;
    bool relocatedNow = false;
};

// Free-running transport for the standalone app and the Preview button. Integer sample counting:
// no accumulation, and a tempo change re-anchors without moving the current position.
class InternalTransport
{
public:
    void start (double atPpq, double newBpm) { anchorPpq = atPpq; bpm = newBpm; count = 0; on = true; }
    void stop() { on = false; }
    HostTime next (int n, double newBpm, double sr)
    {
        HostTime h; if (! on) return h;
        if (newBpm != bpm) { anchorPpq += count * bpm / (60.0 * sr); count = 0; bpm = newBpm; }
        h.playing = h.hasPpq = h.hasBpm = true; h.bpm = bpm;
        h.ppq = anchorPpq + count * bpm / (60.0 * sr); count += n;
        return h;
    }
private:
    double anchorPpq = 0, bpm = 145; int64_t count = 0; bool on = false;
};

// Bar number for the (seed, style, bar) generator. Pure function of position.
// Follows the host's bar line only in 4/4; otherwise a free 4-beat grid from ppq 0.
inline double barPhase (bool sigIs44, bool hasBar, double lastBarPpq, double ppq)
{
    if (! sigIs44 || ! hasBar || lastBarPpq > ppq + 0.01 || ppq - lastBarPpq > 4.01) return 0.0;
    const double p = lastBarPpq - 4.0 * std::floor (lastBarPpq / 4.0);
    const double q = std::round (p * 4.0) / 4.0;
    return std::abs (p - q) < 0.005 && q < 4.0 ? q : 0.0;
}
inline int64_t barIndex (int64_t tick, int64_t phaseTicks)
{
    const int64_t a = tick - phaseTicks, b = 4 * kTicksPerBeat;
    return a >= 0 ? a / b : -((b - 1 - a) / b);
}
} // namespace psy
