#pragma once

#include <string>
#include <vector>

#include "bitboard.h"
#include "types.h"

// Piece changes made by one move, consumed by the incremental evaluator.
struct DirtyPiece {
    u8 piece;
    u8 from;  // SQ_NONE when a piece appears
    u8 to;    // SQ_NONE when a piece disappears
};

struct DirtyPieces {
    int n = 0;
    DirtyPiece d[4];
    void add(int piece, int from, int to) { d[n++] = {u8(piece), u8(from), u8(to)}; }
};

enum CastlingRight : int { WHITE_OO = 1, WHITE_OOO = 2, BLACK_OO = 4, BLACK_OOO = 8 };

namespace Zobrist {
extern u64 psq[13][64];
extern u64 side;
extern u64 castle[16];
extern u64 ep[8];
extern u64 rule50[16];
void init();  // call after initBitboards()
}  // namespace Zobrist

struct State {
    u64 key;
    u64 pawnKey;
    u64 nonPawnKey[2];
    u64 minorKey;
    Bitboard checkers;
    Bitboard pinned;   // pieces of the side to move pinned to their king
    int castling;
    int epSquare;      // only set when a legal en passant capture exists
    int halfmove;
    int pliesFromNull;
    Piece captured;
    Move move;
};

// Squares attacked by one side, cumulative by the value of the attacker.
struct Threats {
    Bitboard pawn = 0;   // attacked by a pawn
    Bitboard minor = 0;  // ... or a knight or bishop
    Bitboard rook = 0;   // ... or a rook
    Bitboard all = 0;    // ... or a queen or the king

    // squares where a piece of this type would be attacked by a cheaper one
    Bitboard cheaper(int pt) const {
        return pt == KNIGHT || pt == BISHOP ? pawn : pt == ROOK ? minor : pt == QUEEN ? rook : 0;
    }
};

class Position {
public:
    static const char* StartFen;

    Position();
    // Returns false for malformed or illegal FEN input. The position is unchanged then.
    bool set(const std::string& fen);
    std::string fen() const;

    Color side() const { return stm; }
    Piece pieceOn(int s) const { return board[s]; }
    Bitboard pieces() const { return byColor[WHITE] | byColor[BLACK]; }
    Bitboard pieces(Color c) const { return byColor[c]; }
    Bitboard pieces(PieceType pt) const { return byType[pt]; }
    Bitboard pieces(Color c, PieceType pt) const { return byColor[c] & byType[pt]; }
    Bitboard pieces(PieceType a, PieceType b) const { return byType[a] | byType[b]; }
    int kingSq(Color c) const { return lsb(byColor[c] & byType[KING]); }

    const State& state() const { return states.back(); }
    u64 key() const { return states.back().key; }
    int halfmoveClock() const { return states.back().halfmove; }
    int fullmoveNumber() const { return fullmove; }
    bool inCheck() const { return states.back().checkers != 0; }
    Bitboard checkers() const { return states.back().checkers; }

    void doMove(Move m, DirtyPieces* dp = nullptr);
    void undoMove();
    void doNullMove();
    void undoNullMove();

    bool isAttacked(int s, Color by, Bitboard occ) const;
    Bitboard attackersTo(int s, Bitboard occ) const;
    Bitboard attacksBy(Color c) const;  // every square attacked by c
    Threats threatsBy(Color c) const;
    bool isLegal(Move m) const;         // full check, safe for any 16 bit value
    bool isCapture(Move m) const {
        return (board[m.to()] != NO_PIECE && m.type() != CASTLING) || m.type() == EN_PASSANT;
    }
    bool isNoisy(Move m) const {
        return isCapture(m) ? (m.type() != PROMOTION || m.promo() == QUEEN)
                            : (m.type() == PROMOTION && m.promo() == QUEEN);
    }
    Piece movedPiece(Move m) const { return board[m.from()]; }
    PieceType capturedType(Move m) const {
        if (m.type() == EN_PASSANT)
            return PAWN;
        if (m.type() == CASTLING || board[m.to()] == NO_PIECE)
            return NO_PIECE_TYPE;
        return typeOf(board[m.to()]);
    }
    bool givesCheck(Move m) const;
    bool seeGE(Move m, int threshold) const;

    // ply is the distance from the search root.
    bool isRepetition(int ply) const;
    // True if the side to move has a move that repeats a position reached inside
    // the search tree (cuckoo hashing of reversible moves).
    bool upcomingRepetition(int ply) const;
    bool isDraw(int ply) const;
    bool insufficientMaterial() const;
    bool hasNonPawnMaterial(Color c) const {
        return (byColor[c] & ~(byType[PAWN] | byType[KING])) != 0;
    }
    bool hasLegalMove() const;

    // Approximate key after a move, only used to prefetch the hash table.
    u64 keyAfter(Move m) const;

    size_t historySize() const { return states.size(); }
    // Recomputes every incrementally maintained value and compares it (tests).
    bool consistent() const;

private:
    Bitboard byType[6];
    Bitboard byColor[2];
    Piece board[64];
    Color stm;
    int fullmove;
    std::vector<State> states;

    void putPiece(Piece pc, int s);
    void removePiece(int s);
    void movePiece(int from, int to);
    bool epLegal(Color c, int from, int ep) const;
    Bitboard computePinned(Color c) const;
    void computeKeys(State& st) const;
};

std::string moveToUci(Move m);
// Returns MOVE_NONE if the string is not a legal move in the position.
Move uciToMove(const Position& pos, const std::string& s);
