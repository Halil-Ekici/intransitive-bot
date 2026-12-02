#include "rps.h"
#include <cctype>
#include <cstdlib>

BB KATT[81];
int CHEB[81][81];
uint64_t ZOB[2][3][81];
uint64_t ZSIDE;
const char *START_FEN = "9/3RP4/2RPS4/1RPS5/1PS3sp1/5spr1/4spr2/4pr3/9 b 0";

static uint64_t splitmix(uint64_t &x) {
    uint64_t z = (x += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

void initTables() {
    for (int s = 0; s < 81; s++) {
        int f = s % 9, r = s / 9;
        BB a = 0;
        for (int dr = -1; dr <= 1; dr++)
            for (int df = -1; df <= 1; df++) {
                if (!dr && !df) continue;
                int nf = f + df, nr = r + dr;
                if (nf < 0 || nf > 8 || nr < 0 || nr > 8) continue;
                a |= bit(nr * 9 + nf);
            }
        KATT[s] = a;
        for (int q = 0; q < 81; q++) {
            int f2 = q % 9, r2 = q / 9;
            CHEB[s][q] = std::max(std::abs(f - f2), std::abs(r - r2));
        }
    }
    uint64_t seed = 0x1234ABCDULL;
    for (int c = 0; c < 2; c++)
        for (int t = 0; t < 3; t++)
            for (int s = 0; s < 81; s++) ZOB[c][t][s] = splitmix(seed);
    ZSIDE = splitmix(seed);
}

std::string sqName(int s) {
    std::string r;
    r += char('a' + s % 9);
    r += char('1' + s / 9);
    return r;
}

std::string moveStr(Move m) {
    if (!m) return "0000";
    return sqName(mFrom(m)) + sqName(mTo(m));
}

void Position::clear() {
    memset(pc, 0, sizeof(pc));
    occ[0] = occ[1] = 0;
    memset(sq, -1, sizeof(sq));
    stm = BLUE;
    rule = 0;
    key = 0;
}

void Position::put(int s, int c, int t) {
    pc[c][t] |= bit(s);
    occ[c] |= bit(s);
    sq[s] = (int8_t)(c * 3 + t);
    key ^= ZOB[c][t][s];
}

static int typeOf(char ch) {
    switch (toupper(ch)) {
        case 'R': return ROCK;
        case 'P': return PAPER;
        case 'S': return SCISSORS;
    }
    return -1;
}

bool Position::setFen(const std::string &fen) {
    clear();
    std::string tok[3];
    {
        int k = 0;
        size_t i = 0;
        while (i < fen.size() && k < 3) {
            while (i < fen.size() && isspace((unsigned char)fen[i])) i++;
            size_t j = i;
            while (j < fen.size() && !isspace((unsigned char)fen[j])) j++;
            if (j > i) tok[k++] = fen.substr(i, j - i);
            i = j;
        }
    }
    std::string &board = tok[0], &side = tok[1], &ruleStr = tok[2];
    int r = 0, f = 0;
    for (char ch : board) {
        if (ch == '/') {
            if (f != 9) return false;
            r++; f = 0;
            continue;
        }
        if (isdigit((unsigned char)ch)) { f += ch - '0'; continue; }
        int t = typeOf(ch);
        if (t < 0 || f > 8 || r > 8) return false;
        put(r * 9 + f, isupper((unsigned char)ch) ? BLUE : RED, t);
        f++;
    }
    if (r != 8 || f != 9) return false;
    stm = (side == "r") ? RED : BLUE;
    if (stm == RED) key ^= ZSIDE;
    rule = ruleStr.empty() ? 0 : atoi(ruleStr.c_str());
    return true;
}

std::string Position::fen() const {
    static const char L[2][3] = {{'R', 'P', 'S'}, {'r', 'p', 's'}};
    std::string out;
    for (int r = 0; r < 9; r++) {
        int e = 0;
        for (int f = 0; f < 9; f++) {
            int v = sq[r * 9 + f];
            if (v < 0) { e++; continue; }
            if (e) { out += char('0' + e); e = 0; }
            out += L[v / 3][v % 3];
        }
        if (e) out += char('0' + e);
        if (r < 8) out += '/';
    }
    out += stm == BLUE ? " b " : " r ";
    out += std::to_string(rule);
    return out;
}

void Position::makeMove(Move m, Undo &u) {
    int from = mFrom(m), to = mTo(m);
    int v = sq[from];
    int c = v / 3, t = v % 3;
    u.captured = sq[to];
    u.rule = (int16_t)rule;
    u.key = key;
    if (u.captured >= 0) {
        int cc = u.captured / 3, ct = u.captured % 3;
        pc[cc][ct] ^= bit(to);
        occ[cc] ^= bit(to);
        key ^= ZOB[cc][ct][to];
        rule = 0;
    } else {
        rule++;
    }
    BB mv = bit(from) | bit(to);
    pc[c][t] ^= mv;
    occ[c] ^= mv;
    sq[from] = -1;
    sq[to] = (int8_t)v;
    key ^= ZOB[c][t][from] ^ ZOB[c][t][to] ^ ZSIDE;
    stm ^= 1;
}

void Position::unmakeMove(Move m, const Undo &u) {
    int from = mFrom(m), to = mTo(m);
    int v = sq[to];
    int c = v / 3, t = v % 3;
    BB mv = bit(from) | bit(to);
    pc[c][t] ^= mv;
    occ[c] ^= mv;
    sq[from] = (int8_t)v;
    sq[to] = u.captured;
    if (u.captured >= 0) {
        int cc = u.captured / 3, ct = u.captured % 3;
        pc[cc][ct] ^= bit(to);
        occ[cc] ^= bit(to);
    }
    rule = u.rule;
    key = u.key;
    stm ^= 1;
}

int Position::genMoves(Move *out) const {
    int us = stm, them = us ^ 1, n = 0;
    for (int t = 0; t < 3; t++) {
        BB bb = pc[us][t];
        if (!bb) continue;
        BB block = occ[us] | pc[them][t] | pc[them][pred(t)];
        while (bb) {
            int s = poplsb(bb);
            BB tg = KATT[s] & ~block;
            while (tg) out[n++] = mkMove(s, poplsb(tg));
        }
    }
    return n;
}

int Position::genCaptures(Move *out) const {
    int us = stm, them = us ^ 1, n = 0;
    for (int t = 0; t < 3; t++) {
        BB bb = pc[us][t];
        BB prey_ = pc[them][prey(t)];
        if (!bb || !prey_) continue;
        while (bb) {
            int s = poplsb(bb);
            BB tg = KATT[s] & prey_;
            while (tg) out[n++] = mkMove(s, poplsb(tg));
        }
    }
    return n;
}

bool Position::hasLegalMove() const {
    int us = stm, them = us ^ 1;
    for (int t = 0; t < 3; t++) {
        BB bb = pc[us][t];
        if (!bb) continue;
        BB block = occ[us] | pc[them][t] | pc[them][pred(t)];
        while (bb) {
            int s = poplsb(bb);
            if (KATT[s] & ~block) return true;
        }
    }
    return false;
}

BB Position::baseEnterers(int c) const {
    int b = enemyBase(c);
    int v = sq[b];
    if (v < 0) return KATT[b] & occ[c];
    if (v / 3 == c) return 0;  // own piece already on enemy base (game over position)
    return KATT[b] & pc[c][pred(v % 3)];
}

bool Position::canEnterBase(int c) const { return baseEnterers(c) != 0; }

Move Position::winningMove() const {
    BB e = baseEnterers(stm);
    if (!e) return 0;
    return mkMove(lsb(e), enemyBase(stm));
}

Move parseMove(const Position &p, const std::string &s) {
    Move list[128];
    int n = p.genMoves(list);
    for (int i = 0; i < n; i++)
        if (moveStr(list[i]) == s) return list[i];
    return 0;
}

int gameResultAfter(const Position &p, Move m, bool captured, std::string *reason) {
    int mover = p.stm ^ 1;
    if (mTo(m) == enemyBase(mover)) { if (reason) *reason = "base"; return 1; }
    if (p.count(p.stm) == 0) { if (reason) *reason = "no_pieces"; return 1; }
    if (!p.hasLegalMove()) { if (reason) *reason = "no_legal_moves"; return 1; }
    if (p.rule >= 200) { if (reason) *reason = "stagnation"; return 2; }
    (void)captured;
    return 0;
}
