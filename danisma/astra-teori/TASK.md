# Task for Astra: strategy theory and evaluation design for "Intransitive"

We are building a near-perfect playing engine for "Intransitive", a 9x9 rock-paper-scissors race game.
Exact rules: `../girdi/RULES.md` (read it first; single source of truth). Summary: 10 pieces each (3 R, 4 P, 3 S),
all pieces move one square like a chess king, you capture only a piece your type beats (R>S>P>R), same types block each other,
you win by moving any piece onto the opponent's base corner (blue base a1, red base i9), or if the opponent has no pieces or
no legal move. 200 plies without capture = draw. No repetition draw. Perfect information.

The engine will be C++: bitboards (81 bits in unsigned __int128), negamax alpha-beta with iterative deepening, transposition
table, PVS, LMR, killers/history, quiescence. Later the evaluation will be tuned/trained from self-play, but we need a strong,
principled hand-crafted starting evaluation and correct search treatment of the game's special features.

Constraints: work only inside this folder. Do NOT delete any file. You may write and run small Python scripts here to check
claims (e.g. small exhaustive analyses), but keep it lightweight. Create `report.md` early and update it after each section,
because you may be interrupted by usage limits.

Please produce `report.md` with these sections, as concrete and quantitative as possible:

1. **Race theory.** A lone attacker of type T at Chebyshev distance d from the enemy base. Exactly which enemy pieces can stop it
   (capture it, or block it with pieces it cannot capture), and a precise, cheap-to-compute criterion for "unstoppable attacker"
   (analogous to the "square of the pawn" rule in chess), including who is to move. Then generalize to several attackers and
   several defenders (e.g. two attackers of different types vs one defender). Give the criteria as formulas/pseudocode.
2. **Base defense.** Which formations of defenders on/around the own base are impenetrable against which attacking material,
   and which are not. E.g. a paper sitting on the base can only be removed by scissors. What is the minimal guard for each
   attacker composition? Is passive defense ever fully sufficient?
3. **Material and matchup.** How should material be valued given the cycle? Is a piece's value dependent on how many of the
   piece types it beats/is beaten by remain on each side (e.g. if the opponent has no scissors left, my papers become nearly
   invulnerable)? Propose a formula.
4. **Evaluation terms.** A ranked list of evaluation features with suggested initial weights (centipawn-like scale, one
   average piece = 100), each with a fast bitboard computation recipe. Include race/tempo terms, safety of pieces (attacked by a
   piece that beats it and not defended... note: "defended" means recapture by a piece that beats the capturer), mobility,
   blockade, zugzwang/no-legal-move danger.
5. **Search specifics.** (a) Is null-move pruning safe given the "no legal moves = loss" rule? When to disable it.
   (b) How to treat repetitions in search given there is no repetition draw but a 200-ply no-capture draw.
   (c) Which moves belong in quiescence search (captures, moves into the enemy base, moves that create an immediate base threat?).
   (d) Any forced-win patterns that should be detected statically (e.g. two separate threats to enter the base next move).
6. **Opening considerations** from the symmetric start position: first-move advantage, typical plans.

Be rigorous: when you claim a criterion is exact, say why; when it is a heuristic, say so.
