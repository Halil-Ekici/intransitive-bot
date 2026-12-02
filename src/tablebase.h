#pragma once
#include "rps.h"

// Distance to terminal in plies. Odd = win, even = loss, 255 = draw.
// -1 means unavailable, including a possible clock interruption.
constexpr int TB_DRAW = 255;
int tbDistance(const Position &p);
void tbInit();
