// Shape.h - the filter, amp ADSR and pitch envelope that the kick and the bass each have. No allocation, no locks.
// Everything is latched per note. Times are in samples at the rate given in Context. All off = the sound exactly as before.
// web/engine.js holds the same code in JavaScript: change both together.
#pragma once
#include "Fm.h"
#include <algorithm>
#include <cmath>

namespace nrsh {
// Offsets inside one module's block of parameters (ksh.* or bsh.*), in the order tools/gen_fm.py writes them.
enum Param { sFType, sFCut, sFReso, sFTrack, sFVel, sFEnv, sFAtt, sFDec, sFSus, sFRel, sAOn, sAAtt, sADec, sASus, sARel, sPStart, sPAtt, sPPeak, sPDec, sPSus, sPRel, sPEnd, kShared, sASub = kShared, sPSub };
enum Type { fOff, fLow12, fLow24, fHigh12, fHigh24, fBand, fNotch, kTypes };

struct Plan
{
    int ftype = 0; double fcut = 1000, freso = 0, ftrack = 0, fenv = 0, fatt = 1, fdec = 1, fsus = 0, frel = 1;
    bool amp = false, pitch = false; double aatt = 1, adec = 1, asus = 1, arel = 1;
    double p0 = 0, patt = 1, p1 = 0, pdec = 1, p2 = 0, prel = 1, p3 = 0, end = 1e9;
    // level before the release; the voice's own gate does the release, so it always finishes with the note
    double ampAt (double t) const { return t < aatt ? std::max (0.0, t) / aatt : asus + (1 - asus) * std::exp (-5 * (t - aatt) / adec); }
    double filterEnv (double t) const { const double e = t < fatt ? std::max (0.0, t) / fatt : fsus + (1 - fsus) * std::exp (-5 * (t - fatt) / fdec), r = end - t; return r >= frel ? e : e * std::max (0.0, r) / frel; }
    double semis (double t) const { const double s = t < patt ? p0 + (p1 - p0) * std::max (0.0, t) / patt : p2 + (p1 - p2) * std::exp (-5 * (t - patt) / pdec), r = end - t; return r >= prel ? s : p3 + (s - p3) * std::max (0.0, r) / prel; }
    double cutoff (double t) const { return fcut * std::exp2 (fenv * filterEnv (t)); }
};
struct Context { double sr = 48000, one = 1, end = 1e9, accent = 1, dark = .5, depth = .5, key = 1, envOct = 0; };   // key: note over 46.25 Hz (bass); one: shortest time; end: where the note is silent

inline Plan makePlan (const float* p, const Context& c)
{
    Plan q; const double ms = .001 * c.sr; q.end = c.end; q.ftype = nrfm::stepOf (p[sFType], kTypes); q.ftrack = p[sFTrack];
    q.fcut = p[sFCut] * std::exp2 (-(2 * c.dark - 1) - p[sFVel] * (1 - c.accent)) * std::pow (c.key, q.ftrack); q.freso = p[sFReso]; q.fenv = p[sFEnv] + c.envOct;
    q.fatt = std::max (c.one, p[sFAtt] * ms); q.fdec = std::max (c.one, p[sFDec] * ms); q.fsus = p[sFSus]; q.frel = std::max (c.one, p[sFRel] * ms);
    q.amp = p[sAOn] > .5f; q.aatt = std::max (c.one, p[sAAtt] * ms); q.adec = std::max (c.one, p[sADec] * ms); q.asus = std::clamp (p[sASus] + .4 * (c.depth - .5), 0.0, 1.0); q.arel = std::max (c.one, p[sARel] * ms);
    q.p0 = p[sPStart]; q.p1 = p[sPPeak]; q.p2 = p[sPSus]; q.p3 = p[sPEnd]; q.patt = std::max (c.one, p[sPAtt] * ms); q.pdec = std::max (c.one, p[sPDec] * ms); q.prel = std::clamp (p[sPRel] * ms, c.one, std::max (c.one, .9 * c.end));
    q.pitch = q.p0 != 0 || q.p1 != 0 || q.p2 != 0 || q.p3 != 0; return q;
}

class Filter
{
public:
    void reset() { a.reset(); b.reset(); }
    void set (int t, double f, double reso, double fs) { type = t; f = std::clamp (f, 20.0, .42 * fs); a.set (f, damp (reso), fs); if (t == fLow24 || t == fHigh24) b.set (f, 1.4, fs); }
    double run (double x)
    {
        double lo, bp; a.run (x, lo, bp);
        switch (type)
        {
            case fLow12: return lo; case fLow24: { double l2; b.run (lo, l2, bp); return l2; }
            case fHigh12: return x - a.k * bp - lo; case fHigh24: { const double h = x - a.k * bp - lo; b.run (h, lo, bp); return h - b.k * bp - lo; }
            case fBand: return a.k * bp; case fNotch: return x - a.k * bp; default: return x;
        }
    }
    static double damp (double reso) { return 2 - 1.9 * reso; }
    // Phase the filter adds at frequency f, in cycles: the kick's phase lock takes it into account.
    static double phase (int t, double f, double cut, double reso, double fs)
    {
        if (t == fOff) return 0; const double x = std::tan (.5 * nrfm::kTau * f / fs) / std::tan (.5 * nrfm::kTau * std::clamp (cut, 20.0, .42 * fs) / fs), k = damp (reso);
        double y = -std::atan2 (k * x, 1 - x * x); if (t == fLow24 || t == fHigh24) y -= std::atan2 (1.4 * x, 1 - x * x);
        if (t == fHigh12) y += .5 * nrfm::kTau; if (t == fBand) y += .25 * nrfm::kTau; if (t == fNotch && x > 1) y += .5 * nrfm::kTau;
        return y / nrfm::kTau;
    }
private:
    nrfm::Svf a, b; int type = 0;
};
} // namespace nrsh
