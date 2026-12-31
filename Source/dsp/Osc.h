// Topic 32: oscillators for the bass voice. C++17, header only, no dependencies, written from scratch.
// Phases are in cycles, double precision. "inc" = f0 / (rate this object runs at).
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>

namespace psy32 {

inline double wrap1 (double p) noexcept { return p - std::floor (p); }
inline double wrapOnce (double p) noexcept { return p >= 1 ? p - 1 : (p < 0 ? p + 1 : p); }  // p in [-1,2)

// sin(2*pi*p), p in [0,1). Taylor polynomial on a folded quarter wave.
inline double sinCycle (double p) noexcept
{
    double x = p - 0.5;                              // [-0.5,0.5): sin(2pi p) = -sin(2pi x)
    const double a = std::abs (x);
    const double q = a > 0.25 ? 0.5 - a : a;         // fold to [0,0.25]
    const double z = q * q;
    const double s = q * (6.283185307179586 + z * (-41.341702240399755 + z * (81.60524927607506
                   + z * (-76.70585975306136 + z * (42.05869394489765 + z * (-15.094642576822984
                   + z * 3.8199525848482806))))));  // to x^13: max error 7e-10
    return x > 0 ? -s : s;
}

// Residual of a unit up-step band-limited by a cubic B-spline. x = time since the step, in samples.
// Non-zero for |x| < 2. Add (step height) * residual to the naive waveform.
inline double blep4 (double x) noexcept
{
    const double a = std::abs (x);
    if (a >= 2.0) return 0.0;
    double s;
    if (a >= 1.0) { const double u = 2.0 - a; s = u * u * u * u * (1.0 / 24.0); }
    else          { const double u = 1.0 - a; s = 1.0 / 24.0 + u * (1.0 + u * (1.5 + u * (1.0 - 0.75 * u))) * (1.0 / 6.0); }
    return x < 0.0 ? s : -s;
}
inline double blep2 (double x) noexcept              // the common two-sample version
{
    const double a = std::abs (x);
    if (a >= 1.0) return 0.0;
    const double s = 0.5 * (1.0 - a) * (1.0 - a);
    return x < 0.0 ? s : -s;
}

// Sub: one sine, no antialiasing needed.
struct SubSine
{
    double p = 0, inc = 0;
    void setFreq (double f, double fs) noexcept { inc = f / fs; }
    void noteOn (double startCycles, double frac) noexcept { p = wrap1 (startCycles + frac * inc); }
    double next() noexcept { const double y = sinCycle (p); p += inc; if (p >= 1) p -= 1; return y; }
};

// Sub plus phase-locked partials H2..Hn (sustained body, "Translate"). a[0] is H1. No aliasing while
// n*f0 < Nyquist, so this can run at the host rate. Change weights at note-on or smooth them outside.
template <int MaxPartials = 9>
struct SubPartials
{
    double p = 0, inc = 0; double a[MaxPartials] { 1.0 };
    void setFreq (double f, double fs) noexcept { inc = f / fs; }
    void noteOn (double startCycles, double frac) noexcept { p = wrap1 (startCycles + frac * inc); }
    double next (double& h1) noexcept                             // returns the H2.. sum; H1 separately
    {
        const double s1 = sinCycle (p), c2 = 2 * sinCycle (wrapOnce (p + 0.25));
        double s0 = 0, s = s1, y = 0;
        for (int n = 1; n < MaxPartials; ++n) { const double t = c2 * s - s0; s0 = s; s = t; y += a[n] * t; }
        h1 = a[0] * s1; p += inc; if (p >= 1) p -= 1; return y;
    }
};

// Mid source: saw <-> pulse, zero latency, hard phase set at note-on.
// H1 keeps amplitude 2/pi and the same phase for every hollow/width. removeH1 = 1 subtracts it exactly.
// PRECONDITION: the amplitude envelope is zero at noteOn (no jump from the previous note).
class BassSaw
{
public:
    void setFreq (double f, double fs) noexcept { inc = std::min (f / fs, 0.24); invInc = inc > 0 ? 1 / inc : 0; }
    void setShape (double hollow, double width) noexcept          // call at note-on, or every ~16 samples
    {
        k = hollow; w = width;
        const auto c = 1.0 - k * std::polar (1.0, 6.283185307179586 * w);
        norm = 1.0 / std::max (1e-3, std::abs (c));
        rot  = std::arg (c) / 6.283185307179586;
    }
    void setRemoveH1 (double amount) noexcept { rem = amount * 0.6366197723675814; }
    // startCycles: 0.5 = rising zero of H1. frac: samples from the true onset to this sample, [0,1).
    void noteOn (double startCycles, double frac) noexcept { h = wrap1 (startCycles + frac * inc); age = frac; }
    double next() noexcept
    {
        const double p = wrapOnce (h - rot);
        double y = saw (p);
        if (k != 0.0) y -= k * saw (wrapOnce (p + w));
        y *= norm;
        if (rem != 0.0) y += rem * sinCycle (h);
        h += inc; if (h >= 1) h -= 1;
        age += 1.0;
        return y;
    }
private:
    double saw (double p) const noexcept
    {
        double y = 2 * p - 1;
        const double reach = 2 * inc;
        if (p < reach)     { const double x = p * invInc; if (x <= age) y -= 2 * blep4 (x); }  // skip edges older than the note
        if (p > 1 - reach) y -= 2 * blep4 ((p - 1) * invInc);
        return y;
    }
    double h = 0.5, inc = 0.001, invInc = 1000, k = 0, w = 0.5, norm = 1, rot = 0, rem = 0, age = 0;
};

// Arbitrary-time jumps (hard sync, reset while sounding). Edges are posted when they happen,
// so output is delayed by exactly 2 samples of this object's rate.
class StepRing
{
public:
    static constexpr int latency = 2;
    void clear() noexcept { for (auto& v : r) v = 0; n1 = n2 = 0; i = 0; }
    void addStep (double height, double frac) noexcept            // step happened frac samples ago, [0,1)
    {
        for (int j = 0; j < 4; ++j) r[(i + j) & 3] += height * blep4 (frac + j - 2);
    }
    double process (double naive) noexcept                        // call after the addStep()s of this sample
    {
        const double y = n2 + r[i]; r[i] = 0; i = (i + 1) & 3; n2 = n1; n1 = naive; return y;
    }
private:
    double r[4] {}, n1 = 0, n2 = 0; int i = 0;
};

// Hard-synced saw: slave runs at ratio * f0 and restarts with the master. Same class handles reset-while-sounding.
class SyncSaw
{
public:
    void setFreq (double f, double fs, double ratio) noexcept { mi = std::min (f / fs, 0.2); si = std::min (mi * ratio, 0.45); }
    void hardReset() noexcept { m = s = 0; ring.clear(); }
    void retrigger (double frac) noexcept                          // band-limits the jump; it is still an audible click
    {
        const double ns = frac * si; ring.addStep (2 * (ns - s), frac); m = frac * mi; s = ns; skip = true;
    }
    double next() noexcept
    {
        if (! skip)
        {
            const double nm = m + mi; double ns = s + si;
            if (nm >= 1)
            {
                const double f = (nm - 1) / mi;                    // samples since the master wrapped
                double atSync = s + si * (1 - f);                  // slave phase just before the sync
                if (atSync >= 1) { atSync -= 1; ring.addStep (-2, f + atSync / si); }
                ring.addStep (-2 * atSync, f);
                m = nm - 1; s = f * si;
            }
            else { m = nm; if (ns >= 1) { ns -= 1; ring.addStep (-2, ns / si); } s = ns; }
        }
        skip = false;
        return ring.process (2 * s - 1);
    }
private:
    double m = 0, s = 0, mi = 0.001, si = 0.001; bool skip = true; StepRing ring;
};

} // namespace psy32
