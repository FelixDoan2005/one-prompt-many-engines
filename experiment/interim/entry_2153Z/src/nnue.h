// Efficiently updated neural network evaluation.
//
// Inputs are 768 piece-square features per side, seen from that side and
// mirrored so its king stands on files a to d, with optional king buckets.
// The hidden layer is updated incrementally as moves are made; the network
// itself was trained from scratch on this engine's self-play games. Statistics
// about attacks, which depend on blockers and so cannot be read off single
// pieces, join at the second dense layer.
#pragma once

#include "attacks.h"
#include "simd.h"

#if defined(LARK_NET_CONFIG)
#include LARK_NET_CONFIG
#endif

namespace LARK_NS::nnue {

#if !defined(LARK_NET_L1)

// Build without a network: only the classical evaluation is available.
constexpr bool AVAILABLE = false;

class Evaluator {
    Dirty dirty_;

   public:
    void reset(const Position&) {}
    Dirty& push(int) { return dirty_; }
    int evaluate(const Position*, int) { return 0; }
    const AttackMaps* attacks(int) const { return nullptr; }
};

#else

constexpr bool AVAILABLE = true;
constexpr int L1 = LARK_NET_L1;
constexpr int KING_BUCKETS = LARK_NET_KB;
constexpr int OUT_BUCKETS = LARK_NET_OB;
#if !defined(LARK_NET_SCALE)
#define LARK_NET_SCALE 400
#endif
constexpr float SCALE = float(LARK_NET_SCALE);  // centipawns per unit of network output

// Own king square to input bucket; files a to d only, others are mirrored.
constexpr u8 KING_LAYOUT[32] = LARK_NET_LAYOUT;

#if defined(LARK_NET_L2)

// Two halves of each accumulator are multiplied pairwise into bytes, followed
// by small dense layers chosen by the number of pieces.
constexpr int L2 = LARK_NET_L2, L3 = LARK_NET_L3;
#if !defined(LARK_NET_EXTRAS)
#define LARK_NET_EXTRAS 0
#endif
constexpr int EXTRAS = LARK_NET_EXTRAS;  // attack statistics fed to the second dense layer
struct alignas(64) Weights {
    i16 feature[KING_BUCKETS][768][L1];
    i16 feature_bias[L1];
    i8 w1[OUT_BUCKETS][L1 / 4][L2 * 4];  // grouped by four consecutive inputs
    float b1[OUT_BUCKETS][L2];
    float w2[OUT_BUCKETS][2 * L2 + EXTRAS][L3];
    float b2[OUT_BUCKETS][L3];
    float w3[OUT_BUCKETS][L3];
    float b3[OUT_BUCKETS];
};

extern "C" const unsigned char lark_net_data[];
inline const Weights& weights() { return *reinterpret_cast<const Weights*>(lark_net_data); }

// Attack statistics of both sides, side to move first. The order and the
// units, which bring each to roughly 0..1, must match tools/train.py.
constexpr float SMALL_UNITS[19] = {1 / 16.f, 1 / 16.f, 1 / 16.f, 1 / 16.f, 1 / 2.f, 1 / 2.f, 1.f,      1 / 4.f, 1 / 2.f, 1 / 2.f,
                                   1 / 8.f,  1 / 8.f,  1 / 8.f,  1 / 8.f,  1 / 8.f, 1 / 2.f, 1 / 2.f, 1 / 2.f, 1 / 2.f};
constexpr float WIDE_UNITS[67] = {
    1 / 16.f, 1 / 16.f, 1 / 16.f, 1 / 16.f,                                                              // mobility
    1 / 4.f,  1 / 2.f,  1 / 2.f,  1.f,      1 / 4.f, 1 / 2.f, 1 / 2.f, 1.f,     1 / 4.f, 1 / 2.f, 1 / 2.f, 1.f,  // attacks by P, N, B
    1 / 4.f,  1 / 2.f,  1 / 2.f,  1.f,      1 / 4.f, 1 / 2.f, 1 / 2.f, 1.f,     1 / 4.f, 1 / 2.f, 1 / 2.f, 1.f,  // by R, Q, K
    1 / 8.f,  1 / 4.f,  1 / 4.f,  1 / 8.f,  1 / 4.f, 1 / 4.f, 1 / 8.f, 1 / 4.f, 1 / 4.f, 1 / 8.f, 1 / 4.f, 1 / 4.f,  // protection
    1 / 4.f,  1 / 2.f,  1 / 2.f,  1 / 4.f,  1 / 2.f,                                                     // loose or outnumbered pieces
    1 / 8.f,  1 / 8.f,  1 / 8.f,  1 / 8.f,  1 / 8.f, 1 / 8.f, 1 / 8.f, 1 / 8.f, 1 / 8.f,                 // around the kings
    1 / 2.f,  1 / 2.f,  1 / 2.f,  1 / 2.f,  1 / 2.f, 1 / 2.f,                                            // safe checks, pins
    1 / 2.f,  1 / 2.f,  1 / 4.f,  1 / 4.f,  1 / 4.f, 1 / 32.f, 1 / 8.f};                                 // pawns, space
constexpr float unit_of(int j) { return EXTRAS == 38 ? SMALL_UNITS[j % 19] : WIDE_UNITS[j % 67]; }

LARK_INLINE u64 fill_up(u64 b) {
    b |= b << 8;
    b |= b << 16;
    return b | b << 32;
}
LARK_INLINE u64 fill_down(u64 b) {
    b |= b >> 8;
    b |= b >> 16;
    return b | b >> 32;
}
LARK_INLINE u64 beside(u64 b) { return (b & ~FILE_A) >> 1 | (b & ~FILE_H) << 1; }

inline void count_attacks(const Position& p, const AttackMaps& m, i16* out) {
    const u64 occ = p.occ();
    const auto put = [&](u64 b) { *out++ = i16(popcount(b)); };
    for (int i = 0; i < 2; ++i) {
        const int c = p.stm ^ i, o = c ^ 1;
        const u64 *a = m.by[c], *t = m.by[o];
        const u64 own = p.by_color[c], opp = p.by_color[o];
        const u64 minors = p.by_type[KNIGHT] | p.by_type[BISHOP], heavy = p.by_type[ROOK] | p.by_type[QUEEN], pawns = p.by_type[PAWN];
        const u64 free = ~own & ~t[PAWN], safe = ~m.every[o] & ~own, ring = t[KING];
        const u64 loose = m.every[c] & ~m.every[o] & opp;
        const u64 exposed = ring & m.every[c] & ~(t[PAWN] | t[KNIGHT] | t[BISHOP] | t[ROOK] | t[QUEEN]);
        for (int type = KNIGHT; type <= QUEEN; ++type) put(a[type] & free);
        if constexpr (EXTRAS == 38) {
            put(a[PAWN] & opp & (minors | heavy));
            put((a[KNIGHT] | a[BISHOP]) & opp & heavy);
            put(a[ROOK] & opp & p.by_type[QUEEN]);
            put(loose & pawns);
            put(loose & minors);
            put(loose & heavy);
            for (int type = KNIGHT; type <= QUEEN; ++type) put(a[type] & ring);
            put(exposed);
        } else {
            for (int type = PAWN; type <= KING; ++type) {
                const u64 hit = a[type] & opp;
                put(hit & pawns);
                put(hit & minors);
                put(hit & p.by_type[ROOK]);
                put(hit & p.by_type[QUEEN]);
            }
            for (const u64 from : {a[PAWN], a[KNIGHT] | a[BISHOP], a[ROOK] | a[QUEEN], a[KING]}) {
                const u64 kept = from & own;
                put(kept & pawns);
                put(kept & minors);
                put(kept & heavy);
            }
            put(loose & pawns);
            put(loose & minors);
            put(loose & heavy);
            const u64 outnumbered = m.twice[c] & ~m.twice[o] & m.every[o] & opp;
            put(outnumbered & pawns);
            put(outnumbered & (minors | heavy));
            for (int type = PAWN; type <= QUEEN; ++type) put(a[type] & ring);
            put(exposed);
            put(ring & m.twice[c]);
            put(a[KING] & own & pawns);
            put(a[KING] & ~own & ~m.every[o]);
        }
        const int k = p.king(o);
        put(a[KNIGHT] & ATT.knight[k] & safe);
        put(a[BISHOP] & m.diagonal[o] & safe);
        put(a[ROOK] & m.straight[o] & safe);
        put(a[QUEEN] & (m.diagonal[o] | m.straight[o]) & safe);
        if constexpr (EXTRAS != 38) {
            // Enemy sliders one step from checking our king, split by who blocks.
            const int home = p.king(c);
            u64 snipers = (rook_attacks(home, occ & ~m.straight[c]) & ~m.straight[c] & opp & heavy) |
                          (bishop_attacks(home, occ & ~m.diagonal[c]) & ~m.diagonal[c] & opp & p.diagonal());
            int pins = 0, screens = 0;
            while (snipers) {
                const bool ours = ATT.between[home][pop_lsb(snipers)] & own;
                pins += ours;
                screens += !ours;
            }
            *out++ = i16(pins);
            *out++ = i16(screens);
            const u64 mine = own & pawns, theirs = opp & pawns, wide = theirs | beside(theirs), files = fill_up(fill_down(mine));
            const u64 passed = mine & ~(c == WHITE ? fill_down(wide >> 8) : fill_up(wide << 8));
            put(passed & (c == WHITE ? RANK_5 | RANK_6 : RANK_4 | RANK_3));
            put(passed & (c == WHITE ? RANK_7 : RANK_2));
            put(passed);
            put(mine & ~beside(files));
            put(mine & (c == WHITE ? fill_up(mine << 8) : fill_down(mine >> 8)));
            put(m.every[c] & ~m.every[o]);
            put(a[PAWN] & (c == WHITE ? RANK_5 | RANK_6 | RANK_7 | RANK_8 : RANK_4 | RANK_3 | RANK_2 | RANK_1));
        }
    }
}

// Integer form of the weights that multiply the statistics, two inputs side by
// side so that one instruction handles both.
struct CountLayer {
    static constexpr float ONE = 4096;
    alignas(64) i16 w[OUT_BUCKETS][EXTRAS / 2 + 1][2 * L3]{};

    explicit CountLayer(const Weights& net) {
        for (int b = 0; b < OUT_BUCKETS; ++b)
            for (int j = 0; j < EXTRAS; ++j)
                for (int k = 0; k < L3; ++k)
                    w[b][j / 2][2 * k + (j & 1)] =
                        i16(std::clamp(std::nearbyint(net.w2[b][2 * L2 + j][k] * unit_of(j) * ONE), -32767.0f, 32767.0f));
    }
    static const CountLayer& get() {
        static const CountLayer layer(weights());
        return layer;
    }
};
static_assert(EXTRAS == 0 || EXTRAS == 38 || EXTRAS == 134);

// Positions of the set bits of every byte, used to list non-zero inputs.
struct BitLists {
    alignas(64) u16 at[256][8]{};
    constexpr BitLists() {
        for (int m = 0; m < 256; ++m) {
            int n = 0;
            for (int b = 0; b < 8; ++b)
                if (m >> b & 1) at[m][n++] = u16(b);
        }
    }
};
inline constexpr BitLists BITS;

#else

constexpr int QA = 511, QB = 512;  // integer scales of the two layers
struct alignas(64) Weights {
    i16 feature[KING_BUCKETS][768][L1];
    i16 feature_bias[L1];
    i16 out[OUT_BUCKETS][2 * L1];
    float out_bias[OUT_BUCKETS];
};

extern "C" const unsigned char lark_net_data[];
inline const Weights& weights() { return *reinterpret_cast<const Weights*>(lark_net_data); }

constexpr int EXTRAS = 0;
struct CountLayer {
    static const CountLayer& get() {
        static const CountLayer layer;
        return layer;
    }
};
inline void count_attacks(const Position&, const AttackMaps&, i16*) {}

#endif


// Orientation of one side's features.
struct View {
    int flip;    // square transform: rank flip and file mirror
    int bucket;
    bool operator==(const View& o) const { return flip == o.flip && bucket == o.bucket; }
};
LARK_INLINE View view_of(int side, int ksq) {
    const int own = side == WHITE ? ksq : ksq ^ 56;
    const int mirror = file_of(own) > 3 ? 7 : 0;
    const int k = own ^ mirror;
    return {(side == WHITE ? 0 : 56) ^ mirror, KING_LAYOUT[rank_of(k) * 4 + file_of(k)]};
}
LARK_INLINE const i16* row(int side, View v, int pc, int sq) {
    const int index = (color_of(pc) ^ side) * 384 + type_of(pc) * 64 + (sq ^ v.flip);
    return weights().feature[v.bucket][index];
}

struct alignas(64) Half {
    i16 v[L1];
};

class Evaluator {
    struct Frame {
        Half half[2];
        Dirty dirty;
        bool ready[2];
        bool mapped = false;
        AttackMaps maps;
    };
    // Loads that match a recent store in the low twelve address bits stall, so
    // parent and child must not lie almost a multiple of 4 KiB apart.
    struct alignas(64) Slot : Frame {
        char gap[sizeof(Frame) % 4096 < 1024 ? 2048 : 64];
    };
    // Last refreshed state per side, mirror and bucket, so that a king move
    // across a boundary only pays for the pieces that changed since.
    struct Cache {
        Half half;
        u64 pieces[12];
    };

    std::array<Slot, MAX_PLY + 4> frames_;
    Cache cache_[2][2][KING_BUCKETS];
    const CountLayer& extra_ = CountLayer::get();

    static void apply(const i16* from, i16* to, const i16* const* add, int adds, const i16* const* sub, int subs) {
        using namespace simd;
        if (adds == 1 && subs == 1) {
            for (int i = 0; i < L1; i += LANES16) store(to + i, sub16(add16(load(from + i), load(add[0] + i)), load(sub[0] + i)));
        } else if (adds == 1 && subs == 2) {
            for (int i = 0; i < L1; i += LANES16)
                store(to + i, sub16(sub16(add16(load(from + i), load(add[0] + i)), load(sub[0] + i)), load(sub[1] + i)));
        } else if (adds == 2 && subs == 2) {
            for (int i = 0; i < L1; i += LANES16)
                store(to + i, sub16(sub16(add16(add16(load(from + i), load(add[0] + i)), load(add[1] + i)), load(sub[0] + i)),
                                    load(sub[1] + i)));
        } else {
            std::memcpy(to, from, sizeof(Half));
        }
    }

    void refresh(const Position& p, int ply, int side) {
        using namespace simd;
        const View v = view_of(side, p.king(side));
        Cache& c = cache_[side][(v.flip & 7) != 0][v.bucket];
        const i16* add[64];  // sized for any board a GUI might send
        const i16* sub[64];
        int adds = 0, subs = 0;
        for (int pc = 0; pc < 12; ++pc) {
            const u64 now = p.pieces(color_of(pc), type_of(pc));
            for (u64 b = now & ~c.pieces[pc]; b;) add[adds++] = row(side, v, pc, pop_lsb(b));
            for (u64 b = c.pieces[pc] & ~now; b;) sub[subs++] = row(side, v, pc, pop_lsb(b));
            c.pieces[pc] = now;
        }
        // Work on a few registers at a time so each stays loaded throughout.
        constexpr int CHUNK = 8 * LANES16 <= L1 ? 8 : 1;
        i16* const h = c.half.v;
        for (int at = 0; at < L1; at += CHUNK * LANES16) {
            Vec r[CHUNK];
            for (int k = 0; k < CHUNK; ++k) r[k] = load(h + at + k * LANES16);
            for (int j = 0; j < adds; ++j)
                for (int k = 0; k < CHUNK; ++k) r[k] = add16(r[k], load(add[j] + at + k * LANES16));
            for (int j = 0; j < subs; ++j)
                for (int k = 0; k < CHUNK; ++k) r[k] = sub16(r[k], load(sub[j] + at + k * LANES16));
            for (int k = 0; k < CHUNK; ++k) store(h + at + k * LANES16, r[k]);
        }
        std::memcpy(frames_[ply].half[side].v, h, sizeof(Half));
        frames_[ply].ready[side] = true;
    }

    void update(const Position* stack, int ply, int side) {
        // Walk back to the newest usable ancestor, unless our king changed
        // its view on the way, in which case only a refresh is correct.
        int from = ply;
        while (from > 0 && !frames_[from].ready[side]) {
            const Dirty& d = frames_[from].dirty;
            if (d.subs && d.sub[0].pc == make_piece(side, KING) &&
                !(view_of(side, d.sub[0].sq) == view_of(side, d.add[0].sq))) {
                refresh(stack[ply], ply, side);
                return;
            }
            --from;
        }
        const View v = view_of(side, stack[ply].king(side));
        for (int i = from + 1; i <= ply; ++i) {
            const Dirty& d = frames_[i].dirty;
            const i16* add[2];
            const i16* sub[2];
            for (int k = 0; k < d.adds; ++k) add[k] = row(side, v, d.add[k].pc, d.add[k].sq);
            for (int k = 0; k < d.subs; ++k) sub[k] = row(side, v, d.sub[k].pc, d.sub[k].sq);
            apply(frames_[i - 1].half[side].v, frames_[i].half[side].v, add, d.adds, sub, d.subs);
            frames_[i].ready[side] = true;
        }
    }

#if defined(LARK_NET_L2)
    static int output(const Half& us, const Half& them, int bucket, const i16* counts, const CountLayer& extra) {
        const Weights& w = weights();
        constexpr int HALF = L1 / 2;
        alignas(64) u8 in[L1];
        alignas(64) u16 active[L1 / 4 + 16];
        int count = 0;
        const Half* const halves[2] = {&us, &them};
        alignas(64) i32 sums[L2]{};
        alignas(64) float h[2 * L2], g[L3];
        constexpr float UNIT = 1.0f / (255.0f * 255.0f / 512.0f * 64.0f);

#if defined(__AVX2__) && defined(__FMA__)
        const __m256i lo = _mm256_setzero_si256(), hi = _mm256_set1_epi16(255);
        __m128i base = _mm_setzero_si128();
        const __m128i eight = _mm_set1_epi16(8);
        for (int side = 0; side < 2; ++side) {
            const i16* a = halves[side]->v;
            for (int i = 0; i < HALF; i += 32) {
                const auto product = [&](int at) {
                    const __m256i x = _mm256_min_epi16(_mm256_max_epi16(simd::load(a + at), lo), hi);
                    const __m256i y = _mm256_min_epi16(_mm256_max_epi16(simd::load(a + HALF + at), lo), hi);
                    return _mm256_mulhi_epi16(_mm256_slli_epi16(x, 7), y);
                };
                const __m256i p = _mm256_permute4x64_epi64(_mm256_packus_epi16(product(i), product(i + 16)), 0xD8);
                simd::store(in + side * HALF + i, p);
                const unsigned mask = unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(_mm256_cmpgt_epi32(p, lo))));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(active + count),
                                 _mm_add_epi16(base, _mm_load_si128(reinterpret_cast<const __m128i*>(BITS.at[mask]))));
                count += popcount(mask);
                base = _mm_add_epi16(base, eight);
            }
        }
        static_assert(L2 % 8 == 0 && L3 % 8 == 0);
        constexpr int R = L2 / 8;
        __m256i acc[R];
        for (int k = 0; k < R; ++k) acc[k] = lo;
#if !defined(__AVXVNNI__)
        const __m256i ones = _mm256_set1_epi16(1);
#endif
        for (int n = 0; n < count; ++n) {
            const int at = active[n];
            i32 four;
            std::memcpy(&four, in + 4 * at, 4);
            const __m256i x = _mm256_set1_epi32(four);
            const i8* row = w.w1[bucket][at];
            for (int k = 0; k < R; ++k) {
                const __m256i y = simd::load(row + 32 * k);
#if defined(__AVXVNNI__)
                acc[k] = _mm256_dpbusd_avx_epi32(acc[k], x, y);
#else
                acc[k] = _mm256_add_epi32(acc[k], _mm256_madd_epi16(_mm256_maddubs_epi16(x, y), ones));
#endif
            }
        }
        const __m256 zero = _mm256_setzero_ps(), one = _mm256_set1_ps(1.0f);
        const auto clamp01 = [&](__m256 v) { return _mm256_min_ps(_mm256_max_ps(v, zero), one); };
        for (int k = 0; k < R; ++k) {
            const __m256 v = _mm256_fmadd_ps(_mm256_cvtepi32_ps(acc[k]), _mm256_set1_ps(UNIT), _mm256_load_ps(w.b1[bucket] + 8 * k));
            _mm256_store_ps(h + 8 * k, clamp01(v));
            _mm256_store_ps(h + L2 + 8 * k, clamp01(_mm256_mul_ps(v, v)));
        }
        constexpr int S = L3 / 8;
        // Two sets of sums, so that additions need not wait for each other.
        __m256 z[S], z2[S];
        for (int k = 0; k < S; ++k) {
            z[k] = _mm256_load_ps(w.b2[bucket] + 8 * k);
            z2[k] = zero;
        }
        for (int j = 0; j < 2 * L2; j += 2) {
            const __m256 x = _mm256_broadcast_ss(h + j), y = _mm256_broadcast_ss(h + j + 1);
            for (int k = 0; k < S; ++k) {
                z[k] = _mm256_fmadd_ps(x, _mm256_load_ps(w.w2[bucket][j] + 8 * k), z[k]);
                z2[k] = _mm256_fmadd_ps(y, _mm256_load_ps(w.w2[bucket][j + 1] + 8 * k), z2[k]);
            }
        }
        for (int k = 0; k < S; ++k) z[k] = _mm256_add_ps(z[k], z2[k]);
        if constexpr (EXTRAS > 0) {
            __m256i sum[S];
            for (int k = 0; k < S; ++k) sum[k] = lo;
            alignas(16) u16 live[EXTRAS / 2 + 16];
            int filled = 0;
            __m128i first = _mm_setzero_si128();
            for (int j = 0; j < EXTRAS / 2; j += 8) {
                const __m256i empty = _mm256_cmpeq_epi32(simd::load(counts + 2 * j), lo);
                const unsigned mask = unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(empty))) ^ 255u;
                _mm_storeu_si128(reinterpret_cast<__m128i*>(live + filled),
                                 _mm_add_epi16(first, _mm_load_si128(reinterpret_cast<const __m128i*>(BITS.at[mask]))));
                filled += popcount(mask);
                first = _mm_add_epi16(first, eight);
            }
            for (int i = 0; i < filled; ++i) {
                const int j = live[i];
                i32 two;
                std::memcpy(&two, counts + 2 * j, 4);
                const __m256i x = _mm256_set1_epi32(two);
                for (int k = 0; k < S; ++k)
                    sum[k] = _mm256_add_epi32(sum[k], _mm256_madd_epi16(x, simd::load(extra.w[bucket][j] + 16 * k)));
            }
            for (int k = 0; k < S; ++k)
                z[k] = _mm256_fmadd_ps(_mm256_cvtepi32_ps(sum[k]), _mm256_set1_ps(1.0f / CountLayer::ONE), z[k]);
        }
        __m256 total = zero;
        for (int k = 0; k < S; ++k) {
            const __m256 v = clamp01(z[k]);
            total = _mm256_fmadd_ps(_mm256_mul_ps(v, v), _mm256_load_ps(w.w3[bucket] + 8 * k), total);
        }
        _mm256_store_ps(g, total);
        const float out = w.b3[bucket] + ((g[0] + g[4]) + (g[1] + g[5])) + ((g[2] + g[6]) + (g[3] + g[7]));
        (void)sums;
        (void)counts;
        (void)extra;
#else
#if defined(__SSE2__)
        const __m128i lo = _mm_setzero_si128(), hi = _mm_set1_epi16(255);
        for (int side = 0; side < 2; ++side) {
            const i16* a = halves[side]->v;
            for (int i = 0; i < HALF; i += 16) {
                const auto product = [&](int at) {
                    const __m128i x = _mm_min_epi16(_mm_max_epi16(simd::load(a + at), lo), hi);
                    const __m128i y = _mm_min_epi16(_mm_max_epi16(simd::load(a + HALF + at), lo), hi);
                    return _mm_mulhi_epi16(_mm_slli_epi16(x, 7), y);
                };
                const __m128i p = _mm_packus_epi16(product(i), product(i + 8));
                simd::store(in + side * HALF + i, p);
                const int empty = _mm_movemask_ps(_mm_castsi128_ps(_mm_cmpeq_epi32(p, lo)));
                for (int k = 0; k < 4; ++k) {
                    active[count] = u16((side * HALF + i) / 4 + k);
                    count += ~empty >> k & 1;
                }
            }
        }
        for (int n = 0; n < count; ++n) {
            i32 four;
            std::memcpy(&four, in + 4 * active[n], 4);
            const __m128i x = _mm_unpacklo_epi8(_mm_set1_epi32(four), lo);
            const i8* row = w.w1[bucket][active[n]];
            for (int k = 0; k < L2; k += 4) {
                const __m128i y = simd::load(row + 4 * k), sign = _mm_cmpgt_epi8(lo, y);
                const __m128 a = _mm_castsi128_ps(_mm_madd_epi16(x, _mm_unpacklo_epi8(y, sign)));
                const __m128 b = _mm_castsi128_ps(_mm_madd_epi16(x, _mm_unpackhi_epi8(y, sign)));
                const __m128i both = _mm_add_epi32(_mm_castps_si128(_mm_shuffle_ps(a, b, 0x88)), _mm_castps_si128(_mm_shuffle_ps(a, b, 0xDD)));
                simd::store(sums + k, _mm_add_epi32(simd::load(sums + k), both));
            }
        }
#else
        for (int side = 0; side < 2; ++side) {
            const i16* a = halves[side]->v;
            for (int i = 0; i < HALF; ++i)
                in[side * HALF + i] = u8(std::clamp<int>(a[i], 0, 255) * std::clamp<int>(a[HALF + i], 0, 255) >> 9);
        }
        for (int at = 0; at < L1 / 4; ++at) {
            i32 four;
            std::memcpy(&four, in + 4 * at, 4);
            if (four) active[count++] = u16(at);
        }
        for (int n = 0; n < count; ++n) {
            const u8* x = in + 4 * active[n];
            const i8* row = w.w1[bucket][active[n]];
            for (int k = 0; k < L2; ++k)
                sums[k] += x[0] * row[4 * k] + x[1] * row[4 * k + 1] + x[2] * row[4 * k + 2] + x[3] * row[4 * k + 3];
        }
#endif
        for (int k = 0; k < L2; ++k) {
            const float v = float(sums[k]) * UNIT + w.b1[bucket][k];
            h[k] = std::clamp(v, 0.0f, 1.0f);
            h[L2 + k] = std::clamp(v * v, 0.0f, 1.0f);
        }
        std::memcpy(g, w.b2[bucket], sizeof(g));
        for (int j = 0; j < 2 * L2; ++j)
            for (int k = 0; k < L3; ++k) g[k] += h[j] * w.w2[bucket][j][k];
        if constexpr (EXTRAS > 0) {
            alignas(64) i32 total[L3]{};
            for (int j = 0; j < EXTRAS; j += 2) {
                if (!(counts[j] | counts[j + 1])) continue;
                const i16* row = extra.w[bucket][j / 2];
#if defined(__SSE2__)
                i32 two;
                std::memcpy(&two, counts + j, 4);
                for (int k = 0; k < L3; k += 4)
                    simd::store(total + k, _mm_add_epi32(simd::load(total + k), _mm_madd_epi16(_mm_set1_epi32(two), simd::load(row + 2 * k))));
#else
                for (int k = 0; k < L3; ++k) total[k] += counts[j] * row[2 * k] + counts[j + 1] * row[2 * k + 1];
#endif
            }
            for (int k = 0; k < L3; ++k) g[k] += float(total[k]) * (1.0f / CountLayer::ONE);
        }
        float out = w.b3[bucket];
        for (int k = 0; k < L3; ++k) {
            const float v = std::clamp(g[k], 0.0f, 1.0f);
            out += v * v * w.w3[bucket][k];
        }
#endif
        return int(out * SCALE);
    }
#else
    static int output(const Half& us, const Half& them, int bucket, const i16*, const CountLayer&) {
        using namespace simd;
        const Weights& w = weights();
        const Vec lo = zero(), hi = set16(QA);
        Vec sum = zero();
        const Half* const halves[2] = {&us, &them};
        for (int side = 0; side < 2; ++side) {
            const i16* a = halves[side]->v;
            const i16* o = w.out[bucket] + side * L1;
            for (int i = 0; i < L1; i += LANES16) {
                const Vec v = min16(max16(load(a + i), lo), hi);
                // v * v / 8 fits 15 bits, leaving 16 bits for the weight.
                sum = add32(sum, madd16(mulhi_u16(shl16<6>(v), shl16<7>(v)), load(o + i)));
            }
        }
        constexpr float UNIT = 1.0f / (float(QA) * float(QA) / 8.0f * float(QB));
        return int((float(sum32(sum)) * UNIT + w.out_bias[bucket]) * SCALE);
    }
#endif

   public:
    Evaluator() { clear_cache(); }

    void clear_cache() {
        for (auto& a : cache_)
            for (auto& b : a)
                for (Cache& c : b) {
                    std::memcpy(c.half.v, weights().feature_bias, sizeof(Half));
                    std::memset(c.pieces, 0, sizeof(c.pieces));
                }
    }

    void reset(const Position& p) {
        frames_[0].dirty = Dirty{};
        frames_[0].mapped = false;
        refresh(p, 0, WHITE);
        refresh(p, 0, BLACK);
    }

    // Call before making the move that leads to `ply`, then fill the result.
    Dirty& push(int ply) {
        Frame& f = frames_[ply];
        f.ready[0] = f.ready[1] = f.mapped = false;
        return f.dirty;
    }

    // `stack` holds the positions of the current line, indexed by ply.
    int evaluate(const Position* stack, int ply) {
        for (int side = 0; side < 2; ++side)
            if (!frames_[ply].ready[side]) update(stack, ply, side);
        const Position& p = stack[ply];
        Frame& f = frames_[ply];
        const int bucket = std::clamp((p.piece_count() - 2) * OUT_BUCKETS / 31, 0, OUT_BUCKETS - 1);
        alignas(64) i16 counts[EXTRAS + 16];
        if constexpr (EXTRAS > 0) {
            if (!f.mapped) {
                f.maps.find(p);
                f.mapped = true;
                if (!p.in_check()) p.set_threats(f.maps.every[p.stm ^ 1]);
            }
            std::memset(counts + EXTRAS, 0, sizeof(counts) - EXTRAS * sizeof(i16));
            count_attacks(p, f.maps, counts);
        }
        return output(f.half[p.stm], f.half[p.stm ^ 1], bucket, counts, extra_);
    }

    // Attack maps of a position on the current line, if it was evaluated.
    const AttackMaps* attacks(int ply) const { return EXTRAS > 0 && frames_[ply].mapped ? &frames_[ply].maps : nullptr; }
};

#endif

}  // namespace LARK_NS::nnue
