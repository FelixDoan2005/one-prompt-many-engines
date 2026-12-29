#pragma once

#include <memory>
#include <string>
#include <vector>

#include "position.h"
#include "types.h"

// Small efficiently updatable network:
//   (768 piece-square features x king buckets, file mirrored) -> HL x 2 perspectives
//   -> SCReLU -> 8 output buckets chosen by piece count.
// Trained from scratch on this engine's own self-play games.

#ifndef NNUE_HL
#define NNUE_HL 512
#endif

namespace nnue {

constexpr int HL = NNUE_HL;
constexpr int MAX_KING_BUCKETS = 16;
constexpr int OUTPUT_BUCKETS = 8;
constexpr int QA = 255;
constexpr int QB = 64;
constexpr int SCALE = 400;

struct alignas(64) Network {
    i16 ftWeights[MAX_KING_BUCKETS * 768][HL];
    i16 ftBias[HL];
    i16 outWeights[OUTPUT_BUCKETS][2 * HL];
    i16 outBias[OUTPUT_BUCKETS];
    int kingBuckets;
    u8 layout[32];  // bucket of the own king on files a-d, a1 first
};

// Loads a network from memory or file. Returns false on a format mismatch.
bool loadFromMemory(const unsigned char* data, size_t size);
bool loadFromFile(const std::string& path);
bool loadEmbedded();
bool loaded();
const Network& net();
// A separate network, for comparing two of them in one process. Null on error.
std::shared_ptr<const Network> readFile(const std::string& path);

struct alignas(64) Accumulator {
    i16 v[2][HL];
    bool computed[2];
};

// Per search thread state: accumulator stack and refresh cache.
class Evaluator {
public:
    Evaluator();
    // Null selects the default network. Takes effect at the next reset().
    void setNetwork(const Network* n) { chosen = n; }
    void reset(const Position& pos);
    void push(const DirtyPieces& dp);
    void pushNull() { DirtyPieces none; push(none); }
    void pop() { --top; }
    int evaluate(const Position& pos);
    // Computes from scratch, for tests.
    int evaluateScratch(const Position& pos) const;

private:
    struct alignas(64) CacheEntry {
        i16 v[HL];
        Bitboard byColor[2];
        Bitboard byType[6];
        bool valid;
    };

    void update(Color persp, const Position& pos);
    void refresh(Accumulator& acc, Color persp, const Position& pos);

    const Network* chosen = nullptr;
    const Network* active = nullptr;
    std::vector<Accumulator> stack;
    std::vector<DirtyPieces> dirty;
    std::vector<CacheEntry> cache;  // [perspective][mirrored][bucket]
    int top = 0;
};

}  // namespace nnue
