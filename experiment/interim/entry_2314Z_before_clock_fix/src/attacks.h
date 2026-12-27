// Every attack on the board, found once per position and shared by the
// evaluation, the move ordering and the history tables.
#pragma once

#include "position.h"

namespace LARK_NS {

struct AttackMaps {
    u64 by[2][6];                  // squares attacked, per colour and piece type
    u64 every[2], twice[2];        // attacked by any piece, by two or more
    u64 straight[2], diagonal[2];  // open lines leaving each king

    void find(const Position& p) {
        const u64 occ = p.occ();
        for (int c = 0; c < 2; ++c) {
            const u64 pawns = p.pieces(c, PAWN);
            const u64 left = c == WHITE ? (pawns & ~FILE_A) << 7 : (pawns & ~FILE_A) >> 9;
            const u64 right = c == WHITE ? (pawns & ~FILE_H) << 9 : (pawns & ~FILE_H) >> 7;
            u64 one = left | right, two = left & right;
            by[c][PAWN] = one;
            const auto add = [&](u64& type, u64 squares) {
                type |= squares;
                two |= one & squares;
                one |= squares;
            };
            u64 n = 0, b = 0, r = 0, q = 0;
            for (u64 s = p.pieces(c, KNIGHT); s;) add(n, ATT.knight[pop_lsb(s)]);
            for (u64 s = p.pieces(c, BISHOP); s;) add(b, bishop_attacks(pop_lsb(s), occ));
            for (u64 s = p.pieces(c, ROOK); s;) add(r, rook_attacks(pop_lsb(s), occ));
            for (u64 s = p.pieces(c, QUEEN); s;) {
                const int sq = pop_lsb(s);
                add(q, bishop_attacks(sq, occ) | rook_attacks(sq, occ));
            }
            const int k = p.king(c);
            two |= one & ATT.king[k];
            by[c][KNIGHT] = n;
            by[c][BISHOP] = b;
            by[c][ROOK] = r;
            by[c][QUEEN] = q;
            by[c][KING] = ATT.king[k];
            every[c] = one | ATT.king[k];
            twice[c] = two;
            straight[c] = rook_attacks(k, occ);
            diagonal[c] = bishop_attacks(k, occ);
        }
    }
};

}  // namespace LARK_NS
