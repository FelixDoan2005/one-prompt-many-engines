// Tidewater - move generation
#pragma once
#include "position.h"

struct ExtMove {
    Move move;
    int score;
};

struct MoveList {
    ExtMove moves[MAX_MOVES];
    int size = 0;
    void add(Move m) { moves[size++].move = m; }
};

enum GenType { GEN_NOISY, GEN_QUIET, GEN_ALL };

// Pseudo-legal moves. NOISY = captures (except under-promotion captures), en passant,
// queen promotions. QUIET = the rest (quiet moves, castling, under-promotions).
// In check only evasion candidates are produced (still pseudo-legal).
template <GenType T>
void generate(const Position& pos, MoveList& list);

void generate_legal(const Position& pos, MoveList& list);
uint64_t perft(Position& pos, int depth);
