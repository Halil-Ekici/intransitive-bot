"""Generate the prespecified endgame openings, or audit a saved match."""
import argparse
import collections
import math
import random
import statistics
from pathlib import Path

from rules import BASE, Pos
from verify_tb import DRAW, position, probes


def openings(destination, seed, scale, exclude):
    rng = random.Random(seed)
    selected = {}
    seen = set(Path(exclude).read_text(encoding="utf8").splitlines()) if exclude else set()
    for n in (2, 3, 4):
        # The exhaustive two-piece oracle found zero draws.
        quota = (18 if n == 2 else 12) * scale
        bins = {s: [] for s in ("WL" if n == 2 else "WDL")}
        while min(map(len, bins.values())) < quota:
            fens = []
            while len(fens) < 512:
                blue = rng.randrange(1, n)
                pieces = [(s, int(i >= blue), rng.randrange(3))
                          for i, s in enumerate(rng.sample(range(81), n))]
                if any(s == BASE[color ^ 1] for s, color, _ in pieces):
                    continue
                fens.append(position(pieces, rng.randrange(2)).fen())
            for f, d in zip(fens, probes(fens)):
                assert d >= 0
                if d < 9 or f in seen:
                    continue
                label = "D" if d == DRAW else "W" if d % 2 else "L"
                if label in bins and len(bins[label]) < quota:
                    bins[label].append(f)
                    seen.add(f)
        selected[n] = bins
    pool = [f for bins in selected.values() for bucket in bins.values() for f in bucket]
    rng.shuffle(pool)
    with open(destination, "x", encoding="utf8") as out:
        out.writelines(f+"\n" for f in pool)
    print(len(pool), "openings; equal counts by size; quota scale", scale, "seed", seed)


def audit(source):
    reached = collections.Counter()
    live = collections.Counter()
    total = collections.Counter()
    pairs = collections.defaultdict(dict)
    by_size = collections.defaultdict(collections.Counter)
    reasons = collections.Counter()
    for line in Path(source).read_text(encoding="utf8").splitlines():
        fen, moves, result, color = line.split(" | ")
        winner, why = result.split()
        e1 = color.split("=")[1]
        outcome = "D" if winner == "draw" else "W" if winner == e1 else "L"
        p = Pos(fen)
        count = sum(v is not None for v in p.board)
        initial = count
        live_four = count <= 4
        replay = None
        for mv in moves.split():
            assert replay is None, "continued after terminal"
            replay, end = p.play(mv)
            count = sum(v is not None for v in p.board)
            if count <= 4 and replay is None:
                live_four = True
        assert (replay, end) == (winner, why), (replay, end, winner, why)
        total[outcome] += 1
        reasons[why] += 1
        if count <= 4:
            reached[outcome] += 1
        if live_four:
            live[outcome] += 1
        assert e1 not in pairs[fen]
        pairs[fen][e1] = {"W": 1.0, "D": 0.5, "L": 0.0}[outcome]
        by_size[initial][outcome] += 1
    assert all(len(pair) == 2 for pair in pairs.values())
    scores = [sum(pair.values())/2 for pair in pairs.values()]
    mean = statistics.mean(scores)
    se = statistics.stdev(scores) / math.sqrt(len(scores))
    def elo(p):
        p = max(0.0001, min(0.9999, p))
        return 400 * math.log10(p/(1-p))
    def wdl(counter):
        return "/".join(str(counter[k]) for k in "WDL")
    print("Games", sum(total.values()), "W/D/L", wdl(total), "reasons", dict(reasons))
    print("Reached <=4 including terminal", sum(reached.values()), "W/D/L", wdl(reached))
    print("Reached <=4 before terminal", sum(live.values()), "W/D/L", wdl(live))
    print("By initial piece count", {n: wdl(c) for n, c in sorted(by_size.items())})
    print(f"Opening pairs {len(scores)}, score {mean:.4f}, Elo {elo(mean):+.1f}, "
          f"paired normal 95% interval [{elo(mean-1.96*se):+.1f}, {elo(mean+1.96*se):+.1f}]")


def paired(sources):
    # Group repeated openings when combining runs. One sign per opening flips
    # all its results together, including any repeats at another time control.
    groups = collections.defaultdict(list)
    for source in sources:
        for line in Path(source).read_text(encoding="utf8").splitlines():
            fen, _, result, side = line.split(" | ")
            winner = result.split()[0]
            v = 0 if winner == "draw" else 1 if winner == side.split("=")[1] else -1
            groups[fen].append(v)
    games = sum(map(len, groups.values()))
    net = sum(sum(g) for g in groups.values())
    score = 0.5 + net / (2 * games)
    se = math.sqrt(len(groups)/(len(groups)-1) * sum(
        (sum(g) - len(g)*net/games)**2 for g in groups.values())) / (2*games)
    def elo(p):
        return 400 * math.log10(p/(1-p))
    distribution = {0: 1}
    counts = collections.Counter()
    for group in groups.values():
        delta = sum(group)
        counts[(delta > 0) - (delta < 0)] += 1
        if not delta:
            continue
        next_dist = collections.Counter()
        for x, freq in distribution.items():
            next_dist[x + delta] += freq
            next_dist[x - delta] += freq
        distribution = next_dist
    p = sum(v for k, v in distribution.items() if abs(k) >= abs(net)) / sum(distribution.values())
    print(f"{games} games, {len(groups)} distinct openings; opening score above/equal/below half "
          f"{counts[1]}/{counts[0]}/{counts[-1]}")
    print(f"Score {score:.4f}, Elo {elo(score):+.2f}, opening-clustered 95% interval "
          f"[{elo(score-1.96*se):+.2f}, {elo(score+1.96*se):+.2f}], "
          f"two-sided paired sign-flip p={p:.6g}")


def quality(source):
    # Compare moves only when both parent and successor are exact with the
    # current clock. A terminal successor is scored directly by the referee.
    records, needed = [], set()
    for line in Path(source).read_text(encoding="utf8").splitlines():
        fen, moves, _, color = line.split(" | ")
        p = Pos(fen)
        e1 = int(color.endswith("red"))
        for move in moves.split():
            actor = "candidate" if p.stm == e1 else "baseline"
            small = sum(v is not None for v in p.board) <= 4
            parent = p.fen() if small else None
            result, _ = p.play(move)
            if small:
                child = p.fen() if result is None else None
                needed.add(parent)
                if child is not None:
                    needed.add(child)
                records.append((actor, parent, child, result))
    fens = sorted(needed)
    dtm = {}
    for i in range(0, len(fens), 8000):
        batch = fens[i:i+8000]
        dtm.update(zip(batch, probes(batch)))
    stats = collections.defaultdict(collections.Counter)
    for actor, parent, child, result in records:
        d = dtm[parent]
        next_d = dtm[child] if child is not None else DRAW if result == "draw" else 0
        counts = stats[actor]
        if d == -1 or next_d == -1:
            counts["unknown"] += 1
            continue
        def value(distance):
            return 0 if distance == DRAW else 1 if distance % 2 else -1
        before, after = value(d), -value(next_d)
        assert after <= before, (actor, parent, child, d, next_d)
        counts["scored"] += 1
        if after < before:
            counts["WDL drops"] += 1
            transition = {1: "W", 0: "D", -1: "L"}
            counts[transition[before]+"->"+transition[after]] += 1
        elif d != DRAW and d != next_d + 1:
            counts["same WDL, suboptimal distance"] += 1
    for actor in ("candidate", "baseline"):
        print(actor, dict(stats[actor]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    task = parser.add_mutually_exclusive_group(required=True)
    task.add_argument("--make-openings")
    task.add_argument("--audit")
    task.add_argument("--paired", nargs="+", help="paired score and exact opening sign-flip test")
    task.add_argument("--quality", help="audit exact four-piece move choices")
    parser.add_argument("--seed", type=int, default=7222)
    parser.add_argument("--scale", type=int, default=1)
    parser.add_argument("--exclude", help="omit the openings in this file when sampling")
    args = parser.parse_args()
    if args.make_openings:
        openings(args.make_openings, args.seed, args.scale, args.exclude)
    elif args.paired:
        paired(args.paired)
    elif args.quality:
        quality(args.quality)
    else:
        audit(args.audit)
