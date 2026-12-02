# Task for Neon: offline web page to play against the Intransitive engine

Build a polished, self-contained web page where a human plays "Intransitive" against our engine (compiled to WebAssembly).
Rules: `../girdi/RULES.md` (single source of truth). Engine interface: `../girdi/ui/wasm_api.cpp` (exports `rps_init`,
`rps_inbuf`, `rps_newgame`, `rps_think`), a working Node loader with the WASI shim in `../girdi/ui/wasm_test.js`, a reference
rules implementation in Python `../girdi/ui/rules.py`, and the engine binary `../girdi/ui/rps.wasm` (it will be replaced by a
stronger build later with the same interface).

Hard constraints:
- Work only inside this folder (`danisma/neon-ui`). Do NOT delete any file anywhere. `../girdi` is read-only (copy what you need).
- No external resources at all: no CDNs, no web fonts, no remote images, no analytics. Everything in local files.
- Deliverables: `index.html`, `app.js`, `engine-worker.js`, `style.css` (or CSS inline), and a copy of `rps.wasm`.
  The page loads `rps.wasm` with `fetch('rps.wasm')` relative to the page, inside a Web Worker so the UI never freezes.
- Write `report.md` early and update it after each milestone.

Features:
1. 9x9 board, files a-i left to right, ranks 1-9 bottom to top (blue at the bottom-left, its base a1; red base i9), with
   coordinates. Bases visually marked. Pieces drawn as clear inline SVG or CSS shapes (rock, paper, scissors) in blue/red;
   types must be distinguishable at a glance, also for color-blind users (shape, not only color).
2. Click a piece to select, legal destinations highlighted (captures highlighted differently), click destination to move.
   Implement the full rules in JS (move generation, capture rule R>S>P>R, same type cannot capture, terminal checks in the
   exact order of RULES.md: base, no_pieces, no_legal_moves, then 200-ply stagnation draw; no repetition draw).
   Validate your JS rules against rules.py with a Node script: random playouts, compare legal move lists and results
   (report the number of positions checked).
3. Choose side (blue / red), engine think time per move (0.2 s, 0.5 s, 1 s, 2 s, 5 s), new game, undo (takes back the last
   full move), flip board.
4. Engine info panel: engine's score (cp or "mate N"), depth, nodes, and best line, shown after each engine move.
   Optional "hint" button: engine suggests a move for the human (highlight it).
5. Move list in algebraic `e3f4` form; plies-since-capture counter shown; game-over banner with the reason.
6. Position import/export using the position string format of RULES.md; when importing, the game continues from it.
   The engine call uses "startpos moves ..." when the game started from the initial position, else "<fen> moves ...".
7. Clean, modern look; works on a laptop screen and a phone (responsive). Turkish UI labels (the user is Turkish):
   e.g. "Yeni oyun", "Geri al", "Tahtayı çevir", "Renk", "Düşünme süresi", "İpucu", "Mavi", "Kırmızı", "Sıra: Mavi",
   "Kazanan: ... (üsse girdi / taşları bitti / hamlesi kalmadı)", "Berabere (200 yarım hamle yemesiz)".
8. Test what you can headlessly with Node: load the worker logic (or the same engine wrapper) in Node with the wasm and
   play a full engine-vs-engine game at 0.05 s per move through your JS rules, checking every engine move is legal.

When done, print a short summary of files, test results and any known limitations.
