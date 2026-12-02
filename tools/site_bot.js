// Injected into meaf.us/rps2 "Play the Engine" page. The b64 placeholder is replaced by gzipped+base64 wasm.
(async () => {
  if (window.__bot) window.__bot.running = false;
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  let bytes = window.__wasmBytes;
  if (!bytes) {
    const b64 = window.__b64 || '__WASM_B64__';
    const gz = Uint8Array.from(atob(b64), (c) => c.charCodeAt(0));
    bytes = await new Response(new Blob([gz]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer();
  }
  let mem = null;
  const wasi = new Proxy({
    clock_time_get: (id, prec, ptr) => { new BigUint64Array(mem.buffer, ptr, 1)[0] = BigInt(Math.round(performance.now() * 1e6)); return 0; },
    fd_write: (fd, iovs, n, nw) => { new Uint32Array(mem.buffer, nw, 1)[0] = 0; return 0; },
    random_get: (buf, len) => { const a = new Uint8Array(mem.buffer, buf, len); for (let i = 0; i < len; i++) a[i] = (Math.random() * 256) | 0; return 0; },
  }, { get: (t, k) => t[k] || (() => 0) });
  const { instance } = await WebAssembly.instantiate(bytes, { wasi_snapshot_preview1: wasi });
  const ex = instance.exports;
  mem = ex.memory;
  if (ex._initialize) ex._initialize();
  ex.rps_init(64);
  const put = (s) => { const p = ex.rps_inbuf(); const b = new TextEncoder().encode(s + '\0'); new Uint8Array(mem.buffer, p, b.length).set(b); };
  const get = (p) => { const a = new Uint8Array(mem.buffer, p, 1024); let n = 0; while (a[n]) n++; return new TextDecoder().decode(a.slice(0, n)); };
  const think = (input, ms) => { put(input); return get(ex.rps_think(ms, 0)); };

  const bot = (window.__bot = { running: true, movetime: 1200, results: [], log: [], think, games: 0, maxGames: 0, lastKey: null });
  const cell = (s) => document.querySelector(`button.cell[data-cell="${s}"]`);
  const pageText = () => document.querySelector('.analysis-board-page')?.innerText || '';
  function readFen() {
    const T = { rock: 'R', paper: 'P', scissors: 'S' };
    const rows = [];
    for (let r = 1; r <= 9; r++) {
      let row = '', e = 0;
      for (const f of 'abcdefghi') {
        const p = cell(f + r)?.querySelector('.piece');
        if (!p) { e++; continue; }
        if (e) { row += e; e = 0; }
        const [col, typ] = p.getAttribute('aria-label').split(' ');
        row += col === 'blue' ? T[typ] : T[typ].toLowerCase();
      }
      if (e) row += e;
      rows.push(row);
    }
    return rows.join('/');
  }
  function readMoves() {
    const t = pageText();
    const i = t.indexOf('\nMoves\n');
    const tail = i >= 0 ? t.slice(i) : '';
    const out = []; const re = /([A-I][1-9])\s*\S?\s*([A-I][1-9])/g; let m;
    while ((m = re.exec(tail))) out.push((m[1] + m[2]).toLowerCase());
    return out;
  }
  const myColor = () => (/Human[^\n]{0,4}Blue/.test(pageText()) ? 'b' : 'r');
  bot.readFen = readFen; bot.readMoves = readMoves; bot.pageText = pageText;

  const btn = (text) => [...document.querySelectorAll('button')].find((b) => b.innerText.trim() === text);
  async function startGame(color) {
    if (!btn('Start game')) { btn('New game')?.click(); await sleep(800); }
    btn(color)?.click(); await sleep(200);
    btn('Hard')?.click(); await sleep(200);
    btn('Start game')?.click(); await sleep(1500);
    bot.lastKey = null;
  }
  bot.maxGames = 40;
  if (btn('Start game')) await startGame('Blue');
  let idleSince = Date.now();
  while (bot.running) {
    try {
      const t = pageText();
      if (t.includes('Your move')) {
        idleSince = Date.now();
        const moves = readMoves();
        const fen = readFen() + ' ' + myColor();
        const key = fen + '|' + moves.length;
        if (key !== bot.lastKey) {
          bot.lastKey = key;
          if (moves.length < 2) ex.rps_newgame();
          await sleep(50);
          let r = think('startpos' + (moves.length ? ' moves ' + moves.join(' ') : ''), bot.movetime);
          if (!r.startsWith('bestmove')) r = think(fen, bot.movetime);
          const mv = r.split(' ')[1];
          bot.log.push([moves.length, r]);
          cell(mv.slice(0, 2)).click();
          await sleep(120);
          cell(mv.slice(2, 4)).click();
          await sleep(400);
        }
      } else if (Date.now() - idleSince > 12000) {
        const lines = t.split('\n').filter((x) => x.trim());
        const mi = lines.indexOf('Moves');
        const fenNow = readFen(), col = myColor();
        const rows = fenNow.split('/');
        const at = (sq) => { // 'a1' -> char or ''
          let f = 0; const row = rows[+sq[1] - 1]; const want = 'abcdefghi'.indexOf(sq[0]);
          for (const ch of row) { if (/\d/.test(ch)) { f += +ch; if (f > want) return ''; } else { if (f === want) return ch; f++; } }
          return '';
        };
        let winner = '?';
        if (/[RPS]/.test(at('i9'))) winner = 'b';
        else if (/[rps]/.test(at('a1'))) winner = 'r';
        else if (!/[RPS]/.test(fenNow)) winner = 'r';
        else if (!/[rps]/.test(fenNow)) winner = 'b';
        else if (/draw|stagnation|berabere/i.test(t)) winner = 'd';
        const outcome = winner === '?' ? '?' : winner === 'd' ? 'draw' : winner === col ? 'win' : 'loss';
        bot.score = bot.score || { win: 0, draw: 0, loss: 0, '?': 0 };
        bot.score[outcome]++;
        bot.results.push({ color: col, outcome, plies: readMoves().length, fen: fenNow, status: lines.slice(Math.max(0, mi - 2), mi + 4).join(' | '), log: bot.log.slice(-3) });
        console.log(`[BOT] game ${bot.games + 1}: bot=${col === 'b' ? 'blue' : 'red'} ${outcome} plies=${readMoves().length} | total +${bot.score.win} =${bot.score.draw} -${bot.score.loss} ?${bot.score['?']}`);
        let ov = document.getElementById('__botov');
        if (!ov) { ov = document.createElement('div'); ov.id = '__botov'; ov.style.cssText = 'position:fixed;top:8px;right:8px;z-index:99999;background:#111;color:#fff;font:13px monospace;padding:8px 10px;border-radius:6px;white-space:pre'; document.body.appendChild(ov); }
        ov.textContent = `Bot vs HushHush (Hard)\ngames ${bot.games + 1}  +${bot.score.win} =${bot.score.draw} -${bot.score.loss}` + (bot.score['?'] ? ` ?${bot.score['?']}` : '');
        bot.log = [];
        bot.games++;
        if (bot.maxGames && bot.games >= bot.maxGames) { bot.running = false; bot.stopped = 'done'; break; }
        await startGame(bot.games % 2 === 0 ? 'Blue' : 'Red');
        idleSince = Date.now();
      }
    } catch (e) { bot.err = String(e); bot.running = false; }
    await sleep(250);
  }
})();
