// FM operator tests: every routing against a plain reference, Bessel sidebands, note ends, and kick phase. Exit code 0 = pass.
#include "../Source/dsp/Engine.h"
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
using namespace nr;
static int fails = 0;
#define CHECK(c, ...) do { if (! (c)) { ++fails; printf ("FAIL %s: ", #c); printf (__VA_ARGS__); printf ("\n"); } } while (0)
static std::vector<float> flat (int algo) { std::vector<float> p ((size_t) nrfm::kPitchMs + 1, 0.f); p[nrfm::gAlgo] = (float) algo; p[nrfm::gTone] = 1e9f; p[nrfm::gTime] = 1; p[nrfm::gFCut] = 1000; p[nrfm::gFDec] = 50; p[nrfm::gLHz] = 5; p[nrfm::kPitchMs] = 50;
    for (int i = 0; i < 4; ++i) { float* o = &p[(size_t) (nrfm::kGlobals + i * nrfm::kOpParams)]; o[nrfm::oCoarse] = (float) (i + 1); o[nrfm::oHz] = 100; o[nrfm::oLevel] = -60; o[nrfm::oAtt] = 0; o[nrfm::oDec] = 10; o[nrfm::oSus] = 1; o[nrfm::oRel] = .001f; } return p; }
static float& op (std::vector<float>& p, int i, int k) { return p[(size_t) (nrfm::kGlobals + i * nrfm::kOpParams + k)]; }
static double harm (const std::vector<double>& y, int per, int h) { double a = 0, b = 0; for (size_t i = 0; i < y.size(); ++i) { const double w = kTau * h * (double) i / per; a += y[i] * std::sin (w); b += y[i] * std::cos (w); } return 2 * std::hypot (a, b) / (double) y.size(); }
static double bessel (int n, double x) { double t = 1, s = 0; for (int i = 1; i <= n; ++i) t *= x / 2 / i; for (int k = 0; k < 40; ++k) { s += t; t *= -x * x / 4 / ((k + 1.0) * (k + 1 + n)); } return s; }   // Apple's library has no std::cyl_bessel_j
int main()
{
    const double os = 96000, f0 = 50, inc = f0 / os; const int per = 1920;
    // What each of the eleven routings must compute, written out by hand. s(x) = sin(2 pi x); a..d = operator phases; I = 2 cycles * level
    using F = std::function<double (double, double)>; auto s = [] (double x) { return std::sin (kTau * x); }; const double lv = .25;
    const F ref[11] {
        [&] (double t, double I) { return s (t + I * s (2 * t + I * s (3 * t + I * s (4 * t)))); },
        [&] (double t, double I) { return s (t + I * s (2 * t + I * (s (3 * t) + s (4 * t)))); },
        [&] (double t, double I) { return s (t + I * (s (2 * t) + s (3 * t + I * s (4 * t)))); },
        [&] (double t, double I) { return s (t + I * (s (2 * t + I * s (4 * t)) + s (3 * t + I * s (4 * t)))); },
        [&] (double t, double I) { return s (t + I * (s (2 * t) + s (3 * t) + s (4 * t))); },
        [&] (double t, double I) { return s (t) + s (2 * t + I * s (3 * t + I * s (4 * t))); },
        [&] (double t, double I) { return s (t) + s (2 * t + I * (s (3 * t) + s (4 * t))); },
        [&] (double t, double I) { return s (t + I * s (2 * t)) + s (3 * t + I * s (4 * t)); },
        [&] (double t, double I) { const double d = I * s (4 * t); return s (t + d) + s (2 * t + d) + s (3 * t + d); },
        [&] (double t, double I) { return s (t) + s (2 * t) + s (3 * t + I * s (4 * t)); },
        [&] (double t, double) { return s (t) + s (2 * t) + s (3 * t) + s (4 * t); } };
    nrfm::Context c; c.os = os; c.f0 = f0; c.end = 1e9;
    for (int a = 0; a < 11; ++a)
    {
        auto p = flat (a); for (int i = 0; i < 4; ++i) op (p, i, nrfm::oLevel) = (float) (20 * std::log10 (lv));
        nrfm::Voice v; v.start (nrfm::makePlan (p.data(), c), 0); double e = 0; for (int n = 0; n < 9600; ++n) { const double y = v.next (inc, inc, 1), r = lv * ref[a] (n * inc, 2 * lv); if (n > 1) e = std::max (e, std::abs (y - r)); }
        CHECK (e < 1e-5, "algorithm %d differs from its formula by %g", a + 1, e);
    }
    {   // carrier 20, modulator 1: sidebands follow the Bessel functions
        auto p = flat (0); op (p, 0, nrfm::oCoarse) = 20; op (p, 0, nrfm::oLevel) = 0; op (p, 1, nrfm::oCoarse) = 1; const double beta = 3; op (p, 1, nrfm::oLevel) = (float) (20 * std::log10 (beta / (2 * kTau)));
        nrfm::Voice v; v.start (nrfm::makePlan (p.data(), c), 0); std::vector<double> y; for (int n = 0; n < per * 11; ++n) { const double x = v.next (inc, inc, 1); if (n >= per) y.push_back (x); }
        for (int k = -6; k <= 6; ++k) { const double J = std::abs (bessel (std::abs (k), beta)), m = harm (y, per, 20 + k); CHECK (std::abs (m - J) < 2e-4, "sideband %d is %.4f, theory %.4f", k, m, J); }
    }
    {   // fixed frequency, coarse 0.5, fine, LFO vibrato leaves other operators alone, release ends on the note end
        auto cross = [&] (std::vector<float>& p, double end) { nrfm::Context q = c; q.end = end; nrfm::Voice v; v.start (nrfm::makePlan (p.data(), q), 0); double l = 0; int k = 0; for (int n = 0; n < 96000; ++n) { const double y = v.next (inc * 2, inc, 1); k += l < 0 && y >= 0; l = y; } return k; };
        auto p = flat (10); op (p, 0, nrfm::oLevel) = 0; op (p, 0, nrfm::oFixed) = 1; op (p, 0, nrfm::oHz) = 230; CHECK (std::abs (cross (p, 1e9) - 230) <= 1, "fixed %d", cross (p, 1e9));
        op (p, 0, nrfm::oFixed) = 0; op (p, 0, nrfm::oCoarse) = 0; CHECK (std::abs (cross (p, 1e9) - 25) <= 1, "coarse 0.5 gave %d", cross (p, 1e9));
        op (p, 0, nrfm::oCoarse) = 3; op (p, 0, nrfm::oFine) = 500; CHECK (std::abs (cross (p, 1e9) - 175) <= 1, "fine gave %d", cross (p, 1e9));
        op (p, 0, nrfm::oSweep) = 1; CHECK (std::abs (cross (p, 1e9) - 350) <= 1, "sweep gave %d", cross (p, 1e9));
        op (p, 0, nrfm::oRel) = 50; nrfm::Context q = c; q.end = 9600; nrfm::Voice v; v.start (nrfm::makePlan (p.data(), q), 0); double before = 0, after = 0; for (int n = 0; n < 12000; ++n) { const double y = std::abs (v.next (inc, inc, 1)); if (n < 4800) before = std::max (before, y); if (n >= 9600) after = std::max (after, y); } CHECK (before > .99 && after == 0, "release %.3f then %.5f", before, after);
    }
    for (int lp = 1; lp < nrfm::kLoops; ++lp)                         // loops restart as often as they say, without a jump
    {
        auto p = flat (10); op (p, 0, nrfm::oLevel) = 0; op (p, 0, nrfm::oFixed) = 1; op (p, 0, nrfm::oHz) = 10; op (p, 0, nrfm::oPhase) = 90; op (p, 0, nrfm::oAtt) = 1; op (p, 0, nrfm::oDec) = 9; op (p, 0, nrfm::oSus) = 0; op (p, 0, nrfm::oLoop) = (float) lp;
        nrfm::Context q = c; q.t16 = 9600; nrfm::Plan pl = nrfm::makePlan (p.data(), q); pl.op[0].hz = 1e-6; nrfm::Voice v; v.start (pl, 0); double l = 0, jump = 0; int up = 0; bool rise = false; const int N = 192000; for (int n = 0; n < N; ++n) { const double y = v.next (inc, inc, 1); jump = std::max (jump, std::abs (y - l)); const bool r = y > l; up += r && ! rise; rise = r; l = y; }
        CHECK (std::abs (up - N / pl.op[0].loop) <= 1.01, "loop %d restarted %d times, expected %.1f", lp, up, N / pl.op[0].loop); CHECK (jump < .03, "loop %d jumps %.3f", lp, jump);
    }
    const double sr = 48000; auto patchOf = [] (int i) { Patch p; const auto& d = kPresets[i]; std::copy (d.v, d.v + kNumP, p.p.begin()); for (auto& g : p.g) { g.style = d.style; g.row = d.row; } parseBars (d.home, p.g[0].home, p.g[0].nHome); parseBars (d.turns, p.g[0].turn, p.g[0].nTurn); return p; };
    auto run = [&] (Patch p, int n, std::vector<float>& K, std::vector<float>& B, float dark = .5f, float into = 0) { auto e = std::make_unique<Engine>(); e->prepare (sr, 512); Engine::finishPatch (p); e->setPatch (p); Live lv; lv.darkness = dark; lv.intoBass = into; K.assign ((size_t) n, 0); B = K; std::vector<float> L (512), R (512); const double bpm = p.p[p_tempo_bpm];
        for (int a = 0; a + 512 <= n; a += 512) { psy::HostTime h; h.playing = h.hasPpq = h.hasBpm = true; h.bpm = bpm; h.ppq = a * bpm / (60 * sr); e->process (h, lv, L.data(), R.data(), 512, &K[(size_t) a], &B[(size_t) a]); } };
    std::mt19937 rg (5); auto u = [&] { return (float) (rg() / 4294967296.0); };
    for (int it = 0; it < 60; ++it)                                   // whatever the operators do, the kick is silent once the bass starts
    {
        Patch p = patchOf ((int) (u() * kNumPresets)); for (int k = p_kfm_mix; k < kNumP; ++k) p.p[(size_t) k] = kPInfo[k].lo + u() * (kPInfo[k].hi - kPInfo[k].lo); p.p[p_kfm_mix] = p.p[p_bfm_mix] = 1; p.p[p_room_db] = p.p[p_echo_db] = p.p[p_rumble_db] = -60; p.p[p_seq_handoff] = 0;
        std::vector<float> K, B; run (p, 96000, K, B); double w = 0, pk = 0; bool ok = true; for (size_t s = 0; s < K.size(); ++s) { ok = ok && std::isfinite (K[s]) && std::isfinite (B[s]); pk = std::max (pk, (double) std::abs (K[s])); if (std::abs (B[s]) > 1e-4) w = std::max (w, (double) std::abs (K[s])); }
        CHECK (ok && w < 1e-3 && pk < 2, "random FM %d: kick under bass %.4f, kick peak %.2f", it, w, pk);
    }
    {   // a plain sine operator that follows the sweep has the body's phase, so Phase lock still holds
        Patch p = patchOf (0); p.p[p_click_db] = -60; p.p[p_kick_driveDb] = 0; p.p[p_kick_h2Db] = -60; p.p[p_mix_densDb] = 0; std::vector<float> a, b, z; run (p, 4096, a, z); p.p[p_kfm_mix] = 1; p.p[p_kfm_a_dec] = 5000; p.p[p_kfm_a_sus] = 1; p.p[p_kfm_b_level] = -60; run (p, 4096, b, z);
        double la = 0, lb = 0; int na = 0, nb = 0, off = 0; int za[16] {}, zb[16] {}; for (int s = 600; s < 4000; ++s) { if (la < 0 && a[(size_t) s] >= 0 && na < 16) za[na++] = s; if (lb < 0 && b[(size_t) s] >= 0 && nb < 16) zb[nb++] = s; la = a[(size_t) s]; lb = b[(size_t) s]; }
        for (int k = 0; k < std::min (na, nb); ++k) off = std::max (off, std::abs (za[k] - zb[k])); CHECK (na >= 3 && na == nb && off <= 1, "kick operator drifts from the body: %d and %d cycles, %d samples apart", na, nb, off);
    }
    for (int i = 0; i < kNumPresets; ++i) if (kPresets[i].v[p_bfm_mix] > 0)   // Darkness reaches the operators and leaves the low end alone
    {
        double hi[2], lo[2], bs[2]; for (int d = 0; d < 2; ++d) { std::vector<float> K, B; run (patchOf (i), 96000, K, B, (float) d); Biquad h1, h2, l1, l2; h1.set (true, 2000, .54, sr); h2.set (true, 2000, 1.31, sr); l1.set (false, 90, .54, sr); l2.set (false, 90, 1.31, sr); Biquad b1 = h1, b2 = h2; double x = 0, y = 0, z = 0; for (size_t s = 0; s < K.size(); ++s) { const double v0 = b2 (b1 (B[s])); z += v0 * v0; const double m = K[s] + B[s], v1 = h2 (h1 (m)), v2 = l2 (l1 (m)); x += v1 * v1; y += v2 * v2; } hi[d] = 10 * std::log10 (x); lo[d] = 10 * std::log10 (y); bs[d] = 10 * std::log10 (z); }
        CHECK (bs[0] - bs[1] > 8 && hi[0] - hi[1] > 5, "%s Darkness span bass %.1f, mix %.1f dB", kPresets[i].name, bs[0] - bs[1], hi[0] - hi[1]); CHECK (std::abs (lo[0] - lo[1]) < 1, "%s low end moved %.2f dB", kPresets[i].name, lo[1] - lo[0]);
    }
    printf (fails ? "%d FAILED\n" : "ALL FM TESTS PASSED\n", fails); return fails != 0;
}
