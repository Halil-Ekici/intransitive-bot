"""Check the candidate through its CLI, with the Python referee as oracle."""
import collections
import itertools
import random
import subprocess
from rules import BASE, NEI, PREY, Pos

DRAW = 255
EXE = r"build\cand.exe"
WEIGHTS = r"setoption name Weights value weights\w_v7.txt"


def run(commands):
    result = subprocess.run([EXE], input="\n".join([WEIGHTS, *commands, "quit", ""]),
                            text=True, capture_output=True, check=True)
    if "cannot load weights" in result.stdout:
        raise ValueError(result.stdout)
    return result.stdout.splitlines()


def probes(fens):
    commands = [cmd for fen in fens for cmd in ("position fen " + fen, "tb")]
    values = [int(s.split()[1]) for s in run(commands) if s.startswith("tb ")]
    assert len(values) == len(fens)
    return values


def position(pieces, stm):
    p = Pos("9/9/9/9/9/9/9/9/9 b 0")
    p.stm = stm
    for s, color, t in pieces:
        p.board[s] = (color, t)
    return p


def exhaustive_pairs():
    # Queue-based scalar solver. No disk index, board symmetry or engine move
    # generation is shared with the bit-parallel construction.
    checked = 0
    for red_type in range(3):
        types = (0, red_type)
        states = [(a, b, c) for a in range(80) for b in range(1, 81) if a != b for c in (0, 1)]
        index = {state: i for i, state in enumerate(states)}
        parents = [[] for state in states]
        remaining = [0] * len(states)
        distance = [DRAW] * len(states)
        queue = collections.deque()
        for i, (a, b, c) in enumerate(states):
            start, other = (b, a) if c else (a, b)
            for dest in NEI[start]:
                if dest == other and PREY[types[c]] != types[c ^ 1]:
                    continue
                if dest == BASE[c ^ 1] or dest == other:
                    distance[i] = 1
                else:
                    state = (a, dest, 0) if c else (dest, b, 1)
                    parents[index[state]].append(i)
                remaining[i] += 1
            if distance[i] == 1:
                queue.append(i)
            assert remaining[i] > 0
        while queue:
            i = queue.popleft()
            for parent in parents[i]:
                if distance[parent] != DRAW:
                    continue
                if distance[i] % 2:
                    remaining[parent] -= 1
                    if remaining[parent]:
                        continue
                distance[parent] = distance[i] + 1
                queue.append(parent)
        fens = [position([(a, 0, 0), (b, 1, red_type)], c).fen() for a, b, c in states]
        actual = probes(fens)
        for f, expected, got in zip(fens, distance, actual):
            assert expected == got, (f, expected, got)
        checked += len(states)
    return checked


def sample_multimen():
    rng = random.Random(7221)
    count = edges = captures = 0
    for n in (3, 4):
        for ids in itertools.combinations_with_replacement(range(6), n):
            if ids[0] >= 3 or ids[-1] < 3:
                continue
            fens, cases = [], []
            for k in range(32):
                while True:
                    squares = rng.sample(range(81), n)
                    if all(s != BASE[(t//3)^1] for s, t in zip(squares, ids)):
                        break
                p = position([(s, t//3, t%3) for s, t in zip(squares, ids)], k % 2)
                root = p.fen()
                start = len(fens)
                fens.append(root)
                terminal = []
                for mv in p.moves():
                    child = Pos(root)
                    res, why = child.play(mv)
                    captures += sum(v is not None for v in child.board) < n
                    edges += 1
                    if res:
                        assert res != "draw"
                        terminal.append(0)
                    else:
                        fens.append(child.fen())
                cases.append((start, len(fens), terminal))
            values = probes(fens)
            for start, end, terminal in cases:
                children = values[start+1:end] + terminal
                assert -1 not in children
                losses = [d for d in children if d != DRAW and d % 2 == 0]
                expected = (1+min(losses) if losses else DRAW if DRAW in children
                            else 1+max(children) if children else 0)
                assert values[start] == expected, (fens[start], values[start], expected)
                count += 1
    return count, edges, captures


def examples():
    cases = [
        ("9/9/9/9/4Rs3/9/9/9/9 b 199", 1, "e5f5"),
        ("9/9/9/9/9/9/6R2/9/r8 b 0", 3, "g7h8"),
        ("9/9/9/9/9/9/6R2/9/r8 b 197", 3, "g7h8"),
        ("9/9/9/9/9/9/6R2/9/r8 b 198", -1, None),
        ("7Rr/8R/6R2/9/9/9/9/9/9 b 199", 1, "g3h2"),
        ("7Rr/7RR/9/9/9/9/9/9/9 r 200", 0, "0000"),
        ("9/9/9/9/4R4/9/9/7s1/9 r 200", DRAW, "0000"),
        ("9/9/9/9/4r4/9/9/9/8R r 200", 0, "0000"),
    ]
    for fen, distance, move in cases:
        lines = run(["position fen "+fen, "tb", "go depth 6"])
        assert "tb "+str(distance) in lines, (fen, lines)
        if move:
            assert "bestmove "+move in lines, (fen, lines)
        print(f"{fen} -> tb {distance}, {lines[-1]}")


if __name__ == "__main__":
    examples()
    print("Two-piece states independently solved and compared:", exhaustive_pairs(), flush=True)
    print("Three/four-piece parents, referee moves, captures checked:", sample_multimen())
