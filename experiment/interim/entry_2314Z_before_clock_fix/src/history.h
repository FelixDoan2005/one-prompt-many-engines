// Move ordering and evaluation-correction statistics learned during search.
#pragma once

#include "position.h"

namespace LARK_NS {

constexpr int HIST_MAX = 16384;
constexpr int PAWN_HIST_SIZE = 1024;
constexpr int CORR_SIZE = 16384;
constexpr int CORR_MAX = 1024;

// Exponential-style update that keeps |h| below `limit`.
template <int LIMIT = HIST_MAX>
LARK_INLINE void gravity(i16& h, int bonus) {
    bonus = std::clamp(bonus, -LIMIT, LIMIT);
    h = i16(h + bonus - h * std::abs(bonus) / LIMIT);
}

using PieceTo = i16[12][64];

struct Histories {
    i16 quiet[2][4][4096];         // side, (from attacked, to attacked), from-to
    i16 capture[12][64][6];        // piece, to, victim type
    PieceTo pawn[PAWN_HIST_SIZE];  // pawn structure, piece, to
    PieceTo cont[13 * 64];         // earlier piece-to, piece, to

    i16 corr_pawn[2][CORR_SIZE];
    i16 corr_minor[2][CORR_SIZE];
    i16 corr_non_pawn[2][2][CORR_SIZE];  // side to move, piece colour
    PieceTo corr_cont[13 * 64];
    i16 low_ply[4][4096];  // quiet moves close to the root, cleared per search

    void clear() {
        std::memset(static_cast<void*>(this), 0, sizeof(*this));
        // Slightly pessimistic start: unseen moves rank below proven ones.
        for (auto& a : cont)
            for (auto& b : a)
                for (i16& v : b) v = i16(-param::start_cont);
        for (auto& a : pawn)
            for (auto& b : a)
                for (i16& v : b) v = i16(-param::start_pawn);
    }

    static int threat_index(const Position& p, Move m) {
        return int((p.threats() >> m.from() & 1) | (p.threats() >> m.to() & 1) << 1);
    }
    i16& quiet_entry(const Position& p, Move m) { return quiet[p.stm][threat_index(p, m)][m.from_to()]; }
    i16& capture_entry(const Position& p, Move m) {
        const int victim = p.captured_type(m);
        return capture[p.board[m.from()]][m.to()][victim == NO_TYPE ? 0 : victim];
    }
    PieceTo& pawn_table(const Position& p) { return pawn[p.pawn_key & (PAWN_HIST_SIZE - 1)]; }
};

}  // namespace LARK_NS
