// Tidewater - move generation
#include "movegen.h"

namespace {

template <GenType T>
inline void add_promos(MoveList& list, int from, int to, bool cap) {
    int base = cap ? F_PROMO_CAPTURE : F_PROMO;
    if (T != GEN_QUIET) list.add(make_move(from, to, base + 3));
    if (T != GEN_NOISY) {
        list.add(make_move(from, to, base + 0));
        list.add(make_move(from, to, base + 1));
        list.add(make_move(from, to, base + 2));
    }
}

template <GenType T>
void gen_pawns(const Position& pos, MoveList& list, Bitboard mask) {
    Color us = pos.stm, them = ~us;
    Bitboard pawns = pos.pieces(us, PAWN);
    Bitboard enemies = pos.pieces(them) & mask;
    Bitboard empty = ~pos.pieces();
    Bitboard rank7 = us == WHITE ? rank_bb(6) : rank_bb(1);
    Bitboard rank3 = us == WHITE ? rank_bb(2) : rank_bb(5);
    int up = pawn_push(us);
    int upLeft = us == WHITE ? 7 : -9;   // capture towards file a
    int upRight = us == WHITE ? 9 : -7;  // capture towards file h
    Bitboard promoPawns = pawns & rank7;
    Bitboard normal = pawns & ~rank7;

    auto shift = [&](Bitboard b, int d) -> Bitboard { return d > 0 ? b << d : b >> (-d); };

    if (T != GEN_NOISY) {
        Bitboard single = shift(normal, up) & empty;
        Bitboard dbl = shift(single & rank3, up) & empty & mask;
        single &= mask;
        while (single) { int to = pop_lsb(single); list.add(make_move(to - up, to, F_QUIET)); }
        while (dbl) { int to = pop_lsb(dbl); list.add(make_move(to - 2 * up, to, F_DOUBLE)); }
    }
    if (T != GEN_QUIET) {
        Bitboard l = shift(normal & ~FILE_A_BB, upLeft) & enemies;
        Bitboard r = shift(normal & ~FILE_H_BB, upRight) & enemies;
        while (l) { int to = pop_lsb(l); list.add(make_move(to - upLeft, to, F_CAPTURE)); }
        while (r) { int to = pop_lsb(r); list.add(make_move(to - upRight, to, F_CAPTURE)); }
        if (pos.st->ep != NO_SQ) {
            Bitboard c = PawnAttacks[them][pos.st->ep] & normal;
            while (c) { int from = pop_lsb(c); list.add(make_move(from, pos.st->ep, F_EP)); }
        }
    }
    if (promoPawns) {
        Bitboard push = shift(promoPawns, up) & empty & mask;
        Bitboard l = shift(promoPawns & ~FILE_A_BB, upLeft) & enemies;
        Bitboard r = shift(promoPawns & ~FILE_H_BB, upRight) & enemies;
        while (push) { int to = pop_lsb(push); add_promos<T>(list, to - up, to, false); }
        while (l) { int to = pop_lsb(l); add_promos<T>(list, to - upLeft, to, true); }
        while (r) { int to = pop_lsb(r); add_promos<T>(list, to - upRight, to, true); }
    }
}

template <GenType T>
void gen_pieces(const Position& pos, MoveList& list, Bitboard mask) {
    Color us = pos.stm, them = ~us;
    Bitboard occ = pos.pieces();
    Bitboard tgt = 0;
    if (T != GEN_QUIET) tgt |= pos.pieces(them);
    if (T != GEN_NOISY) tgt |= ~occ;
    tgt &= mask;
    Bitboard enemies = pos.pieces(them);
    for (int pt = KNIGHT; pt <= QUEEN; pt++) {
        Bitboard b = pos.pieces(us, PieceType(pt));
        while (b) {
            int from = pop_lsb(b);
            Bitboard att = attacks_of(PieceType(pt), from, occ) & tgt;
            while (att) {
                int to = pop_lsb(att);
                list.add(make_move(from, to, (enemies & sq_bb(to)) ? F_CAPTURE : F_QUIET));
            }
        }
    }
}

}  // namespace

template <GenType T>
void generate(const Position& pos, MoveList& list) {
    Color us = pos.stm, them = ~us;
    int ksq = pos.king_sq(us);
    Bitboard checkers = pos.st->checkers;
    Bitboard occ = pos.pieces();
    // King moves
    {
        Bitboard tgt = 0;
        if (T != GEN_QUIET) tgt |= pos.pieces(them);
        if (T != GEN_NOISY) tgt |= ~occ;
        Bitboard att = KingAttacks[ksq] & tgt;
        while (att) {
            int to = pop_lsb(att);
            list.add(make_move(ksq, to, (pos.pieces(them) & sq_bb(to)) ? F_CAPTURE : F_QUIET));
        }
    }
    Bitboard mask = ~0ULL;
    if (checkers) {
        if (more_than_one(checkers)) return;
        mask = BetweenBB[ksq][lsb(checkers)] | checkers;
    }
    gen_pawns<T>(pos, list, mask);
    gen_pieces<T>(pos, list, mask);
    if (T != GEN_NOISY && !checkers) {
        int cr = pos.st->castling;
        if (us == WHITE) {
            if ((cr & WK_CASTLE) && !(occ & (sq_bb(F1) | sq_bb(G1))) && !pos.attacked_by(them, F1) &&
                !pos.attacked_by(them, G1))
                list.add(make_move(E1, G1, F_KCASTLE));
            if ((cr & WQ_CASTLE) && !(occ & (sq_bb(B1) | sq_bb(C1) | sq_bb(D1))) && !pos.attacked_by(them, D1) &&
                !pos.attacked_by(them, C1))
                list.add(make_move(E1, C1, F_QCASTLE));
        } else {
            if ((cr & BK_CASTLE) && !(occ & (sq_bb(F8) | sq_bb(G8))) && !pos.attacked_by(them, F8) &&
                !pos.attacked_by(them, G8))
                list.add(make_move(E8, G8, F_KCASTLE));
            if ((cr & BQ_CASTLE) && !(occ & (sq_bb(B8) | sq_bb(C8) | sq_bb(D8))) && !pos.attacked_by(them, D8) &&
                !pos.attacked_by(them, C8))
                list.add(make_move(E8, C8, F_QCASTLE));
        }
    }
}

template void generate<GEN_NOISY>(const Position&, MoveList&);
template void generate<GEN_QUIET>(const Position&, MoveList&);
template void generate<GEN_ALL>(const Position&, MoveList&);

void generate_legal(const Position& pos, MoveList& list) {
    MoveList all;
    generate<GEN_ALL>(pos, all);
    list.size = 0;
    for (int i = 0; i < all.size; i++)
        if (pos.is_legal(all.moves[i].move)) list.add(all.moves[i].move);
}

uint64_t perft(Position& pos, int depth) {
    if (depth == 0) return 1;
    MoveList list;
    generate<GEN_ALL>(pos, list);
    uint64_t n = 0;
    for (int i = 0; i < list.size; i++) {
        Move m = list.moves[i].move;
        if (!pos.is_legal(m)) continue;
        if (depth == 1) { n++; continue; }
        pos.make_move(m);
        n += perft(pos, depth - 1);
        pos.unmake_move(m);
    }
    return n;
}
