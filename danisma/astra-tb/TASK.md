# Task for Astra: endgame tablebases + measured strength gain

This folder is your private copy of our Intransitive engine (rules: RULES.md). It already beats the website's
Fairy-Stockfish-based engine 13-3-4. Your goal: make it stronger in low-material endgames, and PROVE it with matches.

Setup:
- Build: `.\build.ps1 -Out build\cand.exe` (Zig clang via `py -3 -m ziglang c++`; no bits/stdc++.h).
- Baseline: `build\baseline.exe` with `setoption name Weights value weights\w_v7.txt`. Always pass the same Weights option to your candidate.
- Match: `py -3 tools\match.py --e1 build\cand.exe --o1 "Weights=weights\w_v7.txt" --e2 build\baseline.exe --o2 "Weights=weights\w_v7.txt" --games 600 --movetime 50 --conc 6`
  It prints W/D/L and Elo +- 95% interval. Use at most 6 concurrent games (another agent uses the rest of the CPU).
- Engine CLI: `build\cand.exe "position fen <fen>" "go movetime 1000"`, `perft N`, `bench 10`.

Hard constraints:
- Work only inside this folder. Do NOT delete any file anywhere. Do not touch files outside this folder.
- Write `report.md` early and update it after every milestone (you may be cut off by usage limits).
- Keep perft from the start position identical (36, 1293, 52758, 2146591) after your changes.

Work plan (adapt if you find something better, but measure everything):
1. Retrograde endgame tablebases for all material with <= 4 pieces total (both colors, any types), win/draw/loss with
   distance-to-win, ignoring the 200-ply clock (or handling it conservatively), using the exact terminal order of RULES.md
   (base entry, no pieces, no legal moves). Use the a1-i9 diagonal symmetry to halve size if useful. Generate to files in
   this folder (state the total size; keep it under ~2 GB) or compute on the fly at startup if fast.
2. Probe them in search (and qsearch) when total pieces <= 4: exact scores, mate-distance consistent with the engine's
   MATE scoring in search.cpp. Verify on hand-made positions that the engine plays the known wins.
3. Also add cheap exact knowledge for 5-6 piece positions if you can justify it (e.g. Astra-style race certificates).
4. Measure: 600-game match vs baseline at 50 ms; if positive, a second 300-game match at 200 ms (--conc 6).
   Note: tablebases only matter in games that reach few pieces; also report how many games reached <= 4 pieces.
5. Optional if time remains: verify Lazy SMP (`setoption name Threads value 4`) helps at fixed movetime vs 1 thread.

Deliverables: source changes in src/, `build\cand.exe`, tablebase files/generator, `report.md` with every match result
(raw W/D/L), what was kept, and exact instructions to merge into the main engine.
