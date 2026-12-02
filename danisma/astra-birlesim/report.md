# Intransitive search and tablebase merge

**Release decision.** Keep [the merged engine](build/merged.exe). It met the requested acceptance criterion against Neon and showed a clear gain over baseline at 50 ms per move. The Neon interval includes zero, so the measured gain over Neon remains uncertain.

| Opponent | Games | Wins | Draws | Losses | Score | Elo | Opening-paired 95% interval | Raw records |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- |
| Neon | 600 | 267 | 107 | 226 | 53.42% | +23.78 | -0.68 to +48.47 | [Games](build/merged-vs-neon.games) / [Log](build/merged-vs-neon.log) |
| Baseline | 600 | 428 | 87 | 85 | 78.58% | +225.83 | +197.30 to +257.33 | [Games](build/merged-vs-baseline.games) / [Log](build/merged-vs-baseline.log) |

Each row uses the same 300 seed-1 openings after four random plies, played once per color. Both engines used one thread, 50 ms per move and weights/w_v7.txt. Ten games ran concurrently. The audit replayed all 1,200 games to the recorded result and verified both colors for every opening. The interval uses the sample standard deviation of the opening-pair mean scores, a 1.96 multiplier and conversion of the two score endpoints to Elo.

| Opponent | Base wins | Final captures | Stagnation draws | Runner Elo (95% margin) | Runtime |
| --- | ---: | ---: | ---: | ---: | ---: |
| Neon | 484 | 9 | 107 | +24 +/- 25 | 334 s |
| Baseline | 500 | 13 | 87 | +226 +/- 30 | 296 s |

## Source merge

Compared both source trees. Retained the tablebase-aware main.cpp and all three tablebase files. Combined Neon's two-way TT, qsearch depth tiers, quiet ordering, pruning and singular extensions with root, search and qsearch tablebase probes in src/search.cpp. Singular verification skips unrestricted tablebase and race cutoffs and excludes the nominated move from the immediate-win shortcut. Direct probes precede TT use. Parent search results use the existing ply-normalized mate-score conversion. At quiet clocks of 128 or higher the TT key also includes the clock, covering the supplied maximum DTM of 65 and the evaluation taper. Located all 25 expected table files, totaling 816,662,450 bytes.

Built build/merged.exe with the supplied Zig C++20 release script and workspace-local compiler caches.

## Verification

Ran py -3 -B tools/verify_merge.py against the release binary. Start-position perft at depths 1 through 4 was 36, 1,293, 52,758 and 2,146,591. All eight hand cases passed, including the previously documented 65-ply win (i3h4, mate 33), the five-piece race (g7h8, mate 2 at search depth 1), final capture, immobilization, terminal priority and quiet-clock boundaries. The deep position returned 65 at clock 135 and unavailable at 136. A seeded sample spanning all 25 material classes checked 600 parent values against minimax over 7,136 Python-referee legal children. All root best moves preserved the exact value and decisive distance (310 wins, 16 draws, 274 losses for the side to move).

An additional five-piece integration test passed with a cold and a warm TT. In `9/9/9/7Pr/8S/6R2/4p4/9/9 b 199` the referee adjudicated every quiet move a stagnation draw. The only capture, h4i4, resets the clock and leaves a four-piece DTM of 6 for the losing side. Search chose it at depths 1 and 4 and reported mate 4 at every iteration.

## Integrating and reproducing the release

1. For the supplied main engine, use the merged `src/search.cpp` and `src/main.cpp` together with `src/tablebase.cpp`, `src/tablebase.h` and `src/tb_format.h`. Other engine sources are identical across the supplied branches. On a diverged main.cpp, retain its other changes and bring over the tablebase include, startup tbInit() and the tb command. On a diverged search.cpp, use src_neon/search.cpp as the reference for the search changes, then apply the probe, excluded-move, root selection and clock-key changes in the merged file.
2. Place all 25 v1_*.dtm files in `build/endgames/` relative to the engine's working directory. Their collective SHA-256 matches the prior tablebase report, `1699ad5403a3606b4091b2025339a03f17cf4c0e66d6cf5d362c27004221b167` (lexically sorted ASCII filename, NUL byte, then file contents). The release executable SHA-256 is `5C880C4A90BF1642316C8C7DE15C29D432F5007443976AA5224C1E26FA6290C5`.
3. Run the following from the engine root. The build uses native CPU tuning. Rebuild for the target machine when appropriate.

```powershell
$localBuild = (Resolve-Path build).Path
$env:ZIG_GLOBAL_CACHE_DIR = Join-Path $localBuild 'zig-cache'
$env:ZIG_LOCAL_CACHE_DIR = Join-Path $localBuild 'zig-local'
$env:TEMP = Join-Path $localBuild 'tmp'
$env:TMP = $env:TEMP
$env:PYTHONDONTWRITEBYTECODE = '1'
[void][IO.Directory]::CreateDirectory($env:TEMP)
.\build.ps1 -Out build\merged.exe
py -3 -B tools\verify_merge.py
```

4. Reproduce a mandatory match with the command below, choosing neon or baseline for the opponent and a fresh game filename on every run. The supplied runner appends to the game file. The audit replays the moves and validates the opening pairs.

```powershell
$opponent = 'neon'
$gamesFile = "build\repeat-$opponent.games"
py -3 -B tools\match.py --e1 build\merged.exe --o1 'Weights=weights\w_v7.txt' --e2 "build\$opponent.exe" --o2 'Weights=weights\w_v7.txt' --games 600 --movetime 50 --conc 10 --seed 1 --pgn $gamesFile
py -3 -B tools\audit_merge_match.py $gamesFile --games 600 --seed 1
```

## Additional experiment protocol

The follow-up compares the existing Lazy SMP option at four threads against one thread on the same merged executable. The prespecified sample uses seed 3, 100 paired openings, 200 games, 50 ms per move and one concurrent game on the six-core i7-9750H. The four-thread engine has a larger CPU budget. The criterion for a positive result is an opening-paired 95% Elo lower bound above zero.

```powershell
$gamesFile = 'build\repeat-4t-vs-1t.games'
py -3 -B tools\match.py --e1 build\merged.exe --o1 'Weights=weights\w_v7.txt,Threads=4' --e2 build\merged.exe --o2 'Weights=weights\w_v7.txt,Threads=1' --games 200 --movetime 50 --conc 1 --seed 3 --pgn $gamesFile
py -3 -B tools\audit_merge_match.py $gamesFile --games 200 --seed 3
```

## Lazy SMP match

merged-4t-vs-1t.games: 200 legally replayed games, 100 complete opening pairs
W/D/L 118/36/46, score 68.0000%, Elo +130.94, paired 95% interval [+87.54, +178.66]
Endings {'base': 155, 'no_pieces': 9, 'stagnation': 36}
final +118 =36 -46  score 0.680 elo +131 (+-46)  reasons {'base': 155, 'stagnation': 36, 'no_pieces': 9}  1120s
