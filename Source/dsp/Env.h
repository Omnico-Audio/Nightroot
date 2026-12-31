// 35_envelope.h - note envelopes for a sequenced kick/bass voice. C++17, no dependencies.
// frac (as in 32, 36) = samples from the true onset to firstSample, in [0,1).
// Every value is a pure function of (sample index - true onset), so renders do not
// depend on host block size. All shape data is latched at note-on. See 35.md.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace psyenv {

constexpr double kPi = 3.14159265358979323846;
inline double clamp01 (double x) noexcept { return x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); }
inline double raisedCos (double x) noexcept { return 0.5 - 0.5 * std::cos (kPi * clamp01 (x)); }

// 1 -> exactly 0 over x in 0..1. p = 0 linear, p > 0 falls fast first. tau = length / p.
struct Fall
{
    double p = 3.0, norm = 1.0;
    explicit Fall (double curve = 3.0) noexcept
        : p (curve), norm (std::abs (curve) < 1e-4 ? 1.0 : -1.0 / std::expm1 (-curve)) {}
    double operator() (double x) const noexcept
    {
        if (x <= 0.0) return 1.0;
        if (x >= 1.0) return 0.0;
        return std::abs (p) < 1e-4 ? 1.0 - x : 1.0 + std::expm1 (-p * x) * norm;
    }
};

// Starts the decay with zero slope; w = rounded share of the decay (0..0.5).
inline double easeIn (double x, double w) noexcept
{
    if (x <= 0.0 || w <= 0.0) return std::max (x, 0.0);
    return (x < w ? x * x / (2.0 * w) : x - 0.5 * w) / (1.0 - 0.5 * w);
}

struct Times { double gate = 0, release = 0; };   // gate = fade start; both in samples

// Fits fade and gate into a slot: silence starts at least minGap before the next onset.
inline Times fitGate (double slot, double gateWanted, double release, double minGap, double share = 0.35) noexcept
{
    const double usable = std::max (slot - minGap, 2.0);
    const double r = std::max (1.0, std::min (release, share * usable));
    return { std::max (0.0, std::min (gateWanted, usable - r)), r };
}

struct BassShape   // samples, except curve, sustain and corner (share of decay)
{
    double attPow = 1, attack = 48, hold = 1200, decay = 2400, sustain = 0.35, curve = 3.0, corner = 0.02;
};
struct KickShape   // samples, except fallDb and fallCurve
{
    double attack = 48, length = 4272, holdFrac = 0.40, fallDb = 14, fallCurve = 1.2, fade = 576;
};

// body(): before drive. gate(): after drive. Multiply both for a chain without drive.
class NoteEnv
{
public:
    void startBass (int64_t firstSample, double frac, const BassShape& s, const Times& g) noexcept
    {
        bass = true; begin (firstSample, frac, s.attack, g.gate, g.release);
        hold = s.attack + s.hold; invSpan = 1.0 / std::max (1.0, s.decay);
        attPow = s.attPow; sustain = s.sustain; corner = std::min (0.5, std::max (0.0, s.corner)); fall = Fall (s.curve);
    }
    void startKick (int64_t firstSample, double frac, const KickShape& s) noexcept
    {
        bass = false; attPow = 1;
        const double f = std::max (1.0, std::min (s.fade, 0.35 * s.length));
        begin (firstSample, frac, s.attack, s.length - f, f);
        hold = s.holdFrac * s.length; invSpan = 1.0 / std::max (1.0, s.length - hold);
        nepers = s.fallDb * 0.11512925464970229; expo = s.fallCurve;
    }
    // Extra fade for retrigger, stop, or a window that shrank. Repeated calls can only end it sooner.
    void choke (int64_t atSample, double fadeSamples) noexcept
    {
        const double at = double (atSample), f = std::max (1.0, fadeSamples);
        if (choking && at + f >= chokeAt + chokeLen) return;
        chokeGain = chokeValue (at); chokeAt = at; chokeLen = f; choking = true;
    }
    double body (int64_t n) const noexcept
    {
        const double t = double (n) - onset;
        if (t < 0.0) return 0.0;
        double a = t < attack ? raisedCos (t / attack) : 1.0;
        if (attPow != 1.0 && t < attack) a = std::pow (a, attPow);
        const double x = (t - hold) * invSpan;
        if (bass) return a * (sustain + (1.0 - sustain) * fall (easeIn (x, corner)));
        return x <= 0.0 ? a : a * std::exp (-nepers * std::pow (std::min (x, 1.0), expo));
    }
    // delay = latency in samples of the drive stage that sits between body() and gate()
    double gate (int64_t n, double delay = 0.0) const noexcept
    {
        const double t = double (n) - delay - onset;
        if (t < 0.0 || t >= gateAt + release) return 0.0;
        const double g = t <= gateAt ? 1.0 : raisedCos ((gateAt + release - t) / release);
        return choking ? g * chokeValue (double (n) - delay) : g;
    }
    bool finished (int64_t n, double delay = 0.0) const noexcept
    {
        const double at = double (n) - delay;
        return at - onset >= gateAt + release || (choking && at >= chokeAt + chokeLen);
    }
    double onsetSample() const noexcept { return onset; }

private:
    void begin (int64_t first, double frac, double a, double g, double r) noexcept
    {
        onset = double (first) - frac; attack = std::max (0.0, a); gateAt = g; release = std::max (1.0, r);
        choking = false; chokeGain = 1.0;
    }
    double chokeValue (double at) const noexcept
    {
        return choking ? chokeGain * raisedCos (1.0 - (at - chokeAt) / chokeLen) : 1.0;
    }
    bool bass = true, choking = false;
    double attPow = 1, onset = 0, attack = 0, hold = 0, invSpan = 1, sustain = 0, corner = 0, nepers = 0, expo = 1;
    double gateAt = 0, release = 1, chokeAt = 0, chokeLen = 1, chokeGain = 1;
    Fall fall;
};

// Coarsest grid whose interpolation error stays near 2 cents.
inline int cutoffGrid (double decaySamples, double curve, double octaves) noexcept
{
    const double p = std::max (1e-3, curve), tau = std::max (1.0, decaySamples) / p;
    const double q = octaves * 0.693147 / -std::expm1 (-p);
    const double perSampleSq = 216.4 * (q * q + q) / (tau * tau);   // cents / N^2
    for (int n : { 16, 8, 4, 2 }) if (perSampleSq * n * n <= 2.0) return n;
    return 1;
}

// Cutoff in Hz. The control grid is anchored to the note, never to the host block.
class CutoffEnv
{
public:
    void start (int64_t firstSample, double fracIn, double baseHz, double octaves,
                double decaySamples, double curve, double sustain, int gridSamples = 16) noexcept
    {
        first = firstSample; frac = fracIn; base = baseHz; oct = octaves; sus = sustain;
        inv = 1.0 / std::max (1.0, decaySamples); fall = Fall (curve); grid = std::max (1, gridSamples); cell = -1;
        landing = (int64_t) std::max (1.0, decaySamples);
    }
    double operator() (int64_t n) noexcept
    {
        const int64_t d = n - first, c = d / grid;
        if (d + grid > landing && d < landing + grid) return exact (double (d));   // kink where the fall lands
        if (c != cell) { a = exact (double (c * grid)); b = exact (double ((c + 1) * grid)); cell = c; }
        return a + (b - a) * double (d - c * grid) / double (grid);
    }
private:
    double exact (double d) const noexcept
    {
        return base * std::exp2 (oct * (sus + (1.0 - sus) * fall ((d + frac) * inv)));
    }
    int64_t first = 0, cell = -1, landing = 1; int grid = 16;
    double frac = 0, base = 100, oct = 2, sus = 0, inv = 1, a = 0, b = 0; Fall fall;
};

// Cancels a jump without keeping the old voice: feed the last two OUTPUT samples, then add next()
// to the restarted voice. Matches value and slope, so it suits smooth low-passed signals only.
class JumpCanceller
{
public:
    void trigger (double last, double previous, int lengthSamples) noexcept
    {
        len = std::max (2, lengthSamples); pos = 0; x0 = last; v0 = (last - previous) * len;
    }
    double next() noexcept
    {
        if (pos >= len) return 0.0;
        const double u = double (++pos) / len, u3 = u * u * u;
        return x0 * (1.0 - u3 * (10.0 + u * (6.0 * u - 15.0))) + v0 * (u - u3 * (6.0 + u * (3.0 * u - 8.0)));
    }
private:
    int len = 2, pos = 2; double x0 = 0, v0 = 0;
};

} // namespace psyenv
