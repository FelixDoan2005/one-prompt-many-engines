#pragma once

#include <string>

#include "types.h"

// One training position, 32 bytes. Scores are from White's point of view.
struct PackedPosition {
    u64 occupancy;
    u8 pieces[16];  // 4 bits per occupied square, in ascending square order
    i16 score;
    u8 result;      // 0 black won, 1 draw, 2 white won
    u8 stm;
    u16 ply;
    u8 halfmove;
    u8 flags;
};
static_assert(sizeof(PackedPosition) == 32);

struct DatagenOptions {
    int threads = 1;
    u64 nodes = 5000;
    int seconds = 60;
    u64 seed = 1;
    int hashMb = 8;
    std::string out = "data";
    std::string net;  // empty: embedded net or classical evaluation
};

int runDatagen(const DatagenOptions& options);
// Writes randomised balanced opening FENs for testing.
int runGenfens(int count, u64 seed, int plies, int maxScore, const std::string& out);
