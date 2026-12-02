"""Small Python rules implementation (referee for matches). Mirrors RULES.md."""
START_FEN = "9/3RP4/2RPS4/1RPS5/1PS3sp1/5spr1/4spr2/4pr3/9 b 0"
BLUE, RED = 0, 1
BASE = {BLUE: 0, RED: 80}
TYPES = "RPS"
PREY = {0: 2, 1: 0, 2: 1}  # R beats S, P beats R, S beats P

NEI = []
for s in range(81):
    f, r = s % 9, s // 9
    lst = []
    for dr in (-1, 0, 1):
        for df in (-1, 0, 1):
            if dr == 0 and df == 0:
                continue
            nf, nr = f + df, r + dr
            if 0 <= nf < 9 and 0 <= nr < 9:
                lst.append(nr * 9 + nf)
    NEI.append(lst)


def sqname(s):
    return "abcdefghi"[s % 9] + str(s // 9 + 1)


def parse_sq(t):
    return (int(t[1]) - 1) * 9 + "abcdefghi".index(t[0])


class Pos:
    def __init__(self, fen=START_FEN):
        parts = fen.split()
        self.board = [None] * 81  # (color, type)
        r = 0
        for row in parts[0].split("/"):
            f = 0
            for ch in row:
                if ch.isdigit():
                    f += int(ch)
                else:
                    self.board[r * 9 + f] = (BLUE if ch.isupper() else RED, TYPES.index(ch.upper()))
                    f += 1
            r += 1
        self.stm = BLUE if parts[1] == "b" else RED
        self.rule = int(parts[2]) if len(parts) > 2 else 0

    def fen(self):
        rows = []
        for r in range(9):
            row, e = "", 0
            for f in range(9):
                v = self.board[r * 9 + f]
                if v is None:
                    e += 1
                    continue
                if e:
                    row += str(e)
                    e = 0
                ch = TYPES[v[1]]
                row += ch if v[0] == BLUE else ch.lower()
            if e:
                row += str(e)
            rows.append(row)
        return "/".join(rows) + (" b " if self.stm == BLUE else " r ") + str(self.rule)

    def moves(self):
        out = []
        us = self.stm
        for s in range(81):
            v = self.board[s]
            if v is None or v[0] != us:
                continue
            for d in NEI[s]:
                w = self.board[d]
                if w is None or (w[0] != us and PREY[v[1]] == w[1]):
                    out.append(sqname(s) + sqname(d))
        return out

    def play(self, mv):
        """Apply move string; returns (result, reason) where result in {None, 'blue', 'red', 'draw'}."""
        a, b = parse_sq(mv[:2]), parse_sq(mv[2:4])
        if mv not in self.moves():
            raise ValueError("illegal move " + mv + " in " + self.fen())
        piece = self.board[a]
        cap = self.board[b] is not None
        self.board[b] = piece
        self.board[a] = None
        mover = self.stm
        self.stm ^= 1
        name = "blue" if mover == BLUE else "red"
        if b == BASE[mover ^ 1]:
            return name, "base"
        if not any(v is not None and v[0] == self.stm for v in self.board):
            return name, "no_pieces"
        if not self.moves():
            return name, "no_legal_moves"
        self.rule = 0 if cap else self.rule + 1
        if self.rule >= 200:
            return "draw", "stagnation"
        return None, None
