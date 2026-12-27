// Basic types shared by every part of the engine.
//
// The whole engine is header based and compiled as one translation unit per
// instruction set. LARK_NS gives each of those builds its own namespace so
// several can live in one executable.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#ifndef LARK_NS
#define LARK_NS lark
#endif

#define LARK_INLINE inline __attribute__((always_inline))

namespace LARK_NS {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i8 = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;

constexpr int MAX_PLY = 200;
constexpr int MAX_MOVES = 256;

enum : int { WHITE = 0, BLACK = 1 };
enum : int { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, NO_TYPE };

// A piece is type * 2 + colour, so NO_PIECE has type NO_TYPE.
constexpr int NO_PIECE = 12;
constexpr int make_piece(int color, int type) { return type * 2 + color; }
constexpr int type_of(int pc) { return pc >> 1; }
constexpr int color_of(int pc) { return pc & 1; }

// Squares: a1 = 0, h1 = 7, a8 = 56.
constexpr int NO_SQ = 64;
constexpr int file_of(int sq) { return sq & 7; }
constexpr int rank_of(int sq) { return sq >> 3; }
constexpr int make_sq(int file, int rank) { return rank * 8 + file; }
constexpr int rel_rank(int color, int sq) { return color == WHITE ? sq >> 3 : 7 - (sq >> 3); }
constexpr u64 bit(int sq) { return 1ULL << sq; }

// Scores. Mate scores count plies from the root.
constexpr int SCORE_DRAW = 0;
constexpr int SCORE_MATE = 32000;
constexpr int SCORE_INF = 32001;
constexpr int SCORE_NONE = 32002;
constexpr int MATE_BOUND = SCORE_MATE - MAX_PLY - 1;  // |score| >= this is a forced mate
constexpr int EVAL_LIMIT = MATE_BOUND - 1;            // static evaluations stay inside

constexpr bool is_mate(int s) { return s >= MATE_BOUND || s <= -MATE_BOUND; }

enum MoveFlag : int {
    QUIET = 0,
    DOUBLE_PUSH = 1,
    CASTLE_K = 2,
    CASTLE_Q = 3,
    CAPTURE = 4,
    EN_PASSANT = 5,
    PROMO = 8,          // + (type - KNIGHT)
    PROMO_CAPTURE = 12  // + (type - KNIGHT)
};

// 16 bits: from (6), to (6), flag (4).
struct Move {
    u16 raw;

    Move() = default;  // left empty, so that move lists cost nothing to create; Move{} is no move
    constexpr explicit Move(u16 r) : raw(r) {}
    constexpr Move(int from, int to, int flag) : raw(u16(from | to << 6 | flag << 12)) {}

    constexpr int from() const { return raw & 63; }
    constexpr int to() const { return raw >> 6 & 63; }
    constexpr int flag() const { return raw >> 12; }
    constexpr int from_to() const { return raw & 4095; }
    constexpr bool is_capture() const { return raw & 0x4000; }
    constexpr bool is_promo() const { return raw & 0x8000; }
    constexpr bool is_noisy() const { return raw & 0xC000; }
    constexpr bool is_castle() const { return (raw >> 13) == 1; }
    constexpr int promo() const { return (raw >> 12 & 3) + KNIGHT; }
    constexpr explicit operator bool() const { return raw != 0; }
    constexpr bool operator==(const Move& o) const { return raw == o.raw; }
    constexpr bool operator!=(const Move& o) const { return raw != o.raw; }

    std::string uci() const {
        if (!raw) return "0000";
        std::string s;
        s += char('a' + file_of(from()));
        s += char('1' + rank_of(from()));
        s += char('a' + file_of(to()));
        s += char('1' + rank_of(to()));
        if (is_promo()) s += "nbrq"[promo() - KNIGHT];
        return s;
    }
};

constexpr Move NO_MOVE{};

struct MoveList {
    Move moves[MAX_MOVES];
    int size = 0;

    LARK_INLINE void add(int from, int to, int flag) { moves[size++] = Move(from, to, flag); }
    Move operator[](int i) const { return moves[i]; }
    const Move* begin() const { return moves; }
    const Move* end() const { return moves + size; }
    bool contains(Move m) const { return std::find(begin(), end(), m) != end(); }
};

// Deterministic generator used for hash keys, tests and data generation.
constexpr u64 splitmix64(u64& s) {
    u64 z = (s += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

struct Rng {
    u64 state;
    explicit Rng(u64 seed) : state(seed) {}
    u64 next() { return splitmix64(state); }
    u32 below(u32 n) { return u32((next() >> 32) * u64(n) >> 32); }
    double unit() { return double(next() >> 11) * 0x1.0p-53; }
};

inline i64 now_us() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

}  // namespace LARK_NS
