// Engine tests: run with no arguments, exit code 0 = pass.
#include "../Source/dsp/Engine.h"
#include <cstdio>
#include <memory>
#include <random>
using namespace nr;
static int fails = 0;
#define CHECK(c, ...) do { if (! (c)) { ++fails; printf ("FAIL %s: ", #c); printf (__VA_ARGS__); printf ("\n"); } } while (0)
static Patch patchOf (int i) { Patch p; const auto& d = kPresets[i]; std::copy (d.v, d.v + kNumP, p.p.begin()); for (auto& g : p.g) { g.style = d.style; g.row = d.row; } if (! parseBars (d.home, p.g[0].home, p.g[0].nHome) || ! parseBars (d.turns, p.g[0].turn, p.g[0].nTurn)) { ++fails; printf ("bad pattern %s\n", d.name); } return p; }
struct Out { std::vector<float> L, R, K, B; };
static Out run (Patch p, double bpm, double sr, int n, int fixed, double startPpq = 0, Live lv = {}, double loopLen = 0, unsigned seed = 1)
{
    auto e = std::make_unique<Engine>(); e->prepare (sr, 4096); Engine::finishPatch (p); e->setPatch (p); std::mt19937 r (seed); Out o; o.L.resize ((size_t) n); o.R = o.K = o.B = o.L;
    for (int a = 0; a < n;)
    {
        int m = fixed ? fixed : 1 + (int) (r() % 1500); m = std::min (m, n - a); psy::HostTime h; h.playing = h.hasPpq = h.hasBpm = true; h.bpm = bpm; h.ppq = startPpq + a * bpm / (60 * sr);
        if (loopLen > 0) { h.hasLoop = true; h.loopStart = 0; h.loopEnd = loopLen; h.ppq = std::fmod (h.ppq, loopLen); }
        e->process (h, lv, &o.L[(size_t) a], &o.R[(size_t) a], m, &o.K[(size_t) a], &o.B[(size_t) a]); a += m;
    }
    return o;
}
static double nullDb (const std::vector<float>& a, const std::vector<float>& b, size_t from = 0, size_t shift = 0)
{ double m = 0; for (size_t i = from; i + shift < a.size() && i < b.size(); ++i) m = std::max (m, (double) std::abs (a[i + shift] - b[i])); return 20 * std::log10 (std::max (m, 1e-10)); }
int main()
{
    const double sr = 48000; Live lv; lv.out = .5f;
    for (int i = 0; i < kNumPresets; ++i)
    {
        const Patch p = patchOf (i); const double bpm = p.p[p_tempo_bpm]; const int n = (int) (sr * 240 / bpm * 4);
        Patch dry = p; dry.p[p_room_db] = -60; dry.p[p_echo_db] = -60; dry.p[p_rumble_db] = -60; const Out dr = run (dry, bpm, sr, n, 512, 0, lv);
        const Out a = run (p, bpm, sr, n, 64, 0, lv), b = run (p, bpm, sr, n, 0, 0, lv), c = run (p, bpm, sr, n, 4096, 0, lv);
        CHECK (nullDb (a.L, b.L) < -90, "%s random blocks %.1f", kPresets[i].name, nullDb (a.L, b.L));
        CHECK (nullDb (a.R, c.R) < -90, "%s 4096 blocks %.1f", kPresets[i].name, nullDb (a.R, c.R));
        double kb = 0, pk = 0; for (size_t s = 0; s < a.K.size(); ++s) { if (std::abs (dr.B[s]) > 1e-4) kb = std::max (kb, (double) std::abs (dr.K[s])); pk = std::max (pk, (double) std::max (std::abs (a.L[s]), std::abs (a.R[s]))); }
        if (p.p[p_seq_handoff] < .5f) CHECK (kb < 1e-3, "%s kick %.4f under bass", kPresets[i].name, kb); CHECK (pk < .97 && pk > .3, "%s peak %.3f", kPresets[i].name, pk);
        // tempo range of the preset, all roots: kick still clears the bass
        for (double t : { (double) p.p[p_tempo_min], (double) p.p[p_tempo_max] }) for (int root : { 28, 33 })
        if (p.p[p_seq_handoff] < .5f) { Patch q = p; q.p[p_room_db] = -60; q.p[p_echo_db] = -60; q.p[p_rumble_db] = -60; q.p[p_root] = (float) root; const Out z = run (q, t, sr, (int) (sr * 2), 512, 0, lv); double w = 0; for (size_t s = 0; s < z.K.size(); ++s) if (std::abs (z.B[s]) > 1e-4) w = std::max (w, (double) std::abs (z.K[s])); CHECK (w < 1e-3, "%s bpm %.0f root %d kick under bass %.4f", kPresets[i].name, t, root, w); }
    }
    {   // phase lock on/off/trim and repeatability of the kick-to-bass sub
        Patch p = patchOf (0); p.p[p_groove_variation] = 0; p.p[p_groove_dropouts] = 0; p.p[p_groove_movement] = 0; p.p[p_mid_indexVar] = 0; p.p[p_tempo_bpm] = 150; p.p[p_room_db] = -60; lv.morph = 0;
        const int bar = 76800; const Out a = run (p, 150, sr, bar * 4, 256, 0, lv);
        CHECK (nullDb (a.L, a.L, 0, (size_t) bar * 2) < -80, "bars repeat %.1f", nullDb (a.L, a.L, 0, (size_t) bar * 2));
        const Out l = run (p, 150, sr, bar * 6, 333, 0, lv, 8.0);           // two-bar host loop equals straight playback
        CHECK (nullDb (l.L, a.L) < -80, "host loop %.1f", nullDb (l.L, a.L));
        const Out m = run (p, 150, sr, bar * 2, 256, 2.0, lv);             // starting mid-bar
        double d = 0; for (int s = 24000; s < bar; ++s) d = std::max (d, (double) std::abs (m.L[(size_t) s] - a.L[(size_t) (s + bar / 2)])); CHECK (d < 1e-3, "mid-bar start %.5f", d);
    }
    for (double s2 : { 44100., 88200., 96000., 192000. }) { const Patch p = patchOf (8); const Out a = run (p, 188, s2, (int) s2, 512, 0, lv); double e = 0; for (float v : a.L) e += v * v; const double r = 10 * std::log10 (e / a.L.size()); static double ref = 0; if (s2 == 44100.) ref = r; CHECK (std::abs (r - ref) < .3, "level at %.0f Hz %.2f vs %.2f", s2, r, ref); }
    {   // red team regressions: first kick, and a preset change waits for the bar line
        const Patch p = patchOf (0); const Out a = run (p, 150, sr, 96000, 256, 0, lv); double k1 = 0, k2 = 0; for (int s = 0; s < 240; ++s) { k1 = std::max (k1, (double) std::abs (a.K[(size_t) s])); k2 = std::max (k2, (double) std::abs (a.K[(size_t) (s + 19200)])); } CHECK (std::abs (k1 / k2 - 1) < .01, "first kick %.3f second %.3f", k1, k2);
        for (int at = 1; at < 16; ++at) { auto e = std::make_unique<Engine>(); e->prepare (sr, 600); Patch x = patchOf (15), y = patchOf (0); x.p[p_room_db] = y.p[p_room_db] = -60; Engine::finishPatch (x); Engine::finishPatch (y); e->setPatch (x); std::vector<float> L (600), R (600), K (600), B (600); double w = 0;
            for (int b = 0; b < 300; ++b) { if (b == 8 * at) e->setPatch (y); psy::HostTime h; h.playing = h.hasPpq = h.hasBpm = true; h.bpm = 150; h.ppq = b * 600 * 150 / (60 * sr); e->process (h, lv, L.data(), R.data(), 600, K.data(), B.data()); for (int s = 0; s < 600; ++s) if (std::abs (B[(size_t) s]) > 1e-3) w = std::max (w, (double) std::abs (K[(size_t) s])); } CHECK (w < 2e-3, "switch at block %d overlap %.4f", 8 * at, w); }
    }
    for (int i : { 0, 11, 17, 23 })                                          // Darkness must be heard, and must leave the sub alone
    {
        double hi[2], lo[2]; for (int d = 0; d < 2; ++d) { Live v = lv; v.darkness = (float) d; const Out a = run (patchOf (i), kPresets[i].v[p_tempo_bpm], sr, 96000, 512, 0, v); Biquad h1, h2, l1, l2; h1.set (true, 2000, .54, sr); h2.set (true, 2000, 1.31, sr); l1.set (false, 90, .54, sr); l2.set (false, 90, 1.31, sr); double x = 0, y = 0; for (float q : a.L) { const double u1 = h2 (h1 (q)), u2 = l2 (l1 (q)); x += u1 * u1; y += u2 * u2; } hi[d] = 10 * std::log10 (x); lo[d] = 10 * std::log10 (y); }
        CHECK (hi[0] - hi[1] > 8, "%s Darkness span %.1f dB", kPresets[i].name, hi[0] - hi[1]); CHECK (std::abs (lo[0] - lo[1]) < 1, "%s sub moved %.2f dB", kPresets[i].name, lo[1] - lo[0]);
    }
    std::mt19937 rg (7); auto u = [&] { return rg() / 4294967296.0; }; double worst = 0;
    for (int it = 0; it < 400; ++it)                                         // anything the knobs can reach
    {
        Patch p = patchOf ((int) (u() * kNumPresets)); for (int k = 0; k < kNumP; ++k) if (u() < .5) { const bool off = kPInfo[k].lo <= -19 && u() < .2; p.p[(size_t) k] = off ? -60.f : kPInfo[k].lo + (float) u() * (kPInfo[k].hi - kPInfo[k].lo); }
        p.p[p_groove_phraseBars] = (float) (1 + (int) (u() * 32)); p.p[p_root] = std::round (p.p[p_root]); Live v; v.out = 1; v.darkness = (float) u(); v.depth = (float) u(); v.intoBass = (float) (u() * 2 - 1); v.roll = (float) u() * 2; v.lock = u() < .5; p.g[0].seed = rg();
        const double rates[] { 22050, 44100, 48000, 96000 }; const double s3 = rates[rg() % 4]; const Out a = run (p, 60 + u() * 240, s3, (int) (s3 * 1.5), 0, u() * 400 - 50, v, u() < .3 ? 1 + u() * 8 : 0, rg());
        double pk = 0; bool ok = true; for (float x : a.L) { ok = ok && std::isfinite (x); pk = std::max (pk, (double) std::abs (x)); } CHECK (ok && pk <= .967, "fuzz %d finite %d peak %.3f", it, ok, pk); worst = std::max (worst, pk);
    }
    auto e = std::make_unique<Engine>(); e->prepare (48000, 512); e->setPatch (patchOf (0)); std::vector<float> l (512), r (512);   // silly host positions
    for (double q : { 1e8, -1e8, 0.0, -3.7, 12345.678 }) { psy::HostTime h; h.playing = h.hasPpq = h.hasBpm = true; h.bpm = 150; h.ppq = q; for (int k = 0; k < 20; ++k) { e->process (h, lv, l.data(), r.data(), 512); h.ppq += 512 * 150 / (60 * 48000.); } for (float x : l) CHECK (std::isfinite (x), "nan at ppq %g", q); }
    {   // v0.3 patterns: holds across beats, chance, and their parser errors
        Bar b; CHECK (parseBar ("K.B- ---- K.B- -.B.", b) && b.nn == 3 && b.note[0].len == 72 && b.note[1].len == 36, "cross-beat hold nn %d len %d", b.nn, b.nn ? b.note[0].len : 0);
        CHECK (parseBar ("KbB{~+5?40}B K.BB K.BB K.BB", b) && b.note[1].slide && b.note[1].semis == 5 && b.note[1].chance == 40, "chance modifier");
        CHECK (parseBar ("KbB{?25}B K.BB K.BB K.BB", b) && b.note[1].semis == 0 && b.note[1].chance == 25, "chance alone");
        for (const char* bad : { "KbB{?0}B K.BB K.BB K.BB", "KbB{?}B K.BB K.BB K.BB", "KbB{?101}B K.BB K.BB K.BB", "KbB{+13}B K.BB K.BB K.BB", "-.BB K.BB K.BB K.BB", "K.BB K--- K.BB K.BB", "K{?50}BB K.BB K.BB K.BB" })
            CHECK (! parseBar (bad, b), "accepted %s", bad);
        CHECK (! parseBar ("K{~}BB K.BB K.BB K.BB", b), "modifier on kick");
        Patch p = patchOf (0); parseBars ("KbB{?40}B KbBB KbBB KbBB", p.g[0].home, p.g[0].nHome); const GenSettings gs = genSettings (p.p, p.g[0], false); int on = 0;
        for (int bar = 0; bar < 2000; ++bar) { const Bar x = resolveBar (p.g[0], gs, bar), y = resolveBar (p.g[0], gs, bar); CHECK (x.nn == y.nn, "chance repeat"); on += x.at (24) != nullptr; }
        CHECK (on > 700 && on < 900, "chance 40%% gave %d of 2000", on);
    }
    {   // Cycle: every note keeps the home pattern's smallest kick-to-note gap, at every length, swing and push
        std::mt19937 rg (3); auto u = [&] { return rg() / 4294967296.0; }; int checked = 0;
        for (int it = 0; it < 300; ++it)
        {
            Patch p = patchOf ((int) (u() * kNumPresets)); p.p[p_seq_cycle] = (float) (1 + (int) (u() * 30)); p.p[p_groove_swing] = 50 + (float) u() * 12; p.p[p_push_p2] = (float) u() * 40 - 20; p.p[p_push_p3] = (float) u() * 40 - 20; p.p[p_push_p4] = (float) u() * 40 - 20; p.p[p_seq_handoff] = (float) (rg() % 3);
            const Groove& g = p.g[0]; GenSettings gs = genSettings (p.p, g, false); gs.variation = gs.dropouts = gs.movement = 0; const double sw = swingOfP (p.p);
            for (int bar = -3; bar < 40; ++bar) { const Bar x = resolveBar (g, gs, bar), nx = resolveBar (g, gs, bar + 1); const double w = windowP (p.p, sw, x, nx); ++checked;
                CHECK (w >= gs.guard - 1e-9, "cycle %d bar %d window %.2f < guard %.2f (%s)", gs.cycle, bar, w, gs.guard, kPresets[0].name); if (w < gs.guard - 1e-9) break; }
        }
        CHECK (checked > 10000, "cycle bars checked %d", checked);
        Patch p = patchOf (0); p.p[p_seq_cycle] = 3; const GenSettings gs = genSettings (p.p, p.g[0], false); int cross = 0;   // 5 sixteenths: the line really moves against the bar
        for (int bar = 0; bar < 5; ++bar) { const Bar x = resolveBar (p.g[0], gs, bar); if (x.nn > 0 && x.note[0].tick != resolveBar (p.g[0], gs, 0).note[0].tick) ++cross; }
        CHECK (cross >= 2, "cycle bars all alike");
    }
    {   // Rumble: silent under the kick body and the sub; present in the gaps
        for (int i = 0; i < kNumPresets; ++i) if (kPresets[i].v[p_rumble_db] > -59)
        {
            Patch p = patchOf (i); p.p[p_room_db] = p.p[p_echo_db] = -60; Patch q = p; q.p[p_rumble_db] = -60; const double bpm = p.p[p_tempo_bpm]; const int n = (int) (sr * 240 / bpm * 4);
            const Out a = run (p, bpm, sr, n, 512, 0, lv), d = run (q, bpm, sr, n, 512, 0, lv); double under = 0, all = 0;
            for (size_t s = 0; s < a.K.size(); ++s) { const double r = a.K[s] - d.K[s]; all += r * r; if (std::abs (d.B[s]) > 1e-3 || std::abs (d.K[s]) > 1e-3) under += r * r; }
            CHECK (all > 1e-3, "%s rumble silent", kPresets[i].name); CHECK (under < .03 * all, "%s rumble under kick/bass %.1f%%", kPresets[i].name, 100 * under / std::max (1e-12, all));
            printf ("  %s rumble share under kick/bass %.2f%%\n", kPresets[i].name, 100 * under / std::max (1e-12, all));
        }
    }
    printf (fails ? "%d FAILED\n" : "ALL ENGINE TESTS PASSED\n", fails); return fails != 0;
}
