// Nightroot engine, JavaScript port of plugin/Source/dsp (Kick.h, Osc.h, Ladder.h, Env.h, AntiAlias.h,
// Macros.h, Clock.h, Pattern.h, Engine.h). Same maths, same order of operations.
// One function so it can run on the page and, as source text, inside an AudioWorklet.
function NightrootEngine(D) {
'use strict';
const TAU = 6.283185307179586, PI = Math.PI;
const P = {}; D.keys.forEach((k, i) => { P[k.replace('.', '_')] = i; });
const clamp = (x, a, b) => x < a ? a : (x > b ? b : x);
const dB = d => d <= -59.9 ? 0 : Math.pow(10, d * 0.05);
const db = d => Math.pow(10, d * 0.05);
const f32 = Math.fround;

// ================================= kick (Kick.h) =================================================
const kOdd = 9, kAmp = 64, kClickMax = 5760, kClickPartials = 32, LN2_12 = 0.05776226504666211;
function sinCycles(p) {
  p -= Math.floor(p + 0.5);
  if (p > 0.25) p = 0.5 - p; else if (p < -0.25) p = -0.5 - p;
  const x = p * TAU, z = x * x;
  return x * (1 + z * (-1 / 6 + z * (1 / 120 + z * (-1 / 5040 + z * (1 / 362880 + z * (-1 / 39916800 + z * (1 / 6227020800.0)))))));
}
function cosGate(remain, fade) { if (remain <= 0) return 0; if (remain >= fade) return 1; return 0.5 + 0.5 * sinCycles(0.5 * remain / fade - 0.25); }
function excessCycles(fEnd, cSt, tc, bSt, tb, t) {
  const a = cSt * LN2_12, b = bSt * LN2_12;
  const qc = t < 0 ? 0 : Math.exp(-t / tc), qb = t < 0 ? 0 : Math.exp(-t / tb);
  let sum = 0, ai = 1, pi = 1;
  for (let i = 0; i < 40; ++i) {
    let bj = ai, pj = pi;
    for (let j = 0; j < 30; ++j) {
      if (i + j > 0) { const rate = i / tc + j / tb; sum += bj * (1 - pj) / rate; }
      bj *= b / (j + 1); pj *= qb;
      if (bj < 1e-15) break;
    }
    ai *= a / (i + 1); pi *= qc;
    if (ai < 1e-15) break;
  }
  return fEnd * sum;
}
const kMaxHz = 16000;
function envelopeCycles(p, r, t) {   // extra cycles from the pitch envelope, as in Kick.h
  if (!p.sh.pitch) return 0;
  const a = p.clickSt * LN2_12, b = p.bodySt * LN2_12, tc = Math.max(0.2, p.clickMs * r) * 1e-3, tb = Math.max(1, p.bodyMs * r) * 1e-3, S = p.sh;
  const f = x => { const s = a * Math.exp(-x / tc) + b * Math.exp(-x / tb); return Math.min(kMaxHz, p.fEnd * Math.exp(s + shSemis(S, x) * LN2_12)) - p.fEnd * Math.exp(s); };
  const q = [0, Math.min(S.patt, t), clamp(S.end - S.prel, 0, t), Math.min(S.end, t), t]; if (q[1] > q[2]) { const x = q[1]; q[1] = q[2]; q[2] = x; }
  let sum = 0; const N = 96;
  for (let s = 0; s < 4; ++s) {
    const w = q[s + 1] - q[s]; if (w <= 1e-12) continue;
    let y = 0; for (let i = 0; i <= N; ++i) { const u = i / N; y += (i === 0 || i === N ? 1 : i % 2 ? 4 : 2) * 3 * u * u * f(q[s] + w * u * u * u); }
    sum += y * w / (3 * N);
  }
  return sum;
}
function lockPhase(p, onsetMs, target, tol) {
  const N = excessCycles(p.fEnd, p.clickSt, p.clickMs * 1e-3, p.bodySt, p.bodyMs * 1e-3, -1);
  let e = target - (p.startPhase + p.fEnd * onsetMs * 1e-3 + N);
  e -= Math.floor(e + 0.5);
  e = e > 0 ? Math.max(0, e - tol) : Math.min(0, e + tol);
  let r = N > 1e-6 ? (N + e) / N : 1;
  if (p.sh.pitch && N > 1e-6) {
    const T = onsetMs * 1e-3, D = envelopeCycles(p, 1, T); let g = target - (p.startPhase + p.fEnd * T + N + D); g -= Math.floor(g + 0.5); g = g > 0 ? Math.max(0, g - tol) : Math.min(0, g + tol);
    const want = N + D + g; let r0 = 1, y0 = -g, r1 = 1 + g / N;
    let left = 1; for (let i = 0; i < 8 && r1 > 0.7 && r1 < 1.4 && Math.abs(r1 - r0) > 1e-7; ++i) { const y1 = r1 * N + envelopeCycles(p, r1, T) - want, q = (y1 - y0) / (r1 - r0); left = Math.abs(y1); r0 = r1; y0 = y1; if (Math.abs(q) < 1e-6) break; r1 -= y1 / q; }
    r = left < 0.01 ? r1 : 1;
  }
  if (r < 0.80 || r > 1.25) return 1;
  p.clickMs *= r; p.bodyMs *= r;
  return r;
}
const kickDefaults = () => ({ fEnd: 49, clickSt: 36, clickMs: 3, bodySt: 26, bodyMs: 14, startPhase: 0, lenMs: 89, hold: 0.4, fallDb: 14, fallCurve: 1.2, fadeMs: 12,
  attackMs: 0.1, dipDb: 0, gainDb: 0, harmEnd: 0.75, harmFadeMs: 12, driveDb: 10, toneHz: 700, h2Db: -18, h5TrimDb: -8, tailHold: 0.7, clipDb: 1.5, clipKnee: 0.7, zapHz: 1500, zapTrimDb: -9,
  levelDb: -15, decayMs: 1.2, toneClickHz: 3000, noiseMix: 0.5, hpHz: 1800, lpHz: 6000, gritDb: 0, variant: 0, fmMix: 0, fm: null, sh: null });
function newPlan() {
  const c = []; for (let i = 0; i < kAmp + 2; ++i) c.push(new Float32Array(kOdd));
  return { sr: 48000, bandSr: 48000, f0: 49, a: 0, b: 0, tc: 1, tb: 1, phase0: 0, L: 0, th: 0, fade: 0, attack: 0, harmL: 0, harmFade: 0,
    zapInv: 1 / 1500, w2: 0, h2: 0, zap: 1, norm: 1, dip: 0, gain: 1, env: new Float32Array(66), c, click: new Float32Array(kClickMax), clickLen: 0, length: 0, fmMix: 0, dg: 1, dgc: 1, dkn: .7, dnorm: 1, fm: null, sh: shOff };
}
function copyPlan(src, dst) {
  for (const k in src) if (typeof src[k] === 'number') dst[k] = src[k];
  dst.fm = src.fm; dst.sh = src.sh; dst.env.set(src.env); for (let i = 0; i < kAmp + 2; ++i) dst.c[i].set(src.c[i]);
  dst.click.set(src.click.subarray(0, src.clickLen));
}
const SN = (() => { const Q = 32, s = []; for (let q = 0; q < Q; ++q) { const r = new Float64Array(kOdd); for (let n = 0; n < kOdd; ++n) r[n] = Math.sin((2 * n + 1) * (q + 0.5) * TAU / (4 * Q)); s.push(r); } return s; })();
function kWeights(k, f, sr, w) {   // returns we; w filled
  const r2 = f * f * k.w2, lim = 0.45 * sr, inv = 1 / (0.05 * sr);
  for (let i = 0; i < kOdd; ++i) { const n = 2 * i + 1, q = n * n * r2; w[i] = clamp((lim - n * f) * inv, 0, 1) / Math.sqrt(1 + q * q); }
  w[0] = clamp((lim - f) * inv, 0, 1);
  const q2 = 4 * r2; return clamp((lim - 2 * f) * inv, 0, 1) / Math.sqrt(1 + q2 * q2);
}
function kPartials(k, ph, lo, hi, fr, w, we, gH) {
  const s1 = sinCycles(ph), c1 = sinCycles(ph + 0.25), d = 2 - 4 * s1 * s1;
  const a0 = lo[0] + fr * (hi[0] - lo[0]);
  let y = a0 * w[0] * s1, h = k.h2 * a0 * we * 2 * s1 * c1, pm = -s1, pc = s1;
  for (let i = 1; i < kOdd; ++i) { const nx = d * pc - pm; pm = pc; pc = nx; h += (lo[i] + fr * (hi[i] - lo[i])) * w[i] * nx; }
  return (y + gH * h) * k.norm;
}
const kCurve = (x, g, gc, kn) => { const y = Math.tanh(g * x) / Math.tanh(g) * gc; let m = Math.abs(y); if (m > kn) m = kn + (1 - kn) * Math.tanh((m - kn) / (1 - kn)); return y < 0 ? -m : m; };
class KickBuilder {
  constructor() { this.plan = newPlan(); this.last = null; this.lastSr = 0; this.w = new Float64Array(kOdd); }
  build(inp, sr) {
    const p = Object.assign({}, inp), k = this.plan, L = this.last, v = L !== null;
    const maxSt = 12 * Math.log2(16000 / p.fEnd);
    p.bodySt = clamp(p.bodySt, 0, maxSt); p.clickSt = clamp(p.clickSt, 0, maxSt - p.bodySt);
    k.sr = k.bandSr = sr; k.f0 = p.fEnd;
    k.a = p.clickSt * Math.log(2) / 12; k.b = p.bodySt * Math.log(2) / 12;
    k.tc = Math.max(0.2, p.clickMs) * 1e-3; k.tb = Math.max(1, p.bodyMs) * 1e-3;
    k.phase0 = p.startPhase;
    k.L = p.lenMs * 1e-3; k.th = p.hold * k.L; k.attack = p.attackMs * 1e-3; k.dip = 1 - db(-p.dipDb); k.gain = db(p.gainDb);
    k.fade = Math.min(p.fadeMs * 1e-3, 0.35 * k.L); k.sh = p.sh; if (k.sh.amp) { k.attack = 0; k.fade = Math.min(k.sh.arel, 0.9 * k.L); }
    k.harmL = p.harmEnd * k.L; k.harmFade = Math.min(p.harmFadeMs * 1e-3, 0.35 * k.harmL);
    k.zap = db(p.zapTrimDb) - 1; k.zapInv = 1 / p.zapHz; k.w2 = 1 / (p.toneHz * p.toneHz); k.h2 = p.h2Db <= -60 ? 0 : db(p.h2Db);
    if (!v || p.fallDb !== L.fallDb || p.fallCurve !== L.fallCurve)
      for (let i = 0; i < 66; ++i) k.env[i] = db(-p.fallDb * Math.pow(Math.min(1, i / 64), p.fallCurve));
    if (!v || p.driveDb !== L.driveDb || p.clipDb !== L.clipDb || p.clipKnee !== L.clipKnee || p.h5TrimDb !== L.h5TrimDb || p.tailHold !== L.tailHold) this.driveTable(p);
    this.normalise();
    if (!v || sr !== this.lastSr || p.levelDb !== L.levelDb || p.decayMs !== L.decayMs || p.toneClickHz !== L.toneClickHz || p.noiseMix !== L.noiseMix
        || p.hpHz !== L.hpHz || p.lpHz !== L.lpHz || p.gritDb !== L.gritDb || p.variant !== L.variant) this.renderClick(p, sr);
    k.length = Math.max(Math.ceil(k.L * sr), k.clickLen);
    k.fmMix = p.fmMix; if (k.fmMix > 0) { k.fm = p.fm; k.dg = Math.max(1e-3, db(p.driveDb) - 1 + 1e-3); k.dgc = db(p.clipDb); k.dkn = p.clipKnee; k.dnorm = 1 / kCurve(1, k.dg, k.dgc, k.dkn); }
    this.last = p; this.lastSr = sr;
  }
  driveTable(p) {
    const Q = 32, g = Math.max(1e-3, db(p.driveDb) - 1 + 1e-3), gc = db(p.clipDb), t5 = db(p.h5TrimDb), kn = p.clipKnee, tg = Math.tanh(g);
    const curve = x => { const y = Math.tanh(g * x) / tg * gc; let m = Math.abs(y); if (m > kn) m = kn + (1 - kn) * Math.tanh((m - kn) / (1 - kn)); return y < 0 ? -m : m; };
    const raw = []; for (let i = 0; i <= kAmp; ++i) raw.push(new Float64Array(kOdd));
    for (let i = 0; i <= kAmp; ++i) for (let q = 0; q < Q; ++q) { const y = curve(SN[q][0] * i / kAmp) * 2 / Q; for (let n = 0; n < kOdd; ++n) raw[i][n] += y * SN[q][n]; }
    for (let i = 0; i <= kAmp; ++i) {
      const e = i / kAmp, want = e * raw[kAmp][0];
      let j = 0; while (j < kAmp - 1 && raw[j + 1][0] < want) ++j;
      const d = raw[j + 1][0] - raw[j][0];
      const inv = (j + clamp(d > 0 ? (want - raw[j][0]) / d : 0, 0, 1)) / kAmp;
      const A = (inv + (e - inv) * p.tailHold) * kAmp;
      const m = Math.min(Math.trunc(A), kAmp - 1), fr = A - m;
      for (let n = 0; n < kOdd; ++n) this.plan.c[i][n] = (raw[m][n] + fr * (raw[m + 1][n] - raw[m][n])) * (n >= 2 ? t5 : 1);
    }
    this.plan.c[kAmp + 1].set(this.plan.c[kAmp]);
  }
  normalise() {
    const k = this.plan, w = this.w; k.norm = 1; let pk = 1e-9;
    for (let f = k.f0; f < 4000; f *= 2) for (let q = 0; q < 48; ++q) { const we = kWeights(k, f, 0.5e9, w); pk = Math.max(pk, Math.abs(kPartials(k, (q + 0.5) / 96, k.c[kAmp], k.c[kAmp], 0, w, we, 1))); }
    const x = clamp((k.harmL - 0.5 * k.harmFade - k.th) / Math.max(1e-6, k.L - k.th), 0, 1);
    const lv = Math.min(kAmp, Math.ceil((k.sh.amp ? shAmp(k.sh, Math.max(0, k.harmL - 0.5 * k.harmFade)) : k.env[Math.trunc(x * 64)]) * kAmp));
    pk = Math.max(pk, k.c[lv][0]);
    k.norm = 1 / pk;
  }
  renderClick(p, sr) {
    const tau = p.decayMs * 1e-3, len = Math.min(0.030, 10 * tau), N = Math.min(kClickMax, Math.ceil(len * sr));
    const k = this.plan; k.clickLen = p.levelDb <= -60 ? 0 : N;
    if (k.clickLen === 0) return;
    const fs = sr; let s = Math.imul(0x9E3779B9 | 0, p.variant + 1) >>> 0;
    const rnd = () => { s = (s ^ (s << 13)) >>> 0; s = (s ^ (s >>> 17)) >>> 0; s = (s ^ (s << 5)) >>> 0; return s / 4294967296; };
    const band = f => { const h = p.hpHz / f, l = f / p.lpHz; return 1 / Math.sqrt((1 + h * h * h * h) * (1 + l * l * l * l)); };
    const M = kClickPartials + 1, y1 = new Float64Array(M), y2 = new Float64Array(M), c2 = new Float64Array(M), g = new Float64Array(M);
    const lo = Math.max(200, p.hpHz * 0.6), hi = Math.max(lo * 1.5, Math.min(p.lpHz * 1.8, 0.42 * sr));
    for (let i = 0; i <= kClickPartials; ++i) {
      const tone = i === kClickPartials;
      const f = tone ? p.toneClickHz : lo + (hi - lo) * (i + rnd()) / kClickPartials;
      const ph = tone ? 0 : rnd();
      g[i] = band(f) * (tone ? 1 - p.noiseMix : p.noiseMix * Math.sqrt(2 / kClickPartials));
      c2[i] = 2 * Math.cos(TAU * f / fs);
      y1[i] = Math.sin(TAU * (ph - f / fs)); y2[i] = Math.sin(TAU * (ph - 2 * f / fs));
    }
    const ke = Math.exp(-1 / (tau * fs)), out = k.click; let env = 1, pk = 1e-12;
    for (let n = 0; n < N; ++n) {
      let x = 0;
      for (let i = 0; i <= kClickPartials; ++i) { const y = c2[i] * y1[i] - y2[i]; y2[i] = y1[i]; y1[i] = y; x += g[i] * y; }
      const t = n / fs;
      x *= env * Math.min(1, t / 1e-4) * cosGate(len - t, 0.2 * len); env *= ke;
      out[n] = x;
    }
    for (let n = 0; n < N; ++n) pk = Math.max(pk, Math.abs(out[n]));
    const gn = f32(db(p.levelDb) / pk);
    for (let n = 0; n < N; ++n) out[n] = f32(out[n] * gn);
  }
}
class KickVoice {
  constructor() { this.k = newPlan(); this.on = false; this.w = new Float64Array(kOdd); this.phase = 0; this.n = 0; this.killLeft = 0; this.killLen = 0; this.fm = new FmVoice(); this.dec = new Decim2(); this.fc = this.fd = this.gc = this.gd = 0; this.filt = new ShapeFilter(); this.ft = 0; }
  start(p, delay) {
    const k = this.k; copyPlan(p, k); this.n = 0; this.d = delay; this.killLeft = this.killLen = 0; this.on = true; this.dt = 1 / k.sr;
    this.phase = k.phase0 + k.f0 * this.d * this.dt + excessCycles(k.f0, k.a / LN2_12, k.tc, k.b / LN2_12, k.tb, this.d * this.dt);
    this.filt.reset(); const tm = (this.d + 0.5) * this.dt;
    this.ec = Math.exp(-tm / k.tc); this.eb = Math.exp(-tm / k.tb);
    this.kc = Math.exp(-this.dt / k.tc); this.kb = Math.exp(-this.dt / k.tb);
    if (k.fmMix > 0) {
      const h = .5 * this.dt, t2 = this.d * this.dt + .5 * h;
      this.fc = Math.exp(-t2 / k.tc); this.fd = Math.exp(-t2 / k.tb); this.gc = Math.exp(-h / k.tc); this.gd = Math.exp(-h / k.tb);
      this.ft = t2; this.fm.start(k.fm, this.phase); this.dec.reset(); for (let i = 0; i < 20; ++i) { const a = this.fmGen(), b = this.fmGen(); this.dec.process(a, b); }
    }
  }
  fmGen() {
    const k = this.k, h = .5 * this.dt, i0 = k.f0 * h, P0 = k.sh.pitch, i1 = Math.min(P0 ? kMaxHz * h : 1e9, i0 * Math.exp(k.a * this.fc + k.b * this.fd + (P0 ? shSemis(k.sh, this.ft) * LN2_12 : 0))); this.ft += h; this.fc = this.fc * this.gc + 1e-30; this.fd = this.fd * this.gd + 1e-30;
    return kCurve(this.fm.next(i1, i0, 1), k.dg, k.dgc, k.dkn) * k.dnorm;
  }
  kill(ms = 2.5) { if (this.on && this.killLen === 0) this.killLeft = this.killLen = Math.max(1, Math.trunc(ms * 1e-3 * this.k.sr)); }
  renderAdd(out, off, num) {
    const k = this.k, w = this.w, dt = this.dt, sh = k.sh, flt = sh.ftype > 0;
    for (let i = 0; this.on && i < num; ++i) {
      const t = (this.n + this.d) * dt;
      let y = 0, late = 1;
      if (t < k.L) {
        const uc = k.a * this.ec, ub = k.b * this.eb, rc = dt / k.tc, rb = dt / k.tb;
        const s1 = uc * rc + ub * rb, s2 = uc * rc * rc + ub * rb * rb;
        let f = k.f0 * Math.exp(uc + ub); if (sh.pitch) f = Math.min(kMaxHz, f * Math.exp(shSemis(sh, t + 0.5 * dt) * LN2_12)); const fn = f * (1 + 0.5 * s1);
        const we = kWeights(k, fn, k.bandSr, w);
        let e = 1;
        if (sh.amp) e = shAmp(sh, t);
        else if (t > k.th) { const x = (t - k.th) / (k.L - k.th) * 64, j = Math.trunc(x); e = k.env[j] + (x - j) * (k.env[j + 1] - k.env[j]); }
        const A = e * kAmp, j = Math.min(Math.trunc(A), kAmp);
        y = kPartials(k, this.phase, k.c[j], k.c[j + 1 > kAmp ? kAmp : j + 1], A - j, w, we, cosGate(k.harmL - t, k.harmFade));
        if (k.fmMix > 0) { const u = this.fmGen(), v = this.fmGen(); const o = this.dec.process(u, v); y += k.fmMix * ((sh.amp ? o * e : o) - y); }
        const z = fn * k.zapInv, z4 = z * z * z * z;
        late = cosGate(k.L - t, k.fade); y *= (1 + k.zap * z4 / (1 + z4)) * (flt ? 1 : late);
        if (flt && (this.n & 7) === 0) this.filt.set(sh.ftype, shCut(sh, t) * (sh.ftrack > 0 ? Math.pow(fn / k.f0, sh.ftrack) : 1), sh.freso, k.sr);
        if (t < k.attack) y *= t / k.attack;
        if (k.dip > 0) { const x = (t - 0.15 * k.L) / (0.3 * k.L); if (x > 0 && x < 1) { const sb = Math.sin(3.141592653589793 * x); y *= 1 - k.dip * sb * sb; } }
        this.phase += f * dt * (1 + (s1 * s1 + s2) * (1 / 24));
        this.phase -= Math.floor(this.phase);
        this.ec = this.ec * this.kc + 1e-30; this.eb = this.eb * this.kb + 1e-30;
      }
      if (this.n < k.clickLen) y += k.click[this.n];
      if (flt) y = t < k.L ? 1.6 * softClip(0.75, this.filt.run(y) / 1.6) * late : 0;
      if (this.killLen) { y *= 0.5 - 0.5 * sinCycles(0.25 + 0.5 * (this.killLen - this.killLeft) / this.killLen + 0.5); if (--this.killLeft <= 0) this.on = false; }
      out[off + i] += y * k.gain;
      if (++this.n >= k.length) this.on = false;
    }
  }
}
class KickEngine {
  constructor() { this.builder = new KickBuilder(); this.v = [new KickVoice(), new KickVoice()]; this.cur = 0; this.sr = 48000; }
  prepare(sr) { this.sr = sr; this.v[0].on = this.v[1].on = false; }
  trigger(p, delay = 0) { this.v[this.cur].kill(); this.cur ^= 1; this.builder.build(p, this.sr); this.v[this.cur].start(this.builder.plan, delay); }
  renderAdd(out, off, num) { this.v[0].renderAdd(out, off, num); this.v[1].renderAdd(out, off, num); }
  stopAll() { this.v[0].kill(); this.v[1].kill(); }
}

// ================================= oscillators (Osc.h) ===========================================
const wrap1 = p => p - Math.floor(p);
const wrapOnce = p => p >= 1 ? p - 1 : (p < 0 ? p + 1 : p);
function sinCycle(p) {
  const x = p - 0.5, a = Math.abs(x), q = a > 0.25 ? 0.5 - a : a, z = q * q;
  const s = q * (6.283185307179586 + z * (-41.341702240399755 + z * (81.60524927607506 + z * (-76.70585975306136 + z * (42.05869394489765 + z * (-15.094642576822984 + z * 3.8199525848482806))))));
  return x > 0 ? -s : s;
}
function blep4(x) {
  const a = Math.abs(x); if (a >= 2) return 0;
  let s;
  if (a >= 1) { const u = 2 - a; s = u * u * u * u * (1 / 24); }
  else { const u = 1 - a; s = 1 / 24 + u * (1 + u * (1.5 + u * (1 - 0.75 * u))) * (1 / 6); }
  return x < 0 ? s : -s;
}
class SubPartials {
  constructor() { this.p = 0; this.inc = 0; this.a = new Float64Array(9); this.a[0] = 1; this.h1 = 0; }
  setFreq(f, fs) { this.inc = f / fs; }
  noteOn(start, frac) { this.p = wrap1(start + frac * this.inc); }
  next() {   // returns H1 + H2..
    const s1 = sinCycle(this.p), c2 = 2 * sinCycle(wrapOnce(this.p + 0.25)), a = this.a;
    let s0 = 0, s = s1, y = 0;
    for (let n = 1; n < 9; ++n) { const t = c2 * s - s0; s0 = s; s = t; y += a[n] * t; }
    const h1 = a[0] * s1; this.p += this.inc; if (this.p >= 1) this.p -= 1; return y + h1;
  }
}
class BassSaw {
  constructor() { this.h = 0.5; this.inc = 0.001; this.invInc = 1000; this.k = 0; this.w = 0.5; this.norm = 1; this.rot = 0; this.rem = 0; this.age = 0; }
  setFreq(f, fs) { this.inc = Math.min(f / fs, 0.24); this.invInc = this.inc > 0 ? 1 / this.inc : 0; }
  setShape(hollow, width) {
    this.k = hollow; this.w = width;
    const re = 1 - hollow * Math.cos(TAU * width), im = -hollow * Math.sin(TAU * width);
    this.norm = 1 / Math.max(1e-3, Math.hypot(re, im)); this.rot = Math.atan2(im, re) / TAU;
  }
  setRemoveH1(a) { this.rem = a * 0.6366197723675814; }
  noteOn(start, frac) { this.h = wrap1(start + frac * this.inc); this.age = frac; }
  saw(p) {
    let y = 2 * p - 1; const reach = 2 * this.inc;
    if (p < reach) { const x = p * this.invInc; if (x <= this.age) y -= 2 * blep4(x); }
    if (p > 1 - reach) y -= 2 * blep4((p - 1) * this.invInc);
    return y;
  }
  next() {
    const p = wrapOnce(this.h - this.rot);
    let y = this.saw(p);
    if (this.k !== 0) y -= this.k * this.saw(wrapOnce(p + this.w));
    y *= this.norm;
    if (this.rem !== 0) y += this.rem * sinCycle(this.h);
    this.h += this.inc; if (this.h >= 1) this.h -= 1;
    this.age += 1;
    return y;
  }
}

// ================================= ladder (Ladder.h) =============================================
class LadderNL {
  constructor() { this.z = new Float64Array(4); this.y = new Float64Array(4); this.g = 0; this.k = 0; this.c = 1; this.in = 1; this.out = 1;
    this.s = new Float64Array(5); this.d = new Float64Array(5); this.A = new Float64Array(4); this.B = new Float64Array(4); }
  reset() { this.z.fill(0); this.y.fill(0); }
  setDrive(d) { this.in = d; this.out = 1 / d; }
  setReso(r) { this.k = clamp(r, 0, 1) * 2.88; this.c = 1 + 0.5 * this.k; }
  setCutoff(fc, fs) { this.g = Math.tan(PI * clamp(fc, 5, 0.45 * fs) / fs); }
  process(x) {
    x *= this.in * this.c;
    const s = this.s, d = this.d, y = this.y, z = this.z, g = this.g, k = this.k, a = this.A, b = this.B;
    const satd = (v, i) => { v = v < -3 ? -3 : (v > 3 ? 3 : v); const q = v * v, r = 1 / (27 + 9 * q), e = (27 - 3 * q) * r; s[i] = v * (27 + q) * r; d[i] = e * e; };
    satd(x - k * y[3], 0); for (let i = 0; i < 4; ++i) satd(y[i], i + 1);
    let pa = 0, pb = -k;
    for (let i = 0; i < 4; ++i) { const m = 1 / (1 + g * d[i + 1]), gd = g * d[i]; a[i] = m * (z[i] + g * (s[i] - s[i + 1]) - y[i] + gd * pa); b[i] = m * gd * pb; pa = a[i]; pb = b[i]; }
    const d4 = a[3] / (1 - b[3]);
    for (let i = 0; i < 4; ++i) y[i] += a[i] + b[i] * d4;
    for (let i = 0; i < 4; ++i) z[i] = 2 * y[i] - z[i];
    return y[3] * this.out;
  }
}

// ================================= envelopes (Env.h) =============================================
const clamp01 = x => x < 0 ? 0 : (x > 1 ? 1 : x);
const raisedCos = x => 0.5 - 0.5 * Math.cos(PI * clamp01(x));
class Fall {
  constructor(c = 3) { this.p = c; this.norm = Math.abs(c) < 1e-4 ? 1 : -1 / Math.expm1(-c); }
  at(x) { if (x <= 0) return 1; if (x >= 1) return 0; return Math.abs(this.p) < 1e-4 ? 1 - x : 1 + Math.expm1(-this.p * x) * this.norm; }
}
function easeIn(x, w) { if (x <= 0 || w <= 0) return Math.max(x, 0); return (x < w ? x * x / (2 * w) : x - 0.5 * w) / (1 - 0.5 * w); }
function fitGate(slot, wanted, release, minGap, share = 0.35) {
  const usable = Math.max(slot - minGap, 2), r = Math.max(1, Math.min(release, share * usable));
  return { gate: Math.max(0, Math.min(wanted, usable - r)), release: r };
}
class NoteEnv {
  constructor() { this.choking = false; this.attPow = 1; this.onset = 0; this.attack = 0; this.hold = 0; this.invSpan = 1; this.sustain = 0; this.corner = 0;
    this.gateAt = 0; this.release = 1; this.chokeAt = 0; this.chokeLen = 1; this.chokeGain = 1; this.fall = new Fall(); }
  startBass(first, frac, s, g) {
    this.onset = first - frac; this.attack = Math.max(0, s.attack); this.gateAt = g.gate; this.release = Math.max(1, g.release); this.choking = false; this.chokeGain = 1;
    this.hold = s.attack + s.hold; this.invSpan = 1 / Math.max(1, s.decay);
    this.attPow = s.attPow; this.sustain = s.sustain; this.corner = Math.min(0.5, Math.max(0, s.corner)); this.fall = new Fall(s.curve);
  }
  chokeValue(at) { return this.choking ? this.chokeGain * raisedCos(1 - (at - this.chokeAt) / this.chokeLen) : 1; }
  choke(at, len) { const f = Math.max(1, len); if (this.choking && at + f >= this.chokeAt + this.chokeLen) return; this.chokeGain = this.chokeValue(at); this.chokeAt = at; this.chokeLen = f; this.choking = true; }
  body(n) {
    const t = n - this.onset; if (t < 0) return 0;
    let a = t < this.attack ? raisedCos(t / this.attack) : 1;
    if (this.attPow !== 1 && t < this.attack) a = Math.pow(a, this.attPow);
    const x = (t - this.hold) * this.invSpan;
    return a * (this.sustain + (1 - this.sustain) * this.fall.at(easeIn(x, this.corner)));
  }
  gate(n) {
    const t = n - this.onset; if (t < 0 || t >= this.gateAt + this.release) return 0;
    const g = t <= this.gateAt ? 1 : raisedCos((this.gateAt + this.release - t) / this.release);
    return this.choking ? g * this.chokeValue(n) : g;
  }
  finished(n) { return n - this.onset >= this.gateAt + this.release || (this.choking && n >= this.chokeAt + this.chokeLen); }
}
function cutoffGrid(dec, curve, oct) {
  const p = Math.max(1e-3, curve), tau = Math.max(1, dec) / p, q = oct * 0.693147 / -Math.expm1(-p);
  const per = 216.4 * (q * q + q) / (tau * tau);
  for (const n of [16, 8, 4, 2]) if (per * n * n <= 2) return n;
  return 1;
}
class CutoffEnv {
  start(first, frac, base, oct, dec, curve, sus, grid) {
    this.first = first; this.frac = frac; this.base = base; this.oct = oct; this.sus = sus; this.inv = 1 / Math.max(1, dec); this.fall = new Fall(curve);
    this.grid = Math.max(1, grid); this.cell = -1; this.landing = Math.trunc(Math.max(1, dec)); this.a = 0; this.b = 0;
  }
  exact(d) { return this.base * Math.pow(2, this.oct * (this.sus + (1 - this.sus) * this.fall.at((d + this.frac) * this.inv))); }
  at(n) {
    const d = n - this.first, g = this.grid, c = Math.floor(d / g);
    if (d + g > this.landing && d < this.landing + g) return this.exact(d);
    if (c !== this.cell) { this.a = this.exact(c * g); this.b = this.exact((c + 1) * g); this.cell = c; }
    return this.a + (this.b - this.a) * (d - c * g) / g;
  }
}

// ================================= shaping (AntiAlias.h) =========================================
const softClip = (k, x) => { const a = Math.abs(x); if (a < k) return x; const m = k + (1 - k) * Math.tanh((a - k) / (1 - k)); return x < 0 ? -m : m; };
const DECIM = (() => {
  const bessel = x => { let s = 1, t = 1; for (let k = 1; k < 40; ++k) { t *= (0.5 * x / k) * (0.5 * x / k); s += t; } return s; };
  const h = new Float64Array(20); let sum = 0.5;
  for (let i = 0; i < 20; ++i) { const m = 2 * i + 1, r = m / 40; h[i] = Math.sin(0.5 * PI * m) / (PI * m) * bessel(9 * Math.sqrt(1 - r * r)) / bessel(9); sum += 2 * h[i]; }
  for (let i = 0; i < 20; ++i) h[i] /= sum;
  return { h, mid: 0.5 / sum };
})();
class Decim2 {
  constructor() { this.z = new Float64Array(168); this.w = 0; }
  reset() { this.z.fill(0); this.w = 0; }
  push(x) { this.z[this.w] = this.z[this.w + 84] = x; if (++this.w === 84) this.w = 0; }
  process(a, b) {
    this.push(a); this.push(b);
    const z = this.z, o = this.w, c = o + 84 - 2 - 40, h = DECIM.h;
    let y = DECIM.mid * z[c];
    for (let i = 0; i < 20; ++i) y += h[i] * (z[c - 2 * i - 1] + z[c + 2 * i + 1]);
    return y;
  }
}

// ================================= macros (Macros.h) =============================================
function applyMacros(h, darkness, depth, gateTrim = 0.04) {
  const lim = (v, lo, hi, home) => clamp(v, Math.min(lo, home), Math.max(hi, home));
  const x = 2 * clamp(darkness, 0, 1) - 1, y = 2 * clamp(depth, 0, 1) - 1, xd = Math.max(x, 0), yd = Math.max(y, 0);
  const p = Object.assign({}, h);
  if (x !== 0) {
    const oct = o => Math.pow(2, -o * x);
    p.kickToneHz = lim(h.kickToneHz * oct(1.6), 220, 8000, h.kickToneHz);
    p.clickLpHz = lim(h.clickLpHz * oct(1), 2000, 16000, h.clickLpHz);
    p.clickDb = lim(h.clickDb - 6 * x, -60, -3, h.clickDb);
    p.kickAttackDriveDb = lim(h.kickAttackDriveDb - 4 * x, -12, 12, h.kickAttackDriveDb);
    p.bassCutoffHz = lim(h.bassCutoffHz * oct(1), 40, 800, h.bassCutoffHz);
    p.midPostLpHz = lim(h.midPostLpHz * oct(1.6), 350, 12000, h.midPostLpHz);
    p.pmIndex = lim(h.pmIndex * oct(0.75), 0, 8, h.pmIndex);
    p.translateDb = lim(h.translateDb - 3 * xd, -24, 0, h.translateDb);
    p.bassAttackMs = h.bassAttackMs + xd;
    p.roomDampHz = lim(h.roomDampHz * oct(0.5), 400, 3000, h.roomDampHz);
  }
  if (y !== 0) {
    p.bassSustain = lim(h.bassSustain + 0.2 * y, 0.1, 0.85, h.bassSustain);
    p.bassHoldT16 = lim(h.bassHoldT16 + 0.1 * y, 0, 0.5, h.bassHoldT16);
    p.kickBodyFallDb = lim(h.kickBodyFallDb - 5 * y, 4, 40, h.kickBodyFallDb);
    p.kickBodyHold = lim(h.kickBodyHold + 0.12 * y, 0, 0.8, h.kickBodyHold);
    p.densDb = lim(h.densDb + 1.5 * y, 0, 6, h.densDb);
    p.midDb = h.midDb - 1.5 * y;
    p.bassGate = lim(h.bassGate - gateTrim * yd, 0.25, 2, h.bassGate);
  }
  return p;
}

// ================================= clock (Clock.h) ===============================================
const TPB = 48;
class Clock {
  constructor() { this.seg = []; for (let i = 0; i < 8; ++i) this.seg.push({ start: 0, end: 0, ppq: 0, bps: 0 }); this.numSegments = 0; this.change = 0; this.relocated = false;
    this.looping = false; this.loopStart = 0; this.loopEnd = 0; this.lateBeats = 0; this.sr = 48000; this.bpm = 145; this.expected = 0; this.heldPpq = 0; this.lastN = 0;
    this.running = false; this.held = false; this.wrapAtNext = false; this.wrappedLast = false; }
  prepare(sr) { this.sr = sr; this.running = false; this.held = false; this.numSegments = 0; }
  process(h, n) {   // change: 0 none, 1 started, 2 stopped, 3 jumped
    this.numSegments = 0; this.change = 0; this.relocated = false;
    if (n <= 0) return;
    if (h.hasBpm && h.bpm >= 20 && h.bpm <= 999) this.bpm = h.bpm;
    const sr = this.sr, bps = this.bpm / (60 * sr), spb = 1 / bps;
    if (!h.playing || !h.hasPpq || !(Math.abs(h.ppq) < 1e8)) { if (this.running) this.change = 2; this.running = this.held = false; return; }
    this.looping = !!h.hasLoop && h.loopEnd - h.loopStart > 16 * bps; this.loopStart = h.loopStart || 0; this.loopEnd = h.loopEnd || 0;
    const loopLen = this.loopEnd - this.loopStart;
    this.lateBeats = 0.010 * sr * bps;
    let pos = h.ppq;
    if (!this.running) { this.running = true; this.held = false; this.change = 1; this.relocated = true; }
    else {
      const err = (h.ppq - this.expected) * spb, tol = Math.max(0.020 * sr, 0.25 * this.lastN), errLoop = this.looping ? Math.abs(err) - loopLen * spb : 1e18;
      if (Math.abs(err) <= 2) { pos = this.expected + 0.1 * (h.ppq - this.expected); this.held = false; }
      else if (Math.abs(err) <= tol) this.held = false;
      else if (Math.abs(errLoop) <= tol) { this.relocated = true; this.held = false; }
      else if (Math.abs(err) < 0.25 * sr && !(this.held && Math.abs((h.ppq - this.heldPpq) * spb) <= 2)) { this.held = true; this.heldPpq = h.ppq + n * bps; pos = this.expected; }
      else { if (this.held) this.lateBeats = Math.min(this.lastN + 0.010 * sr, 0.030 * sr) * bps; this.held = false; this.change = 3; this.relocated = true; }
    }
    let s = 0;
    while (s < n && this.numSegments < 8) {
      const g = this.seg[this.numSegments++]; g.start = s; g.end = n; g.ppq = pos; g.bps = bps;
      const inside = this.looping && pos < this.loopEnd - 1.5 * bps, w = inside ? s + (this.loopEnd - pos) * spb : 1e18;
      if (w < n + 1.5) { g.end = Math.min(n, Math.ceil(w - 1e-6)); pos = this.loopStart + (g.end - w) * bps; s = g.end; if (s >= n) { this.wrapAtNext = true; break; } }
      else { pos += (n - s) * bps; s = n; }
    }
    this.expected = pos; this.lastN = n;
  }
  wrapsBefore(i) { return i > 0 || this.wrappedLast; }
  endBlock() { this.wrappedLast = this.wrapAtNext; this.wrapAtNext = false; }
}
const tickAtOrAfter = ppq => Math.ceil(ppq * TPB - 1e-4);
class Lane {
  prepare(sr) { this.minRefire = Math.trunc(0.030 * sr); this.cursor = 0; this.total = 0; this.lastFire = -this.minRefire; this.relocatedNow = false; }
  process(c, maxOff, active, fire) {
    const o = { v: 0 };
    for (let i = 0; i < c.numSegments; ++i) {
      const g = c.seg[i];
      if (i === 0 && c.relocated) { this.cursor = tickAtOrAfter(g.ppq - c.lateBeats); this.relocatedNow = true; }
      else if (c.wrapsBefore(i) && c.looping) this.cursor = tickAtOrAfter(c.loopStart) + Math.max(0, this.cursor - tickAtOrAfter(c.loopEnd));
      const spb = 1 / g.bps, endPpq = g.ppq + (g.end - g.start) * g.bps, fold = c.looping && g.ppq < c.loopEnd;
      const firstAfterLoop = fold ? tickAtOrAfter(c.loopEnd) : Infinity, last = Math.floor((endPpq + maxOff) * TPB);
      for (let t = this.cursor; t <= last; ++t) {
        const src = t >= firstAfterLoop ? t - firstAfterLoop + tickAtOrAfter(c.loopStart) : t;
        o.v = 0; const on = active(src, o);
        const at = t / TPB + (on ? o.v : 0), x = g.start + (at - g.ppq) * spb;
        let smp = Math.ceil(clamp(x, -1e6, 1e6) - 1e-4);
        if (smp >= g.end) { if (on) break; continue; }
        this.cursor = t + 1;
        if (!on) continue;
        let frac = smp - x;
        if (smp < g.start) { if (g.start - x > c.lateBeats * spb + 2) continue; smp = g.start; frac = 0; }
        if (this.relocatedNow && this.total + smp - this.lastFire < this.minRefire) continue;
        this.lastFire = this.total + smp;
        fire(smp, clamp(frac, 0, 0.999999), src);
      }
      this.relocatedNow = false;
    }
  }
  endBlock(n) { this.total += n; }
}
class Transport {   // InternalTransport
  constructor() { this.on = false; this.anchor = 0; this.bpm = 145; this.count = 0; }
  start(at, bpm) { this.anchor = at; this.bpm = bpm; this.count = 0; this.on = true; }
  stop() { this.on = false; }
  next(n, bpm, sr) {
    if (!this.on) return { playing: false };
    if (bpm !== this.bpm) { this.anchor += this.count * this.bpm / (60 * sr); this.count = 0; this.bpm = bpm; }
    const h = { playing: true, hasPpq: true, hasBpm: true, bpm: this.bpm, ppq: this.anchor + this.count * this.bpm / (60 * sr) }; this.count += n; return h;
  }
}
const barIndex = t => Math.floor(t / 192);

// ================================= patterns (Pattern.h) ==========================================
const kBeat = 48, kBarTicks = 192, GHOST = 0, SOFT = 1, FULL = 2;
const emptyBar = () => ({ kick: [], ghost: [], note: [] });
const cloneBar = b => ({ kick: b.kick.slice(), ghost: b.ghost.slice(), note: b.note.map(n => Object.assign({}, n)) });
const hasKick = (b, t) => b.kick.indexOf(t) >= 0;
const noteAt = (b, t) => { for (const n of b.note) if (n.tick === t) return n; return null; };
// A note slot may carry {+7}, {-2} or {~+5}: semitones from the root; ~ slides into it from the previous note; {?40} plays it 40% of the time,
// and the two combine as {~+5?40}. k = quiet kick. A hold (-) may carry a note across a beat line, but not across a kick or rest.
function parseBar(text) {
  const b = emptyBar(), beats = []; let cur = '', depth = 0;
  for (const c of text + ' ') { if (c === '{') ++depth; if (c === '}') --depth; if (c === ' ' && depth === 0) { if (cur.length) beats.push(cur); cur = ''; } else cur += c; }
  if (beats.length !== 4 || depth !== 0) return null;
  let held = false;
  for (let bt = 0; bt < 4; ++bt) {
    const raw = beats[bt], mod = []; let s = '';
    for (let i = 0; i < raw.length; ++i) {
      const c = raw[i];
      if (c === '{') { const j = raw.indexOf('}', i); if (j < 0 || !mod.length || mod[mod.length - 1] !== '') return null; mod[mod.length - 1] = raw.slice(i + 1, j); if (!mod[mod.length - 1]) return null; i = j; continue; }
      s += c; if (c !== '[' && c !== ']') mod.push('');
    }
    const sl = [], br = s.indexOf('[');
    if (br >= 0) {
      if (br !== 2 || s.length !== 7 || s[6] !== ']') return null;
      for (let i = 0; i < 2; ++i) sl.push({ c: s[i], tick: i * 12, len: 12 });
      for (let i = 0; i < 3; ++i) sl.push({ c: s[3 + i], tick: 24 + i * 8, len: 8 });
    } else {
      const n = s.length; if (n !== 3 && n !== 4 && n !== 6 && n !== 8) return null;
      for (let i = 0; i < n; ++i) sl.push({ c: s[i], tick: i * (kBeat / n), len: kBeat / n });
    }
    let lastIdx = -1;
    for (let qi = 0; qi < sl.length; ++qi) {
      const q = sl[qi], md = mod[qi], t = bt * kBeat + q.tick, nn = b.note.length;
      if (md && 'bBg^'.indexOf(q.c) < 0) return null;
      if (q.c === 'K' || q.c === 'k') { if (b.kick.length < 16) { b.kick.push(t); b.ghost.push(q.c === 'k'); } held = false; }
      else if (q.c === '.') held = false;
      else if (q.c === '-') { if (!held || nn === 0) return null; b.note[nn - 1].len += q.len; }
      else if (q.c === '^' && held && b.note[nn - 1].len > q.len) { const n = b.note[nn - 1]; n.glideTick = t; n.len += q.len; }
      else if ('bBg^'.indexOf(q.c) >= 0) {
        if (nn >= 40) return null;
        const n = { tick: t, len: q.len, semis: 0, midSemis: q.c === '^' ? 12 : 0, accent: q.c === 'g' ? GHOST : q.c === 'b' ? SOFT : FULL, lastOfBeat: false, glideTick: -1, slide: false, chance: 100 };
        if (md) {
          let i = 0; if (md[0] === '~') { n.slide = true; ++i; }
          const qm = md.indexOf('?'), num = qm < 0 ? md.slice(i) : md.slice(i, qm);
          if (num) { if (!/^[+-]?\d+$/.test(num)) return null; const v = parseInt(num, 10); if (v < -12 || v > 12) return null; n.semis = v; }
          if (qm >= 0) { const c = md.slice(qm + 1); if (!/^\d{1,3}$/.test(c)) return null; const v = parseInt(c, 10); if (v < 1 || v > 100) return null; n.chance = v; }
        }
        b.note.push(n);
        lastIdx = b.note.length - 1; held = true;
      } else return null;
    }
    if (lastIdx >= 0) b.note[lastIdx].lastOfBeat = true;
  }
  return b;
}
function parseBars(text) {
  if (!text) return [];
  const parts = text.split('|'); if (parts.length > 4) return null;
  const out = []; for (const p of parts) { const b = parseBar(p); if (!b) return null; out.push(b); }
  return out;
}
const M64 = (1n << 64n) - 1n;
function mix64(z) { z = (z + 0x9E3779B97F4A7C15n) & M64; z = ((z ^ (z >> 30n)) * 0xBF58476D1CE4E5B9n) & M64; z = ((z ^ (z >> 27n)) * 0x94D049BB133111EBn) & M64; return z ^ (z >> 31n); }
function rnd(seed, lane, a, b = 0) {
  let z = mix64(BigInt.asUintN(64, BigInt(seed) * 31n + BigInt(lane)));
  z = mix64((z + BigInt.asUintN(64, BigInt(a))) & M64);
  z = mix64((z + BigInt.asUintN(64, BigInt(b))) & M64);
  return Number(z >> 11n) * 2 ** -53;
}
const pmod = (a, b) => { const r = a % b; return r < 0 ? r + b : r; };
const nextSeed = s => Number(BigInt.asUintN(32, mix64(BigInt(s) + 1n)) | 1n);
const kNumStyles = 5;
const pAny = [[.15, .60, .80, 1], [.35, .80, 1, 1], [.05, .30, .60, .90], [.15, .60, .90, 1], [.03, .10, .25, .50]].map(r => r.map(f32));
const pKick = [[.10, .25], [.25, .50], [.05, .15], [.25, .50], [.05, .10]].map(r => r.map(f32));
const pMove = [[.15, .60], [.30, .70], [.10, .50], [.30, .70], [.05, .25]].map(r => r.map(f32));
const DW = D.degreeWeights.map(r => r.map(f32));
const sameGen = (a, b) => a.fill === b.fill && a.variation === b.variation && a.dropouts === b.dropouts && a.movement === b.movement && a.phraseBars === b.phraseBars && a.moveNotes === b.moveNotes && a.moveMode === b.moveMode
  && a.cycle === b.cycle && a.handoff === b.handoff && a.guard === b.guard && a.off[0] === b.off[0] && a.off[1] === b.off[1] && a.off[2] === b.off[2] && a.off[3] === b.off[3];
const offTicks = (s, t) => pmod(t, 12) === 0 ? s.off[pmod(t, 48) / 12] : 0;
// Cycle: the bass notes of the first N sixteenths of the home pattern, looped from the song start over the home bar's kicks (Pattern.h cycleBar).
function cycleBar(g, s, bar) {
  const nH = g.home.length, h = g.home[pmod(bar, nH)], b = { kick: h.kick.slice(), ghost: h.ghost.slice(), note: [] };
  const L = s.cycle * 12, H = nH * kBarTicks, t0 = bar * kBarTicks, tmp = [];
  for (let c = (t0 - pmod(t0, L)) / L; c * L < t0 + kBarTicks; ++c)
    for (let r = 0; r * H < L; ++r)
      for (let hb = 0; hb < nH; ++hb)
        for (const src of g.home[hb].note) {
          const pos = r * H + hb * kBarTicks + src.tick, at = c * L + pos - t0;
          if (pos >= L || at < 0 || at >= kBarTicks || tmp.length >= 64) continue;
          const x = Object.assign({}, src); x.tick = at; x.len = Math.min(src.len, L - pos);
          if (src.glideTick >= 0) { const rel = src.glideTick - src.tick; x.glideTick = rel < x.len ? at + rel : -1; }
          tmp.push(x);
        }
  for (let i = 1; i < tmp.length; ++i) for (let j = i; j > 0 && tmp[j - 1].tick > tmp[j].tick; --j) { const t = tmp[j - 1]; tmp[j - 1] = tmp[j]; tmp[j] = t; }
  const pv = g.home[pmod(bar - 1, nH)];
  let any = pv.kick.length > 0, kept = false, last = any ? pv.kick[pv.kick.length - 1] - kBarTicks : 0, ki = 0;
  for (const x of tmp) {
    while (ki < b.kick.length && b.kick[ki] <= x.tick) { last = b.kick[ki++]; any = true; kept = false; }
    let ok = true;
    if (any) {
      let d = x.tick + offTicks(s, x.tick) - last;
      if (last < 0) d = Math.min(d, x.tick - last);
      const midOnly = (s.handoff === 1 && x.accent === SOFT) || (s.handoff === 2 && last >= 0 && !kept);
      ok = midOnly || d >= s.guard - 1e-9;
    }
    if (ok && b.note.length < 40) { b.note.push(x); kept = true; }
  }
  const nn = b.note.length; for (let i = 0; i < nn; ++i) b.note[i].lastOfBeat = i === nn - 1 || Math.trunc(b.note[i + 1].tick / kBeat) !== Math.trunc(b.note[i].tick / kBeat);
  return b;
}
function resolveBar(g, s, bar) {
  const b = resolveCore(g, s, bar);
  let drop = false; for (const n of b.note) if (n.chance < 100 && !(rnd(g.seed, 13, bar, n.tick) * 100 < n.chance)) drop = true;
  if (!drop) return b;
  const c = cloneBar(b); c.note = c.note.filter(n => n.chance >= 100 || rnd(g.seed, 13, bar, n.tick) * 100 < n.chance); return c;
}
function resolveCore(g, s, bar) {
  if (g.home.length <= 0) return emptyBar();
  let b = s.cycle >= 3 ? cycleBar(g, s, bar) : g.home[pmod(bar, g.home.length)];
  const m = pmod(bar, 32);
  if (s.fill && g.turn.length > 0) return g.turn[pmod(bar, g.turn.length)];
  const tier = m === 31 ? 3 : m % 16 === 15 ? 2 : m % 8 === 7 ? 1 : m % 4 === 3 ? 0 : -1;
  if (tier < 0) return b;
  b = cloneBar(b);
  const st = clamp(g.style, 0, kNumStyles - 1), phraseEnd = pmod(bar + 1, Math.max(1, s.phraseBars)) === 0;
  if (tier >= 2 && rnd(g.seed, 1, bar) < f32(pKick[st][tier - 2] * s.dropouts)) {
    const hole = st !== 2 && st !== 4 && rnd(g.seed, 2, bar) < 0.35;
    b.ghost = b.ghost.filter((g, i) => b.kick[i] < 144); b.kick = b.kick.filter(t => t < 144); if (hole) b.note = b.note.filter(n => n.tick < 144);
    return b;
  }
  if (rnd(g.seed, 3, bar) < f32(pAny[st][tier] * s.variation)) {
    if (g.turn.length > 0 && (phraseEnd || tier >= 1)) b = cloneBar(g.turn[Math.trunc(rnd(g.seed, 4, bar) * g.turn.length) % g.turn.length]);
    else if (b.note.length > 1 && b.note[b.note.length - 1].tick > 156) { if (rnd(g.seed, 5, bar) < 0.6) b.note[b.note.length - 1].accent = GHOST; else b.note.pop(); }
  }
  if (s.moveMode === 1 && rnd(g.seed, 6, bar) < f32(pMove[st][phraseEnd ? 1 : 0] * s.movement)) {
    const which = [3, 2, 3, 0], steps = [1, -2, 12, -12], rot = Math.trunc(rnd(g.seed, 11, bar) * 4);
    for (let bt = 0; bt < 4; ++bt) {
      const w = which[(bt + rot) % 4]; if (w === 0) continue; let c = 0;
      for (let i = 0; i < b.note.length; ++i) if (b.note[i].tick >= bt * kBeat && b.note[i].tick < (bt + 1) * kBeat && ++c === w) {
        let first = true; for (const k of b.kick) if (k < b.note[i].tick) { first = true; for (let j = 0; j < i; ++j) if (b.note[j].tick > k) first = false; }
        if (!first && b.note[i].semis === 0) b.note[i].semis = steps[Math.trunc(rnd(g.seed, 12, bar, bt) * 4) & 3];
        break;
      }
    }
  }
  else if (rnd(g.seed, 6, bar) < f32(pMove[st][phraseEnd ? 1 : 0] * s.movement)) {
    const w = DW[g.row]; let sum = 0; for (let i = 0; i < 8; ++i) sum = f32(sum + w[i]);
    if (sum > 0) {
      let r = rnd(g.seed, 7, bar) * sum, deg = 0;
      for (let i = 0; i < 8; ++i) { if (w[i] <= 0) continue; deg = D.degrees[i]; if ((r -= w[i]) <= 0) break; }
      let n = 1 + Math.trunc(rnd(g.seed, 8, bar) * s.moveNotes);
      for (let i = b.note.length - 1; i > 0 && n > 0; --i) {
        let ok = b.note[i].tick >= 96 && b.note[i].len > 8;
        for (const k of b.kick) if (k < b.note[i].tick && k > b.note[i - 1].tick) ok = b.note[i].tick - k >= 24 && ok;
        if (ok) { b.note[i].semis = deg; --n; }
      }
    }
  }
  return b;
}

// ================================= engine (Engine.h) =============================================
class Biquad {
  constructor() { this.b0 = 1; this.b1 = 0; this.b2 = 0; this.a1 = 0; this.a2 = 0; this.z1 = 0; this.z2 = 0; }
  reset() { this.z1 = this.z2 = 0; }
  set(high, f, q, fs) {
    const w = TAU * Math.min(f, 0.45 * fs) / fs, c = Math.cos(w), al = Math.sin(w) / (2 * q), a0 = 1 + al;
    this.b0 = (high ? 1 + c : 1 - c) * 0.5 / a0; this.b1 = (high ? -(1 + c) : 1 - c) / a0; this.b2 = this.b0; this.a1 = -2 * c / a0; this.a2 = (1 - al) / a0;
  }
  run(x) { const y = this.b0 * x + this.z1; this.z1 = this.b1 * x - this.a1 * y + this.z2; this.z2 = this.b2 * x - this.a2 * y; return y; }
}
class HP4 {
  constructor() { this.a = new Biquad(); this.b = new Biquad(); this.lr = true; }
  set(f, fs) { this.a.set(true, f, this.lr ? 0.70710678 : 0.54119610, fs); this.b.set(true, f, this.lr ? 0.70710678 : 1.30656296, fs); }
  reset() { this.a.reset(); this.b.reset(); }
  run(x) { return this.b.run(this.a.run(x)); }
}
// ================================= four-operator FM (Fm.h) =======================================
const gMix = 0, gAlgo = 1, gTone = 2, gTime = 3, gFType = 4, gFCut = 5, gFReso = 6, gFEnv = 7, gFDec = 8, gLMode = 9, gLWave = 10, gLHz = 11, gLSync = 12, gLPitch = 13, gLDest = 14, gLAmt = 15;
const oWave = 0, oCoarse = 1, oFine = 2, oFixed = 3, oHz = 4, oLevel = 5, oFb = 6, oPhase = 7, oAtt = 8, oDec = 9, oSus = 10, oRel = 11, oLoop = 12, oVel = 13, oSweep = 14, oLfo = 15, OPS = 16, PITCH = 80;
const ALGO = [[[2, 4, 8, 0], 1], [[2, 12, 0, 0], 1], [[6, 0, 8, 0], 1], [[6, 8, 8, 0], 1], [[14, 0, 0, 0], 1], [[0, 4, 8, 0], 3], [[0, 12, 0, 0], 3], [[2, 0, 8, 0], 5], [[8, 8, 8, 0], 7], [[0, 0, 8, 0], 7], [[0, 0, 0, 0], 15]];
const kTab = 4096;
const FMTAB = (() => { const cnt = [3, 8, 32], out = [];
  for (let w = 0; w < 7; ++w) { const y = new Float64Array(kTab), t = new Float32Array(kTab + 1); let pk = 0;
    for (let i = 0; i < kTab; ++i) { let s = 0; const x = TAU * i / kTab;
      if (w < 3) for (let n = 1; n <= cnt[w]; ++n) s += Math.sin(n * x) / n;
      else if (w < 6) for (let n = 0; n < cnt[w - 3]; ++n) s += Math.sin((2 * n + 1) * x) / (2 * n + 1);
      else for (let n = 0; n < 12; ++n) s += (n % 2 ? -1 : 1) * Math.sin((2 * n + 1) * x) / ((2 * n + 1) * (2 * n + 1));
      y[i] = s; pk = Math.max(pk, Math.abs(s)); }
    for (let i = 0; i < kTab; ++i) t[i] = y[i] / pk; t[kTab] = t[0]; out.push(t); }
  return out; })();
const stepOf = (v, n) => clamp(Math.round(v), 0, n - 1);
function fmPlan(p, at, c) {
  const g = i => p[at + i], q = { op: [], os: c.os, f0: c.f0, end: c.end, algo: stepOf(g(gAlgo), 11), idxEnd: -1, idxFade: 1, pitchSt: 0, pitchDec: 1 }, x = 2 * c.dark - 1, ms = .001 * c.os * g(gTime);
  q.tone = g(gTone) * Math.pow(2, -1.6 * x); q.idx = 2 * c.idx * Math.pow(2, -.75 * x);
  const beats = [0, 0, 2, 1, 2 / 3, .5, 1 / 3, .25]; let sum = 0;
  for (let i = 0; i < 4; ++i) {
    const o = k => p[at + 16 + i * OPS + k], r = {}; r.wave = stepOf(o(oWave), 11); r.car = (ALGO[q.algo][1] >> i & 1) !== 0;
    const co = stepOf(o(oCoarse), 49); r.ratio = (co === 0 ? .5 : co) + o(oFine) * .001; r.hz = o(oFixed) > .5 ? o(oHz) : 0;
    r.lev = dB(o(oLevel)) * Math.min(4, Math.pow(10, -1.2 * o(oVel) * (1 - c.accent))); r.fb = .4 * o(oFb); r.phase = o(oPhase) / 360;
    r.att = Math.max(1, o(oAtt) * ms); r.dec = Math.max(1, o(oDec) * ms); r.sus = o(oSus); if (r.car && c.depth !== .5) r.sus = clamp(r.sus + .4 * (c.depth - .5), 0, 1);
    r.rel = clamp(o(oRel) * ms, 1, Math.max(1, .9 * c.end)); const lp = stepOf(o(oLoop), 8); r.loop = lp === 0 ? 0 : lp === 1 ? r.att + r.dec : beats[lp] * c.t16;
    r.sweep = o(oSweep) > .5; r.lfo = o(oLfo) > .5; if (r.car) sum += dB(o(oLevel)); q.op.push(r);
  }
  q.norm = 1 / Math.max(1, sum);
  q.ftype = stepOf(g(gFType), 6); q.fcut = g(gFCut) * Math.pow(2, -x); q.freso = g(gFReso); q.fenv = g(gFEnv); q.fdec = Math.exp(-5 / Math.max(1, g(gFDec) * ms));
  const lm = stepOf(g(gLMode), 3); q.lwave = stepOf(g(gLWave), 6);
  q.linc = lm === 2 ? 1 / ([4, 2, 4 / 3, 1, 2 / 3, .5, .25][stepOf(g(gLSync), 7)] * c.t16) : g(gLHz) * (lm === 1 ? c.f0 / 46.25 : 1) / c.os; q.lpitch = g(gLPitch); q.ldest = stepOf(g(gLDest), 4); q.lamt = g(gLAmt);
  if (c.bass) { q.pitchSt = g(PITCH); q.pitchDec = Math.exp(-5 / Math.max(1, g(PITCH + 1) * ms)); }
  return q;
}
class Svf {
  constructor() { this.a1 = this.a2 = this.a3 = 0; this.k = 1; this.s1 = this.s2 = 0; this.lo = this.bp = 0; }
  reset() { this.s1 = this.s2 = 0; }
  set(f, kk, fs) { const g = Math.tan(.5 * TAU * f / fs); this.k = kk; this.a1 = 1 / (1 + g * (g + kk)); this.a2 = g * this.a1; this.a3 = g * this.a2; }
  run(x) { const v3 = x - this.s2, v1 = this.a1 * this.s1 + this.a2 * v3, v2 = this.s2 + this.a2 * this.s1 + this.a3 * v3; this.s1 = 2 * v1 - this.s1; this.s2 = 2 * v2 - this.s2; this.lo = v2; this.bp = v1; }
}
function fmWave(w, ph, s) {
  if (w === 10) return white(s.rng);
  if (w === 1 || w === 2) { const q = w === 1 ? 127 : 7; return Math.floor(sinCycle(ph) * q + .5) / q; }
  const t = FMTAB[w - 3], x = ph * kTab, i = Math.min(Math.trunc(x), kTab - 1); return t[i] + (x - i) * (t[i + 1] - t[i]);
}
class FmVoice {
  constructor() { this.st = [0, 1, 2, 3].map(() => ({ ph: 0, e: 0, t: 0, from: 0, at: 1, dc: 0, m1: 0, m2: 0, w: 1, rise: true, rng: { v: 1 } })); this.f1 = new Svf(); this.f2 = new Svf(); this.out = new Float64Array(4); this.lrng = { v: 1 }; this.p = null; }
  start(q, cycles) {
    this.p = q; this.n = 0; this.fe = 1; this.pe = q.pitchSt; this.pm = 1; this.lph = 0; this.lrng.v = 0x6D2B79F5; this.f1.reset(); this.f2.reset();
    for (let i = 0; i < 4; ++i) { const s = this.st[i], o = q.op[i]; s.e = s.t = s.from = s.m1 = s.m2 = 0; s.at = s.w = 1; s.rise = true; s.ph = wrap1(cycles * (o.hz > 0 ? o.hz / q.f0 : o.ratio) + o.phase); s.dc = Math.exp(-5 / o.dec); s.rng.v = (0x9E3779B9 + 0x1234567 * i) >>> 0; }
    white(this.lrng); this.sh = white(this.lrng);
  }
  next(inc, inc0, idxMul) {
    const p = this.p, n = this.n, ctl = (n & 7) === 0, t = n, out = this.out;
    let l = 0; if (p.lpitch !== 0 || p.ldest !== 0) l = this.lfo();
    if (ctl && p.pitchSt !== 0) this.pm = Math.pow(2, this.pe / 12);
    this.pe *= p.pitchDec; const lp = p.lpitch !== 0 ? Math.pow(2, p.lpitch * l / 12) : 1;
    let ix = p.idx * idxMul, vol = p.norm;
    if (p.ldest === 1) ix *= Math.max(0, 1 + p.lamt * l); else if (p.ldest === 2) vol *= 1 - Math.abs(p.lamt) * (.5 - .5 * (p.lamt < 0 ? -l : l));
    if (p.idxEnd >= 0) { const r = (p.idxEnd - t) / p.idxFade; ix *= r <= 0 ? 0 : r >= 1 ? 1 : .5 - .5 * sinCycle(wrap1(.25 + .5 * r)); }
    const rl = p.end - t, mod = ALGO[p.algo][0]; let y = 0;
    for (let i = 4; --i >= 0;) {
      const o = p.op[i], s = this.st[i]; if (o.lev <= 0) { out[i] = 0; continue; }
      let d = o.hz > 0 ? o.hz / p.os : inc0 * o.ratio; if (o.sweep) d *= p.pitchSt !== 0 ? this.pm * (inc / inc0) : inc / inc0; if (o.lfo) d *= lp;
      if (ctl) { const f = d * p.os, g = clamp((.45 * p.os - f) / (.05 * p.os), 0, 1), z = f / p.tone; s.w = o.car ? g : g / Math.sqrt(1 + z * z); }
      if (o.loop > 0 && s.t >= o.loop) { s.t -= o.loop; s.rise = true; s.from = s.e; s.at = Math.max(o.att, .0005 * p.os); } else if (n === 0) { s.rise = true; s.from = 0; s.at = o.att; }
      if (s.rise) { s.e = s.from + (1 - s.from) * Math.min(1, s.t / s.at); if (s.t >= s.at) s.rise = false; } else s.e = o.sus + (s.e - o.sus) * s.dc;
      s.t += 1; let e = s.e; if (rl < o.rel) { const r = Math.max(0, rl / o.rel); e *= r * r; }
      let m = 0; const mk = mod[i]; for (let j = i + 1; j < 4; ++j) if (mk >> j & 1) m += out[j];
      m = m * ix; if (o.fb > 0) m += o.fb * .5 * (s.m1 + s.m2);
      const v = o.wave === 0 ? sinCycle(wrap1(s.ph + m)) : fmWave(o.wave, wrap1(s.ph + m), s); s.m2 = s.m1; s.m1 = v;
      s.ph = wrap1(s.ph + d); out[i] = v * o.lev * e * s.w; if (o.car) y += out[i];
    }
    y *= vol;
    if (p.ftype > 0) {
      const f1 = this.f1, f2 = this.f2;
      if (ctl) { const f = clamp(p.fcut * Math.pow(2, p.fenv * this.fe + (p.ldest === 3 ? 3 * p.lamt * l : 0)), 20, .42 * p.os); f1.set(f, 2 - 1.9 * p.freso, p.os); if (p.ftype === 2) f2.set(f, 1.4, p.os); }
      f1.run(y);
      if (p.ftype === 1) y = f1.lo; else if (p.ftype === 2) { f2.run(f1.lo); y = f2.lo; } else if (p.ftype === 3) y = y - f1.k * f1.bp - f1.lo; else if (p.ftype === 4) y = f1.k * f1.bp; else y = y - f1.k * f1.bp;
    }
    this.fe *= p.fdec; this.n = n + 1; return y;
  }
  lfo() {
    const p = this.p, x = this.lph; let y;
    switch (p.lwave) { case 0: y = sinCycle(x); break; case 1: y = x < .25 ? 4 * x : x < .75 ? 2 - 4 * x : 4 * x - 4; break; case 2: y = 2 * x - 1; break; case 3: y = 1 - 2 * x; break; case 4: y = x < .5 ? 1 : -1; break; default: y = this.sh; }
    this.lph += p.linc; if (this.lph >= 1) { this.lph = wrap1(this.lph); this.sh = white(this.lrng); } return y;
  }
}
// Filter, amp ADSR and pitch envelope of one note (Shape.h). Times are samples at c.sr.
const [sFType, sFCut, sFReso, sFTrack, sFVel, sFEnv, sFAtt, sFDec, sFSus, sFRel, sAOn, sAAtt, sADec, sASus, sARel, sPStart, sPAtt, sPPeak, sPDec, sPSus, sPRel, sPEnd] = Array.from({ length: 22 }, (_, i) => i);
const shAmp = (q, t) => t < q.aatt ? Math.max(0, t) / q.aatt : q.asus + (1 - q.asus) * Math.exp(-5 * (t - q.aatt) / q.adec);
const shFilterEnv = (q, t) => { const e = t < q.fatt ? Math.max(0, t) / q.fatt : q.fsus + (1 - q.fsus) * Math.exp(-5 * (t - q.fatt) / q.fdec), r = q.end - t; return r >= q.frel ? e : e * Math.max(0, r) / q.frel; };
const shSemis = (q, t) => { const s = t < q.patt ? q.p0 + (q.p1 - q.p0) * Math.max(0, t) / q.patt : q.p2 + (q.p1 - q.p2) * Math.exp(-5 * (t - q.patt) / q.pdec), r = q.end - t; return r >= q.prel ? s : q.p3 + (s - q.p3) * Math.max(0, r) / q.prel; };
const shCut = (q, t) => q.fcut * Math.pow(2, q.fenv * shFilterEnv(q, t));
const shOff = { ftype: 0, amp: false, pitch: false };
function shapePlan(p, at, c) {
  const g = i => p[at + i], q = {}, one = c.one || 1, ms = .001 * c.sr; q.end = c.end; q.ftype = stepOf(g(sFType), 7); q.ftrack = g(sFTrack);
  q.fcut = g(sFCut) * Math.pow(2, -(2 * c.dark - 1) - g(sFVel) * (1 - c.accent)) * Math.pow(c.key, q.ftrack); q.freso = g(sFReso); q.fenv = g(sFEnv) + c.envOct;
  q.fatt = Math.max(one, g(sFAtt) * ms); q.fdec = Math.max(one, g(sFDec) * ms); q.fsus = g(sFSus); q.frel = Math.max(one, g(sFRel) * ms);
  q.amp = g(sAOn) > .5; q.aatt = Math.max(one, g(sAAtt) * ms); q.adec = Math.max(one, g(sADec) * ms); q.asus = clamp(g(sASus) + .4 * (c.depth - .5), 0, 1); q.arel = Math.max(one, g(sARel) * ms);
  q.p0 = g(sPStart); q.p1 = g(sPPeak); q.p2 = g(sPSus); q.p3 = g(sPEnd); q.patt = Math.max(one, g(sPAtt) * ms); q.pdec = Math.max(one, g(sPDec) * ms); q.prel = clamp(g(sPRel) * ms, one, Math.max(one, .9 * c.end));
  q.pitch = q.p0 !== 0 || q.p1 !== 0 || q.p2 !== 0 || q.p3 !== 0; return q;
}
class ShapeFilter {
  constructor() { this.a = new Svf(); this.b = new Svf(); this.type = 0; }
  reset() { this.a.reset(); this.b.reset(); }
  set(t, f, reso, fs) { this.type = t; f = clamp(f, 20, .42 * fs); this.a.set(f, 2 - 1.9 * reso, fs); if (t === 2 || t === 4) this.b.set(f, 1.4, fs); }
  run(x) {
    const a = this.a, b = this.b, t = this.type; if (t === 0) return x; a.run(x);
    if (t === 1) return a.lo; if (t === 2) { b.run(a.lo); return b.lo; }
    if (t === 3) return x - a.k * a.bp - a.lo; if (t === 4) { const h = x - a.k * a.bp - a.lo; b.run(h); return h - b.k * b.bp - b.lo; }
    return t === 5 ? a.k * a.bp : x - a.k * a.bp;
  }
  static phase(t, f, cut, reso, fs) {
    if (t === 0) return 0; const x = Math.tan(.5 * TAU * f / fs) / Math.tan(.5 * TAU * clamp(cut, 20, .42 * fs) / fs), k = 2 - 1.9 * reso;
    let y = -Math.atan2(k * x, 1 - x * x); if (t === 2 || t === 4) y -= Math.atan2(1.4 * x, 1 - x * x);
    if (t === 3) y += .5 * TAU; if (t === 5) y += .25 * TAU; if (t === 6 && x > 1) y += .5 * TAU;
    return y / TAU;
  }
}
const notePlan = () => ({ mGate: 3000, mRel: 300, sh: shOff,  f0: 46, midF0: 46, level: 1, envOct: 0, slot: 4800, gate: 3000, rel: 300, slot0: 4800, glideAt: -1, idxScale: 1, midScale: 1, dark: 0, startSub: true, subGate: 3000, subFadeFrom: -1, subFadeLen: 0, slideSt: 0, slideLen: 1, talkDepth: 0, talkPeriod: 1, send: 0, accent: 1, fmDark: .5, t16: 4800 });
class SubVoice {
  constructor() { this.o = new SubPartials(); this.env = new NoteEnv(); this.on = false; this.w = new Float64Array(9); }
  start(n, frac, q, p, m, sr) {
    const o = this.o; this.sh = q.sh; this.amp = q.sh.amp && p[P.bsh_asub] > .5; this.bend = q.sh.pitch && p[P.bsh_psub] > .5; this.f0 = q.f0; this.rate = sr; this.t0 = n - frac;
    o.setFreq(this.bend ? q.f0 * Math.pow(2, shSemis(q.sh, frac) / 12) : q.f0, sr); o.noteOn(0, frac);
    const h = [1, dB(p[P.sub_h2Db]), dB(p[P.sub_h3Db] - q.dark * 3), dB(p[P.sub_h4Db] - q.dark * 8)];
    let e = 0, cnt = 0; const w = this.w; w.fill(0);
    for (let i = 0; i < 9; ++i) { o.a[i] = i < 4 ? h[i] : 0; const f = (i + 1) * q.f0; if (i >= 1 && f >= 200 && f <= 420) { w[i] = Math.pow(10, -6 * Math.log2(f / 200) / 20); e += o.a[i] * o.a[i]; cnt++; } }
    const t = dB(m.translateDb - q.dark * 12), need = Math.sqrt(Math.max(0, t * t - e));
    if (cnt > 0 && need > 0) { let s = 0; for (let i = 0; i < 9; ++i) s += w[i] * w[i]; s = need / Math.sqrt(s); for (let i = 1; i < 9; ++i) o.a[i] += (i < 4 || i % 2 === 0 ? 1 : -1) * w[i] * s; }
    this.lev = dB(p[P.sub_db]); this.acc = q.level; this.drive = dB(m.densDb); this.ceil = this.lev * 1.25;
    this.makeup = Math.min(1, 1 / (1.25 * softClip(0.7, 1.3 * this.drive / 1.25) / 1.3));
    const t16 = q.slot0, pu = p[P.sub_punch], s = { attack: p[P.sub_attMs] * .001 * sr, hold: m.bassHoldT16 * (1 - pu) * t16, decay: (p[P.amp_decay] + (0.3 - p[P.amp_decay]) * pu) * t16, sustain: m.bassSustain + (0.1 - m.bassSustain) * pu, curve: p[P.amp_curve], attPow: p[P.amp_attPow], corner: 0.02 };
    if (p[P.amp_attMs] > 10) s.attack = p[P.amp_attMs] * .001 * sr;
    this.env.startBass(n, frac, s, { gate: q.subGate, release: q.rel }); this.fadeFrom = q.subFadeFrom; this.fadeLen = q.subFadeLen; this.on = true;
  }
  choke(n, len) { if (this.on) this.env.choke(n, len); }
  next(n) {
    if (!this.on) return 0;
    if (this.env.finished(n)) { this.on = false; return 0; }
    const t = n - this.t0; if (this.bend && (Math.trunc(t + .5) & 7) === 0) this.o.setFreq(Math.min(4000, this.f0 * Math.pow(2, shSemis(this.sh, t + 4) / 12)), this.rate);
    const y = this.o.next();
    let v = this.ceil * softClip(0.7, y * this.lev * this.drive * (this.amp ? shAmp(this.sh, t) : this.env.body(n)) / this.ceil) * this.makeup * this.acc * this.env.gate(n);
    if (this.fadeFrom >= 0) v *= raisedCos((n - this.fadeFrom) / this.fadeLen);
    return v;
  }
}
const AP_FC = [120, 211, 370, 650, 1140, 2000];
const white = s => { s.v = (s.v ^ (s.v << 13)) >>> 0; s.v = (s.v ^ (s.v >>> 17)) >>> 0; s.v = (s.v ^ (s.v << 5)) >>> 0; return s.v * (2 / 4294967296) - 1; };
class MidVoice {
  constructor() { this.sh = shOff; this.filt = new ShapeFilter(); this.t0 = 0; this.fm = new FmVoice(); this.fmMix = 0; this.saw = new BassSaw(); this.lad = new LadderNL(); this.cut = new CutoffEnv(); this.lp = new Biquad(); this.pickHp = new Biquad(); this.pre = new HP4(); this.post = new HP4();
    this.sideHp = new HP4(); this.dec2 = new Decim2(); this.env = new NoteEnv(); this.send = 0; this.slideSt = 0; this.slideLen = 16; this.talkDepth = 0; this.talkPeriod = 16; this.apc = new Float64Array(6); this.apz = new Float64Array(6); this.rng = { v: 1 }; this.prng = { v: 1 }; this.on = false; this.probe = null; }
  start(n, frac, q, p, m, hostSr, gainCal, preCal) {
    const sr = this.sr = hostSr, os = this.os = 2 * sr, sh = this.sh = q.sh; this.t0 = n - frac; this.filt.reset();
    this.saw.setFreq(q.midF0 * Math.pow(2, q.slideSt / 12), os); this.saw.setShape(p[P.mid_hollow], 0.5); this.saw.setRemoveH1(1); this.saw.noteOn(1 - .0022 * q.midF0, frac * 2);
    this.pmMix = p[P.mid_pm]; this.inc = q.midF0 * Math.pow(2, q.slideSt / 12) / os; this.car = p[P.mid_car]; this.mod = p[P.mid_mod]; this.pc = wrap1(frac * 2 * this.inc * this.car); this.pm = wrap1(frac * 2 * this.inc * this.mod);
    this.idx = m.pmIndex * q.idxScale / TAU; this.idxSus = p[P.mid_indexSus]; this.idxDec = Math.exp(-1 / (p[P.mid_indexMs] * .001 * os)); this.ie = 1;
    this.fb = Math.min(1, p[P.mid_feedback]) / TAU; this.m1 = this.m2 = 0;
    this.noise = dB(p[P.mid_noiseDb]) * 0.6; this.rng.v = 0x1234567;
    this.lad.reset(); this.lad.setDrive(1); this.lad.setReso(p[P.mid_reso] / 2.88);
    const kt = Math.pow(2, p[P.mid_keytrack] * Math.log2(q.midF0 / 46.25));
    const dec = p[P.mid_decMs] * .001 * os, oct = Math.max(0, p[P.mid_envOct] + q.envOct);
    this.cut.start(0, frac * 2, m.bassCutoffHz * kt, oct, dec, p[P.mid_envCurve], p[P.mid_envSus], cutoffGrid(dec, p[P.mid_envCurve], oct));
    this.lp.set(false, sh.ftype > 0 ? 14000 * Math.min(1, m.midPostLpHz / p[P.mid_lpHz]) : m.midPostLpHz, .70710678, os); this.lp.reset(); this.pre.set(q.midF0 * 1.5, os); this.pre.reset();
    this.post.set(q.midF0 * p[P.mid_hpRatio], sr); this.post.reset(); this.dec2.reset();
    this.dg = dB(p[P.mid_driveDb]) * preCal; this.gain = gainCal * dB(m.midDb) * dB(p[P.sub_db]) * .70710678 * q.level * q.midScale;
    this.glideAt = q.glideAt >= 0 ? 2 * q.glideAt : -1; this.glideLen = 2 * p[P.mid_slideMs] * .001 * sr; this.f0m = q.midF0; this.k = 0;
    this.slideSt = q.slideSt; this.slideLen = Math.max(16, q.slideLen); this.talkDepth = q.talkDepth; this.talkPeriod = Math.max(16, q.talkPeriod); this.send = q.send;
    this.pickG = dB(p[P.pick_db]) * dB(p[P.sub_db]) * q.level * q.midScale * q.midScale; this.pickD = Math.exp(-1 / (p[P.pick_ms] * .001 * sr)); this.pickHp.set(true, 1400, .7, sr); this.pickHp.reset(); this.prng.v = 0x9E3779B9;
    const t16 = q.slot0, s = { attack: m.bassAttackMs * .001 * sr, hold: m.bassHoldT16 * t16, decay: p[P.amp_decay] * t16, sustain: m.bassSustain, curve: p[P.amp_curve], attPow: p[P.amp_attPow], corner: 0.02 };
    this.env.startBass(n, frac, s, { gate: q.mGate, release: q.mRel });
    this.fmMix = p[P.bfm_mix]; if (this.fmMix > 0) this.fm.start(fmPlan(p, P.bfm_mix, { os, f0: q.midF0, t16: 2 * q.t16, end: 2 * (q.mGate + q.mRel), accent: q.accent, idx: q.idxScale, dark: q.fmDark, depth: .5, bass: true }), frac * 2 * this.inc);
    this.width = p[P.width];
    for (let i = 0; i < 6; ++i) { const t = Math.tan(TAU * .5 * AP_FC[i] / sr); this.apc[i] = (t - 1) / (t + 1); this.apz[i] = 0; }
    this.sideHp.lr = false; this.sideHp.set(200, sr); this.sideHp.reset();
    for (let i = 0; i < 20; ++i) { const a = this.gen(), b = this.gen(); this.dec2.process(a, b); }
    this.on = true;
  }
  choke(n, len) { if (this.on) this.env.choke(n, len); }
  next(n, side) {
    if (!this.on) return 0;
    if (this.env.finished(n)) { this.on = false; return 0; }
    const a = this.gen(), b = this.gen(), e = (this.sh.amp ? shAmp(this.sh, n - this.t0) : this.env.body(n)) * this.env.gate(n);
    const y = this.post.run(this.dec2.process(a, b)) * this.gain;
    let s = y; for (let i = 0; i < 6; ++i) { const v = this.apc[i] * s + this.apz[i]; this.apz[i] = s - this.apc[i] * v; s = v; }
    side.v += this.width * this.sideHp.run(s) * e;
    const pk = this.pickHp.run(white(this.prng)) * this.pickG; this.pickG *= this.pickD;
    return y * e + pk * this.env.gate(n);
  }
  gen() {
    const k = this.k, sh = this.sh;
    if ((Math.trunc(k) & 15) === 0 && ((this.glideAt >= 0 && k >= this.glideAt) || (this.slideSt !== 0 && k <= this.slideLen + 16) || sh.pitch)) {
      let e = 0; if (this.glideAt >= 0 && k >= this.glideAt) e += raisedCos((k - this.glideAt) / this.glideLen);
      if (this.slideSt !== 0) e += this.slideSt / 12 * (1 - raisedCos(k / this.slideLen));
      if (sh.pitch) e += shSemis(sh, .5 * k + 4) / 12;
      const f = Math.min(sh.pitch ? .2 * this.os : 1e9, this.f0m * Math.pow(2, e)); this.inc = f / this.os; this.saw.setFreq(f, this.os);
    }
    let lfo = 0; if (this.talkDepth > 0) lfo = .5 - .5 * sinCycle(wrap1(k / this.talkPeriod + .25));
    let x = (1 - this.pmMix) * this.saw.next();
    if (this.pmMix > 0) {
      const mo = sinCycle(wrap1(this.pm + this.fb * .5 * (this.m1 + this.m2))); this.m2 = this.m1; this.m1 = mo;
      x += this.pmMix * .7 * sinCycle(wrap1(this.pc + this.idx * (1 + .25 * this.talkDepth * lfo) * (this.idxSus + (1 - this.idxSus) * this.ie) * mo));
      this.pm = wrap1(this.pm + this.inc * this.mod); this.pc = wrap1(this.pc + this.inc * this.car); this.ie *= this.idxDec;
    }
    if (this.noise > 0) x += this.noise * white(this.rng);
    if (this.fmMix > 0) x += this.fmMix * (.7 * this.fm.next(this.inc, this.inc, 1 + .25 * this.talkDepth * lfo) - x);
    x = this.pre.run(x);
    let y;
    if (sh.ftype > 0) {
      if ((Math.trunc(k) & 15) === 0) this.filt.set(sh.ftype, shCut(sh, .5 * k) * (this.talkDepth > 0 ? Math.pow(2, this.talkDepth * lfo) : 1), sh.freso, this.os);
      y = this.filt.run(x);
    }
    else { this.lad.setCutoff(this.talkDepth > 0 ? this.cut.at(Math.trunc(k)) * Math.pow(2, this.talkDepth * lfo) : this.cut.at(Math.trunc(k)), this.os); y = this.lad.process(x); }
    if (this.probe) this.probe.v = Math.max(this.probe.v, Math.abs(y));
    y = this.lp.run(Math.tanh(this.dg * y)); this.k = k + 1;
    return y;
  }
  static calibrate(p, m, f0, open) {
    const v = new MidVoice(), q = notePlan(), srL = 48000; q.f0 = q.midF0 = f0; q.rel = 100; q.slot = q.slot0 = .1 * srL; q.gate = q.mGate = .09 * srL; q.mRel = q.rel;
    if (open) q.sh = { ftype: 1, fcut: 18000, freso: 0, ftrack: 0, fenv: 0, fatt: 1, fdec: 1, fsus: 0, frel: 1, end: 1e9, amp: false, pitch: false };
    v.start(0, 0, q, p, m, srL, 1, 1);
    const pk = { v: 1e-6 }; v.start(0, 0, q, p, m, srL, 1, 1); v.probe = pk;
    const n = Math.trunc(.07 * srL); for (let i = 0; i < n; ++i) { v.gen(); v.gen(); }
    const preCal = 1 / pk.v; v.probe = null; v.start(0, 0, q, p, m, srL, 1, preCal); v.gain = 1;
    let e = 0, s = 0; for (let i = 0; i < n; ++i) { const a = v.gen(), b = v.gen(), y = v.post.run(v.dec2.process(a, b)) * v.env.body(i); e += y * y; const z = v.env.body(i); s += z * z; }
    return { calG: Math.min(40, Math.sqrt(s / Math.max(1e-9, e))), calP: preCal };
  }
}
class Room {
  prepare(sr) { this.sr = sr; this.len = Math.trunc(0.45 * sr) + 8; this.buf = new Float32Array(this.len * 2); this.td = new Int32Array(1024); this.tg = new Float32Array(1024);
    this.hp = new HP4(); this.la = new Float64Array(3); this.lz = new Float64Array(3); this.w = 0; this.n = 0; this.key = -1; }
  reset() { this.buf.fill(0); this.w = 0; this.hp.reset(); this.lz.fill(0); }
  set(ms, hpHz, damp) {
    const sr = this.sr; this.hp.set(Math.max(180, hpHz), sr);
    for (let i = 0; i < 3; ++i) this.la[i] = 1 - Math.exp(-TAU * damp * Math.pow(.45, i * .5) / sr);
    if (Math.abs(ms - this.key) < .5) return; this.key = ms;
    const T = ms * .001, Td = sr / 2000; let n = 0, s = 0xC0FFEE11 >>> 0, e = 0;
    const u = () => { s = (s ^ (s << 13)) >>> 0; s = (s ^ (s >>> 17)) >>> 0; s = (s ^ (s << 5)) >>> 0; return s / 4294967296; };
    for (let m = 0; m < Math.trunc(T * sr / Td) && n < 1000; ++m) {
      const i = Math.floor(m * Td + u() * (Td - 1)), t = i / sr; let g = Math.pow(10, -3 * t / T);
      g *= raisedCos((T - t) / Math.min(.02, .25 * T));
      this.td[n] = Math.trunc(i + .004 * sr); this.tg[n] = u() < .5 ? -g : g; e += f32(g) * f32(g); n++;
    }
    for (let i = 0; i < n; ++i) this.tg[i] = this.tg[i] / Math.sqrt(Math.max(1e-9, e));
    this.n = n;
  }
  process(x) {
    const N = this.len, buf = this.buf, w = this.w; buf[w] = buf[w + N] = this.hp.run(x);
    const base = w + N, n = this.n, td = this.td, tg = this.tg; let y = 0;
    for (let seg = 0; seg < 3; ++seg) {
      let s = 0; for (let i = Math.trunc(n * seg / 3), e = Math.trunc(n * (seg + 1) / 3); i < e; ++i) s += buf[base - td[i]] * tg[i];
      this.lz[seg] += this.la[seg] * (s - this.lz[seg]); y += this.lz[seg];
    }
    if (++this.w === N) this.w = 0;
    return y;
  }
}
class Echo {   // dub echo for the bass mid, sides only
  prepare(sr) { this.sr = sr; this.len = Math.trunc(1.25 * sr) + 8; this.buf = new Float32Array(this.len); this.hp = new Biquad(); this.lp = new Biquad(); this.w = 0; this.d = 1; this.fb = 0; this.hpKey = -1; }
  set(delay, fb, hpHz) { this.d = clamp(Math.round(delay), 1, this.len - 1); this.fb = fb; if (hpHz !== this.hpKey) { this.hp.set(true, hpHz, .70710678, this.sr); this.lp.set(false, 2500, .70710678, this.sr); this.hpKey = hpHz; } }
  process(x) { let r = this.w - this.d; if (r < 0) r += this.len; const y = this.lp.run(this.hp.run(this.buf[r])); this.buf[this.w] = x - this.fb * y; if (++this.w === this.len) this.w = 0; return y; }
}
// Kick-fed rumble, ducked under the kick and every sub note (Engine.h Rumble)
class Rumble {
  prepare(sr) { this.sr = sr; this.len = Math.trunc(1.3 * sr) + 8; this.buf = new Float32Array(this.len * 2); this.td = new Int32Array(512); this.tg = new Float32Array(512);
    this.inF = new Biquad(); this.outF = new Biquad(); this.key = -1; this.lpKey = -1; this.dg = 1; this.norm = 1; this.n = 0;
    this.cOpen = 1 - Math.exp(-1 / (.030 * sr)); this.cShut = 1 - Math.exp(-1 / (.0015 * sr)); this.reset(); }
  reset() { this.buf.fill(0); this.w = 0; this.inF.reset(); this.outF.reset(); this.duck = 0; }
  set(ms, lpHz, driveDb) {
    const sr = this.sr;
    if (lpHz !== this.lpKey) { this.inF.set(false, 2 * lpHz, .70710678, sr); this.outF.set(false, lpHz, .70710678, sr); this.lpKey = lpHz; }
    this.dg = dB(driveDb); this.norm = 1 / Math.tanh(this.dg * .5);
    if (Math.abs(ms - this.key) < .5) return; this.key = ms;
    const T = ms * .001, Td = sr / 300; let n = 0, s = 0x5EED1234 >>> 0, e = 0;
    const u = () => { s = (s ^ (s << 13)) >>> 0; s = (s ^ (s >>> 17)) >>> 0; s = (s ^ (s << 5)) >>> 0; return s / 4294967296; };
    for (let m = 0; m < Math.trunc(T * sr / Td) && n < 512; ++m) {
      const i = Math.floor(m * Td + u() * (Td - 1)), t = i / sr; let g = Math.pow(10, -3 * t / T);
      g *= raisedCos((T - t) / Math.min(.05, .25 * T));
      this.td[n] = Math.trunc(i + .002 * sr); this.tg[n] = u() < .5 ? -g : g; e += f32(g) * f32(g); n++;
    }
    for (let i = 0; i < n; ++i) this.tg[i] = this.tg[i] / Math.sqrt(Math.max(1e-9, e));
    this.n = n;
  }
  process(x, open) {
    const N = this.len, buf = this.buf, w = this.w; buf[w] = buf[w + N] = this.inF.run(x);
    const base = w + N, n = this.n, td = this.td, tg = this.tg; let y = 0;
    for (let i = 0; i < n; ++i) y += buf[base - td[i]] * tg[i];
    if (++this.w === N) this.w = 0;
    this.duck += (open ? this.cOpen : this.cShut) * ((open ? 1 : 0) - this.duck);
    return this.outF.run(this.norm * Math.tanh(this.dg * y)) * this.duck;
  }
}
// Timing and kick-window rules shared by the engine and the generator (Engine.h swingTicksP ... genSettings)
const swingOfP = p => (2 * clamp(p[P.groove_swing], 50, 66) * .01 - 1) * 12 / TPB;
function swingTicksP(p, swing, t) {
  let o = pmod(t, 24) === 12 ? swing * 48 : 0; const m = pmod(t, 48);
  if (m === 12) o += p[P.push_p2] * .12; else if (m === 24) o += p[P.push_p3] * .12; else if (m === 36) o += p[P.push_p4] * .12;
  return o;
}
function firstAfterKickP(b, j) {
  let k = -1; for (const t of b.kick) if (t < b.note[j].tick) k = Math.max(k, t);
  if (k < 0) return false;
  for (let i = 0; i < j; ++i) if (b.note[i].tick > k) return false;
  return true;
}
function midOnlyP(p, b, j) { const h = Math.trunc(p[P.seq_handoff]); return h === 1 ? b.note[j].accent === SOFT : h === 2 ? firstAfterKickP(b, j) : false; }
function windowP(p, swing, b, nb) {
  let w = kBarTicks;
  for (const k of b.kick) {
    let first = kBarTicks;
    for (let j = 0; j < b.note.length; ++j) { const nt = b.note[j]; if (nt.tick > k && !midOnlyP(p, b, j)) { first = nt.tick + swingTicksP(p, swing, nt.tick) - k; break; } }
    if (first >= kBarTicks) { first = kBarTicks; for (let j = 0; j < nb.note.length; ++j) if (!midOnlyP(p, nb, j)) { first = kBarTicks - k + nb.note[j].tick; break; } }
    for (const k2 of b.kick) if (k2 > k) { first = Math.min(first, k2 - k); break; }
    w = Math.min(w, first);
  }
  return w;
}
const cycleSteps = p => { const c = Math.round(p[P.seq_cycle]); return c >= 1 ? c + 2 : 0; };
function genSettings(p, g, fill) {
  const s = { fill, variation: f32(p[P.groove_variation] * .01), dropouts: f32(p[P.groove_dropouts] * .01), movement: f32(p[P.groove_movement] * .01), phraseBars: Math.trunc(p[P.groove_phraseBars]), moveNotes: Math.trunc(p[P.groove_moveNotes]), moveMode: Math.trunc(p[P.groove_moveMode]),
    cycle: cycleSteps(p), handoff: Math.trunc(p[P.seq_handoff]), guard: kBarTicks, off: [0, 0, 0, 0] };
  const sw = swingOfP(p); for (let q = 0; q < 4; ++q) s.off[q] = swingTicksP(p, sw, 12 * q);
  const H = g.home; for (let i = 0; i < H.length; ++i) s.guard = Math.min(s.guard, windowP(p, sw, H[i], H[(i + 1) % H.length]));
  return s;
}
class Ramp {
  prepare(sr, ms) { this.len = Math.max(1, Math.round(sr * ms * 0.001)); this.snap(this.target || 0); }
  snap(v) { this.cur = this.target = v; this.left = 0; }
  set(v) { if (v === this.target || !isFinite(v)) return; this.target = v; this.left = this.len; this.inc = (v - this.cur) / this.len; }
  next() { if (this.left === 0) return this.target; if (--this.left === 0) this.cur = this.target; else this.cur += this.inc; return this.cur; }
}
const defaultLive = () => ({ darkness: .5, depth: .5, intoBass: 0, roll: 1, kickGain: 1, bassGain: 1, out: .5, phaseTrim: 0, morph: .3, slot: 0, barPhaseTicks: 0,
  lock: true, mono: false, kickMute: false, bassMute: false, fill: false });

function macroBase(p) {
  return { kickToneHz: p[P.kick_toneHz], clickLpHz: p[P.click_lpHz], clickDb: p[P.click_db], kickAttackDriveDb: p[P.kick_attDriveDb], bassCutoffHz: p[P.mid_cutHz], midPostLpHz: p[P.mid_lpHz],
    pmIndex: p[P.mid_index], translateDb: p[P.sub_translateDb], bassAttackMs: p[P.amp_attMs], roomDampHz: p[P.room_dampHz], bassSustain: p[P.amp_sustain], bassHoldT16: p[P.amp_hold],
    kickBodyFallDb: p[P.kick_fallDb], kickBodyHold: p[P.kick_hold], densDb: p[P.mix_densDb], midDb: p[P.mid_db], bassGate: p[P.amp_gate] };
}
// Level calibration of the bass mid from the preset's own values (Engine::finishPatch).
function finishPatch(patch) {
  const p = patch.p, m = { bassCutoffHz: p[P.mid_cutHz], midPostLpHz: p[P.mid_lpHz], pmIndex: p[P.mid_index], bassAttackMs: p[P.amp_attMs], bassSustain: p[P.amp_sustain], bassHoldT16: p[P.amp_hold], midDb: 0 };
  const f0 = 440 * Math.pow(2, (p[P.root] - 69) / 12), o = MidVoice.calibrate(p, m, f0, true); Object.assign(patch, MidVoice.calibrate(p, m, f0), { calG2: o.calG, calP2: o.calP });
  return patch;
}
// slots: [{home, turns}] text; returns a patch ready for setPatch (after finishPatch)
function makePatch(values, style, row, slots, seed = 1) {
  const p = Float32Array.from(values), g = slots.map(s => ({ home: parseBars(s.home) || [], turn: parseBars(s.turns) || [], style, row, seed }));
  return { p, g, calG: 1, calP: 1, calG2: 1, calP2: 1 };
}

const SCOPE_COLS = 384;
class Engine {
  constructor() {
    this.status = { kickMs: 0, gapMs: 0, lossDb: 0, step: -1, scale: 1, bar: 0, clips: 0 };
    this.clock = new Clock(); this.kickLane = new Lane(); this.bassLane = new Lane(); this.kick = new KickEngine();
    this.sub = [new SubVoice(), new SubVoice()]; this.mid = [new MidVoice(), new MidVoice()]; this.si = 0; this.mi = 0; this.room = new Room(); this.echo = new Echo(); this.rumble = new Rumble();
    this.gk = new Ramp(); this.gb = new Ramp(); this.go = new Ramp(); this.ev = []; this.cache = [null, null]; this.cacheBar = [null, null]; this.side = { v: 0 };
    this.patch = null; this.pending = null; this.slot = 0; this.live = defaultLive(); this.gen = { fill: false, variation: 1, dropouts: 1, movement: 1, phraseBars: 8, moveNotes: 2, moveMode: 0 }; this.lastGen = Object.assign({}, this.gen);
    this.onFrame = null; this.frame = null;
  }
  prepare(sr, maxBlock) {
    this.sr = sr; this.clock.prepare(sr); this.kickLane.prepare(sr); this.bassLane.prepare(sr); this.kick.prepare(sr); this.room.prepare(sr); this.echo.prepare(sr); this.rumble.prepare(sr); this.echoOn = false; this.echoG = 0; this.lastMidSt = 0; this.rumOn = false; this.rumG = 0; this.rumShut = -1;
    this.kb = new Float32Array(maxBlock + 1); this.bb = new Float32Array(maxBlock + 1); this.sb = new Float32Array(maxBlock + 1);
    this.now = 0; for (const v of this.sub) v.on = false; for (const v of this.mid) v.on = false; this.heldUntil = -1; this.patchDirty = true; this.fresh = true;
    this.gk.prepare(sr, 20); this.gb.prepare(sr, 20); this.go.prepare(sr, 20);
    this.bpm = 150; this.t16 = 4800; this.swing = 0; this.roomG = 0; this.pendingAge = 0; this.kickGateEnd = -1; this.kickFade = 1; this.roomOn = false; this.kickOverlap = false;
  }
  setPatch(p) { this.pending = p; this.pendingAge = 0; if (!this.patch) { this.patch = p; this.pending = null; } }
  setKnob(id, v) { if (!this.pending && this.patch) this.patch.p[id] = v; }
  param(id) { return this.patch.p[id]; }
  silenceNow() { this.silence(this.now); }
  groove() { return this.patch.g[this.slot]; }
  process(h0, lv, L, R, n, stemK, stemB) {
    const h = Object.assign({}, h0); let done = 0;
    while (done < n) {
      let m = n - done;
      if (this.pending || lv.slot !== this.slot) {
        const run = h.playing && h.hasPpq && Math.abs(h.ppq) < 1e8 && h.hasBpm && h.bpm > 1;
        const spb = run ? 60 * this.sr / h.bpm : 0, at = run ? h.ppq - lv.barPhaseTicks / 48 : 0, left = run ? (Math.ceil(at / 4 - 1e-7) * 4 - at) * spb : 0;
        if (left < 1 || !this.clock.running || this.pendingAge > 5 * spb) { if (this.pending) { this.patch = this.pending; this.pending = null; } this.slot = clamp(lv.slot, 0, 3); this.pendingAge = 0; this.patchDirty = true; }
        else { m = Math.min(m, Math.ceil(left)); this.pendingAge += m; }
      }
      this.core(h, lv, L, R, done, m, stemK, stemB);
      h.ppq += m * h.bpm / (60 * this.sr);
      done += m;
    }
  }
  core(host, lv, L, R, off, n, stemK, stemB) {
    this.live = lv; const p = this.patch.p, sr = this.sr;
    this.gen = genSettings(p, this.groove(), lv.fill);
    if (this.patchDirty) { this.cacheBar[0] = this.cacheBar[1] = null; this.patchDirty = false; }
    if (!this.lastGen.off || !sameGen(this.gen, this.lastGen)) this.cacheBar[0] = this.cacheBar[1] = null;
    this.lastGen = this.gen;
    this.clock.process(host, n);
    if (this.clock.change === 2 || this.clock.change === 3) this.silence(this.now);
    this.bpm = this.clock.bpm; this.t16 = 15 / this.bpm * sr; this.ev.length = 0;
    this.swing = swingOfP(p);
    const kb = this.kb, bb = this.bb, sb = this.sb; kb.fill(0, 0, n); bb.fill(0, 0, n); sb.fill(0, 0, n);
    const ph = lv.barPhaseTicks;
    this.kickLane.process(this.clock, 0, (t, o) => { t -= ph; const i = pmod(t, kBarTicks); return i % kBeat === 0 || hasKick(this.bar(t), i); },
      (s, f, t) => { t -= ph; const b = this.bar(t), i = pmod(t, kBarTicks); if (hasKick(b, i)) this.ev.push({ s, f, t, kick: true, mute: false }); else if (i % kBeat === 0) this.ev.push({ s, f, t, kick: true, mute: true }); });
    this.bassLane.process(this.clock, 0.5 * 12 / 48, (t, o) => { t -= ph; const on = noteAt(this.bar(t), pmod(t, kBarTicks)) !== null; o.v = this.swingTicks(t) / 48; return on; },
      (s, f, t) => this.ev.push({ s, f, t: t - ph, kick: false, mute: false }));
    this.clock.endBlock(); this.kickLane.endBlock(n); this.bassLane.endBlock(n);
    this.ev.sort((a, b) => a.s !== b.s ? a.s - b.s : (a.kick && !b.kick ? -1 : (b.kick && !a.kick ? 1 : 0)));
    this.gk.set(f32(lv.kickGain)); this.gb.set(f32(lv.bassGain)); this.go.set(f32(lv.out)); if (this.fresh) { this.gk.snap(f32(lv.kickGain)); this.gb.snap(f32(lv.bassGain)); this.go.snap(f32(lv.out)); this.fresh = false; }
    this.echoOn = p[P.echo_db] > -59;
    if (this.echoOn) { this.echo.set([.5, .75, 1][clamp(Math.trunc(p[P.echo_time]), 0, 2)] * 60 / this.bpm * sr, p[P.echo_fb], Math.max(250, 3 * 440 * Math.pow(2, (p[P.root] - 69) / 12))); this.echoG = dB(p[P.echo_db]); }
    this.rumOn = p[P.rumble_db] > -59; if (this.rumOn) { this.rumble.set(p[P.rumble_ms], p[P.rumble_lpHz], p[P.rumble_driveDb]); this.rumG = dB(p[P.rumble_db]); }
    this.roomOn = p[P.room_db] > -59; if (this.roomOn) { const m = this.targets(); this.room.set(p[P.room_ms], p[P.room_hpHz], m.roomDampHz); this.roomG = dB(p[P.room_db]); }
    let at = 0;
    for (const e of this.ev) { this.render(at, e.s); at = e.s; if (e.kick) this.fireKick(e); else this.fireBass(e); }
    this.render(at, n);
    const c = 0.966, mono = lv.mono || !R;
    for (let i = 0; i < n; ++i) {
      const m = kb[i] + bb[i], sd = mono ? 0 : sb[i], gg = this.go.next(), pk = gg * (Math.abs(m) + Math.abs(sd)); let lim = 1;
      if (pk > .95 * c) { lim = c * softClip(0.95, pk / c) / pk; this.status.clips++; }
      L[off + i] = gg * lim * (m + sd); if (R) R[off + i] = gg * lim * (m - sd);
      if (stemK) stemK[off + i] = kb[i]; if (stemB) stemB[off + i] = bb[i];
    }
    this.now += n;
    if (this.clock.numSegments > 0) { const s = this.clock.seg[this.clock.numSegments - 1], b = (s.ppq - ph / 48) * 0.25; this.status.step = (b - Math.floor(b)) * 16; this.status.bar = Math.floor(b); }
    else this.status.step = -1;
  }
  swingTicks(t) { return swingTicksP(this.patch.p, this.swing, t); }   // swing plus push, in ticks
  firstAfterKick(b, j) { return firstAfterKickP(b, j); }
  midOnly(b, j) { return midOnlyP(this.patch.p, b, j); }
  bar(t) { return this.barAt(barIndex(t)); }
  barAt(b) { const s = pmod(b, 2); if (this.cacheBar[s] !== b) { this.cache[s] = resolveBar(this.groove(), this.gen, b); this.cacheBar[s] = b; } return this.cache[s]; }
  window(b, nb) { return windowP(this.patch.p, this.swing, b, nb); }
  targets() { return applyMacros(macroBase(this.patch.p), this.live.darkness, this.live.depth); }
  silence(at) { this.kick.stopAll(); for (const v of this.sub) v.choke(at, .003 * this.sr); for (const v of this.mid) v.choke(at, .003 * this.sr); this.heldUntil = -1; this.frame = null; this.kickGateEnd = -1; this.rumShut = -1; }
  fireKick(e) {
    const p = this.patch.p, live = this.live, b = barIndex(e.t), cur = this.barAt(b), inn = pmod(e.t, kBarTicks), G = this.groove();
    let w = this.window(cur, this.barAt(b + 1)); this.barAt(b);
    for (let i = 0; i < G.home.length; ++i) w = Math.min(w, this.window(G.home[i], G.home[(i + 1) % G.home.length]));
    let own = kBarTicks; for (let j = cur.note.length - 1; j >= 0; --j) if (cur.note[j].tick > inn && !this.midOnly(cur, j)) own = cur.note[j].tick + this.swingTicks(cur.note[j].tick) - inn;
    const tickMs = 1250 / this.bpm, T16 = 12 * tickMs, W = w * tickMs, use = Math.min(W, T16 + p[P.kick_fill] * Math.max(0, W - T16)), ib = live.intoBass;
    let len = clamp(p[P.kick_len] * (1 + Math.min(0, ib) * .45) * (use - p[P.kick_gapMs]), 40, p[P.kick_capMs]);
    len = Math.min(len, W - 2);
    const overlap = ib > 0.02, ownMs = own * tickMs;
    if (overlap) len = Math.min(ownMs, W) + ib * .4 * T16;
    const m = this.targets(), k = kickDefaults();
    k.fEnd = 440 * Math.pow(2, (p[P.root] - 69) / 12);
    const r16 = p[P.tempo_bpm] / this.bpm, maxSt = 12 * Math.log2(16000 / k.fEnd);
    k.clickSt = p[P.kick_clickSt]; k.clickMs = p[P.kick_clickMs]; k.bodySt = p[P.kick_bodySt]; k.bodyMs = p[P.kick_bodyMs] * clamp(r16, .7, 1.3);
    k.bodySt = Math.min(k.bodySt, maxSt); k.clickSt = Math.min(k.clickSt, maxSt - k.bodySt); k.bodyMs = Math.min(k.bodyMs, .70 * len / Math.log(Math.max(1.5, k.bodySt / .25)));
    k.lenMs = len; k.hold = m.kickBodyHold; k.fallDb = overlap ? Math.min(8, m.kickBodyFallDb) : m.kickBodyFallDb; k.fallCurve = p[P.kick_fallCurve]; k.fadeMs = overlap ? 25 : p[P.kick_fadeMs];
    k.harmEnd = overlap ? Math.min(p[P.kick_harmEnd], ownMs / len) : p[P.kick_harmEnd]; k.harmFadeMs = p[P.kick_harmFadeMs];
    k.driveDb = p[P.kick_driveDb]; k.toneHz = m.kickToneHz; k.h2Db = p[P.kick_h2Db]; k.h5TrimDb = p[P.kick_h5TrimDb]; k.tailHold = p[P.kick_tailHold];
    k.clipDb = m.densDb; k.zapHz = 1500 * Math.pow(2, -2.6 * Math.max(0, live.darkness - .5)); k.zapTrimDb = clamp(p[P.kick_zapDb] - 18 * (live.darkness - .5), -24, 3);
    k.attackMs = p[P.kick_attackMs]; k.dipDb = p[P.kick_dipDb]; for (let i = 0; i < cur.kick.length; ++i) if (cur.kick[i] === inn && cur.ghost[i]) k.gainDb = p[P.kick_ghostDb];
    k.levelDb = m.clickDb + 20 * Math.log10(Math.max(.05, 1 - (k.attackMs - .1) / 12)); k.decayMs = p[P.click_decayMs]; k.toneClickHz = p[P.click_hz]; k.noiseMix = p[P.click_noise]; k.hpHz = p[P.click_hpHz]; k.lpHz = m.clickLpHz;
    k.fmMix = p[P.kfm_mix];
    if (k.fmMix > 0) {
      const os = 2 * this.sr; k.fm = fmPlan(p, P.kfm_mix, { os, f0: k.fEnd, t16: 2 * this.t16, end: len * .001 * os, accent: k.gainDb < 0 ? .4 : 1, idx: 1, dark: live.darkness, depth: live.depth, bass: false });
      if (overlap) { k.fm.idxEnd = Math.min(ownMs, len) * .001 * os; k.fm.idxFade = .012 * os; }
    }
    k.sh = shapePlan(p, P.ksh_ftype, { sr: 1, one: 1e-5, end: len * .001, accent: k.gainDb < 0 ? .4 : 1, dark: live.darkness, depth: live.depth, key: 1, envOct: 0 });
    const onset = Math.min(ownMs, W) * 1e-3, turn = k.sh.ftype > 0 ? ShapeFilter.phase(k.sh.ftype, k.fEnd, shCut(k.sh, Math.min(onset, len * 1e-3)), k.sh.freso, this.sr) : 0;
    let loss = 0, scale = 1; const target = live.phaseTrim / 360 - turn;
    if (live.lock) scale = lockPhase(k, W, target, overlap ? .04 : .10);
    { const N = excessCycles(k.fEnd, k.clickSt, k.clickMs * 1e-3, k.bodySt, k.bodyMs * 1e-3, -1) + envelopeCycles(k, 1, onset); let d = k.fEnd * Math.min(ownMs, W) * 1e-3 + N - target; d -= Math.floor(d + .5);
      if (overlap) loss = 20 * Math.log10(Math.max(.05, Math.abs(Math.cos(TAU * .5 * d)))); }
    if (!e.mute && !live.kickMute) {
      this.kick.trigger(k, 0); this.kickGateEnd = this.now + e.s + len * .001 * this.sr; this.kickFade = (k.sh.amp ? Math.min(k.sh.arel * 1e3, .9 * len) : Math.min(k.fadeMs, .35 * len)) * .001 * this.sr; this.kickOverlap = overlap;
      if (own < kBarTicks && (ownMs - len) * .001 * this.sr < .040 * this.sr) this.rumShut = Math.max(this.rumShut, this.now + e.s + (ownMs + 2) * .001 * this.sr);
      Object.assign(this.status, { kickMs: len, gapMs: own >= kBarTicks ? 999 : ownMs - len, lossDb: loss, scale });
    }
    if (inn % kBeat === 0) this.beginBeat();
  }
  nextEvent(t) {
    const b = barIndex(t), inn = pmod(t, kBarTicks), from = inn + this.swingTicks(inn); let best = 2 * kBarTicks;
    for (let q = 0; q < 2; ++q) {
      const x = this.barAt(b + q), o = q * kBarTicks;
      for (const nt of x.note) { const d = o + nt.tick + this.swingTicks(nt.tick) - from; if (o + nt.tick > inn) best = Math.min(best, d); }
      for (const k of x.kick) if (o + k > inn) best = Math.min(best, o + k - from);
    }
    return best;
  }
  fireBass(e) {
    const live = this.live; if (live.bassMute) return;
    const p = this.patch.p, sr = this.sr, b = this.bar(e.t), nt = noteAt(b, pmod(e.t, kBarTicks)); if (!nt) return;
    const note = Object.assign({}, nt), m = this.targets(), q = notePlan(), tk = this.t16 / 12, roll = live.roll, G = this.groove();
    const j = b.note.indexOf(nt), first = this.firstAfterKick(b, j), follow = !first && Math.abs(note.semis) <= p[P.sub_follow];
    const hz = st => { let f = 440 * Math.pow(2, (p[P.root] + st - 69) / 12); if (f < 34) f *= 2; return f; };
    q.f0 = hz(follow ? note.semis : 0);
    q.midF0 = hz(note.semis) * Math.pow(2, note.midSemis / 12); q.slot0 = this.t16;
    const st = note.semis + note.midSemis; if (note.slide) { q.slideSt = this.lastMidSt - st; q.slideLen = 2 * p[P.mid_slideMs] * .001 * sr; } this.lastMidSt = st;
    q.talkDepth = p[P.talk_depth]; q.talkPeriod = 2 * [2, 4 / 3, 1, 2 / 3, .5][clamp(Math.trunc(p[P.talk_rate]), 0, 4)] * this.t16;
    q.send = !this.echoOn ? 0 : p[P.echo_throw] < .5 ? 1 : (j === b.note.length - 1 && pmod(barIndex(e.t) + 1, 4) === 0 ? 1 : 0);
    let lev = 0, gateMul = 1;
    if (note.accent === SOFT) { lev = p[P.acc_b1Db] * roll; q.envOct = p[P.acc_b1Oct] * roll; gateMul = 1 - (1 - p[P.acc_b1Len]) * roll; }
    else if (note.accent === GHOST) { lev = p[P.acc_ghostDb]; q.envOct = -.7; gateMul = .5; }
    else if (note.lastOfBeat) q.envOct = p[P.acc_b3Oct] * roll;
    q.level = Math.pow(10, lev / 20); q.accent = note.accent === SOFT ? .6 : note.accent === GHOST ? .3 : 1; q.fmDark = this.live.darkness; q.t16 = this.t16;
    const next = this.nextEvent(e.t) * tk; q.slot = next; q.rel = p[P.amp_relMs] * .001 * sr;
    const g = fitGate(next, m.bassGate * Math.max(.3, gateMul) * note.len * tk, q.rel, .003 * sr); q.gate = g.gate; q.rel = g.release;
    q.mGate = q.gate; q.mRel = q.rel;
    if (p[P.bsh_aon] > .5) { const r = fitGate(next, m.bassGate * Math.max(.3, gateMul) * note.len * tk, Math.max(1, p[P.bsh_arel] * .001 * sr), .003 * sr, .8); q.mGate = r.gate; q.mRel = r.release; if (p[P.bsh_asub] > .5) { q.gate = r.gate; q.rel = r.release; } }
    q.dark = Math.max(0, 2 * live.darkness - 1);
    q.slot0 = Math.min(this.t16, Math.max(next, .4 * this.t16)); q.subGate = q.gate;
    if (note.glideTick >= 0) q.glideAt = (note.glideTick - note.tick) * tk;
    q.idxScale = 1 + p[P.mid_indexVar] * (2 * rnd(G.seed, 9, pmod(e.t, 4 * kBarTicks)) - 1);
    const abs = this.now + e.s;
    if (this.midOnly(b, j)) q.startSub = false;
    else if (abs < this.heldUntil) q.startSub = false;
    else if (next < .060 * sr) {
      let total = 0, t = e.t;
      for (let i = 0; i < 40; ++i) { const d = this.nextEvent(t) * tk; total += d; t += Math.round(d / tk); const bt = this.bar(t), it = pmod(t, kBarTicks); if (noteAt(bt, it) === null || hasKick(bt, it) || d >= .060 * sr) break; }
      const h = fitGate(total, total, q.rel, .003 * sr); q.subGate = h.gate; this.heldUntil = abs + Math.trunc(total - 2);
    }
    if (this.kickOverlap && this.kickGateEnd > abs) { q.subFadeFrom = this.kickGateEnd - this.kickFade; q.subFadeLen = this.kickFade; }
    const mLen = Math.trunc(Math.max(4, p[P.morph_bars])) * kBarTicks, phs = Math.sin(TAU * pmod(e.t, mLen) / mLen);
    if (p[P.motion_depth] > 0) {
      const dp = p[P.motion_depth], v = rnd(G.seed, 10, pmod(Math.floor(e.t / 12), Math.trunc(Math.max(3, p[P.motion_cycle]))));
      q.envOct += 1.5 * dp * v; q.idxScale *= 1 + .8 * dp * (v - .5); q.midScale = dB(2 * dp * (v - .5));
    }
    q.idxScale *= 1 + .5 * live.morph * phs; q.midScale *= dB(3 * live.morph * phs - 10 * (live.darkness - .5));
    q.sh = shapePlan(p, P.bsh_ftype, { sr, end: q.mGate + q.mRel, accent: q.accent, dark: live.darkness, depth: live.depth, key: q.midF0 / 46.25, envOct: q.envOct });
    if (q.startSub) { this.sub[this.si].choke(abs, .002 * sr); this.si ^= 1; this.sub[this.si].start(abs, e.f, q, p, m, sr); if (next - q.subGate - q.rel < .040 * sr) this.rumShut = Math.max(this.rumShut, abs + next + .002 * sr); }
    this.mid[this.mi].choke(abs, .002 * sr); this.mi ^= 1; this.mid[this.mi].start(abs, e.f, q, p, m, sr, q.sh.ftype > 0 ? this.patch.calG2 : this.patch.calG, q.sh.ftype > 0 ? this.patch.calP2 : this.patch.calP);
  }
  render(a, b) {
    if (b <= a) return;
    const kb = this.kb, bb = this.bb, sb = this.sb, side = this.side; this.kick.renderAdd(kb, a, b - a);
    for (let i = a; i < b; ++i) {
      const n = this.now + i; side.v = 0; const m0 = this.mid[0].next(n, side), m1 = this.mid[1].next(n, side); let md = m0 + m1;
      if (this.roomOn) md += this.roomG * this.room.process(md);
      if (this.echoOn) side.v += this.echoG * this.echo.process(m0 * this.mid[0].send + m1 * this.mid[1].send);
      const g = this.gb.next();
      bb[i] = g * .92 * softClip(0.75, (this.sub[0].next(n) + this.sub[1].next(n) + md) / .92); sb[i] = g * side.v;
      if (this.rumOn) kb[i] = kb[i] + this.rumG * this.rumble.process(kb[i], n + 1e-6 >= this.kickGateEnd && n + 1e-6 >= this.rumShut && !this.sub[0].on && !this.sub[1].on);
      kb[i] *= this.gk.next();
    }
    this.pushScope(a, b);
  }
  // Kick-locked beat scope: min/max columns of one beat
  beginBeat() {
    if (this.frame && this.frame.dirty >= SCOPE_COLS / 2 && this.onFrame) this.onFrame(this.frame);
    this.frame = { k: new Float32Array(SCOPE_COLS * 2), b: new Float32Array(SCOPE_COLS * 2), pos: 0, dirty: -1, step: SCOPE_COLS / Math.max(1, 4 * this.t16) };
  }
  pushScope(a, b) {
    const f = this.frame; if (!f || !this.onFrame) return;
    for (let i = a; i < b; ++i, ++f.pos) {
      const c = Math.trunc(f.pos * f.step); if (c >= SCOPE_COLS) { this.onFrame(f); this.frame = null; return; }
      const k = this.kb[i], v = this.bb[i];
      if (c !== f.dirty) { for (let j = f.dirty + 1; j <= c; ++j) { f.k[2 * j] = f.k[2 * j + 1] = k; f.b[2 * j] = f.b[2 * j + 1] = v; } f.dirty = c; }
      else { if (k < f.k[2 * c]) f.k[2 * c] = k; if (k > f.k[2 * c + 1]) f.k[2 * c + 1] = k; if (v < f.b[2 * c]) f.b[2 * c] = v; if (v > f.b[2 * c + 1]) f.b[2 * c + 1] = v; }
    }
  }
}
return { P, ALGO, Engine, Transport, finishPatch, makePatch, parseBars, resolveBar, genSettings, nextSeed, defaultLive, kBarTicks, shapePlan, shAmp, shSemis, shFilterEnv };
}
if (typeof module !== 'undefined') module.exports = NightrootEngine;
