#include "search.h"
#include "tablebase.h"
#include "eval.h"
#include "nnue.h"
#include <chrono>
#ifndef NO_THREADS
#include <thread>
#endif
#include <cmath>
#include <cstdio>
#include <memory>

std::atomic<bool> g_stop{false};

// ---------------- transposition table (lockless xor, 2-way bucket) ----------------
struct TTE { std::atomic<uint64_t> k; std::atomic<uint64_t> d; };
struct TTBucket { TTE e[2]; };
enum { TT_NONE = 0, TT_UPPER = 1, TT_LOWER = 2, TT_EXACT = 3 };
static TTBucket *tt = nullptr;
static size_t ttCount = 0, ttMask = 0;
static uint8_t ttGen = 0;

void ttResize(size_t mb) {
    delete[] tt;
    size_t n = 1;
    while (n * 2 * sizeof(TTBucket) <= mb * 1024 * 1024) n *= 2;
    tt = new TTBucket[n];
    ttCount = n;
    ttMask = n - 1;
    ttClear();
}
void ttClear() {
    for (size_t i = 0; i < ttCount; i++) {
        for (int j = 0; j < 2; j++) {
            tt[i].e[j].k.store(0, std::memory_order_relaxed);
            tt[i].e[j].d.store(0, std::memory_order_relaxed);
        }
    }
}

struct TTData { Move move; int score; int eval; int depth; int flag; };

static inline uint64_t packTT(Move m, int score, int ev, int depth, int flag) {
    return (uint64_t)m | ((uint64_t)(uint16_t)(int16_t)score << 16) | ((uint64_t)(uint16_t)(int16_t)ev << 32) |
           ((uint64_t)(uint8_t)(int8_t)depth << 48) | ((uint64_t)(flag & 3) << 56) | ((uint64_t)(ttGen & 63) << 58);
}

static inline bool ttProbe(uint64_t key, TTData &out) {
    TTBucket &b = tt[key & ttMask];
    for (int i = 0; i < 2; i++) {
        uint64_t k = b.e[i].k.load(std::memory_order_relaxed);
        uint64_t d = b.e[i].d.load(std::memory_order_relaxed);
        if ((k ^ d) == key && d != 0) {
            out.move = (Move)(d & 0xFFFF);
            out.score = (int16_t)((d >> 16) & 0xFFFF);
            out.eval = (int16_t)((d >> 32) & 0xFFFF);
            out.depth = (int8_t)((d >> 48) & 0xFF);
            out.flag = (int)((d >> 56) & 3);
            return true;
        }
    }
    return false;
}

static inline void ttStore(uint64_t key, Move m, int score, int ev, int depth, int flag) {
    TTBucket &b = tt[key & ttMask];
    int curGen = ttGen & 63;
    int replaceIdx = 0;
    int worstScore = 1000000;
    for (int i = 0; i < 2; i++) {
        uint64_t k = b.e[i].k.load(std::memory_order_relaxed);
        uint64_t d = b.e[i].d.load(std::memory_order_relaxed);
        if ((k ^ d) == key && d != 0) {
            int oldDepth = (int8_t)((d >> 48) & 0xFF);
            int oldGen = (int)(d >> 58);
            if (!m) m = (Move)(d & 0xFFFF);
            if (oldGen != curGen || depth >= oldDepth || (depth >= 0 && (depth + 3 >= oldDepth || flag == TT_EXACT))) {
                uint64_t nd = packTT(m, score, ev, depth, flag);
                b.e[i].k.store(key ^ nd, std::memory_order_relaxed);
                b.e[i].d.store(nd, std::memory_order_relaxed);
            }
            return;
        }
        if (d == 0) { replaceIdx = i; worstScore = -1000000; continue; }
        int oldDepth = (int8_t)((d >> 48) & 0xFF);
        int oldGen = (int)(d >> 58);
        int sc = oldDepth - (oldGen != curGen ? 256 : 0);
        if (sc < worstScore) { worstScore = sc; replaceIdx = i; }
    }
    uint64_t d = b.e[replaceIdx].d.load(std::memory_order_relaxed);
    int oldDepth = (int8_t)((d >> 48) & 0xFF);
    int oldGen = (int)(d >> 58);
    bool canReplace = (d == 0 || oldGen != curGen ||
                       (depth >= 0 ? (depth + 3 >= oldDepth || flag == TT_EXACT) : (oldDepth < 0 && depth >= oldDepth)));
    if (canReplace) {
        uint64_t nd = packTT(m, score, ev, depth, flag);
        b.e[replaceIdx].k.store(key ^ nd, std::memory_order_relaxed);
        b.e[replaceIdx].d.store(nd, std::memory_order_relaxed);
    }
}

// Retain transpositions early in the game. Near stagnation, distance proofs
// and static evaluations depend on the remaining quiet plies.
static inline uint64_t ttKey(const Position &p) {
    return p.rule < 128 ? p.key : p.key ^ (uint64_t(p.rule) * 0x9E3779B97F4A7C15ULL);
}

static inline int scoreToTT(int s, int ply) {
    if (s >= MATE_BOUND) return s + ply;
    if (s <= -MATE_BOUND) return s - ply;
    return s;
}
static inline int scoreFromTT(int s, int ply) {
    if (s >= MATE_BOUND) return s - ply;
    if (s <= -MATE_BOUND) return s + ply;
    return s;
}

// ---------------- search thread ----------------
static int LMR[64][128];
static bool lmrInit = false;
static void initLMR() {
    for (int d = 0; d < 64; d++)
        for (int i = 0; i < 128; i++)
            LMR[d][i] = (d && i) ? (int)(0.75 + std::log((double)d) * std::log((double)i) / 2.25) : 0;
    lmrInit = true;
}

struct Thread {
    Position pos;
    Accumulator acc[MAX_PLY + 16];
    int accTop = 0;
    int id = 0;
    int64_t nodes = 0;
    Move killers[MAX_PLY + 4][2];
    int hist[2][81][81];
    int16_t contHist[2][3][81][3][81];  // [us][prevType][prevTo][ourType][ourTo]
    Move counter[2][3][81];             // [us][prevType][prevTo]
    int prevType[MAX_PLY + 4];
    int prevTo[MAX_PLY + 4];
    int evalStack[MAX_PLY + 4];
    uint64_t keys[1536];                // game history + path
    int keyTop = 0;
    Move pv[MAX_PLY + 2][MAX_PLY + 2];
    int pvLen[MAX_PLY + 2];
    int rootDepth = 0;
    Move bestMove = 0;
    int bestScore = 0;
    int completedDepth = 0;
    std::vector<Move> bestPv;
};

bool g_useNNUE = false;
bool g_nnueResidual = false;

static inline int evalPos(Thread &th) {
    if (!g_useNNUE) return evaluate(th.pos);
#ifdef NNUE_VERIFY
    { static int64_t chk = 0, bad = 0; Accumulator t; nnueRefresh(th.pos, t); chk++; if (memcmp(&t, &th.acc[th.accTop], sizeof t)) { if (bad++ < 5) printf("NNUE MISMATCH at ply-stack %d\n", th.accTop); } if ((chk & 0xFFFFF) == 0) printf("nnue verify %lld checks %lld bad\n", (long long)chk, (long long)bad); }
#endif
    int v = nnueEvaluate(th.acc[th.accTop], th.pos.stm);
    if (g_nnueResidual) v += evaluateRaw(th.pos);
    v = std::max(-8000, std::min(8000, v));
    if (th.pos.rule > 140) v = v * (200 - th.pos.rule) / 60;
    return v;
}

static inline void doMove(Thread &th, Move m, Undo &u) {
    if (g_useNNUE) {
        Accumulator &a = th.acc[th.accTop + 1];
        a = th.acc[th.accTop];
        int from = mFrom(m), to = mTo(m);
        int v = th.pos.sq[from], cap = th.pos.sq[to];
        nnueRemovePiece(a, v / 3, v % 3, from);
        if (cap >= 0) nnueRemovePiece(a, cap / 3, cap % 3, to);
        nnueAddPiece(a, v / 3, v % 3, to);
        th.accTop++;
    }
    th.pos.makeMove(m, u);
}

static inline void undoMove(Thread &th, Move m, Undo &u) {
    th.pos.unmakeMove(m, u);
    if (g_useNNUE) th.accTop--;
}

static std::chrono::steady_clock::time_point t0;
static Limits g_lim;
static int g_threads = 1;
bool g_useNull = true;
bool g_useIIR = false;
bool g_useFut = false;
bool g_useLMP = true;
bool g_useRFP = true;
int g_lmrPct = 100;
int g_runnerExt = 0;  // extend quiet moves landing within this distance of the enemy base (0 = off)
bool g_useRep = true;
static std::atomic<int64_t> g_nodesTotal{0};

void setThreads(int n) { g_threads = std::max(1, std::min(64, n)); }

static int64_t elapsedMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
}

static inline void checkTime(Thread &th) {
    if (th.id != 0) return;
    if (g_lim.infinite) return;
    if (g_lim.movetime && elapsedMs() >= g_lim.movetime) g_stop = true;
    if (g_lim.nodes && th.nodes * g_threads >= g_lim.nodes) g_stop = true;
}

static inline bool isRep(const Thread &th, uint64_t key, int rule) {
    int n = th.keyTop;
    int stop = std::max(0, n - rule);
    for (int i = n - 2; i >= stop; i -= 2)
        if (th.keys[i] == key) return true;
    return false;
}

// squares adjacent to enemy base from which piece type t could enter (given base occupant)
static inline bool typeCanEnter(const Position &p, int c, int t) {
    int b = enemyBase(c);
    int v = p.sq[b];
    if (v < 0) return true;
    if (v / 3 == c) return false;
    return pred(v % 3) == t;
}

static int distanceScore(int d, int ply) {
    if (d == TB_DRAW) return 0;
    return (d & 1) ? MATE - ply - d : -MATE + ply + d;
}

// A runner two steps from goal can force entry next turn if the intermediate
// square is safe and no uncapturable defender can occupy the goal in reply.
static bool raceInTwo(const Position &p) {
    int us = p.stm, them = us ^ 1, goal = enemyBase(us);
    if (p.rule > 197 || p.canEnterBase(them)) return false;
    for (int t = 0; t < 3; t++) {
        if (!typeCanEnter(p,us,t)) continue;
        BB blockers = p.pc[them][t] | p.pc[them][pred(t)];
        if (blockers & KATT[goal]) continue;
        BB runners = p.pc[us][t];
        while (runners) {
            int s = poplsb(runners);
            if (CHEB[s][goal] != 2) continue;
            // Leaving our base may expose it to a previously blocked entry.
            if (s == enemyBase(them)) continue;
            BB via = KATT[s] & KATT[goal] & ~(blockers | p.occ[us]);
            while (via) {
                int q = poplsb(via);
                if (!(KATT[q] & p.pc[them][pred(t)])) return true;
            }
        }
    }
    return false;
}

static inline bool endgameCut(const Position &p, int ply, int beta, int &score) {
    int n = popcnt(p.occ[0] | p.occ[1]);
    if (n <= 4) {
        int d = tbDistance(p);
        if (d < 0) return false;
        score = distanceScore(d,ply);
        return true;
    }
    // A lower bound: elimination or immobilization could win even sooner.
    score = MATE - ply - 3;
    return n <= 6 && score >= beta && raceInTwo(p);
}

static int qsearch(Thread &th, int alpha, int beta, int ply, int qply) {
    Position &p = th.pos;
    if ((++th.nodes & 2047) == 0) checkTime(th);
    if (g_stop) return 0;
    if (p.rule >= 200) return p.hasLegalMove() ? 0 : -(MATE - ply);
    int endScore;
    if (endgameCut(p, ply, beta, endScore)) return endScore;
    if (p.winningMove()) return MATE - ply - 1;
    if (ply >= MAX_PLY) return evalPos(th);

    bool pvNode = beta - alpha > 1;
    bool threatened = p.canEnterBase(p.stm ^ 1);
    int qDepth = threatened ? 0 : (qply == 0 ? -1 : -2);

    uint64_t key = ttKey(p);
    TTData te;
    bool ttHit = ttProbe(key, te);
    Move ttMove = ttHit ? te.move : 0;
    if (ttHit && !pvNode && te.depth >= qDepth && p.rule < 180) {
        int s = scoreFromTT(te.score, ply);
        if (te.flag == TT_EXACT || (te.flag == TT_LOWER && s >= beta) || (te.flag == TT_UPPER && s <= alpha))
            return s;
    }

    Move moves[160];
    int n, best, origAlpha = alpha;
    int rawEval = 0x7FFF;
    if (!threatened) {
        rawEval = (ttHit && te.eval > -INF + 1 && te.eval != 0x7FFF) ? te.eval : evalPos(th);
        int sp = rawEval;
        if (sp >= beta) {
            if (!ttHit) ttStore(key, 0, scoreToTT(sp, ply), rawEval, qDepth, TT_LOWER);
            return sp;
        }
        if (sp > alpha) alpha = sp;
        best = sp;
        n = p.genCaptures(moves);
        if (qply == 0) {
            // quiet moves that create a base-entry threat
            int us = p.stm, them = us ^ 1, b = enemyBase(us);
            BB adj = KATT[b];
            for (int t = 0; t < 3; t++) {
                if (!typeCanEnter(p, us, t)) continue;
                BB bb = p.pc[us][t] & ~adj;
                BB block = p.occ[us] | p.occ[them];
                while (bb) {
                    int s = poplsb(bb);
                    BB tg = KATT[s] & adj & ~block;
                    while (tg) moves[n++] = mkMove(s, poplsb(tg));
                }
            }
        }
    } else {
        n = p.genMoves(moves);
        if (n == 0) return -(MATE - ply);
        best = -INF;
    }
    // order: TT move, then captures of advanced pieces
    int sc[160];
    for (int i = 0; i < n; i++) {
        if (moves[i] == ttMove) { sc[i] = 10000; continue; }
        int to = mTo(moves[i]);
        int v = p.sq[to];
        if (v >= 0) {
            int cc = v / 3;
            sc[i] = 1000 - 10 * CHEB[to][enemyBase(cc)];
        } else sc[i] = 0;
    }
    Move bestM = 0;
    for (int i = 0; i < n; i++) {
        int bi = i;
        for (int j = i + 1; j < n; j++) if (sc[j] > sc[bi]) bi = j;
        std::swap(moves[i], moves[bi]); std::swap(sc[i], sc[bi]);
        Move m = moves[i];
        Undo u;
        doMove(th, m, u);
        int v = -qsearch(th, -beta, -alpha, ply + 1, qply + 1);
        undoMove(th, m, u);
        if (g_stop) return 0;
        if (v > best) {
            best = v;
            bestM = m;
            if (v > alpha) {
                alpha = v;
                if (v >= beta) break;
            }
        }
    }
    int flag = best >= beta ? TT_LOWER : (best > origAlpha ? TT_EXACT : TT_UPPER);
    ttStore(key, flag == TT_UPPER ? 0 : bestM, scoreToTT(best, ply), rawEval, qDepth, flag);
    return best;
}

static inline void updateHist(int &h, int bonus) {
    h += bonus - h * std::abs(bonus) / 16384;
}
static inline void updateHist16(int16_t &h, int bonus) {
    int v = h;
    v += bonus - v * std::abs(bonus) / 16384;
    h = (int16_t)v;
}

static int search(Thread &th, int alpha, int beta, int depth, int ply, bool nullOk, bool cutNode, Move excludedMove = 0) {
    Position &p = th.pos;
    bool pvNode = beta - alpha > 1;
    th.pvLen[ply] = ply;
    th.killers[ply + 1][0] = th.killers[ply + 1][1] = 0;
    if ((++th.nodes & 2047) == 0) checkTime(th);
    if (g_stop) return 0;

    if (p.rule >= 200) return p.hasLegalMove() ? 0 : -(MATE - ply);
    int endScore;
    // An unrestricted DTM or base race may require the excluded move.
    if (ply && !excludedMove && endgameCut(p, ply, beta, endScore)) return endScore;
    Move win = p.winningMove();
    if (win && win == excludedMove) {
        BB others = p.baseEnterers(p.stm) & ~bit(mFrom(win));
        win = others ? mkMove(lsb(others), enemyBase(p.stm)) : 0;
    }
    if (win) {
        if (ply == 0) { th.pv[0][0] = win; th.pvLen[0] = 1; }
        return MATE - ply - 1;
    }
    if (ply >= MAX_PLY) return evalPos(th);
    if (g_useRep && ply > 0 && isRep(th, p.key, p.rule)) return 0;

    if (ply > 0) {
        alpha = std::max(alpha, -(MATE - ply));
        beta = std::min(beta, MATE - ply - 1);
        if (alpha >= beta) return alpha;
    }

    bool threatened = p.canEnterBase(p.stm ^ 1);
    if (!excludedMove && threatened && ply < 2 * th.rootDepth + 4) depth++;
    if (depth <= 0) return qsearch(th, alpha, beta, ply, 0);

    uint64_t key = ttKey(p);
    TTData te;
    bool ttHit = !excludedMove && ttProbe(key, te);
    Move ttMove = ttHit ? te.move : 0;
    if (ttHit && !pvNode && te.depth >= depth && p.rule < 180) {
        int s = scoreFromTT(te.score, ply);
        if ((te.flag == TT_EXACT) || (te.flag == TT_LOWER && s >= beta) || (te.flag == TT_UPPER && s <= alpha))
            return s;
    }

    if (g_useIIR && !excludedMove && depth >= 4 && !ttMove) depth--;

    int staticEval;
    if (threatened) staticEval = -INF;
    else if (ttHit && te.eval > -INF + 1 && te.eval != 0x7FFF) staticEval = te.eval;
    else staticEval = evalPos(th);

    th.evalStack[ply] = staticEval;
    bool improving = !threatened && (
        (ply >= 2 && th.evalStack[ply - 2] != -INF) ? (staticEval > th.evalStack[ply - 2]) :
        (ply >= 4 && th.evalStack[ply - 4] != -INF) ? (staticEval > th.evalStack[ply - 4]) : false
    );

    int eval = staticEval;
    if (ttHit && !threatened && std::abs(te.score) < MATE_BOUND) {
        int ttScore = scoreFromTT(te.score, ply);
        if (te.flag == TT_EXACT || (te.flag == TT_LOWER && ttScore > eval) || (te.flag == TT_UPPER && ttScore < eval))
            eval = ttScore;
    }

    // reverse futility pruning
    int rfpMargin = 80 * depth - (improving ? 30 : 0);
    if (g_useRFP && !excludedMove && !pvNode && !threatened && depth <= 6 && std::abs(beta) < MATE_BOUND && eval - rfpMargin >= beta)
        return eval;

    // null move pruning
    if (g_useNull && !excludedMove && !pvNode && !threatened && nullOk && depth >= 3 && eval >= beta && std::abs(beta) < MATE_BOUND &&
        p.count(p.stm) >= 3 && p.rule < 190) {
        int R = 3 + depth / 4 + std::min(2, (eval - beta) / 150);
        p.stm ^= 1; p.key ^= ZSIDE; p.rule++;
        th.keys[th.keyTop++] = p.key;
        th.prevType[ply + 1] = -1;
        th.prevTo[ply + 1] = -1;
        int v = -search(th, -beta, -beta + 1, depth - 1 - R, ply + 1, false, !cutNode);
        th.keyTop--;
        p.stm ^= 1; p.key ^= ZSIDE; p.rule--;
        if (g_stop) return 0;
        if (v >= beta) return v >= MATE_BOUND ? beta : v;
    }

    Move moves[160];
    int n = p.genMoves(moves);
    if (n == 0) return -(MATE - ply);

    int us = p.stm;
    int pType = th.prevType[ply], pTo = th.prevTo[ply];
    bool hasPrev = (pType >= 0);
    Move cm = hasPrev ? th.counter[us][pType][pTo] : 0;
    int16_t (*ch)[81] = hasPrev ? th.contHist[us][pType][pTo] : nullptr;

    int sc[160];
    for (int i = 0; i < n; i++) {
        Move m = moves[i];
        int to = mTo(m), from = mFrom(m);
        if (m == ttMove) sc[i] = 1 << 30;
        else if (p.sq[to] >= 0) sc[i] = (1 << 28) + 1000 - 10 * CHEB[to][enemyBase(us ^ 1)];
        else if (m == th.killers[ply][0]) sc[i] = (1 << 27);
        else if (m == th.killers[ply][1]) sc[i] = (1 << 27) - 1;
        else if (m == cm) sc[i] = (1 << 27) - 2;
        else {
            int mt = p.sq[from] % 3;
            sc[i] = th.hist[us][from][to] + (ch ? (int)ch[mt][to] : 0) + 4 * (CHEB[from][enemyBase(us)] - CHEB[to][enemyBase(us)]);
        }
    }

    int best = -INF, origAlpha = alpha;
    Move bestM = 0;
    Move quiets[160];
    int nq = 0, movesSearched = 0;
    int lmpLimit = 3 + depth * depth * (1 + improving);
    for (int i = 0; i < n; i++) {
        int bi = i;
        for (int j = i + 1; j < n; j++) if (sc[j] > sc[bi]) bi = j;
        std::swap(moves[i], moves[bi]); std::swap(sc[i], sc[bi]);
        Move m = moves[i];
        if (m == excludedMove) continue;
        int from = mFrom(m), to = mTo(m);
        int mType = p.sq[from] % 3;
        bool cap = p.sq[to] >= 0;
        bool killer = (m == th.killers[ply][0] || m == th.killers[ply][1] || m == cm);

        // futility pruning of quiet moves
        if (g_useFut && !pvNode && !threatened && !cap && best > -MATE_BOUND && depth <= 3 && staticEval + 100 + 120 * depth <= alpha)
            continue;
        // late move pruning
        if (g_useLMP && !pvNode && !threatened && !cap && best > -MATE_BOUND && depth <= 5 && nq >= lmpLimit)
            continue;

        int ext = 0;
        if (!excludedMove && ply > 0 && m == ttMove && depth >= 8 &&
            ttHit && std::abs(te.score) < MATE_BOUND &&
            (te.flag == TT_LOWER || te.flag == TT_EXACT) && te.depth >= depth - 3) {
            int ttScore = scoreFromTT(te.score, ply);
            int sBeta = std::max(-MATE_BOUND + 1, ttScore - 3 * depth);
            int sDepth = (depth - 1) / 2;
            int sv = search(th, sBeta - 1, sBeta, sDepth, ply, false, cutNode, m);
            if (g_stop) return 0;
            if (sv < sBeta) {
                if (ply < th.rootDepth * 3 / 2) ext = 1;
            } else if (sBeta >= beta) {
                return sBeta;
            } else if (ttScore >= beta) {
                ext = -1;
            }
        }

        int hScore = cap ? 0 : (th.hist[us][from][to] + (ch ? (int)ch[mType][to] : 0));

        Undo u;
        doMove(th, m, u);
        th.keys[th.keyTop++] = p.key;
        th.prevType[ply + 1] = mType;
        th.prevTo[ply + 1] = to;
        int newDepth = depth - 1 + ext;
        if (g_runnerExt && !cap && ply < 2 * th.rootDepth && CHEB[to][enemyBase(us)] <= g_runnerExt && CHEB[to][enemyBase(us)] < CHEB[from][enemyBase(us)]) newDepth++;
        int v;
        if (movesSearched == 0) {
            v = -search(th, -beta, -alpha, newDepth, ply + 1, true, pvNode ? false : !cutNode);
        } else {
            int r = 0;
            if (depth >= 3 && !cap && !threatened && movesSearched >= 2) {
                r = LMR[std::min(depth, 63)][std::min(movesSearched, 127)] * g_lmrPct / 100;
                if (pvNode) r--;
                if (killer) r--;
                if (!improving) r++;
                if (cutNode && !pvNode) r++;
                r -= std::clamp(hScore / 6000, -2, 2);
                r = std::max(0, std::min(r, newDepth - 1));
            }
            v = -search(th, -alpha - 1, -alpha, newDepth - r, ply + 1, true, true);
            if (v > alpha && r > 0) v = -search(th, -alpha - 1, -alpha, newDepth, ply + 1, true, !cutNode);
            if (v > alpha && v < beta) v = -search(th, -beta, -alpha, newDepth, ply + 1, true, false);
        }
        th.keyTop--;
        undoMove(th, m, u);
        if (g_stop) return 0;
        movesSearched++;

        if (v > best) {
            best = v;
            bestM = m;
            if (v > alpha) {
                alpha = v;
                th.pv[ply][ply] = m;
                for (int k = ply + 1; k < th.pvLen[ply + 1]; k++) th.pv[ply][k] = th.pv[ply + 1][k];
                th.pvLen[ply] = std::max(ply + 1, th.pvLen[ply + 1]);
                if (alpha >= beta) {
                    if (!cap) {
                        if (th.killers[ply][0] != m) { th.killers[ply][1] = th.killers[ply][0]; th.killers[ply][0] = m; }
                        if (hasPrev) th.counter[us][pType][pTo] = m;
                        int bonus = std::min(300 * depth - 250, 2000);
                        updateHist(th.hist[us][from][to], bonus);
                        if (ch) updateHist16(ch[mType][to], bonus);
                        for (int k = 0; k < nq; k++) {
                            Move qm = quiets[k];
                            int qf = mFrom(qm), qt = mTo(qm);
                            updateHist(th.hist[us][qf][qt], -bonus);
                            if (ch) updateHist16(ch[p.sq[qf] % 3][qt], -bonus);
                        }
                    }
                    break;
                }
            }
        }
        if (!cap) quiets[nq++] = m;
    }
    if (best == -INF) best = excludedMove ? alpha : alpha;

    if (!excludedMove) {
        int flag = best >= beta ? TT_LOWER : (best > origAlpha ? TT_EXACT : TT_UPPER);
        ttStore(key, flag == TT_UPPER ? 0 : bestM, scoreToTT(best, ply), threatened ? 0x7FFF : staticEval, depth, flag);
    }
    return best;
}

std::string scoreStr(int s) {
    char buf[64];
    if (s >= MATE_BOUND) snprintf(buf, sizeof buf, "mate %d", (MATE - s + 1) / 2);
    else if (s <= -MATE_BOUND) snprintf(buf, sizeof buf, "mate -%d", (MATE + s) / 2);
    else snprintf(buf, sizeof buf, "cp %d", s);
    return buf;
}

static void iterate(Thread &th, bool verbose) {
    int prevScore = 0;
    for (int d = 1; d <= g_lim.depth && d < MAX_PLY - 8; d++) {
        if (th.id != 0) {
            // helper threads: skip some depths for diversity
            if ((d + th.id) % 2 == 0 && d > 2 && d < g_lim.depth) continue;
        }
        th.rootDepth = d;
        int delta = 30, alpha = -INF, beta = INF, v;
        if (d >= 5 && std::abs(prevScore) < MATE_BOUND) { alpha = prevScore - delta; beta = prevScore + delta; }
        while (true) {
            v = search(th, alpha, beta, d, 0, false, false);
            if (g_stop) break;
            if (v <= alpha) { alpha = std::max(-INF, alpha - delta); delta *= 2; }
            else if (v >= beta) { beta = std::min(INF, beta + delta); delta *= 2; }
            else break;
            if (delta > 1000) { alpha = -INF; beta = INF; }
        }
        if (g_stop && th.completedDepth > 0) break;
        if (th.pvLen[0] > 0) {
            th.bestMove = th.pv[0][0];
            th.bestScore = v;
            th.completedDepth = d;
            th.bestPv.assign(th.pv[0], th.pv[0] + th.pvLen[0]);
        }
        prevScore = v;
        if (th.id == 0 && verbose) {
            int64_t ms = elapsedMs();
            int64_t nodes = g_nodesTotal + th.nodes;
            printf("info depth %d score %s nodes %lld nps %lld time %lld pv", d, scoreStr(v).c_str(), (long long)nodes,
                   (long long)(ms ? nodes * 1000 / ms : 0), (long long)ms);
            for (Move m : th.bestPv) printf(" %s", moveStr(m).c_str());
            printf("\n");
            fflush(stdout);
        }
        if (g_stop) break;
        if (std::abs(v) >= MATE_BOUND && d > 2 * (MATE - std::abs(v)) + 4) break;  // mate found and confirmed
        if (th.id == 0 && g_lim.movetime && !g_lim.infinite && elapsedMs() * 2 > g_lim.movetime) break;
    }
}

SearchResult think(const Position &root, const std::vector<uint64_t> &history, const Limits &lim, bool verbose) {
    if (!lmrInit) initLMR();
    if (!tt) ttResize(64);
    t0 = std::chrono::steady_clock::now();
    g_lim = lim;
    g_stop = false;
    g_nodesTotal = 0;
    ttGen++;
    SearchResult res;

    if (root.rule >= 200 || !root.occ[root.stm] ||
        (root.occ[root.stm ^ 1] & bit(enemyBase(root.stm ^ 1)))) {
        res.score = (!root.hasLegalMove() || (root.occ[root.stm ^ 1] & bit(enemyBase(root.stm ^ 1)))) ? -MATE : 0;
        if (verbose) printf("info depth 0 score %s nodes 1\n",scoreStr(res.score).c_str());
        return res;
    }
    if (popcnt(root.occ[0] | root.occ[1]) <= 4) {
        int d = tbDistance(root);
        if (d == 0) {
            res.score = -MATE;
            if (verbose) printf("info depth 0 score %s nodes 1\n",scoreStr(res.score).c_str());
            return res;
        }
        if (d > 0) {
            Position child = root;
            Move moves[160];
            int n = root.genMoves(moves);
            for (int i = 0; i < n; i++) {
                Undo u;
                child.makeMove(moves[i],u);
                int next = tbDistance(child);
                child.unmakeMove(moves[i],u);
                if (next != (d == TB_DRAW ? TB_DRAW : d-1)) continue;
                res.best = moves[i];
                res.score = distanceScore(d,0);
                res.depth = 1;
                res.nodes = i+2;
                res.pv = {res.best};
                if (verbose) printf("info depth 1 score %s nodes %lld pv %s\n",
                    scoreStr(res.score).c_str(),(long long)res.nodes,moveStr(res.best).c_str());
                return res;
            }
        }
    }

    // immediate win shortcut
    Move w = root.winningMove();
    std::vector<std::unique_ptr<Thread>> threads;
    for (int i = 0; i < g_threads; i++) {
        auto th = std::make_unique<Thread>();
        th->id = i;
        th->pos = root;
        th->keyTop = std::min((int)history.size(), 1024);
        int hStart = (int)history.size() - th->keyTop;
        for (int k = 0; k < th->keyTop; k++) th->keys[k] = history[hStart + k];
        th->accTop = 0;
        if (g_useNNUE) nnueRefresh(root, th->acc[0]);
        memset(th->killers, 0, sizeof(th->killers));
        memset(th->hist, 0, sizeof(th->hist));
        memset(th->contHist, 0, sizeof(th->contHist));
        memset(th->counter, 0, sizeof(th->counter));
        th->prevType[0] = -1;
        th->prevTo[0] = -1;
        threads.push_back(std::move(th));
    }
    if (w) {
        res.best = w; res.score = MATE - 1; res.depth = 1; res.pv = {w};
        if (verbose) { printf("info depth 1 score mate 1 nodes 1 pv %s\n", moveStr(w).c_str()); fflush(stdout); }
        return res;
    }
#ifndef NO_THREADS
    std::vector<std::thread> workers;
    for (int i = 1; i < g_threads; i++) workers.emplace_back([&, i] { iterate(*threads[i], false); });
#endif
    iterate(*threads[0], verbose);
    g_stop = true;
#ifndef NO_THREADS
    for (auto &w2 : workers) w2.join();
#endif

    Thread &m = *threads[0];
    res.best = m.bestMove;
    res.score = m.bestScore;
    res.depth = m.completedDepth;
    res.pv = m.bestPv;
    for (auto &t : threads) res.nodes += t->nodes;
    res.timeMs = elapsedMs();
    if (!res.best) {
        Move list[160];
        int n = root.genMoves(list);
        if (n) res.best = list[0];
    }
    return res;
}
