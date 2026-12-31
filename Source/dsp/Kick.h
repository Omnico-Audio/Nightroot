// 31_kick.h - psytrance kick engine. C++17, header only, no dependencies, no allocation, no latency.
// Body  : one sine phase, two-stage exponential pitch sweep, drive as sin(n*theta) partials.
// Click : precomputed table. Everything is latched per hit in a KickPlan (trivially copyable).
#pragma once
#include "AntiAlias.h"
#include "Fm.h"
#include "Shape.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace psykick {
constexpr double kTwoPi = 6.283185307179586476925;
constexpr int kOdd = 9;            // H1,H3..H17
constexpr int kAmp = 64;           // amplitude-table intervals
constexpr int kClickMax = 5760;    // 30 ms at 192 kHz
constexpr int kClickPartials = 32;

struct KickParams {                // per-hit, all latched
    double fEnd = 49.0;            // Hz
    double clickSt = 36, clickMs = 3, bodySt = 26, bodyMs = 14;   // report 01
    double startPhase = 0;         // cycles
    double lenMs = 89, hold = 0.40, fallDb = 14, fallCurve = 1.2, fadeMs = 12;   // 03
    double attackMs = 0.1;
    double dipDb = 0, gainDb = 0;   // body dip (transient, air, tail) and whole-hit level (quiet kicks)
    double harmEnd = 0.75, harmFadeMs = 12;                       // 27
    double driveDb = 10, toneHz = 700, h2Db = -18, h5TrimDb = -8, tailHold = 0.7; // 05
    double clipDb = 1.5, clipKnee = 0.7;                          // 24: folded into the same table
    double zapHz = 1500;       // where Zap Trim starts
    double zapTrimDb = -9;                                        // 02
    double levelDb = -15, decayMs = 1.2, toneClickHz = 3000, noiseMix = 0.5,
           hpHz = 1800, lpHz = 6000, gritDb = 0;                  // 02 click, 05 grit
    int    variant = 0;
    double fmMix = 0; nrfm::Plan fm;                              // four-operator layer: 0 leaves the kick exactly as it was
    nrsh::Plan sh;                                                // filter, amp ADSR, pitch envelope; times in SECONDS here
};

// ---- small maths ---------------------------------------------------------------------------
inline double sinCycles(double p) noexcept {          // any p; error < 1e-9
    p -= std::floor(p + 0.5);                          // [-0.5,0.5)
    if (p > 0.25) p = 0.5 - p; else if (p < -0.25) p = -0.5 - p;
    const double x = p * kTwoPi, z = x * x;
    return x * (1 + z * (-1.0/6 + z * (1.0/120 + z * (-1.0/5040 + z * (1.0/362880
             + z * (-1.0/39916800 + z * (1.0/6227020800.0)))))));
}
inline double db(double d) noexcept { return std::pow(10.0, d * 0.05); }
inline double cosGate(double remain, double fade) noexcept {   // exactly 0 at remain <= 0
    if (remain <= 0) return 0;
    if (remain >= fade) return 1;
    return 0.5 + 0.5 * sinCycles(0.5 * remain / fade - 0.25);
}

// ---- closed-form sweep phase ---------------------------------------------------------------
// f(t) = fEnd * exp(a*e^(-t/tc) + b*e^(-t/tb)).  Excess cycles = integral_0^t (f - fEnd).
// Expanding the exponential gives a double series that converges for every legal depth.
// Both time constants scaled by r  =>  settled excess scaled by exactly r.
inline double excessCycles(double fEnd, double cSt, double tc, double bSt, double tb, double t) noexcept {
    const double a = cSt * 0.05776226504666211, b = bSt * 0.05776226504666211;   // ln2/12
    const double qc = t < 0 ? 0 : std::exp(-t / tc), qb = t < 0 ? 0 : std::exp(-t / tb);  // t<0: settled
    double sum = 0, ai = 1, pi = 1;
    for (int i = 0; i < 40; ++i) {
        double bj = ai, pj = pi;
        for (int j = 0; j < 30; ++j) {
            if (i + j > 0) {
                const double rate = i / tc + j / tb;
                sum += bj * (1 - pj) / rate;
            }
            bj *= b / (j + 1); pj *= qb;
            if (bj < 1e-15) break;
        }
        ai *= a / (i + 1); pi *= qc;
        if (ai < 1e-15) break;
    }
    return fEnd * sum;
}

// Extra cycles up to time t (s) from the pitch envelope that lies on top of the sweep. Simpson on a grid that is densest where each segment starts.
constexpr double kMaxHz = 16000;
inline double envelopeCycles(const KickParams& p, double r, double t) noexcept {
    if (!p.sh.pitch) return 0;
    const double a = p.clickSt * 0.05776226504666211, b = p.bodySt * 0.05776226504666211, tc = std::max(0.2, p.clickMs * r) * 1e-3, tb = std::max(1.0, p.bodyMs * r) * 1e-3;
    auto f = [&](double x) { const double s = a * std::exp(-x / tc) + b * std::exp(-x / tb); return std::min(kMaxHz, p.fEnd * std::exp(s + p.sh.semis(x) * 0.05776226504666211)) - p.fEnd * std::exp(s); };
    double q[5] { 0, std::min(p.sh.patt, t), std::clamp(p.sh.end - p.sh.prel, 0.0, t), std::min(p.sh.end, t), t }; if (q[1] > q[2]) std::swap(q[1], q[2]);
    double sum = 0; constexpr int N = 96;
    for (int s = 0; s < 4; ++s) {
        const double w = q[s + 1] - q[s]; if (w <= 1e-12) continue;
        double y = 0; for (int i = 0; i <= N; ++i) { const double u = (double) i / N; y += (i == 0 || i == N ? 1 : i % 2 ? 4 : 2) * 3 * u * u * f(q[s] + w * u * u * u); }
        sum += y * w / (3 * N);
    }
    return sum;
}

// Rescale the sweep times so the kick, extended to the bass onset, has phase targetPhase (cycles).
// tol: allowed error (cycles). Returns the scale used.
inline double lockPhase(KickParams& p, double onsetMs, double targetPhase, double tol) noexcept {
    const double N = excessCycles(p.fEnd, p.clickSt, p.clickMs * 1e-3, p.bodySt, p.bodyMs * 1e-3, -1);
    double e = targetPhase - (p.startPhase + p.fEnd * onsetMs * 1e-3 + N);
    e -= std::floor(e + 0.5);
    e = e > 0 ? std::max(0.0, e - tol) : std::min(0.0, e + tol);
    double r = N > 1e-6 ? (N + e) / N : 1.0;
    if (p.sh.pitch && N > 1e-6) {                      // the envelope does not stretch with the sweep: a few secant steps
        const double T = onsetMs * 1e-3, D = envelopeCycles(p, 1, T); double g = targetPhase - (p.startPhase + p.fEnd * T + N + D); g -= std::floor(g + 0.5); g = g > 0 ? std::max(0.0, g - tol) : std::min(0.0, g + tol);
        const double want = N + D + g; double r0 = 1, y0 = -g, r1 = 1 + g / N;
        double left = 1; for (int i = 0; i < 8 && r1 > 0.7 && r1 < 1.4 && std::fabs(r1 - r0) > 1e-7; ++i) { const double y1 = r1 * N + envelopeCycles(p, r1, T) - want, s = (y1 - y0) / (r1 - r0); left = std::fabs(y1); r0 = r1; y0 = y1; if (std::fabs(s) < 1e-6) break; r1 -= y1 / s; }
        r = left < 0.01 ? r1 : 1;                      // not found: leave the sweep as it is
    }
    if (r < 0.80 || r > 1.25) return 1.0;              // caller falls back (report 21)
    p.clickMs *= r; p.bodyMs *= r;
    return r;
}

// ---- plan ----------------------------------------------------------------------------------
struct KickPlan {
    double sr = 48000, bandSr = 48000 /* partials fade near its Nyquist; tests only override it */, f0 = 49, a = 0, b = 0, tc = 1, tb = 1, phase0 = 0;
    double L = 0, th = 0, fade = 0, attack = 0, harmL = 0, harmFade = 0;
    double zapInv = 1 / 1500.0, w2 = 0, h2 = 0, zap = 1, norm = 1, dip = 0, gain = 1;
    std::array<float, 66> env{};                                   // fall, linear gain
    std::array<std::array<float, kOdd>, kAmp + 2> c{};             // body level e -> partial gains
    std::array<float, kClickMax> click{};
    int clickLen = 0, length = 0;
    nrsh::Plan sh; double fmMix = 0, dg = 1, dgc = 1, dkn = .7, dnorm = 1; nrfm::Plan fm;   // the operators pass the same drive curve as the body
};

class KickBuilder {          // owns caches; call build() at note-on on the audio thread
public:
    void build(const KickParams& in, double sr) noexcept {
        KickParams p = in;
        KickPlan& k = plan;
        const double maxSt = 12 * std::log2(16000.0 / p.fEnd);     // same cap at every sample rate
        p.bodySt  = std::clamp(p.bodySt, 0.0, maxSt);
        p.clickSt = std::clamp(p.clickSt, 0.0, maxSt - p.bodySt);
        k.sr = k.bandSr = sr; k.f0 = p.fEnd;
        k.a = p.clickSt * std::log(2.0) / 12; k.b = p.bodySt * std::log(2.0) / 12;
        k.tc = std::max(0.2, p.clickMs) * 1e-3; k.tb = std::max(1.0, p.bodyMs) * 1e-3;
        k.phase0 = p.startPhase;
        k.L = p.lenMs * 1e-3; k.th = p.hold * k.L; k.attack = p.attackMs * 1e-3; k.dip = 1 - db(-p.dipDb); k.gain = db(p.gainDb);
        k.fade = std::min(p.fadeMs * 1e-3, 0.35 * k.L); k.sh = p.sh; if (k.sh.amp) { k.attack = 0; k.fade = std::min(k.sh.arel, 0.9 * k.L); }
        k.harmL = p.harmEnd * k.L; k.harmFade = std::min(p.harmFadeMs * 1e-3, 0.35 * k.harmL);
        k.zap = db(p.zapTrimDb) - 1; k.zapInv = 1 / p.zapHz; k.w2 = 1 / (p.toneHz * p.toneHz); k.h2 = p.h2Db <= -60 ? 0 : db(p.h2Db);
        if (!valid || p.fallDb != last.fallDb || p.fallCurve != last.fallCurve)
            for (int i = 0; i < 66; ++i)
                k.env[i] = (float) db(-p.fallDb * std::pow(std::min(1.0, i / 64.0), p.fallCurve));
        if (!valid || p.driveDb != last.driveDb || p.clipDb != last.clipDb || p.clipKnee != last.clipKnee
                   || p.h5TrimDb != last.h5TrimDb || p.tailHold != last.tailHold) driveTable(p);
        normalise();
        if (!valid || sr != lastSr || p.levelDb != last.levelDb || p.decayMs != last.decayMs
                   || p.toneClickHz != last.toneClickHz || p.noiseMix != last.noiseMix || p.hpHz != last.hpHz
                   || p.lpHz != last.lpHz || p.gritDb != last.gritDb || p.variant != last.variant) renderClick(p, sr);
        k.length = std::max((int) std::ceil(k.L * sr), k.clickLen);
        k.fmMix = p.fmMix; if (k.fmMix > 0) { k.fm = p.fm; k.dg = std::max(1e-3, db(p.driveDb) - 1 + 1e-3); k.dgc = db(p.clipDb); k.dkn = p.clipKnee; k.dnorm = 1 / curve(1, k.dg, k.dgc, k.dkn); }
        last = p; lastSr = sr; valid = true;
    }
    KickPlan plan;

    static double curve(double x, double g, double gc, double kn) noexcept {   // tanh then soft clip
        double y = std::tanh(g * x) / std::tanh(g) * gc, m = std::fabs(y);
        if (m > kn) m = kn + (1 - kn) * std::tanh((m - kn) / (1 - kn));
        return std::copysign(m, y);
    }
private:
    KickParams last{}; double lastSr = 0; bool valid = false;
    void driveTable(const KickParams& p) noexcept {
        static constexpr int Q = 32;                          // quarter wave = 128-point DFT
        static const auto sn = [] { std::array<std::array<double, kOdd>, Q> s{};
            for (int q = 0; q < Q; ++q)
                for (int n = 0; n < kOdd; ++n) s[q][n] = std::sin((2 * n + 1) * (q + 0.5) * kTwoPi / (4 * Q));
            return s; }();
        const double g = std::max(1e-3, db(p.driveDb) - 1 + 1e-3), gc = db(p.clipDb), t5 = db(p.h5TrimDb);
        std::array<std::array<double, kOdd>, kAmp + 1> raw{};
        for (int i = 0; i <= kAmp; ++i)
            for (int q = 0; q < Q; ++q) {
                const double y = curve(sn[q][0] * i / kAmp, g, gc, p.clipKnee) * 2.0 / Q;
                for (int n = 0; n < kOdd; ++n) raw[i][n] += y * sn[q][n];
            }
        for (int i = 0; i <= kAmp; ++i) {              // tail hold: choose drive amplitude for body level e
            const double e = (double) i / kAmp, want = e * raw[kAmp][0];
            int j = 0; while (j < kAmp - 1 && raw[j + 1][0] < want) ++j;
            const double d = raw[j + 1][0] - raw[j][0];
            const double inv = (j + std::clamp(d > 0 ? (want - raw[j][0]) / d : 0.0, 0.0, 1.0)) / kAmp;
            const double A = (inv + (e - inv) * p.tailHold) * kAmp;
            const int m = std::min((int) A, kAmp - 1); const double fr = A - m;
            for (int n = 0; n < kOdd; ++n)
                plan.c[i][n] = (float) ((raw[m][n] + fr * (raw[m + 1][n] - raw[m][n])) * (n >= 2 ? t5 : 1.0));
        }
        plan.c[kAmp + 1] = plan.c[kAmp];
    }
    void normalise() noexcept {                        // largest steady peak over the sweep = 1
        KickPlan& k = plan; k.norm = 1; double pk = 1e-9;
        for (double f = k.f0; f < 4000; f *= 2)
            for (int q = 0; q < 48; ++q) {
                double w[kOdd], we; weights(k, f, 0.5e9, w, we);
                pk = std::max(pk, std::fabs(partials(k, (q + 0.5) / 96, k.c[kAmp].data(), k.c[kAmp].data(), 0, w, we, 1)));
            }
        // After the early harmonic fade the bare fundamental can be taller than the squared-off wave (up to 4/pi).
        const double x = std::clamp((k.harmL - 0.5 * k.harmFade - k.th) / std::max(1e-6, k.L - k.th), 0.0, 1.0);
        const int lv = std::min(kAmp, (int) std::ceil((k.sh.amp ? k.sh.ampAt(std::max(0.0, k.harmL - 0.5 * k.harmFade)) : (double) k.env[(int) (x * 64)]) * kAmp));
        pk = std::max(pk, (double) k.c[lv][0]);
        k.norm = 1 / pk;
    }
    void renderClick(const KickParams& p, double sr) noexcept {
        // Noise = fixed random-phase sines: band-limited, identical at every sample rate, no filters to reset.
        const double tau = p.decayMs * 1e-3, len = std::min(0.030, 10 * tau);
        const int os = p.gritDb > 0 ? 4 : 1, N = std::min(kClickMax, (int) std::ceil(len * sr));
        plan.clickLen = p.levelDb <= -60 ? 0 : N;
        if (plan.clickLen == 0) return;
        const double fs = sr * os; std::uint32_t s = 0x9E3779B9u * (std::uint32_t) (p.variant + 1);
        auto rnd = [&s] { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s / 4294967296.0; };
        auto band = [&](double f) { const double h = p.hpHz / f, l = f / p.lpHz;
                                    return 1 / std::sqrt((1 + h*h*h*h) * (1 + l*l*l*l)); };
        double y1[kClickPartials + 1], y2[kClickPartials + 1], c2[kClickPartials + 1], g[kClickPartials + 1];
        const double lo = std::max(200.0, p.hpHz * 0.6), hi = std::max(lo * 1.5, std::min(p.lpHz * 1.8, 0.42 * sr));
        for (int i = 0; i <= kClickPartials; ++i) {
            const bool tone = i == kClickPartials;
            const double f = tone ? p.toneClickHz : lo + (hi - lo) * (i + rnd()) / kClickPartials;
            const double ph = tone ? 0 : rnd();
            g[i] = band(f) * (tone ? 1 - p.noiseMix : p.noiseMix * std::sqrt(2.0 / kClickPartials));
            c2[i] = 2 * std::cos(kTwoPi * f / fs);
            y1[i] = std::sin(kTwoPi * (ph - f / fs)); y2[i] = std::sin(kTwoPi * (ph - 2 * f / fs));
        }
        static constexpr int H = 32;                          // half length of the offline decimator, per output side
        const double grit = db(p.gritDb), ke = std::exp(-1 / (tau * fs));
        double env = 1, pk = 1e-12; float* out = plan.click.data();
        for (int n = 0; n < N; ++n) out[n] = 0;
        static const auto fir = [] { std::array<double, 2 * H + 1> h{}; double sum = 0;
            for (int i = -H; i <= H; ++i) { const double x = i / 4.0 * 0.92, w = 0.5 + 0.5 * std::cos(kTwoPi * i / (2 * H + 2));
                h[i + H] = w * (i == 0 ? 1 : std::sin(kTwoPi / 2 * x) / (kTwoPi / 2 * x)); sum += h[i + H]; }
            for (auto& v : h) v /= sum;
            return h; }();
        for (int n = 0; n < N * os; ++n) {
            double x = 0;
            for (int i = 0; i <= kClickPartials; ++i) { const double y = c2[i] * y1[i] - y2[i]; y2[i] = y1[i]; y1[i] = y; x += g[i] * y; }
            const double t = n / fs;
            x *= env * std::min(1.0, t / 1e-4) * cosGate(len - t, 0.2 * len); env *= ke;
            if (os == 1) out[n] = (float) x;
            else {                                     // zero-delay (centred) decimation: no latency
                x = std::tanh(grit * x);
                for (int m = std::max(0, (n - H + 3) / 4); m * 4 <= n + H && m < N; ++m) out[m] += (float) (x * fir[n - 4 * m + H]);
            }
        }
        for (int n = 0; n < N; ++n) pk = std::max(pk, (double) std::fabs(out[n]));
        const float gn = (float) (db(p.levelDb) / pk);
        for (int n = 0; n < N; ++n) out[n] *= gn;
    }

public:
    static void weights(const KickPlan& k, double f, double sr, double* w, double& we) noexcept {
        const double r2 = f * f * k.w2, lim = 0.45 * sr, inv = 1 / (0.05 * sr);
        auto W = [&](double n) { const double q = n * n * r2;
            return std::clamp((lim - n * f) * inv, 0.0, 1.0) / std::sqrt(1 + q * q); };
        for (int i = 0; i < kOdd; ++i) w[i] = W(2 * i + 1);
        w[0] = std::clamp((lim - f) * inv, 0.0, 1.0);  // H1 is never darkened by Tone; Zap Trim does that
        we = W(2);
    }
    static double partials(const KickPlan& k, double ph, const float* lo, const float* hi, double fr,
                           const double* w, double we, double gH) noexcept {
        const double s1 = sinCycles(ph), c1 = sinCycles(ph + 0.25), d = 2 - 4 * s1 * s1;   // 2cos(2 theta)
        const double a0 = lo[0] + fr * (hi[0] - lo[0]);
        double y = a0 * w[0] * s1, h = k.h2 * a0 * we * 2 * s1 * c1, pm = -s1, pc = s1;   // sin(-t), sin(t)
        for (int i = 1; i < kOdd; ++i) {
            const double nx = d * pc - pm; pm = pc; pc = nx;                               // sin((2i+1)t)
            h += (lo[i] + fr * (hi[i] - lo[i])) * w[i] * nx;
        }
        return (y + gH * h) * k.norm;
    }
};

// ---- voice ---------------------------------------------------------------------------------
class KickVoice {
public:
    // delay: distance in samples (0..1) from the true onset to the first rendered sample. Default 0.
    void start(const KickPlan& p, double delay = 0) noexcept {
        k = p; n = 0; d = delay; killLeft = killLen = 0; on = true; dt = 1 / k.sr;
        phase = k.phase0 + k.f0 * d * dt + excessCycles(k.f0, k.a / 0.05776226504666211, k.tc,
                                                         k.b / 0.05776226504666211, k.tb, d * dt);
        filt.reset(); const double tm = (d + 0.5) * dt;
        ec = std::exp(-tm / k.tc); eb = std::exp(-tm / k.tb);
        kc = std::exp(-dt / k.tc); kb = std::exp(-dt / k.tb);
        if (k.fmMix > 0) {                              // the same sweep at twice the rate, primed so the decimator adds no delay
            const double h = .5 * dt, t2 = d * dt + .5 * h;
            fc = std::exp(-t2 / k.tc); fd = std::exp(-t2 / k.tb); gc = std::exp(-h / k.tc); gd = std::exp(-h / k.tb);
            ft = t2; fm.start(k.fm, phase); dec.reset(); for (int i = 0; i < psy34::Decim2::kDelay; ++i) { const double a = fmGen(), b = fmGen(); (void) dec.process(a, b); }
        }
    }
    void kill(double ms = 2.5) noexcept { if (on && killLen == 0) killLeft = killLen = std::max(1, (int) (ms * 1e-3 * k.sr)); }
    bool active() const noexcept { return on; }

    void renderAdd(float* out, int num) noexcept {
        for (int i = 0; on && i < num; ++i) {
            const double t = (n + d) * dt;
            double y = 0, late = 1; const bool flt = k.sh.ftype > 0;
            if (t < k.L) {
                // pitch at the sample midpoint plus the second-order term of its integral
                const double uc = k.a * ec, ub = k.b * eb, rc = dt / k.tc, rb = dt / k.tb;
                const double s1 = uc * rc + ub * rb, s2 = uc * rc * rc + ub * rb * rb;
                double f = k.f0 * std::exp(uc + ub); if (k.sh.pitch) f = std::min(kMaxHz, f * std::exp(k.sh.semis(t + 0.5 * dt) * 0.05776226504666211));
                double w[kOdd], we; const double fn = f * (1 + 0.5 * s1);              // pitch at the sample itself, for gains
                KickBuilder::weights(k, fn, k.bandSr, w, we);
                double e = 1;
                if (k.sh.amp) e = k.sh.ampAt(t);
                else if (t > k.th) { const double x = (t - k.th) / (k.L - k.th) * 64; const int j = (int) x;
                                e = k.env[j] + (x - j) * (k.env[j + 1] - k.env[j]); }
                const double A = e * kAmp; const int j = std::min((int) A, kAmp);
                y = KickBuilder::partials(k, phase, k.c[j].data(), k.c[j + 1 > kAmp ? kAmp : j + 1].data(), A - j, w, we,
                                          cosGate(k.harmL - t, k.harmFade));
                if (k.fmMix > 0) { const double u = fmGen(), v = fmGen(); const double o = dec.process(u, v); y += k.fmMix * ((k.sh.amp ? o * e : o) - y); }
                const double z = fn * k.zapInv, z4 = z * z * z * z;
                late = cosGate(k.L - t, k.fade); y *= (1 + k.zap * z4 / (1 + z4)) * (flt ? 1.0 : late);
                if (flt && (n & 7) == 0) filt.set(k.sh.ftype, k.sh.cutoff(t) * (k.sh.ftrack > 0 ? std::pow(fn / k.f0, k.sh.ftrack) : 1.0), k.sh.freso, k.sr);
                if (t < k.attack) y *= t / k.attack;
                if (k.dip > 0) { const double x = (t - 0.15 * k.L) / (0.3 * k.L); if (x > 0 && x < 1) { const double sb = std::sin (3.141592653589793 * x); y *= 1 - k.dip * sb * sb; } }
                phase += f * dt * (1 + (s1 * s1 + s2) * (1 / 24.0));
                phase -= std::floor(phase);
                ec = ec * kc + 1e-30; eb = eb * kb + 1e-30;                // +1e-30: no denormals
            }
            if (n < k.clickLen) y += k.click[n];
            if (flt) {                                  // the gate comes after the filter, so nothing rings into the bass
                static const psy34::SoftClip cap{ 0.75 }; y = t < k.L ? 1.6 * cap.f(filt.run(y) / 1.6) * late : 0.0;
            }
            if (killLen) { y *= 0.5 - 0.5 * sinCycles(0.25 + 0.5 * (killLen - killLeft) / killLen + 0.5);
                           if (--killLeft <= 0) on = false; }
            out[i] += (float) (y * k.gain);
            if (++n >= k.length) on = false;
        }
    }
    double currentPhase() const noexcept { return phase; }
private:
    double fmGen() noexcept {
        const double h = .5 * dt, i0 = k.f0 * h, i1 = std::min(k.sh.pitch ? kMaxHz * h : 1e9, i0 * std::exp(k.a * fc + k.b * fd + (k.sh.pitch ? k.sh.semis(ft) * 0.05776226504666211 : 0.0))); ft += h; fc = fc * gc + 1e-30; fd = fd * gd + 1e-30;
        return KickBuilder::curve(fm.next(i1, i0, 1), k.dg, k.dgc, k.dkn) * k.dnorm;
    }
    nrsh::Filter filt; double ft = 0; nrfm::Voice fm; psy34::Decim2 dec; double fc = 0, fd = 0, gc = 0, gd = 0;
    KickPlan k; double phase = 0, ec = 0, eb = 0, kc = 0, kb = 0, d = 0, dt = 1; int n = 0, killLeft = 0, killLen = 0; bool on = false;
};

// Two voices: normal hits never overlap, so the second exists only for rolls and live retriggers.
class KickEngine {
public:
    void prepare(double sampleRate) noexcept {          // off the audio thread; also initialises the static tables
        sr = sampleRate; KickParams p; p.gritDb = 1; builder.build(p, sr); v[0] = v[1] = KickVoice{};
    }
    void trigger(const KickParams& p, double delay = 0) noexcept {       // call exactly at the onset sample
        v[cur].kill(); cur ^= 1; builder.build(p, sr); v[cur].start(builder.plan, delay);
    }
    void renderAdd(float* out, int num) noexcept { v[0].renderAdd(out, num); v[1].renderAdd(out, num); }
    void stopAll() noexcept { v[0].kill(); v[1].kill(); }
    KickBuilder builder;
private:
    KickVoice v[2]; int cur = 0; double sr = 48000;
};
} // namespace psykick
