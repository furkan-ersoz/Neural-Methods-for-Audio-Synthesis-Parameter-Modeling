// Does the browser build sound like the native one? Plays the factory presets with both and prints the difference.
//   node synths/SynthV4/Web/compare.mjs synthv4.wasm path/to/SynthV4Play
import { execFileSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const [wasm, player] = process.argv.slice(2);
const RATE = 44100, SECONDS = 4;
const none = new Proxy({}, { get: () => () => 0 });
const { instance } = await WebAssembly.instantiate(readFileSync(wasm), new Proxy({}, { get: () => none }));
const x = instance.exports;
x._initialize?.();
const word = (at) => { const b = new Uint8Array(x.memory.buffer); let s = ''; while (b[at]) s += String.fromCharCode(b[at++]); return s; };
const ids = Array.from({ length: x.params() }, (_, i) => word(x.paramId(i)));

const folder = mkdtempSync(join(tmpdir(), 'ssv4-'));
const chords = (n) => [[0, 1.5, n, 100], [0.5, 1, n + 7, 80], [1, 1.2, n + 12, 110]];
const patches = Array.from({ length: x.presets() }, (_, i) => ({ name: word(x.presetName(i)), note: x.presetNote(i), values: [...new Float32Array(x.memory.buffer, x.preset(i), ids.length)] }));
for (const c of [0, 1, 2, 3, 4]) for (const seed of [1, 2, 3, 4]) {
  const at = x.draw(c, seed);
  if (at) patches.push({ name: `character ${c}, seed ${seed}`, note: 57, values: [...new Float32Array(x.memory.buffer, at, ids.length)] });
}
writeFileSync(join(folder, 'jobs'), patches.map((p, i) => `wav ${join(folder, `${i}.wav`)} ${SECONDS}\npatch ${ids.map((id, k) => `${id}=${p.values[k]}`).join(' ')}\nnotes ${chords(p.note).map((n) => n.join(':')).join(' ')}\n`).join(''));
execFileSync(player, ['play', join(folder, 'jobs')]);

const db = (e) => 10 * Math.log10(e + 1e-30);
const all = [], times = [];
for (const [i, p] of patches.entries()) {
  const file = readFileSync(join(folder, `${i}.wav`));
  const native = new Float32Array(file.buffer.slice(file.byteOffset + 44, file.byteOffset + file.length));
  x.start(RATE);
  p.values.forEach((v, k) => x.set(k, v));
  const events = chords(p.note).flatMap(([at, len, note, vel]) => [[Math.round(at * RATE), 0x90, note, vel], [Math.round((at + len) * RATE), 0x80, note, 0]]).sort((a, b) => a[0] - b[0]);
  const skip = x.latency(), total = SECONDS * RATE + skip, mine = new Float32Array(2 * total);
  const begun = performance.now();
  for (let at = 0, e = 0; at < total;) {
    while (e < events.length && events[e][0] <= at) x.midi(...events[e++].slice(1));
    const n = Math.min(128 - (at % 128), total - at, e < events.length ? events[e][0] - at : 128);
    const from = x.render(n) / 4, heap = new Float32Array(x.memory.buffer);
    for (let k = 0; k < n; k++) { mine[2 * (at + k)] = heap[from + k]; mine[2 * (at + k) + 1] = heap[from + 128 + k]; }
    at += n;
  }
  times.push((performance.now() - begun) / 1000 / SECONDS);
  let error = 0, power = 0, peak = 0;
  for (let k = 0; k < native.length; k++) { const d = mine[2 * skip + k] - native[k]; error += d * d; power += native[k] ** 2; peak = Math.max(peak, Math.abs(d)); }
  all.push({ name: p.name, difference: db(error) - db(power), peak });
}
rmSync(folder, { recursive: true });
all.sort((a, b) => b.difference - a.difference);
for (const a of all.slice(0, 8)) console.log(`${a.name.padEnd(26)} difference ${a.difference.toFixed(1)} dB of the sound, largest sample error ${a.peak.toExponential(1)}`);
console.log(`${all.length} patches: worst ${all[0].difference.toFixed(1)} dB, median ${all[all.length >> 1].difference.toFixed(1)} dB; computing took ${(100 * times.reduce((a, b) => a + b) / times.length).toFixed(1)} % of real time on average, at most ${(100 * Math.max(...times)).toFixed(1)} %`);
