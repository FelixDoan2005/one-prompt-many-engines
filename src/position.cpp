#include "position.h"

#include <cctype>
#include <cstring>
#include <sstream>

#include "movegen.h"

namespace {

// Every reversible non pawn move, keyed by its effect on the hash key.
u64 cuckooKeys[8192];
u16 cuckooMoves[8192];
inline int cuckooH1(u64 k) { return int(k & 0x1FFF); }
inline int cuckooH2(u64 k) { return int((k >> 16) & 0x1FFF); }

void initCuckoo() {
    for (int pc = 0; pc < 12; ++pc) {
        const PieceType pt = typeOf(Piece(pc));
        if (pt == PAWN)
            continue;
        for (int s1 = 0; s1 < 64; ++s1) {
            for (int s2 = s1 + 1; s2 < 64; ++s2) {
                if (!(pieceAttacks(pt, s1, 0) & bit(s2)))
                    continue;
                u64 key = Zobrist::psq[pc][s1] ^ Zobrist::psq[pc][s2] ^ Zobrist::side;
                u16 move = Move::make(s1, s2).data;
                int i = cuckooH1(key);
                for (;;) {
                    std::swap(cuckooKeys[i], key);
                    std::swap(cuckooMoves[i], move);
                    if (!move)
                        break;
                    i = i == cuckooH1(key) ? cuckooH2(key) : cuckooH1(key);
                }
            }
        }
    }
}

}  // namespace

namespace Zobrist {
u64 psq[13][64];
u64 side;
u64 castle[16];
u64 ep[8];
u64 rule50[16];

void init() {
    static bool done = false;
    if (done)
        return;
    done = true;
    // splitmix64 with a fixed seed, so keys are identical on every run and platform.
    u64 s = 0x6A09E667F3BCC909ULL;
    auto next = [&s]() {
        u64 z = (s += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    };
    for (int p = 0; p < 12; ++p)
        for (int sq = 0; sq < 64; ++sq)
            psq[p][sq] = next();
    for (int sq = 0; sq < 64; ++sq)
        psq[NO_PIECE][sq] = 0;
    side = next();
    for (int i = 0; i < 16; ++i)
        castle[i] = next();
    castle[0] = 0;
    for (int i = 0; i < 8; ++i)
        ep[i] = next();
    for (int i = 0; i < 16; ++i)
        rule50[i] = next();
    initCuckoo();
}
}  // namespace Zobrist

const char* Position::StartFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

namespace {

const char* PieceChars = "PNBRQKpnbrqk";

// castling rights lost when a piece moves from or to a square
constexpr int castleMaskFor(int s) {
    switch (s) {
    case 0: return 15 & ~WHITE_OOO;
    case 4: return 15 & ~(WHITE_OO | WHITE_OOO);
    case 7: return 15 & ~WHITE_OO;
    case 56: return 15 & ~BLACK_OOO;
    case 60: return 15 & ~(BLACK_OO | BLACK_OOO);
    case 63: return 15 & ~BLACK_OO;
    default: return 15;
    }
}

}  // namespace

Position::Position() {
    std::memset(byType, 0, sizeof(byType));
    std::memset(byColor, 0, sizeof(byColor));
    for (auto& p : board)
        p = NO_PIECE;
    stm = WHITE;
    fullmove = 1;
    states.reserve(1024);
    states.push_back(State{});
    states.back().epSquare = SQ_NONE;
    states.back().captured = NO_PIECE;
    states.back().move = MOVE_NONE;
}

void Position::putPiece(Piece pc, int s) {
    board[s] = pc;
    byType[typeOf(pc)] |= bit(s);
    byColor[colorOf(pc)] |= bit(s);
}

void Position::removePiece(int s) {
    Piece pc = board[s];
    byType[typeOf(pc)] ^= bit(s);
    byColor[colorOf(pc)] ^= bit(s);
    board[s] = NO_PIECE;
}

void Position::movePiece(int from, int to) {
    Piece pc = board[from];
    Bitboard m = bit(from) | bit(to);
    byType[typeOf(pc)] ^= m;
    byColor[colorOf(pc)] ^= m;
    board[from] = NO_PIECE;
    board[to] = pc;
}

void Position::computeKeys(State& st) const {
    st.key = st.pawnKey = st.nonPawnKey[0] = st.nonPawnKey[1] = st.minorKey = 0;
    Bitboard occ = pieces();
    while (occ) {
        int s = popLsb(occ);
        Piece pc = board[s];
        st.key ^= Zobrist::psq[pc][s];
        if (typeOf(pc) == PAWN) {
            st.pawnKey ^= Zobrist::psq[pc][s];
        } else {
            st.nonPawnKey[colorOf(pc)] ^= Zobrist::psq[pc][s];
            if (typeOf(pc) == KNIGHT || typeOf(pc) == BISHOP || typeOf(pc) == KING)
                st.minorKey ^= Zobrist::psq[pc][s];
        }
    }
    st.key ^= Zobrist::castle[st.castling];
    if (st.epSquare != SQ_NONE)
        st.key ^= Zobrist::ep[fileOf(st.epSquare)];
    if (stm == BLACK)
        st.key ^= Zobrist::side;
}

bool Position::isAttacked(int s, Color by, Bitboard occ) const {
    Bitboard theirs = byColor[by];
    if (PawnAttackTable[~by][s] & theirs & byType[PAWN])
        return true;
    if (KnightAttackTable[s] & theirs & byType[KNIGHT])
        return true;
    if (KingAttackTable[s] & theirs & byType[KING])
        return true;
    if (bishopAttacks(s, occ) & theirs & (byType[BISHOP] | byType[QUEEN]))
        return true;
    return (rookAttacks(s, occ) & theirs & (byType[ROOK] | byType[QUEEN])) != 0;
}

Bitboard Position::attackersTo(int s, Bitboard occ) const {
    return (PawnAttackTable[BLACK][s] & byColor[WHITE] & byType[PAWN]) |
           (PawnAttackTable[WHITE][s] & byColor[BLACK] & byType[PAWN]) |
           (KnightAttackTable[s] & byType[KNIGHT]) | (KingAttackTable[s] & byType[KING]) |
           (bishopAttacks(s, occ) & (byType[BISHOP] | byType[QUEEN])) |
           (rookAttacks(s, occ) & (byType[ROOK] | byType[QUEEN]));
}

Bitboard Position::attacksBy(Color c) const {
    Bitboard occ = pieces();
    Bitboard result = pawnAttacksBB(c, pieces(c, PAWN));
    Bitboard b = pieces(c, KNIGHT);
    while (b)
        result |= KnightAttackTable[popLsb(b)];
    b = pieces(c) & (byType[BISHOP] | byType[QUEEN]);
    while (b)
        result |= bishopAttacks(popLsb(b), occ);
    b = pieces(c) & (byType[ROOK] | byType[QUEEN]);
    while (b)
        result |= rookAttacks(popLsb(b), occ);
    return result | KingAttackTable[kingSq(c)];
}

Threats Position::threatsBy(Color c) const {
    const Bitboard occ = pieces();
    Threats t;
    t.pawn = pawnAttacksBB(c, pieces(c, PAWN));
    t.minor = t.pawn;
    Bitboard b = pieces(c, KNIGHT);
    while (b)
        t.minor |= KnightAttackTable[popLsb(b)];
    b = pieces(c, BISHOP);
    while (b)
        t.minor |= bishopAttacks(popLsb(b), occ);
    t.rook = t.minor;
    b = pieces(c, ROOK);
    while (b)
        t.rook |= rookAttacks(popLsb(b), occ);
    t.all = t.rook | KingAttackTable[kingSq(c)];
    b = pieces(c, QUEEN);
    while (b) {
        const int s = popLsb(b);
        t.all |= bishopAttacks(s, occ) | rookAttacks(s, occ);
    }
    return t;
}

Bitboard Position::computePinned(Color c) const {
    int ksq = kingSq(c);
    Bitboard them = byColor[~c];
    Bitboard snipers = ((rookAttacks(ksq, 0) & (byType[ROOK] | byType[QUEEN])) |
                        (bishopAttacks(ksq, 0) & (byType[BISHOP] | byType[QUEEN]))) &
                       them;
    Bitboard occ = pieces();
    Bitboard pinned = 0;
    while (snipers) {
        int s = popLsb(snipers);
        Bitboard between = BetweenTable[ksq][s] & occ;
        if (between && !moreThanOne(between))
            pinned |= between & byColor[c];
    }
    return pinned;
}

// Would the en passant capture from 'from' to 'ep' by color c leave its king safe?
bool Position::epLegal(Color c, int from, int epSq) const {
    int capSq = c == WHITE ? epSq - 8 : epSq + 8;
    int ksq = kingSq(c);
    Bitboard occ = (pieces() ^ bit(from) ^ bit(capSq)) | bit(epSq);
    Bitboard them = byColor[~c] & ~bit(capSq);
    if (bishopAttacks(ksq, occ) & them & (byType[BISHOP] | byType[QUEEN]))
        return false;
    if (rookAttacks(ksq, occ) & them & (byType[ROOK] | byType[QUEEN]))
        return false;
    if (KnightAttackTable[ksq] & them & byType[KNIGHT])
        return false;
    if (PawnAttackTable[c][ksq] & them & byType[PAWN])
        return false;
    return true;
}

bool Position::set(const std::string& fen) {
    std::istringstream ss(fen);
    std::string placement, color, castling, epStr;
    int half = 0, full = 1;
    if (!(ss >> placement >> color))
        return false;
    if (!(ss >> castling))
        castling = "-";
    if (!(ss >> epStr))
        epStr = "-";
    std::string tok;
    if (ss >> tok) {
        half = std::atoi(tok.c_str());
        if (ss >> tok)
            full = std::atoi(tok.c_str());
    }

    Piece newBoard[64];
    for (auto& p : newBoard)
        p = NO_PIECE;
    int r = 7, f = 0;
    int kings[2] = {0, 0};
    for (char ch : placement) {
        if (ch == '/') {
            if (f != 8 || r == 0)
                return false;
            --r;
            f = 0;
        } else if (ch >= '1' && ch <= '8') {
            f += ch - '0';
            if (f > 8)
                return false;
        } else {
            const char* p = std::strchr(PieceChars, ch);
            if (!p || f > 7)
                return false;
            Piece pc = Piece(p - PieceChars);
            if (typeOf(pc) == PAWN && (r == 0 || r == 7))
                return false;
            if (typeOf(pc) == KING)
                ++kings[colorOf(pc)];
            newBoard[makeSquare(f, r)] = pc;
            ++f;
        }
    }
    if (r != 0 || f != 8 || kings[0] != 1 || kings[1] != 1)
        return false;
    // more than 16 men a side cannot arise and would overflow fixed size buffers
    int men[2] = {0, 0};
    for (const Piece pc : newBoard)
        if (pc != NO_PIECE && ++men[colorOf(pc)] > 16)
            return false;
    if (color != "w" && color != "b")
        return false;

    Position np;
    for (int s = 0; s < 64; ++s)
        if (newBoard[s] != NO_PIECE)
            np.putPiece(newBoard[s], s);
    np.stm = color == "w" ? WHITE : BLACK;
    np.fullmove = full < 1 ? 1 : full;

    // the side not to move must not be in check
    if (np.isAttacked(np.kingSq(~np.stm), np.stm, np.pieces()))
        return false;

    int rights = 0;
    for (char ch : castling) {
        if (ch == 'K' && newBoard[4] == W_KING && newBoard[7] == W_ROOK)
            rights |= WHITE_OO;
        else if (ch == 'Q' && newBoard[4] == W_KING && newBoard[0] == W_ROOK)
            rights |= WHITE_OOO;
        else if (ch == 'k' && newBoard[60] == B_KING && newBoard[63] == B_ROOK)
            rights |= BLACK_OO;
        else if (ch == 'q' && newBoard[60] == B_KING && newBoard[56] == B_ROOK)
            rights |= BLACK_OOO;
    }

    State st{};
    st.castling = rights;
    st.epSquare = SQ_NONE;
    st.halfmove = half < 0 ? 0 : half;
    st.pliesFromNull = 0;
    st.captured = NO_PIECE;
    st.move = MOVE_NONE;

    if (epStr.size() == 2 && epStr[0] >= 'a' && epStr[0] <= 'h' && (epStr[1] == '3' || epStr[1] == '6')) {
        int e = makeSquare(epStr[0] - 'a', epStr[1] - '1');
        Color us = np.stm;
        int expectedRank = us == WHITE ? 5 : 2;
        int capSq = us == WHITE ? e - 8 : e + 8;
        if (rankOf(e) == expectedRank && newBoard[e] == NO_PIECE && newBoard[capSq] == makePiece(~us, PAWN)) {
            Bitboard cand = PawnAttackTable[~us][e] & np.pieces(us, PAWN);
            while (cand) {
                if (np.epLegal(us, popLsb(cand), e)) {
                    st.epSquare = e;
                    break;
                }
            }
        }
    }

    np.states.back() = st;
    np.computeKeys(np.states.back());
    np.states.back().checkers = np.attackersTo(np.kingSq(np.stm), np.pieces()) & np.byColor[~np.stm];
    np.states.back().pinned = np.computePinned(np.stm);
    *this = np;
    states.reserve(1024);
    return true;
}

std::string Position::fen() const {
    std::string out;
    for (int r = 7; r >= 0; --r) {
        int empty = 0;
        for (int f = 0; f < 8; ++f) {
            Piece pc = board[makeSquare(f, r)];
            if (pc == NO_PIECE) {
                ++empty;
                continue;
            }
            if (empty)
                out += char('0' + empty);
            empty = 0;
            out += PieceChars[pc];
        }
        if (empty)
            out += char('0' + empty);
        if (r)
            out += '/';
    }
    out += stm == WHITE ? " w " : " b ";
    const State& st = states.back();
    if (!st.castling)
        out += '-';
    if (st.castling & WHITE_OO)
        out += 'K';
    if (st.castling & WHITE_OOO)
        out += 'Q';
    if (st.castling & BLACK_OO)
        out += 'k';
    if (st.castling & BLACK_OOO)
        out += 'q';
    out += ' ';
    if (st.epSquare == SQ_NONE) {
        out += '-';
    } else {
        out += char('a' + fileOf(st.epSquare));
        out += char('1' + rankOf(st.epSquare));
    }
    out += ' ' + std::to_string(st.halfmove) + ' ' + std::to_string(fullmove);
    return out;
}

void Position::doMove(Move m, DirtyPieces* dp) {
    states.push_back(states.back());
    State& st = states.back();
    st.move = m;
    ++st.halfmove;
    ++st.pliesFromNull;

    const Color us = stm, them = ~us;
    const int from = m.from(), to = m.to();
    const Piece pc = board[from];
    const MoveType mt = m.type();
    Piece captured = NO_PIECE;
    u64 key = st.key ^ Zobrist::side;

    if (dp)
        dp->n = 0;

    if (st.epSquare != SQ_NONE) {
        key ^= Zobrist::ep[fileOf(st.epSquare)];
        st.epSquare = SQ_NONE;
    }

    auto updatePieceKey = [&](Piece p, u64 k) {
        if (typeOf(p) == PAWN) {
            st.pawnKey ^= k;
        } else {
            st.nonPawnKey[colorOf(p)] ^= k;
            if (typeOf(p) == KNIGHT || typeOf(p) == BISHOP || typeOf(p) == KING)
                st.minorKey ^= k;
        }
    };

    if (mt == CASTLING) {
        const int rfrom = to > from ? from + 3 : from - 4;
        const int rto = to > from ? from + 1 : from - 1;
        const Piece rook = makePiece(us, ROOK);
        movePiece(from, to);
        movePiece(rfrom, rto);
        u64 kk = Zobrist::psq[pc][from] ^ Zobrist::psq[pc][to];
        u64 rk = Zobrist::psq[rook][rfrom] ^ Zobrist::psq[rook][rto];
        key ^= kk ^ rk;
        updatePieceKey(pc, kk);
        updatePieceKey(rook, rk);
        if (dp) {
            dp->add(pc, from, to);
            dp->add(rook, rfrom, rto);
        }
    } else {
        int capSq = to;
        if (mt == EN_PASSANT) {
            capSq = us == WHITE ? to - 8 : to + 8;
            captured = makePiece(them, PAWN);
        } else {
            captured = board[to];
        }
        if (captured != NO_PIECE) {
            removePiece(capSq);
            u64 k = Zobrist::psq[captured][capSq];
            key ^= k;
            updatePieceKey(captured, k);
            st.halfmove = 0;
        }
        if (mt == PROMOTION) {
            const Piece promoted = makePiece(us, m.promo());
            removePiece(from);
            putPiece(promoted, to);
            key ^= Zobrist::psq[pc][from] ^ Zobrist::psq[promoted][to];
            st.pawnKey ^= Zobrist::psq[pc][from];
            updatePieceKey(promoted, Zobrist::psq[promoted][to]);
            if (dp) {
                dp->add(pc, from, SQ_NONE);
                dp->add(promoted, SQ_NONE, to);
            }
        } else {
            movePiece(from, to);
            u64 k = Zobrist::psq[pc][from] ^ Zobrist::psq[pc][to];
            key ^= k;
            updatePieceKey(pc, k);
            if (dp)
                dp->add(pc, from, to);
        }
        if (captured != NO_PIECE && dp)
            dp->add(captured, capSq, SQ_NONE);
    }
    st.captured = captured;

    const int newRights = st.castling & castleMaskFor(from) & castleMaskFor(to);
    if (newRights != st.castling) {
        key ^= Zobrist::castle[st.castling] ^ Zobrist::castle[newRights];
        st.castling = newRights;
    }

    stm = them;
    if (us == BLACK)
        ++fullmove;

    if (typeOf(pc) == PAWN) {
        st.halfmove = 0;
        if ((from ^ to) == 16) {
            const int epSq = (from + to) / 2;
            Bitboard cand = PawnAttackTable[us][epSq] & pieces(them, PAWN);
            while (cand) {
                if (epLegal(them, popLsb(cand), epSq)) {
                    st.epSquare = epSq;
                    key ^= Zobrist::ep[fileOf(epSq)];
                    break;
                }
            }
        }
    }

    st.key = key;
    st.checkers = attackersTo(kingSq(them), pieces()) & byColor[us];
    st.pinned = computePinned(them);
}

void Position::undoMove() {
    const State& st = states.back();
    const Move m = st.move;
    const Color us = ~stm;
    const int from = m.from(), to = m.to();
    const MoveType mt = m.type();

    stm = us;
    if (us == BLACK)
        --fullmove;

    if (mt == CASTLING) {
        const int rfrom = to > from ? from + 3 : from - 4;
        const int rto = to > from ? from + 1 : from - 1;
        movePiece(to, from);
        movePiece(rto, rfrom);
    } else {
        if (mt == PROMOTION) {
            removePiece(to);
            putPiece(makePiece(us, PAWN), from);
        } else {
            movePiece(to, from);
        }
        if (st.captured != NO_PIECE) {
            const int capSq = mt == EN_PASSANT ? (us == WHITE ? to - 8 : to + 8) : to;
            putPiece(st.captured, capSq);
        }
    }
    states.pop_back();
}

void Position::doNullMove() {
    states.push_back(states.back());
    State& st = states.back();
    st.move = MOVE_NONE;
    st.captured = NO_PIECE;
    ++st.halfmove;
    st.pliesFromNull = 0;
    if (st.epSquare != SQ_NONE) {
        st.key ^= Zobrist::ep[fileOf(st.epSquare)];
        st.epSquare = SQ_NONE;
    }
    st.key ^= Zobrist::side;
    stm = ~stm;
    st.checkers = 0;
    st.pinned = computePinned(stm);
}

void Position::undoNullMove() {
    states.pop_back();
    stm = ~stm;
}

bool Position::isLegal(Move m) const {
    if (!m)
        return false;
    const Color us = stm, them = ~us;
    const int from = m.from(), to = m.to();
    const Piece pc = board[from];
    if (pc == NO_PIECE || colorOf(pc) != us)
        return false;
    if (byColor[us] & bit(to))
        return false;
    const PieceType pt = typeOf(pc);
    const MoveType mt = m.type();
    const Bitboard occ = pieces();
    const State& st = states.back();

    if (mt != PROMOTION && ((m.data >> 12) & 3) != 0)
        return false;  // non canonical encoding

    if (mt == CASTLING) {
        if (pt != KING || st.checkers || from != (us == WHITE ? 4 : 60))
            return false;
        const bool kingSide = to > from;
        if (to != from + (kingSide ? 2 : -2))
            return false;
        const int right = us == WHITE ? (kingSide ? WHITE_OO : WHITE_OOO)
                                      : (kingSide ? BLACK_OO : BLACK_OOO);
        if (!(st.castling & right))
            return false;
        const int rfrom = kingSide ? from + 3 : from - 4;
        if (BetweenTable[from][rfrom] & occ)
            return false;
        const int step = kingSide ? 1 : -1;
        return !isAttacked(from + step, them, occ) && !isAttacked(to, them, occ);
    }

    if (mt == EN_PASSANT)
        return pt == PAWN && to == st.epSquare && (PawnAttackTable[us][from] & bit(to)) &&
               epLegal(us, from, to);

    if (pt == PAWN) {
        const bool lastRank = relativeRank(us, to) == 7;
        if (lastRank != (mt == PROMOTION))
            return false;
        const int up = us == WHITE ? 8 : -8;
        if (PawnAttackTable[us][from] & bit(to)) {
            if (!(byColor[them] & bit(to)))
                return false;
        } else if (to == from + up) {
            if (occ & bit(to))
                return false;
        } else if (to == from + 2 * up) {
            if (relativeRank(us, from) != 1 || (occ & (bit(to) | bit(from + up))))
                return false;
        } else {
            return false;
        }
    } else {
        if (mt == PROMOTION)
            return false;
        if (!(pieceAttacks(pt, from, occ) & bit(to)))
            return false;
    }

    if (pt == KING)
        return !isAttacked(to, them, occ ^ bit(from));

    const int ksq = kingSq(us);
    if (st.checkers) {
        if (moreThanOne(st.checkers))
            return false;
        const int checker = lsb(st.checkers);
        if (!((BetweenTable[ksq][checker] | st.checkers) & bit(to)))
            return false;
    }
    if ((st.pinned & bit(from)) && !(LineTable[ksq][from] & bit(to)))
        return false;
    return true;
}

bool Position::givesCheck(Move m) const {
    const Color us = stm, them = ~us;
    const int from = m.from(), to = m.to();
    const int ksq = kingSq(them);
    const MoveType mt = m.type();
    Bitboard occ = (pieces() ^ bit(from)) | bit(to);
    const PieceType pt = mt == PROMOTION ? m.promo() : typeOf(board[from]);

    if (pt == PAWN) {
        if (PawnAttackTable[us][to] & bit(ksq))
            return true;
    } else if (pt != KING) {
        if (pieceAttacks(pt, to, occ) & bit(ksq))
            return true;
    }

    Bitboard diag = byColor[us] & (byType[BISHOP] | byType[QUEEN]) & ~bit(from);
    Bitboard orth = byColor[us] & (byType[ROOK] | byType[QUEEN]) & ~bit(from);
    if (mt == EN_PASSANT) {
        occ ^= bit(us == WHITE ? to - 8 : to + 8);
    } else if (mt == CASTLING) {
        const int rfrom = to > from ? from + 3 : from - 4;
        const int rto = to > from ? from + 1 : from - 1;
        occ = (occ ^ bit(rfrom)) | bit(rto);
        orth = (orth & ~bit(rfrom)) | bit(rto);
    }
    return (bishopAttacks(ksq, occ) & diag) || (rookAttacks(ksq, occ) & orth);
}

bool Position::seeGE(Move m, int threshold) const {
    static const int value[7] = {100, 300, 300, 500, 900, 0, 0};
    const MoveType mt = m.type();
    if (mt == CASTLING)
        return 0 >= threshold;
    const int from = m.from(), to = m.to();

    int victim = mt == EN_PASSANT ? value[PAWN]
                 : board[to] == NO_PIECE ? 0
                                         : value[typeOf(board[to])];
    int mover = value[typeOf(board[from])];
    if (mt == PROMOTION) {
        victim += value[m.promo()] - value[PAWN];
        mover = value[m.promo()];
    }

    int margin = victim - threshold;
    if (margin < 0)
        return false;
    margin -= mover;
    if (margin >= 0)
        return true;

    Bitboard occ = (pieces() ^ bit(from)) | bit(to);
    if (mt == EN_PASSANT)
        occ ^= bit(stm == WHITE ? to - 8 : to + 8);
    const Bitboard diag = byType[BISHOP] | byType[QUEEN];
    const Bitboard orth = byType[ROOK] | byType[QUEEN];
    Bitboard attackers = attackersTo(to, occ);
    Color side = ~stm;

    // margin < 0 here: 'side' is to recapture. Stop once the side that just
    // captured stays ahead even if its capturing piece is lost.
    for (;;) {
        attackers &= occ;
        const Bitboard mine = attackers & byColor[side];
        if (!mine)
            break;
        int pt = PAWN;
        while (!(mine & byType[pt]))
            ++pt;
        if (pt == KING && (attackers & byColor[~side]))
            break;
        occ ^= bit(lsb(mine & byType[pt]));
        if (pt == PAWN || pt == BISHOP || pt == QUEEN)
            attackers |= bishopAttacks(to, occ) & diag;
        if (pt == ROOK || pt == QUEEN)
            attackers |= rookAttacks(to, occ) & orth;
        side = ~side;
        margin = -margin - 1 - value[pt];
        if (margin >= 0)
            break;
    }
    return side != stm;
}

bool Position::isRepetition(int ply) const {
    const State& st = states.back();
    const int end = std::min({st.halfmove, st.pliesFromNull, int(states.size()) - 1});
    int count = 0;
    const int last = int(states.size()) - 1;
    for (int i = 4; i <= end; i += 2) {
        if (states[last - i].key == st.key) {
            if (i < ply)
                return true;  // repeated inside the search tree
            if (++count == 2)
                return true;  // third occurrence including game history
        }
    }
    return false;
}

bool Position::upcomingRepetition(int ply) const {
    const State& st = states.back();
    const int end = std::min({st.halfmove, st.pliesFromNull, int(states.size()) - 1});
    if (end < 3)
        return false;
    const int last = int(states.size()) - 1;
    for (int i = 3; i <= end && i < ply; i += 2) {
        const u64 diff = st.key ^ states[last - i].key;
        int j = cuckooH1(diff);
        if (cuckooKeys[j] != diff) {
            j = cuckooH2(diff);
            if (cuckooKeys[j] != diff)
                continue;
        }
        const Move m{cuckooMoves[j]};
        const int s1 = m.from(), s2 = m.to();
        if (BetweenTable[s1][s2] & pieces())
            continue;
        const int sq = board[s1] != NO_PIECE ? s1 : s2;
        if (board[sq] != NO_PIECE && colorOf(board[sq]) == stm)
            return true;
    }
    return false;
}

bool Position::insufficientMaterial() const {
    if (byType[PAWN] | byType[ROOK] | byType[QUEEN])
        return false;
    const Bitboard minors = byType[KNIGHT] | byType[BISHOP];
    if (!moreThanOne(minors))
        return true;  // bare kings or a single minor
    if (byType[KNIGHT])
        return false;
    return !(byType[BISHOP] & DARK_SQUARES_BB) || !(byType[BISHOP] & ~DARK_SQUARES_BB);
}

bool Position::isDraw(int ply) const {
    const State& st = states.back();
    if (st.halfmove >= 100) {
        if (!st.checkers || hasLegalMove())
            return true;
    }
    if (insufficientMaterial())
        return true;
    return isRepetition(ply);
}

bool Position::hasLegalMove() const {
    const State& st = states.back();
    if (!st.checkers) {
        const Bitboard pawns = pieces(stm, PAWN) & ~st.pinned;
        if (shiftUp(stm, pawns) & ~pieces())
            return true;
        Bitboard knights = pieces(stm, KNIGHT) & ~st.pinned;
        while (knights)
            if (KnightAttackTable[popLsb(knights)] & ~pieces(stm))
                return true;
    }
    MoveList list;
    generate<ALL_MOVES>(*this, list);
    return list.size > 0;
}

u64 Position::keyAfter(Move m) const {
    const int from = m.from(), to = m.to();
    u64 k = states.back().key ^ Zobrist::side;
    k ^= Zobrist::psq[board[from]][from] ^ Zobrist::psq[board[from]][to];
    if (board[to] != NO_PIECE)
        k ^= Zobrist::psq[board[to]][to];
    return k;
}

bool Position::consistent() const {
    Bitboard types = 0, colors[2] = {0, 0};
    for (int s = 0; s < 64; ++s) {
        const Piece pc = board[s];
        if (pc == NO_PIECE) {
            if (pieces() & bit(s))
                return false;
            continue;
        }
        if (!(byType[typeOf(pc)] & bit(s)) || !(byColor[colorOf(pc)] & bit(s)))
            return false;
    }
    for (int pt = PAWN; pt <= KING; ++pt) {
        if (types & byType[pt])
            return false;
        types |= byType[pt];
    }
    colors[0] = byColor[0];
    colors[1] = byColor[1];
    if ((colors[0] & colors[1]) || (colors[0] | colors[1]) != types)
        return false;
    if (popcount(pieces(WHITE, KING)) != 1 || popcount(pieces(BLACK, KING)) != 1)
        return false;
    const State& st = states.back();
    State fresh = st;
    computeKeys(fresh);
    if (fresh.key != st.key || fresh.pawnKey != st.pawnKey || fresh.minorKey != st.minorKey ||
        fresh.nonPawnKey[0] != st.nonPawnKey[0] || fresh.nonPawnKey[1] != st.nonPawnKey[1])
        return false;
    if (st.checkers != (attackersTo(kingSq(stm), pieces()) & byColor[~stm]))
        return false;
    return st.pinned == computePinned(stm);
}

std::string moveToUci(Move m) {
    if (!m)
        return "0000";
    std::string s;
    s += char('a' + fileOf(m.from()));
    s += char('1' + rankOf(m.from()));
    s += char('a' + fileOf(m.to()));
    s += char('1' + rankOf(m.to()));
    if (m.type() == PROMOTION)
        s += "nbrq"[m.promo() - KNIGHT];
    return s;
}

Move uciToMove(const Position& pos, const std::string& s) {
    MoveList list;
    generate<ALL_MOVES>(pos, list);
    std::string lower = s;
    for (auto& c : lower)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    for (int i = 0; i < list.size; ++i)
        if (moveToUci(list.moves[i]) == lower)
            return list.moves[i];
    return MOVE_NONE;
}
