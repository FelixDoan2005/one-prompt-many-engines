// Tidewater chess engine - basic types
#pragma once
#include <cstdint>
#include <cassert>
#include <string>

using Bitboard = uint64_t;
using Key = uint64_t;

constexpr int MAX_PLY = 128;
constexpr int MAX_MOVES = 256;

enum Color : int { WHITE = 0, BLACK = 1 };
constexpr Color operator~(Color c) { return Color(c ^ 1); }

enum PieceType : int { PAWN = 0, KNIGHT, BISHOP, ROOK, QUEEN, KING, NO_PT };
enum Piece : int {
    W_PAWN = 0, W_KNIGHT, W_BISHOP, W_ROOK, W_QUEEN, W_KING,
    B_PAWN, B_KNIGHT, B_BISHOP, B_ROOK, B_QUEEN, B_KING, NO_PIECE
};

constexpr Piece make_piece(Color c, PieceType pt) { return Piece(c * 6 + pt); }
constexpr PieceType type_of(Piece p) { return PieceType(p >= 6 ? p - 6 : p); }
constexpr Color color_of(Piece p) { return Color(p >= 6); }

enum Square : int {
    A1, B1, C1, D1, E1, F1, G1, H1,
    A2, B2, C2, D2, E2, F2, G2, H2,
    A3, B3, C3, D3, E3, F3, G3, H3,
    A4, B4, C4, D4, E4, F4, G4, H4,
    A5, B5, C5, D5, E5, F5, G5, H5,
    A6, B6, C6, D6, E6, F6, G6, H6,
    A7, B7, C7, D7, E7, F7, G7, H7,
    A8, B8, C8, D8, E8, F8, G8, H8,
    NO_SQ = 64
};

constexpr int file_of(int s) { return s & 7; }
constexpr int rank_of(int s) { return s >> 3; }
constexpr int make_sq(int f, int r) { return r * 8 + f; }
constexpr int relative_rank(Color c, int s) { return c == WHITE ? rank_of(s) : 7 - rank_of(s); }
constexpr int relative_sq(Color c, int s) { return c == WHITE ? s : s ^ 56; }
constexpr int pawn_push(Color c) { return c == WHITE ? 8 : -8; }

// Castling rights bits
enum : int { WK_CASTLE = 1, WQ_CASTLE = 2, BK_CASTLE = 4, BQ_CASTLE = 8 };

// Move: 16 bits. from(6) | to(6) << 6 | flag(4) << 12
using Move = uint16_t;
constexpr Move MOVE_NONE = 0;
constexpr Move MOVE_NULL = 65;  // b1b1, never a real move

enum MoveFlag : int {
    F_QUIET = 0, F_DOUBLE = 1, F_KCASTLE = 2, F_QCASTLE = 3,
    F_CAPTURE = 4, F_EP = 5,
    F_PROMO = 8,          // + (0=N,1=B,2=R,3=Q)
    F_PROMO_CAPTURE = 12  // + (0=N,1=B,2=R,3=Q)
};

constexpr Move make_move(int from, int to, int flag = F_QUIET) {
    return Move(from | (to << 6) | (flag << 12));
}
constexpr int from_sq(Move m) { return m & 63; }
constexpr int to_sq(Move m) { return (m >> 6) & 63; }
constexpr int move_flag(Move m) { return m >> 12; }
constexpr bool is_capture(Move m) { return (m >> 12) & 4; }
constexpr bool is_promo(Move m) { return (m >> 12) & 8; }
constexpr bool is_castle(Move m) { return (m >> 12) == F_KCASTLE || (m >> 12) == F_QCASTLE; }
constexpr bool is_ep(Move m) { return (m >> 12) == F_EP; }
constexpr PieceType promo_type(Move m) { return PieceType(KNIGHT + ((m >> 12) & 3)); }
// Noisy = capture or queen promotion (searched in quiescence)
constexpr bool is_noisy(Move m) { return is_capture(m) || (is_promo(m) && promo_type(m) == QUEEN); }

// Scores
constexpr int VALUE_ZERO = 0;
constexpr int VALUE_DRAW = 0;
constexpr int VALUE_MATE = 32000;
constexpr int VALUE_INF = 32001;
constexpr int VALUE_NONE = 32002;
constexpr int VALUE_MATE_IN_MAX = VALUE_MATE - 2 * MAX_PLY;
constexpr int VALUE_MATED_IN_MAX = -VALUE_MATE_IN_MAX;

constexpr int mate_in(int ply) { return VALUE_MATE - ply; }
constexpr int mated_in(int ply) { return -VALUE_MATE + ply; }

// Bit tricks
inline int popcount(Bitboard b) { return __builtin_popcountll(b); }
inline int lsb(Bitboard b) { return __builtin_ctzll(b); }
inline int msb(Bitboard b) { return 63 - __builtin_clzll(b); }
inline int pop_lsb(Bitboard& b) { int s = lsb(b); b &= b - 1; return s; }
constexpr Bitboard sq_bb(int s) { return 1ULL << s; }
inline bool more_than_one(Bitboard b) { return b & (b - 1); }

std::string move_to_uci(Move m);
std::string sq_to_str(int s);
