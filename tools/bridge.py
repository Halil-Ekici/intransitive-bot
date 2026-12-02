"""Local bridge: the in-page script asks this server for our engine's move.

usage: py -3 tools/bridge.py --engine build/rps.exe --port 8765 [--threads 4] [--weights w.txt]
POST /move  {"moves": ["c3b2", "f6e6", ...], "movetime": 1200}  -> {"best": "...", "score": "...", "depth": n}
POST /log   {...}  appends a JSON line to data/bridge_games.jsonl (game results reported by the page script)
Only listens on 127.0.0.1.
"""
import argparse
import json
import os
import subprocess
import threading
import time
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from rules import Pos  # noqa: E402
LOCK = threading.Lock()
ENGINE = None
LOGFILE = os.path.join(ROOT, "data", "bridge_games.jsonl")


class Engine:
    def __init__(self, path, opts):
        self.p = subprocess.Popen([path], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        for k, v in opts:
            self.send(f"setoption name {k} value {v}")

    def send(self, s):
        self.p.stdin.write(s + "\n")
        self.p.stdin.flush()

    def think(self, moves, movetime, fen=""):
        if moves is None:
            self.send(f"position fen {fen}")
        else:
            self.send("position startpos" + (" moves " + " ".join(moves) if moves else ""))
        self.send(f"go movetime {movetime}")
        info = ""
        while True:
            line = self.p.stdout.readline()
            if not line:
                raise RuntimeError("engine died")
            if line.startswith("info depth"):
                info = line.strip()
            if line.startswith("info string illegal"):
                print("WARNING", line.strip(), flush=True)
            if line.startswith("bestmove"):
                return line.split()[1], info


class H(BaseHTTPRequestHandler):
    def cors(self):
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.send_header("Access-Control-Allow-Private-Network", "true")

    def do_OPTIONS(self):
        self.send_response(204)
        self.cors()
        self.end_headers()

    def do_POST(self):
        n = int(self.headers.get("Content-Length", 0))
        body = json.loads(self.rfile.read(n) or b"{}")
        if self.path == "/move":
            moves = [m.lower() for m in body.get("moves", [])]
            fen = body.get("fen", "")
            # validate the parsed move list against the board read from the page
            try:
                p = Pos()
                for m in moves:
                    p.play(m)
                ok = (not fen) or p.fen().split()[:2] == fen.split()[:2]
            except Exception:
                ok = False
            if not ok:
                print("move list mismatch, using fen only", flush=True)
                moves = None
            mt = int(body.get("movetime", 1200))
            t0 = time.time()
            with LOCK:
                if body.get("newgame"):
                    ENGINE.send("newgame")
                best, info = ENGINE.think(moves, mt, fen)
            parts = info.split()
            score = " ".join(parts[parts.index("score") + 1: parts.index("score") + 3]) if "score" in parts else ""
            depth = int(parts[parts.index("depth") + 1]) if "depth" in parts else 0
            out = {"best": best, "score": score, "depth": depth, "ms": int((time.time() - t0) * 1000)}
            print(f"ply {len(moves or [])+1}: {best} {score} d{depth}", flush=True)
        elif self.path == "/log":
            with open(LOGFILE, "a", encoding="utf8") as fh:
                fh.write(json.dumps(body) + "\n")
            print("GAME", json.dumps(body)[:300], flush=True)
            out = {"ok": True}
        else:
            out = {"error": "unknown"}
        data = json.dumps(out).encode()
        self.send_response(200)
        self.cors()
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *a):
        pass


def main():
    global ENGINE
    ap = argparse.ArgumentParser()
    ap.add_argument("--engine", default=os.path.join(ROOT, "build", "rps.exe"))
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--threads", type=int, default=4)
    ap.add_argument("--hash", type=int, default=256)
    ap.add_argument("--weights", default="")
    a = ap.parse_args()
    opts = [("Threads", a.threads), ("Hash", a.hash)]
    if a.weights:
        opts.append(("Weights", a.weights))
    ENGINE = Engine(a.engine, opts)
    srv = ThreadingHTTPServer(("127.0.0.1", a.port), H)
    print(f"bridge on 127.0.0.1:{a.port} engine {a.engine}", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
