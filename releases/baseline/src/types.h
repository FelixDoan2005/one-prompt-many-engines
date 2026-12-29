#pragma once

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstdint>
#include <cstdlib>

using u8  = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i8  = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;
using Bitboard = u64;

enum Color : int { WHITE = 0, BLACK = 1 };
constexpr Color operator~(Color c) { return Color(int(c) ^ 1); }

enum PieceType : int { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, NO_PIECE_TYPE };

enum Piece : int {
    W_PAWN, W_KNIGHT, W_BISHOP, W_ROOK, W_QUEEN, W_KING,
    B_PAWN, B_KNIGHT, B_BISHOP, B_ROOK, B_QUEEN, B_KING,
    NO_PIECE
};
constexpr Piece makePiece(Color c, PieceType pt) { return Piece(int(c) * 6 + int(pt)); }
constexpr PieceType typeOf(Piece p) { return PieceType(int(p) % 6); }
constexpr Color colorOf(Piece p) { return Color(int(p) / 6); }

constexpr int SQ_NONE = 64;
constexpr int fileOf(int s) { return s & 7; }
constexpr int rankOf(int s) { return s >> 3; }
constexpr int makeSquare(int f, int r) { return r * 8 + f; }
constexpr int relativeRank(Color c, int s) { return c == WHITE ? rankOf(s) : 7 - rankOf(s); }

// 16 bit move: from (6) | to (6) | promotion piece (2) | type (2)
enum MoveType : int { NORMAL = 0, PROMOTION = 1, EN_PASSANT = 2, CASTLING = 3 };

struct Move {
    u16 data;
    Move() = default;
    constexpr explicit Move(u16 d) : data(d) {}
    static constexpr Move make(int from, int to) { return Move(u16(from | (to << 6))); }
    static constexpr Move make(int from, int to, MoveType t, PieceType promo = KNIGHT) {
        return Move(u16(from | (to << 6) | ((int(promo) - KNIGHT) << 12) | (int(t) << 14)));
    }
    constexpr int from() const { return data & 63; }
    constexpr int to() const { return (data >> 6) & 63; }
    constexpr int fromTo() const { return data & 4095; }
    constexpr MoveType type() const { return MoveType(data >> 14); }
    constexpr PieceType promo() const { return PieceType(((data >> 12) & 3) + KNIGHT); }
    constexpr bool operator==(const Move& o) const { return data == o.data; }
    constexpr bool operator!=(const Move& o) const { return data != o.data; }
    constexpr explicit operator bool() const { return data != 0; }
};
constexpr Move MOVE_NONE{u16(0)};

constexpr int MAX_PLY = 128;
constexpr int MAX_MOVES = 256;

constexpr int VALUE_INFINITE = 32001;
constexpr int VALUE_NONE = 32002;
constexpr int VALUE_MATE = 32000;
constexpr int VALUE_MATE_IN_MAX = VALUE_MATE - MAX_PLY - 1;
constexpr int VALUE_EVAL_MAX = 30000;

constexpr int mateIn(int ply) { return VALUE_MATE - ply; }
constexpr int matedIn(int ply) { return -VALUE_MATE + ply; }
constexpr bool isDecisive(int v) { return v >= VALUE_MATE_IN_MAX || v <= -VALUE_MATE_IN_MAX; }
