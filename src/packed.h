// Tidewater - packed training position (32 bytes), shared by datagen and the trainer
#pragma once
#include <cstdint>

struct PackedPos {
    uint64_t occ;        // occupied squares
    uint8_t pcs[16];     // 4-bit piece codes (0..11 = Piece enum) in ascending square order of occ
    int16_t score;       // search score, white point of view, centipawns
    uint8_t result;      // 0 = black win, 1 = draw, 2 = white win
    uint8_t stm;         // 0 = white to move, 1 = black
    uint16_t ply;        // game ply of the position
    uint16_t pad;
};
static_assert(sizeof(PackedPos) == 32, "packed position size");
