// Renders one hit per voice/case through Audiogrid's own WebAssembly build (rackhost.wasm), i.e. what Audiogrid plays,
// for the null test. Each voice is its Rack module in a graph: audio-in (left = trigger, right = velocity) -> module ->
// audio-out, so the voltages are scaled exactly as in Audiogrid.
//   node tools/wasmref.mjs <audiogrid repo> <cases.json> <out dir>
// cases.json: [{key, kind, vel (or null), params: [...]}]; writes <out dir>/<key>.wasm (raw float32, 3 s at 48 kHz plus 256 samples).
import { readFileSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
const [repo, casesPath, outDir] = process.argv.slice(2)
const src = readFileSync(join(repo, 'client/public/worklets/mastering-processor.js'), 'utf8')
const synthImports = new Function(src.slice(src.indexOf('function synthImports'), src.indexOf('function synthWasm')) + '; return synthImports')()
const mod = new WebAssembly.Module(readFileSync(join(repo, 'client/public/worklets/rackhost/rackhost.wasm')))
let x
x = new WebAssembly.Instance(mod, synthImports(mod, () => x.memory)).exports
x._initialize?.()
// The hit comes at sample HIT, not 0: Rack's trigger ignores an input that is already high on its first sample.
// The null test finds the offset (HIT plus the graph's cable delay) itself.
const SR = 48000, B = 128, HIT = 64, N = 3 * SR + 2 * B, VOLTS = 5
const str = (p) => { const b = new Uint8Array(x.memory.buffer); let n = 0; while (b[p + n]) n++; return new TextDecoder().decode(b.subarray(p, p + n)) }
const kinds = Array.from({ length: x.rackhost_kind_count() }, (_, i) => str(x.rackhost_kind_name(i)))
for (const c of JSON.parse(readFileSync(casesPath, 'utf8'))) {
  const k = kinds.indexOf(c.kind)
  if (k < 0) { console.log(`missing kind ${c.kind}`); continue }
  const h = x.rackhost_new(SR)
  const ain = x.rackhost_add(h, 0), m = x.rackhost_add(h, k), aout = x.rackhost_add(h, 1)
  c.params.forEach((v, i) => x.rackhost_param_set(h, m, i, v))
  x.rackhost_connect(h, ain, 0, m, 0)
  if (c.vel !== null) x.rackhost_connect(h, ain, 1, m, 1)
  x.rackhost_connect(h, m, 0, aout, 0)
  const out = new Float32Array(N)
  for (let s = 0; s < N; s += B) {
    const inp = new Float32Array(x.memory.buffer, x.rackhost_in(h), 2 * B)
    for (let i = 0; i < B; i++) { inp[i] = s + i >= HIT && s + i < HIT + 4 ? 10 / VOLTS : 0; inp[B + i] = c.vel === null ? 0 : (10 * c.vel) / VOLTS }
    x.rackhost_process(h, 0, B)
    out.set(new Float32Array(x.memory.buffer, x.rackhost_out(h), B).subarray(0, Math.min(B, N - s)), s)
  }
  writeFileSync(join(outDir, c.key + '.wasm'), Buffer.from(out.buffer))
  x.rackhost_remove?.(h, m)
}
console.log('wasm done')
