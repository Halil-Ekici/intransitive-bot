// WebAssembly entry points (wasm32-wasi reactor). Build with tools/build_wasm.ps1.
#include "../src/rps.h"
#include "../src/eval.h"
#include "../src/search.h"
#include <cstdio>
#include <cstring>
#ifdef EMBED_WEIGHTS
#include "weights_embed.h"
#endif

static char g_in[16384];
static char g_out[1024];

extern "C" {

__attribute__((export_name("rps_inbuf"))) char *rps_inbuf() { return g_in; }

__attribute__((export_name("rps_init"))) void rps_init(int hashMb) {
    initTables();
    initDefaultWeights();
#ifdef EMBED_WEIGHTS
    for (int i = 0; i < NF; i++) W[i] = EMBEDDED_W[i];
#endif
    ttResize(hashMb > 0 ? hashMb : 32);
    setThreads(1);
}

__attribute__((export_name("rps_newgame"))) void rps_newgame() { ttClear(); }

// g_in holds: "<fen>" or "startpos" optionally followed by " moves m1 m2 ..."
// returns pointer to "bestmove <m> score <s> depth <d> nodes <n>"
__attribute__((export_name("rps_think"))) const char *rps_think(int movetimeMs, int depth) {
    std::string in(g_in);
    std::string fen = in, movesStr;
    size_t mp = in.find(" moves ");
    if (mp != std::string::npos) { fen = in.substr(0, mp); movesStr = in.substr(mp + 7); }
    Position p;
    if (fen == "startpos") p.setFen(START_FEN);
    else if (!p.setFen(fen)) { snprintf(g_out, sizeof g_out, "error badfen"); return g_out; }
    std::vector<uint64_t> hist;
    size_t i = 0;
    while (i < movesStr.size()) {
        while (i < movesStr.size() && movesStr[i] == ' ') i++;
        size_t j = i;
        while (j < movesStr.size() && movesStr[j] != ' ') j++;
        if (j > i) {
            Move m = parseMove(p, movesStr.substr(i, j - i));
            if (!m) { snprintf(g_out, sizeof g_out, "error illegal %s", movesStr.substr(i, j - i).c_str()); return g_out; }
            hist.push_back(p.key);
            Undo u;
            p.makeMove(m, u);
            if (u.captured >= 0) hist.clear();
        }
        i = j;
    }
    Limits lim;
    lim.movetime = movetimeMs;
    if (depth > 0) lim.depth = depth;
    SearchResult r = think(p, hist, lim, false);
    int n = snprintf(g_out, sizeof g_out, "bestmove %s score %s depth %d nodes %lld pv", moveStr(r.best).c_str(),
                     scoreStr(r.score).c_str(), r.depth, (long long)r.nodes);
    for (size_t k = 0; k < r.pv.size() && n < (int)sizeof g_out - 8; k++)
        n += snprintf(g_out + n, sizeof g_out - n, " %s", moveStr(r.pv[k]).c_str());
    return g_out;
}
}
