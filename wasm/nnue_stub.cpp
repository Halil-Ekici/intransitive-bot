// NNUE stubs for the wasm build (linear evaluation only).
#include "../src/nnue.h"
#include "../src/rps.h"
bool nnueLoad(const char *) { return false; }
void nnueRefresh(const Position &, Accumulator &) {}
void nnueAddPiece(Accumulator &, int, int, int) {}
void nnueRemovePiece(Accumulator &, int, int, int) {}
int nnueEvaluate(const Accumulator &, int) { return 0; }

// Tablebase stubs: the browser build has no endgame tables (-1 = not available).
#include "../src/tablebase.h"
int tbDistance(const Position &) { return -1; }
void tbInit() {}

