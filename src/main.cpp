#include "rps.h"
#include "tablebase.h"
#include "eval.h"
#include "search.h"
#include "nnue.h"
#include <cstdio>
#include <iostream>
#include <sstream>
#include <chrono>

static Position g_pos;
static std::vector<uint64_t> g_hist;  // keys of positions before current

static uint64_t perft(Position &p, int depth) {
    if (depth == 0) return 1;
    Move moves[160];
    int n = p.genMoves(moves);
    uint64_t total = 0;
    for (int i = 0; i < n; i++) {
        Undo u;
        p.makeMove(moves[i], u);
        int r = gameResultAfter(p, moves[i], u.captured >= 0, nullptr);
        if (r) total += (depth == 1) ? 1 : 0;
        else total += perft(p, depth - 1);
        p.unmakeMove(moves[i], u);
    }
    return total;
}

static void printBoard(const Position &p) {
    static const char L[2][3] = {{'R', 'P', 'S'}, {'r', 'p', 's'}};
    for (int r = 8; r >= 0; r--) {
        printf("%d ", r + 1);
        for (int f = 0; f < 9; f++) {
            int s = r * 9 + f, v = p.sq[s];
            char ch = v < 0 ? ((s == 0 || s == 80) ? '*' : '.') : L[v / 3][v % 3];
            printf(" %c", ch);
        }
        printf("\n");
    }
    printf("   a b c d e f g h i\n");
    printf("fen: %s\nkey: %016llx  eval(stm): %d\n", p.fen().c_str(), (unsigned long long)p.key, evaluate(p));
}

static bool setPosition(std::istringstream &is) {
    std::string tok;
    is >> tok;
    Position p;
    if (tok == "startpos") {
        p.setFen(START_FEN);
        is >> tok;
    } else if (tok == "fen") {
        std::string fen, t;
        while (is >> t && t != "moves") fen += t + " ";
        tok = t;
        if (!p.setFen(fen)) { printf("info string bad fen\n"); return false; }
    } else return false;
    g_hist.clear();
    if (tok == "moves") {
        std::string ms;
        while (is >> ms) {
            Move m = parseMove(p, ms);
            if (!m) { printf("info string illegal move %s\n", ms.c_str()); break; }
            g_hist.push_back(p.key);
            Undo u;
            p.makeMove(m, u);
            if (u.captured >= 0) g_hist.clear();
        }
    }
    g_pos = p;
    return true;
}

static void cmdGo(std::istringstream &is) {
    Limits lim;
    std::string tok;
    while (is >> tok) {
        if (tok == "depth") is >> lim.depth;
        else if (tok == "movetime") is >> lim.movetime;
        else if (tok == "nodes") is >> lim.nodes;
        else if (tok == "infinite") lim.infinite = true;
    }
    SearchResult r = think(g_pos, g_hist, lim, true);
    printf("info string depth %d nodes %lld time %lld\n", r.depth, (long long)r.nodes, (long long)r.timeMs);
    printf("bestmove %s\n", moveStr(r.best).c_str());
    fflush(stdout);
}

static void bench(int depth) {
    const char *fens[] = {
        START_FEN,
        "9/3RP4/2RPS4/1RP2S3/1PS2spS1/5spr1/4p1r2/4pr3/9 r 3",
        "9/9/3R5/2P1S4/3s1p3/4r1P2/9/6R2/9 b 10",
    };
    int64_t nodes = 0;
    auto st = std::chrono::steady_clock::now();
    for (auto f : fens) {
        Position p;
        if (!p.setFen(f)) { printf("bad bench fen %s\n", f); continue; }
        ttClear();
        Limits lim; lim.depth = depth;
        SearchResult r = think(p, {}, lim, false);
        nodes += r.nodes;
        printf("%s -> %s %s d%d nodes %lld\n", f, moveStr(r.best).c_str(), scoreStr(r.score).c_str(), r.depth, (long long)r.nodes);
    }
    int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - st).count();
    printf("bench nodes %lld time %lld nps %lld\n", (long long)nodes, (long long)ms, (long long)(ms ? nodes * 1000 / ms : 0));
}

// ---------- self-play data generation ----------
#include <fstream>
#include <random>
static void datagen(int games, int nodes, const std::string &out, uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::ofstream fo(out, std::ios::app);
    int64_t positions = 0;
    auto st = std::chrono::steady_clock::now();
    for (int g = 0; g < games; g++) {
        Position p;
        p.setFen(START_FEN);
        std::vector<uint64_t> hist;
        int randomPlies = 4 + (int)(rng() % 7);
        bool over = false;
        double result = 0.5;
        for (int i = 0; i < randomPlies && !over; i++) {
            Move list[160];
            int n = p.genMoves(list);
            Move m = list[rng() % n];
            hist.push_back(p.key);
            Undo u; p.makeMove(m, u);
            if (u.captured >= 0) hist.clear();
            int r = gameResultAfter(p, m, u.captured >= 0, nullptr);
            if (r) over = true;
        }
        if (over) { g--; continue; }
        ttClear();
        std::vector<std::pair<std::string, int>> recs;
        for (int ply = 0; ply < 1200; ply++) {
            Limits lim; lim.nodes = nodes; lim.depth = 64;
            SearchResult sr = think(p, hist, lim, false);
            Move m = sr.best;
            bool quiet = !p.canEnterBase(p.stm ^ 1) && !p.winningMove() && p.sq[mTo(m)] < 0 &&
                         std::abs(sr.score) < MATE_BOUND;
            if (quiet) recs.push_back({p.fen(), sr.score});
            hist.push_back(p.key);
            Undo u; p.makeMove(m, u);
            if (u.captured >= 0) hist.clear();
            std::string reason;
            int r = gameResultAfter(p, m, u.captured >= 0, &reason);
            if (r == 1) { result = (p.stm == RED) ? 1.0 : 0.0; over = true; break; }  // mover won
            if (r == 2) { result = 0.5; over = true; break; }
        }
        for (auto &rc : recs) fo << rc.first << ";" << rc.second << ";" << result << "\n";
        positions += recs.size();
        if ((g + 1) % 20 == 0) {
            int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - st).count();
            printf("games %d positions %lld time %llds\n", g + 1, (long long)positions, (long long)(ms / 1000));
            fflush(stdout);
            fo.flush();
        }
    }
}

// extract dense features: binary file of records [NF floats][score stm][result stm]
static void extract(const std::string &in, const std::string &out) {
    std::ifstream fi(in);
    FILE *fo = fopen(out.c_str(), "wb");
    std::string line;
    int64_t n = 0;
    std::vector<float> x(NF + 2);
    int nf = NF;
    fwrite(&nf, 4, 1, fo);
    while (std::getline(fi, line)) {
        size_t a = line.find(';'), b = line.find(';', a + 1);
        if (a == std::string::npos || b == std::string::npos) continue;
        Position p;
        if (!p.setFen(line.substr(0, a))) continue;
        int score = atoi(line.substr(a + 1, b - a - 1).c_str());
        double res = atof(line.substr(b + 1).c_str());
        extractFeatures(p, x.data());
        x[NF] = (float)score;
        x[NF + 1] = (float)(p.stm == BLUE ? res : 1.0 - res);
        fwrite(x.data(), 4, NF + 2, fo);
        n++;
    }
    fclose(fo);
    printf("extracted %lld\n", (long long)n);
}

static bool handle(const std::string &line) {
    std::istringstream is(line);
    std::string cmd;
    is >> cmd;
    if (cmd == "quit") return false;
    if (cmd == "position") setPosition(is);
    else if (cmd == "go") cmdGo(is);
    else if (cmd == "d") printBoard(g_pos);
    else if (cmd == "isready") { printf("readyok\n"); fflush(stdout); }
    else if (cmd == "newgame" || cmd == "ucinewgame") ttClear();
    else if (cmd == "perft" || cmd == "divide") {
        int d = 1; is >> d;
        auto st = std::chrono::steady_clock::now();
        if (cmd == "divide") {
            Move moves[160]; int n = g_pos.genMoves(moves); uint64_t tot = 0;
            for (int i = 0; i < n; i++) {
                Undo u; g_pos.makeMove(moves[i], u);
                int r = gameResultAfter(g_pos, moves[i], u.captured >= 0, nullptr);
                uint64_t c = r ? (d == 1 ? 1 : 0) : perft(g_pos, d - 1);
                g_pos.unmakeMove(moves[i], u);
                printf("%s %llu\n", moveStr(moves[i]).c_str(), (unsigned long long)c); tot += c;
            }
            printf("total %llu\n", (unsigned long long)tot);
        } else {
            uint64_t c = perft(g_pos, d);
            int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - st).count();
            printf("perft %d %llu (%lld ms)\n", d, (unsigned long long)c, (long long)ms);
        }
        fflush(stdout);
    } else if (cmd == "tb") {
        int d = tbDistance(g_pos);
        printf("tb %d\n", d);
    } else if (cmd == "eval") {
        { Accumulator a; nnueRefresh(g_pos, a); printf("eval %d nnue %d\n", evaluate(g_pos), nnueEvaluate(a, g_pos.stm)); fflush(stdout); }
    } else if (cmd == "setoption") {
        std::string t, name, value;
        is >> t >> name >> t >> value;  // setoption name X value Y
        if (name == "Hash") ttResize(std::stoul(value));
        else if (name == "Threads") setThreads(std::stoi(value));
        else if (name == "NNUE") { extern bool g_useNNUE; g_useNNUE = nnueLoad(value.c_str()); printf("info string nnue %s\n", g_useNNUE ? "loaded" : "FAILED"); }
        else if (name == "NNUEResidual") { extern bool g_nnueResidual; g_nnueResidual = value == "true"; }
        else if (name == "IIR") { extern bool g_useIIR; g_useIIR = value == "true"; }
        else if (name == "Futility") { extern bool g_useFut; g_useFut = value == "true"; }
        else if (name == "LMP") { extern bool g_useLMP; g_useLMP = value == "true"; }
        else if (name == "RFP") { extern bool g_useRFP; g_useRFP = value == "true"; }
        else if (name == "LMRPct") { extern int g_lmrPct; g_lmrPct = std::stoi(value); }
        else if (name == "RunnerExt") { extern int g_runnerExt; g_runnerExt = std::stoi(value); }
        else if (name == "NullMove") { extern bool g_useNull; g_useNull = value == "true"; }
        else if (name == "RepDraw") { extern bool g_useRep; g_useRep = value == "true"; }
        else if (name == "Weights") { if (!loadWeights(value)) printf("info string cannot load weights %s\n", value.c_str()); }
    } else if (cmd == "bench") {
        int d = 10; is >> d; bench(d);
    } else if (cmd == "datagen") {
        int games = 100, nodes = 20000; std::string out = "data.txt"; uint64_t seed = 1;
        is >> games >> nodes >> out >> seed;
        datagen(games, nodes, out, seed);
    } else if (cmd == "extract") {
        std::string in, out; is >> in >> out; extract(in, out);
    } else if (cmd == "addbase") {
        std::string in, out; is >> in >> out;
        std::ifstream fi(in); std::ofstream fo(out); std::string ln; long long n = 0;
        while (std::getline(fi, ln)) { size_t a = ln.find(';'); if (a == std::string::npos) continue; Position q; if (!q.setFen(ln.substr(0, a))) continue; fo << ln << ';' << evaluateRaw(q) << '\n'; n++; }
        printf("addbase %lld\n", n);
    } else if (cmd == "saveweights") {
        std::string out; is >> out; saveWeights(out);
    } else if (cmd == "checkeval") {
        float x[NF]; extractFeatures(g_pos, x); double s = 0; for (int i = 0; i < NF; i++) s += x[i] * W[i];
        printf("eval %d dot %.0f\n", evaluate(g_pos), s);
    } else if (cmd == "result") {
        // result of last position: legal moves count etc.
        printf("legal %d winning %s\n", (int)g_pos.hasLegalMove(), moveStr(g_pos.winningMove()).c_str());
    } else if (!cmd.empty()) {
        printf("info string unknown command %s\n", cmd.c_str());
    }
    fflush(stdout);
    return true;
}

int main(int argc, char **argv) {
    initTables();
    tbInit();
    initDefaultWeights();
    g_pos.setFen(START_FEN);
    ttResize(64);
    if (argc > 1) {
        for (int i = 1; i < argc; i++) if (!handle(argv[i])) break;
        return 0;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!handle(line)) break;
    }
    return 0;
}
