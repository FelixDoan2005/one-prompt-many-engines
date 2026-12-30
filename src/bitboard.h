// Tidewater - bitboard attack tables (own magic numbers, found at startup with a fixed seed)
#pragma once
#include "types.h"

constexpr Bitboard FILE_A_BB = 0x0101010101010101ULL;
constexpr Bitboard FILE_H_BB = FILE_A_BB << 7;
constexpr Bitboard RANK_1_BB = 0xFFULL;
constexpr Bitboard RANK_8_BB = RANK_1_BB << 56;
constexpr Bitboard file_bb(int f) { return FILE_A_BB << f; }
constexpr Bitboard rank_bb(int r) { return RANK_1_BB << (8 * r); }

struct Magic {
    Bitboard mask;
    Bitboard magic;
    Bitboard* attacks;
    unsigned shift;
    unsigned index(Bitboard occ) const { return unsigned(((occ & mask) * magic) >> shift); }
};

extern Magic RookMagics[64];
extern Magic BishopMagics[64];
extern Bitboard PawnAttacks[2][64];
extern Bitboard KnightAttacks[64];
extern Bitboard KingAttacks[64];
extern Bitboard BetweenBB[64][64];  // squares strictly between a and b (empty if not aligned)
extern Bitboard LineBB[64][64];     // full line through a and b (empty if not aligned)
extern int SqDist[64][64];

void init_bitboards();

inline Bitboard rook_attacks(int s, Bitboard occ) { return RookMagics[s].attacks[RookMagics[s].index(occ)]; }
inline Bitboard bishop_attacks(int s, Bitboard occ) { return BishopMagics[s].attacks[BishopMagics[s].index(occ)]; }
inline Bitboard queen_attacks(int s, Bitboard occ) { return rook_attacks(s, occ) | bishop_attacks(s, occ); }

// Reference ray walker (used for verification)
Bitboard slow_rook_attacks(int s, Bitboard occ);
Bitboard slow_bishop_attacks(int s, Bitboard occ);

inline Bitboard attacks_of(PieceType pt, int s, Bitboard occ) {
    switch (pt) {
        case KNIGHT: return KnightAttacks[s];
        case BISHOP: return bishop_attacks(s, occ);
        case ROOK: return rook_attacks(s, occ);
        case QUEEN: return queen_attacks(s, occ);
        case KING: return KingAttacks[s];
        default: return 0;
    }
}

template <Color C> constexpr Bitboard shift_up(Bitboard b) { return C == WHITE ? b << 8 : b >> 8; }
inline Bitboard shift_north(Bitboard b) { return b << 8; }
inline Bitboard shift_south(Bitboard b) { return b >> 8; }
inline Bitboard shift_east(Bitboard b) { return (b & ~FILE_H_BB) << 1; }
inline Bitboard shift_west(Bitboard b) { return (b & ~FILE_A_BB) >> 1; }

inline Bitboard pawn_attacks_bb(Color c, Bitboard pawns) {
    if (c == WHITE) return ((pawns & ~FILE_A_BB) << 7) | ((pawns & ~FILE_H_BB) << 9);
    return ((pawns & ~FILE_A_BB) >> 9) | ((pawns & ~FILE_H_BB) >> 7);
}

// Fill helpers
inline Bitboard fill_north(Bitboard b) { b |= b << 8; b |= b << 16; b |= b << 32; return b; }
inline Bitboard fill_south(Bitboard b) { b |= b >> 8; b |= b >> 16; b |= b >> 32; return b; }
