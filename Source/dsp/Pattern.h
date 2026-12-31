// Pattern.h - bar text <-> events, and the deterministic bar generator.
// Every bar is a pure function of (groove, settings, bar index): loops, seeks and bounces always agree.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>
#include "PresetData.h"

namespace nr {
constexpr int kBeat = 48, kBarTicks = 192;
enum Accent : uint8_t { ghost = 0, soft = 1, full = 2 };

struct Note { int16_t tick = 0, len = 12; int8_t semis = 0, midSemis = 0; uint8_t accent = full; bool lastOfBeat = false; int16_t glideTick = -1; bool slide = false; uint8_t chance = 100; };
struct Bar  { int16_t kick[16] {}; uint8_t ghost[16] {}; Note note[40]; int nk = 0, nn = 0;
              bool hasKick (int t) const { for (int i = 0; i < nk; ++i) if (kick[i] == t) return true; return false; }
              const Note* at (int t) const { for (int i = 0; i < nn; ++i) if (note[i].tick == t) return &note[i]; return nullptr; } };
constexpr int kMaxBars = 4;
struct Groove { Bar home[kMaxBars], turn[kMaxBars]; int nHome = 0, nTurn = 0, style = 0, row = 0; uint32_t seed = 1; };

// 4 beats separated by spaces. Slots per beat 4 / 3 / 6 / 8 set that beat's grid. See tools/presets.json.
// A note slot may carry {+7}, {-2} or {~+5}: semitones from the root, ~ slides into it from the previous note; {?40} plays it 40% of the time,
// and the two combine as {~+5?40}. k = quiet kick. A hold (-) may carry a note across a beat line, but not across a kick or rest.
inline bool parseBar (const std::string& text, Bar& out)
{
    Bar b; std::vector<std::string> beats; std::string cur; int depth = 0;
    for (char c : text + " ") { if (c == '{') ++depth; if (c == '}') --depth; if (c == ' ' && depth == 0) { if (! cur.empty()) beats.push_back (cur); cur.clear(); } else cur += c; }
    if (beats.size() != 4 || depth != 0) return false;
    bool held = false;
    for (int bt = 0; bt < 4; ++bt)
    {
        struct Slot { char c; int tick, len; }; std::vector<Slot> sl;
        std::string s; std::vector<std::string> mod;               // modifiers by slot index
        for (size_t i = 0; i < beats[(size_t) bt].size(); ++i)
        {
            const char c = beats[(size_t) bt][i];
            if (c == '{') { const auto j = beats[(size_t) bt].find ('}', i); if (j == std::string::npos || mod.empty() || ! mod.back().empty()) return false; mod.back() = beats[(size_t) bt].substr (i + 1, j - i - 1); if (mod.back().empty()) return false; i = j; continue; }
            s += c; if (c != '[' && c != ']') mod.emplace_back();
        }
        const auto br = s.find ('[');
        if (br != std::string::npos)                              // Kb[BBB]
        {
            if (br != 2 || s.size() != 7 || s[6] != ']') return false;
            for (int i = 0; i < 2; ++i) sl.push_back ({ s[(size_t) i], i * 12, 12 });
            for (int i = 0; i < 3; ++i) sl.push_back ({ s[(size_t) (3 + i)], 24 + i * 8, 8 });
        }
        else
        {
            const int n = (int) s.size();
            if (n != 3 && n != 4 && n != 6 && n != 8) return false;
            for (int i = 0; i < n; ++i) sl.push_back ({ s[(size_t) i], i * (kBeat / n), kBeat / n });
        }
        int lastIdx = -1;
        for (size_t qi = 0; qi < sl.size(); ++qi)
        {
            const auto& q = sl[qi]; const std::string& md = mod[qi];
            const int t = bt * kBeat + q.tick;
            if (! md.empty() && std::strchr ("bBg^", q.c) == nullptr) return false;
            if (q.c == 'K' || q.c == 'k') { if (b.nk < 16) { b.ghost[b.nk] = q.c == 'k'; b.kick[b.nk++] = (int16_t) t; } held = false; }
            else if (q.c == '.') held = false;
            else if (q.c == '-') { if (! held || b.nn == 0) return false; b.note[b.nn - 1].len = (int16_t) (b.note[b.nn - 1].len + q.len); }
            else if (q.c == '^' && held && b.note[b.nn - 1].len > q.len)  // end of a held note: glide up an octave (mid layer)
            { auto& n = b.note[b.nn - 1]; n.glideTick = (int16_t) t; n.len = (int16_t) (n.len + q.len); }
            else if (std::strchr ("bBg^", q.c))
            {
                if (b.nn >= 40) return false;
                Note n; n.tick = (int16_t) t; n.len = (int16_t) q.len;
                n.accent = q.c == 'g' ? ghost : q.c == 'b' ? soft : full; n.midSemis = q.c == '^' ? 12 : 0;
                if (! md.empty())
                {
                    size_t i = 0; if (md[0] == '~') { n.slide = true; ++i; }
                    const size_t qm = md.find ('?'); const std::string num = md.substr (i, qm == std::string::npos ? std::string::npos : qm - i);
                    auto isInt = [] (const std::string& x, bool sign) { size_t k = sign && ! x.empty() && (x[0] == '+' || x[0] == '-') ? 1 : 0; if (k >= x.size()) return false; for (; k < x.size(); ++k) if (x[k] < '0' || x[k] > '9') return false; return true; };
                    if (! num.empty()) { if (! isInt (num, true)) return false; const long v = std::strtol (num.c_str(), nullptr, 10); if (v < -12 || v > 12) return false; n.semis = (int8_t) v; }
                    if (qm != std::string::npos) { const std::string c = md.substr (qm + 1); if (! isInt (c, false) || c.size() > 3) return false; const long v = std::strtol (c.c_str(), nullptr, 10); if (v < 1 || v > 100) return false; n.chance = (uint8_t) v; }
                }
                b.note[b.nn++] = n; lastIdx = b.nn - 1; held = true;
            }
            else return false;
        }
        if (lastIdx >= 0) b.note[lastIdx].lastOfBeat = true;
    }
    out = b; return true;
}
inline bool parseBars (const std::string& text, Bar* dst, int& n)
{
    Bar tmp[kMaxBars]; int k = 0; std::string cur;
    if (text.empty()) { n = 0; return true; }
    for (char c : text + "|") { if (c == '|') { if (k >= kMaxBars || ! parseBar (cur, tmp[k])) return false; ++k; cur.clear(); } else cur += c; }
    for (int i = 0; i < k; ++i) dst[i] = tmp[i];
    n = k; return true;
}

// ---- deterministic randomness -----------------------------------------------------------------
inline uint64_t mix64 (uint64_t z) { z += 0x9E3779B97F4A7C15ull; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
inline double rnd (uint64_t seed, uint64_t lane, int64_t a, int64_t b = 0)
{ return (double) (mix64 (mix64 (mix64 (seed * 31 + lane) + (uint64_t) a) + (uint64_t) b) >> 11) * 0x1p-53; }
inline int64_t pmod (int64_t a, int64_t b) { const int64_t r = a % b; return r < 0 ? r + b : r; }

// cycle: length in sixteenths of the free-running bass loop (0 = off). guard: smallest kick-to-note distance of the home bars,
// in ticks, which cycle notes must keep. off: timing offset of the 4 sixteenths of a beat (swing and push), as the engine plays them.
struct GenSettings { bool fill = false; float variation = 1, dropouts = 1, movement = 1; int phraseBars = 8, moveNotes = 2, moveMode = 0; int cycle = 0, handoff = 0; double guard = kBarTicks, off[4] {}; };
inline bool sameGen (const GenSettings& a, const GenSettings& b)
{ return a.fill == b.fill && a.variation == b.variation && a.dropouts == b.dropouts && a.movement == b.movement && a.phraseBars == b.phraseBars && a.moveNotes == b.moveNotes && a.moveMode == b.moveMode
         && a.cycle == b.cycle && a.handoff == b.handoff && a.guard == b.guard && a.off[0] == b.off[0] && a.off[1] == b.off[1] && a.off[2] == b.off[2] && a.off[3] == b.off[3]; }
constexpr int kNumStyles = 5;

inline void eraseFrom (Bar& b, int tick, bool kicks, bool notes)
{
    if (kicks) { int k = 0; for (int i = 0; i < b.nk; ++i) if (b.kick[i] < tick) { b.ghost[k] = b.ghost[i]; b.kick[k++] = b.kick[i]; } b.nk = k; }
    if (notes) { int k = 0; for (int i = 0; i < b.nn; ++i) if (b.note[i].tick < tick) b.note[k++] = b.note[i]; b.nn = k; }
}

inline double offTicks (const GenSettings& s, int64_t t) { return pmod (t, 12) == 0 ? s.off[pmod (t, 48) / 12] : 0.0; }

// Cycle (research3): the bass notes of the first N sixteenths of the home pattern, looped from the song start and
// laid over the home bar's kicks, so the line drifts against the bar (3 against 4, 5, 7, 13 ...). A cycle note that would
// land closer after a kick than the home pattern ever does is left out, so the kick length never has to change.
inline Bar cycleBar (const Groove& g, const GenSettings& s, int64_t bar)
{
    const Bar& h = g.home[pmod (bar, g.nHome)]; Bar b; b.nk = h.nk;
    for (int i = 0; i < h.nk; ++i) { b.kick[i] = h.kick[i]; b.ghost[i] = h.ghost[i]; }
    const int64_t L = (int64_t) s.cycle * 12, H = (int64_t) g.nHome * kBarTicks, t0 = bar * kBarTicks;
    Note tmp[64]; int n = 0;
    for (int64_t c = (t0 - pmod (t0, L)) / L; c * L < t0 + kBarTicks; ++c)
        for (int64_t r = 0; r * H < L; ++r)
            for (int hb = 0; hb < g.nHome; ++hb)
                for (int i = 0; i < g.home[hb].nn; ++i)
                {
                    const Note& src = g.home[hb].note[i]; const int64_t pos = r * H + hb * kBarTicks + src.tick, at = c * L + pos - t0;
                    if (pos >= L || at < 0 || at >= kBarTicks || n >= 64) continue;
                    Note x = src; x.tick = (int16_t) at; x.len = (int16_t) std::min<int64_t> (src.len, L - pos);
                    if (src.glideTick >= 0) { const int rel = src.glideTick - src.tick; x.glideTick = rel < x.len ? (int16_t) (at + rel) : (int16_t) -1; }
                    tmp[n++] = x;
                }
    for (int i = 1; i < n; ++i) for (int j = i; j > 0 && tmp[j - 1].tick > tmp[j].tick; --j) std::swap (tmp[j - 1], tmp[j]);
    const Bar& pv = g.home[pmod (bar - 1, g.nHome)];
    bool any = pv.nk > 0, kept = false; int last = any ? pv.kick[pv.nk - 1] - kBarTicks : 0, ki = 0;
    for (int i = 0; i < n; ++i)
    {
        const Note& x = tmp[i];
        while (ki < b.nk && b.kick[ki] <= x.tick) { last = b.kick[ki++]; any = true; kept = false; }
        bool ok = true;
        if (any)
        {
            double d = x.tick + offTicks (s, x.tick) - last;
            if (last < 0) d = std::min (d, (double) (x.tick - last));            // the kick solver reads the next bar without swing
            const bool midOnly = (s.handoff == 1 && x.accent == soft) || (s.handoff == 2 && last >= 0 && ! kept);
            ok = midOnly || d >= s.guard - 1e-9;
        }
        if (ok && b.nn < 40) { b.note[b.nn++] = x; kept = true; }
    }
    for (int i = 0; i < b.nn; ++i) b.note[i].lastOfBeat = i == b.nn - 1 || b.note[i + 1].tick / kBeat != b.note[i].tick / kBeat;
    return b;
}

// Phrase rules from reports 18/19: edits only at bars 4/8/16/32, always starting from the home bar,
// beat 1 untouched, kick dropouts drawn separately from bass edits and only on beat 4.
inline Bar resolveCore (const Groove& g, const GenSettings& s, int64_t bar)
{
    if (g.nHome <= 0) return {};
    Bar b = s.cycle >= 3 ? cycleBar (g, s, bar) : g.home[pmod (bar, g.nHome)];
    const int64_t m = pmod (bar, 32);
    if (s.fill && g.nTurn > 0) return g.turn[pmod (bar, g.nTurn)];
    const int tier = m == 31 ? 3 : m % 16 == 15 ? 2 : m % 8 == 7 ? 1 : m % 4 == 3 ? 0 : -1;
    if (tier < 0) return b;
    static constexpr float pAny[kNumStyles][4]  { {.15f,.60f,.80f,1.f}, {.35f,.80f,1.f,1.f}, {.05f,.30f,.60f,.90f}, {.15f,.60f,.90f,1.f}, {.03f,.10f,.25f,.50f} };
    static constexpr float pKick[kNumStyles][2] { {.10f,.25f}, {.25f,.50f}, {.05f,.15f}, {.25f,.50f}, {.05f,.10f} };
    static constexpr float pMove[kNumStyles][2] { {.15f,.60f}, {.30f,.70f}, {.10f,.50f}, {.30f,.70f}, {.05f,.25f} };   // half phrase, phrase end
    const int st = std::clamp (g.style, 0, kNumStyles - 1);
    const bool phraseEnd = pmod (bar + 1, std::max (1, s.phraseBars)) == 0;

    if (tier >= 2 && rnd (g.seed, 1, bar) < pKick[st][tier - 2] * s.dropouts)
    {
        const bool hole = st != 2 && st != 4 && rnd (g.seed, 2, bar) < 0.35;
        eraseFrom (b, 144, true, hole);                           // beat 4 loses its kick, or everything
        return b;
    }
    if (rnd (g.seed, 3, bar) < pAny[st][tier] * s.variation)
    {
        if (g.nTurn > 0 && (phraseEnd || tier >= 1)) b = g.turn[(int) (rnd (g.seed, 4, bar) * g.nTurn) % g.nTurn];
        else if (b.nn > 1 && b.note[b.nn - 1].tick > 144 + 12) { if (rnd (g.seed, 5, bar) < 0.6) b.note[b.nn - 1].accent = ghost; else --b.nn; }
    }
    if (s.moveMode == 1 && rnd (g.seed, 6, bar) < pMove[st][phraseEnd ? 1 : 0] * s.movement)
    {   // Answer: the 2nd or 3rd note of a beat moves by +1, -2 or an octave (3, 2, 3, none); never the first note after a kick
        static constexpr int which[4] { 3, 2, 3, 0 }, steps[4] { 1, -2, 12, -12 };
        const int rot = (int) (rnd (g.seed, 11, bar) * 4);
        for (int bt = 0; bt < 4; ++bt)
        {
            const int w = which[(bt + rot) % 4]; if (w == 0) continue; int c = 0;
            for (int i = 0; i < b.nn; ++i) if (b.note[i].tick >= bt * kBeat && b.note[i].tick < (bt + 1) * kBeat && ++c == w)
            {
                bool first = true; for (int k = 0; k < b.nk; ++k) if (b.kick[k] < b.note[i].tick) { first = true; for (int j = 0; j < i; ++j) if (b.note[j].tick > b.kick[k]) first = false; }
                if (! first && b.note[i].semis == 0) b.note[i].semis = (int8_t) steps[(int) (rnd (g.seed, 12, bar, bt) * 4) & 3];
                break;
            }
        }
    }
    else if (rnd (g.seed, 6, bar) < pMove[st][phraseEnd ? 1 : 0] * s.movement)
    {
        const float* w = kDegreeWeights[g.row]; float sum = 0; for (int i = 0; i < 8; ++i) sum += w[i];
        if (sum > 0)
        {
            double r = rnd (g.seed, 7, bar) * sum; int deg = 0;
            for (int i = 0; i < 8; ++i) { if (w[i] <= 0) continue; deg = kDegrees[i]; if ((r -= w[i]) <= 0) break; }
            int n = 1 + (int) (rnd (g.seed, 8, bar) * s.moveNotes);
            for (int i = b.nn - 1; i > 0 && n > 0; --i)
            {   // never the first note after a kick, never inside a fast roll
                bool ok = b.note[i].tick >= 96 && b.note[i].len > 8;
                for (int k = 0; k < b.nk; ++k) if (b.kick[k] < b.note[i].tick && b.kick[k] > b.note[i - 1].tick) ok = b.note[i].tick - b.kick[k] >= 24 && ok;
                if (ok) { b.note[i].semis = (int8_t) deg; --n; }
            }
        }
    }
    return b;
}
// Per-step chance: the same notes drop out every time this bar plays.
inline Bar resolveBar (const Groove& g, const GenSettings& s, int64_t bar)
{
    Bar b = resolveCore (g, s, bar); int k = 0;
    for (int i = 0; i < b.nn; ++i) if (b.note[i].chance >= 100 || rnd (g.seed, 13, bar, b.note[i].tick) * 100 < b.note[i].chance) b.note[k++] = b.note[i];
    b.nn = k; return b;
}
} // namespace nr
