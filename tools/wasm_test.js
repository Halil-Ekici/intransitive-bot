// Node test of the wasm engine: node tools/wasm_test.js build/rps.wasm
const fs = require('fs');
const bytes = fs.readFileSync(process.argv[2] || 'build/rps.wasm');
let mem = null;
const wasi = new Proxy({
  clock_time_get: (id, prec, ptr) => {
    new BigUint64Array(mem.buffer, ptr, 1)[0] = BigInt(Math.round(performance.now() * 1e6));
    return 0;
  },
  fd_write: (fd, iovs, n, nwritten) => { new Uint32Array(mem.buffer, nwritten, 1)[0] = 0; return 0; },
  random_get: (buf, len) => { const a = new Uint8Array(mem.buffer, buf, len); for (let i = 0; i < len; i++) a[i] = (Math.random() * 256) | 0; return 0; },
  proc_exit: (c) => { throw new Error('exit ' + c); },
}, { get: (t, k) => t[k] || (() => 0) });
(async () => {
  const { instance } = await WebAssembly.instantiate(bytes, { wasi_snapshot_preview1: wasi });
  const ex = instance.exports;
  mem = ex.memory;
  if (ex._initialize) ex._initialize();
  ex.rps_init(32);
  const put = (s) => { const p = ex.rps_inbuf(); const b = new TextEncoder().encode(s + '\0'); new Uint8Array(mem.buffer, p, b.length).set(b); };
  const get = (p) => { const a = new Uint8Array(mem.buffer, p, 1024); let n = 0; while (a[n]) n++; return new TextDecoder().decode(a.slice(0, n)); };
  for (const [pos, ms] of [['startpos', 1000], ['startpos moves c3b2 f6e6', 1000], ['9/9/3R5/2P1S4/3s1p3/4r1P2/9/6R2/9 b 10', 300]]) {
    put(pos);
    const t0 = performance.now();
    const r = get(ex.rps_think(ms, 0));
    console.log(pos, '->', r, `${Math.round(performance.now() - t0)}ms`);
  }
})();
