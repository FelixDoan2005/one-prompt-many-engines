#pragma once

#include "types.h"

constexpr Bitboard bit(int s) { return 1ULL << s; }

constexpr Bitboard FILE_A_BB = 0x0101010101010101ULL;
constexpr Bitboard FILE_H_BB = FILE_A_BB << 7;
constexpr Bitboard RANK_1_BB = 0xFFULL;
constexpr Bitboard fileBB(int f) { return FILE_A_BB << f; }
constexpr Bitboard rankBB(int r) { return RANK_1_BB << (8 * r); }
constexpr Bitboard DARK_SQUARES_BB = 0xAA55AA55AA55AA55ULL;

inline int lsb(Bitboard b) { return std::countr_zero(b); }
inline int popLsb(Bitboard& b) {
    int s = std::countr_zero(b);
    b &= b - 1;
    return s;
}
inline int popcount(Bitboard b) { return std::popcount(b); }
inline bool moreThanOne(Bitboard b) { return (b & (b - 1)) != 0; }

constexpr Bitboard shiftUp(Color c, Bitboard b) { return c == WHITE ? b << 8 : b >> 8; }
constexpr Bitboard pawnAttacksBB(Color c, Bitboard b) {
    return c == WHITE ? (((b & ~FILE_A_BB) << 7) | ((b & ~FILE_H_BB) << 9))
                      : (((b & ~FILE_A_BB) >> 9) | ((b & ~FILE_H_BB) >> 7));
}

struct Magic {
    Bitboard mask;
    Bitboard magic;
    Bitboard* table;
    unsigned shift;
    Bitboard attacks(Bitboard occ) const { return table[((occ & mask) * magic) >> shift]; }
};

extern Magic BishopMagics[64];
extern Magic RookMagics[64];
extern Bitboard PawnAttackTable[2][64];
extern Bitboard KnightAttackTable[64];
extern Bitboard KingAttackTable[64];
extern Bitboard BetweenTable[64][64];  // squares strictly between two aligned squares
extern Bitboard LineTable[64][64];     // full line through two aligned squares, else 0

inline Bitboard bishopAttacks(int s, Bitboard occ) { return BishopMagics[s].attacks(occ); }
inline Bitboard rookAttacks(int s, Bitboard occ) { return RookMagics[s].attacks(occ); }
inline Bitboard queenAttacks(int s, Bitboard occ) { return bishopAttacks(s, occ) | rookAttacks(s, occ); }

inline Bitboard pieceAttacks(PieceType pt, int s, Bitboard occ) {
    switch (pt) {
    case KNIGHT: return KnightAttackTable[s];
    case BISHOP: return bishopAttacks(s, occ);
    case ROOK: return rookAttacks(s, occ);
    case QUEEN: return queenAttacks(s, occ);
    case KING: return KingAttackTable[s];
    default: return 0;
    }
}

// Reference ray walker used to build the magic tables and to test them.
Bitboard slidingAttacksSlow(int sq, Bitboard occ, bool bishop);

void initBitboards();
