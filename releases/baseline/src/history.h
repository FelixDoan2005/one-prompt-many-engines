#pragma once

#include <cstring>

#include "types.h"

constexpr int HISTORY_MAX = 16384;

inline void updateHistory(i16& v, int bonus) {
    bonus = std::clamp(bonus, -HISTORY_MAX, HISTORY_MAX);
    v = i16(v + bonus - v * std::abs(bonus) / HISTORY_MAX);
}

struct PieceToHistory {
    i16 t[13][64];
};

constexpr int CORR_SIZE = 16384;
constexpr int CORR_GRAIN = 256;
constexpr int CORR_LIMIT = CORR_GRAIN * 32;

inline void updateCorrection(i16& entry, int diff, int weight) {
    int v = (entry * (256 - weight) + diff * CORR_GRAIN * weight) / 256;
    entry = i16(std::clamp(v, -CORR_LIMIT, CORR_LIMIT));
}

struct Histories {
    i16 butterfly[2][2][2][4096];          // [stm][from attacked][to attacked][from-to]
    i16 capture[13][64][7];                // [piece][to][captured type]
    PieceToHistory continuation[13][64];   // [earlier piece][earlier to]
    i16 pawn[512][13][64];                 // [pawn structure][piece][to]
    i16 corrPawn[2][CORR_SIZE];            // [stm][pawn key]
    i16 corrMinor[2][CORR_SIZE];           // [stm][minor piece key]
    i16 corrNonPawn[2][2][CORR_SIZE];      // [piece colour][stm][non pawn key]
    i16 corrCont[13][64][13][64];          // [piece, to two plies ago][piece, to last ply]

    void clear() { std::memset(this, 0, sizeof(*this)); }
};
