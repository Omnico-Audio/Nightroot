// 33_nlfilters.h - nonlinear zero-delay filters for the bass MID layer. C++17, no dependencies.
// Written from scratch. Trapezoidal integration, simultaneous Newton solve in closed form.
//   LadderNL : transistor ladder, 5 saturators   y_i' = w (S(y_{i-1}) - S(y_i)),  y_0 = c x - k y_4
//   DiodeNL  : diode ladder, first capacitor half-size (TB-303 style coupling)
//   Svf2NL   : 2-pole OTA-style state variable low-pass (saturated integrator inputs)
// Units: cutoff in Hz, reso 0..1. drive = input gain into the saturators; output is divided by drive.
// Suggested makeup for the drive level loss: driveMakeup(). Enable flush-to-zero on the audio thread.
// State may only be reset while the VCA is at zero. Run at the oversampled rate.
#pragma once
#include <algorithm>
#include <cmath>

namespace nlf {

// C1 rational sigmoid: tanh-like, exactly +-1 from |x|>=3, and its slope is a perfect square (>= 0).
template <class T> inline T sat(T x) { x = std::clamp(x, T(-3), T(3)); const T q = x*x; return x*(T(27)+q)/(T(27)+T(9)*q); }
template <class T> inline void satd(T x, T& s, T& d)
{
    x = std::clamp(x, T(-3), T(3));
    const T q = x*x, r = T(1)/(T(27)+T(9)*q), e = (T(27)-T(3)*q)*r;
    s = x*(T(27)+q)*r; d = e*e;
}
inline double warp(double fc, double fs) { return std::tan(3.14159265358979323846*std::clamp(fc, 5.0, 0.45*fs)/fs); }

// Fit within ~1 dB for D = 0.1..16 at fc 200, k 0.6 (level of H2 and above).
inline double driveMakeup(double d) { const double q = 1.25*d; return std::pow(1.0+q*q*q*q, 0.25); }

template <class T> struct LadderNL
{
    static constexpr T kMax = T(2.88);   // proven bound for arbitrary time-varying k (linearised case)
    T z[4]{}, y[4]{}, g = 0, k = 0, c = 1, in = 1, out = 1;
    int maxIter = 1; T tol = T(1e-5);   // one warm-started Newton step is enough (see 33.md); raise only for reference renders
    int lastIter = 0;

    void reset() { for (int i = 0; i < 4; ++i) z[i] = y[i] = 0; }
    void setDrive(T d) { in = d; out = T(1)/d; }
    void setReso(T r)  { k = std::clamp(r, T(0), T(1))*kMax; c = T(1)+T(0.5)*k; }  // half gain compensation
    void setCutoff(double fc, double fs) { g = T(warp(fc, fs)); }

    T process(T x)
    {
        x *= in*c;
        T s[5], d[5];
        for (lastIter = 1; ; ++lastIter) {
            satd(x-k*y[3], s[0], d[0]);
            for (int i = 0; i < 4; ++i) satd(y[i], s[i+1], d[i+1]);
            // dy_i = a_i + b_i*dy_4 ; b_4 <= 0 for k >= 0, so the divisor below is always >= 1
            T a[4], b[4], pa = 0, pb = -k;
            for (int i = 0; i < 4; ++i) {
                const T m = T(1)/(T(1)+g*d[i+1]), gd = g*d[i];
                a[i] = m*(z[i]+g*(s[i]-s[i+1])-y[i]+gd*pa);
                b[i] = m*gd*pb;  pa = a[i]; pb = b[i];
            }
            const T d4 = a[3]/(T(1)-b[3]);
            T e = 0;
            for (int i = 0; i < 4; ++i) { const T dy = a[i]+b[i]*d4; y[i] += dy; e = std::max(e, std::abs(dy)); }
            if (e < tol || lastIter >= maxIter) break;
        }
        for (int i = 0; i < 4; ++i) z[i] = T(2)*y[i]-z[i];
        return y[3]*out;
    }
};

template <class T> struct DiodeNL
{
    // v1' = 2h(S(u)-S(v1-v2)), v2' = h(S(v1-v2)-S(v2-v3)), v3' = h(S(v2-v3)-S(v3-v4)), v4' = h(S(v3-v4)-S(v4)), h = w/2
    static constexpr T kOsc = T(17);     // linear self-oscillation limit; resonance peak sits at w/sqrt(2)
    T z[4]{}, y[4]{}, g = 0, k = 0, c = 1, in = 1, out = 1;
    int maxIter = 1; T tol = T(1e-5); int lastIter = 0;

    void reset() { for (int i = 0; i < 4; ++i) z[i] = y[i] = 0; }
    void setDrive(T d) { in = d; out = T(1)/d; }
    void setReso(T r)  { k = std::clamp(r, T(0), T(1))*T(0.72)*kOsc; c = T(1)+T(0.5)*k; }
    void setCutoff(double fc, double fs) { g = T(0.5*warp(fc*1.41421356, fs)); }  // fc = resonance frequency

    T process(T x)
    {
        x *= in*c;
        static constexpr T w[4] = { T(2), T(1), T(1), T(1) };
        for (lastIter = 1; ; ++lastIter) {
            T s[5], d[5];
            satd(x-k*y[3], s[0], d[0]);
            for (int i = 0; i < 3; ++i) satd(y[i]-y[i+1], s[i+1], d[i+1]);
            satd(y[3], s[4], d[4]);
            // tridiagonal plus corner: eliminate upward from stage 4, carrying the corner as a multiple of dy_4
            // row i: A_i dy_{i-1} + B_i dy_i + C_i dy_{i+1} = R_i ; row 1 also has E*dy_4 = g w k d0 dy_4
            T B[4], A[4], C[4], R[4];
            for (int i = 0; i < 4; ++i) {
                const T gw = g*w[i];
                R[i] = z[i]+gw*(s[i]-s[i+1])-y[i];
                A[i] = i ? -gw*d[i] : T(0);
                C[i] = i < 3 ? -gw*d[i+1] : T(0);
                B[i] = T(1)+gw*((i ? d[i] : T(0))+d[i+1]);
            }
            const T E = g*w[0]*k*d[0];
            // dy_i = p_i + q_i dy_{i-1} from the bottom up
            T p[4], q[4];
            p[3] = R[3]/B[3]; q[3] = -A[3]/B[3];
            for (int i = 2; i >= 0; --i) { const T m = T(1)/(B[i]+C[i]*q[i+1]); p[i] = (R[i]-C[i]*p[i+1])*m; q[i] = -A[i]*m; }
            // dy_4 = P + Q dy_1 ; corner enters row 1 (its pivot divisor is B_0 + C_0 q_1)
            const T Q = q[1]*q[2]*q[3], P = p[3]+q[3]*(p[2]+q[2]*p[1]);
            const T em = E/(B[0]+C[0]*q[1]);
            T dy[4]; dy[0] = (p[0]-em*P)/(T(1)+em*Q);      // em, Q >= 0
            T e = std::abs(dy[0]); y[0] += dy[0];
            for (int i = 1; i < 4; ++i) { dy[i] = p[i]+q[i]*dy[i-1]; y[i] += dy[i]; e = std::max(e, std::abs(dy[i])); }
            if (e < tol || lastIter >= maxIter) break;
        }
        for (int i = 0; i < 4; ++i) z[i] = T(2)*y[i]-z[i];
        return y[3]*out;
    }
};

template <class T> struct Svf2NL
{
    // bp' = w S(x - R2 bp - lp), lp' = w S(bp). Two in series make a 24 dB filter.
    T z1 = 0, z2 = 0, b = 0, l = 0, g = 0, R2 = T(1.414), in = 1, out = 1;
    int maxIter = 1; T tol = T(1e-5); int lastIter = 0;
    void reset() { z1 = z2 = b = l = 0; }
    void setDrive(T d) { in = d; out = T(1)/d; }
    void setQ(T q) { R2 = T(1)/std::max(q, T(0.3)); }
    void setCutoff(double fc, double fs) { g = T(warp(fc, fs)); }
    T process(T x)
    {
        x *= in;
        for (lastIter = 1; ; ++lastIter) {
            T s1, d1, s2, d2; satd(x-R2*b-l, s1, d1); satd(b, s2, d2);
            const T r1 = z1+g*s1-b, r2 = z2+g*s2-l, g1 = g*d1, g2 = g*d2;
            const T db = (r1-g1*r2)/(T(1)+g1*(R2+g2)), dl = r2+g2*db;
            b += db; l += dl;
            if (std::max(std::abs(db), std::abs(dl)) < tol || lastIter >= maxIter) break;
        }
        z1 = T(2)*b-z1; z2 = T(2)*l-z2;
        return l*out;
    }
};
} // namespace nlf
