# Task for Neon: independent rules oracle and perft test suite

You are helping build a strong game engine for "Intransitive", a 9x9 rock-paper-scissors king-move race game.
The exact rules are in `../girdi/RULES.md` (read it carefully first; it is the single source of truth).
Another engineer is writing a fast C++ engine from the same rules. Your job is an INDEPENDENT reference
implementation in plain Python, so that the two can be cross-checked. Do not look for or reuse any other code.

Hard constraints:
- Work only inside this folder (`danisma/neon-perft`). Do NOT delete any file, anywhere. Do not modify `../girdi`.
- Plain Python 3 standard library only (numpy is allowed but not needed). No pip installs.
- Create `report.md` early and update it after each step, so partial progress survives if you are interrupted.

Steps:
1. Write `rules_ref.py`: parse/emit position strings exactly as specified in RULES.md, generate legal moves,
   apply a move, and detect game end (base / no_pieces / no_legal_moves / stagnation at 200 plies) with the exact order in RULES.md.
   Move notation: `<from><to>`, e.g. `e3f4`.
2. Compute perft from the start position for depths 1, 2, 3, 4 (and 5 if it finishes in under ~10 minutes), using the
   perft convention at the bottom of RULES.md. Write the results to `perft_start.txt` (one line per depth: `depth count`).
3. Build `perft_suite.txt`: 40 positions reached by random playouts from the start position (fixed seed 12345), with the number
   of random plies spread between 4 and 120, so piece counts vary from 20 down to a few. Include at least 8 positions where the
   side to move has an immediate winning move into the enemy base, at least 4 positions where some pieces are standing on a base,
   and at least 3 positions with very few pieces (<= 4 total). For each position write one line:
   `<position string> ; <perft1> ; <perft2> ; <perft3>`
   Positions where the game is already over must not be included.
4. Build `results_suite.txt`: 30 positions + a move each, one per line: `<position string> ; <move> ; <result>` where result is
   one of `none`, `blue:base`, `red:base`, `blue:no_pieces`, `red:no_pieces`, `blue:no_legal_moves`, `red:no_legal_moves`, `draw:stagnation`
   (the result immediately after that move). Cover every result type at least twice (construct positions by hand if random play
   does not produce them; e.g. stagnation needs the third field = 199).
5. In `report.md`, list anything in RULES.md you found ambiguous and how you resolved it.

When done, print a short summary (counts for perft_start, number of lines in each file, any ambiguities).
