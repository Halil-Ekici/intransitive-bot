# Intransitive strategy and engine evaluation

Rule source is `../girdi/RULES.md`. Blue moves first. Square distance is Chebyshev distance. Every certificate below uses the ordered terminal tests in the rules. Scores and opening plans are starting hypotheses unless supported by a proof or an enumeration.
## 1. Race theory

Write `D(u,v) = max(abs(Δfile), abs(Δrank))`, `g` for the enemy base, `h` for home, `food(T)` for the type T beats and `pred(T)` for the type that beats T. For a runner of type T the direct interactions are exhaustive.

| Runner | Can capture runner, or occupy a square it cannot enter | Can occupy a square it cannot enter, without capturing it | Runner can capture on entry, even on g |
|---|---|---|---|
| R | P | R | S |
| P | S | P | R |
| S | R | S | P |

Adjacency to a predator does not make a move illegal. A runner may enter an attacked base and win immediately. A same-type defender must occupy the actual square to block it. All types can race to h, and any enemy move can end the game by the ordinary terminal rules. With compulsory movement, reaching a blocking square and being able to *stay* there are different questions.

### A square-rule certificate for a crowded board

The following sufficient test certifies a win along a shortest route, allowing earlier wins by elimination or immobilization. It takes at most eight small layers for a single runner. A failed test is inconclusive. Let `d=D(x,g)>0`, `m=0` if the runner's side moves first and `m=1` otherwise. Arrival takes `L=2*d-1+m` plies. Assume the position is live, and freeze every friendly piece except the runner.

1. Require `L <= 200-clock`. Equality works because a base win precedes the draw. Require `D(y,h) > d-1+m` for every initial defender square y. This excludes even an unobstructed counter-race finishing first. If m=1, require every predator at y to have `D(y,x)>1` so the runner survives the first reply.
2. Start with frontier `F={x}`. At runner step k from 1 to d let `n=k-1+m`, the number of defender turns already available. Form `Z = neighbors(F) & ring(g,d-k) & ~frozenFriends`. The ring consists of squares at exactly the indicated distance.
3. Remove a target z from Z if any original same-type defender or predator at y has `D(y,z)<=n`. For `k<d`, also remove z if any original predator has `D(y,z)<=n+1`. Set `F=Z`. A nonempty final frontier certifies the win. For bitboards, precompute Chebyshev balls or dilate the defender-type masks by one king step with the center retained at each layer.

**Proof.** A defender with n turns moves at most n squares in this metric, even if assigned every team move. Thus a retained landing square is empty or holds capturable prey, and every nonfinal landing survives the next reply. The frontier records linked legal steps. Following any surviving route keeps a legal continuation, and the counter-race and clock bounds cover the other ways the game could end adversely. The proof deliberately grants all defenders their individual maximum reach simultaneously and lets them wait. Blockers, forced moves, captures that reset the clock, detours and adaptive route choices can all produce additional wins. Example with blue moving, blue R on g7 and lone red R on i9. Blue can play h8. The red guard must leave i9, cannot capture h8 and must then allow entry. A distance-only static blockade test misses this win.

### An exact cheap lookup for a genuinely lone attacker versus one defender

For the complete two-piece ending, build a table indexed by `(T, U, x, y, sideToMove)`, orienting the runner's goal to i9 by color exchange and 180° rotation if needed. At most `9*81*80*2 = 116,640` states before removing terminal/invalid starts. Clock-free transitions are king moves with the exact occupancy rules. Every capture in this ending takes the last enemy, so every continuing edge is quiet. For the exact question “can the runner force a win by ANY rule?”, use the recurrence below. For “can it force actual BASE ENTRY?”, mark only a runner base landing as success. A different terminal result, even a runner win by elimination, then fails that particular objective.

```
W[0] = empty                         # live states only
good(edge, j) = designated success if terminal, else child in W[j]
W[j+1] = states with at least one good(edge,j) on runner turn
         union states with every legal edge good(edge,j) on defender turn
H[state] = first j with state in W[j], or infinity
unstoppable(state, clock) = H[state] <= 200-clock
```

Process terminal edges by base, elimination, then immobilization, before considering the clock. Generate from live states with legal moves. Stop at j=200 or a fixed point. Retrograde predecessor lists with unresolved-child counts can implement the same layers. By induction W[j] is precisely the set from which the runner can force the designated success in at most j plies. The real clock enforces exactly that horizon since the only possible reset ends the game. Query cost is O(1). With zero opposing pieces the game already ended. Against multiple mobile defenders no independent per-defender distance comparison supplies this equivalence.

**Enumeration check.** I evaluated the recurrence for blue R against each red type. Each row covers 12,642 live placements with turn included: distinct squares, blue off i9, red off a1. In this ending immobilization is impossible before a capture because each piece has at least three neighbors and only one opponent. The other six type pairs follow by cyclic relabeling.

| Red type | States with forced blue base entry by 200 | Largest finite H for entry (plies) | States with forced blue win by any rule by 200 | Largest finite H for any win (plies) |
|---|---:|---:|---:|---:|
| R | 6,321 | 23 | 6,321 | 23 |
| P | 3,318 | 15 | 3,318 | 15 |
| S | 6,321 | 21 | 9,324 | 16 |

For blue R on g7 and red R on i9, the exact entry distance is 3 plies with blue to move and 8 with red to move. At clock 197 blue can therefore force entry if blue moves first. If red moves first, red can run out the remaining three plies. Against a red P on h9, a blue R on h8 wins immediately on its turn and can be captured immediately on red's turn.

### Several runners and defenders

Run the geometric certificate once per candidate with the others frozen. One success suffices. When the defense has the move, try every legal defense first and test the resulting position separately. If every reply already loses or admits a certificate, the attackers may choose *different* runners after different replies. Draws and defender wins refute this proof. Example with blue R on h9 and P on i8, red's only piece S on h8, i9 empty, red to move. Red can capture P, leaving R to enter. Red can occupy i9, where R captures it and wins. Every other legal move leaves an entry. With a red P on h8 instead, h8–i9 stops both immediate entries. Neither blue piece can capture P. This latter result concerns the next blue move only.

More generally use a bounded AND/OR search with all legal defensive replies, the real clock, and immediate ordered terminal tests. At attacker nodes take OR over legal moves. At defender nodes take AND. Returning “unproved” at the horizon makes a positive certificate sound. With all moves on both sides and failure at depth zero it answers the specified bounded reachability question exactly. Extending depth naively is expensive. A matching between runners and nearby defenders can be an evaluation hint, but a single move to the shared target can answer several threats, and the entire defending team has only one move per turn.


## 2. Base defense

There are three approach squares, b1, a2 and b2 at a1. At i9 they are h9, i8 and h8. An occupied base is physically sealed for as long as its guard remains there and the attacking side lacks the type that captures it. Capturing a successful invader on a later turn is impossible because the game has already ended.

| Surviving enemy types | Single guards individually immune on our base |
|---|---|
| R | R or P |
| P | P or S |
| S | S or R |
| R,P | P |
| P,S | S |
| S,R | R |
| R,P,S | none |

For **permanent occupation with a spare legal move elsewhere**, the minimum on-base guard count against any nonempty proper subset is one. An otherwise empty corner with no guards is reachable from the open board. Against no enemy pieces the defender has already won. Against all three types there is no single immune guard. This table is a material-only guarantee for the base-entry objective. A whole-game minimum needs the positions, turn and clock. In particular, a lone defender has no spare move, and a remote guard may be too late even with the ideal matchup.

**A second static seal.** Leave the base empty and occupy all three gates with immune defenders. No attacker can reach the base while those three remain. In the model with an empty base, guards confined to the gates, no guard movement and unrestricted attack from the exterior, three occupied gates are necessary. Each of the three squares has an independent approach from the exterior. A vulnerable gate can be taken by its predator, which then enters the empty base next turn if defenders remain stationary. With an occupied base and several guards, a vulnerable on-base guard can still be shielded by three immune gate guards, though one of those immune pieces alone on base would use less material.

**Which compact mixed formations hold?** For a fixed arrangement on the base and its three gates, the following static test handles mixed types more precisely. It assumes free access outside the four squares, the indicated enemy types can approach in any order, and the defense keeps the formation fixed. Start with the four squares marked by their actual guards. Flood empty squares from the exterior with king steps. Remove any guard adjacent to the reachable region whose predator is available, then flood again. Count an exterior square as reachable from the start. Report a breach when the base is reachable or its guard can be taken. On this corner the three gates are pairwise adjacent and each borders the exterior, so this reduces to:
    
* The base is sealed if it carries an immune guard.
* Otherwise it is sealed exactly when all three gates carry immune guards. An empty or erasable gate provides the staging square for the base guard's predator. If a different type opened the gate, it can withdraw to the exterior to clear it first.

This proves a classification under those staging assumptions. With all three attacking types present, no stationary formation on these four squares provides an unconditional physical seal. For a specific game, a distant predator may never arrive in time. Conversely, a P on base and a friendly R next to it do not prevent an enemy S from taking that P on the attacker's current turn. If the defender moves first, its R may instead capture the S on the approach. Use the reply test in section 5 to distinguish these cases.

**Passive play and the compulsory turn.** A seal can suffice to deny entry all the way to the draw, provided the defender has safe legal moves elsewhere, avoids immobilization and survives to the deadline. For a guarantee even at clock zero, give blue a P on a1 and a second P anywhere on the board, with only rocks left for red. Keep the first P fixed. Every square adjacent to the second P is empty or contains capturable prey except possibly a1, so it always has a legal move. Red cannot capture either P, enter a1 or immobilize blue. Each capture reduces finite material, so this policy guarantees blue a draw or an earlier win. Two pieces are minimal for this permanently stationed guard policy against rocks when blue must supply a turn. With blue's lone P on a1 and red's lone P on b2, blue to move early in the clock, blue must leave a1 and red wins on entry. To certify a longer hold, search the defender's safe spare moves and every attacking reply through the remaining clock, accounting for captures. A guard's ability to forbid entry and the team's ability to supply those spare turns are separate evaluation features.


## 3. Material and matchup

Begin with equal face values. Every type has the same moves and wins by the same base entry. The fourth starting paper is a count difference, with no rule granting P extra strength. Compute a side's material score M from its counts n and the enemy counts e. The following coefficients are tuning seeds in units of 1/100 of an average piece.

```
sat(k) = min(k,3)/3
M(n,e) = sum over T with n[T]>0 of
    n[T] * (100 + 9*sat(e[food(T)]) - 9*sat(e[pred(T)]))
    + 22 * (e[pred(T)] == 0)
    +  6 * (e[pred(T)] == 0) * min(n[T]-1,2)
    + 12 * (e[food(T)] > 0)
material = M(ours,theirs) - M(theirs,ours)
```

The last line inside the sum pays once per available counter-type with a target. Removing the last friendly scissors loses this coverage against enemy paper and gives enemy paper its immunity premium. An extra copy earns much less immunity premium than the first because preserving one uncapturable runner or guard often suffices. Threat density saturates since only one enemy can move per turn. Enemy-free predator counts imply **absolute capture immunity** for that type, since pieces never transform or reappear. Blocking, losing the base and compulsory movement remain possible.

For example, with one blue P, two red R and one red S, blue's P contributes `100+6-3+12=115`. With the last red S gone the same P contributes `100+6+22+12=140`. Other material changes, including the removal of the red S itself, enter through the full difference. A last predator stranded on the opposite edge still suppresses global immunity, but local reach and tempo belong in the positional terms. Precompute the per-type contribution for own count and the two relevant enemy counts, or update the six counts on captures. Antisymmetry gives zero material balance at the initial position.


## 4. Evaluation terms

Use the side-to-move perspective. Compute the following features for each side and subtract its opponent's values, with a positive sign for the side to move. Terminal values belong to search. Reserve ±30,000 for a win/loss, zero for a draw, and clamp the nonterminal estimate to ±8,000. The ranking gives implementation priority. Values below are initial weights, without self-play calibration.

Let `B[s,T]` be the six bitboards, `K(X)` their union of all eight king shifts (excluding a zero shift), and `A[s,T]=K(B[s,T])`. Mask shifts at files a/i before shifting and clip outputs to the low 81 bits. With 9 files the shift magnitudes are 1, 8, 9, 10. Precompute neighbor masks per square, base rings and the three gate bits. Cache occupancy, attack masks and counts per evaluation. Attack masks include occupied squares.

| Priority and feature | Initial score for one side | Computation |
|---|---|---|
| 1. Proven outcomes and unresolved base threats | Proven results use search bounds. For unresolved pressure, +65 for one current legal entry source and +20 for a second, capped at two. | For type T intersect its board with the enemy gates if the goal is empty or occupied by enemy food(T). Count sources. An immediate win on the move is resolved exactly, as is a proved fork. Use the pressure score at an unresolved frontier where the defender has the move. |
| 2. Material and type coverage | Use M from section 3, with baseline 100 per piece. | Six popcounts or incremental counts, then six table lookups for the balance. |
| 3. Race and initiative | For each side take its two best distinct runners. Score `5*max(0,15-L1) + 2*max(0,15-L2)`. A tempo near the front is worth 5 units, an entire runner move about 10. Missing runners contribute zero. | For a cheap estimate set `L=2*D(x,g)-1+m`, add 2 if all shortest forward steps are occupied by friends, enemy equals or predators, and add 2 for a currently uncapturable guard on g. Use ring masks to find forward steps. For more accuracy reverse-flood from g once per type through current empty or capturable squares, allowing each source as a final reverse step. This gives frozen-board path lengths. Substitute these for D and omit the two blocker penalties. Unreachable has zero race bonus. |
| 4. Vulnerable pieces and recaptures | For each attacked piece, −48 if no recapture, −17 if a recapture is available. Halve these penalties for the side able to move its threatened pieces now. Cap total at −85 per side. | Threatened T is `B[s,T] & A[enemy,pred(T)]`. The attacked square must lie in `A[s,pred(pred(T))]` for a friendly piece to capture the incoming predator. Classify with one mask intersection. The victim is removed and cannot itself be the recapturer. A recapture after base entry is too late. Quiescence resolves actual exchanges. |
| 5. Base guard and blockade | +30 for an immune on-base guard, +9 for a vulnerable one. +5 per immune occupied gate if the base lacks an immune guard. For each of the two leading opposing runners, +8 if it has no legal distance-reducing step, capped at +16. | Test guard and gate bits against type masks and global enemy counts. For each runner z, intersect `K({z})` with the next inner base ring and its type's destination mask. Charge the blockade bonus only if a defender occupies at least one of those forward squares. With the cheap race estimate, omit its +2 local blocker penalty when scoring this same blockade. |
| 6. Mobility and forced moves | +2 per distinct legal move up to 16, plus +1 per move from 17 to 32. With 1, 2 or 3 moves add −60, −32 or −15 respectively. Zero on turn is a terminal loss. | Destination mask for T is `empty OR B[enemy,food(T)]`. Sum popcounts for **each direction and type separately**, intersecting shifted sources with that mask. OR would collapse multiple moves to the same square. Scale the low-mobility penalty by 1/2 for the side currently off move. Its zero mobility is a pressure estimate (use −60) until it is actually its turn. |
| 7. Compulsory guard departure | −45 if an on-base guard is the only mobile piece and leaving permits immediate enemy entry on every legal move. | First test whether any non-guard source can move using reverse neighbor masks. In the rare guard-only case, try its at most eight moves. Ignore this heuristic if search has already resolved the resulting loss. |

For multiple equal-distance runners, prefer a legal forward step and then a safe one to break ties. A geometric path score estimates speed, while the certificate in section 1 proves a result. Do not add an extra initiative constant to the proposed race term. To tune, log feature differences at quiet positions, pair color-swapped games, and ablate mobility/blockade and race/guard together to expose overlapping credit. Keep the terminal logic and the certified bounds outside the fitted parameters.


## 5. Search specifics

**Terminal order.** After making a legal move, record whether it captured. Test opponent-base landing, opponent out of pieces, then opponent out of legal moves. Any success wins on this ply. Only then reset the counter on capture or increment it on a quiet move and draw at 200. A quiet base entry or immobilization at clock 199 still wins. Run these tests in the main search, quiescence and tactical proof routines. A cheap existence test for a legal move is any nonempty `A[s,T] & (empty | B[other,food(T)])`.

**(a) Null move.** Disable null-move pruning by default. Passing can keep the sole guard on base or preserve a blockade while every legal move loses. The two lone papers at a1/b2 in section 2 give an explicit failed pass assumption. A large mobility count by itself proves nothing about safe waiting moves. If using a null probe experimentally, disable it at least in base races, guard-only turns, immediate threats, sparse or low-mobility positions and clock-sensitive nodes. A hypothetical pass neither earns a legal ply toward a draw nor provides a proof. For a sound beta cutoff, verify a real legal move to the required depth and bound using sound pruning, with null disabled. In a proof search also verify reduced-depth LMR fail-lows at full depth when they could affect the proof. Order base entries, forced evasions, winning captures and threats early and exempt them from reductions. Keep exact proofs distinguishable from selective estimates in the TT.

**(b) Repetition and TT.** Repeating the board and the turn at clocks 16 and 20 creates different game states. Search both. Threefold, ancestor-as-draw and perpetual-check shortcuts give wrong scores here. Key score/bound entries by all six boards, side and the exact clock 0–199 (or verify the clock on probe). A board-only match can still suggest a legal hash move. Include search depth and bound type in normal TT validity checks. Distinguish restricted quiescence searches, including remaining quiet-threat budget if it affects the score. Normalize mate scores when storing/loading at different root plies. No repetition-history key is required. During quiet play the clock strictly increases; each reset strictly reduces material. Thus even the fully expanded rules tree terminates. A distance-to-win certificate of “at most L plies” supplies a mate-score **lower bound** for the winner, not an exact fastest-win score. An actual terminal move gives the exact one-ply result.

**(c) Quiescence.** Use this move selection with successively more expensive tests.

1. Recognize terminals and any legal win in one, including a quiet immobilizing move when available. At clock 199 classify every legal move's terminal outcome; quiet nonwinning moves can score a draw, and captures can continue. Preserve a real draw alternative. If the side has only one legal move, search it even when quiet, subject to the overall resource limit.
2. Detect an enemy base-entry threat by evaluating its legal entries on the current arrangement as if it could move. When under threat, suppress stand-pat and test **all** legal replies. Retain immediate wins/draws and every move leaving no enemy win in one. This includes moving onto one's own base, capturing a threatening runner and quiet blocks. If no reply survives, compute the forced loss from the terminal outcomes. The same exhaustive evasion logic works for any detected opponent win-in-one threat.
3. Otherwise search all captures and every legal base entry. Add quiet moves that leave the mover with an immediate legal entry on its next turn if unanswered. Generate cheaply from moves landing on a goal gate and verify on the updated board; a full post-move entry test also covers changes of occupancy. Include proven quiet tactics such as immobilization. Order captures by terminal result, last predator and recapture status before using material gain alone.
4. Bound chains of quiet threats/evasions, for example allow two initiating quiet threats per line. Never use exhaustion of that budget as evidence of a draw or a mate. At the limit still adjudicate real terminals, deadline results and immediate wins, then return a heuristic frontier score for unresolved lines. Ordinary stand-pat in a quiet position is also a heuristic in this compulsory-move game. In danger or at very low mobility, search a layer of all legal moves instead. Avoid stand-pat cutoffs in any search intended to certify a result.

**(d) Exact short tactical tests.** Cache a source mask for legal base entries, and treat two sources as a candidate fork. When the defender is on turn, the following pessimistic reply test proves a win within two plies for the threatening side:

```
for each legal defense r in the live position:
    q = apply_and_adjudicate(r)
    if r wins for the defender or draws: return unproved
    if attacker has no legal terminal win in one from q: return unproved
return proved
```

Checking only legal **base entries** in the last test certifies the narrower entry pattern and is particularly cheap. Checking every attacker move also detects elimination and immobilization. All replies matter, including a counter-entry at the far corner, capturing the last attacker, a quiet move reaching the deadline and interposing a guard on the common goal. A bare count of two threats cannot establish mate. Test section 1's h9/i8 example with each red guard type, and the reverse colors as well. On attacker turn, compose this test after each candidate threat to detect a forced win within three plies. Other cheap exact patterns are a legal capture of the last enemy, a quiet move that zeroes all enemy destination masks, and a table hit in the two-piece ending. Use a quick base/last-piece test ahead of expensive scans in PVS.


## 6. Opening considerations

I enumerated king steps from the supplied starting string, filtering friendly destinations and illegal type matchups after each move. There are **36 legal first moves**, all quiet (11 R, 14 P, 11 S). There are **1,293** legal two-ply lines and **52,758** three-ply lines. Red has no capture after any blue first move. After d4–e5, e3–f4 or its reflection c5–d6, red has 35 moves; after each other blue move it has 36. These counts use individual moves from particular sources, including moves sharing a destination.

Reflection across a1–i9 preserves the arrangement, types, goals and turn. Only c3–b2 and d4–e5 are fixed first moves, yielding **19** opening choices up to reflection, `(36+2)/2`. The color-swapping symmetry maps blue-to-move into red-to-move. It gives no equality between winning and losing values for the player who actually moves first. Strategy stealing would require a harmless spare move, which compulsory movement does not supply. The opening counts and plans below establish neither the sign nor the size of perfect-play first-move advantage.

* **Claim the center.** Blue S d4–e5 is the unique first move bringing a runner to distance 4 from i9. Its ideal route from there is e5–f6–g7–h8–i9. Red already has S on f6 and R on g7. The geometry confers contact and restricts a reply, but supplies no forced race. Red P g6–f5 or f7–e6 would allow this blue S an immediate capture. Red also has 33 replies after which blue has no capture at all. Examine whether displacing the f6 blocker actually improves the race before rewarding centralization.
* **Develop a counter-type.** Blue P d3–e4 (or c4–d5) places a predator of red's rocks behind the central front. Blue S e3–f4 (or c5–d6) advances on a flank and leaves d4 occupied. Compare these lines for safe forward squares, remaining legal replies and the location of the last local predator. P cannot take the red S obstructing the diagonal.
* **Budget the return trip.** Both bases start empty. Blue R c3–b2 brings a defender one move from a1 while increasing its distance to i9 from 6 to 7. Against an S raid this reserves an interception; against a P raid a rock placed on a1 can itself be captured. Compare the opponent's earliest arrival with the tempo cost of occupying the base before spending that move. Apply the same test to red after observing blue's first move.

For an empirical first-move estimate, search the 19 representatives to equal completed depths with symmetric evaluation. Record scores, bounds and principal variations. For playing-strength estimates use matched engines, reversed colors and reflected opening branches. Report first-player W/D/L and the search budget. Neither a shallow score nor an all-quiet first round demonstrates a solved opening.

