#pragma once

#include <cstddef>

#include "types.h"

enum Bound : int { BOUND_NONE = 0, BOUND_UPPER = 1, BOUND_LOWER = 2, BOUND_EXACT = 3 };

struct TTEntry {
    u16 key16;
    u16 move;
    i16 score;
    i16 eval;
    u8 depth8;     // depth + 2, zero marks an empty slot (-1 = static eval only)
    u8 genBound;   // generation (5 bits) | pv (1 bit) | bound (2 bits)

    int depth() const { return int(depth8) - 2; }
    int bound() const { return genBound & 3; }
    bool isPv() const { return genBound & 4; }
};

struct TTCluster {
    TTEntry e[3];
    u16 padding;
};
static_assert(sizeof(TTCluster) == 32, "cluster must be 32 bytes");

class TranspositionTable {
public:
    ~TranspositionTable();
    void resize(std::size_t mb);
    void clear();
    void newSearch() { generation = u8(generation + 8); }
    // Returns the matching entry (hit = true) or the best slot to replace.
    TTEntry* probe(u64 key, bool& hit);
    void store(TTEntry* tte, u64 key, Move move, int score, int eval, int depth, Bound bound, bool pv);
    void prefetch(u64 key) const { __builtin_prefetch(&clusters[index(key)]); }
    int hashfull() const;
    std::size_t sizeMb() const { return mbSize; }

private:
    std::size_t index(u64 key) const {
        return std::size_t((static_cast<unsigned __int128>(key) * count) >> 64);
    }
    TTCluster* clusters = nullptr;
    std::size_t count = 0;
    std::size_t mbSize = 0;
    u8 generation = 0;
};
