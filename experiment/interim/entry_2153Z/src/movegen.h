// Fully legal move generation, split into noisy moves (captures and
// promotions) and quiet moves so the search can generate them in stages.
#pragma once

#include "position.h"

namespace LARK_NS {

enum : int { GEN_NOISY = 1, GEN_QUIET = 2, GEN_ALL = 3 };

template <int G>
inline void generate(const Position& p, MoveList& out) {
    const int us = p.stm, them = us ^ 1;
    const u64 own = p.by_color[us], opp = p.by_color[them];
    const u64 occupied = own | opp, empty = ~occupied;
    const int ksq = p.king(us);

    const auto emit = [&](int from, u64 targets) {
        if constexpr (G & GEN_NOISY)
            for (u64 b = targets & opp; b;) out.add(from, pop_lsb(b), CAPTURE);
        if constexpr (G & GEN_QUIET)
            for (u64 b = targets & empty; b;) out.add(from, pop_lsb(b), QUIET);
    };

    emit(ksq, ATT.king[ksq] & ~p.threats());
    if (several(p.checkers)) return;

    u64 target = ~0ULL;
    if (p.checkers) {
        target = ATT.between[ksq][lsb(p.checkers)] | p.checkers;
    } else if constexpr (G & GEN_QUIET) {
        if (p.castle_legal(CASTLE_K)) out.add(ksq, ksq + 2, CASTLE_K);
        if (p.castle_legal(CASTLE_Q)) out.add(ksq, ksq - 2, CASTLE_Q);
    }

    const u64 pinned = p.pinned;
    for (u64 b = p.pieces(us, KNIGHT) & ~pinned; b;) {
        const int s = pop_lsb(b);
        emit(s, ATT.knight[s] & target);
    }
    for (u64 b = own & p.diagonal(); b;) {
        const int s = pop_lsb(b);
        u64 a = bishop_attacks(s, occupied) & target;
        if (pinned & bit(s)) a &= ATT.line[ksq][s];
        emit(s, a);
    }
    for (u64 b = own & p.straight(); b;) {
        const int s = pop_lsb(b);
        u64 a = rook_attacks(s, occupied) & target;
        if (pinned & bit(s)) a &= ATT.line[ksq][s];
        emit(s, a);
    }

    const u64 pawns = p.pieces(us, PAWN);
    const u64 last_step = us == WHITE ? RANK_7 : RANK_2;
    const u64 third = us == WHITE ? RANK_3 : RANK_6;
    const int up = us == WHITE ? 8 : -8;
    const auto pin_ok = [&](int from, int to) { return !(pinned & bit(from)) || (ATT.line[ksq][from] & bit(to)); };
    const u64 movers = pawns & ~last_step;

    if constexpr (G & GEN_QUIET) {
        const u64 one = shift_up(us, movers) & empty;
        for (u64 b = one & target; b;) {
            const int to = pop_lsb(b);
            if (pin_ok(to - up, to)) out.add(to - up, to, QUIET);
        }
        for (u64 b = shift_up(us, one & third) & empty & target; b;) {
            const int to = pop_lsb(b);
            if (pin_ok(to - 2 * up, to)) out.add(to - 2 * up, to, DOUBLE_PUSH);
        }
    }
    if constexpr (G & GEN_NOISY) {
        for (u64 b = pawns & last_step; b;) {
            const int from = pop_lsb(b);
            const int push = from + up;
            if ((empty & target & bit(push)) && pin_ok(from, push))
                for (int k = 3; k >= 0; --k) out.add(from, push, PROMO + k);
            for (u64 c = ATT.pawn[us][from] & opp & target; c;) {
                const int to = pop_lsb(c);
                if (pin_ok(from, to))
                    for (int k = 3; k >= 0; --k) out.add(from, to, PROMO_CAPTURE + k);
            }
        }
        const u64 victims = opp & target;
        const u64 left = us == WHITE ? (movers & ~FILE_A) << 7 : (movers & ~FILE_A) >> 9;
        const u64 right = us == WHITE ? (movers & ~FILE_H) << 9 : (movers & ~FILE_H) >> 7;
        for (u64 b = left & victims; b;) {
            const int to = pop_lsb(b), from = to - up + 1;
            if (pin_ok(from, to)) out.add(from, to, CAPTURE);
        }
        for (u64 b = right & victims; b;) {
            const int to = pop_lsb(b), from = to - up - 1;
            if (pin_ok(from, to)) out.add(from, to, CAPTURE);
        }
        if (p.ep != NO_SQ)
            for (u64 b = ATT.pawn[them][p.ep] & movers; b;) {
                const int from = pop_lsb(b);
                if (p.ep_capture_legal(from, p.ep)) out.add(from, p.ep, EN_PASSANT);
            }
    }
}

inline MoveList legal_moves(const Position& p) {
    MoveList l;
    generate<GEN_ALL>(p, l);
    return l;
}

inline bool has_legal_move(const Position& p) { return legal_moves(p).size > 0; }

inline Move parse_uci(const Position& p, const std::string& text) {
    for (Move m : legal_moves(p))
        if (m.uci() == text) return m;
    return NO_MOVE;
}

inline u64 perft(const Position& p, int depth) {
    if (depth <= 0) return 1;
    const MoveList l = legal_moves(p);
    if (depth == 1) return u64(l.size);
    u64 n = 0;
    for (Move m : l) {
        Position q = p;
        q.make(m);
        n += perft(q, depth - 1);
    }
    return n;
}

}  // namespace LARK_NS
