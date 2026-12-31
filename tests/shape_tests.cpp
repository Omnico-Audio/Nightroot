// Filter, amp ADSR, pitch envelope and separate outputs. Exit code 0 = pass.
#include "../Source/dsp/Engine.h"
#include <cstdio>
#include <memory>
#include <random>
using namespace nr;
static int fails = 0;
#define CHECK(c, ...) do { if (! (c)) { ++fails; printf ("FAIL %s: ", #c); printf (__VA_ARGS__); printf ("\n"); } } while (0)
static const double sr = 48000;
static Patch patchOf (int i) { Patch p; const auto& d = kPresets[i]; std::copy (d.v, d.v + kNumP, p.p.begin()); for (auto& g : p.g) { g.style = d.style; g.row = d.row; } parseBars (d.home, p.g[0].home, p.g[0].nHome); parseBars (d.turns, p.g[0].turn, p.g[0].nTurn); return p; }
struct Out { std::vector<float> L, R, K, B, kl, kr, bl, br; };
static Out run (Patch p, int n, Live lv = {}, int block = 512)
{
    auto e = std::make_unique<Engine>(); e->prepare (sr, block); Engine::finishPatch (p); e->setPatch (p); Out o; for (auto* v : { &o.L, &o.R, &o.K, &o.B, &o.kl, &o.kr, &o.bl, &o.br }) v->assign ((size_t) n, 0); const double bpm = p.p[p_tempo_bpm];
    for (int a = 0; a + block <= n; a += block) { const auto i = (size_t) a; psy::HostTime h; h.playing = h.hasPpq = h.hasBpm = true; h.bpm = bpm; h.ppq = a * bpm / (60 * sr); e->process (h, lv, &o.L[i], &o.R[i], block, &o.K[i], &o.B[i], { &o.kl[i], &o.kr[i], &o.bl[i], &o.br[i] }); }
    return o;
}
static double rms (const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i]; return std::sqrt (s / (double) (b - a)); }
int main()
{
    std::mt19937 rg (7); auto u = [&] { return (float) (rg() / 4294967296.0); };
    for (int t = 1; t < nrsh::kTypes; ++t) for (double cut : { 40.0, 150.0, 900.0 }) for (double reso : { 0.0, .8 })   // the phase formula the lock relies on, against a measured sine
    {
        nrsh::Filter f; f.set (t, cut, reso, sr); const double hz = 50; double a = 0, b = 0; for (int n = 0; n < 192000; ++n) { const double w = kTau * hz * n / sr, y = f.run (std::sin (w)); if (n >= 96000) { a += y * std::sin (w); b += y * std::cos (w); } }
        double d = std::atan2 (b, a) / kTau - nrsh::Filter::phase (t, hz, cut, reso, sr); d -= std::floor (d + .5); CHECK (std::abs (d) < 1e-3, "type %d cutoff %.0f phase off by %.4f cycles", t, cut, d);
    }
    int solved = 0; double worst = 0, aim = 0;
    for (int it = 0; it < 400; ++it)                                  // the kick lands on the wanted phase whatever its pitch envelope does
    {
        psykick::KickParams k; k.fEnd = 41 + 12 * u(); k.clickSt = 60 * u(); k.clickMs = .4 + 4 * u(); k.bodySt = 10 + 26 * u(); k.bodyMs = 6 + 20 * u(); k.lenMs = 60 + 120 * u(); k.bodyMs = std::min (k.bodyMs, .70 * k.lenMs / std::log (std::max (1.5, k.bodySt / .25))); k.levelDb = -60;
        std::vector<float> p ((size_t) nrsh::kShared, 0.f); for (int i = 0; i < nrsh::kShared; ++i) { const auto& f = kPInfo[p_ksh_ftype + i]; p[(size_t) i] = f.lo + u() * u() * (f.hi - f.lo); } for (int i : { nrsh::sPStart, nrsh::sPPeak, nrsh::sPEnd }) p[(size_t) i] = 48 * (2 * u() - 1); p[nrsh::sPSus] = 12 * (2 * u() - 1);
        nrsh::Context c; c.sr = 1; c.one = 1e-5; c.end = k.lenMs * 1e-3; k.sh = nrsh::makePlan (p.data(), c); const double W = k.lenMs + 5, want = u(), r = psykick::lockPhase (k, W, want, .02);
        auto cycles = [&] (double t) { return k.fEnd * t + psykick::excessCycles (k.fEnd, k.clickSt, std::max (.2, k.clickMs) * 1e-3, k.bodySt, k.bodyMs * 1e-3, t) + psykick::envelopeCycles (k, 1, t); };
        if (r != 1) { ++solved; double d = cycles (W * 1e-3) - want; d -= std::floor (d + .5); aim = std::max (aim, std::abs (d)); }
        psykick::KickEngine e; e.prepare (sr); psykick::KickVoice v; e.builder.build (k, sr); v.start (e.builder.plan); const int n = (int) (k.lenMs * .001 * sr) - 2; std::vector<float> y ((size_t) n); v.renderAdd (y.data(), n); double d = v.currentPhase() - cycles (n / sr); d -= std::floor (d + .5); worst = std::max (worst, std::abs (d));
    }
    CHECK (aim < .035, "lock misses its target by %.3f cycles", aim); CHECK (worst < .04, "played phase differs from the solved one by %.3f cycles", worst); CHECK (solved > 250, "only %d of 400 locks solved", solved);
    printf ("lock: %d of 400 solved, aim %.4f, played %.4f cycles\n", solved, aim, worst);
    for (int it = 0; it < 80; ++it)                                   // any setting: finite, no kick under the bass, sane level
    {
        Patch p = patchOf ((int) (u() * kNumPresets)); for (int k = p_ksh_ftype; k < kNumP; ++k) p.p[(size_t) k] = kPInfo[k].lo + u() * (kPInfo[k].hi - kPInfo[k].lo); p.p[p_room_db] = p.p[p_echo_db] = p.p[p_rumble_db] = -60; p.p[p_seq_handoff] = 0;
        const auto o = run (p, 96256); double w = 0, pk = 0, pb = 0; bool ok = true; for (size_t s = 0; s < o.K.size(); ++s) { ok = ok && std::isfinite (o.K[s]) && std::isfinite (o.B[s]); pk = std::max (pk, (double) std::abs (o.K[s])); pb = std::max (pb, (double) std::abs (o.B[s])); if (std::abs (o.B[s]) > 1e-4) w = std::max (w, (double) std::abs (o.K[s])); }
        CHECK (ok && w < 1e-3 && pk < 1.7 && pb < 1, "random %d: kick under bass %.4f, peaks %.2f %.2f", it, w, pk, pb);
    }
    {   // block size never matters
        Patch p = patchOf (3); p.p[p_ksh_ftype] = 2; p.p[p_ksh_fenv] = 3; p.p[p_ksh_aon] = 1; p.p[p_ksh_ppeak] = 12; p.p[p_bsh_ftype] = 2; p.p[p_bsh_aon] = 1; p.p[p_bsh_ppeak] = -7; p.p[p_bsh_psub] = 1; const auto a = run (p, 92160), b = run (p, 92160, {}, 96); double d = 0; for (size_t s = 0; s < a.L.size(); ++s) d = std::max (d, (double) std::abs (a.L[s] - b.L[s])); CHECK (d < 1e-6, "block size changes the sound by %g", d);
    }
    // Shapes measured on the plan itself: rise, decay, hold, and the release that ends with the note
    {
        std::vector<float> p ((size_t) nrsh::kShared, 0.f); p[nrsh::sFCut] = 1000; p[nrsh::sAOn] = 1; p[nrsh::sAAtt] = 10; p[nrsh::sADec] = 50; p[nrsh::sASus] = .4f; p[nrsh::sARel] = 20; p[nrsh::sPStart] = -12; p[nrsh::sPAtt] = 10; p[nrsh::sPPeak] = 24; p[nrsh::sPDec] = 50; p[nrsh::sPSus] = 5; p[nrsh::sPRel] = 20; p[nrsh::sPEnd] = -7;
        nrsh::Context c; c.sr = 1000; c.end = 200; const auto q = nrsh::makePlan (p.data(), c); CHECK (std::abs (q.ampAt (5) - .5) < 1e-6 && std::abs (q.ampAt (10) - 1) < 1e-6 && std::abs (q.ampAt (170) - .4) < 1e-3, "amp %.3f %.3f %.3f", q.ampAt (5), q.ampAt (10), q.ampAt (170));
        CHECK (std::abs (q.semis (0) + 12) < 1e-6 && std::abs (q.semis (10) - 24) < 1e-6 && std::abs (q.semis (175) - 5) < 1e-2 && std::abs (q.semis (200) + 7) < 1e-6, "pitch %.2f %.2f %.2f %.2f", q.semis (0), q.semis (10), q.semis (175), q.semis (200));
    }
    {   // heard: a bass held a fifth up by the pitch envelope, with and without the sub; the ADSR sets the held level
        auto one = [&] (float sus, float psus, float psub) { Patch p = patchOf (0); parseBars ("K.B- ---- ---- ----", p.g[0].home, p.g[0].nHome); p.g[0].nTurn = 0; for (int k : { p_groove_variation, p_groove_dropouts, p_groove_movement, p_seq_cycle }) p.p[(size_t) k] = 0; p.p[p_room_db] = p.p[p_echo_db] = p.p[p_rumble_db] = p.p[p_pick_db] = -60; p.p[p_mid_db] = -60; p.p[p_mix_densDb] = 0; p.p[p_bsh_aon] = 1; p.p[p_bsh_asus] = sus; p.p[p_bsh_psus] = psus; p.p[p_bsh_psub] = psub; p.p[p_amp_gate] = 1; return run (p, 57344); };
        auto freq = [] (const std::vector<float>& b) { int z = 0; for (size_t s = 24000; s < 48000; ++s) z += b[s - 1] < 0 && b[s] >= 0; return z * 2; };
        const auto a = one (1, 0, 1), b = one (1, 7, 1), c = one (1, 7, 0), d = one (.5f, 0, 1); const double f0 = 440 * std::exp2 ((kPresets[0].v[p_root] - 69) / 12);
        CHECK (std::abs (freq (a.B) - f0) <= 2.1 && std::abs (freq (b.B) - f0 * std::exp2 (7 / 12.)) <= 2.1 && std::abs (freq (c.B) - f0) <= 2.1, "sub pitch %d %d %d", freq (a.B), freq (b.B), freq (c.B));
        const double db = 20 * std::log10 (rms (d.B, 24000, 40000) / rms (a.B, 24000, 40000)); CHECK (std::abs (db + 6) < 1.6, "half sustain is %.1f dB", db);
    }
    for (int i = 0; i < kNumPresets; i += 8)                          // the replacement bass filter, open, is not a jump in level
    {
        Patch p = patchOf (i); p.p[p_sub_db] = -3.5f; const auto a = run (p, 96256); p.p[p_bsh_ftype] = 1; const auto b = run (p, 96256); const double d = 20 * std::log10 (rms (b.B, 0, 96000) / rms (a.B, 0, 96000)); CHECK (std::abs (d) < 4, "%s bass moves %.1f dB when the filter section is switched on", kPresets[i].name, d);
    }
    for (int i = 0; i < kNumPresets; i += 6)                          // outputs: kick + bass = main, and a part that leaves the main output leaves it completely
    {
        Live lv; lv.out = .25f; const auto o = run (patchOf (i), 48128, lv); double d = 0; for (size_t s = 0; s < o.L.size(); ++s) d = std::max ({ d, (double) std::abs (o.kl[s] + o.bl[s] - o.L[s]), (double) std::abs (o.kr[s] + o.br[s] - o.R[s]) }); CHECK (d < 1e-6, "%s outputs do not add up: %g", kPresets[i].name, d);
        lv.mainKick = false; const auto b = run (patchOf (i), 48128, lv); lv.mainKick = true; lv.mainBass = false; const auto k = run (patchOf (i), 48128, lv); d = 0; for (size_t s = 0; s < o.L.size(); ++s) d = std::max ({ d, (double) std::abs (b.L[s] - o.bl[s]), (double) std::abs (b.R[s] - o.br[s]), (double) std::abs (k.L[s] - o.kl[s]), (double) std::abs (k.kl[s] - o.kl[s]), (double) std::abs (k.br[s] - o.br[s]) }); CHECK (d < 1e-6, "%s split outputs differ: %g", kPresets[i].name, d);
    }
    printf (fails ? "%d FAILED\n" : "ALL SHAPE TESTS PASSED\n", fails); return fails != 0;
}
