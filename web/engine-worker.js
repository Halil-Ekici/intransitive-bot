(function (root) {
  'use strict';

  const MAX_INBUF_BYTES = 16380; // wasm_api.cpp static char g_in[16384]

  function parseEngineOutput(raw) {
    const text = String(raw || '').trim();
    if (!text) {
      return { error: 'Boş motor yanıtı', raw: text };
    }
    if (text.startsWith('error')) {
      return { error: text, raw: text };
    }

    const tokens = text.split(/\s+/);
    let bestmove = null;
    let scoreType = null;
    let scoreValue = null;
    let scoreText = '';
    let depth = null;
    let nodes = null;
    let pv = [];
    let hasFullPv = false;

    for (let i = 0; i < tokens.length; i++) {
      const tok = tokens[i];
      if (tok === 'bestmove' && i + 1 < tokens.length) {
        bestmove = tokens[++i];
      } else if (tok === 'score' && i + 2 < tokens.length) {
        const kind = tokens[++i];
        const valStr = tokens[++i];
        const num = parseInt(valStr, 10);
        if (kind === 'cp' && !Number.isNaN(num)) {
          scoreType = 'cp';
          scoreValue = num;
          scoreText = (num > 0 ? '+' : '') + num + ' cp';
        } else if (kind === 'mate' && !Number.isNaN(num)) {
          scoreType = 'mate';
          scoreValue = num;
          scoreText = 'mate ' + num;
        } else {
          scoreText = kind + ' ' + valStr;
        }
      } else if (tok === 'depth' && i + 1 < tokens.length) {
        const d = parseInt(tokens[++i], 10);
        if (!Number.isNaN(d)) depth = d;
      } else if (tok === 'nodes' && i + 1 < tokens.length) {
        const n = parseInt(tokens[++i], 10);
        if (!Number.isNaN(n)) nodes = n;
      } else if (tok === 'pv') {
        hasFullPv = true;
        pv = tokens.slice(i + 1);
        break;
      }
    }

    if (!hasFullPv && bestmove && bestmove !== '0000') {
      pv = [bestmove];
    }

    return {
      raw: text,
      bestmove,
      scoreType,
      scoreValue,
      scoreText,
      depth,
      nodes,
      pv,
      hasFullPv,
    };
  }

  function makeWasiImports(getMem) {
    const impl = {
      clock_time_get: (_id, _prec, ptr) => {
        const mem = getMem();
        const nowNs = BigInt(Math.round(performance.now() * 1e6));
        new BigUint64Array(mem.buffer, ptr, 1)[0] = nowNs;
        return 0;
      },
      fd_write: (_fd, iovs, n, nwritten) => {
        const mem = getMem();
        const dv = new DataView(mem.buffer);
        let total = 0;
        for (let i = 0; i < n; i++) {
          total += dv.getUint32(iovs + i * 8 + 4, true);
        }
        dv.setUint32(nwritten, total, true);
        return 0;
      },
      random_get: (buf, len) => {
        const mem = getMem();
        const view = new Uint8Array(mem.buffer, buf, len);
        if (typeof crypto !== 'undefined' && typeof crypto.getRandomValues === 'function') {
          crypto.getRandomValues(view);
        } else {
          for (let i = 0; i < len; i++) {
            view[i] = (Math.random() * 256) | 0;
          }
        }
        return 0;
      },
      proc_exit: (code) => {
        throw new Error('WASM proc_exit(' + code + ')');
      },
    };

    return new Proxy(impl, {
      get(target, prop) {
        return prop in target ? target[prop] : () => 0;
      },
    });
  }

  async function createEngineFromBytes(wasmBytes, hashMb = 32) {
    let mem = null;
    const wasi = makeWasiImports(() => mem);
    const { instance } = await WebAssembly.instantiate(wasmBytes, {
      wasi_snapshot_preview1: wasi,
    });
    const ex = instance.exports;
    mem = ex.memory;

    if (typeof ex._initialize === 'function') {
      ex._initialize();
    }
    ex.rps_init(hashMb > 0 ? hashMb : 32);

    const encoder = new TextEncoder();
    const decoder = new TextDecoder();

    function putString(str) {
      const ptr = ex.rps_inbuf();
      const encoded = encoder.encode(str + '\0');
      if (encoded.length > MAX_INBUF_BYTES) {
        throw new Error('Engine input command exceeds buffer limit');
      }
      new Uint8Array(mem.buffer, ptr, encoded.length).set(encoded);
    }

    function getString(ptr) {
      const buf = new Uint8Array(mem.buffer, ptr, 4096);
      let len = 0;
      while (len < buf.length && buf[len] !== 0) len++;
      return decoder.decode(buf.subarray(0, len));
    }

    return {
      newGame() {
        ex.rps_newgame();
      },
      think(command, movetimeMs, depth = 0) {
        putString(command);
        const t0 = performance.now();
        const outPtr = ex.rps_think(movetimeMs | 0, depth | 0);
        const elapsedMs = performance.now() - t0;
        const raw = getString(outPtr);
        const parsed = parseEngineOutput(raw);
        return { ...parsed, elapsedMs };
      },
    };
  }

  // Export for Node headless testing
  if (typeof module !== 'undefined' && module.exports) {
    module.exports = {
      createEngineFromBytes,
      parseEngineOutput,
    };
    return;
  }

  // Web Worker runtime
  if (typeof self !== 'undefined' && typeof self.postMessage === 'function') {
    let engine = null;

    self.onmessage = async function (ev) {
      const msg = ev.data;
      if (!msg || typeof msg !== 'object') return;

      if (msg.type === 'init') {
        try {
          const resp = await fetch('rps.wasm');
          if (!resp.ok) {
            throw new Error('rps.wasm indirilemedi (HTTP ' + resp.status + ')');
          }
          const bytes = await resp.arrayBuffer();
          engine = await createEngineFromBytes(bytes, msg.hashMb || 32);
          self.postMessage({ type: 'ready' });
        } catch (err) {
          self.postMessage({
            type: 'error',
            message: err && err.message ? err.message : String(err),
          });
        }
        return;
      }

      if (!engine) {
        self.postMessage({
          type: 'error',
          id: msg.id,
          purpose: msg.purpose,
          message: 'Motor henüz hazır değil.',
        });
        return;
      }

      if (msg.type === 'newgame') {
        try {
          engine.newGame();
          self.postMessage({ type: 'newgame_ok' });
        } catch (err) {
          self.postMessage({
            type: 'error',
            message: err && err.message ? err.message : String(err),
          });
        }
        return;
      }

      if (msg.type === 'think') {
        try {
          const res = engine.think(msg.command, msg.movetimeMs || 1000, msg.depth || 0);
          if (res.error) {
            self.postMessage({
              type: 'error',
              id: msg.id,
              purpose: msg.purpose,
              message: res.error,
            });
          } else {
            self.postMessage({
              type: 'result',
              id: msg.id,
              purpose: msg.purpose,
              command: msg.command,
              ...res,
            });
          }
        } catch (err) {
          self.postMessage({
            type: 'error',
            id: msg.id,
            purpose: msg.purpose,
            message: err && err.message ? err.message : String(err),
          });
        }
      }
    };
  }
})(typeof globalThis !== 'undefined' ? globalThis : this);
