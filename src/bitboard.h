// Bitboard helpers and attack tables.
//
// Sliding attacks use one table indexed by PEXT where LARK_PEXT is set and by
// magic multiplication elsewhere. The magics below were found by
// tools/find_magics.cpp in this repository.
#pragma once

#include "common.h"

#if defined(LARK_PEXT)
#include <immintrin.h>
#endif

namespace LARK_NS {

constexpr u64 FILE_A = 0x0101010101010101ULL;
constexpr u64 FILE_H = FILE_A << 7;
constexpr u64 RANK_1 = 0xFFULL;
constexpr u64 RANK_2 = RANK_1 << 8, RANK_3 = RANK_1 << 16, RANK_4 = RANK_1 << 24;
constexpr u64 RANK_5 = RANK_1 << 32, RANK_6 = RANK_1 << 40, RANK_7 = RANK_1 << 48;
constexpr u64 RANK_8 = RANK_1 << 56;
constexpr u64 LIGHT_SQUARES = 0x55AA55AA55AA55AAULL;

LARK_INLINE int popcount(u64 b) {
#if defined(__x86_64__) && !defined(__POPCNT__)
    // Inline sums beat the library call used when the instruction is missing.
    b -= b >> 1 & 0x5555555555555555ULL;
    b = (b & 0x3333333333333333ULL) + (b >> 2 & 0x3333333333333333ULL);
    b = (b + (b >> 4)) & 0x0F0F0F0F0F0F0F0FULL;
    return int(b * 0x0101010101010101ULL >> 56);
#else
    return std::popcount(b);
#endif
}
LARK_INLINE int lsb(u64 b) { return __builtin_ctzll(b); }
LARK_INLINE int pop_lsb(u64& b) {
    const int s = __builtin_ctzll(b);
    b &= b - 1;
    return s;
}
LARK_INLINE bool several(u64 b) { return b & (b - 1); }

constexpr u64 shift_up(int color, u64 b) { return color == WHITE ? b << 8 : b >> 8; }
constexpr u64 pawn_attacks_bb(int color, u64 b) {
    return color == WHITE ? ((b & ~FILE_A) << 7) | ((b & ~FILE_H) << 9)
                          : ((b & ~FILE_A) >> 9) | ((b & ~FILE_H) >> 7);
}

// Plain ray walker. Fills the tables and serves as the reference in the tests.
constexpr u64 ray_attacks(int sq, u64 occ, bool diagonal) {
    constexpr int D[2][4][2] = {{{0, 1}, {0, -1}, {1, 0}, {-1, 0}},
                                {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}}};
    u64 out = 0;
    for (const auto& d : D[diagonal]) {
        int f = file_of(sq) + d[0], r = rank_of(sq) + d[1];
        while (f >= 0 && f < 8 && r >= 0 && r < 8) {
            out |= bit(make_sq(f, r));
            if (occ & bit(make_sq(f, r))) break;
            f += d[0];
            r += d[1];
        }
    }
    return out;
}

// Blockers that matter: the empty-board rays without their final squares.
constexpr u64 relevant_mask(int sq, bool diagonal) {
    const u64 edges = ((RANK_1 | RANK_8) & ~(RANK_1 << (8 * rank_of(sq)))) |
                      ((FILE_A | FILE_H) & ~(FILE_A << file_of(sq)));
    return ray_attacks(sq, 0, diagonal) & ~edges;
}

#include "magics.inc"

struct Slider {
    u64 mask;
    u64 magic;
    u32 offset;
    u32 shift;

    LARK_INLINE u32 index(u64 occ) const {
#if defined(LARK_PEXT)
        return offset + u32(_pext_u64(occ, mask));
#else
        return offset + u32(((occ & mask) * magic) >> shift);
#endif
    }
};

struct AttackTables {
    u64 pawn[2][64];
    u64 knight[64];
    u64 king[64];
    u64 between[64][64];  // strictly between two aligned squares
    u64 line[64][64];     // the full line through two aligned squares
    Slider rook[64];
    Slider bishop[64];
    alignas(64) u64 slides[107648];

    void init() {
        for (int s = 0; s < 64; ++s) {
            pawn[WHITE][s] = pawn_attacks_bb(WHITE, bit(s));
            pawn[BLACK][s] = pawn_attacks_bb(BLACK, bit(s));
            knight[s] = king[s] = 0;
            for (int t = 0; t < 64; ++t) {
                const int df = std::abs(file_of(s) - file_of(t));
                const int dr = std::abs(rank_of(s) - rank_of(t));
                if (df * dr == 2) knight[s] |= bit(t);
                if (std::max(df, dr) == 1) king[s] |= bit(t);
            }
        }
        u32 offset = 0;
        for (int diagonal = 0; diagonal < 2; ++diagonal) {
            for (int s = 0; s < 64; ++s) {
                Slider& e = diagonal ? bishop[s] : rook[s];
                e.mask = relevant_mask(s, diagonal);
                e.magic = diagonal ? BISHOP_MAGIC[s] : ROOK_MAGIC[s];
                e.shift = u32(64 - popcount(e.mask));
                e.offset = offset;
                offset += 1u << popcount(e.mask);
                u64 occ = 0;
                do {
                    slides[e.index(occ)] = ray_attacks(s, occ, diagonal);
                    occ = (occ - e.mask) & e.mask;
                } while (occ);
            }
        }
        for (int s = 0; s < 64; ++s)
            for (int t = 0; t < 64; ++t) {
                between[s][t] = line[s][t] = 0;
                for (int diagonal = 0; diagonal < 2; ++diagonal)
                    if (s != t && (ray_attacks(s, 0, diagonal) & bit(t))) {
                        between[s][t] = ray_attacks(s, bit(t), diagonal) & ray_attacks(t, bit(s), diagonal);
                        line[s][t] = (ray_attacks(s, 0, diagonal) & ray_attacks(t, 0, diagonal)) | bit(s) | bit(t);
                    }
            }
    }
};

inline AttackTables ATT;  // filled by init_tables()

LARK_INLINE u64 rook_attacks(int sq, u64 occ) { return ATT.slides[ATT.rook[sq].index(occ)]; }
LARK_INLINE u64 bishop_attacks(int sq, u64 occ) { return ATT.slides[ATT.bishop[sq].index(occ)]; }

LARK_INLINE u64 piece_attacks(int type, int sq, u64 occ) {
    switch (type) {
        case KNIGHT: return ATT.knight[sq];
        case BISHOP: return bishop_attacks(sq, occ);
        case ROOK: return rook_attacks(sq, occ);
        case QUEEN: return bishop_attacks(sq, occ) | rook_attacks(sq, occ);
        case KING: return ATT.king[sq];
        default: return 0;
    }
}

}  // namespace LARK_NS
