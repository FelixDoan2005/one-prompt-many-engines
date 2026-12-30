// Tidewater - transposition table (4 x 16-byte entries per 64-byte bucket, full-key verification)
#pragma once
#include "types.h"
#include <cstddef>

enum Bound : uint8_t { BOUND_NONE = 0, BOUND_UPPER = 1, BOUND_LOWER = 2, BOUND_EXACT = 3 };

struct TTEntry {
    Key key;
    Move move;
    int16_t score;
    int16_t eval;
    uint8_t depth8;   // depth + DEPTH_OFFSET
    uint8_t genBound; // generation << 2 | bound
    int depth() const { return int(depth8) - 8; }
    Bound bound() const { return Bound(genBound & 3); }
};
static_assert(sizeof(TTEntry) == 16, "TT entry size");

struct alignas(64) TTBucket {
    TTEntry e[4];
};

class TranspositionTable {
public:
    ~TranspositionTable();
    void resize(size_t mb);
    void clear();
    void new_search() { gen = uint8_t((gen + 4) & 0xFC); }
    TTEntry* probe(Key key, bool& found);
    void store(TTEntry* e, Key key, int score, int eval, Bound b, int depth, Move m, bool pv);
    int hashfull() const;
    void prefetch(Key key) const {
        __builtin_prefetch(&table[index(key)]);
    }

private:
    size_t index(Key key) const { return size_t(((unsigned __int128)key * (unsigned __int128)count) >> 64); }
    TTBucket* table = nullptr;
    size_t count = 0;
    uint8_t gen = 0;
};

extern TranspositionTable TT;

inline int score_to_tt(int v, int ply) {
    if (v >= VALUE_MATE_IN_MAX) return v + ply;
    if (v <= VALUE_MATED_IN_MAX) return v - ply;
    return v;
}

inline int score_from_tt(int v, int ply) {
    if (v == VALUE_NONE) return v;
    if (v >= VALUE_MATE_IN_MAX) return v - ply;
    if (v <= VALUE_MATED_IN_MAX) return v + ply;
    return v;
}
