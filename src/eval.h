#pragma once
#include "rps.h"

// Linear evaluation from the side-to-move perspective: eval = sum_i W[i] * x_i
enum {
    F_MAT = 0,            // 3: piece count per type
    F_FOODSAT = 3,        // sum n[T]*min(e[food T],3)
    F_PREDSAT,            // sum n[T]*min(e[pred T],3)
    F_IMMUNE,             // types present whose predator type is extinct on the other side
    F_IMMUNE_EXTRA,       // extra copies (max 2) of immune types
    F_HASFOOD,            // types present whose food type still exists
    F_PST,                // 3 * 45 : type x diagonal-symmetric relative square
    F_RACE = F_PST + 135, // +1 stm wins the static unstoppable race, -1 opponent
    F_RACE_D,             // signed (9 - winner distance)
    F_UNSTOP,             // unstoppable runner count difference
    F_RUN1,               // max(0, 15 - L1) best runner plies estimate
    F_RUN2,               // max(0, 15 - L2) second runner
    F_VULN_STM_NOREC,     // stm pieces attacked by enemy predator, no recapture
    F_VULN_STM_REC,
    F_VULN_OPP_NOREC,     // opponent pieces attacked by our predator, no recapture
    F_VULN_OPP_REC,
    F_GUARD_IMM,          // immune guard on own base
    F_GUARD_VUL,          // vulnerable guard on own base
    F_GATE_IMM,           // immune pieces on own gates when base lacks an immune guard
    F_MOB,                // min(mob,16)
    F_MOB2,               // clamp(mob-16,0,16)
    F_LOW1, F_LOW2, F_LOW3,  // mobility exactly 1/2/3
    F_TEMPO,
    NF
};

extern int W[NF];
void initDefaultWeights();
bool loadWeights(const std::string &path);
bool saveWeights(const std::string &path);
int evaluate(const Position &p);
int evaluateRaw(const Position &p);  // linear sum, no clamp/fade
void extractFeatures(const Position &p, float *x);
int pstIndex(int c, int s);
