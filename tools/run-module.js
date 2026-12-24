// run-module.js MODULE.wasm [capabilities.json] < requests.jsonl : runs a voice module the way the host does
// (no imports, _initialize, fv_init, then fv_understand per line) and prints each response; "info"/"selftest"
// as the first argument after the module print those documents instead (selftest [capabilities.json]: the cases as that
// ForeverTAS gets them, after fv_init).
const fs = require('fs');
const [,, file, arg, host] = process.argv;
const { instance } = { instance: new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(file)), {}) };
const e = instance.exports;
const dec = new TextDecoder(), enc = new TextEncoder();
const read = (h) => { const p = Number(BigInt.asUintN(64, h) >> 32n), n = Number(BigInt.asUintN(64, h) & 0xffffffffn);
  if (!p || !n) throw new Error('empty result'); const s = dec.decode(new Uint8Array(e.memory.buffer, p, n)); e.fv_free(p, n); return s; };
const call = (f, text) => { const b = enc.encode(text); const p = e.fv_alloc(b.length); new Uint8Array(e.memory.buffer, p, b.length).set(b); const h = f(p, b.length); e.fv_free(p, b.length); return read(h); };
if (e._initialize) e._initialize();
if (arg === 'info' || arg === 'selftest') {
  if (host) call(e.fv_init, fs.readFileSync(host, 'utf8'));
  process.stdout.write(read(arg === 'info' ? e.fv_info() : e.fv_selftest()) + '\n');  // no process.exit: let stdout drain
} else {
console.log(call(e.fv_init, arg ? fs.readFileSync(arg, 'utf8') : '{"schema":"forevertas.capabilities/1","interface":1,"capabilities":[]}'));
for (const line of fs.readFileSync(0, 'utf8').split('\n')) if (line.trim()) console.log(call(e.fv_understand, line));
}
