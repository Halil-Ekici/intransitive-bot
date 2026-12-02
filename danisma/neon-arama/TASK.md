# Task for Neon: search tuning with measured strength gain

This folder is your private copy of our Intransitive engine (rules: RULES.md). It already beats the website's
Fairy-Stockfish-based engine 13-3-4. Your goal: make the SEARCH stronger and PROVE each change with matches.

Setup:
- Build: `.\build.ps1 -Out build\cand.exe` (Zig clang via `py -3 -m ziglang c++`; no bits/stdc++.h).
- Baseline: `build\baseline.exe` with `setoption name Weights value weights\w_v7.txt`. Always pass the same Weights option to your candidate.
- Match: `py -3 tools\match.py --e1 build\cand.exe --o1 "Weights=weights\w_v7.txt" --e2 build\baseline.exe --o2 "Weights=weights\w_v7.txt" --games 600 --movetime 50 --conc 5`
  It prints W/D/L and Elo +- 95% interval. Use at most 5 concurrent games (another agent uses the rest of the CPU).
- Existing runtime options (setoption): NullMove, RFP, LMP, LMRPct, IIR, Futility, RunnerExt, Threads, Hash.

What we already measured (50 ms, do not repeat): IIR+Futility together -60; LMP off -65; null move off -12 (noise);
runner extension +9 (noise); ordering "base-threat" moves first + no LMR for them -45. Lesson: pruning quiet moves hurts
in this race game; quiet moves decide races.

Hard constraints:
- Work only inside this folder. Do NOT delete any file anywhere. Do not touch files outside this folder.
- Write `report.md` early and update it after every experiment (you may be cut off by usage limits).
- Keep perft from the start position identical (36, 1293, 52758, 2146591) after your changes.

Ideas (pick the most promising, one change per match, accept only if Elo lower bound > 0 or two matches agree):
- LMR strength (LMRPct 60/80/120), LMP thresholds, RFP margin, null-move reduction R, aspiration window size.
- Better move ordering: history/continuation history, countermove heuristic.
- Check-like extension tuning for "threatened" nodes (opponent can enter our base next move).
- Singular extension, correction history, qsearch improvements (which quiet "threat" moves to include).
- Time: the real use is ~1 s/move; confirm the best settings also hold at 200 ms with a 300-game match.

Deliverables: source changes in src/, `build\cand.exe` with the best settings as defaults, `report.md` with every
match result (raw W/D/L), what was kept, and exact instructions to merge into the main engine.
