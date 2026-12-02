#include "eval.h"
#ifndef NO_FILES
#include <fstream>
#endif

int W[NF];
static BB RING[2][9];  // RING[c][d]: squares at Chebyshev distance d from BASE_SQ[c]
static bool ringInit = false;

static void initRings() {
    for (int c = 0; c < 2; c++)
        for (int d = 0; d < 9; d++) {
            RING[c][d] = 0;
            for (int s = 0; s < 81; s++)
                if (CHEB[s][BASE_SQ[c]] == d) RING[c][d] |= bit(s);
        }
    ringInit = true;
}

int pstIndex(int c, int s) {
    int rs = (c == BLUE) ? s : 80 - s;
    int f = rs % 9, r = rs / 9;
    if (f > r) std::swap(f, r);
    return r * (r + 1) / 2 + f;
}

void initDefaultWeights() {
    if (!ringInit) initRings();
    memset(W, 0, sizeof(W));
    W[F_MAT + 0] = W[F_MAT + 1] = W[F_MAT + 2] = 100;
    W[F_FOODSAT] = 3;
    W[F_PREDSAT] = -3;
    W[F_IMMUNE] = 22;
    W[F_IMMUNE_EXTRA] = 6;
    W[F_HASFOOD] = 12;
    static const int ADV[9] = {0, 150, 90, 55, 32, 18, 9, 4, 0};
    for (int t = 0; t < 3; t++)
        for (int s = 0; s < 81; s++)
            W[F_PST + t * 45 + pstIndex(BLUE, s)] = ADV[CHEB[s][80]];
    W[F_RACE] = 150;
    W[F_RACE_D] = 10;
    W[F_UNSTOP] = 30;
    W[F_RUN1] = 5;
    W[F_RUN2] = 2;
    W[F_VULN_STM_NOREC] = -24;
    W[F_VULN_STM_REC] = -8;
    W[F_VULN_OPP_NOREC] = 48;
    W[F_VULN_OPP_REC] = 17;
    W[F_GUARD_IMM] = 30;
    W[F_GUARD_VUL] = 9;
    W[F_GATE_IMM] = 5;
    W[F_MOB] = 2;
    W[F_MOB2] = 1;
    W[F_LOW1] = -60;
    W[F_LOW2] = -32;
    W[F_LOW3] = -15;
    W[F_TEMPO] = 10;
}

#ifndef NO_FILES
bool loadWeights(const std::string &path) {
    std::ifstream in(path);
    if (!in) return false;
    int v, i = 0;
    while (i < NF && in >> v) W[i++] = v;
    return i == NF;
}

bool saveWeights(const std::string &path) {
    std::ofstream out(path);
    if (!out) return false;
    for (int i = 0; i < NF; i++) out << W[i] << (i % 15 == 14 ? '\n' : ' ');
    out << "\n";
    return true;
}

#endif

template <typename Acc>
static void computeFeatures(const Position &p, Acc &acc) {
    if (!ringInit) initRings();
    const int us = p.stm;
    int cnt[2][3];
    BB att[2][3];  // squares attacked (king-adjacent) by pieces of color c type t
    for (int c = 0; c < 2; c++)
        for (int t = 0; t < 3; t++) {
            cnt[c][t] = popcnt(p.pc[c][t]);
            BB a = 0, bb = p.pc[c][t];
            while (bb) a |= KATT[poplsb(bb)];
            att[c][t] = a;
        }
    BB empty = ~(p.occ[0] | p.occ[1]);

    int bestArr[2] = {999, 999}, unstop[2] = {0, 0};
    for (int c = 0; c < 2; c++) {
        const int sgn = (c == us) ? 1 : -1, them = c ^ 1;
        const int g = enemyBase(c), m = (us == c) ? 0 : 1;
        // material
        for (int t = 0; t < 3; t++) {
            int n = cnt[c][t];
            if (!n) continue;
            int ef = cnt[them][prey(t)], ep = cnt[them][pred(t)];
            acc.add(F_MAT + t, sgn * n);
            acc.add(F_FOODSAT, sgn * n * std::min(ef, 3));
            acc.add(F_PREDSAT, sgn * n * std::min(ep, 3));
            if (ep == 0) { acc.add(F_IMMUNE, sgn); acc.add(F_IMMUNE_EXTRA, sgn * std::min(n - 1, 2)); }
            if (ef > 0) acc.add(F_HASFOOD, sgn);
        }
        // defenders' distance to our goal by type (for unstoppable race)
        int dmin[3] = {99, 99, 99};
        for (int t = 0; t < 3; t++) {
            BB bb = p.pc[them][t];
            while (bb) { int q = poplsb(bb); dmin[t] = std::min(dmin[t], CHEB[q][g]); }
        }
        int gv = p.sq[g];
        int L1 = 99, L2 = 99, mob = 0, vulnNo = 0, vulnRec = 0;
        for (int t = 0; t < 3; t++) {
            BB bb = p.pc[c][t];
            if (!bb) continue;
            BB dest = empty | p.pc[them][prey(t)];
            int dD = std::min(dmin[t], dmin[pred(t)]);
            bool guardBlocks = gv >= 0 && gv / 3 == them && (gv % 3 == t || gv % 3 == pred(t));
            BB threatened = bb & att[them][pred(t)];
            BB recap = att[c][prey(t)];
            while (bb) {
                int s = poplsb(bb);
                acc.add(F_PST + t * 45 + pstIndex(c, s), sgn);
                BB tg = KATT[s] & dest;
                mob += popcnt(tg);
                int D = CHEB[s][g];
                int L = 2 * D - 1 + m;
                if (D > 0 && !(KATT[s] & RING[them][D - 1] & dest)) L += 2;
                if (guardBlocks) L += 2;
                if (L < L1) { L2 = L1; L1 = L; } else if (L < L2) L2 = L;
                if (dD >= D + m) {
                    unstop[c]++;
                    bestArr[c] = std::min(bestArr[c], 2 * D - 1 + m);
                }
                if (threatened & bit(s)) {
                    if (recap & bit(s)) vulnRec++; else vulnNo++;
                }
            }
        }
        acc.add(F_RUN1, sgn * std::max(0, 15 - L1));
        acc.add(F_RUN2, sgn * std::max(0, 15 - L2));
        if (c == us) { acc.add(F_VULN_STM_NOREC, vulnNo); acc.add(F_VULN_STM_REC, vulnRec); }
        else { acc.add(F_VULN_OPP_NOREC, vulnNo); acc.add(F_VULN_OPP_REC, vulnRec); }
        // base guard
        int hb = BASE_SQ[c], hv = p.sq[hb];
        bool immGuard = false;
        if (hv >= 0 && hv / 3 == c) {
            if (cnt[them][pred(hv % 3)] == 0) { acc.add(F_GUARD_IMM, sgn); immGuard = true; }
            else acc.add(F_GUARD_VUL, sgn);
        }
        if (!immGuard) {
            int gates = 0;
            BB gb = KATT[hb] & p.occ[c];
            while (gb) { int q = poplsb(gb); if (cnt[them][pred(p.sq[q] % 3)] == 0) gates++; }
            acc.add(F_GATE_IMM, sgn * gates);
        }
        // mobility
        acc.add(F_MOB, sgn * std::min(mob, 16));
        acc.add(F_MOB2, sgn * std::max(0, std::min(mob - 16, 16)));
        if (mob == 1) acc.add(F_LOW1, sgn);
        else if (mob == 2) acc.add(F_LOW2, sgn);
        else if (mob == 3) acc.add(F_LOW3, sgn);
    }
    const int them = us ^ 1;
    acc.add(F_UNSTOP, unstop[us] - unstop[them]);
    if (bestArr[us] < 999 || bestArr[them] < 999) {
        bool usWins = bestArr[us] < bestArr[them];
        int arr = usWins ? bestArr[us] : bestArr[them];
        int d = (arr + 1) / 2;
        acc.add(F_RACE, usWins ? 1 : -1);
        acc.add(F_RACE_D, usWins ? (9 - d) : -(9 - d));
    }
    acc.add(F_TEMPO, 1);
}

struct EvalAcc { int v = 0; void add(int i, int x) { v += W[i] * x; } };
struct FeatAcc { float *x; void add(int i, int v) { x[i] += (float)v; } };

int evaluateRaw(const Position &p) {
    EvalAcc a;
    computeFeatures(p, a);
    return a.v;
}

int evaluate(const Position &p) {
    EvalAcc a;
    computeFeatures(p, a);
    int v = std::max(-8000, std::min(8000, a.v));
    if (p.rule > 140) v = v * (200 - p.rule) / 60;
    return v;
}

void extractFeatures(const Position &p, float *x) {
    for (int i = 0; i < NF; i++) x[i] = 0;
    FeatAcc a{x};
    computeFeatures(p, a);
}
