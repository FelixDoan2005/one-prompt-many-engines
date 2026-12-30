// Tidewater - NNUE evaluation (768*KB -> HIDDEN x2 -> SCReLU -> 1), own architecture and training.
// Network file format "TWN3" (KB == 1): magic, uint32 hidden, uint32 buckets, uint32 output scale
// (cp per logit), int16 W1[768*H], int16 b1[H], int16 W2[NB][2H], int32 b2[NB].
// "TWN4" (KB > 1): as TWN3 with a uint32 king-bucket count after the output scale and W1[KB*768*H].
// With KB > 1 each perspective is mirrored so its own king stands on files a-d, and the king's
// (mirrored, relative) square selects one of KB input sets.
#pragma once
#include "position.h"
#include <cstddef>
#include <string>

namespace NNUE {

#ifndef TW_NNUE_HIDDEN
#define TW_NNUE_HIDDEN 512
#endif
constexpr int H = TW_NNUE_HIDDEN;  // must be a multiple of 16
#ifndef TW_NNUE_KB
#define TW_NNUE_KB 1
#endif
constexpr int KB = TW_NNUE_KB;  // king input buckets: 1 (plain, no mirroring) or 4
static_assert(KB == 1 || KB == 4, "supported king bucket layouts: 1, 4");
constexpr int NB = 8;  // output buckets: (piece count - 2) / 4
constexpr int QA = 255;
constexpr int QB = 64;

struct alignas(64) Accumulator {
    int16_t v[2][H];
    bool computed[2];
};

// Pieces changed by a move: from == NO_SQ means added at 'to'; to == NO_SQ means removed from 'from'
struct DirtyPiece {
    int n;
    Piece pc[4];
    int from[4];
    int to[4];
    bool refresh[2];  // this perspective's king changed input bucket/mirroring: rebuild from scratch
};

bool available();
bool load_memory(const unsigned char* data, size_t size);
bool load_file(const std::string& path);
bool load_embedded();
std::string description();

void refresh(Accumulator& acc, const Position& pos);
void refresh_persp(Accumulator& acc, const Position& pos, Color persp);
// incremental update of one perspective; pos = position after the move (for the king square)
void update_persp(const Accumulator& prev, Accumulator& next, const DirtyPiece& dp, Color persp, const Position& pos);
void update(const Accumulator& prev, Accumulator& next, const DirtyPiece& dp, const Position& pos);
int output(const Accumulator& acc, Color stm, int pieceCount);
void dirty_for_move(const Position& pos, Move m, DirtyPiece& dp);
int evaluate(const Position& pos);  // full refresh (slow path, side to move)
bool uses_avx2();                   // run-time selected AVX2 kernels in use

}  // namespace NNUE
