"""Cross-check the C++ engine (perft) and tools/rules.py (results) against Neon's independent suites."""
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rules import Pos  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ENGINE = os.path.join(ROOT, "build", "rps.exe")
SUITE = os.path.join(ROOT, "danisma", "neon-perft")


def engine_perft(fen, depth):
    out = subprocess.run([ENGINE, f"position fen {fen}", f"perft {depth}"], capture_output=True, text=True).stdout
    for line in out.splitlines():
        if line.startswith("perft"):
            return int(line.split()[2])
    raise RuntimeError(out)


def main():
    bad = 0
    n = 0
    for line in open(os.path.join(SUITE, "perft_suite.txt"), encoding="utf8"):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        parts = [x.strip() for x in line.split(";")]
        fen, exp = parts[0], [int(x) for x in parts[1:4]]
        for d in (1, 2, 3):
            got = engine_perft(fen, d)
            n += 1
            if got != exp[d - 1]:
                bad += 1
                print(f"PERFT MISMATCH d{d}: {fen} engine {got} neon {exp[d-1]}")
    print(f"perft checks {n}, mismatches {bad}")
    bad2 = 0
    m = 0
    for line in open(os.path.join(SUITE, "results_suite.txt"), encoding="utf8"):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        fen, mv, exp = [x.strip() for x in line.split(";")]
        p = Pos(fen)
        res, reason = p.play(mv)
        got = "none" if res is None else ("draw:stagnation" if res == "draw" else f"{res}:{reason}")
        m += 1
        if got != exp:
            bad2 += 1
            print(f"RESULT MISMATCH {fen} {mv}: ours {got} neon {exp}")
    print(f"result checks {m}, mismatches {bad2}")


if __name__ == "__main__":
    main()
