#include "tt.h"

#include <cstring>
#include <new>

TranspositionTable::~TranspositionTable() {
    ::operator delete[](clusters, std::align_val_t(64));
}

void TranspositionTable::resize(std::size_t mb) {
    if (mb < 1)
        mb = 1;
    std::size_t newCount = mb * 1024 * 1024 / sizeof(TTCluster);
    TTCluster* mem = static_cast<TTCluster*>(
        ::operator new[](newCount * sizeof(TTCluster), std::align_val_t(64), std::nothrow));
    if (!mem) {
        if (clusters)
            return;  // keep the previous table
        mb = 1;
        newCount = mb * 1024 * 1024 / sizeof(TTCluster);
        mem = static_cast<TTCluster*>(::operator new[](newCount * sizeof(TTCluster), std::align_val_t(64)));
    }
    ::operator delete[](clusters, std::align_val_t(64));
    clusters = mem;
    count = newCount;
    mbSize = mb;
    clear();
}

void TranspositionTable::clear() {
    std::memset(static_cast<void*>(clusters), 0, count * sizeof(TTCluster));
    generation = 0;
}

TTEntry* TranspositionTable::probe(u64 key, bool& hit) {
    TTEntry* e = clusters[index(key)].e;
    const u16 k16 = u16(key);
    for (int i = 0; i < 3; ++i) {
        if (e[i].key16 == k16 && e[i].depth8) {
            e[i].genBound = u8(generation | (e[i].genBound & 7));  // refresh age
            hit = true;
            return &e[i];
        }
    }
    hit = false;
    TTEntry* worst = &e[0];
    int worstScore = 1 << 30;
    for (int i = 0; i < 3; ++i) {
        const int age = u8(generation - (e[i].genBound & 0xF8)) / 8;
        const int score = e[i].depth8 ? e[i].depth8 - 8 * age : -1000;
        if (score < worstScore) {
            worstScore = score;
            worst = &e[i];
        }
    }
    return worst;
}

void TranspositionTable::store(TTEntry* tte, u64 key, Move move, int score, int eval, int depth,
                               Bound bound, bool pv) {
    const u16 k16 = u16(key);
    // Keep the old best move when we have none for the same position.
    if (move || tte->key16 != k16)
        tte->move = move.data;
    if (bound == BOUND_EXACT || tte->key16 != k16 || depth + 2 + 2 * pv > int(tte->depth8) - 4 ||
        (tte->genBound & 0xF8) != generation) {
        tte->key16 = k16;
        tte->score = i16(score);
        tte->eval = i16(eval);
        tte->depth8 = u8(depth + 2);
        tte->genBound = u8(generation | (pv ? 4 : 0) | bound);
    }
}

int TranspositionTable::hashfull() const {
    int used = 0;
    const std::size_t sample = count < 1000 ? count : 1000;
    for (std::size_t i = 0; i < sample; ++i)
        for (int j = 0; j < 3; ++j)
            used += clusters[i].e[j].depth8 && (clusters[i].e[j].genBound & 0xF8) == generation;
    return int(used * 1000 / (3 * sample));
}
