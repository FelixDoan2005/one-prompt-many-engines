// Winning against a bare king. The trained evaluation sees all such positions
// as equally won and may shuffle until the fifty-move rule, so a simple
// gradient takes over: drive the king to the edge and bring our own king close,
// or, with only bishop and knight left, to a corner the bishop controls.
#pragma once

#include "position.h"

namespace LARK_NS {

// Score for the side to move, or SCORE_NONE when the rule does not apply.
inline int bare_king_score(const Position& p) {
    const bool white_bare = !several(p.by_color[WHITE]), black_bare = !several(p.by_color[BLACK]);
    if (white_bare == black_bare) return SCORE_NONE;
    const int strong = white_bare ? BLACK : WHITE;
    const u64 knights = p.by_type[KNIGHT], bishops = p.by_type[BISHOP], pawns = p.by_type[PAWN];
    const bool heavy = p.by_type[ROOK] | p.by_type[QUEEN];
    const bool pair = (bishops & LIGHT_SQUARES) && (bishops & ~LIGHT_SQUARES);
    const int k = p.king(strong ^ 1), own = p.king(strong);
    if (!heavy && !pair && !(bishops && knights)) {
        if (!pawns) return !bishops && popcount(knights) == 2 ? SCORE_DRAW : SCORE_NONE;  // two knights cannot force mate
        // Pawns on one rook file cannot win against a king next to their corner
        // unless a bishop controls it. The rest is left to the network.
        const int file = file_of(lsb(pawns)), corner = file + (strong == WHITE ? 56 : 0);
        const bool one_rook_file = (file == 0 || file == 7) && !(pawns & ~(FILE_A << file));
        const u64 same_colour = bit(corner) & LIGHT_SQUARES ? LIGHT_SQUARES : ~LIGHT_SQUARES;
        const bool held = std::max(std::abs(file_of(k) - file), std::abs(rank_of(k) - rank_of(corner))) <= 1;
        return one_rook_file && held && !knights && !(bishops & same_colour) ? SCORE_DRAW : SCORE_NONE;
    }
    const int f = file_of(k), r = rank_of(k);
    const int near = 7 - std::max(std::abs(f - file_of(own)), std::abs(r - rank_of(own)));
    const int drive = std::max(3 - f, f - 4) + std::max(3 - r, r - 4);  // 0 in the centre, 6 in a corner
    if (!heavy && !pair && !pawns) {
        const int corner = bishops & LIGHT_SQUARES ? std::abs(r - f) : std::abs(f + r - 7);  // 7 in the right corners
        const int n = lsb(knights);  // the knight has to help from close by
        const int knight_near = 7 - std::max(std::abs(f - file_of(n)), std::abs(r - rank_of(n)));
        const int score = 1740 + 100 * corner + 16 * drive + 30 * near + 30 * knight_near;
        return p.stm == strong ? score : -score;
    }
    int score = 1100 + 48 * drive + 14 * near + popcount(pawns) * 100 + popcount(knights | bishops) * 320 +
                popcount(p.by_type[ROOK]) * 500 + popcount(p.by_type[QUEEN]) * 950;
    for (u64 b = pawns; b;) score += 12 * rel_rank(strong, pop_lsb(b));
    return p.stm == strong ? score : -score;
}

}  // namespace LARK_NS
