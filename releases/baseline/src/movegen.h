#pragma once

#include "position.h"
#include "types.h"

struct MoveList {
    Move moves[MAX_MOVES];
    int size = 0;
    void add(Move m) { moves[size++] = m; }
    Move* begin() { return moves; }
    Move* end() { return moves + size; }
    const Move* begin() const { return moves; }
    const Move* end() const { return moves + size; }
    bool contains(Move m) const {
        for (int i = 0; i < size; ++i)
            if (moves[i] == m)
                return true;
        return false;
    }
};

// NOISY: captures (under-promotions excluded), en passant and queen promotions.
// QUIET: everything else, including all under-promotions.
enum GenType { NOISY_MOVES, QUIET_MOVES, ALL_MOVES };

// Appends strictly legal moves.
template <GenType G>
void generate(const Position& pos, MoveList& list);

u64 perft(Position& pos, int depth);
