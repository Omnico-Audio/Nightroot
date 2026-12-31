// Fm.h - four-operator FM voice shared by the kick and the bass mid layer. No allocation, no locks. Runs at 2x the host rate.
// Operators A..D; a modulator always has a higher letter than its target, so one pass D, C, B, A computes every routing.
// web/engine.js holds the same code in JavaScript: change both together.
#pragma once
#include "Osc.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace nrfm {
constexpr double kTau = 6.283185307179586;
// Offsets inside one module's block of parameters (kfm.* or bfm.*), in the order tools/gen_fm.py writes them.
enum Global { gMix, gAlgo, gTone, gTime, gFType, gFCut, gFReso, gFEnv, gFDec, gLMode, gLWave, gLHz, gLSync, gLPitch, gLDest, gLAmt, kGlobals };
enum OpParam { oWave, oCoarse, oFine, oFixed, oHz, oLevel, oFb, oPhase, oAtt, oDec, oSus, oRel, oLoop, oVel, oSweep, oLfo, kOpParams };
constexpr int kPitchAmt = kGlobals + 4 * kOpParams, kPitchMs = kPitchAmt + 1;   // bass only
constexpr int kAlgos = 11, kWaves = 11, kLoops = 8;
struct Algo { uint8_t mod[4]; uint8_t carriers; };                    // mod[x]: bit mask of the operators that modulate x
constexpr Algo kAlgo[kAlgos] = {
    { { 2, 4, 8, 0 }, 1 }, { { 2, 12, 0, 0 }, 1 }, { { 6, 0, 8, 0 }, 1 }, { { 6, 8, 8, 0 }, 1 }, { { 14, 0, 0, 0 }, 1 }, { { 0, 4, 8, 0 }, 3 },
    { { 0, 12, 0, 0 }, 3 }, { { 2, 0, 8, 0 }, 5 }, { { 8, 8, 8, 0 }, 7 }, { { 0, 0, 8, 0 }, 7 }, { { 0, 0, 0, 0 }, 15 } };

inline double wrap (double p) { return p - std::floor (p); }
constexpr int kTab = 4096;
struct Tables                                                         // saw 3/8/32, square 3/8/32 (harmonic counts), triangle
{
    std::array<std::array<float, kTab + 1>, 7> t {};
    Tables()
    {
        static constexpr int cnt[3] { 3, 8, 32 };
        for (int w = 0; w < 7; ++w)
        {
            double pk = 0; static double y[kTab];
            for (int i = 0; i < kTab; ++i)
            {
                double s = 0; const double x = kTau * i / kTab;
                if (w < 3) for (int n = 1; n <= cnt[w]; ++n) s += std::sin (n * x) / n;
                else if (w < 6) for (int n = 0; n < cnt[w - 3]; ++n) s += std::sin ((2 * n + 1) * x) / (2 * n + 1);
                else for (int n = 0; n < 12; ++n) s += (n % 2 ? -1.0 : 1.0) * std::sin ((2 * n + 1) * x) / ((2 * n + 1) * (2 * n + 1));
                y[i] = s; pk = std::max (pk, std::abs (s));
            }
            for (int i = 0; i < kTab; ++i) t[(size_t) w][(size_t) i] = (float) (y[i] / pk);
            t[(size_t) w][kTab] = t[(size_t) w][0];
        }
    }
};
inline const Tables& tables() { static const Tables t; return t; }    // Engine::prepare() calls this off the audio thread

struct Op { int wave = 0; double ratio = 1, hz = 0, lev = 0, fb = 0, phase = 0, att = 1, dec = 1, sus = 1, rel = 1, loop = 0; bool sweep = false, lfo = false, car = false; };
struct Plan
{
    Op op[4]; int algo = 0; double os = 96000, f0 = 46, tone = 20000, idx = 1, norm = 1, end = 1e9, idxEnd = -1, idxFade = 1;
    int ftype = 0; double fcut = 1000, freso = 0, fenv = 0, fdec = 1;
    int lwave = 0, ldest = 0; double linc = 0, lpitch = 0, lamt = 0, pitchSt = 0, pitchDec = 1;
};
struct Context { double os = 96000, f0 = 46, t16 = 9600, end = 1e9, accent = 1, idx = 1, dark = .5, depth = .5; bool bass = false; };   // t16 and end in samples at os

inline double lvl (double d) { return d <= -59.9 ? 0.0 : std::pow (10.0, d * 0.05); }
inline int stepOf (float v, int n) { return std::clamp ((int) std::lround (v), 0, n - 1); }
inline Plan makePlan (const float* p, const Context& c)
{
    Plan q; q.os = c.os; q.f0 = c.f0; q.end = c.end; q.algo = stepOf (p[gAlgo], kAlgos); const double x = 2 * c.dark - 1, ms = .001 * c.os * p[gTime];
    q.tone = p[gTone] * std::exp2 (-1.6 * x); q.idx = 2 * c.idx * std::exp2 (-.75 * x);   // a modulator at 0 dB swings its target by two cycles
    static constexpr double beats[kLoops] { 0, 0, 2, 1, 2 / 3.0, .5, 1 / 3.0, .25 }; double sum = 0;
    for (int i = 0; i < 4; ++i)
    {
        const float* o = p + kGlobals + i * kOpParams; Op& r = q.op[i]; r.wave = stepOf (o[oWave], kWaves); r.car = (kAlgo[q.algo].carriers >> i & 1) != 0;
        const int co = stepOf (o[oCoarse], 49); r.ratio = (co == 0 ? .5 : co) + o[oFine] * .001; r.hz = o[oFixed] > .5f ? (double) o[oHz] : 0.0;
        r.lev = lvl (o[oLevel]) * std::min (4.0, std::pow (10.0, -1.2 * o[oVel] * (1 - c.accent))); r.fb = .4 * o[oFb]; r.phase = o[oPhase] / 360.0;
        r.att = std::max (1.0, o[oAtt] * ms); r.dec = std::max (1.0, o[oDec] * ms); r.sus = o[oSus]; if (r.car && c.depth != .5) r.sus = std::clamp (r.sus + .4 * (c.depth - .5), 0.0, 1.0);
        r.rel = std::clamp (o[oRel] * ms, 1.0, std::max (1.0, .9 * c.end)); const int lp = stepOf (o[oLoop], kLoops); r.loop = lp == 0 ? 0 : lp == 1 ? r.att + r.dec : beats[lp] * c.t16;
        r.sweep = o[oSweep] > .5f; r.lfo = o[oLfo] > .5f; if (r.car) sum += lvl (o[oLevel]);
    }
    q.norm = 1 / std::max (1.0, sum);
    q.ftype = stepOf (p[gFType], 6); q.fcut = p[gFCut] * std::exp2 (-x); q.freso = p[gFReso]; q.fenv = p[gFEnv]; q.fdec = std::exp (-5 / std::max (1.0, p[gFDec] * ms));
    static constexpr double sync[7] { 4, 2, 4 / 3.0, 1, 2 / 3.0, .5, .25 }; const int lm = stepOf (p[gLMode], 3); q.lwave = stepOf (p[gLWave], 6);
    q.linc = lm == 2 ? 1 / (sync[stepOf (p[gLSync], 7)] * c.t16) : p[gLHz] * (lm == 1 ? c.f0 / 46.25 : 1.0) / c.os; q.lpitch = p[gLPitch]; q.ldest = stepOf (p[gLDest], 4); q.lamt = p[gLAmt];
    if (c.bass) { q.pitchSt = p[kPitchAmt]; q.pitchDec = std::exp (-5 / std::max (1.0, p[kPitchMs] * ms)); }
    return q;
}

struct Svf                                                            // trapezoidal state-variable filter
{
    double a1 = 0, a2 = 0, a3 = 0, k = 1, s1 = 0, s2 = 0;
    void reset() { s1 = s2 = 0; }
    void set (double f, double kk, double fs) { const double g = std::tan (.5 * kTau * f / fs); k = kk; a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    void run (double x, double& lo, double& bp) { const double v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; lo = v2; bp = v1; }
};

class Voice
{
public:
    // cycles: how far the base phase has already run at the first sample
    void start (const Plan& q, double cycles)
    {
        p = q; n = 0; fe = 1; pe = p.pitchSt; lph = 0; sh = 0; lrng = 0x6D2B79F5u; f1.reset(); f2.reset();
        for (int i = 0; i < 4; ++i) { St& s = st[i]; s = St {}; const Op& o = p.op[i]; s.ph = wrap (cycles * (o.hz > 0 ? o.hz / p.f0 : o.ratio) + o.phase); s.dc = std::exp (-5 / o.dec); s.rng = 0x9E3779B9u + 0x1234567u * (uint32_t) i; }
        (void) rand (lrng); sh = rand (lrng);
    }
    // inc: the module's pitch in cycles per sample with its sweep, slide or glide; inc0: without the kick's sweep. idxMul: extra FM depth
    double next (double inc, double inc0, double idxMul)
    {
        const bool ctl = (n & 7) == 0; const double t = (double) n;
        double l = 0; if (p.lpitch != 0 || p.ldest != 0) l = lfo();
        if (ctl && p.pitchSt != 0) pm = std::exp2 (pe / 12);
        pe *= p.pitchDec; const double lp = p.lpitch != 0 ? std::exp2 (p.lpitch * l / 12) : 1.0;
        double ix = p.idx * idxMul, vol = p.norm;
        if (p.ldest == 1) ix *= std::max (0.0, 1 + p.lamt * l); else if (p.ldest == 2) vol *= 1 - std::abs (p.lamt) * (.5 - .5 * (p.lamt < 0 ? -l : l));
        if (p.idxEnd >= 0) { const double r = (p.idxEnd - t) / p.idxFade; ix *= r <= 0 ? 0.0 : r >= 1 ? 1.0 : .5 - .5 * psy32::sinCycle (wrap (.25 + .5 * r)); }
        const double rl = p.end - t; double out[4], y = 0; const Algo& al = kAlgo[p.algo];
        for (int i = 4; --i >= 0;)
        {
            const Op& o = p.op[i]; St& s = st[i]; if (o.lev <= 0) { out[i] = 0; continue; }
            double d = (o.hz > 0 ? o.hz / p.os : inc0 * o.ratio); if (o.sweep) d *= p.pitchSt != 0 ? pm * (inc / inc0) : inc / inc0; if (o.lfo) d *= lp;
            if (ctl) { const double f = d * p.os, g = std::clamp ((.45 * p.os - f) / (.05 * p.os), 0.0, 1.0); const double z = f / p.tone; s.w = o.car ? g : g / std::sqrt (1 + z * z); }
            // envelope: linear attack from the current level, exponential decay to sustain, a fade that ends with the note; loops restart it
            if (o.loop > 0 && s.t >= o.loop) { s.t -= o.loop; s.rise = true; s.from = s.e; s.at = std::max (o.att, .0005 * p.os); } else if (n == 0) { s.rise = true; s.from = 0; s.at = o.att; }
            if (s.rise) { s.e = s.from + (1 - s.from) * std::min (1.0, s.t / s.at); if (s.t >= s.at) s.rise = false; } else s.e = o.sus + (s.e - o.sus) * s.dc;
            s.t += 1; double e = s.e; if (rl < o.rel) { const double r = std::max (0.0, rl / o.rel); e *= r * r; }
            double m = 0; for (int j = i + 1; j < 4; ++j) if (al.mod[i] >> j & 1) m += out[j];
            m = m * ix; if (o.fb > 0) m += o.fb * .5 * (s.m1 + s.m2);
            const double v = o.wave == 0 ? psy32::sinCycle (wrap (s.ph + m)) : wave (o.wave, wrap (s.ph + m), s); s.m2 = s.m1; s.m1 = v;
            s.ph = wrap (s.ph + d); out[i] = v * o.lev * e * s.w; if (o.car) y += out[i];
        }
        y *= vol;
        if (p.ftype > 0)
        {
            if (ctl) { const double f = std::clamp (p.fcut * std::exp2 (p.fenv * fe + (p.ldest == 3 ? 3 * p.lamt * l : 0.0)), 20.0, .42 * p.os), k = 2 - 1.9 * p.freso; f1.set (f, k, p.os); if (p.ftype == 2) f2.set (f, 1.4, p.os); }
            double lo, bp; f1.run (y, lo, bp);
            if (p.ftype == 1) y = lo; else if (p.ftype == 2) { f2.run (lo, y, bp); } else if (p.ftype == 3) y = y - f1.k * bp - lo; else if (p.ftype == 4) y = f1.k * bp; else y = y - f1.k * bp;
        }
        fe *= p.fdec; ++n; return y;
    }
private:
    struct St { double ph = 0, e = 0, t = 0, from = 0, at = 1, dc = 0, m1 = 0, m2 = 0, w = 1; bool rise = true; uint32_t rng = 1; };
    static double rand (uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s * (2.0 / 4294967296.0) - 1.0; }
    static double wave (int w, double ph, St& s)
    {
        if (w == 10) return rand (s.rng);
        if (w == 1 || w == 2) { const double q = w == 1 ? 127 : 7; return std::floor (psy32::sinCycle (ph) * q + .5) / q; }   // 8-bit and 4-bit sine
        const auto& t = tables().t[(size_t) (w - 3)]; const double x = ph * kTab; const int i = std::min ((int) x, kTab - 1); return t[(size_t) i] + (x - i) * ((double) t[(size_t) i + 1] - t[(size_t) i]);
    }
    double lfo()
    {
        const double x = lph; double y = 0;
        switch (p.lwave) { case 0: y = psy32::sinCycle (x); break; case 1: y = x < .25 ? 4 * x : x < .75 ? 2 - 4 * x : 4 * x - 4; break; case 2: y = 2 * x - 1; break; case 3: y = 1 - 2 * x; break; case 4: y = x < .5 ? 1 : -1; break; default: y = sh; }
        lph += p.linc; if (lph >= 1) { lph = wrap (lph); sh = rand (lrng); } return y;
    }
    Plan p; St st[4]; Svf f1, f2; int64_t n = 0; double fe = 1, pe = 0, pm = 1, lph = 0, sh = 0; uint32_t lrng = 1;
};
} // namespace nrfm
