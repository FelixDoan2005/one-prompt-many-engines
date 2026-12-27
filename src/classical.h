// Hand-written tapered evaluation. It bootstrapped the first self-play data
// and remains available through the UseNNUE option.
#pragma once

#include "position.h"

namespace LARK_NS {

namespace classical {

struct Pair {
    int mg = 0, eg = 0;
    constexpr Pair() = default;
    constexpr Pair(int m, int e) : mg(m), eg(e) {}
    constexpr Pair& operator+=(const Pair& o) {
        mg += o.mg;
        eg += o.eg;
        return *this;
    }
    constexpr Pair& operator-=(const Pair& o) {
        mg -= o.mg;
        eg -= o.eg;
        return *this;
    }
    constexpr Pair operator*(int k) const { return {mg * k, eg * k}; }
};

constexpr Pair MATERIAL[6] = {{88, 112}, {335, 318}, {352, 338}, {482, 580}, {1010, 1060}, {0, 0}};
constexpr int PHASE[6] = {0, 1, 1, 2, 4, 0};

// Piece-square values come from simple geometric formulas instead of tables.
struct SquareValues {
    Pair v[12][64]{};
    constexpr SquareValues() {
        constexpr int PAWN_MG[8] = {0, -4, -2, 6, 16, 34, 62, 0};
        constexpr int PAWN_EG[8] = {0, 2, 0, 6, 20, 48, 92, 0};
        for (int s = 0; s < 64; ++s) {
            const int f = file_of(s), r = rank_of(s);
            const int fc = f < 4 ? f : 7 - f;  // 0 at the edge, 3 in the centre
            const int rc = r < 4 ? r : 7 - r;
            Pair t[6];
            t[PAWN] = {PAWN_MG[r] + (r >= 2 && r <= 4 ? fc * 5 - 5 : 0) + (r == 1 && fc == 3 ? -14 : 0),
                       PAWN_EG[r] - fc * 2};
            t[KNIGHT] = {fc * 9 + rc * 7 - 34 + (r >= 3 && r <= 5 ? 12 : 0) - (r == 0 ? 6 : 0), fc * 7 + rc * 7 - 26};
            t[BISHOP] = {fc * 3 + rc * 5 - 12 + (r == 0 ? -10 : 0) + ((f == 1 || f == 6) && r == 1 ? 14 : 0),
                         fc * 3 + rc * 3 - 8};
            t[ROOK] = {fc * 4 - 8 + (r == 6 ? 16 : 0), (r == 6 ? 12 : 0) + (r >= 4 ? 4 : 0) - fc};
            t[QUEEN] = {fc * 2 + (r >= 1 && r <= 4 ? 3 : 0) - 6, fc * 7 + rc * 7 - 24};
            t[KING] = {(r == 0 ? 24 : r == 1 ? 2 : -30 - 12 * r) - fc * 12 + ((f == 6 || f == 2 || f == 1) && r == 0 ? 16 : 0),
                       fc * 9 + rc * 10 - 34 + (r >= 3 && r <= 5 ? 6 : 0)};
            for (int k = 0; k < 6; ++k) {
                t[k] += MATERIAL[k];
                v[make_piece(WHITE, k)][s] = t[k];
                v[make_piece(BLACK, k)][s ^ 56] = t[k];
            }
        }
    }
};
inline constexpr SquareValues SQUARE;

struct PawnMasks {
    u64 passed[2][64]{};   // no enemy pawn here means passed
    u64 support[2][64]{};  // own pawns here can still defend
    u64 adjacent[8]{};
    constexpr PawnMasks() {
        for (int f = 0; f < 8; ++f)
            adjacent[f] = (f ? FILE_A << (f - 1) : 0) | (f < 7 ? FILE_A << (f + 1) : 0);
        for (int s = 0; s < 64; ++s) {
            const int f = file_of(s), r = rank_of(s);
            u64 ahead = 0, behind = 0;
            for (int k = 0; k < 8; ++k) {
                if (k > r) ahead |= RANK_1 << (8 * k);
                if (k < r) behind |= RANK_1 << (8 * k);
            }
            const u64 files = adjacent[f] | FILE_A << f;
            passed[WHITE][s] = ahead & files;
            passed[BLACK][s] = behind & files;
            support[WHITE][s] = (behind | RANK_1 << (8 * r)) & adjacent[f];
            support[BLACK][s] = (ahead | RANK_1 << (8 * r)) & adjacent[f];
        }
    }
};
inline constexpr PawnMasks PAWNS;

inline int distance(int a, int b) {
    return std::max(std::abs(file_of(a) - file_of(b)), std::abs(rank_of(a) - rank_of(b)));
}

}  // namespace classical

// Centipawns from the side to move's point of view.
inline int classical_eval(const Position& p) {
    using namespace classical;
    constexpr Pair MOBILITY[6] = {{0, 0}, {5, 5}, {5, 5}, {3, 5}, {2, 4}, {0, 0}};
    constexpr int MOBILITY_CENTRE[6] = {0, 4, 6, 6, 12, 0};
    constexpr Pair PASSED[8] = {{0, 0}, {0, 8}, {2, 14}, {8, 32}, {24, 62}, {52, 112}, {90, 180}, {0, 0}};
    constexpr int ATTACK_WEIGHT[6] = {0, 20, 20, 32, 52, 0};

    Pair total;
    int phase = 0;
    const u64 occupied = p.occ();
    u64 attacked[2][7];
    int danger[2] = {0, 0}, shelter[2] = {0, 0};

    for (int c = 0; c < 2; ++c) attacked[c][PAWN] = pawn_attacks_bb(c, p.pieces(c, PAWN));

    for (int us = 0; us < 2; ++us) {
        const int them = us ^ 1, sign = us == WHITE ? 1 : -1;
        const u64 own = p.by_color[us], opp = p.by_color[them];
        const u64 my_pawns = p.pieces(us, PAWN), their_pawns = p.pieces(them, PAWN);
        const int my_king = p.king(us), their_king = p.king(them);
        const u64 ring = ATT.king[their_king] | shift_up(them, ATT.king[their_king]);
        const u64 area = ~(p.pieces(us, KING) | attacked[them][PAWN] | (my_pawns & shift_up(them, occupied)));
        Pair s;

        for (u64 b = my_pawns; b;) {
            const int sq = pop_lsb(b), f = file_of(sq), r = rel_rank(us, sq);
            s += SQUARE.v[make_piece(us, PAWN)][sq];
            const bool isolated = !(my_pawns & PAWNS.adjacent[f]);
            const bool open = !(their_pawns & PAWNS.passed[us][sq] & (FILE_A << f));
            if (isolated) s -= {open ? 18 : 10, 14};
            else if (!(my_pawns & PAWNS.support[us][sq]) && (attacked[them][PAWN] & bit(us == WHITE ? sq + 8 : sq - 8)))
                s -= {open ? 14 : 8, 10};
            if (my_pawns & PAWNS.passed[us][sq] & (FILE_A << f)) s -= {8, 22};
            if (attacked[us][PAWN] & bit(sq)) s += {8 + 3 * r, 4 + 3 * r};
            if (!(their_pawns & PAWNS.passed[us][sq])) {
                s += PASSED[r];
                const int stop = us == WHITE ? sq + 8 : sq - 8;
                if (r >= 3) {
                    s += Pair{0, 1} * ((distance(their_king, stop) * 5 - distance(my_king, stop) * 2) * (r - 2));
                    if (!(occupied & bit(stop))) s += {4 * (r - 2), 12 * (r - 2)};
                }
            }
        }

        u64 all = attacked[us][PAWN] | ATT.king[my_king];
        attacked[us][KING] = ATT.king[my_king];
        int attackers = 0;
        for (int type = KNIGHT; type <= QUEEN; ++type) {
            u64 set = 0;
            for (u64 b = p.pieces(us, type); b;) {
                const int sq = pop_lsb(b);
                phase += PHASE[type];
                s += SQUARE.v[make_piece(us, type)][sq];
                const u64 see_through = type == BISHOP ? occupied ^ p.pieces(us, QUEEN)
                                        : type == ROOK ? occupied ^ (own & p.straight())
                                                       : occupied;
                const u64 a = piece_attacks(type, sq, see_through);
                set |= a;
                s += MOBILITY[type] * (popcount(a & area) - MOBILITY_CENTRE[type]);
                if (a & ring) {
                    ++attackers;
                    danger[them] += ATTACK_WEIGHT[type] + 9 * popcount(a & ring);
                }
                if (type == ROOK) {
                    const u64 file = FILE_A << file_of(sq);
                    if (!(my_pawns & file)) s += (their_pawns & file) ? Pair{14, 6} : Pair{30, 12};
                }
                if (type == KNIGHT || type == BISHOP) {
                    const bool outpost = rel_rank(us, sq) >= 3 && rel_rank(us, sq) <= 5 && (attacked[us][PAWN] & bit(sq)) &&
                                         !(their_pawns & PAWNS.passed[us][sq] & ~(FILE_A << file_of(sq)));
                    if (outpost) s += type == KNIGHT ? Pair{26, 14} : Pair{14, 6};
                }
            }
            attacked[us][type] = set;
            all |= set;
        }
        attacked[us][NO_TYPE] = all;
        if (several(p.pieces(us, BISHOP))) s += {28, 52};
        if (attackers < 2) danger[them] /= 3;
        s += SQUARE.v[make_piece(us, KING)][my_king];

        // Pawn shelter in front of our king.
        int holes = 0;
        for (int f = std::max(0, file_of(my_king) - 1); f <= std::min(7, file_of(my_king) + 1); ++f) {
            const u64 ahead = PAWNS.passed[us][my_king] & (FILE_A << f);
            const u64 near = ahead & (us == WHITE ? RANK_2 | RANK_3 : RANK_7 | RANK_6);
            if (!(my_pawns & near)) holes += (my_pawns & (FILE_A << f)) ? 1 : 2;
        }
        shelter[us] = holes * 14;
        s -= {holes * 9, 0};

        // Pieces attacked by cheaper ones.
        const u64 prey = opp & ~their_pawns;
        s += Pair{46, 40} * popcount(attacked[us][PAWN] & prey & ~p.by_type[KING]);
        s += Pair{34, 34} * popcount((attacked[us][KNIGHT] | attacked[us][BISHOP]) & opp & p.straight());
        s += Pair{30, 24} * popcount(attacked[us][ROOK] & opp & p.by_type[QUEEN]);

        total.mg += sign * s.mg;
        total.eg += sign * s.eg;
    }

    for (int us = 0; us < 2; ++us) {
        const int them = us ^ 1, sign = us == WHITE ? 1 : -1;
        // Undefended pieces under attack.
        const u64 loose = p.by_color[them] & attacked[us][NO_TYPE] & ~attacked[them][NO_TYPE] & ~p.by_type[KING];
        total += Pair{22, 20} * (sign * popcount(loose));
        const int k = p.king(us);
        const u64 lines = (bishop_attacks(k, occupied) & (attacked[them][BISHOP] | attacked[them][QUEEN])) |
                          (rook_attacks(k, occupied) & (attacked[them][ROOK] | attacked[them][QUEEN])) |
                          (ATT.knight[k] & attacked[them][KNIGHT]);
        int d = danger[us] + shelter[us] + 12 * popcount(lines & ~attacked[us][NO_TYPE]);
        d += 10 * popcount(ATT.king[k] & attacked[them][NO_TYPE] & ~(attacked[us][NO_TYPE] ^ attacked[us][KING]));
        if (!p.pieces(them, QUEEN)) d /= 2;
        d = std::min(d, 520);
        total -= Pair{d * d / 620, d / 8} * sign;
    }

    phase = std::min(phase, 24);
    int score = (total.mg * phase + total.eg * (24 - phase)) / 24;

    // Winning attempts without pawns, or with only opposite bishops, fizzle out.
    const int strong = score > 0 ? WHITE : BLACK;
    int scale = 64;
    if (!p.pieces(strong, PAWN)) {
        const auto weight = [&](int c) {
            return 3 * popcount(p.pieces(c, KNIGHT) | p.pieces(c, BISHOP)) + 5 * popcount(p.pieces(c, ROOK)) +
                   10 * popcount(p.pieces(c, QUEEN));
        };
        if (weight(strong) - weight(strong ^ 1) <= 3) scale = weight(strong) < 5 ? 4 : 16;
    } else if (p.by_type[BISHOP] && !(p.by_type[KNIGHT] | p.straight()) && popcount(p.by_type[BISHOP]) == 2 &&
               popcount(p.pieces(WHITE, BISHOP)) == 1 && popcount(p.by_type[BISHOP] & LIGHT_SQUARES) == 1) {
        scale = 34;
    }
    score = score * scale / 64;
    return (p.stm == WHITE ? score : -score) + 14;
}

}  // namespace LARK_NS
