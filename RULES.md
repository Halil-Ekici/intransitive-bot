# Intransitive — exact rules (extracted from the game's own source, meaf.us/rps2, 2026-12-01)

## Board and notation
- 9x9 board. Files a..i (left to right), ranks 1..9 (bottom to top). Square "e5" = file e, rank 5.
- 0-based coordinates: f = file index (a=0..i=8), r = rank-1 (0..8). Square index sq = r*9 + f (a1=0, i1=8, a9=72, i9=80).
- Two players: **blue** (moves first) and **red**.
- Piece types: R (rock), P (paper), S (scissors). Types of all pieces are visible to both players (perfect information).
- **Bases**: blue's base is a1, red's base is i9. Both bases start empty.

## Start position (10 pieces per side: 3 R, 4 P, 3 S)
- Blue: R at b4 c3 d2; P at b5 c4 d3 e2; S at c5 d4 e3.
- Red: mirror of blue by (f, r) -> (8-r, 8-f):
  R at f8 g7 h6; P at e8 f7 g6 h5; S at e7 f6 g5.
- The start position is symmetric under the main-diagonal reflection (f, r) -> (r, f), which also maps each base to itself.

## Position string (our format, same layout as the site's internal one)
- Ranks listed from rank 1 to rank 9, separated by "/". Within a rank, files a..i.
- Uppercase = blue piece (R/P/S), lowercase = red piece (r/p/s), digit n = n empty squares.
- Then a space and side to move: "b" (blue) or "r" (red).
- Optional third field: plies since last capture (integer, default 0).
- Start position: `9/3RP4/2RPS4/1RPS5/1PS3sp1/5spr1/4spr2/4pr3/9 b 0`

## Moves
- On your turn you must move exactly one of your pieces exactly one square in any of the 8 directions (like a chess king).
- Target square empty: legal.
- Target square has your own piece: illegal.
- Target square has an enemy piece: legal only if your piece beats it, and then the enemy piece is captured (removed).
  Beats: R beats S, S beats P, P beats R. Same type never captures same type.
- Bases are ordinary squares for movement: anyone may stand on any base, including their own base.

## Game end (checked immediately after every move, in this order)
1. If the moved piece landed on the **opponent's base** (blue landing on i9, red landing on a1) -> the mover wins ("base").
   This includes capturing an enemy piece that was standing on that base.
2. Else if the opponent has **no pieces** left -> the mover wins ("no_pieces").
3. Else if the opponent has **no legal move** -> the mover wins ("no_legal_moves").
4. Else update the counter: plies since last capture = 0 if this move captured, otherwise +1.
   If the counter reaches **200** plies (100 moves each) -> draw ("stagnation").
- There is **no** draw by repetition. Repeated positions are allowed; only the 200-ply no-capture counter ends the game as a draw.
- (Online play also has clocks, resignation, draw offers; irrelevant for the engine.)

## Perft convention
- perft(pos, depth): number of leaf nodes of the legal move tree.
- A position where the game is over (by rules 1-4 after the last move) is a leaf: it counts 1 if depth reached, and it has no children if depth not yet reached (count 0 for deeper levels... see below).
- Convention used: perft(pos, 0) = 1. perft(pos, d) = sum over legal moves m of perft(pos after m, d-1), where if the game ended after m, perft(pos after m, d-1) = 1 if d-1 == 0 else 0.
