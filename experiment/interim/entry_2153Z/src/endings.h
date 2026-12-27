// Winning against a bare king. The trained evaluation sees all such positions
// as equally won and may shuffle until the fifty-move rule, so a simple
// gradient takes over: drive the king to the edge, or to a corner the bishop
// controls when only bishop and knight are left, and bring our own king close.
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
    if (!heavy && !pair && !(bishops && knights)) {
        // Two knights cannot force mate; the rest is left to the network.
        return !pawns && !bishops && popcount(knights) == 2 ? SCORE_DRAW : SCORE_NONE;
    }
    const int k = p.king(strong ^ 1), own = p.king(strong);
    const int f = file_of(k), r = rank_of(k);
    const int near = 7 - std::max(std::abs(f - file_of(own)), std::abs(r - rank_of(own)));
    int drive = std::max(3 - f, f - 4) + std::max(3 - r, r - 4);  // 0 in the centre, 6 in a corner
    if (!heavy && !pair && !pawns) {
        const int corner = bishops & LIGHT_SQUARES ? std::abs(r - f) : std::abs(f + r - 7);  // 7 in the right corners
        drive = drive + 3 * corner;
    } else {
        drive *= 3;
    }
    int score = 1100 + 16 * drive + 14 * near + popcount(pawns) * 100 + popcount(knights | bishops) * 320 +
                popcount(p.by_type[ROOK]) * 500 + popcount(p.by_type[QUEEN]) * 950;
    for (u64 b = pawns; b;) score += 12 * rel_rank(strong, pop_lsb(b));
    return p.stm == strong ? score : -score;
}

}  // namespace LARK_NS
