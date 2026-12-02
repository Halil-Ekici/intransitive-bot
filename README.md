# Intransitive Bot

A strong engine for **Intransitive**, the 9x9 rock-paper-scissors race game played at [meaf.us/rps2](https://meaf.us/rps2/).
Each side has 10 pieces (3 rock, 4 paper, 3 scissors) that move one square like a chess king; a piece captures only the
type it beats (R > S > P > R), and the first piece to step onto the opponent's base corner wins. Exact rules: [RULES.md](RULES.md).

## Strength

| Measurement | Result |
|---|---|
| v13 (browser build, 1 thread, 1.2 s/move, no tablebases) vs the site's **HushHush Hard** engine (Fairy-Stockfish based), 40 games | **+32 =3 −5** (83.75%, about +285 Elo) |
| v11 (same setup), 20 games | **+13 =3 −4** (72.5%) |
| v13 vs v11, 600 games at 50 ms/move | **+428 =87 −85**, about **+226 Elo** (95%: +197 … +257) |

Self-play history (each step measured with color-swapped game pairs; full table in the reports below):

| Change | Elo |
|---|---|
| Texel-tuned linear evaluation (features from a strategy analysis) | +255 |
| More self-play data + retuning (w_v4 … w_v7) | +23, +28 |
| Search: continuation history / countermoves, 2-way TT + TT in qsearch, improving/cutNode, singular extensions | +219 (direct) |
| Exact endgame tablebases for all material with ≤ 4 pieces (817 MB, distance to win) | +12 … +30 |

Tried and rejected after measurement: NNUE (pure and as a residual on the linear eval, up to 3.5M positions), IIR,
futility pruning, base-threat move ordering, extra interaction features. Quiet moves decide races in this game, so
pruning them hurts.

## Layout

| Path | Contents |
|---|---|
| `src/` | C++ engine: bitboards in `unsigned __int128`, alpha-beta search, linear eval, tablebase probing, optional NNUE |
| `weights/w_v7.txt` | Current evaluation weights |
| `tools/` | Match runner, Texel tuner, self-play loop, tablebase generator and verifier, wasm build |
| `wasm/` | WebAssembly entry points for the browser build |
| `web/` | Offline page to play against the engine in a browser (Turkish UI) |
| `danisma/` | Task briefs and reports of the helper models (strategy theory, NNUE, tablebases, search tuning, merge) |

## Build and run

The engine builds with Zig's clang (`py -m pip install ziglang`), no other toolchain needed.

```powershell
.\build.ps1 -Out build\rps.exe
.\build\rps.exe "setoption name Weights value weights\w_v7.txt" "position startpos" "go movetime 1000"
```

Text protocol: `position startpos|fen <fen> [moves ...]`, `go movetime <ms> | depth <n> | nodes <n>`, `perft <n>`,
`d`, `bench <depth>`, `setoption name Threads|Hash|Weights|NNUE value <x>`.

Endgame tables (optional, ~817 MB, run from the repository root so the engine finds `build/endgames/`):

```powershell
py -3 -m ziglang c++ -O3 -march=native -std=c++20 -DNDEBUG tools/tbgen.cpp src/board.cpp -o build/tbgen.exe
.\build\tbgen.exe 4
```

Browser build: `.\tools\build_wasm.ps1 -Weights weights\w_v7.txt -Out web\rps.wasm`, then serve `web/` with any local
HTTP server (`py -3 -m http.server --directory web`).

Match two engines: `py -3 tools\match.py --e1 build\a.exe --e2 build\b.exe --games 600 --movetime 50 --conc 8`.

## Fair play

This engine is for analysis, training and playing against computers. Using it to play against people on the site
would be unfair to them.
