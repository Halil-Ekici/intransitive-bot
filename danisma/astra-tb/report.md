# Endgame strength experiment

The independent endgame replication measured **+11.6 Elo** (opening-paired 95% interval **+6.8 to +16.4**). Of the 36 excess wins, 35 came from four-piece openings. Both ordinary-opening matches favored the candidate, with wider uncertainty.

| Match | Games | Candidate W/D/L | Paired Elo (95% interval) | Reached ≤4, including terminal | Reached ≤4 while live |
| --- | ---: | ---: | ---: | ---: | ---: |
| Ordinary, 50 ms | 600 | 268/99/233 | +20.3 [−5.4, +46.2] | 183 | 161 |
| Ordinary, 200 ms | 300 | 139/48/113 | +30.2 [−5.6, +66.6] | 98 | 84 |
| Endgame pilot, 50 ms | 216 | 88/44/84 | +6.4 [−2.4, +15.3] | 216 | 216 |
| Endgame replication, 50 ms | 1,080 | 456/204/420 | +11.6 [+6.8, +16.4] | 1,080 | 1,080 |

[Candidate executable](build/cand.exe) · [Generated table files](build/endgames/) · [Generator source](tools/tbgen.cpp) · [Merge and reproduction instructions](#merge-and-reproduce)

Raw game records: [ordinary 50 ms](build/match50.games), [ordinary 200 ms](build/match200.games), [endgame pilot](build/endgame50.games), [endgame replication](build/endgame_replication.games).

## Milestone 1 — scope and baseline

Read TASK.md. The reference is build/baseline.exe with weights/w_v7.txt. Perft targets are 36, 1293, 52758 and 2146591. Implementation, verification and matches are pending.

## Milestone 2 — solver design

The generator will solve material in increasing order. A table entry stores distance in plies. Odd distances are wins for the side to move, even distances are losses, and unresolved cycles are draws. The search will accept decisive results only when the terminal distance fits within the remaining quiet plies. Color reversal with 180-degree rotation, cyclic type renaming and diagonal reflection reduce disk size. Match move histories will be retained for independent endgame counts.

## Milestone 3 — generated tables and candidate build

Generated 25 files under build/endgames, totaling 816,662,450 bytes including headers. There are 2 two-piece, 6 three-piece, and 17 four-piece material classes after symmetry reduction. The largest reported distance is 65 plies. build/tbgen.log contains the per-class results. Built build/cand.exe, with probes at root, in search and in quiescence, plus a five/six-piece forced-base-entry lower bound. Start-position perft matched at all four depths: 36, 1293, 52758, 2146591. Independent distance tests and match results follow.

## Milestone 4 — independent validation and match protocol

All 37,926 legal two-piece placements/turns with Blue rock against each Red type agreed with a separate queue-based scalar retrograde solver. Cyclic type relabeling covers the other type pairs. Across every three/four-piece material multiset, 4,224 seeded parent positions agreed with minimax over 51,464 legal Python-referee moves, including 334 captures. Eight hand cases passed, covering immediate capture, a forced base race, immobilization, terminal priority and the clock boundary (build/verify_tb.log). Reproduce with `py -3 -B tools/verify_tb.py`.

The 600-game 50 ms match uses the supplied runner, seed 1, four random opening plies, both colors, one thread per engine and six games at a time. For additional endgame-specific evidence, use a fixed-seed paired match starting from two-, three-, and four-piece positions. Sample 12 per material count and side-to-move W/D/L bucket, using at least 9 plies to terminal for decisive positions, before observing any of those game results. This gives 108 openings and 216 games at 50 ms. Analyze the paired opening scores separately from the ordinary opening match.

### Opening protocol correction before endgame play

An exhaustive census found zero draws in both canonical two-piece tables. The proposed two-piece draw stratum was empty. Before playing any endgame match, reassigned its 12 places equally to wins and losses, for 18 each. The other two sizes retain 12 per W/D/L stratum. The total stays at 108 pairs of games and the sampling seed is 7222.

## Milestone 5 — 600 games at 50 ms

Candidate W/D/L **268/99/233**, score 52.92%, Elo +20 (runner 95% interval ±25). The 300 opening pairs give +20.3 Elo, paired 95% interval [-5.4, +46.2]. All 600 records replayed legally to the logged outcome. Of these, 183 reached four pieces or fewer including terminal positions (109/18/56), and 161 reached a live position with four pieces or fewer (99/18/44). The subset is selected by game trajectory. It is descriptive and cannot isolate the effect of the tables. Terminations: 492 base, 9 no pieces, 99 stagnation. Raw records: build/match50.games and build/match50.log.

The positive point estimate triggered the 300-game 200 ms confirmation. It uses seed 2 for a fresh opening draw and the same candidate, baseline, weights and worker count. The fixed 108-opening endgame file has SHA-256 994363F77881DFF50E6814F2986045EB3579D6D15F0BA7087BBB1C9648BDD03B.

## Merge and reproduce

1. For a main engine matching the supplied snapshot, copy `src/tablebase.h`, `src/tablebase.cpp`, `src/tb_format.h`, `src/main.cpp` and `src/search.cpp` into its `src` directory. If main has diverged, merge the `tablebase.h` include, startup `tbInit()` and the `tb` command from main.cpp. From search.cpp merge `distanceScore`, `raceInTwo`, `endgameCut`, the probe/clock ordering in both search routines, and terminal handling/DTM-preserving move selection at the top of `think`. The existing build script discovers the new .cpp automatically.
2. Copy `tools/tbgen.cpp`, `tools/verify_tb.py`, and `tools/tb_match_audit.py`. For the fixed-opening experiment, merge the optional `--openings` input from `tools/match.py`. Normal matches retain the original random-opening procedure. Keep the supplied baseline and `weights/w_v7.txt` for comparison.
3. From the engine root, copy the 25 `build/endgames/*.dtm` files into the identical relative directory, or run the generation commands below. The generator resumes by skipping completed files with the expected header and length. Launch the engine with the engine root as its working directory. Each mapped table is read-only and shared across processes. An absent table falls back to search.

```powershell
$localBuild = (Resolve-Path build).Path
$env:ZIG_GLOBAL_CACHE_DIR = Join-Path $localBuild 'zig-cache'
$env:ZIG_LOCAL_CACHE_DIR = Join-Path $localBuild 'zig-local'
$env:TEMP = Join-Path $localBuild 'tmp'
$env:TMP = $env:TEMP
$env:PYTHONDONTWRITEBYTECODE = '1'
[void][IO.Directory]::CreateDirectory($env:TEMP)
py -3 -B -m ziglang c++ -O3 -march=native -std=c++20 -DNDEBUG tools/tbgen.cpp src/board.cpp -o build/tbgen.exe
.\build\tbgen.exe 4
.\build.ps1 -Out build\cand.exe
.\build\cand.exe 'setoption name Weights value weights\w_v7.txt' 'perft 1' 'perft 2' 'perft 3' 'perft 4'
py -3 -B tools/verify_tb.py
```

The `tb` CLI prints distance in plies, 255 for a draw, or -1 if unavailable. Ordinary search and qsearch convert DTM to ±(30000 − root ply − distance). The root chooses a legal child preserving the result and distance. Retrograde initializes no-move losses at ply zero and direct base entry/final capture at ply one. Other captures consult the solved smaller class. Odd layers propagate the shortest forced win. Even layers require every legal move to lose and retain the longest resistance. Remaining cycles are draws.

The five/six-piece cutoff requires a runner two king moves from the opposing base, a legal intermediate square, and at least three quiet plies left. Enemy predators must be unable to take the runner there. The opponent must have no immediate base entry and no one-move way to occupy the runner's goal with an uncapturable piece. The runner then guarantees entry after any nonterminal reply. Search uses the result only as a lower bound for a beta cutoff since capture or immobilization could end the game sooner.

SHA-256 of tested files

| File | Hash |
| --- | --- |
| build/cand.exe | 5F210C7905BA4248D225476703435B8DC0CA49F0CE207B6EA4ABEA428E15F0D2 |
| build/baseline.exe | 5FC0DEC596DDFE2D4E9C895DC2405F32786394D3DDE798A5C084AC09F93975B9 |
| weights/w_v7.txt | 430545478CC872F6C8D04061F5D953BADE35E6D61EC4038CE6982D7D0623B815 |

For an ordinary match, run the following twice with `($games, $ms, $seed)` set to `(600, 50, 1)` and `(300, 200, 2)`. Use a fresh output name for each repeat. The runner appends game records.

```powershell
$games, $ms, $seed = 600, 50, 1
py -3 -B tools/match.py --e1 build/cand.exe --o1 'Weights=weights\w_v7.txt' --e2 build/baseline.exe --o2 'Weights=weights\w_v7.txt' --games $games --movetime $ms --conc 6 --seed $seed --pgn "build/repeat$ms.games"
py -3 -B tools/tb_match_audit.py --audit "build/repeat$ms.games"
```

For the targeted experiment, reuse `build/endgame_openings.fen`, or regenerate the same list under a fresh name with `py -3 -B tools/tb_match_audit.py --make-openings build/repeat_openings.fen`. Use `--games 216 --movetime 50 --conc 6 --openings build/endgame_openings.fen` and the same engines/weights. Audit the saved games with the same audit command.

### Exact move audit of the 50 ms ordinary match

Among moves actually played from live positions with at most four pieces, all 2,958 candidate moves preserved the exact outcome and the optimal decisive distance. The baseline surrendered six draws to losses in 2,924 scored moves and made another 46 moves that retained the outcome at a suboptimal distance. Every parent/child here had a clock-valid result. Counts describe played moves and are clustered within games. Reproduce with `py -3 -B tools/tb_match_audit.py --quality build/match50.games`.

### Table file integrity and deepest example

Read every delivered table, checked its format header and expected byte length, and scanned for the largest decisive byte. The maximum is 65. In `7P1/9/6r1p/9/2R6/9/9/9/9 r 0`, Red chooses `i3h4`; the engine reports mate 33, consistent with a 65-ply win. For a five-piece base race, `8p/9/r8/3S5/4R4/9/6P2/9/9 b 0` produces `g7h8`, mate 2 at depth 1. The collective table SHA-256 is `1699ad5403a3606b4091b2025339a03f17cf4c0e66d6cf5d362c27004221b167`, computed over each ASCII filename, a zero byte, and its full contents, in lexicographic filename order.

## Milestone 6 — 300 games at 200 ms

Candidate W/D/L **139/48/113**, score 54.33%, Elo +30 (runner 95% interval ±36). The paired estimate across 150 openings is +30.2 Elo with 95% interval [-5.6, +66.6]. All games replayed legally to the logged result. 98 reached at most four pieces including terminal positions (69/2/27), and 84 reached a live position at that material (63/2/19). Terminations were 247 base wins, 5 eliminations, and 48 stagnation draws. Raw records are build/match200.games and build/match200.log.

All 961 clock-scored candidate endgame moves preserved WDL and optimal decisive distance. Among 938 scored baseline moves, 3 turned draws into losses, and 23 retained the outcome at a suboptimal distance. One move per engine had an unavailable clock-aware comparison and is excluded.

## Milestone 7 — fixed endgame openings at 50 ms

Candidate W/D/L **88/44/84** in 216 games (runner Elo +6 ±42). The paired 95% interval was [-2.4, +15.3] Elo, centered on +6.4. All 216 games started at four pieces or fewer. Results by initial material were 36/0/36 (two), 24/24/24 (three) and 28/20/24 (four). Baseline surrendered four draws, and the candidate retained exact outcomes and optimal decisive distances on all 5,691 scored moves. Raw records are build/endgame50.games and build/endgame50.log.

Before any replication games, fixed a second endgame sample of 540 new pairs (1,080 games), seed 7223, excluding all original openings. Each size gets 180 openings: 90 two-piece wins and losses each, and 60 per W/D/L stratum at three and four pieces. Keep the same 9-ply minimum, zero starting clock, color swaps, 50 ms and six workers. Run to the fixed sample size and report separately, regardless of outcome. This follow-up addresses the pilot's wide paired interval.

## Milestone 8 — independent endgame replication and merge decision

The replication finished **456/204/420** (W/D/L), score 51.67%, in 1,080 games. Every game replayed to the recorded result. The candidate scored above half on 24 opening pairs, exactly half on 516, and below half on zero. The opening-paired estimate is **+11.59 Elo**, 95% interval **[+6.79, +16.38]**. The exact two-sided sign-flip test, swapping engine labels for a whole opening at a time, gives p = 0.0000001192. The runner's unpaired figure was +12 ±19. Swapping colors from the same solved position makes the paired analysis particularly informative here.

| Initial material | Games | Candidate W/D/L |
| --- | ---: | ---: |
| Two pieces | 360 | 180/0/180 |
| Three pieces | 360 | 121/119/120 |
| Four pieces | 360 | 155/85/120 |

The four-piece set accounted for 35 of the 36 excess wins. The theoretical W/D/L under perfect play from both sides of this entire paired set is 420/240/420. Candidate endgame decisions preserved exact WDL and optimal decisive distance on 27,416 scored moves. Baseline turned 33 draws into losses among 27,404 scored moves and took 154 further moves with the correct WDL but a suboptimal distance. The clock made 9 candidate and 11 baseline moves unscorable by this audit. All games started live in tablebase material. Endings were 761 base wins, 115 eliminations, and 204 stagnation draws.

The opening list `build/endgame_replication.fen` has SHA-256 9C63A1C9E58686248EFCD34248A7AC69C386B51911ED7E3131D2366925C64099. Raw games and progress are in `build/endgame_replication.games` and `build/endgame_replication.log`. To recreate the list under a fresh name, add `--seed 7223 --scale 5 --exclude build/endgame_openings.fen` to the sampling command. For the match use that list, 1,080 games, 50 ms, and six workers. To reproduce the statistics:

```powershell
py -3 -B tools/tb_match_audit.py --audit build/endgame_replication.games
py -3 -B tools/tb_match_audit.py --quality build/endgame_replication.games
py -3 -B tools/tb_match_audit.py --paired build/endgame_replication.games
py -3 -B tools/tb_match_audit.py --paired build/match50.games build/match200.games
```

**Decision.** Keep the tested candidate, 25 tables, generator, and five/six-piece race cutoff. The independent fixed-size endgame replication demonstrates a gain on the sampled endgames, concentrated at four pieces. Both ordinary-opening time controls also favored the candidate. Across their 900 games and 450 distinct openings, W/D/L was 407/147/346 (+23.58 Elo, descriptive opening-clustered 95% interval [+2.71, +44.63]). The 200 ms run was conditional on the first result being positive, so this combined figure is exploratory. Each ordinary match individually includes zero in its interval. All engine matches used one thread per engine. The optional Lazy SMP comparison was omitted.
