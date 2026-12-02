#pragma once
#include "rps.h"
#include <atomic>
#include <functional>

const int MATE = 30000;
const int MATE_BOUND = 29000;
const int INF = 32000;
const int MAX_PLY = 128;

struct Limits {
    int depth = 64;
    int64_t movetime = 0;  // ms, 0 = none
    int64_t nodes = 0;     // 0 = none
    bool infinite = false;
};

struct SearchResult {
    Move best = 0;
    int score = 0;
    int depth = 0;
    int64_t nodes = 0;
    int64_t timeMs = 0;
    std::vector<Move> pv;
};

void ttResize(size_t mb);
void ttClear();
void setThreads(int n);
// history: keys of game positions before the root (for repetition detection), oldest first
SearchResult think(const Position &root, const std::vector<uint64_t> &history, const Limits &lim,
                   bool verbose);
extern std::atomic<bool> g_stop;
std::string scoreStr(int s);
