// Engine.h - joins kick, bass, sequencer and mix. No JUCE, no allocation after prepare(), no locks.
#pragma once
#include "AntiAlias.h"
#include "Clock.h"
#include "Env.h"
#include "Fm.h"
#include "Kick.h"
#include "Ladder.h"
#include "Macros.h"
#include "Mailbox.h"
#include "Osc.h"
#include "Pattern.h"
#include "Scope.h"
#include "Shape.h"
#include <vector>

namespace nr {
inline double dB (double d) { return d <= -59.9 ? 0.0 : std::pow (10.0, d * 0.05); }
constexpr double kTau = 6.283185307179586;

struct Biquad                                                     // transposed direct form II
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    void set (bool high, double f, double q, double fs)
    {
        const double w = kTau * std::min (f, 0.45 * fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al;
        b0 = (high ? 1 + c : 1 - c) * 0.5 / a0; b1 = (high ? -(1 + c) : 1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    double operator() (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};
struct HP4 { Biquad a, b; bool lr = true;
    void set (double f, double fs) { a.set (true, f, lr ? 0.70710678 : 0.54119610, fs); b.set (true, f, lr ? 0.70710678 : 1.30656296, fs); }
    void reset() { a.reset(); b.reset(); } double operator() (double x) { return b (a (x)); } };

using Params = std::array<float, kNumP>;
constexpr int kSlots = 4;
struct Patch { Params p {}; Groove g[kSlots]; double calG = 1, calP = 1, calG2 = 1, calP2 = 1; };   // build with finishPatch(); knobs are laid over p by setKnob()

struct Outs { float* kl = nullptr; float* kr = nullptr; float* bl = nullptr; float* br = nullptr; };   // separate kick and bass outputs, at mix level, before the safety limiter

struct Live                                                       // continuous controls, read every block
{
    float darkness = .5f, depth = .5f, intoBass = 0, roll = 1, kickGain = 1, bassGain = 1, out = 0.5f, phaseTrim = 0;
    float morph = .3f; int slot = 0, barPhaseTicks = 0;
    bool lock = true, mono = false, kickMute = false, bassMute = false, fill = false;
    bool mainKick = true, mainBass = true;                        // false: that part has its own output and leaves the main one
};

// ================================ bass ==========================================================
struct NotePlan
{
    double f0 = 46, midF0 = 46, level = 1, envOct = 0, slot = 4800, gate = 3000, rel = 300;   // samples at host rate
    double slot0 = 4800, glideAt = -1; double idxScale = 1, midScale = 1, dark = 0; bool startSub = true; double subGate = 3000;
    double subFadeFrom = -1, subFadeLen = 0;                      // overlap mode: sub enters as the kick's gate closes
    double slideSt = 0, slideLen = 1, talkDepth = 0, talkPeriod = 1, send = 0; double accent = 1, fmDark = .5, t16 = 4800, mGate = 3000, mRel = 300; nrsh::Plan sh;   // slide from the previous note, in-note wobble, echo send
};

class SubVoice
{
public:
    void start (int64_t n, double frac, const NotePlan& q, const Params& p, const psy::MacroTargets& m, double sr)
    {
        sh = q.sh; sh.amp = sh.amp && p[p_bsh_asub] > .5f; sh.pitch = sh.pitch && p[p_bsh_psub] > .5f; f0 = q.f0; rate = sr; t0 = (double) n - frac;
        o.setFreq (sh.pitch ? f0 * std::exp2 (sh.semis (frac) / 12) : q.f0, sr); o.noteOn (0, frac);
        const double h[4] { 1, dB (p[p_sub_h2Db]), dB (p[p_sub_h3Db] - q.dark * 3), dB (p[p_sub_h4Db] - q.dark * 8) };   // harmonic 2 and the fundamental never move
        double e = 0; int cnt = 0; double w[9] {};
        for (int i = 0; i < 9; ++i) { o.a[i] = i < 4 ? h[i] : 0; const double f = (i + 1) * q.f0;
            if (i >= 1 && f >= 200 && f <= 420) { w[i] = std::pow (10.0, -6 * std::log2 (f / 200) / 20); e += o.a[i] * o.a[i]; cnt++; } }
        const double t = dB (m.translateDb - q.dark * 12), need = std::sqrt (std::max (0.0, t * t - e));
        if (cnt > 0 && need > 0) { double s = 0; for (double x : w) s += x * x; s = need / std::sqrt (s);
            for (int i = 1; i < 9; ++i) o.a[i] += (i < 4 || i % 2 == 0 ? 1 : -1) * w[i] * s; }   // never against Body's own H2-H4
        lev = dB (p[p_sub_db]); acc = q.level; drive = dB (m.densDb); ceil = lev * 1.25; makeup = 1 / (1.25 * psy34::SoftClip { 0.7 }.f (1.3 * drive / 1.25) / 1.3 ); makeup = std::min (1.0, makeup);
        psyenv::BassShape s; const double t16 = q.slot0;
        const double pu = p[p_sub_punch];   // short sub under longer mids
        s.attack = p[p_sub_attMs] * .001 * sr; s.hold = m.bassHoldT16 * (1 - pu) * t16; s.decay = (p[p_amp_decay] + (0.3 - p[p_amp_decay]) * pu) * t16; s.sustain = m.bassSustain + (0.1 - m.bassSustain) * pu; s.curve = p[p_amp_curve]; s.attPow = p[p_amp_attPow];
        if (p[p_amp_attMs] > 10) s.attack = p[p_amp_attMs] * .001 * sr;
        env.startBass (n, frac, s, { q.subGate, q.rel }); fadeFrom = q.subFadeFrom; fadeLen = q.subFadeLen; on = true;
    }
    void choke (int64_t n, double len) { if (on) env.choke (n, len); }
    double next (int64_t n)
    {
        if (! on) return 0;
        if (env.finished (n)) { on = false; return 0; }
        const double t = (double) n - t0; if (sh.pitch && ((int) (t + .5) & 7) == 0) o.setFreq (std::min (4000.0, f0 * std::exp2 (sh.semis (t + 4) / 12)), rate);
        double h1 = 0; const double y = o.next (h1) + h1; h1 = 0;
        static const psy34::SoftClip sc { 0.7 };
        double v = ceil * sc.f (y * lev * drive * (sh.amp ? sh.ampAt (t) : env.body (n)) / ceil) * makeup * acc * env.gate (n);
        if (fadeFrom >= 0) v *= psyenv::raisedCos (((double) n - fadeFrom) / fadeLen);
        return v;
    }
    bool on = false;
private:
    nrsh::Plan sh; double f0 = 46, rate = 48000, t0 = 0; psy32::SubPartials<9> o; psyenv::NoteEnv env; double lev = 1, makeup = 1, acc = 1, drive = 1, ceil = 1, fadeFrom = -1, fadeLen = 1;
};

class MidVoice
{
public:
    // gainCal and preCal come from calibrate()
    void start (int64_t n, double frac, const NotePlan& q, const Params& p, const psy::MacroTargets& m, double hostSr, double gainCal, double preCal)
    {
        sr = hostSr; os = 2 * sr; n0 = n; sh = q.sh; t0 = (double) n - frac; filt.reset();
        saw.setFreq (q.midF0 * std::exp2 (q.slideSt / 12), os); saw.setShape (p[p_mid_hollow], 0.5); saw.setRemoveH1 (1); saw.noteOn (1 - .0022 * q.midF0, frac * 2);   // first edge 2.2 ms after the onset, whatever the note (reports 08, 50)
        pmMix = p[p_mid_pm]; inc = q.midF0 * std::exp2 (q.slideSt / 12) / os; car = p[p_mid_car]; mod = p[p_mid_mod]; pc = wrapC (frac * 2 * inc * car); pm = wrapC (frac * 2 * inc * mod);
        idx = m.pmIndex * q.idxScale / kTau; idxSus = p[p_mid_indexSus]; idxDec = std::exp (-1 / (p[p_mid_indexMs] * .001 * os)); ie = 1;
        fb = std::min (1.0f, p[p_mid_feedback]) / kTau; m1 = m2 = 0;
        noise = dB (p[p_mid_noiseDb]) * 0.6; rng = 0x1234567u;
        lad.reset(); lad.setDrive (1); lad.setReso (p[p_mid_reso] / 2.88);
        const double kt = std::exp2 (p[p_mid_keytrack] * std::log2 (q.midF0 / 46.25));
        const double dec = p[p_mid_decMs] * .001 * os, oct = std::max (0.0, p[p_mid_envOct] + q.envOct);
        cut.start (0, frac * 2, m.bassCutoffHz * kt, oct, dec, p[p_mid_envCurve], p[p_mid_envSus], psyenv::cutoffGrid (dec, p[p_mid_envCurve], oct));
        lp.set (false, sh.ftype > 0 ? 14000.0 * std::min (1.0, (double) m.midPostLpHz / p[p_mid_lpHz]) : (double) m.midPostLpHz, .70710678, os); lp.reset(); pre.set (q.midF0 * 1.5, os); pre.reset();
        post.set (q.midF0 * p[p_mid_hpRatio], sr); post.reset(); dec2.reset();
        dg = dB (p[p_mid_driveDb]) * preCal; gain = gainCal * dB (m.midDb) * dB (p[p_sub_db]) * .70710678 * q.level * q.midScale;
        glideAt = q.glideAt >= 0 ? 2 * q.glideAt : -1; glideLen = 2 * p[p_mid_slideMs] * .001 * sr; f0m = q.midF0; k = 0;
        slideSt = q.slideSt; slideLen = std::max (16.0, q.slideLen); talkDepth = q.talkDepth; talkPeriod = std::max (16.0, q.talkPeriod); send = q.send;
        pickG = dB (p[p_pick_db]) * dB (p[p_sub_db]) * q.level * q.midScale * q.midScale; pickD = std::exp (-1 / (p[p_pick_ms] * .001 * sr)); pickHp.set (true, 1400, .7, sr); pickHp.reset(); prng = 0x9E3779B9u;
        psyenv::BassShape s; const double t16 = q.slot0;
        s.attack = m.bassAttackMs * .001 * sr; s.hold = m.bassHoldT16 * t16; s.decay = p[p_amp_decay] * t16; s.sustain = m.bassSustain; s.curve = p[p_amp_curve]; s.attPow = p[p_amp_attPow];
        env.startBass (n, frac, s, { q.mGate, q.mRel });
        fmMix = p[p_bfm_mix]; if (fmMix > 0) { nrfm::Context c; c.os = os; c.f0 = q.midF0; c.t16 = 2 * q.t16; c.end = 2 * (q.mGate + q.mRel); c.accent = q.accent; c.idx = q.idxScale; c.dark = q.fmDark; c.bass = true; fm.start (nrfm::makePlan (&p[p_bfm_mix], c), frac * 2 * inc); }
        width = p[p_width];
        static constexpr double fc[6] { 120, 211, 370, 650, 1140, 2000 };
        for (int i = 0; i < 6; ++i) { const double t = std::tan (kTau * .5 * fc[i] / sr); apc[i] = (t - 1) / (t + 1); apz[i] = 0; }
        sideHp.lr = false; sideHp.set (200, sr); sideHp.reset();
        for (int i = 0; i < psy34::Decim2::kDelay; ++i) { const double a = gen(), b = gen(); (void) dec2.process (a, b); }   // hides the oversampler's delay
        on = true;
    }
    void choke (int64_t n, double len) { if (on) env.choke (n, len); }
    double next (int64_t n, double& side)
    {
        if (! on) return 0;
        if (env.finished (n)) { on = false; return 0; }
        const double a = gen(), b = gen(), e = (sh.amp ? sh.ampAt ((double) n - t0) : env.body (n)) * env.gate (n);
        double y = post (dec2.process (a, b)) * gain;
        double s = y; for (int i = 0; i < 6; ++i) { const double v = apc[i] * s + apz[i]; apz[i] = s - apc[i] * v; s = v; }
        side += width * sideHp (s) * e;
        const double pk = pickHp (white (prng)) * pickG; pickG *= pickD;
        return y * e + pk * env.gate (n);
    }
    // One note, without envelope: peak before the drive and RMS after the last high-pass.
    static void calibrate (const Params& p, const psy::MacroTargets& m, double f0, double sr, double& gainCal, double& preCal, bool open = false)
    {
        MidVoice v; NotePlan q; q.f0 = q.midF0 = f0; q.slot = q.slot0 = .1 * sr; q.gate = .09 * sr; q.rel = 100;
        const double srL = 48000;                                 // fixed rate: same calibration at every host rate
        q.slot = q.slot0 = .1 * srL; q.gate = q.mGate = .09 * srL; q.mRel = q.rel;
        if (open) { q.sh.ftype = nrsh::fLow12; q.sh.fcut = 18000; }                    // the replacement filter, wide open
        v.start (0, 0, q, p, m, srL, 1, 1);
        double pk = 1e-6; v.start (0, 0, q, p, m, srL, 1, 1); v.probe = &pk;
        const int n = (int) (.07 * srL); for (int i = 0; i < n; ++i) { v.gen(); v.gen(); }
        preCal = 1 / pk; v.probe = nullptr; v.start (0, 0, q, p, m, srL, 1, preCal); v.gain = 1;
        double e = 0, s = 0; for (int i = 0; i < n; ++i) { const double a = v.gen(), b = v.gen(), y = v.post (v.dec2.process (a, b)) * v.env.body (i); e += y * y; const double z = v.env.body (i); s += z * z; }
        gainCal = std::min (40.0, std::sqrt (s / std::max (1e-9, e)));
    }
    bool on = false; double send = 0;
private:
    static double wrapC (double p) { return p - std::floor (p); }
    static double white (uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s * (2.0 / 4294967296.0) - 1.0; }
    double gen()
    {
        if ((((int) k) & 15) == 0 && ((glideAt >= 0 && k >= glideAt) || (slideSt != 0 && k <= slideLen + 16) || sh.pitch))
        {
            double e = 0; if (glideAt >= 0 && k >= glideAt) e += psyenv::raisedCos ((k - glideAt) / glideLen);
            if (slideSt != 0) e += slideSt / 12 * (1 - psyenv::raisedCos (k / slideLen));
            if (sh.pitch) e += sh.semis (.5 * k + 4) / 12;
            const double f = std::min (sh.pitch ? .2 * os : 1e9, f0m * std::exp2 (e)); inc = f / os; saw.setFreq (f, os);
        }
        double lfo = 0; if (talkDepth > 0) { const double ph = k / talkPeriod; lfo = .5 - .5 * psy32::sinCycle (wrapC (ph + .25)); }
        double x = (1 - pmMix) * saw.next();
        if (pmMix > 0)
        {
            const double mo = psy32::sinCycle (wrapC (pm + fb * .5 * (m1 + m2))); m2 = m1; m1 = mo;
            x += pmMix * .7 * psy32::sinCycle (wrapC (pc + idx * (1 + .25 * talkDepth * lfo) * (idxSus + (1 - idxSus) * ie) * mo));
            pm = wrapC (pm + inc * mod); pc = wrapC (pc + inc * car); ie *= idxDec;
        }
        if (noise > 0) x += noise * white (rng);
        if (fmMix > 0) x += fmMix * (.7 * fm.next (inc, inc, 1 + .25 * talkDepth * lfo) - x);
        x = pre (x);
        double y;
        if (sh.ftype > 0)                                         // the filter section replaces the ladder; Talk, accents and Motion still move it
        {
            if ((((int) k) & 15) == 0) filt.set (sh.ftype, sh.cutoff (.5 * k) * (talkDepth > 0 ? std::exp2 (talkDepth * lfo) : 1.0), sh.freso, os);
            y = filt.run (x);
        }
        else { lad.setCutoff (talkDepth > 0 ? cut ((int64_t) k) * std::exp2 (talkDepth * lfo) : cut ((int64_t) k), os); y = lad.process (x); }
        if (probe) *probe = std::max (*probe, std::abs (y));
        y = lp (std::tanh (dg * y)); ++k;
        return y;
    }
    nrsh::Plan sh; nrsh::Filter filt; double t0 = 0; nrfm::Voice fm; double fmMix = 0; psy32::BassSaw saw; nlf::LadderNL<double> lad; psyenv::CutoffEnv cut; Biquad lp, pickHp; HP4 pre, post, sideHp; psy34::Decim2 dec2; psyenv::NoteEnv env;
    double sr = 48000, os = 96000, pmMix = 0, inc = 0, car = 1, mod = 1, pc = 0, pm = 0, idx = 0, idxSus = 0, idxDec = 0, ie = 1, fb = 0, m1 = 0, m2 = 0, noise = 0;
    double slideSt = 0, slideLen = 16, talkDepth = 0, talkPeriod = 16, dg = 1, gain = 1, glideAt = -1, glideLen = 1, f0m = 46, k = 0, width = 0, pickG = 0, pickD = 0, apc[6] {}, apz[6] {}; int64_t n0 = 0; uint32_t rng = 1, prng = 1; double* probe = nullptr;
};

// Short dark room for the bass mid only: finite sparse noise, so it ends exactly and renders repeat.
class Room
{
public:
    void prepare (double s) { sr = s; len = (int) (0.45 * s) + 8; buf.assign ((size_t) len * 2, 0.f); tap.assign (1024, {}); reset(); key = -1; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.f); w = 0; hp.reset(); for (auto& z : lz) z = 0; }
    void set (double ms, double hpHz, double damp)
    {
        hp.set (std::max (180.0, hpHz), sr);
        for (int i = 0; i < 3; ++i) la[i] = 1 - std::exp (-kTau * damp * std::pow (.45, i * .5) / sr);
        if (std::abs (ms - key) < .5) return; key = ms;
        const double T = ms * .001, Td = sr / 2000; n = 0; uint32_t s = 0xC0FFEE11u; double e = 0;
        auto u = [&s] { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s / 4294967296.0; };
        for (int m = 0; m < (int) (T * sr / Td) && n < 1000; ++m)
        {
            const double i = std::floor (m * Td + u() * (Td - 1)), t = i / sr; double g = std::pow (10.0, -3 * t / T);
            g *= psyenv::raisedCos ((T - t) / std::min (.02, .25 * T));
            tap[(size_t) n++] = { (int) (i + .004 * sr), (float) (u() < .5 ? -g : g) }; e += g * g;
        }
        for (int i = 0; i < n; ++i) tap[(size_t) i].g = (float) (tap[(size_t) i].g / std::sqrt (std::max (1e-9, e)));
    }
    double process (double x)
    {
        const int N = len; buf[(size_t) w] = buf[(size_t) (w + N)] = (float) hp (x); const float* h = buf.data() + w + N; double y = 0;
        for (int seg = 0; seg < 3; ++seg)
        {
            float s = 0; for (int i = n * seg / 3, e = n * (seg + 1) / 3; i < e; ++i) s += h[-tap[(size_t) i].d] * tap[(size_t) i].g;
            lz[seg] += la[seg] * (s - lz[seg]); y += lz[seg];
        }
        if (++w == N) w = 0;
        return y;
    }
private:
    struct Tap { int d = 0; float g = 0; }; std::vector<float> buf; std::vector<Tap> tap; HP4 hp; int len = 1; double la[3] {}, lz[3] {}, sr = 48000, key = -1; int w = 0, n = 0;
};

// Dub echo for the bass mid: tempo-synced, filtered inside the loop, and sent only to the stereo sides, so mono and the low end never change.
class Echo
{
public:
    void prepare (double s) { sr = s; len = (int) (1.25 * s) + 8; buf.assign ((size_t) len, 0.f); reset(); }
    void reset() { std::fill (buf.begin(), buf.end(), 0.f); w = 0; hp.reset(); lp.reset(); }
    void set (double delay, double feedback, double hpHz) { d = std::clamp ((int) std::lround (delay), 1, len - 1); fb = feedback; if (hpHz != hpKey) { hp.set (true, hpHz, .70710678, sr); lp.set (false, 2500, .70710678, sr); hpKey = hpHz; } }
    double process (double x)
    {
        int r = w - d; if (r < 0) r += len;
        const double y = lp (hp (buf[(size_t) r]));
        buf[(size_t) w] = (float) (x - fb * y);                   // sign flip each pass: repeats alternate sides
        if (++w == len) w = 0;
        return y;
    }
private:
    std::vector<float> buf; Biquad hp, lp; double sr = 48000, fb = 0, hpKey = -1; int len = 1, w = 0, d = 1;
};

// Kick-fed rumble (research3): the kick through a long, sparse, low-passed tail and a drive, ducked to silence while the
// kick plays and under every sub note, so it fills only the gaps and never sits under the kick/bass hand-over.
class Rumble
{
public:
    void prepare (double s) { sr = s; len = (int) (1.3 * s) + 8; buf.assign ((size_t) len * 2, 0.f); tap.assign (512, {}); key = -1; lpKey = -1; cOpen = 1 - std::exp (-1 / (.030 * sr)); cShut = 1 - std::exp (-1 / (.0015 * sr)); reset(); }
    void reset() { std::fill (buf.begin(), buf.end(), 0.f); w = 0; in.reset(); out.reset(); duck = 0; }
    void set (double ms, double lpHz, double driveDb)
    {
        if (lpHz != lpKey) { in.set (false, 2 * lpHz, .70710678, sr); out.set (false, lpHz, .70710678, sr); lpKey = lpHz; }
        dg = dB (driveDb); norm = 1 / std::tanh (dg * .5);
        if (std::abs (ms - key) < .5) return; key = ms;
        const double T = ms * .001, Td = sr / 300; n = 0; uint32_t s = 0x5EED1234u; double e = 0;
        auto u = [&s] { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s / 4294967296.0; };
        for (int m = 0; m < (int) (T * sr / Td) && n < 512; ++m)
        {
            const double i = std::floor (m * Td + u() * (Td - 1)), t = i / sr; double g = std::pow (10.0, -3 * t / T);
            g *= psyenv::raisedCos ((T - t) / std::min (.05, .25 * T));
            tap[(size_t) n++] = { (int) (i + .002 * sr), (float) (u() < .5 ? -g : g) }; e += (double) (float) g * (double) (float) g;
        }
        for (int i = 0; i < n; ++i) tap[(size_t) i].g = (float) (tap[(size_t) i].g / std::sqrt (std::max (1e-9, e)));
    }
    // x: the kick; open: 0 while kick or sub sound, else 1
    double process (double x, bool open)
    {
        const int N = len; buf[(size_t) w] = buf[(size_t) (w + N)] = (float) in (x); const float* h = buf.data() + w + N; double y = 0;
        for (int i = 0; i < n; ++i) y += (double) h[-tap[(size_t) i].d] * (double) tap[(size_t) i].g;
        if (++w == N) w = 0;
        duck += (open ? cOpen : cShut) * ((open ? 1.0 : 0.0) - duck);
        return out (norm * std::tanh (dg * y)) * duck;
    }
private:
    struct Tap { int d = 0; float g = 0; }; std::vector<float> buf; std::vector<Tap> tap; Biquad in, out; double sr = 48000, key = -1, lpKey = -1, dg = 1, norm = 1, duck = 0, cOpen = 0, cShut = 0; int len = 1, w = 0, n = 0;
};

// ---- timing and kick-window rules shared by the engine, the pattern generator and the MIDI export ----
inline double swingOfP (const Params& p) { return (2 * std::clamp (p[p_groove_swing], 50.f, 66.f) * .01 - 1) * 12.0 / psy::kTicksPerBeat; }
// Swing plus Push: timing offset of the sixteenth at tick t, in ticks.
inline double swingTicksP (const Params& p, double swing, int64_t t)
{
    double o = pmod (t, 24) == 12 ? swing * 48 : 0; const int64_t m = pmod (t, 48);
    if (m == 12) o += p[p_push_p2] * .12; else if (m == 24) o += p[p_push_p3] * .12; else if (m == 36) o += p[p_push_p4] * .12;
    return o;
}
// First bass note after a kick (no other note in between).
inline bool firstAfterKickP (const Bar& b, int j)
{
    int k = -1; for (int i = 0; i < b.nk; ++i) if (b.kick[i] < b.note[j].tick) k = std::max (k, (int) b.kick[i]);
    if (k < 0) return false;
    for (int i = 0; i < j; ++i) if (b.note[i].tick > k) return false;
    return true;
}
// Hand-off: notes that play without sub, so the kick may ring into them.
inline bool midOnlyP (const Params& p, const Bar& b, int j) { const int h = (int) p[p_seq_handoff]; return h == 1 ? b.note[j].accent == soft : h == 2 ? firstAfterKickP (b, j) : false; }
// Tightest kick-to-bass gap of a bar, in ticks; 192 if none.
inline double windowP (const Params& p, double swing, const Bar& b, const Bar& nextBar)
{
    double w = kBarTicks;
    for (int i = 0; i < b.nk; ++i)
    {
        const int k = b.kick[i]; double first = kBarTicks;
        for (int j = 0; j < b.nn; ++j) if (b.note[j].tick > k && ! midOnlyP (p, b, j)) { first = b.note[j].tick + swingTicksP (p, swing, b.note[j].tick) - k; break; }
        if (first >= kBarTicks) { first = kBarTicks; for (int j = 0; j < nextBar.nn; ++j) if (! midOnlyP (p, nextBar, j)) { first = kBarTicks - k + nextBar.note[j].tick; break; } }
        for (int j = 0; j < b.nk; ++j) if (b.kick[j] > k) { first = std::min (first, (double) (b.kick[j] - k)); break; }
        w = std::min (w, first);
    }
    return w;
}
inline int cycleSteps (const Params& p) { const int c = (int) std::lround (p[p_seq_cycle]); return c >= 1 ? c + 2 : 0; }   // knob 1..30 -> 3..32 sixteenths
inline GenSettings genSettings (const Params& p, const Groove& g, bool fill)
{
    GenSettings s { fill, p[p_groove_variation] * .01f, p[p_groove_dropouts] * .01f, p[p_groove_movement] * .01f, (int) p[p_groove_phraseBars], (int) p[p_groove_moveNotes], (int) p[p_groove_moveMode] };
    const double sw = swingOfP (p); for (int q = 0; q < 4; ++q) s.off[q] = swingTicksP (p, sw, 12 * q);
    s.handoff = (int) p[p_seq_handoff]; s.cycle = cycleSteps (p); s.guard = kBarTicks;
    for (int i = 0; i < g.nHome; ++i) s.guard = std::min (s.guard, windowP (p, sw, g.home[i], g.home[(i + 1) % g.nHome]));
    return s;
}

// ================================ engine ========================================================
struct Status { std::atomic<float> kickMs { 0 }, gapMs { 0 }, lossDb { 0 }, step { -1 }, scale { 1 }, settled { 0 }; std::atomic<int> bar { 0 }; std::atomic<uint32_t> clips { 0 }; };

class Engine
{
public:
    Status status; scope::Capture capture;

    void prepare (double s, int maxBlock)
    {
        (void) nrfm::tables(); sr = s; clock.prepare (s); kickLane.prepare (s); bassLane.prepare (s); kick.prepare (s); room.prepare (s); echo.prepare (s); rumble.prepare (s);
        kb.assign ((size_t) maxBlock + 1, 0.f); bb = sb = kb; now = 0; for (auto& v : sub) v.on = false; for (auto& v : mid) v.on = false; heldUntil = -1; rumShut = -1; patchDirty = true; fresh = true; gk.prepare (s, 20); gb.prepare (s, 20); go.prepare (s, 20);
    }
    void prepareSoft() { silence (now); }                              // host reset: fade out, keep everything else
    // Taken over at the next bar line, or at once when stopped. Knobs wait with it, so nothing changes by halves.
    void setPatch (const Patch& p) { pending = p; hasPending = true; pendingAge = 0; }
    void setKnob (int id, float v) { if (! hasPending) patch.p[(size_t) id] = v; }
    float param (int id) const { return patch.p[(size_t) id]; }
    // Message thread: level calibration of the bass mid, from the preset's own values only, so a saved project always reopens the same.
    static void finishPatch (Patch& q, float styleCut = 0)
    {
        (void) styleCut; psy::MacroTargets m {}; const Params& p = q.p; m.bassCutoffHz = p[p_mid_cutHz]; m.midPostLpHz = p[p_mid_lpHz]; m.pmIndex = p[p_mid_index]; m.bassAttackMs = p[p_amp_attMs];
        m.bassSustain = p[p_amp_sustain]; m.bassHoldT16 = p[p_amp_hold]; m.midDb = 0;
        MidVoice::calibrate (p, m, 440 * std::exp2 ((p[p_root] - 69) / 12.0), 48000, q.calG, q.calP);
        MidVoice::calibrate (p, m, 440 * std::exp2 ((p[p_root] - 69) / 12.0), 48000, q.calG2, q.calP2, true);
    }

    // out: left/right (right may be null). stems, if given, receive kick and bass mid-channel before the output gain.
    void process (const psy::HostTime& h0, const Live& lv, float* L, float* R, int n, float* stemK = nullptr, float* stemB = nullptr, Outs o = {})
    {
        psy::HostTime h = h0; int done = 0;
        while (done < n)
        {
            int m = n - done;
            if (hasPending || lv.slot != slot)
            {
                const bool run = h.playing && h.hasPpq && std::abs (h.ppq) < 1e8 && h.hasBpm && h.bpm > 1;
                const double spb = run ? 60.0 * sr / h.bpm : 0, at = run ? h.ppq - lv.barPhaseTicks / 48.0 : 0, left = run ? (std::ceil (at / 4 - 1e-7) * 4 - at) * spb : 0;
                if (left < 1 || ! clock.isRunning() || pendingAge > 5 * spb)
                { if (hasPending) { patch = pending; hasPending = false; } slot = std::clamp (lv.slot, 0, kSlots - 1); pendingAge = 0; patchDirty = true; }
                else { m = std::min (m, (int) std::ceil (left)); pendingAge += m; }
            }
            core (h, lv, L + done, R ? R + done : nullptr, m, stemK ? stemK + done : nullptr, stemB ? stemB + done : nullptr, { o.kl ? o.kl + done : nullptr, o.kr ? o.kr + done : nullptr, o.bl ? o.bl + done : nullptr, o.br ? o.br + done : nullptr });
            h.ppq += m * h.bpm / (60.0 * sr); if (h.hasLoop && h.ppq >= h.loopEnd && h0.ppq < h.loopEnd && h.loopEnd > h.loopStart) h.ppq = h.loopStart + std::fmod (h.ppq - h.loopEnd, h.loopEnd - h.loopStart);
            done += m;
        }
    }
private:
    void core (const psy::HostTime& host, const Live& lv, float* L, float* R, int n, float* stemK, float* stemB, const Outs& o)
    {
        live = lv; const Params& p = patch.p;
        gen = genSettings (p, groove(), live.fill);
        if (patchDirty) { cacheBar[0] = cacheBar[1] = INT64_MIN; patchDirty = false; }
        if (! sameGen (gen, lastGen)) cacheBar[0] = cacheBar[1] = INT64_MIN;
        lastGen = gen;
        clock.process (host, n);
        if (clock.change == psy::Change::stopped || clock.change == psy::Change::jumped) { silence (now); }
        bpm = clock.tempo(); t16 = 15.0 / bpm * sr; nEv = 0;
        swing = swingOfP (p);
        std::fill_n (kb.begin(), n, 0.f); std::fill_n (bb.begin(), n, 0.f); std::fill_n (sb.begin(), n, 0.f);
        kickLane.process (clock, 0.0, [this] (int64_t t, double&) { t -= live.barPhaseTicks; const int in = (int) pmod (t, kBarTicks); return in % kBeat == 0 || bar (t).hasKick (in); },
                          [this] (int s, double f, int64_t t) { t -= live.barPhaseTicks; const Bar& b = bar (t); const int in = (int) pmod (t, kBarTicks);
                              if (b.hasKick (in)) push ({ s, f, t, true }); else if (in % kBeat == 0) push ({ s, f, t, true, true }); });
        bassLane.process (clock, 0.5 * 12 / 48.0, [this] (int64_t t, double& off) { t -= live.barPhaseTicks; const bool on = bar (t).at ((int) pmod (t, kBarTicks)) != nullptr; off = swingOf (t); return on; },
                          [this] (int s, double f, int64_t t) { push ({ s, f, t - live.barPhaseTicks, false }); });
        clock.endBlock(); kickLane.endBlock (n); bassLane.endBlock (n);
        std::stable_sort (ev, ev + nEv, [] (const Ev& a, const Ev& b) { return a.s != b.s ? a.s < b.s : a.kick && ! b.kick; });

        gk.set (live.kickGain); gb.set (live.bassGain); go.set (live.out); if (fresh) { gk.snap (live.kickGain); gb.snap (live.bassGain); go.snap (live.out); fresh = false; }
        echoOn = p[p_echo_db] > -59;
        if (echoOn) { static constexpr double beats[3] { .5, .75, 1 }; echo.set (beats[std::clamp ((int) p[p_echo_time], 0, 2)] * 60.0 / bpm * sr, p[p_echo_fb], std::max (250.0, 3 * 440 * std::exp2 ((p[p_root] - 69) / 12.0))); echoG = dB (p[p_echo_db]); }
        rumOn = p[p_rumble_db] > -59; if (rumOn) { rumble.set (p[p_rumble_ms], p[p_rumble_lpHz], p[p_rumble_driveDb]); rumG = dB (p[p_rumble_db]); }
        roomOn = p[p_room_db] > -59; if (roomOn) { const auto m = targets(); room.set (p[p_room_ms], p[p_room_hpHz], m.roomDampHz); roomG = dB (p[p_room_db]); }
        int at = 0;
        for (int i = 0; i < nEv; ++i) { render (at, ev[i].s); at = ev[i].s; if (ev[i].kick) fireKick (ev[i]); else fireBass (ev[i]); }
        render (at, n);
        static const psy34::SoftClip safe { 0.95 }; constexpr double c = 0.966;                 // -0.3 dBFS
        for (int i = 0; i < n; ++i)
        {
            const double m = live.mainKick ? live.mainBass ? kb[(size_t) i] + bb[(size_t) i] : kb[(size_t) i] : live.mainBass ? bb[(size_t) i] : 0.f, side = live.mono ? 0.0 : sb[(size_t) i], sd = R == nullptr || ! live.mainBass ? 0.0 : side, g = go.next();
            if (o.kl) o.kl[i] = (float) (g * kb[(size_t) i]); if (o.kr) o.kr[i] = (float) (g * kb[(size_t) i]);
            if (o.bl) o.bl[i] = (float) (g * (bb[(size_t) i] + (o.br ? side : 0.0))); if (o.br) o.br[i] = (float) (g * (bb[(size_t) i] - side));
            const double pk = g * (std::abs (m) + std::abs (sd)); double lim = 1;
            if (pk > .95 * c) { lim = c * safe.f (pk / c) / pk; status.clips.fetch_add (1, std::memory_order_relaxed); }
            L[i] = (float) (g * lim * (m + sd)); if (R) R[i] = (float) (g * lim * (m - sd));
            if (stemK) stemK[i] = kb[(size_t) i]; if (stemB) stemB[i] = bb[(size_t) i];
        }
        now += n;
        if (clock.numSegments > 0) { const auto& g = clock.seg[clock.numSegments - 1]; const double b = (g.ppq - live.barPhaseTicks / 48.0) * 0.25; status.step = (float) ((b - std::floor (b)) * 16); status.bar = (int) std::floor (b); }
        else status.step = -1;
    }
public:
    double window (const Bar& b, const Bar& nextBar) const { return windowP (patch.p, swing, b, nextBar); }
    static bool firstAfterKick (const Bar& b, int j) { return firstAfterKickP (b, j); }
    bool midOnly (const Bar& b, int j) const { return midOnlyP (patch.p, b, j); }
private:
    struct Ev { int s = 0; double f = 0; int64_t t = 0; bool kick = false, mute = false; };
    void push (const Ev& e) { if (nEv < kEv) ev[nEv++] = e; }
    double swingTicks (int64_t t) const { return swingTicksP (patch.p, swing, t); }
    double swingOf (int64_t t) const { return swingTicks (t) / 48; }
    const Bar& bar (int64_t tick) { return barAt (psy::barIndex (tick, 0)); }
    const Bar& barAt (int64_t b) { const int s = (int) pmod (b, 2); if (cacheBar[s] != b) { cache[s] = resolveBar (groove(), gen, b); cacheBar[s] = b; } return cache[s]; }
    psy::MacroTargets targets() const
    {
        const Params& p = patch.p; psy::MacroTargets m {};
        m.kickToneHz = p[p_kick_toneHz]; m.clickLpHz = p[p_click_lpHz]; m.clickDb = p[p_click_db]; m.kickAttackDriveDb = p[p_kick_attDriveDb]; m.bassCutoffHz = p[p_mid_cutHz]; m.midPostLpHz = p[p_mid_lpHz];
        m.pmIndex = p[p_mid_index]; m.translateDb = p[p_sub_translateDb]; m.bassAttackMs = p[p_amp_attMs]; m.roomDampHz = p[p_room_dampHz]; m.bassSustain = p[p_amp_sustain]; m.bassHoldT16 = p[p_amp_hold];
        m.kickBodyFallDb = p[p_kick_fallDb]; m.kickBodyHold = p[p_kick_hold]; m.densDb = p[p_mix_densDb]; m.midDb = p[p_mid_db]; m.bassGate = p[p_amp_gate];
        return psy::applyMacros (m, live.darkness, live.depth);
    }
    void silence (int64_t at) { kick.stopAll(); for (auto& v : sub) v.choke (at, .003 * sr); for (auto& v : mid) v.choke (at, .003 * sr); heldUntil = -1; capture.abort(); kickGateEnd = -1; rumShut = -1; }

    void fireKick (const Ev& e)
    {
        const Params& p = patch.p; const int64_t b = psy::barIndex (e.t, 0);
        const Bar cur = barAt (b); const int in = (int) pmod (e.t, kBarTicks);
        // One kick length per pattern: from the home bars, shortened only if this bar has an earlier bass note.
        double w = window (cur, barAt (b + 1)); (void) barAt (b);
        for (int i = 0; i < groove().nHome; ++i) w = std::min (w, window (groove().home[i], groove().home[(i + 1) % groove().nHome]));
        double own = kBarTicks; for (int j = cur.nn - 1; j >= 0; --j) if (cur.note[j].tick > in && ! midOnly (cur, j)) own = cur.note[j].tick + swingTicks (cur.note[j].tick) - in;
        const double tickMs = 1250.0 / bpm * 1.0, T16 = 12 * tickMs, W = w * tickMs, use = std::min (W, T16 + p[p_kick_fill] * std::max (0.0, W - T16));
        const double ib = live.intoBass;
        double len = std::clamp (p[p_kick_len] * (1 + std::min (0.0, ib) * .45) * (use - p[p_kick_gapMs]), 40.0, (double) p[p_kick_capMs]);
        len = std::min (len, W - 2);
        const bool overlap = ib > 0.02; const double ownMs = own * tickMs;
        if (overlap) len = std::min (ownMs, W) + ib * .4 * T16;
        const auto m = targets(); psykick::KickParams k;
        k.fEnd = 440 * std::exp2 ((p[p_root] - 69) / 12.0);
        const double r16 = p[p_tempo_bpm] / bpm;
        const double maxSt = 12 * std::log2 (16000.0 / k.fEnd); k.clickSt = p[p_kick_clickSt]; k.clickMs = p[p_kick_clickMs]; k.bodySt = p[p_kick_bodySt]; k.bodyMs = p[p_kick_bodyMs] * std::clamp (r16, .7, 1.3);
        k.bodySt = std::min (k.bodySt, maxSt); k.clickSt = std::min (k.clickSt, maxSt - k.bodySt); k.bodyMs = std::min (k.bodyMs, .70 * len / std::log (std::max (1.5, k.bodySt / .25)));
        k.lenMs = len; k.hold = m.kickBodyHold; k.fallDb = overlap ? std::min (8.f, m.kickBodyFallDb) : m.kickBodyFallDb; k.fallCurve = p[p_kick_fallCurve]; k.fadeMs = overlap ? 25 : p[p_kick_fadeMs];
        k.harmEnd = overlap ? std::min ((double) p[p_kick_harmEnd], ownMs / len) : p[p_kick_harmEnd]; k.harmFadeMs = p[p_kick_harmFadeMs];
        k.driveDb = p[p_kick_driveDb]; k.toneHz = m.kickToneHz; k.h2Db = p[p_kick_h2Db]; k.h5TrimDb = p[p_kick_h5TrimDb]; k.tailHold = p[p_kick_tailHold];
        k.clipDb = m.densDb; k.zapHz = 1500 * std::exp2 (-2.6 * std::max (0.f, live.darkness - .5f)); k.zapTrimDb = std::clamp (p[p_kick_zapDb] - 18.0 * (live.darkness - .5), -24.0, 3.0);   // the sweep is most of the kick's treble
        k.attackMs = p[p_kick_attackMs]; k.dipDb = p[p_kick_dipDb]; for (int i = 0; i < cur.nk; ++i) if (cur.kick[i] == in && cur.ghost[i]) k.gainDb = p[p_kick_ghostDb];
        k.levelDb = m.clickDb + 20 * std::log10 (std::max (.05, 1 - (k.attackMs - .1) / 12)); k.decayMs = p[p_click_decayMs]; k.toneClickHz = p[p_click_hz]; k.noiseMix = p[p_click_noise]; k.hpHz = p[p_click_hpHz]; k.lpHz = m.clickLpHz;
        k.fmMix = p[p_kfm_mix];
        if (k.fmMix > 0)
        {
            nrfm::Context c; c.os = 2 * sr; c.f0 = k.fEnd; c.t16 = 2 * t16; c.end = len * .001 * c.os; c.accent = k.gainDb < 0 ? .4 : 1; c.dark = live.darkness; c.depth = live.depth; k.fm = nrfm::makePlan (&p[p_kfm_mix], c);
            if (overlap) { k.fm.idxEnd = std::min (ownMs, len) * .001 * c.os; k.fm.idxFade = .012 * c.os; }   // only a clean fundamental rings under the bass
        }
        {   // filter, amp ADSR and pitch envelope. A filter turns the phase of the fundamental, so the lock aims that much ahead
            nrsh::Context c; c.sr = 1; c.one = 1e-5; c.end = len * .001; c.accent = k.gainDb < 0 ? .4 : 1; c.dark = live.darkness; c.depth = live.depth; k.sh = nrsh::makePlan (&p[p_ksh_ftype], c);
        }
        const double onset = std::min (ownMs, W) * 1e-3, turn = nrsh::Filter::phase (k.sh.ftype, k.fEnd, k.sh.cutoff (std::min (onset, len * 1e-3)), k.sh.freso, sr);
        double loss = 0, scale = 1; const double target = live.phaseTrim / 360.0 - turn;
        if (live.lock) scale = psykick::lockPhase (k, W, target, overlap ? .04 : .10);
        {   // phase difference at the first bass note, for the display
            const double N = psykick::excessCycles (k.fEnd, k.clickSt, k.clickMs * 1e-3, k.bodySt, k.bodyMs * 1e-3, -1) + psykick::envelopeCycles (k, 1, onset); double d = k.fEnd * std::min (ownMs, W) * 1e-3 + N - target; d -= std::floor (d + .5);
            if (overlap) loss = 20 * std::log10 (std::max (.05, std::abs (std::cos (kTau * .5 * d))));
        }
        if (! e.mute && ! live.kickMute)
        {
            kick.trigger (k, 0); kickGateEnd = (double) now + e.s + len * .001 * sr; kickFade = (k.sh.amp ? std::min (k.sh.arel * 1e3, .9 * len) : std::min (k.fadeMs, .35 * len)) * .001 * sr; kickOverlap = overlap;
            if (own < kBarTicks && (ownMs - len) * .001 * sr < .040 * sr) rumShut = std::max (rumShut, (double) now + e.s + (ownMs + 2) * .001 * sr);   // no rumble in gaps under 40 ms
            status.kickMs = (float) len; status.gapMs = (float) (own >= kBarTicks ? 999 : ownMs - len); status.lossDb = (float) loss; status.scale = (float) scale;
        }
        if (in % kBeat == 0) capture.beginBeat (4 * t16, sr, e.mute || live.kickMute ? -1.f : (float) len, own < kBeat ? (float) ownMs : -1.f, (float) loss);
    }
    // ticks from t to the next event (kick or bass), swing included
    double nextEvent (int64_t t, bool bassOnly = false)
    {
        const int64_t b = psy::barIndex (t, 0); const int in = (int) pmod (t, kBarTicks); double best = 2 * kBarTicks; const double from = in + swingTicks (in);
        for (int q = 0; q < 2; ++q)
        {
            const Bar& x = barAt (b + q); const double o = q * kBarTicks;
            for (int i = 0; i < x.nn; ++i) { const double d = o + x.note[i].tick + swingTicks (x.note[i].tick) - from; if (o + x.note[i].tick > in) best = std::min (best, d); }
            if (! bassOnly) for (int i = 0; i < x.nk; ++i) if (o + x.kick[i] > in) best = std::min (best, o + x.kick[i] - from);
        }
        return best;
    }
    void fireBass (const Ev& e)
    {
        if (live.bassMute) return;
        const Params& p = patch.p; const Bar& b = bar (e.t); const Note* nt = b.at ((int) pmod (e.t, kBarTicks)); if (nt == nullptr) return;
        const Note note = *nt; const auto m = targets(); NotePlan q; const double tk = t16 / 12, roll = live.roll;
        const int j = (int) (nt - b.note); const bool first = firstAfterKick (b, j), follow = ! first && std::abs (note.semis) <= p[p_sub_follow];
        auto hz = [&p] (double st) { double f = 440 * std::exp2 ((p[p_root] + st - 69) / 12.0); if (f < 34) f *= 2; return f; };
        q.f0 = hz (follow ? note.semis : 0);                     // big moves and the note after a kick stay on the root in the sub
        q.midF0 = hz (note.semis) * std::exp2 (note.midSemis / 12.0); q.slot0 = t16;
        const int st = note.semis + note.midSemis; if (note.slide) { q.slideSt = lastMidSt - st; q.slideLen = 2 * p[p_mid_slideMs] * .001 * sr; } lastMidSt = st;
        q.talkDepth = p[p_talk_depth]; { static constexpr double rate[5] { 2, 4 / 3.0, 1, 2 / 3.0, .5 }; q.talkPeriod = 2 * rate[std::clamp ((int) p[p_talk_rate], 0, 4)] * t16; }
        q.send = ! echoOn ? 0.0 : p[p_echo_throw] < .5 ? 1.0 : (j == b.nn - 1 && pmod (psy::barIndex (e.t, 0) + 1, 4) == 0 ? 1.0 : 0.0);
        double lev = 0, gateMul = 1;
        if (note.accent == soft) { lev = p[p_acc_b1Db] * roll; q.envOct = p[p_acc_b1Oct] * roll; gateMul = 1 - (1 - p[p_acc_b1Len]) * roll; }
        else if (note.accent == ghost) { lev = p[p_acc_ghostDb]; q.envOct = -.7; gateMul = .5; }
        else if (note.lastOfBeat) q.envOct = p[p_acc_b3Oct] * roll;
        q.level = std::pow (10.0, lev / 20); q.accent = note.accent == soft ? .6 : note.accent == ghost ? .3 : 1; q.fmDark = live.darkness; q.t16 = t16;
        const double next = nextEvent (e.t) * tk; q.slot = next; q.rel = p[p_amp_relMs] * .001 * sr;
        const auto g = psyenv::fitGate (next, m.bassGate * std::max (.3, gateMul) * note.len * tk, q.rel, .003 * sr); q.gate = g.gate; q.rel = g.release;
        const bool ampOn = p[p_bsh_aon] > .5f; q.mGate = q.gate; q.mRel = q.rel;
        if (ampOn) { const auto r = psyenv::fitGate (next, m.bassGate * std::max (.3, gateMul) * note.len * tk, std::max (1.0, p[p_bsh_arel] * .001 * sr), .003 * sr, .8); q.mGate = r.gate; q.mRel = r.release; if (p[p_bsh_asub] > .5f) { q.gate = r.gate; q.rel = r.release; } }
        q.dark = std::max (0.f, 2 * live.darkness - 1);
        q.slot0 = std::min (t16, std::max (next, .4 * t16)); q.subGate = q.gate;
        if (note.glideTick >= 0) q.glideAt = (note.glideTick - note.tick) * tk;
        q.idxScale = 1 + p[p_mid_indexVar] * (2 * rnd (groove().seed, 9, pmod (e.t, 4 * kBarTicks)) - 1);
        // Fast rolls (slots under 60 ms): hold one sub note through the burst, retrigger only the mid.
        const int64_t abs = now + e.s;
        if (midOnly (b, j)) q.startSub = false;
        else if (abs < heldUntil) q.startSub = false;
        else if (next < .060 * sr)
        {
            double total = 0; int64_t t = e.t;
            for (int i = 0; i < 40; ++i) { const double d = nextEvent (t) * tk; total += d; t += (int64_t) std::llround (d / tk); if (bar (t).at ((int) pmod (t, kBarTicks)) == nullptr || bar (t).hasKick ((int) pmod (t, kBarTicks)) || d >= .060 * sr) break; }
            const auto h = psyenv::fitGate (total, total, q.rel, .003 * sr); q.subGate = h.gate; heldUntil = abs + (int64_t) (total - 2);
        }
        if (kickOverlap && kickGateEnd > (double) abs) { q.subFadeFrom = kickGateEnd - kickFade; q.subFadeLen = kickFade; }
        const int64_t mLen = (int64_t) std::max (4.f, p[p_morph_bars]) * kBarTicks;   // Morph: slow drift of the mid only, a pure function of position
        const double ph = std::sin (kTau * (double) pmod (e.t, mLen) / (double) mLen);
        if (p[p_motion_depth] > 0)                                  // Motion: a brightness cycle of 3-16 steps against the bar
        {
            const double dp = p[p_motion_depth], v = rnd (groove().seed, 10, pmod ((int64_t) std::floor (e.t / 12.0), (int64_t) std::max (3.f, p[p_motion_cycle])));
            q.envOct += 1.5 * dp * v; q.idxScale *= 1 + .8 * dp * (v - .5); q.midScale = dB (2 * dp * (v - .5));
        }
        q.idxScale *= 1 + .5 * live.morph * ph; q.midScale *= dB (3.0 * live.morph * ph - 10.0 * (live.darkness - .5));   // the drive would otherwise refill what the filter removes
        { nrsh::Context c; c.sr = sr; c.end = q.mGate + q.mRel; c.accent = q.accent; c.dark = live.darkness; c.depth = live.depth; c.key = q.midF0 / 46.25; c.envOct = q.envOct; q.sh = nrsh::makePlan (&p[p_bsh_ftype], c); }
        if (q.startSub) { sub[si].choke (abs, .002 * sr); si ^= 1; sub[si].start (abs, e.f, q, p, m, sr); if (next - q.subGate - q.rel < .040 * sr) rumShut = std::max (rumShut, (double) abs + next + .002 * sr); }
        mid[mi].choke (abs, .002 * sr); mi ^= 1; mid[mi].start (abs, e.f, q, p, m, sr, q.sh.ftype > 0 ? patch.calG2 : patch.calG, q.sh.ftype > 0 ? patch.calP2 : patch.calP);
    }
    void render (int a, int b)
    {
        if (b <= a) return; kick.renderAdd (kb.data() + a, b - a);
        for (int i = a; i < b; ++i)
        {
            const int64_t n = now + i; double side = 0; const double m0 = mid[0].next (n, side), m1 = mid[1].next (n, side); double md = m0 + m1;
            if (roomOn) md += roomG * room.process (md);
            if (echoOn) side += echoG * echo.process (m0 * mid[0].send + m1 * mid[1].send);
            const double g = gb.next();
            static const psy34::SoftClip cap { 0.75 };            // only peaks that would stand above the kick
            bb[(size_t) i] = (float) (g * .92 * cap.f ((sub[0].next (n) + sub[1].next (n) + md) / .92)); sb[(size_t) i] = (float) (g * side);
            if (rumOn) kb[(size_t) i] = (float) (kb[(size_t) i] + rumG * rumble.process (kb[(size_t) i], (double) n + 1e-6 >= kickGateEnd && (double) n + 1e-6 >= rumShut && ! sub[0].on && ! sub[1].on));
            kb[(size_t) i] *= gk.next();
        }
        capture.push (kb.data() + a, bb.data() + a, b - a);
    }
    static constexpr int kEv = 256; Ev ev[kEv]; int nEv = 0;
    Patch patch; Live live; GenSettings gen, lastGen; Bar cache[2]; int64_t cacheBar[2] { INT64_MIN, INT64_MIN }; bool patchDirty = true;
    psy::Clock clock; psy::Lane kickLane, bassLane; psykick::KickEngine kick; SubVoice sub[2]; MidVoice mid[2]; int si = 0, mi = 0; Room room; Echo echo; Rumble rumble; gio::Ramp gk, gb, go;
    std::vector<float> kb, bb, sb; double sr = 48000, bpm = 150, t16 = 4800, swing = 0, roomG = 0, pendingAge = 0, kickGateEnd = -1, kickFade = 1; bool roomOn = false, kickOverlap = false, echoOn = false, rumOn = false; double echoG = 0, rumG = 0, rumShut = -1; int lastMidSt = 0;
    int64_t now = 0, heldUntil = -1; Patch pending; bool hasPending = false, fresh = true; int slot = 0; const Groove& groove() const { return patch.g[slot]; }
};
} // namespace nr
