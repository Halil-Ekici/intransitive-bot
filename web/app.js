(function (root) {
  'use strict';

  // =========================================================================
  // 1. INTRANSITIVE RULES ENGINE (exact mirror of RULES.md & rules.py)
  // =========================================================================
  const START_FEN = '9/3RP4/2RPS4/1RPS5/1PS3sp1/5spr1/4spr2/4pr3/9 b 0';
  const BLUE = 0;
  const RED = 1;
  const ROCK = 0;
  const PAPER = 1;
  const SCISSORS = 2;

  const BASE = [0, 80]; // BLUE -> a1 (0), RED -> i9 (80)
  const TYPES = 'RPS';
  const PREY = [2, 0, 1]; // R(0) > S(2), P(1) > R(0), S(2) > P(1)
  const PRED = [1, 2, 0]; // R(0) < P(1), P(1) < S(2), S(2) < R(0)
  const FILES = 'abcdefghi';

  // Precomputed king-move neighbors in exact (dr: -1..1, df: -1..1) order
  const NEI = new Array(81);
  for (let s = 0; s < 81; s++) {
    const f = s % 9;
    const r = (s - f) / 9;
    const list = [];
    for (let dr = -1; dr <= 1; dr++) {
      for (let df = -1; df <= 1; df++) {
        if (dr === 0 && df === 0) continue;
        const nf = f + df;
        const nr = r + dr;
        if (nf >= 0 && nf < 9 && nr >= 0 && nr < 9) {
          list.push(nr * 9 + nf);
        }
      }
    }
    NEI[s] = list;
  }

  function sqName(s) {
    if (s < 0 || s > 80) throw new RangeError('Invalid square index: ' + s);
    const f = s % 9;
    const r = (s - f) / 9;
    return FILES[f] + String(r + 1);
  }

  function parseSq(text) {
    if (typeof text !== 'string' || text.length !== 2) return -1;
    const f = FILES.indexOf(text[0]);
    const rChar = text.charCodeAt(1) - 49; // '1' -> 0 .. '9' -> 8
    if (f < 0 || rChar < 0 || rChar > 8) return -1;
    return rChar * 9 + f;
  }

  function enemyBase(color) {
    return BASE[color ^ 1];
  }

  class Position {
    constructor(fen = START_FEN) {
      this.board = new Array(81).fill(null); // null or { color, type }
      this.stm = BLUE;
      this.rule = 0;
      this.setFen(fen);
    }

    setFen(fen) {
      if (typeof fen !== 'string') {
        throw new Error('Konum metni geçerli bir yazı olmalıdır.');
      }
      const trimmed = fen.trim();
      if (!trimmed) {
        throw new Error('Konum metni boş olamaz.');
      }
      const parts = trimmed.split(/\s+/);
      if (parts.length < 2 || parts.length > 3) {
        throw new Error('Konum biçimi hatalı: tahta, sıra ("b"/"r") ve isteğe bağlı sayaç gerekir.');
      }

      const rows = parts[0].split('/');
      if (rows.length !== 9) {
        throw new Error('Tahta tanımında tam olarak 9 satır ("/" ile ayrılmış) olmalıdır.');
      }

      const nextBoard = new Array(81).fill(null);
      for (let r = 0; r < 9; r++) {
        const row = rows[r];
        let f = 0;
        for (let i = 0; i < row.length; i++) {
          const ch = row[i];
          if (ch >= '1' && ch <= '9') {
            f += ch.charCodeAt(0) - 48;
            if (f > 9) {
              throw new Error(`${r + 1}. satırda 9 kareden fazla veri var.`);
            }
          } else {
            const upper = ch.toUpperCase();
            const type = TYPES.indexOf(upper);
            if (type < 0) {
              throw new Error(`Geçersiz karakter "${ch}" (${r + 1}. satır).`);
            }
            if (f >= 9) {
              throw new Error(`${r + 1}. satırda 9 kareden fazla kare var.`);
            }
            const color = ch === upper ? BLUE : RED;
            nextBoard[r * 9 + f] = { color, type };
            f++;
          }
        }
        if (f !== 9) {
          throw new Error(`${r + 1}. satırda ${f} kare var (9 olmalı).`);
        }
      }

      if (parts[1] !== 'b' && parts[1] !== 'r') {
        throw new Error('Hamle sırası "b" (mavi) veya "r" (kırmızı) olmalıdır.');
      }
      const nextStm = parts[1] === 'b' ? BLUE : RED;

      let nextRule = 0;
      if (parts.length === 3) {
        if (!/^\d+$/.test(parts[2])) {
          throw new Error('Yemesiz yarım hamle sayacı negatif olmayan bir tam sayı olmalıdır.');
        }
        nextRule = parseInt(parts[2], 10);
      }

      this.board = nextBoard;
      this.stm = nextStm;
      this.rule = nextRule;
      return this;
    }

    clone() {
      const copy = Object.create(Position.prototype);
      copy.board = this.board.map((cell) => (cell ? { color: cell.color, type: cell.type } : null));
      copy.stm = this.stm;
      copy.rule = this.rule;
      return copy;
    }

    fen() {
      const rows = [];
      for (let r = 0; r < 9; r++) {
        let row = '';
        let empty = 0;
        for (let f = 0; f < 9; f++) {
          const v = this.board[r * 9 + f];
          if (!v) {
            empty++;
            continue;
          }
          if (empty > 0) {
            row += String(empty);
            empty = 0;
          }
          const ch = TYPES[v.type];
          row += v.color === BLUE ? ch : ch.toLowerCase();
        }
        if (empty > 0) row += String(empty);
        rows.push(row);
      }
      return rows.join('/') + (this.stm === BLUE ? ' b ' : ' r ') + String(this.rule);
    }

    hasPieces(color) {
      for (let s = 0; s < 81; s++) {
        const v = this.board[s];
        if (v && v.color === color) return true;
      }
      return false;
    }

    countByType(color) {
      const counts = [0, 0, 0];
      for (let s = 0; s < 81; s++) {
        const v = this.board[s];
        if (v && v.color === color) counts[v.type]++;
      }
      return counts;
    }

    movesFrom(s) {
      const v = this.board[s];
      if (!v || v.color !== this.stm) return [];
      const out = [];
      const neighbors = NEI[s];
      for (let i = 0; i < neighbors.length; i++) {
        const d = neighbors[i];
        const w = this.board[d];
        if (!w) {
          out.push({ from: s, to: d, uci: sqName(s) + sqName(d), capture: false });
        } else if (w.color !== this.stm && PREY[v.type] === w.type) {
          out.push({ from: s, to: d, uci: sqName(s) + sqName(d), capture: true });
        }
      }
      return out;
    }

    moves() {
      const out = [];
      const us = this.stm;
      for (let s = 0; s < 81; s++) {
        const v = this.board[s];
        if (!v || v.color !== us) continue;
        const fromName = sqName(s);
        const neighbors = NEI[s];
        for (let i = 0; i < neighbors.length; i++) {
          const d = neighbors[i];
          const w = this.board[d];
          if (!w || (w.color !== us && PREY[v.type] === w.type)) {
            out.push(fromName + sqName(d));
          }
        }
      }
      return out;
    }

    hasLegalMove() {
      const us = this.stm;
      for (let s = 0; s < 81; s++) {
        const v = this.board[s];
        if (!v || v.color !== us) continue;
        const neighbors = NEI[s];
        for (let i = 0; i < neighbors.length; i++) {
          const w = this.board[neighbors[i]];
          if (!w || (w.color !== us && PREY[v.type] === w.type)) {
            return true;
          }
        }
      }
      return false;
    }

    isLegalMove(mv) {
      if (typeof mv !== 'string' || mv.length !== 4) return false;
      const a = parseSq(mv.slice(0, 2));
      const b = parseSq(mv.slice(2, 4));
      if (a < 0 || b < 0) return false;
      const v = this.board[a];
      if (!v || v.color !== this.stm) return false;
      if (NEI[a].indexOf(b) < 0) return false;
      const w = this.board[b];
      return !w || (w.color !== this.stm && PREY[v.type] === w.type);
    }

    /**
     * Apply move string (e.g. "e3f4").
     * Checks terminal conditions in EXACT RULES.md order:
     *   1. base
     *   2. no_pieces
     *   3. no_legal_moves
     *   4. update rule counter -> stagnation (>= 200)
     * Returns { result: null|'blue'|'red'|'draw', reason: null|string, captured: boolean }
     */
    play(mv) {
      if (!this.isLegalMove(mv)) {
        throw new Error('Illegal move ' + mv + ' in ' + this.fen());
      }
      const a = parseSq(mv.slice(0, 2));
      const b = parseSq(mv.slice(2, 4));
      const piece = this.board[a];
      const captured = this.board[b] !== null;

      this.board[b] = piece;
      this.board[a] = null;

      const mover = this.stm;
      this.stm ^= 1;
      const moverName = mover === BLUE ? 'blue' : 'red';

      // 1. Opponent's base reached
      if (b === BASE[mover ^ 1]) {
        return { result: moverName, reason: 'base', captured };
      }
      // 2. Opponent has no pieces left
      if (!this.hasPieces(this.stm)) {
        return { result: moverName, reason: 'no_pieces', captured };
      }
      // 3. Opponent has no legal moves
      if (!this.hasLegalMove()) {
        return { result: moverName, reason: 'no_legal_moves', captured };
      }
      // 4. Update stagnation counter and check 200-ply draw
      this.rule = captured ? 0 : this.rule + 1;
      if (this.rule >= 200) {
        return { result: 'draw', reason: 'stagnation', captured };
      }
      return { result: null, reason: null, captured };
    }

    /**
     * Check whether a statically loaded/imported position is already terminal.
     */
    checkStaticTerminal() {
      const onRedBase = this.board[BASE[RED]];
      if (onRedBase && onRedBase.color === BLUE) {
        return { result: 'blue', reason: 'base' };
      }
      const onBlueBase = this.board[BASE[BLUE]];
      if (onBlueBase && onBlueBase.color === RED) {
        return { result: 'red', reason: 'base' };
      }
      const blueHas = this.hasPieces(BLUE);
      const redHas = this.hasPieces(RED);
      if (!blueHas && !redHas) {
        return { result: 'draw', reason: 'no_pieces' };
      }
      if (!redHas) {
        return { result: 'blue', reason: 'no_pieces' };
      }
      if (!blueHas) {
        return { result: 'red', reason: 'no_pieces' };
      }
      if (!this.hasLegalMove()) {
        return { result: this.stm === BLUE ? 'red' : 'blue', reason: 'no_legal_moves' };
      }
      if (this.rule >= 200) {
        return { result: 'draw', reason: 'stagnation' };
      }
      return null;
    }
  }

  function buildEngineCommand(startedFromStartpos, baseFen, moveList, currentFen) {
    const prefix = startedFromStartpos ? 'startpos' : baseFen;
    const cmd = moveList.length > 0 ? prefix + ' moves ' + moveList.join(' ') : prefix;
    // Guard against wasm_api.cpp static char g_in[16384] overflow in ultra-long games
    if (cmd.length >= 16000 && currentFen) {
      return currentFen;
    }
    return cmd;
  }

  // Export pure rules API for Node validation & headless tests
  const RulesAPI = {
    START_FEN,
    BLUE,
    RED,
    ROCK,
    PAPER,
    SCISSORS,
    BASE,
    TYPES,
    PREY,
    PRED,
    NEI,
    sqName,
    parseSq,
    enemyBase,
    Position,
    buildEngineCommand,
  };

  if (typeof module !== 'undefined' && module.exports) {
    module.exports = RulesAPI;
  }
  if (typeof root !== 'undefined') {
    root.IntransitiveRules = RulesAPI;
  }

  // Stop here when loaded outside a browser DOM (e.g. Node.js tests)
  if (typeof document === 'undefined' || typeof window === 'undefined') {
    return;
  }

  // =========================================================================
  // 2. INLINE SVG PIECE ART (shape-distinct for color-blind accessibility)
  //    Blue = Circle medallion + cool blue
  //    Red  = Chamfered Octagon medallion + warm vermilion-red
  //    Rock = Faceted boulder; Paper = Folded page; Scissors = Crossed blades
  // =========================================================================
  const TYPE_NAMES_TR = ['Taş', 'Kağıt', 'Makas'];
  const SIDE_NAMES_TR = ['Mavi', 'Kırmızı'];

  function pieceGlyphSvg(type) {
    if (type === ROCK) {
      // Bold faceted boulder / stone
      return (
        '<path d="M29 66 L24 47 L36 31 L54 27 L71 36 L76 55 L64 70 L37 71 Z" ' +
        'fill="#ffffff" stroke="rgba(15,23,42,0.35)" stroke-width="2.5" stroke-linejoin="round"/>' +
        '<path d="M36 31 L48 48 L71 36 M48 48 L37 71 M48 48 L64 70" ' +
        'fill="none" stroke="rgba(15,23,42,0.28)" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"/>'
      );
    }
    if (type === PAPER) {
      // Crisp folded-corner sheet of paper with text lines
      return (
        '<path d="M31 24 H56 L70 38 V75 H31 Z" ' +
        'fill="#ffffff" stroke="rgba(15,23,42,0.35)" stroke-width="2.5" stroke-linejoin="round"/>' +
        '<path d="M56 24 V38 H70" fill="rgba(15,23,42,0.14)" stroke="rgba(15,23,42,0.35)" stroke-width="2.2" stroke-linejoin="round"/>' +
        '<line x1="38" y1="47" x2="62" y2="47" stroke="rgba(15,23,42,0.45)" stroke-width="3.2" stroke-linecap="round"/>' +
        '<line x1="38" y1="56" x2="62" y2="56" stroke="rgba(15,23,42,0.45)" stroke-width="3.2" stroke-linecap="round"/>' +
        '<line x1="38" y1="65" x2="55" y2="65" stroke="rgba(15,23,42,0.45)" stroke-width="3.2" stroke-linecap="round"/>'
      );
    }
    // Scissors: crossed blades + pivot + two distinct finger rings
    return (
      '<line x1="33" y1="26" x2="63" y2="62" stroke="#ffffff" stroke-width="6.5" stroke-linecap="round"/>' +
      '<line x1="67" y1="26" x2="37" y2="62" stroke="#ffffff" stroke-width="6.5" stroke-linecap="round"/>' +
      '<circle cx="34" cy="69" r="9.5" fill="none" stroke="#ffffff" stroke-width="5.2"/>' +
      '<circle cx="66" cy="69" r="9.5" fill="none" stroke="#ffffff" stroke-width="5.2"/>' +
      '<circle cx="50" cy="46" r="3.4" fill="rgba(15,23,42,0.55)"/>'
    );
  }

  function createPieceSvg(color, type) {
    const isBlue = color === BLUE;
    const gradId = isBlue ? 'grad-blue' : 'grad-red';
    const body = isBlue
      ? '<circle cx="50" cy="50" r="43" fill="url(#' + gradId + ')" stroke="#0d2a6b" stroke-width="4.2"/>' +
        '<circle cx="50" cy="50" r="36.5" fill="none" stroke="rgba(255,255,255,0.42)" stroke-width="2"/>'
      : '<polygon points="29,7 71,7 93,29 93,71 71,93 29,93 7,71 7,29" ' +
        'fill="url(#' + gradId + ')" stroke="#681010" stroke-width="4.2" stroke-linejoin="round"/>' +
        '<polygon points="32,14 68,14 86,32 86,68 68,86 32,86 14,68 14,32" ' +
        'fill="none" stroke="rgba(255,237,213,0.5)" stroke-width="2" stroke-dasharray="6 3" stroke-linejoin="round"/>';

    return (
      '<svg class="piece-svg" viewBox="0 0 100 100" aria-hidden="true">' +
      body +
      pieceGlyphSvg(type) +
      '</svg>'
    );
  }

  function createBaseEmblemSvg(color) {
    if (color === BLUE) {
      return (
        '<svg class="base-emblem" viewBox="0 0 64 64" aria-hidden="true">' +
        '<path d="M32 7 L54 16 V33 C54 46 44 54 32 58 C20 54 10 46 10 33 V16 Z" ' +
        'fill="none" stroke="currentColor" stroke-width="3.2" stroke-linejoin="round"/>' +
        '<circle cx="32" cy="31" r="7" fill="currentColor" opacity="0.55"/>' +
        '</svg>'
      );
    }
    return (
      '<svg class="base-emblem" viewBox="0 0 64 64" aria-hidden="true">' +
      '<polygon points="32,7 55,20 55,44 32,57 9,44 9,20" ' +
      'fill="none" stroke="currentColor" stroke-width="3.2" stroke-linejoin="round"/>' +
      '<polygon points="32,20 42,32 32,44 22,32" fill="currentColor" opacity="0.55"/>' +
      '</svg>'
    );
  }

  // =========================================================================
  // 3. UI CONTROLLER & ENGINE WORKER BRIDGE
  // =========================================================================
  const REASON_TR = {
    base: 'üsse girdi',
    no_pieces: 'taşları bitti',
    no_legal_moves: 'hamlesi kalmadı',
    stagnation: '200 yarım hamle yemesiz',
  };

  const state = {
    pos: new Position(START_FEN),
    startedFromStartpos: true,
    baseFen: START_FEN,
    moves: [], // array of { uci, mover, captured, from, to, pieceType }
    history: [], // snapshots: { fen, lastMove, gameOver }
    humanSide: BLUE,
    thinkTimeMs: 1000,
    flipped: false,
    selectedSq: null,
    legalFromSelected: [], // array of { from, to, uci, capture }
    lastMove: null, // { from, to, uci }
    hintMove: null, // { from, to, uci }
    gameOver: null, // null or { result: 'blue'|'red'|'draw', reason }
    engineReady: false,
    engineBusy: false,
    engineError: null,
    busyPurpose: null, // 'move' | 'hint' | null
    requestId: 0,
    activeRequestId: 0,
    lastEngineInfo: null, // { side, purpose, scoreType, scoreValue, scoreText, depth, nodes, pv, bestmove, elapsedMs }
    worker: null,
  };

  // Cached DOM references
  const dom = {};

  function cacheDom() {
    dom.boardGrid = document.getElementById('board-grid');
    dom.boardOverlay = document.getElementById('board-overlay');
    dom.filesTop = document.getElementById('files-top');
    dom.filesBottom = document.getElementById('files-bottom');
    dom.ranksLeft = document.getElementById('ranks-left');
    dom.ranksRight = document.getElementById('ranks-right');
    dom.turnBadge = document.getElementById('turn-badge');
    dom.thinkingBadge = document.getElementById('thinking-badge');
    dom.gameOverBanner = document.getElementById('game-over-banner');
    dom.workerErrorBanner = document.getElementById('worker-error-banner');
    dom.plyCounterValue = document.getElementById('ply-counter-value');
    dom.plyProgressFill = document.getElementById('ply-progress-fill');
    dom.blueCounts = document.getElementById('blue-counts');
    dom.redCounts = document.getElementById('red-counts');

    dom.sideBlueBtn = document.getElementById('side-blue-btn');
    dom.sideRedBtn = document.getElementById('side-red-btn');
    dom.thinkTimeSelect = document.getElementById('think-time-select');
    dom.newGameBtn = document.getElementById('new-game-btn');
    dom.undoBtn = document.getElementById('undo-btn');
    dom.flipBtn = document.getElementById('flip-btn');
    dom.hintBtn = document.getElementById('hint-btn');

    dom.engineScore = document.getElementById('engine-score');
    dom.engineScoreSide = document.getElementById('engine-score-side');
    dom.evalBarBlue = document.getElementById('eval-bar-blue');
    dom.engineDepth = document.getElementById('engine-depth');
    dom.engineNodes = document.getElementById('engine-nodes');
    dom.engineTime = document.getElementById('engine-time');
    dom.enginePv = document.getElementById('engine-pv');

    dom.moveList = document.getElementById('move-list');
    dom.moveCount = document.getElementById('move-count');
    dom.fenInput = document.getElementById('fen-input');
    dom.fenImportBtn = document.getElementById('fen-import-btn');
    dom.fenCopyBtn = document.getElementById('fen-copy-btn');
    dom.fenFeedback = document.getElementById('fen-feedback');
    dom.legendPieces = document.getElementById('legend-pieces');
  }

  // ----- Worker management -----
  function initWorker(onReadyCallback) {
    if (state.worker) {
      try {
        state.worker.terminate();
      } catch (_) {}
      state.worker = null;
    }
    state.engineReady = false;
    state.engineBusy = false;
    state.busyPurpose = null;
    state.engineError = null;
    state._onWorkerReady = onReadyCallback || null;

    let w;
    try {
      w = new Worker('engine-worker.js');
    } catch (err) {
      handleWorkerFatal(
        'Motor Web Worker başlatılamadı. Sayfayı yerel bir HTTP sunucusu üzerinden açın (ör. python -m http.server). Ayrıntı: ' +
          (err && err.message ? err.message : String(err))
      );
      return;
    }

    state.worker = w;
    w.onmessage = (ev) => handleWorkerMessage(ev.data);
    w.onerror = (ev) => {
      handleWorkerFatal(
        'Motor yüklenemedi (rps.wasm veya engine-worker.js erişilemedi). Yerel HTTP sunucusu kullandığınızdan emin olun.' +
          (ev && ev.message ? ' (' + ev.message + ')' : '')
      );
    };
    w.postMessage({ type: 'init', hashMb: 32 });
    renderStatus();
  }

  function handleWorkerFatal(msg) {
    state.engineReady = false;
    state.engineBusy = false;
    state.busyPurpose = null;
    state.engineError = msg;
    renderAll();
  }

  function cancelPendingSearch(andRestartWorker) {
    state.activeRequestId = ++state.requestId;
    const wasBusy = state.engineBusy;
    state.engineBusy = false;
    state.busyPurpose = null;
    if (wasBusy && andRestartWorker) {
      // Terminate synchronous WASM search immediately so UI stays instant even during 5s think
      initWorker(() => {
        if (!state.gameOver && state.pos.stm !== state.humanSide) {
          requestEngineMove();
        }
      });
      return true;
    }
    return false;
  }

  function handleWorkerMessage(msg) {
    if (!msg || typeof msg !== 'object') return;

    if (msg.type === 'ready') {
      state.engineReady = true;
      state.engineError = null;
      const cb = state._onWorkerReady;
      state._onWorkerReady = null;
      renderAll();
      if (cb) {
        cb();
      } else if (!state.gameOver && state.pos.stm !== state.humanSide && !state.engineBusy) {
        requestEngineMove();
      }
      return;
    }

    if (msg.type === 'newgame_ok') {
      return;
    }

    if (msg.type === 'error') {
      if (msg.id && msg.id !== state.activeRequestId) return;
      state.engineBusy = false;
      state.busyPurpose = null;
      if (!state.engineReady) {
        handleWorkerFatal('Motor hatası: ' + msg.message);
      } else {
        setFenFeedback('Motor hatası: ' + msg.message, true);
        renderAll();
      }
      return;
    }

    if (msg.type === 'result') {
      if (msg.id !== state.activeRequestId) {
        return; // Stale result after undo / new game / import
      }
      state.engineBusy = false;
      const purpose = msg.purpose;
      state.busyPurpose = null;

      const thinkingSide = state.pos.stm;
      state.lastEngineInfo = {
        side: thinkingSide,
        purpose,
        scoreType: msg.scoreType,
        scoreValue: msg.scoreValue,
        scoreText: msg.scoreText,
        depth: msg.depth,
        nodes: msg.nodes,
        pv: msg.pv && msg.pv.length ? msg.pv : msg.bestmove && msg.bestmove !== '0000' ? [msg.bestmove] : [],
        bestmove: msg.bestmove,
        elapsedMs: msg.elapsedMs,
      };

      if (!msg.bestmove || msg.bestmove === '0000') {
        renderAll();
        return;
      }

      if (purpose === 'hint') {
        if (state.pos.isLegalMove(msg.bestmove)) {
          state.hintMove = {
            from: parseSq(msg.bestmove.slice(0, 2)),
            to: parseSq(msg.bestmove.slice(2, 4)),
            uci: msg.bestmove,
          };
        }
        renderAll();
        return;
      }

      if (purpose === 'move') {
        if (!state.gameOver && state.pos.stm !== state.humanSide) {
          if (state.pos.isLegalMove(msg.bestmove)) {
            applyMove(msg.bestmove);
          } else {
            setFenFeedback('Motor geçersiz hamle döndürdü: ' + msg.bestmove, true);
            renderAll();
          }
        } else {
          renderAll();
        }
      }
    }
  }

  function requestEngineThink(purpose) {
    if (!state.engineReady || !state.worker || state.gameOver) return;
    const reqId = ++state.requestId;
    state.activeRequestId = reqId;
    state.engineBusy = true;
    state.busyPurpose = purpose;

    const uciMoves = state.moves.map((m) => m.uci);
    const command = buildEngineCommand(
      state.startedFromStartpos,
      state.baseFen,
      uciMoves,
      state.pos.fen()
    );

    state.worker.postMessage({
      type: 'think',
      id: reqId,
      purpose,
      command,
      movetimeMs: state.thinkTimeMs,
      depth: 0,
    });
    renderAll();
  }

  function requestEngineMove() {
    if (state.gameOver || state.pos.stm === state.humanSide) return;
    requestEngineThink('move');
  }

  function requestHint() {
    if (state.gameOver || state.engineBusy || !state.engineReady) return;
    if (state.pos.stm !== state.humanSide) return;
    state.selectedSq = null;
    state.legalFromSelected = [];
    state.hintMove = null;
    requestEngineThink('hint');
  }

  // ----- Game state transitions -----
  function pushSnapshot() {
    state.history.push({
      fen: state.pos.fen(),
      lastMove: state.lastMove ? { ...state.lastMove } : null,
      gameOver: state.gameOver ? { ...state.gameOver } : null,
    });
  }

  function startNewGame(opts) {
    const options = opts || {};
    const fen = options.fen || START_FEN;
    const isStartPos = options.isStartPos !== undefined ? options.isStartPos : fen === START_FEN;

    const restarted = cancelPendingSearch(true);

    const nextPos = new Position(fen);
    state.pos = nextPos;
    state.startedFromStartpos = isStartPos;
    state.baseFen = nextPos.fen();
    state.moves = [];
    state.history = [];
    state.selectedSq = null;
    state.legalFromSelected = [];
    state.lastMove = null;
    state.hintMove = null;
    state.lastEngineInfo = null;
    state.gameOver = nextPos.checkStaticTerminal();
    pushSnapshot();

    setFenFeedback('', false);

    if (!restarted && state.engineReady && state.worker) {
      state.worker.postMessage({ type: 'newgame' });
      if (!state.gameOver && state.pos.stm !== state.humanSide) {
        requestEngineMove();
      }
    }
    renderAll();
  }

  function applyMove(uci) {
    const from = parseSq(uci.slice(0, 2));
    const to = parseSq(uci.slice(2, 4));
    const movingPiece = state.pos.board[from];
    const mover = state.pos.stm;

    const outcome = state.pos.play(uci);
    state.moves.push({
      uci,
      mover,
      from,
      to,
      captured: outcome.captured,
      pieceType: movingPiece ? movingPiece.type : ROCK,
    });
    state.lastMove = { from, to, uci };
    state.selectedSq = null;
    state.legalFromSelected = [];
    state.hintMove = null;
    state.gameOver = outcome.result ? { result: outcome.result, reason: outcome.reason } : null;
    pushSnapshot();

    renderAll();

    if (!state.gameOver && state.pos.stm !== state.humanSide && state.engineReady) {
      requestEngineMove();
    }
  }

  function findUndoTargetIndex() {
    // Find latest earlier snapshot where it was human's turn (takes back last full move when human is to move,
    // or 1 ply if engine was thinking / game ended right after human's move).
    for (let i = state.history.length - 2; i >= 0; i--) {
      const snap = state.history[i];
      const p = new Position(snap.fen);
      if (p.stm === state.humanSide && !snap.gameOver) {
        return i;
      }
    }
    return -1;
  }

  function undoFullMove() {
    const targetIdx = findUndoTargetIndex();
    if (targetIdx < 0) return;

    cancelPendingSearch(true);

    const snap = state.history[targetIdx];
    state.history = state.history.slice(0, targetIdx + 1);
    state.moves = state.moves.slice(0, targetIdx);
    state.pos = new Position(snap.fen);
    state.lastMove = snap.lastMove ? { ...snap.lastMove } : null;
    state.gameOver = snap.gameOver ? { ...snap.gameOver } : null;
    state.selectedSq = null;
    state.legalFromSelected = [];
    state.hintMove = null;
    setFenFeedback('', false);

    renderAll();
  }

  function onSquareClick(sq) {
    if (state.gameOver) return;
    if (state.engineBusy && state.busyPurpose === 'move') return;
    if (state.pos.stm !== state.humanSide) return;

    // If a legal destination of currently selected piece was clicked -> execute move
    if (state.selectedSq !== null) {
      const chosen = state.legalFromSelected.find((m) => m.to === sq);
      if (chosen) {
        if (state.engineBusy && state.busyPurpose === 'hint') {
          cancelPendingSearch(false);
        }
        applyMove(chosen.uci);
        return;
      }
    }

    // Clicking the already-selected square deselects it
    if (state.selectedSq === sq) {
      state.selectedSq = null;
      state.legalFromSelected = [];
      renderBoard();
      return;
    }

    // Clicking one of human's own pieces selects it
    const piece = state.pos.board[sq];
    if (piece && piece.color === state.humanSide) {
      state.selectedSq = sq;
      state.legalFromSelected = state.pos.movesFrom(sq);
      renderBoard();
      return;
    }

    // Otherwise clear selection
    if (state.selectedSq !== null) {
      state.selectedSq = null;
      state.legalFromSelected = [];
      renderBoard();
    }
  }

  // ----- Coordinate conversion for flipped / normal view -----
  function viewCellToSq(rowIdx, colIdx) {
    // rowIdx: 0 (top) .. 8 (bottom), colIdx: 0 (left) .. 8 (right)
    const r = state.flipped ? rowIdx : 8 - rowIdx;
    const f = state.flipped ? 8 - colIdx : colIdx;
    return r * 9 + f;
  }

  function sqToViewCenter(sq) {
    const f = sq % 9;
    const r = (sq - f) / 9;
    const colIdx = state.flipped ? 8 - f : f;
    const rowIdx = state.flipped ? r : 8 - r;
    return {
      x: colIdx * 100 + 50,
      y: rowIdx * 100 + 50,
    };
  }

  // ----- Rendering -----
  function renderCoords() {
    const filesOrder = state.flipped ? 'ihgfedcba' : 'abcdefghi';
    const ranksOrder = state.flipped ? ['1', '2', '3', '4', '5', '6', '7', '8', '9'] : ['9', '8', '7', '6', '5', '4', '3', '2', '1'];

    const filesHtml = filesOrder
      .split('')
      .map((ch) => '<span>' + ch + '</span>')
      .join('');
    const ranksHtml = ranksOrder.map((ch) => '<span>' + ch + '</span>').join('');

    dom.filesTop.innerHTML = filesHtml;
    dom.filesBottom.innerHTML = filesHtml;
    dom.ranksLeft.innerHTML = ranksHtml;
    dom.ranksRight.innerHTML = ranksHtml;
  }

  function renderBoard() {
    renderCoords();

    const legalMap = new Map();
    for (let i = 0; i < state.legalFromSelected.length; i++) {
      const m = state.legalFromSelected[i];
      legalMap.set(m.to, m);
    }

    const canInteract =
      !state.gameOver &&
      state.pos.stm === state.humanSide &&
      !(state.engineBusy && state.busyPurpose === 'move');

    const frag = document.createDocumentFragment();

    for (let rowIdx = 0; rowIdx < 9; rowIdx++) {
      for (let colIdx = 0; colIdx < 9; colIdx++) {
        const sq = viewCellToSq(rowIdx, colIdx);
        const f = sq % 9;
        const r = (sq - f) / 9;
        const cellBtn = document.createElement('button');
        cellBtn.type = 'button';
        cellBtn.className = 'square ' + ((f + r) % 2 === 0 ? 'sq-dark' : 'sq-light');
        cellBtn.dataset.sq = String(sq);

        if (sq === BASE[BLUE]) cellBtn.classList.add('base-blue');
        if (sq === BASE[RED]) cellBtn.classList.add('base-red');
        if (state.selectedSq === sq) cellBtn.classList.add('sq-selected');
        if (state.lastMove && (state.lastMove.from === sq || state.lastMove.to === sq)) {
          cellBtn.classList.add('sq-last');
        }
        if (state.hintMove && (state.hintMove.from === sq || state.hintMove.to === sq)) {
          cellBtn.classList.add('sq-hint');
        }

        const legal = legalMap.get(sq);
        if (legal) {
          cellBtn.classList.add(legal.capture ? 'sq-capture' : 'sq-legal');
        }

        const piece = state.pos.board[sq];
        if (piece && canInteract && piece.color === state.humanSide) {
          cellBtn.classList.add('sq-own');
        }

        let label = sqName(sq);
        if (sq === BASE[BLUE]) label += ' Mavi Üssü';
        if (sq === BASE[RED]) label += ' Kırmızı Üssü';
        if (piece) {
          label += ' ' + SIDE_NAMES_TR[piece.color] + ' ' + TYPE_NAMES_TR[piece.type];
        }
        if (legal) {
          label += legal.capture ? ' (yeme hamlesi)' : ' (yasal kare)';
        }
        cellBtn.setAttribute('aria-label', label);

        let inner = '';
        if (sq === BASE[BLUE]) {
          inner += '<span class="base-tag base-tag-blue">ÜS</span>' + createBaseEmblemSvg(BLUE);
        } else if (sq === BASE[RED]) {
          inner += '<span class="base-tag base-tag-red">ÜS</span>' + createBaseEmblemSvg(RED);
        }

        if (piece) {
          inner += '<span class="piece-wrap">' + createPieceSvg(piece.color, piece.type) + '</span>';
        }

        if (legal) {
          inner += legal.capture
            ? '<span class="capture-ring" aria-hidden="true"></span>'
            : '<span class="move-dot" aria-hidden="true"></span>';
        }

        cellBtn.innerHTML = inner;
        frag.appendChild(cellBtn);
      }
    }

    dom.boardGrid.innerHTML = '';
    dom.boardGrid.appendChild(frag);
    renderBoardOverlay();
  }

  function renderBoardOverlay() {
    if (!state.hintMove) {
      dom.boardOverlay.innerHTML = '';
      return;
    }
    const p1 = sqToViewCenter(state.hintMove.from);
    const p2 = sqToViewCenter(state.hintMove.to);
    const dx = p2.x - p1.x;
    const dy = p2.y - p1.y;
    const len = Math.hypot(dx, dy) || 1;
    const ux = dx / len;
    const uy = dy / len;
    const sx = p1.x + ux * 16;
    const sy = p1.y + uy * 16;
    const ex = p2.x - ux * 20;
    const ey = p2.y - uy * 20;

    dom.boardOverlay.innerHTML =
      '<defs>' +
      '<marker id="hint-arrowhead" markerWidth="6" markerHeight="6" refX="4.2" refY="3" orient="auto">' +
      '<polygon points="0 0.5, 5.5 3, 0 5.5" fill="#f59e0b"/>' +
      '</marker>' +
      '</defs>' +
      '<line x1="' + sx.toFixed(1) + '" y1="' + sy.toFixed(1) + '" ' +
      'x2="' + ex.toFixed(1) + '" y2="' + ey.toFixed(1) + '" ' +
      'stroke="#f59e0b" stroke-width="11" stroke-linecap="round" opacity="0.92" marker-end="url(#hint-arrowhead)"/>';
  }

  function formatGameOverText(go) {
    if (!go) return '';
    if (go.result === 'draw') {
      return 'Berabere (' + (REASON_TR[go.reason] || go.reason) + ')';
    }
    const winnerTr = go.result === 'blue' ? 'Mavi' : 'Kırmızı';
    return 'Kazanan: ' + winnerTr + ' (' + (REASON_TR[go.reason] || go.reason) + ')';
  }

  function renderStatus() {
    // Turn badge
    const isBlueTurn = state.pos.stm === BLUE;
    dom.turnBadge.textContent = 'Sıra: ' + (isBlueTurn ? 'Mavi' : 'Kırmızı');
    dom.turnBadge.className = 'turn-badge ' + (isBlueTurn ? 'turn-blue' : 'turn-red');

    // Thinking badge
    if (!state.engineReady && !state.engineError) {
      dom.thinkingBadge.textContent = 'Motor yükleniyor...';
      dom.thinkingBadge.hidden = false;
    } else if (state.engineBusy) {
      dom.thinkingBadge.textContent =
        state.busyPurpose === 'hint' ? 'İpucu hesaplanıyor...' : 'Motor düşünüyor...';
      dom.thinkingBadge.hidden = false;
    } else {
      dom.thinkingBadge.hidden = true;
    }

    // Game-over banner
    if (state.gameOver) {
      dom.gameOverBanner.textContent = formatGameOverText(state.gameOver);
      dom.gameOverBanner.className = 'game-over-banner result-' + state.gameOver.result;
      dom.gameOverBanner.hidden = false;
    } else {
      dom.gameOverBanner.hidden = true;
    }

    // Worker fatal error banner
    if (state.engineError) {
      dom.workerErrorBanner.textContent = state.engineError;
      dom.workerErrorBanner.hidden = false;
    } else {
      dom.workerErrorBanner.hidden = true;
    }

    // Plies-since-capture counter
    const rule = state.pos.rule;
    dom.plyCounterValue.textContent = rule + ' / 200';
    const pct = Math.min(100, (rule / 200) * 100);
    dom.plyProgressFill.style.width = pct.toFixed(1) + '%';
    dom.plyProgressFill.classList.toggle('warn', rule >= 140 && rule < 180);
    dom.plyProgressFill.classList.toggle('danger', rule >= 180);

    // Piece counts
    const bc = state.pos.countByType(BLUE);
    const rc = state.pos.countByType(RED);
    dom.blueCounts.textContent = `Taş ${bc[0]} · Kağıt ${bc[1]} · Makas ${bc[2]}`;
    dom.redCounts.textContent = `Taş ${rc[0]} · Kağıt ${rc[1]} · Makas ${rc[2]}`;

    // Controls state
    dom.sideBlueBtn.classList.toggle('active', state.humanSide === BLUE);
    dom.sideRedBtn.classList.toggle('active', state.humanSide === RED);
    dom.sideBlueBtn.setAttribute('aria-pressed', String(state.humanSide === BLUE));
    dom.sideRedBtn.setAttribute('aria-pressed', String(state.humanSide === RED));

    dom.undoBtn.disabled = findUndoTargetIndex() < 0;
    dom.hintBtn.disabled =
      !state.engineReady || state.engineBusy || !!state.gameOver || state.pos.stm !== state.humanSide;
  }

  function renderEngineInfo() {
    const info = state.lastEngineInfo;
    if (!info) {
      dom.engineScore.textContent = '—';
      dom.engineScoreSide.textContent = '';
      dom.engineDepth.textContent = '—';
      dom.engineNodes.textContent = '—';
      dom.engineTime.textContent = '—';
      dom.enginePv.textContent = '—';
      dom.evalBarBlue.style.width = '50%';
      return;
    }

    let scoreDisplay = info.scoreText || '—';
    let blueAdvantageCp = 0;

    if (info.scoreType === 'cp' && typeof info.scoreValue === 'number') {
      const sign = info.scoreValue > 0 ? '+' : '';
      scoreDisplay = sign + info.scoreValue + ' cp';
      blueAdvantageCp = info.side === BLUE ? info.scoreValue : -info.scoreValue;
    } else if (info.scoreType === 'mate' && typeof info.scoreValue === 'number') {
      scoreDisplay = 'mate ' + info.scoreValue;
      const mateSign = info.scoreValue >= 0 ? 1 : -1;
      blueAdvantageCp = (info.side === BLUE ? mateSign : -mateSign) * 10000;
    }

    dom.engineScore.textContent = scoreDisplay;
    dom.engineScoreSide.textContent =
      (info.purpose === 'hint' ? 'İpucu · ' : '') + SIDE_NAMES_TR[info.side] + ' açısından';

    // Smooth logistic mapping for evaluation bar (50% = equal)
    const bluePct = Math.max(4, Math.min(96, 50 + 50 * Math.tanh(blueAdvantageCp / 400)));
    dom.evalBarBlue.style.width = bluePct.toFixed(1) + '%';

    dom.engineDepth.textContent = info.depth !== null && info.depth !== undefined ? String(info.depth) : '—';
    dom.engineNodes.textContent =
      info.nodes !== null && info.nodes !== undefined ? info.nodes.toLocaleString('tr-TR') : '—';
    dom.engineTime.textContent =
      info.elapsedMs !== null && info.elapsedMs !== undefined ? Math.round(info.elapsedMs) + ' ms' : '—';
    dom.enginePv.textContent = info.pv && info.pv.length ? info.pv.join(' ') : '—';
  }

  function renderMoveList() {
    dom.moveCount.textContent = state.moves.length + ' yarım hamle';
    if (state.moves.length === 0) {
      dom.moveList.innerHTML = '<div class="move-empty">Henüz hamle yapılmadı.</div>';
      return;
    }

    // Group moves into full-move rows starting from initial side
    const rows = [];
    let moveNo = 1;
    let i = 0;

    // If first move in list was played by Red (e.g., imported position with Red to move)
    if (state.moves[0].mover === RED) {
      rows.push({ no: moveNo++, blue: null, red: state.moves[0] });
      i = 1;
    }
    while (i < state.moves.length) {
      const m1 = state.moves[i];
      const m2 = i + 1 < state.moves.length ? state.moves[i + 1] : null;
      if (m1.mover === BLUE) {
        rows.push({ no: moveNo++, blue: m1, red: m2 });
        i += m2 ? 2 : 1;
      } else {
        rows.push({ no: moveNo++, blue: null, red: m1 });
        i += 1;
      }
    }

    let html = '';
    for (let r = 0; r < rows.length; r++) {
      const row = rows[r];
      const blueCell = row.blue
        ? '<span class="mv mv-blue' +
          (row.blue.captured ? ' mv-cap' : '') +
          '" title="' +
          (row.blue.captured ? 'Yeme hamlesi' : 'Normal hamle') +
          '">' +
          row.blue.uci +
          '</span>'
        : '<span class="mv mv-placeholder">…</span>';
      const redCell = row.red
        ? '<span class="mv mv-red' +
          (row.red.captured ? ' mv-cap' : '') +
          '" title="' +
          (row.red.captured ? 'Yeme hamlesi' : 'Normal hamle') +
          '">' +
          row.red.uci +
          '</span>'
        : '<span class="mv mv-placeholder"></span>';
      html +=
        '<div class="move-row"><span class="mv-num">' +
        row.no +
        '.</span>' +
        blueCell +
        redCell +
        '</div>';
    }

    dom.moveList.innerHTML = html;
    dom.moveList.scrollTop = dom.moveList.scrollHeight;
  }

  function renderFenBox() {
    if (document.activeElement !== dom.fenInput) {
      dom.fenInput.value = state.pos.fen();
    }
  }

  function setFenFeedback(msg, isError) {
    dom.fenFeedback.textContent = msg || '';
    dom.fenFeedback.className = 'fen-feedback' + (msg ? (isError ? ' err' : ' ok') : '');
  }

  function renderLegend() {
    if (!dom.legendPieces) return;
    const items = [
      { color: BLUE, type: ROCK, label: 'Taş (R)' },
      { color: BLUE, type: PAPER, label: 'Kağıt (P)' },
      { color: BLUE, type: SCISSORS, label: 'Makas (S)' },
      { color: RED, type: ROCK, label: 'Taş (r)' },
      { color: RED, type: PAPER, label: 'Kağıt (p)' },
      { color: RED, type: SCISSORS, label: 'Makas (s)' },
    ];
    dom.legendPieces.innerHTML = items
      .map(
        (it) =>
          '<div class="legend-item">' +
          '<span class="legend-icon">' +
          createPieceSvg(it.color, it.type) +
          '</span>' +
          '<span>' +
          it.label +
          '</span>' +
          '</div>'
      )
      .join('');
  }

  function renderAll() {
    renderBoard();
    renderStatus();
    renderEngineInfo();
    renderMoveList();
    renderFenBox();
  }

  // ----- Event binding -----
  function bindEvents() {
    dom.boardGrid.addEventListener('click', (ev) => {
      const btn = ev.target.closest('.square');
      if (!btn) return;
      const sq = parseInt(btn.dataset.sq, 10);
      if (!Number.isNaN(sq)) {
        onSquareClick(sq);
      }
    });

    dom.sideBlueBtn.addEventListener('click', () => {
      if (state.humanSide === BLUE) return;
      state.humanSide = BLUE;
      state.flipped = false;
      startNewGame({ fen: START_FEN, isStartPos: true });
    });

    dom.sideRedBtn.addEventListener('click', () => {
      if (state.humanSide === RED) return;
      state.humanSide = RED;
      state.flipped = true;
      startNewGame({ fen: START_FEN, isStartPos: true });
    });

    dom.thinkTimeSelect.addEventListener('change', () => {
      const ms = parseInt(dom.thinkTimeSelect.value, 10);
      if (!Number.isNaN(ms) && ms > 0) {
        state.thinkTimeMs = ms;
      }
    });

    dom.newGameBtn.addEventListener('click', () => {
      startNewGame({ fen: START_FEN, isStartPos: true });
    });

    dom.undoBtn.addEventListener('click', () => {
      undoFullMove();
    });

    dom.flipBtn.addEventListener('click', () => {
      state.flipped = !state.flipped;
      renderBoard();
    });

    dom.hintBtn.addEventListener('click', () => {
      requestHint();
    });

    dom.fenImportBtn.addEventListener('click', () => {
      const raw = dom.fenInput.value.trim();
      try {
        // Validate before mutating state
        const testPos = new Position(raw);
        const normalized = testPos.fen();
        startNewGame({ fen: normalized, isStartPos: false });
        setFenFeedback('Konum yüklendi.', false);
      } catch (err) {
        setFenFeedback(err && err.message ? err.message : 'Geçersiz konum biçimi.', true);
      }
    });

    dom.fenInput.addEventListener('keydown', (ev) => {
      if (ev.key === 'Enter') {
        ev.preventDefault();
        dom.fenImportBtn.click();
      }
    });

    dom.fenCopyBtn.addEventListener('click', () => {
      const fenText = state.pos.fen();
      dom.fenInput.value = fenText;
      if (navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard
          .writeText(fenText)
          .then(() => setFenFeedback('Konum panoya kopyalandı.', false))
          .catch(() => {
            dom.fenInput.select();
            document.execCommand('copy');
            setFenFeedback('Konum panoya kopyalandı.', false);
          });
      } else {
        dom.fenInput.select();
        document.execCommand('copy');
        setFenFeedback('Konum panoya kopyalandı.', false);
      }
    });
  }

  function boot() {
    cacheDom();
    renderLegend();
    state.history = [];
    pushSnapshot();
    bindEvents();
    renderAll();
    initWorker();
  }

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', boot);
  } else {
    boot();
  }
})(typeof globalThis !== 'undefined' ? globalThis : this);
