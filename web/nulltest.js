// Renders presets with the JS engine and compares them with the C++ plugin's renders.
const fs = require('fs'), D = JSON.parse(fs.readFileSync(__dirname + '/data.json')), NR = require('./engine.js')(D);
function readWav(f) { const b = fs.readFileSync(f), n = (b.length - 44) / 8, L = new Float32Array(n); for (let i = 0; i < n; ++i) L[i] = b.readFloatLE(44 + 8 * i); return L; }
const which = process.argv[2] || 'all', dark = +(process.argv[3] ?? .5), depth = +(process.argv[4] ?? .5), into = +(process.argv[5] ?? 0);
const ref_ = process.argv[6] || 'ref', over = (process.argv[7] || '').split(',').filter(Boolean).map(x => x.split('='));   // node nulltest.js <preset|all> <dark> <depth> <into> <folder> <key=value,...>
for (const d of D.presets) for (const [k, v] of over) d.v[D.keys.indexOf(k)] = +v;
let worst = -999;
for (const d of D.presets) {
  if (which !== 'all' && which !== d.name) continue;
  const sr = 48000, block = 256, e = new NR.Engine(); e.prepare(sr, block);
  const patch = NR.finishPatch(NR.makePatch(d.v, d.style, d.row, [{ home: d.home, turns: d.turns }, { home: '', turns: '' }, { home: '', turns: '' }, { home: '', turns: '' }]));
  e.setPatch(patch);
  const lv = NR.defaultLive(); lv.darkness = Math.fround(dark); lv.depth = Math.fround(depth); lv.intoBass = Math.fround(into); lv.out = 1;   // the plugin holds these as 32-bit floats
  const bpm = d.v[NR.P.tempo_bpm], n = Math.trunc(8 * 240 / bpm * sr), L = new Float32Array(n), R = new Float32Array(n);
  const t0 = Date.now();
  for (let a = 0; a < n; a += block) { const m = Math.min(block, n - a); e.process({ playing: true, hasPpq: true, hasBpm: true, bpm, ppq: a * bpm / (60 * sr) }, lv, L, R, m); if (a + m < n) { /* write offsets */ } }
  // process writes from index 0 of the arrays it is given, so render again with subarrays
  const e2 = new NR.Engine(); e2.prepare(sr, block); e2.setPatch(NR.finishPatch(NR.makePatch(d.v, d.style, d.row, [{ home: d.home, turns: d.turns }, { home: '', turns: '' }, { home: '', turns: '' }, { home: '', turns: '' }])));
  for (let a = 0; a < n; a += block) { const m = Math.min(block, n - a); e2.process({ playing: true, hasPpq: true, hasBpm: true, bpm, ppq: a * bpm / (60 * sr) }, lv, L.subarray(a), R.subarray(a), m); }
  const ms = (Date.now() - t0) / 2, cpu = ms / (n / sr * 1000) * 100;
  const ref = readWav(`${ref_}/${d.name.replace(/ /g, '_')}.wav`); let diff = 0, pk = 0, at = -1;
  for (let i = 0; i < Math.min(n, ref.length); ++i) { const x = Math.abs(L[i] - ref[i]); if (x > diff) { diff = x; at = i; } pk = Math.max(pk, Math.abs(ref[i])); }
  const r = 20 * Math.log10(Math.max(diff, 1e-12) / pk); worst = Math.max(worst, r);
  console.log(`${d.name.padEnd(16)} max difference ${r.toFixed(1)} dB re peak (at ${(at / sr).toFixed(3)} s)  JS cost ${cpu.toFixed(1)}% of real time`);
}
console.log('worst', worst.toFixed(1), 'dB');
