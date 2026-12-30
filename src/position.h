// Tidewater - board representation, make/unmake, FEN, legality, repetition
#pragma once
#include "types.h"
#include "bitboard.h"
#include <string>

namespace Zobrist {
extern Key psq[12][64];
extern Key castling[16];
extern Key epFile[8];
extern Key side;
void init();
}  // namespace Zobrist

struct StateInfo {
    Key key;
    Key pawnKey;
    Bitboard checkers;
    Bitboard pinned;  // side-to-move pieces pinned to own king
    Bitboard dcBlockers;   // side-to-move pieces whose move may uncover a check on the enemy king
    Bitboard checkSq[6];   // squares from which a piece of the side to move attacks the enemy king (KING: none)
    int castling;
    int ep;  // NO_SQ unless a legal en passant capture exists
    int rule50;
    int pliesFromNull;
    Piece captured;
    Move move;
    int nonPawn[2];  // non-pawn material (simple units) per colour
};

constexpr int MAX_STATES = 2048;

class Position {
public:
    Bitboard byType[6];
    Bitboard byColor[2];
    Piece board[64];
    Color stm;
    int gamePly;  // plies since the FEN's start (fullmove bookkeeping)
    int fullmoveBase;
    StateInfo states[MAX_STATES];
    StateInfo* st;

    Position() { set_startpos(); }
    Position(const Position& o) { copy_from(o); }
    Position& operator=(const Position& o) { if (this != &o) copy_from(o); return *this; }

    bool set_fen(const std::string& fen);
    void set_startpos();
    std::string fen() const;

    Bitboard pieces() const { return byColor[0] | byColor[1]; }
    Bitboard pieces(Color c) const { return byColor[c]; }
    Bitboard pieces(PieceType pt) const { return byType[pt]; }
    Bitboard pieces(Color c, PieceType pt) const { return byColor[c] & byType[pt]; }
    Bitboard pieces(PieceType a, PieceType b) const { return byType[a] | byType[b]; }
    int king_sq(Color c) const { return lsb(pieces(c, KING)); }
    Piece piece_on(int s) const { return board[s]; }
    bool in_check() const { return st->checkers != 0; }
    Key key() const { return st->key; }

    Bitboard attackers_to(int s, Bitboard occ) const;
    bool attacked_by(Color c, int s, Bitboard occ) const;
    bool attacked_by(Color c, int s) const { return attacked_by(c, s, pieces()); }

    void make_move(Move m);
    void unmake_move(Move m);
    void make_null();
    void unmake_null();

    bool is_pseudo_legal(Move m) const;  // for TT/killer moves
    bool is_legal(Move m) const;         // m must be pseudo-legal
    bool gives_check(Move m) const;
    // key after a normal move, ignoring castling-right/ep/promotion details (TT prefetch hint only)
    Key key_after(Move m) const {
        int from = m & 63, to = (m >> 6) & 63;
        Piece pc = board[from], cap = board[to];
        Key k = st->key ^ Zobrist::side ^ Zobrist::psq[pc][from] ^ Zobrist::psq[pc][to];
        if (cap != NO_PIECE) k ^= Zobrist::psq[cap][to];
        if (st->ep != NO_SQ) k ^= Zobrist::epFile[st->ep & 7];
        return k;
    }
    bool see_ge(Move m, int threshold) const;

    bool is_repetition(int ply) const;  // ply = distance from search root
    bool insufficient_material() const;
    bool has_non_pawn(Color c) const { return st->nonPawn[c] > 0; }
    Move parse_uci(const std::string& s) const;  // returns MOVE_NONE if not legal
    int rule50() const { return st->rule50; }
    void compact_history();  // drop states that can no longer matter for repetition

    // Debug: recompute everything and compare with incremental state
    bool verify() const;
    Key compute_key() const;
    Key compute_pawn_key() const;

private:
    void copy_from(const Position& o);
    void put_piece(Piece p, int s);
    void remove_piece(int s);
    void move_piece(int from, int to);
    void update_check_info();
    bool ep_capture_possible(int epSq) const;  // legal capture exists for side to move
    Bitboard compute_pinned(Color c) const;
    Bitboard compute_dc_blockers() const;
    void compute_check_squares();
    bool gives_check_slow(Move m) const;
};

constexpr int PieceValueSEE[7] = {100, 320, 330, 500, 950, 20000, 0};
