// Intransitive engine core: board, move generation, rules.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>

typedef unsigned __int128 BB;
typedef uint16_t Move;

enum { BLUE = 0, RED = 1 };
enum { ROCK = 0, PAPER = 1, SCISSORS = 2 };
// prey(t): type that t captures. pred(t): type that captures t.
static inline int prey(int t) { return (t + 2) % 3; }
static inline int pred(int t) { return (t + 1) % 3; }

static const int BASE_SQ[2] = {0, 80};  // blue base a1, red base i9
static inline int enemyBase(int c) { return BASE_SQ[c ^ 1]; }

static inline BB bit(int s) { return ((BB)1) << s; }
static inline int popcnt(BB b) { return __builtin_popcountll((uint64_t)b) + __builtin_popcountll((uint64_t)(b >> 64)); }
static inline int lsb(BB b) {
    uint64_t lo = (uint64_t)b;
    if (lo) return __builtin_ctzll(lo);
    return 64 + __builtin_ctzll((uint64_t)(b >> 64));
}
static inline int poplsb(BB &b) { int s = lsb(b); b &= b - 1; return s; }

static inline Move mkMove(int from, int to) { return (Move)(from | (to << 7)); }
static inline int mFrom(Move m) { return m & 127; }
static inline int mTo(Move m) { return (m >> 7) & 127; }

extern BB KATT[81];
extern int CHEB[81][81];
extern uint64_t ZOB[2][3][81];
extern uint64_t ZSIDE;
void initTables();

struct Undo { int8_t captured; int16_t rule; uint64_t key; };

struct Position {
    BB pc[2][3];
    BB occ[2];
    int8_t sq[81];  // -1 empty, else color*3+type
    int stm;
    int rule;       // plies since last capture
    uint64_t key;

    void clear();
    void put(int s, int c, int t);
    bool setFen(const std::string &fen);
    std::string fen() const;
    void makeMove(Move m, Undo &u);
    void unmakeMove(Move m, const Undo &u);
    int genMoves(Move *out) const;          // all legal moves
    int genCaptures(Move *out) const;
    bool hasLegalMove() const;
    // move into enemy base for side to move, or 0
    Move winningMove() const;
    // does side c (not necessarily to move) have a piece that could enter the enemy base in one move?
    bool canEnterBase(int c) const;
    BB baseEnterers(int c) const;
    int count(int c) const { return popcnt(occ[c]); }
};

std::string moveStr(Move m);
Move parseMove(const Position &p, const std::string &s);  // 0 if illegal
std::string sqName(int s);

// game result after a move was made (position already updated, stm = opponent of mover)
// returns 0 none, 1 mover wins, 2 draw. reasonOut gets a string.
int gameResultAfter(const Position &p, Move m, bool captured, std::string *reason);

extern const char *START_FEN;
