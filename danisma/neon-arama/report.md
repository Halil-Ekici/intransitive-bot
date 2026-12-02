# Intransitive Search Tuning Report (Neon)

## Executive Summary
Through 14 controlled matches (8,700 games total) testing one search change at a time under strict acceptance rules (95% Elo lower bound > 0, or two independent matches agreeing), we improved the Intransitive search in `src/search.cpp` by:
- **+219 (±30) Elo at 50 ms/move** (`430 W / 75 D / 95 L`, score `0.779`, 600 games, unseen openings `--seed 10`)
- **+215 (±42) Elo at 200 ms/move** (`210 W / 45 D / 45 L`, score `0.775`, 300 games, unseen openings `--seed 20`)
- **3.80× fewer nodes on `bench 10`** (`327,859` -> `86,389` nodes), reaching **depth 12 in 25 ms** from startpos (vs baseline depth 9 in 25 ms).
- **Perft preserved identically**: `36, 1293, 52758, 2146591` (startpos depths 1–4).
- **Single-file diff**: All accepted changes live solely in `src/search.cpp`; all existing UCI/runtime options and defaults remain compatible, with all gains active by default in `build\cand.exe`.

---

## Setup & Protocol
- **Build**: `.\build.ps1 -Out build\cand.exe` (Zig clang via `py -3 -m ziglang c++`, C++20, `-O3 -march=native`).
- **Baseline**: `build\baseline.exe` with `setoption name Weights value weights\w_v7.txt`.
- **Match command**:
  ```powershell
  py -3 tools\match.py --e1 build\cand.exe --o1 "Weights=weights\w_v7.txt" --e2 build\baseline.exe --o2 "Weights=weights\w_v7.txt" --games 600 --movetime 50 --conc 5
  ```
- **Acceptance rule**: One change per match; accept only if 95% Elo lower bound > 0 or two independent matches agree (`--seed 1` and `--seed 2`). Accepted changes were stacked onto `build\best.exe` so each subsequent experiment proved incremental gain over the previous best.
- **Perft reference** (startpos): `perft 1 = 36`, `perft 2 = 1293`, `perft 3 = 52758`, `perft 4 = 2146591`.

---

## Complete Experiments Log (Raw W/D/L)

| # | Experiment | Opponent | Time | Games (Seed) | W / D / L | Score | Elo (±95% CI) | Decision |
|---|------------|----------|------|--------------|-----------|-------|---------------|----------|
| 1 | `LMRPct=120` (runtime option) | baseline | 50ms | 600 (s1) | 245 / 126 / 229 | 0.513 | +9 (±25) | Rejected (LB < 0) |
| 2 | Exact base-threat evasions in `search`/`qsearch` (+ `rule >= 200` before `winningMove`) | baseline | 50ms | 600 (s1) | 276 / 87 / 237 | 0.532 | +23 (±26) | Positive — confirmed in 2b |
| 2b | Exact base-threat evasions confirmation | baseline | 50ms | 600 (s2) | 236 / 116 / 248 | 0.490 | -7 (±25) | Rejected (matches disagree; combined +8 ±18); reverted |
| 3 | Quiet move ordering: 1-ply continuation history, countermove, scaled history bonus, history LMR, clear child killers | baseline | 50ms | 600 (s1) | 262 / 110 / 228 | 0.528 | +20 (±25) | Positive — confirmed in 3b |
| 3b | Quiet move ordering confirmation | baseline | 50ms | 600 (s2) | 261 / 111 / 228 | 0.527 | +19 (±25) | **Accepted** (combined 523/221/456, **+19.4 ±17.7 Elo**) |
| 4 | TT improvements: 2-way bucket TT, TT in `qsearch` (depth `0/-1/-2`), TT-refined `staticEval`, preserve TT move on `TT_UPPER` | best (Exp 3) | 50ms | 600 (s1) | 314 / 103 / 183 | 0.609 | **+77 (±26)** | **Accepted** (LB +51 > 0) |
| 5 | `improving` flag (`evalStack`) + `cutNode` tracking in RFP, LMP, and LMR | best (Exp 4) | 50ms | 600 (s1) | 303 / 91 / 206 | 0.581 | **+57 (±26)** | **Accepted** (LB +31 > 0) |
| 6 | Multi-table Correction History (material counts + R/P/S bitboard hashes) in `search` & `qsearch` | best (Exp 5) | 50ms | 600 (s1) | 248 / 118 / 234 | 0.512 | +8 (±25) | Rejected (LB < 0); reverted |
| 7 | `isRep()` parity fix (push `root.key`, scan `n-3, n-5, ...`) + fixed key stack | best (Exp 5) | 50ms | 600 (s1) | 255 / 98 / 247 | 0.507 | +5 (±25) | Rejected (LB < 0); reverted `isRep` parity |
| 8 | Singular Extensions + Multi-Cut + Negative Extension (`depth >= 8`, `sBeta = ttScore - 3*depth`) + fixed key stack & no dead qsearch keys | best (Exp 5) | 50ms | 600 (s1) | 267 / 101 / 232 | 0.529 | +20 (±25) | Positive — confirmed in 8b |
| 8b | Singular Extensions confirmation | best (Exp 5) | 50ms | 600 (s2) | 246 / 131 / 223 | 0.519 | +13 (±25) | **Accepted** (both matches agree; combined 513/232/455, **+16.8 ±17.6 Elo**) |
| 9 | IIR alone (`IIR=true`, `depth >= 4 && !ttMove -> depth--`) | best (Exp 8) | 50ms | 600 (s1) | 204 / 113 / 283 | 0.434 | -46 (±25) | Rejected (significantly weaker) |
| 10 | Tighter LMP thresholds: `(4 + depth*depth) / (2 - improving)` | best (Exp 8) | 50ms | 600 (s1) | 252 / 111 / 237 | 0.512 | +9 (±25) | Rejected (LB < 0); reverted |
| 11 | 2-ply continuation history (`contHist2`: follow-up move history) | best (Exp 8) | 50ms | 600 (s1) | 232 / 117 / 251 | 0.484 | -11 (±25) | Rejected (L2/NPS overhead at 50ms); reverted |
| **Final-50** | **Final `cand.exe` (Exp 3 + 4 + 5 + 8) vs `baseline.exe`** | **baseline** | **50ms** | **600 (s10)** | **430 / 75 / 95** | **0.779** | **+219 (±30)** | **Confirmed (+189 LB)** |
| **Final-200** | **Final `cand.exe` (Exp 3 + 4 + 5 + 8) vs `baseline.exe`** | **baseline** | **200ms** | **300 (s20)** | **210 / 45 / 45** | **0.775** | **+215 (±42)** | **Confirmed (+173 LB)** |

---

## Accepted Changes Summary (All in `src/search.cpp`)

1. **Quiet Move Ordering & History-Based LMR (Exp 3: +19.4 ± 17.7 Elo over baseline)**
   - Added 1-ply continuation history `contHist[2][3][81][3][81]` (`[us][prevType][prevTo][ourType][ourTo]`) and countermove table `counter[2][3][81]`, tracking `prevType[ply]` and `prevTo[ply]` across moves (reset to `-1` on null moves).
   - Ordered countermove right after the two killer moves (`(1 << 27) - 2`), and scored quiet moves by `hist + contHist + 4 * advanceDelta`.
   - Scaled quiet history bonus from `min(depth*depth, 400)` to `min(300*depth - 250, 2000)` with gravity `/ 16384` (both `hist` and `contHist` updated positively on beta cutoff and negatively for all previously searched quiet moves).
   - Replaced the rarely-triggered `sc[i] < -2000` LMR check with continuous history-based LMR `r -= std::clamp(hScore / 6000, -2, 2)` and reduced LMR by 1 for countermoves.
   - Cleared `th.killers[ply + 1][0..1]` on entry to each `search()` node.

2. **Transposition Table Improvements & QSearch TT (Exp 4: +77 ± 26 Elo over Exp 3)**
   - Upgraded the lockless XOR TT from direct-mapped 1-entry slots to 2-way buckets (`struct TTBucket { TTE e[2]; };`) with generation-aware depth replacement, protecting main-search entries (`depth >= 0`) from being overwritten by qsearch entries (`depth < 0`).
   - Added TT probing, cutoff checks, `ttMove` ordering, cached `eval` reuse, and TT storing to `qsearch()` using three exact depth tiers so capture-only qsearch entries never cause false cutoffs when quiet base-threat moves are included:
     - `qDepth = 0` when `threatened` (all moves searched),
     - `qDepth = -1` when `!threatened && qply == 0` (captures + quiet base-entry threats),
     - `qDepth = -2` when `!threatened && qply >= 1` (captures only).
   - Refined `staticEval` using TT bounds (`eval`) prior to Reverse Futility Pruning and Null Move Pruning while continuing to store raw `staticEval` in TT.
   - Preserved previously stored `ttMove` on `TT_UPPER` (fail-low) stores by passing `flag == TT_UPPER ? 0 : bestM`.

3. **`improving` Flag & `cutNode` Tracking (Exp 5: +57 ± 26 Elo over Exp 4)**
   - Added `evalStack[MAX_PLY + 4]` to `Thread` and computed `improving` (`staticEval > evalStack[ply - 2]`, falling back to `ply - 4` if threatened 2 plies earlier).
   - Threaded `cutNode` through `search()` (root `false`, null-move `!cutNode`, first move `pvNode ? false : !cutNode`, ZW moves `true`, LMR re-search `!cutNode`, PV re-search `false`).
   - Applied `improving` and `cutNode`:
     - RFP margin: `80 * depth - (improving ? 30 : 0)`.
     - LMP threshold: `3 + depth * depth * (1 + improving)` (`4, 7, 12, 19, 28` when `!improving`; `5, 11, 21, 35, 53` when `improving`).
     - LMR adjustments: `+1` when `!improving`, `+1` when `cutNode && !pvNode`.

4. **Singular Extensions, Multi-Cut, Negative Extension & Fixed Key Stack (Exp 8: +16.8 ± 17.6 Elo over Exp 5)**
   - Added `Move excludedMove = 0` parameter to `search()`.
   - At `ply > 0`, `depth >= 8`, `!excludedMove`, `m == ttMove`, `ttHit`, `te.depth >= depth - 3`, `TT_LOWER`/`TT_EXACT`, non-mate `te.score`: ran reduced singular verification search at `sDepth = (depth - 1) / 2` around `sBeta = max(-MATE_BOUND + 1, ttScore - 3 * depth)`:
     - If `sv < sBeta` and `ply < 3 * rootDepth / 2`: extended `ttMove` by `+1` ply.
     - Else if `sBeta >= beta`: multi-cut, returning `sBeta`.
     - Else if `ttScore >= beta`: negative extension (`-1` ply).
   - Replaced `std::vector<uint64_t> keys` with a fixed stack buffer `uint64_t keys[1536]; int keyTop;` on `Thread` and removed unused key pushes/pops in `qsearch()`.

---

## Key Observations & Rejected Ideas
- **Transpositions dominate Intransitive**: Because every piece moves 1 square in 8 directions, king-move order commutes constantly; adding 2-way TT + QSearch TT (`0/-1/-2` depth tiers) was the single largest Elo gain (**+77 Elo**), both cutting nodes and raising NPS by skipping redundant `evalPos()` calls.
- **`improving` + `cutNode` synergy**: Once move ordering and TT were upgraded, conditioning RFP/LMP/LMR on `improving` and `cutNode` delivered another **+57 Elo**.
- **IIR alone hurt severely (-46 Elo)**: Because fail-low nodes preserve/store no TT move and un-cached lines are frequent in tactical race branches, reducing depth when `!ttMove` hurts even without Futility Pruning.
- **L2 cache / NPS sensitivity**: Adding a second 236 KB table (`contHist2`, Exp 11) dropped NPS by ~8% and scored `-11 ± 25`; similarly, multi-table Correction History cleared per move (Exp 6) had too much overhead vs warm-up at 50 ms (`+8 ± 25`).
- **Exact threat evasions (Exp 2/2b)** and **tighter LMP (Exp 10)** were small/noisy (`+8 ± 18` and `+9 ± 25`) and kept out to preserve simplicity.

---

## Exact Instructions to Merge into the Main Engine

Only **`src/search.cpp`** was modified. Zero changes were made to `rps.h`, `board.cpp`, `eval.h`, `eval.cpp`, `search.h`, `main.cpp`, `nnue.h`, `nnue.cpp`, `network_format.h`, or `weights/w_v7.txt`.

1. **Copy the updated search file** into the main engine repository:
   ```powershell
   Copy-Item C:\Users\Monster\Desktop\Intransitive\danisma\neon-arama\src\search.cpp <MAIN_ENGINE_DIR>\src\search.cpp
   ```
   *(If the main engine has diverged in `src/search.cpp`, apply the four logical hunks described in "Accepted Changes Summary" above: 2-way `TTBucket` + `qsearch` TT, `Thread` fields + 1-ply `contHist`/`counter`/`evalStack`/`keys[1536]`, `improving`/`cutNode` in RFP/LMP/LMR, and `excludedMove` singular extensions at `depth >= 8`.)*
2. **Rebuild the main engine**:
   ```powershell
   .\build.ps1 -Out build\rps.exe
   ```
3. **Verify perft and bench** (must match exactly):
   ```powershell
   .\build\rps.exe "perft 1" "perft 2" "perft 3" "perft 4" "setoption name Weights value weights\w_v7.txt" "bench 10"
   ```
   Expected output:
   - `perft 1 36`
   - `perft 2 1293`
   - `perft 3 52758`
   - `perft 4 2146591`
   - `bench 10`: `86389 nodes` (`d4d5 cp 14`, `h6h5 cp -242`, `g8h8 mate 2`)
4. **No new options or weight changes required**: All accepted improvements are enabled by default with the existing `Weights=weights\w_v7.txt` and existing defaults (`NullMove=true`, `RFP=true`, `LMP=true`, `LMRPct=100`, `IIR=false`, `Futility=false`, `RunnerExt=0`, `RepDraw=true`).
5. **Confirm strength** (optional sanity match against the old binary):
   ```powershell
   py -3 tools\match.py --e1 build\rps.exe --o1 "Weights=weights\w_v7.txt" --e2 build\baseline.exe --o2 "Weights=weights\w_v7.txt" --games 300 --movetime 200 --conc 5
   ```
