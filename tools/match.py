"""Engine-vs-engine match runner.

usage: py -3 tools/match.py --e1 build/new.exe --e2 build/old.exe --games 200 --movetime 100 --conc 5
Each opening is played twice with colors swapped. Prints W/D/L for e1 and an Elo estimate.
"""
import argparse
import math
import os
import random
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rules import Pos, START_FEN  # noqa: E402


class Engine:
    def __init__(self, path, opts):
        self.p = subprocess.Popen([path], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        for k, v in opts:
            self.send(f"setoption name {k} value {v}")
        self.send("isready")
        self.wait("readyok")

    def send(self, s):
        self.p.stdin.write(s + "\n")
        self.p.stdin.flush()

    def wait(self, prefix):
        while True:
            line = self.p.stdout.readline()
            if not line:
                raise RuntimeError("engine died")
            if line.startswith(prefix):
                return line.strip()

    def go(self, fen, moves, limit):
        cmd = f"position fen {fen}" + (" moves " + " ".join(moves) if moves else "")
        self.send(cmd)
        self.send("go " + limit)
        line = self.wait("bestmove")
        return line.split()[1]

    def close(self):
        try:
            self.send("quit")
            self.p.wait(timeout=5)
        except Exception:
            self.p.kill()


def make_openings(n, plies, seed):
    rng = random.Random(seed)
    seen, out = set(), []
    while len(out) < n:
        p = Pos(START_FEN)
        ok = True
        for _ in range(plies):
            ms = p.moves()
            m = rng.choice(ms)
            r, _ = p.play(m)
            if r:
                ok = False
                break
        f = p.fen()
        if ok and f not in seen:
            seen.add(f)
            out.append(f)
    return out


def play_game(e_blue, e_red, fen, limit, max_plies=1200):
    p = Pos(fen)
    moves = []
    engines = {0: e_blue, 1: e_red}
    for _ in range(max_plies):
        e = engines[p.stm]
        mv = e.go(fen, moves, limit)
        try:
            res, reason = p.play(mv)
        except ValueError:
            return ("red" if p.stm == 0 else "blue"), "illegal", moves + [mv]
        moves.append(mv)
        if res:
            return res, reason, moves
    return "draw", "maxplies", moves


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--e1", required=True)
    ap.add_argument("--e2", required=True)
    ap.add_argument("--o1", default="", help="options for e1: Name=Val,Name=Val")
    ap.add_argument("--o2", default="")
    ap.add_argument("--games", type=int, default=100)
    ap.add_argument("--movetime", type=int, default=100)
    ap.add_argument("--nodes", type=int, default=0)
    ap.add_argument("--depth", type=int, default=0)
    ap.add_argument("--conc", type=int, default=4)
    ap.add_argument("--plies", type=int, default=4, help="random opening plies")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--pgn", default="")
    a = ap.parse_args()

    def opts(s):
        return [tuple(kv.split("=", 1)) for kv in s.split(",") if kv]

    if a.nodes:
        limit = f"nodes {a.nodes}"
    elif a.depth:
        limit = f"depth {a.depth}"
    else:
        limit = f"movetime {a.movetime}"
    openings = make_openings((a.games + 1) // 2, a.plies, a.seed)
    jobs = []
    for i, f in enumerate(openings):
        jobs.append((f, True))
        jobs.append((f, False))
    jobs = jobs[: a.games]
    lock = threading.Lock()
    stats = {"w": 0, "d": 0, "l": 0, "reasons": {}}
    games_out = []
    idx = [0]

    def worker():
        e1 = Engine(a.e1, opts(a.o1))
        e2 = Engine(a.e2, opts(a.o2))
        while True:
            with lock:
                if idx[0] >= len(jobs):
                    break
                f, e1blue = jobs[idx[0]]
                idx[0] += 1
            e1.send("newgame")
            e2.send("newgame")
            if e1blue:
                res, reason, mv = play_game(e1, e2, f, limit)
            else:
                res, reason, mv = play_game(e2, e1, f, limit)
            with lock:
                if res == "draw":
                    stats["d"] += 1
                elif (res == "blue") == e1blue:
                    stats["w"] += 1
                else:
                    stats["l"] += 1
                stats["reasons"][reason] = stats["reasons"].get(reason, 0) + 1
                games_out.append((f, " ".join(mv), res, reason, e1blue))
                n = stats["w"] + stats["d"] + stats["l"]
                if n % 10 == 0 or n == len(jobs):
                    print(f"[{n}/{len(jobs)}] +{stats['w']} ={stats['d']} -{stats['l']}  {elo(stats)}", flush=True)
        e1.close()
        e2.close()

    t0 = time.time()
    ths = [threading.Thread(target=worker) for _ in range(a.conc)]
    for t in ths:
        t.start()
    for t in ths:
        t.join()
    print(f"final +{stats['w']} ={stats['d']} -{stats['l']}  {elo(stats)}  reasons {stats['reasons']}  {time.time()-t0:.0f}s")
    if a.pgn:
        with open(a.pgn, "a", encoding="utf8") as fh:
            for f, mv, res, reason, e1blue in games_out:
                fh.write(f"{f} | {mv} | {res} {reason} | e1={'blue' if e1blue else 'red'}\n")


def elo(s):
    n = s["w"] + s["d"] + s["l"]
    if n == 0:
        return ""
    score = (s["w"] + 0.5 * s["d"]) / n
    var = (s["w"] * (1 - score) ** 2 + s["d"] * (0.5 - score) ** 2 + s["l"] * (0 - score) ** 2) / n
    se = math.sqrt(var / n) if n > 1 else 0.5
    def e(x):
        x = min(max(x, 1e-4), 1 - 1e-4)
        return -400 * math.log10(1 / x - 1)
    return f"score {score:.3f} elo {e(score):+.0f} (+-{(e(min(score + 1.96 * se, 0.9999)) - e(max(score - 1.96 * se, 0.0001))) / 2:.0f})"


if __name__ == "__main__":
    main()
