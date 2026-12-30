// Tidewater - transposition table
#include "tt.h"
#include <cstring>
#include <new>

TranspositionTable TT;

TranspositionTable::~TranspositionTable() { delete[] table; }

void TranspositionTable::resize(size_t mb) {
    if (mb < 1) mb = 1;
    size_t n = mb * 1024 * 1024 / sizeof(TTBucket);
    delete[] table;
    table = new TTBucket[n];
    count = n;
    clear();
}

void TranspositionTable::clear() {
    std::memset(static_cast<void*>(table), 0, count * sizeof(TTBucket));
    gen = 0;
}

TTEntry* TranspositionTable::probe(Key key, bool& found) {
    TTBucket& b = table[index(key)];
    for (int i = 0; i < 4; i++) {
        if (b.e[i].key == key && b.e[i].genBound != 0) {
            found = true;
            // refresh generation
            b.e[i].genBound = uint8_t(gen | b.e[i].bound());
            return &b.e[i];
        }
    }
    found = false;
    // replacement: lowest (depth - 8 * age)
    TTEntry* rep = &b.e[0];
    int best = 1 << 30;
    for (int i = 0; i < 4; i++) {
        TTEntry& e = b.e[i];
        if (e.genBound == 0) return &e;
        int age = ((gen - (e.genBound & 0xFC)) & 0xFF) >> 2;
        int v = e.depth() - 8 * age;
        if (v < best) { best = v; rep = &e; }
    }
    return rep;
}

void TranspositionTable::store(TTEntry* e, Key key, int score, int eval, Bound b, int depth, Move m, bool pv) {
    if (m != MOVE_NONE || e->key != key) e->move = m;
    if (b == BOUND_EXACT || e->key != key || depth + 3 + 2 * pv > e->depth() || ((e->genBound & 0xFC) != gen)) {
        e->key = key;
        e->score = int16_t(score);
        e->eval = int16_t(eval);
        e->depth8 = uint8_t(depth + 8);
        e->genBound = uint8_t(gen | b);
        if (e->genBound == 0) e->genBound = uint8_t(gen | b);  // gen 0 & bound none cannot occur (b != NONE)
    }
}

int TranspositionTable::hashfull() const {
    int n = 0;
    size_t lim = count < 250 ? count : 250;
    for (size_t i = 0; i < lim; i++)
        for (int j = 0; j < 4; j++)
            if (table[i].e[j].genBound != 0 && (table[i].e[j].genBound & 0xFC) == gen) n++;
    return int(n * 1000 / (lim * 4));
}
