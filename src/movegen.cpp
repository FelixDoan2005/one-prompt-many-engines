#include "movegen.h"

namespace {

template <GenType G>
void addPromotions(MoveList& list, int from, int to, bool capture) {
    (void)capture;
    if constexpr (G == NOISY_MOVES || G == ALL_MOVES)
        list.add(Move::make(from, to, PROMOTION, QUEEN));
    if constexpr (G == QUIET_MOVES || G == ALL_MOVES) {
        list.add(Move::make(from, to, PROMOTION, KNIGHT));
        list.add(Move::make(from, to, PROMOTION, ROOK));
        list.add(Move::make(from, to, PROMOTION, BISHOP));
    }
}

template <GenType G>
void generatePawnMoves(const Position& pos, MoveList& list, Bitboard checkMask) {
    const Color us = pos.side(), them = ~us;
    const int ksq = pos.kingSq(us);
    const State& st = pos.state();
    const Bitboard pinned = st.pinned;
    const Bitboard occ = pos.pieces();
    const Bitboard pawns = pos.pieces(us, PAWN);
    const Bitboard enemies = pos.pieces(them);
    const Bitboard promoRank = us == WHITE ? rankBB(7) : rankBB(0);
    const Bitboard thirdRank = us == WHITE ? rankBB(2) : rankBB(5);
    const int up = us == WHITE ? 8 : -8;

    auto pinOk = [&](int from, int to) {
        return !(pinned & bit(from)) || (LineTable[ksq][from] & bit(to));
    };

    // pushes
    Bitboard single = shiftUp(us, pawns) & ~occ;
    Bitboard dbl = shiftUp(us, single & thirdRank) & ~occ & checkMask;
    single &= checkMask;

    if constexpr (G == QUIET_MOVES || G == ALL_MOVES) {
        Bitboard b = single & ~promoRank;
        while (b) {
            int to = popLsb(b);
            if (pinOk(to - up, to))
                list.add(Move::make(to - up, to));
        }
        b = dbl;
        while (b) {
            int to = popLsb(b);
            if (pinOk(to - 2 * up, to))
                list.add(Move::make(to - 2 * up, to));
        }
    }
    {
        Bitboard b = single & promoRank;
        while (b) {
            int to = popLsb(b);
            if (pinOk(to - up, to))
                addPromotions<G>(list, to - up, to, false);
        }
    }

    // captures: regular captures are noisy, but capturing under-promotions are quiet
    {
        const Bitboard targets = enemies & checkMask;
        Bitboard attackers = pawns;
        while (attackers) {
            int from = popLsb(attackers);
            Bitboard b = PawnAttackTable[us][from] & targets;
            while (b) {
                int to = popLsb(b);
                if (!pinOk(from, to))
                    continue;
                if (bit(to) & promoRank)
                    addPromotions<G>(list, from, to, true);
                else if constexpr (G == NOISY_MOVES || G == ALL_MOVES)
                    list.add(Move::make(from, to));
            }
        }
    }

    // en passant, fully verified
    if constexpr (G == NOISY_MOVES || G == ALL_MOVES) {
        if (st.epSquare != SQ_NONE) {
            Bitboard cand = PawnAttackTable[them][st.epSquare] & pawns;
            while (cand) {
                int from = popLsb(cand);
                Move m = Move::make(from, st.epSquare, EN_PASSANT);
                if (pos.isLegal(m))
                    list.add(m);
            }
        }
    }
}

}  // namespace

template <GenType G>
void generate(const Position& pos, MoveList& list) {
    const Color us = pos.side(), them = ~us;
    const int ksq = pos.kingSq(us);
    const State& st = pos.state();
    const Bitboard occ = pos.pieces();
    const Bitboard ours = pos.pieces(us);
    const Bitboard target = G == NOISY_MOVES ? pos.pieces(them) : G == QUIET_MOVES ? ~occ : ~ours;

    // king moves
    {
        Bitboard b = KingAttackTable[ksq] & target;
        const Bitboard occNoKing = occ ^ bit(ksq);
        while (b) {
            int to = popLsb(b);
            if (!pos.isAttacked(to, them, occNoKing))
                list.add(Move::make(ksq, to));
        }
    }
    if (moreThanOne(st.checkers))
        return;

    const Bitboard checkMask =
        st.checkers ? (BetweenTable[ksq][lsb(st.checkers)] | st.checkers) : ~0ULL;
    const Bitboard mask = target & checkMask;
    const Bitboard pinned = st.pinned;

    generatePawnMoves<G>(pos, list, checkMask);

    Bitboard b = pos.pieces(us, KNIGHT) & ~pinned;
    while (b) {
        int from = popLsb(b);
        Bitboard t = KnightAttackTable[from] & mask;
        while (t)
            list.add(Move::make(from, popLsb(t)));
    }
    b = ours & (pos.pieces(BISHOP) | pos.pieces(QUEEN));
    while (b) {
        int from = popLsb(b);
        Bitboard t = bishopAttacks(from, occ) & mask;
        if (pinned & bit(from))
            t &= LineTable[ksq][from];
        while (t)
            list.add(Move::make(from, popLsb(t)));
    }
    b = ours & (pos.pieces(ROOK) | pos.pieces(QUEEN));
    while (b) {
        int from = popLsb(b);
        Bitboard t = rookAttacks(from, occ) & mask;
        if (pinned & bit(from))
            t &= LineTable[ksq][from];
        while (t)
            list.add(Move::make(from, popLsb(t)));
    }

    // castling
    if constexpr (G == QUIET_MOVES || G == ALL_MOVES) {
        if (!st.checkers && ksq == (us == WHITE ? 4 : 60)) {
            const int kingRight = us == WHITE ? WHITE_OO : BLACK_OO;
            const int queenRight = us == WHITE ? WHITE_OOO : BLACK_OOO;
            if (st.castling & kingRight) {
                Move m = Move::make(ksq, ksq + 2, CASTLING);
                if (pos.isLegal(m))
                    list.add(m);
            }
            if (st.castling & queenRight) {
                Move m = Move::make(ksq, ksq - 2, CASTLING);
                if (pos.isLegal(m))
                    list.add(m);
            }
        }
    }
}

template void generate<NOISY_MOVES>(const Position&, MoveList&);
template void generate<QUIET_MOVES>(const Position&, MoveList&);
template void generate<ALL_MOVES>(const Position&, MoveList&);

u64 perft(Position& pos, int depth) {
    if (depth <= 0)
        return 1;
    MoveList list;
    generate<ALL_MOVES>(pos, list);
    if (depth == 1)
        return u64(list.size);
    u64 nodes = 0;
    for (int i = 0; i < list.size; ++i) {
        pos.doMove(list.moves[i]);
        nodes += perft(pos, depth - 1);
        pos.undoMove();
    }
    return nodes;
}
