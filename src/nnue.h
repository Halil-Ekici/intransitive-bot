#pragma once
#include <cstdint>
#ifndef NNUE_HIDDEN
#define NNUE_HIDDEN 256
#endif
inline constexpr int NNUE_H = NNUE_HIDDEN;
static_assert(NNUE_H >= 1 && NNUE_H <= 1024);
struct Position;
struct Accumulator {
    alignas(32) int16_t v[2][NNUE_H];
};

// Load before starting search threads. Refresh existing accumulators after reload.
bool nnueLoad(const char *path);
void nnueRefresh(const Position &p, Accumulator &acc);
void nnueAddPiece(Accumulator &acc, int color, int type, int sq);
void nnueRemovePiece(Accumulator &acc, int color, int type, int sq);
int nnueEvaluate(const Accumulator &acc, int stm);
