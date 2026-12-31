// 34_antialias.h - antialiased waveshaping for the psy kick/bass engine. C++17, no dependencies.
// No allocation after construction, no locks. Written from scratch. See research/34.md for when to use which.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace psy34 {
constexpr double kPi = 3.14159265358979323846;

// ---- shapers: f and first antiderivative F (double only: F differences lose ~9 digits) -------
struct Tanh { double f(double x) const noexcept { return std::tanh(x); }
              double F(double x) const noexcept { const double a = std::fabs(x); return a + std::log1p(std::exp(-2 * a)) - 0.69314718055994531; } };
struct Hard { double f(double x) const noexcept { return std::clamp(x, -1.0, 1.0); }
              double F(double x) const noexcept { const double a = std::fabs(x); return a <= 1 ? 0.5 * x * x : a - 0.5; } };
struct Fold { double f(double x) const noexcept { return std::sin(0.5 * kPi * x); }
              double F(double x) const noexcept { return -std::cos(0.5 * kPi * x) * (2 / kPi); } };
struct SoftClip {                       // report 24: linear up to knee k, never exceeds 1
    double k = 0.7;
    double f(double x) const noexcept { const double a = std::fabs(x);
        return a < k ? x : std::copysign(k + (1 - k) * std::tanh((a - k) / (1 - k)), x); }
    double F(double x) const noexcept { const double a = std::fabs(x);
        return a < k ? 0.5 * x * x : 0.5 * k * k + k * (a - k) + (1 - k) * (1 - k) * Tanh{}.F((a - k) / (1 - k)); }
};

// ---- first-order ADAA. Delay 0.5 sample of the rate it runs at; droop cos(pi f/fs) when linear.
template <class S> class Adaa1 {
public:
    S s;
    explicit Adaa1(S shaper = {}) noexcept : s(shaper) {}
    void reset(double x0 = 0) noexcept { x1 = x0; F1 = s.F(x0); }
    double process(double x) noexcept {
        const double Fx = s.F(x), d = x - x1;
        const double y = std::fabs(d) < 1e-5 ? s.f(0.5 * (x + x1)) : (Fx - F1) / d;
        x1 = x; F1 = Fx; return y;
    }
private:
    double x1 = 0, F1 = S{}.F(0);
};

// ---- linear-phase 2x -> 1x halfband decimator. Delay is exactly kDelay output samples. --------
class Decim2 {
public:
    static constexpr int kDelay = 20;                 // output samples (78 OS samples span, +1 pad)
    Decim2() noexcept {                               // 79-tap Kaiser beta 9: flat to 0.42 fs, -90 dB from 0.58 fs
        double sum = 0.5;
        for (int i = 0; i < kPairs; ++i) { const double m = 2 * i + 1, r = m / 40.0;
            h[i] = std::sin(0.5 * kPi * m) / (kPi * m) * bessel(9 * std::sqrt(1 - r * r)) / bessel(9); sum += 2 * h[i]; }
        for (auto& v : h) v /= sum;
        mid = 0.5 / sum; reset();
    }
    void reset() noexcept { z.fill(0); w = 0; }
    double process(double a, double b) noexcept {     // a earlier, b later; a is time-aligned with the output
        push(a); push(b);
        const double* p = &z[w];                      // p[0] oldest .. p[N-1] newest
        const int c = N - 2 - 2 * kDelay;             // centre = sample a, kDelay outputs ago
        double y = mid * p[c];
        for (int i = 0; i < kPairs; ++i) y += h[i] * (p[c - 2 * i - 1] + p[c + 2 * i + 1]);
        return y;
    }
private:
    static constexpr int kPairs = 20, N = 84;
    static double bessel(double x) noexcept { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (0.5 * x / k) * (0.5 * x / k); s += t; } return s; }
    void push(double x) noexcept { z[w] = z[w + N] = x; if (++w == N) w = 0; }
    std::array<double, kPairs> h{}; double mid = 0.5; std::array<double, 2 * N> z{}; int w = 0;
};

// ---- zero-latency trick: the sequencer knows the future, so render the voice kDelay samples ahead.
// Gen: double operator()() returning successive samples at 2x rate, starting at the requested position.
// On start, loop jump or any host discontinuity: reposition Gen to the new position, then call prime().
template <class Gen> void prime(Decim2& d, Gen&& g) noexcept {
    for (int i = 0; i < Decim2::kDelay; ++i) { const double a = g(), b = g(); (void) d.process(a, b); }
}

// ---- alias-free memoryless shaping of ONE sine: y = sum c_n(A) sin(n theta), n = 1,3..15 -------
// Use for the bass sub's clipper (and any odd curve on a pure sine). Zero latency, no oversampling.
class SineShaper {
public:
    static constexpr int kH = 8, kA = 96;
    template <class Curve> void build(Curve&& f, double maxAmp) noexcept {   // f odd; rebuild only when the curve changes (drive = amp)
        static constexpr int Q = 32; scale = kA / maxAmp;
        double sn[Q][kH];
        for (int q = 0; q < Q; ++q) for (int n = 0; n < kH; ++n) sn[q][n] = std::sin((2 * n + 1) * (q + 0.5) * kPi / (2 * Q));
        for (int i = 0; i <= kA; ++i) {
            t[i].fill(0);
            for (int q = 0; q < Q; ++q) { const double y = f(i / scale * sn[q][0]) * 2 / Q;
                for (int n = 0; n < kH; ++n) t[i][n] += y * sn[q][n]; }
        }
        t[kA + 1] = t[kA];
    }
    double operator()(double amp, double s1) const noexcept {   // s1 = sin(theta); amp in input units of f
        const double p = std::clamp(amp * scale, 0.0, (double) kA); const int i = (int) p; const double fr = p - i;
        const double d = 2 - 4 * s1 * s1; double y = 0, pm = -s1, pc = s1;
        for (int n = 0; n < kH; ++n) { y += (t[i][n] + fr * (t[i + 1][n] - t[i][n])) * pc;
                                       const double nx = d * pc - pm; pm = pc; pc = nx; }
        return y;
    }
private:
    std::array<std::array<double, kH>, kA + 2> t{}; double scale = 1;
};

// ---- safety clip on the final sum, 1x rate, deliberately plain. Below the knee: bit-identical.
// Do NOT add ADAA here: at 1x it was measured worse than no antialiasing and it overshoots the ceiling.
class SafetyClip {
public:
    explicit SafetyClip(double ceilLin = 0.5, double knee = 0.95) noexcept : s{knee}, c(ceilLin) {}
    double process(double in) noexcept {
        if (std::fabs(in) < s.k * c) return in;
        ++hits; return c * s.f(in / c);
    }
    long hits = 0;                                   // show in the UI; normal presets must leave it at 0
private:
    SoftClip s; double c;
};
} // namespace psy34
