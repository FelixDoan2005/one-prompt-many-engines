// Transposition table: 32-byte clusters of three 10-byte entries.
#pragma once

#include "params.h"
#include "position.h"

#if defined(__linux__)
#include <sys/mman.h>
#endif

namespace LARK_NS {

enum : int { BOUND_NONE = 0, BOUND_UPPER = 1, BOUND_LOWER = 2, BOUND_EXACT = 3 };

// Stored depths are offset so that quiescence and evaluation-only entries fit.
constexpr int DEPTH_OFFSET = 4;
constexpr int DEPTH_QS = 0;
constexpr int DEPTH_NONE = -3;

inline int score_to_tt(int s, int ply) {
    if (s >= MATE_BOUND) return s + ply;
    if (s <= -MATE_BOUND) return s - ply;
    return s;
}

// Mates that the fifty-move counter would interrupt are not proven here.
inline int score_from_tt(int s, int ply, int rule50) {
    if (s == SCORE_NONE) return s;
    if (s >= MATE_BOUND) return SCORE_MATE - s > 100 - rule50 ? MATE_BOUND - 1 : s - ply;
    if (s <= -MATE_BOUND) return SCORE_MATE + s > 100 - rule50 ? -(MATE_BOUND - 1) : s + ply;
    return s;
}

struct TTEntry {
    u16 key;
    u16 move;
    i16 score;
    i16 eval;
    u8 depth;
    u8 meta;  // generation (5 bits), was-PV (1), bound (2)
};
static_assert(sizeof(TTEntry) == 10);

struct TTData {
    bool hit = false;
    bool pv = false;
    int bound = BOUND_NONE;
    int depth = DEPTH_NONE;
    int score = SCORE_NONE;
    int eval = SCORE_NONE;
    Move move{};
};

class TranspositionTable {
    struct alignas(32) Cluster {
        TTEntry entry[3];
        u8 pad[2];
    };
    static_assert(sizeof(Cluster) == 32);

    Cluster* table_ = nullptr;
    void* raw_ = nullptr;
    u64 count_ = 0;
    u8 generation_ = 0;  // advances by 8 so it sits above the pv and bound bits

    void release() {
        std::free(raw_);
        raw_ = nullptr;
        table_ = nullptr;
        count_ = 0;
    }

    int age_of(const TTEntry& e) const { return u8(generation_ - (e.meta & 0xF8)) >> 3; }

   public:
    TranspositionTable() = default;
    explicit TranspositionTable(std::size_t mb) { resize(mb); }
    TranspositionTable(const TranspositionTable&) = delete;
    TranspositionTable& operator=(const TranspositionTable&) = delete;
    ~TranspositionTable() { release(); }

    // Falls back to smaller sizes if the allocation fails.
    void resize(std::size_t mb) { resize_kb(mb << 10); }
    void resize_kb(std::size_t kb) {
        release();
        for (; kb >= 16; kb /= 2) {
            constexpr std::size_t ALIGN = 1u << 21;
            const std::size_t bytes = kb << 10;
            raw_ = std::malloc(bytes + ALIGN);
            if (!raw_) continue;
            table_ = reinterpret_cast<Cluster*>((reinterpret_cast<std::uintptr_t>(raw_) + ALIGN - 1) & ~(ALIGN - 1));
            count_ = bytes / sizeof(Cluster);
#if defined(__linux__) && defined(MADV_HUGEPAGE)
            madvise(table_, bytes, MADV_HUGEPAGE);
#endif
            break;
        }
        if (!raw_) std::abort();
        clear();
    }

    void clear() {
        std::memset(static_cast<void*>(table_), 0, count_ * sizeof(Cluster));
        generation_ = 0;
    }

    void new_search() { generation_ = u8(generation_ + 8); }
    std::size_t megabytes() const { return count_ * sizeof(Cluster) >> 20; }

    LARK_INLINE Cluster& cluster(u64 key) const { return table_[u64((unsigned __int128)(key)*count_ >> 64)]; }
    LARK_INLINE void prefetch(u64 key) const { __builtin_prefetch(&cluster(key)); }

    // Returns the matching entry, or the best one to overwrite.
    TTEntry* probe(u64 key, TTData& out, int ply, int rule50) const {
        Cluster& c = cluster(key);
        const u16 tag = u16(key);
        for (TTEntry& e : c.entry) {
            if (e.key == tag && e.depth) {
                out.hit = true;
                out.pv = e.meta & 4;
                out.bound = e.meta & 3;
                out.depth = int(e.depth) - DEPTH_OFFSET;
                out.score = score_from_tt(e.score, ply, rule50);
                out.eval = e.eval;
                out.move = Move(e.move);
                return &e;
            }
        }
        TTEntry* worst = &c.entry[0];
        const auto worth = [&](const TTEntry& e) { return int(e.depth) - param::tt_age * age_of(e); };
        for (int i = 1; i < 3; ++i)
            if (worth(c.entry[i]) < worth(*worst)) worst = &c.entry[i];
        return worst;
    }

    void store(TTEntry* e, u64 key, int score, int eval, Move move, int depth, int bound, bool pv, int ply) const {
        const u16 tag = u16(key);
        const bool same = e->key == tag && e->depth;
        if (move || !same) e->move = move.raw;
        if (bound == BOUND_EXACT || !same || depth + DEPTH_OFFSET + param::tt_keep + 2 * pv > e->depth || age_of(*e)) {
            e->key = tag;
            e->score = i16(score == SCORE_NONE ? SCORE_NONE : score_to_tt(score, ply));
            e->eval = i16(eval);
            e->depth = u8(std::clamp(depth + DEPTH_OFFSET, 1, 255));
            e->meta = u8(generation_ | (pv ? 4 : 0) | bound);
        }
    }

    // Permille of sampled entries written by the current search.
    int hashfull() const {
        int used = 0;
        const u64 n = std::min<u64>(1000, count_);
        for (u64 i = 0; i < n; ++i)
            for (const TTEntry& e : table_[i].entry) used += e.depth && (e.meta & 0xF8) == generation_;
        return int(used * 1000 / (3 * std::max<u64>(n, 1)));
    }
};

}  // namespace LARK_NS
