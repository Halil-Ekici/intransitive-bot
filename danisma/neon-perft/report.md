# Intransitive Independent Rules Oracle & Perft Report

Status: **Complete**.

## Environment
- Python: `3.14.6` (`C:\Users\Monster\AppData\Local\Python\pythoncore-3.14-64\python.exe`), standard library only.
- Rules source of truth: `../girdi/RULES.md` (read-only, unmodified).

## Completed Deliverables
- [x] `rules_ref.py`: Independent rules oracle (position parser/emitter, legal move generator, move application with exact game-end ordering, both naive reference `perft_naive` and optimized `perft` + `perft_divide`).
- [x] `perft_start.txt`: Start-position perft for depths 1–5 (5 lines).
- [x] `perft_suite.txt`: 40 non-terminal positions from deterministic random playouts (seed `12345`) with `perft(1)`, `perft(2)`, `perft(3)` (40 lines).
- [x] `results_suite.txt`: 30 `(position, move, result)` test cases covering all 8 result types at least 3 times each, including rule-precedence edge cases (30 lines).
- [x] `generate_suites.py`: Deterministic generator and cross-verifier for `perft_suite.txt` and `results_suite.txt`.
- [x] `report.md`: This report.

## Perft from Start Position (`perft_start.txt`)
Start position: `9/3RP4/2RPS4/1RPS5/1PS3sp1/5spr1/4spr2/4pr3/9 b 0`

| Depth | Node count | Verification |
|------:|-----------:|--------------|
| 1 | 36 | Hand-counted; `perft` == `perft_naive`; diagonal symmetry OK |
| 2 | 1293 | Hand-verified (`36 * 36 - 3` same-type S/s blocks at `d6`, `e5`, `f4`); `perft` == `perft_naive` |
| 3 | 52758 | `perft` == `perft_naive`; full 36-move diagonal symmetry OK |
| 4 | 2146591 | `perft` (0.25s) == `perft_naive` (10.63s); full 36-move diagonal symmetry OK |
| 5 | 93961519 | `perft` (9.89s); full 36-move root diagonal symmetry `(f, r) -> (r, f)` verified |

## Suites Summary

### `perft_suite.txt` (40 lines)
- All 40 positions are distinct, non-terminal (`static_game_over == "none"`), and legally reached from the start position in `4..120` plies using `random.Random(12345)` (400 uniform random playouts + 150 capture-biased random playouts).
- Plies range: `4..120`.
- Total piece counts range: `2..20` (smoothly spanning opening, midgame, and endgame).
- Sides to move: 18 blue, 22 red.
- Immediate winning move into enemy base: **10** positions (requirement: `>= 8`), including cases where capturing an enemy piece standing on its own base wins.
- Positions with at least one piece standing on a base: **12** positions (requirement: `>= 4`), including positions with pieces on blue's base `a1`, red's base `i9`, and both bases simultaneously.
- Positions with `<= 4` total pieces: **9** positions (requirement: `>= 3`), including 2-, 3-, and 4-piece endgames.
- Cross-verification: all `40 x 3 = 120` perft values were verified for exact equality between fast `perft` and naive `perft_naive`.

### `results_suite.txt` (30 lines)
All 30 pre-move positions are canonical, non-terminal before the move, and every move is validated as legal. Breakdown across all 8 result types (requirement: `>= 2` each):
- `none`: 6 (quiet start move, captures, moving onto own base `a1`/`i9`, capture at ply 199 resetting counter)
- `blue:base`: 4 (quiet onto `i9`, capture on `i9`, capture last enemy piece on `i9`, quiet onto `i9` at ply 199)
- `red:base`: 4 (quiet onto `a1`, capture on `a1`, capture last enemy piece on `a1`, quiet onto `a1` at ply 199)
- `blue:no_pieces`: 3 (all three RPS captures `R>s`, `P>r`, `S>p`, including at ply 199)
- `red:no_pieces`: 3 (all three RPS captures `r>S`, `s>P`, `p>R`, including at ply 199)
- `blue:no_legal_moves`: 3 (closing last escape square, stalemate at ply 199 taking precedence over stagnation, capturing only mobile enemy piece leaving another trapped by same-type pieces)
- `red:no_legal_moves`: 3 (closing last escape square, stalemate at ply 199 taking precedence over stagnation, capturing only mobile enemy piece leaving another trapped by same-type pieces on `a1`)
- `draw:stagnation`: 4 (blue/red quiet moves at ply 199, including moving onto own base at ply 199)

## Ambiguities in RULES.md and How They Were Resolved

`RULES.md` is unusually clear and concise; no major contradictions were found. The following minor edge cases and specification boundaries were identified and resolved as documented below so the C++ engine can match them identically:

1. **Stagnation counter update on moves ending the game via rules 1–3**:
   - *Wording*: Rules 1–3 check `base`, `no_pieces`, and `no_legal_moves`, then rule 4 says "Else update the counter: plies since last capture = 0 if this move captured, otherwise +1. If the counter reaches 200 plies -> draw ('stagnation')."
   - *Resolution*: `apply_move` always computes `new_plies = 0 if captured else prev + 1` in the returned `Position`, while the `>= 200` stagnation draw check is strictly gated behind rules 1–3. Thus a non-capturing move at `plies == 199` that lands on the enemy base or leaves the opponent with no legal moves resolves as `*:base` or `*:no_legal_moves`, never `draw:stagnation`. A capturing move at `plies == 199` resets the counter to `0` and never triggers stagnation.

2. **Exact precedence when multiple end conditions coincide**:
   - *Resolution*: Strictly follows `1. base > 2. no_pieces > 3. no_legal_moves > 4. stagnation`.
     - Capturing the opponent's last piece *on the opponent's base* returns `*:base` (rule 1), not `*:no_pieces` (rule 2).
     - Capturing the opponent's last piece elsewhere returns `*:no_pieces` (rule 2), not `*:no_legal_moves` (rule 3).
     - Moving onto one's *own* base (`a1` for blue, `i9` for red) does not trigger rule 1 (`base`).

3. **Perft behavior on terminal root positions and terminal depth-1 moves**:
   - *Wording*: `perft(pos, 0) = 1`; `perft(pos, d) = sum over legal moves m of perft(pos after m, d-1)`, where if the game ended after `m`, `perft(pos after m, d-1) = 1 if d-1 == 0 else 0`.
   - *Resolution*:
     - A game-ending move at depth 1 contributes `1` to `perft(pos, 1)`, and `0` to `perft(pos, d)` for all `d >= 2` (game-ending moves have no children).
     - If `perft` is invoked on a root position that is already statically terminal (piece already on enemy base, either side has 0 pieces, side to move has 0 legal moves, or `plies_since_capture >= 200`), it returns `1` for `depth == 0` and `0` for `depth >= 1`. (All positions in `perft_suite.txt` are strictly non-terminal.)

4. **Optional third field (plies since last capture) in position strings**:
   - *Wording*: "Optional third field: plies since last capture (integer, default 0)."
   - *Resolution*: `parse_position` accepts both 2-field and 3-field strings (defaulting to `0` when omitted). `format_position` always emits the 3-field canonical form (matching the start position example in `RULES.md`). Empty squares within each rank are always run-length encoded into maximal single digits `1..9`.

5. **Sampling low-piece positions (`<= 4`) from random playouts within 4–120 plies**:
   - *Observation*: Pure uniform random playouts on a 9×9 board rarely produce `<= 4` total pieces within 120 plies (across 1,000 uniform games with seed `12345`, the minimum total piece count observed was 12).
   - *Resolution*: To satisfy both "reached by random playouts from the start position (fixed seed 12345), with the number of random plies spread between 4 and 120" and "at least 3 positions with very few pieces (<= 4 total)", `generate_suites.py` runs 400 uniform random playouts followed by 150 capture-biased random playouts (all using the single `random.Random(12345)` RNG). Every position in `perft_suite.txt` is legally reached from the start position in 4–120 plies.
