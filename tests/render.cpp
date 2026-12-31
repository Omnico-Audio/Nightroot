// Offline render of a preset: render <preset|all> <outdir> [bars] [block] [bpm] [darkness] [depth] [into] [sr] [out] [key=value,...]
#include "../Source/dsp/Engine.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
using namespace nr;
static void wav (const std::string& f, const std::vector<float>& l, const std::vector<float>& r, int sr)
{
    FILE* o = fopen (f.c_str(), "wb"); const uint32_t n = (uint32_t) l.size(), data = n * 8, riff = data + 36, br = (uint32_t) sr * 8, fmt = 16; const uint16_t t = 3, c = 2, ba = 8, bi = 32;
    fwrite ("RIFF", 1, 4, o); fwrite (&riff, 4, 1, o); fwrite ("WAVEfmt ", 1, 8, o); fwrite (&fmt, 4, 1, o); fwrite (&t, 2, 1, o); fwrite (&c, 2, 1, o); fwrite (&sr, 4, 1, o); fwrite (&br, 4, 1, o); fwrite (&ba, 2, 1, o); fwrite (&bi, 2, 1, o); fwrite ("data", 1, 4, o); fwrite (&data, 4, 1, o);
    for (uint32_t i = 0; i < n; ++i) { fwrite (&l[i], 4, 1, o); fwrite (&r[i], 4, 1, o); } fclose (o);
}
int main (int argc, char** argv)
{
    auto arg = [&] (int i, double d) { return argc > i ? atof (argv[i]) : d; };
    const int bars = (int) arg (3, 8), block = (int) arg (4, 256), sr = (int) arg (9, 48000); const std::string which = argv[1];
    for (int i = 0; i < kNumPresets; ++i)
    {
        const auto& d = kPresets[i]; if (which != "all" && which != d.name) continue;
        auto e = std::make_unique<Engine>(); e->prepare (sr, block);
        Patch p; std::copy (d.v, d.v + kNumP, p.p.begin()); for (auto& g : p.g) { g.style = d.style; g.row = d.row; }
        if (! parseBars (d.home, p.g[0].home, p.g[0].nHome) || ! parseBars (d.turns, p.g[0].turn, p.g[0].nTurn)) { printf ("BAD PATTERN %s\n", d.name); return 1; }
        if (argc > 11) for (const char* s = argv[11]; s && *s;) { const char* q = strchr (s, '='); if (! q) break; for (int k = 0; k < kNumP; ++k) if (std::string (s, q) == kPInfo[k].key) p.p[(size_t) k] = (float) atof (q + 1); s = strchr (q, ','); if (s) ++s; }
        Engine::finishPatch (p); e->setPatch (p); Live lv; lv.darkness = (float) arg (6, .5); lv.depth = (float) arg (7, .5); lv.intoBass = (float) arg (8, 0); lv.out = (float) arg (10, 1);
        const double bpm = arg (5, 0) > 0 ? arg (5, 0) : p.p[p_tempo_bpm]; const int n = (int) (bars * 240.0 / bpm * sr);
        std::vector<float> L ((size_t) n), R = L, K = L, B = L; const auto t0 = std::chrono::steady_clock::now();
        for (int a = 0; a < n; a += block) { const int m = std::min (block, n - a); psy::HostTime h; h.playing = h.hasPpq = h.hasBpm = true; h.bpm = bpm; h.ppq = a * bpm / (60.0 * sr); e->process (h, lv, &L[(size_t) a], &R[(size_t) a], m, &K[(size_t) a], &B[(size_t) a]); }
        const double cpu = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / (n / (double) sr) * 100;
        double pk = 0, e2 = 0, pb = 0, pkk = 0; for (int k = 0; k < n; ++k) { pk = std::max (pk, (double) std::max (std::abs (L[k]), std::abs (R[k]))); pkk = std::max (pkk, (double) std::abs (K[k])); pb = std::max (pb, (double) std::abs (B[k])); e2 += .5 * (L[k] * (double) L[k] + R[k] * (double) R[k]); }
        printf ("%-16s bpm %.0f kick %.1f ms gap %.1f scale %.3f | peak %.2f dB kick %.2f bass %.2f rms %.2f clips %u cpu %.1f%%\n", d.name, bpm, e->status.kickMs.load(), e->status.gapMs.load(), e->status.scale.load(), 20 * log10 (pk), 20 * log10 (pkk), 20 * log10 (pb), 10 * log10 (e2 / n), e->status.clips.load(), cpu);
        std::string f = d.name; for (auto& c : f) if (c == ' ') c = '_'; const std::string o = std::string (argv[2]) + "/" + f; wav (o + ".wav", L, R, sr); wav (o + "_kick.wav", K, K, sr); wav (o + "_bass.wav", B, B, sr);
    }
}
