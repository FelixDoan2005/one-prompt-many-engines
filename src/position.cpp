// Tidewater - position implementation
#include "position.h"
#include "movegen.h"
#include <cstring>
#include <sstream>
#include <cctype>

namespace Zobrist {
Key psq[12][64];
Key castling[16];
Key epFile[8];
Key side;

static uint64_t splitmix(uint64_t& x) {
    uint64_t z = (x += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

void init() {
    uint64_t seed = 0x7469646577617465ULL;  // "tidewate"
    for (int p = 0; p < 12; p++)
        for (int s = 0; s < 64; s++) psq[p][s] = splitmix(seed);
    Key cr[4];
    for (int i = 0; i < 4; i++) cr[i] = splitmix(seed);
    for (int m = 0; m < 16; m++) {
        castling[m] = 0;
        for (int i = 0; i < 4; i++)
            if (m & (1 << i)) castling[m] ^= cr[i];
    }
    for (int f = 0; f < 8; f++) epFile[f] = splitmix(seed);
    side = splitmix(seed);
}
}  // namespace Zobrist

static int CastleMask[64];
static const int NonPawnValue[6] = {0, 3, 3, 5, 9, 0};

static struct CastleInit {
    CastleInit() {
        for (int s = 0; s < 64; s++) CastleMask[s] = 0;
        CastleMask[E1] = WK_CASTLE | WQ_CASTLE;
        CastleMask[H1] = WK_CASTLE;
        CastleMask[A1] = WQ_CASTLE;
        CastleMask[E8] = BK_CASTLE | BQ_CASTLE;
        CastleMask[H8] = BK_CASTLE;
        CastleMask[A8] = BQ_CASTLE;
    }
} castleInit;

void Position::copy_from(const Position& o) {
    std::memcpy(byType, o.byType, sizeof(byType));
    std::memcpy(byColor, o.byColor, sizeof(byColor));
    std::memcpy(board, o.board, sizeof(board));
    stm = o.stm;
    gamePly = o.gamePly;
    fullmoveBase = o.fullmoveBase;
    int n = int(o.st - o.states);
    std::memcpy(states, o.states, sizeof(StateInfo) * (n + 1));
    st = states + n;
}

void Position::put_piece(Piece p, int s) {
    board[s] = p;
    byType[type_of(p)] |= sq_bb(s);
    byColor[color_of(p)] |= sq_bb(s);
}

void Position::remove_piece(int s) {
    Piece p = board[s];
    byType[type_of(p)] &= ~sq_bb(s);
    byColor[color_of(p)] &= ~sq_bb(s);
    board[s] = NO_PIECE;
}

void Position::move_piece(int from, int to) {
    Piece p = board[from];
    Bitboard ft = sq_bb(from) | sq_bb(to);
    byType[type_of(p)] ^= ft;
    byColor[color_of(p)] ^= ft;
    board[from] = NO_PIECE;
    board[to] = p;
}

Bitboard Position::attackers_to(int s, Bitboard occ) const {
    return (PawnAttacks[BLACK][s] & pieces(WHITE, PAWN)) |
           (PawnAttacks[WHITE][s] & pieces(BLACK, PAWN)) |
           (KnightAttacks[s] & byType[KNIGHT]) |
           (bishop_attacks(s, occ) & (byType[BISHOP] | byType[QUEEN])) |
           (rook_attacks(s, occ) & (byType[ROOK] | byType[QUEEN])) |
           (KingAttacks[s] & byType[KING]);
}

bool Position::attacked_by(Color c, int s, Bitboard occ) const {
    Bitboard them = byColor[c];
    if (PawnAttacks[~c][s] & byType[PAWN] & them) return true;
    if (KnightAttacks[s] & byType[KNIGHT] & them) return true;
    if (KingAttacks[s] & byType[KING] & them) return true;
    if (bishop_attacks(s, occ) & (byType[BISHOP] | byType[QUEEN]) & them) return true;
    if (rook_attacks(s, occ) & (byType[ROOK] | byType[QUEEN]) & them) return true;
    return false;
}

Bitboard Position::compute_pinned(Color c) const {
    int ksq = king_sq(c);
    Color them = ~c;
    Bitboard snipers = (rook_attacks(ksq, 0) & (pieces(them, ROOK) | pieces(them, QUEEN))) |
                       (bishop_attacks(ksq, 0) & (pieces(them, BISHOP) | pieces(them, QUEEN)));
    Bitboard pinned = 0, occ = pieces();
    while (snipers) {
        int s = pop_lsb(snipers);
        Bitboard b = BetweenBB[ksq][s] & occ;
        if (b && !more_than_one(b)) pinned |= b & byColor[c];
    }
    return pinned;
}

Bitboard Position::compute_dc_blockers() const {
    Color us = stm, them = ~us;
    int ksq = king_sq(them);
    Bitboard snipers = (rook_attacks(ksq, 0) & (pieces(us, ROOK) | pieces(us, QUEEN))) |
                       (bishop_attacks(ksq, 0) & (pieces(us, BISHOP) | pieces(us, QUEEN)));
    Bitboard res = 0, occ = pieces();
    while (snipers) {
        int s = pop_lsb(snipers);
        Bitboard b = BetweenBB[ksq][s] & occ;
        if (b && !more_than_one(b)) res |= b & byColor[us];
    }
    return res;
}

void Position::compute_check_squares() {
    Color us = stm, them = ~us;
    int ksq = king_sq(them);
    Bitboard occ = pieces();
    st->checkSq[PAWN] = PawnAttacks[them][ksq];
    st->checkSq[KNIGHT] = KnightAttacks[ksq];
    st->checkSq[BISHOP] = bishop_attacks(ksq, occ);
    st->checkSq[ROOK] = rook_attacks(ksq, occ);
    st->checkSq[QUEEN] = st->checkSq[BISHOP] | st->checkSq[ROOK];
    st->checkSq[KING] = 0;
    st->dcBlockers = compute_dc_blockers();
}

void Position::update_check_info() {
    st->checkers = attackers_to(king_sq(stm), pieces()) & byColor[~stm];
    st->pinned = compute_pinned(stm);
    compute_check_squares();
}

bool Position::ep_capture_possible(int epSq) const {
    Color us = stm, them = ~stm;
    int capsq = epSq - pawn_push(us);
    Bitboard cands = PawnAttacks[them][epSq] & pieces(us, PAWN);
    if (!cands) return false;
    int ksq = king_sq(us);
    while (cands) {
        int from = pop_lsb(cands);
        Bitboard occ = (pieces() ^ sq_bb(from) ^ sq_bb(capsq)) | sq_bb(epSq);
        Bitboard att = (rook_attacks(ksq, occ) & (pieces(them, ROOK) | pieces(them, QUEEN))) |
                       (bishop_attacks(ksq, occ) & (pieces(them, BISHOP) | pieces(them, QUEEN))) |
                       (KnightAttacks[ksq] & pieces(them, KNIGHT)) |
                       (PawnAttacks[us][ksq] & pieces(them, PAWN) & ~sq_bb(capsq));
        if (!att) return true;
    }
    return false;
}

Key Position::compute_key() const {
    Key k = 0;
    for (int s = 0; s < 64; s++)
        if (board[s] != NO_PIECE) k ^= Zobrist::psq[board[s]][s];
    k ^= Zobrist::castling[st->castling];
    if (st->ep != NO_SQ) k ^= Zobrist::epFile[file_of(st->ep)];
    if (stm == BLACK) k ^= Zobrist::side;
    return k;
}

Key Position::compute_pawn_key() const {
    Key k = 0;
    Bitboard b = byType[PAWN];
    while (b) {
        int s = pop_lsb(b);
        k ^= Zobrist::psq[board[s]][s];
    }
    return k;
}

void Position::set_startpos() {
    set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

bool Position::set_fen(const std::string& fen) {
    std::istringstream is(fen);
    std::string placement, side, castle = "-", ep = "-";
    int half = 0, full = 1;
    if (!(is >> placement >> side)) return false;
    is >> castle >> ep;
    if (!(is >> half)) half = 0;
    if (!(is >> full)) full = 1;

    Bitboard nbT[6] = {}, nbC[2] = {};
    Piece nb[64];
    for (int s = 0; s < 64; s++) nb[s] = NO_PIECE;
    int r = 7, f = 0;
    for (char c : placement) {
        if (c == '/') {
            if (f != 8) return false;
            r--; f = 0;
            if (r < 0) return false;
        } else if (c >= '1' && c <= '8') {
            f += c - '0';
            if (f > 8) return false;
        } else {
            const char* pcs = "PNBRQKpnbrqk";
            const char* p = std::strchr(pcs, c);
            if (!p || f >= 8) return false;
            int idx = int(p - pcs);
            int s = make_sq(f, r);
            nb[s] = Piece(idx);
            nbT[type_of(Piece(idx))] |= sq_bb(s);
            nbC[color_of(Piece(idx))] |= sq_bb(s);
            f++;
        }
    }
    if (r != 0 || f != 8) return false;
    if (popcount(nbT[KING] & nbC[WHITE]) != 1 || popcount(nbT[KING] & nbC[BLACK]) != 1) return false;
    if (nbT[PAWN] & (RANK_1_BB | RANK_8_BB)) return false;
    Color s2m;
    if (side == "w") s2m = WHITE;
    else if (side == "b") s2m = BLACK;
    else return false;

    // Validate on a backup so that a rejected FEN leaves the position unchanged
    Bitboard oldT[6], oldC[2];
    Piece oldB[64];
    Color oldStm = stm;
    std::memcpy(oldT, byType, sizeof(byType));
    std::memcpy(oldC, byColor, sizeof(byColor));
    std::memcpy(oldB, board, sizeof(board));
    std::memcpy(byType, nbT, sizeof(byType));
    std::memcpy(byColor, nbC, sizeof(byColor));
    std::memcpy(board, nb, sizeof(board));
    stm = s2m;
    // The side not to move must not be in check
    if (attacked_by(stm, king_sq(~stm))) {
        std::memcpy(byType, oldT, sizeof(byType));
        std::memcpy(byColor, oldC, sizeof(byColor));
        std::memcpy(board, oldB, sizeof(board));
        stm = oldStm;
        return false;
    }

    st = states;
    std::memset(st, 0, sizeof(StateInfo));
    int cr = 0;
    for (char c : castle) {
        if (c == 'K' && board[E1] == W_KING && board[H1] == W_ROOK) cr |= WK_CASTLE;
        if (c == 'Q' && board[E1] == W_KING && board[A1] == W_ROOK) cr |= WQ_CASTLE;
        if (c == 'k' && board[E8] == B_KING && board[H8] == B_ROOK) cr |= BK_CASTLE;
        if (c == 'q' && board[E8] == B_KING && board[A8] == B_ROOK) cr |= BQ_CASTLE;
    }
    st->castling = cr;
    st->ep = NO_SQ;
    if (ep.size() == 2 && ep[0] >= 'a' && ep[0] <= 'h' && (ep[1] == '3' || ep[1] == '6')) {
        int eps = make_sq(ep[0] - 'a', ep[1] - '1');
        int capsq = eps - pawn_push(stm);
        bool rankOk = relative_rank(stm, eps) == 5;
        if (rankOk && board[eps] == NO_PIECE && board[capsq] == make_piece(~stm, PAWN) &&
            board[eps + pawn_push(stm)] == NO_PIECE && ep_capture_possible(eps))
            st->ep = eps;
    }
    st->rule50 = half < 0 ? 0 : half;
    st->pliesFromNull = 0;
    st->captured = NO_PIECE;
    st->move = MOVE_NONE;
    st->nonPawn[WHITE] = st->nonPawn[BLACK] = 0;
    for (int s = 0; s < 64; s++)
        if (board[s] != NO_PIECE) st->nonPawn[color_of(board[s])] += NonPawnValue[type_of(board[s])];
    gamePly = 0;
    fullmoveBase = full < 1 ? 1 : full;
    st->key = compute_key();
    st->pawnKey = compute_pawn_key();
    update_check_info();
    return true;
}

std::string Position::fen() const {
    std::string s;
    for (int r = 7; r >= 0; r--) {
        int empty = 0;
        for (int f = 0; f < 8; f++) {
            Piece p = board[make_sq(f, r)];
            if (p == NO_PIECE) { empty++; continue; }
            if (empty) { s += char('0' + empty); empty = 0; }
            s += "PNBRQKpnbrqk"[p];
        }
        if (empty) s += char('0' + empty);
        if (r) s += '/';
    }
    s += stm == WHITE ? " w " : " b ";
    std::string c;
    if (st->castling & WK_CASTLE) c += 'K';
    if (st->castling & WQ_CASTLE) c += 'Q';
    if (st->castling & BK_CASTLE) c += 'k';
    if (st->castling & BQ_CASTLE) c += 'q';
    s += c.empty() ? "-" : c;
    s += ' ';
    s += st->ep == NO_SQ ? "-" : sq_to_str(st->ep);
    bool startedBlack = (stm == BLACK) == ((gamePly & 1) == 0);
    int fullmove = fullmoveBase + (gamePly + (startedBlack ? 1 : 0)) / 2;
    s += " " + std::to_string(st->rule50) + " " + std::to_string(fullmove);
    return s;
}

void Position::make_move(Move m) {
    StateInfo* prev = st;
    StateInfo* ns = st + 1;
    ns->castling = prev->castling;
    ns->rule50 = prev->rule50 + 1;
    ns->pliesFromNull = prev->pliesFromNull + 1;
    ns->nonPawn[0] = prev->nonPawn[0];
    ns->nonPawn[1] = prev->nonPawn[1];
    ns->move = m;
    ns->ep = NO_SQ;
    Key k = prev->key ^ Zobrist::side;
    Key pk = prev->pawnKey;
    if (prev->ep != NO_SQ) k ^= Zobrist::epFile[file_of(prev->ep)];
    st = ns;

    Color us = stm, them = ~us;
    int from = from_sq(m), to = to_sq(m), flag = move_flag(m);
    Piece pc = board[from];
    PieceType pt = type_of(pc);
    Piece captured = NO_PIECE;

    if (flag == F_KCASTLE || flag == F_QCASTLE) {
        int rfrom = flag == F_KCASTLE ? relative_sq(us, H1) : relative_sq(us, A1);
        int rto = flag == F_KCASTLE ? relative_sq(us, F1) : relative_sq(us, D1);
        Piece rook = make_piece(us, ROOK);
        move_piece(from, to);
        move_piece(rfrom, rto);
        k ^= Zobrist::psq[pc][from] ^ Zobrist::psq[pc][to] ^ Zobrist::psq[rook][rfrom] ^ Zobrist::psq[rook][rto];
    } else {
        if (flag == F_EP) {
            int capsq = to - pawn_push(us);
            captured = board[capsq];
            remove_piece(capsq);
            k ^= Zobrist::psq[captured][capsq];
            pk ^= Zobrist::psq[captured][capsq];
        } else if (is_capture(m)) {
            captured = board[to];
            remove_piece(to);
            k ^= Zobrist::psq[captured][to];
            if (type_of(captured) == PAWN) pk ^= Zobrist::psq[captured][to];
            else ns->nonPawn[them] -= NonPawnValue[type_of(captured)];
        }
        move_piece(from, to);
        k ^= Zobrist::psq[pc][from] ^ Zobrist::psq[pc][to];
        if (pt == PAWN) {
            pk ^= Zobrist::psq[pc][from] ^ Zobrist::psq[pc][to];
            ns->rule50 = 0;
            if (is_promo(m)) {
                Piece promo = make_piece(us, promo_type(m));
                remove_piece(to);
                put_piece(promo, to);
                k ^= Zobrist::psq[pc][to] ^ Zobrist::psq[promo][to];
                pk ^= Zobrist::psq[pc][to];
                ns->nonPawn[us] += NonPawnValue[promo_type(m)];
            }
        }
        if (captured != NO_PIECE) ns->rule50 = 0;
    }
    ns->captured = captured;
    int lost = CastleMask[from] | CastleMask[to];
    if (ns->castling & lost) {
        k ^= Zobrist::castling[ns->castling];
        ns->castling &= ~lost;
        k ^= Zobrist::castling[ns->castling];
    }
    stm = them;
    gamePly++;
    if (flag == F_DOUBLE) {
        int eps = from + pawn_push(us);
        if (ep_capture_possible(eps)) {
            ns->ep = eps;
            k ^= Zobrist::epFile[file_of(eps)];
        }
    }
    ns->key = k;
    ns->pawnKey = pk;
    update_check_info();
}

void Position::unmake_move(Move m) {
    stm = ~stm;
    gamePly--;
    Color us = stm;
    int from = from_sq(m), to = to_sq(m), flag = move_flag(m);
    if (flag == F_KCASTLE || flag == F_QCASTLE) {
        int rfrom = flag == F_KCASTLE ? relative_sq(us, H1) : relative_sq(us, A1);
        int rto = flag == F_KCASTLE ? relative_sq(us, F1) : relative_sq(us, D1);
        move_piece(to, from);
        move_piece(rto, rfrom);
    } else {
        if (is_promo(m)) {
            remove_piece(to);
            put_piece(make_piece(us, PAWN), to);
        }
        move_piece(to, from);
        if (st->captured != NO_PIECE) {
            int capsq = flag == F_EP ? to - pawn_push(us) : to;
            put_piece(st->captured, capsq);
        }
    }
    st--;
}

void Position::make_null() {
    StateInfo* prev = st;
    StateInfo* ns = st + 1;
    std::memcpy(ns, prev, sizeof(StateInfo));
    Key k = prev->key ^ Zobrist::side;
    if (prev->ep != NO_SQ) k ^= Zobrist::epFile[file_of(prev->ep)];
    ns->ep = NO_SQ;
    ns->key = k;
    ns->rule50 = prev->rule50 + 1;
    ns->pliesFromNull = 0;
    ns->captured = NO_PIECE;
    ns->move = MOVE_NULL;
    st = ns;
    stm = ~stm;
    gamePly++;
    st->checkers = 0;
    st->pinned = compute_pinned(stm);
    compute_check_squares();
}

void Position::unmake_null() {
    stm = ~stm;
    gamePly--;
    st--;
}

bool Position::is_repetition(int ply) const {
    int end = st->rule50 < st->pliesFromNull ? st->rule50 : st->pliesFromNull;
    if (end < 4) return false;
    int reps = 0;
    const StateInfo* s = st - 2;
    for (int i = 4; i <= end; i += 2) {
        s -= 2;
        if (s->key == st->key) {
            if (i <= ply) return true;  // cycle inside the search tree
            if (++reps >= 2) return true;  // third occurrence including game history
        }
    }
    return false;
}

bool Position::insufficient_material() const {
    if (byType[PAWN] | byType[ROOK] | byType[QUEEN]) return false;
    Bitboard minors = byType[KNIGHT] | byType[BISHOP];
    if (popcount(minors) <= 1) return true;
    if (byType[KNIGHT]) return false;
    constexpr Bitboard DARK = 0xAA55AA55AA55AA55ULL;
    Bitboard b = byType[BISHOP];
    return (b & DARK) == b || (b & ~DARK) == b;
}

bool Position::is_pseudo_legal(Move m) const {
    if (m == MOVE_NONE || m == MOVE_NULL) return false;
    Color us = stm, them = ~us;
    int from = from_sq(m), to = to_sq(m), flag = move_flag(m);
    Piece pc = board[from];
    if (pc == NO_PIECE || color_of(pc) != us) return false;
    PieceType pt = type_of(pc);
    Piece target = board[to];
    if (target != NO_PIECE && (color_of(target) == us || type_of(target) == KING)) return false;
    Bitboard occ = pieces();

    if (flag == F_KCASTLE || flag == F_QCASTLE) {
        if (pt != KING || from != relative_sq(us, E1) || st->checkers) return false;
        if (flag == F_KCASTLE) {
            int right = us == WHITE ? WK_CASTLE : BK_CASTLE;
            if (!(st->castling & right) || to != relative_sq(us, G1)) return false;
            if (occ & (sq_bb(relative_sq(us, F1)) | sq_bb(relative_sq(us, G1)))) return false;
            if (attacked_by(them, relative_sq(us, F1)) || attacked_by(them, relative_sq(us, G1))) return false;
        } else {
            int right = us == WHITE ? WQ_CASTLE : BQ_CASTLE;
            if (!(st->castling & right) || to != relative_sq(us, C1)) return false;
            if (occ & (sq_bb(relative_sq(us, B1)) | sq_bb(relative_sq(us, C1)) | sq_bb(relative_sq(us, D1))))
                return false;
            if (attacked_by(them, relative_sq(us, D1)) || attacked_by(them, relative_sq(us, C1))) return false;
        }
        return true;
    }
    if (pt == PAWN) {
        int push = pawn_push(us);
        bool lastRank = relative_rank(us, to) == 7;
        if (flag == F_EP) return to == st->ep && (PawnAttacks[us][from] & sq_bb(to));
        if (is_promo(m) != lastRank) return false;
        if (is_capture(m)) return target != NO_PIECE && (PawnAttacks[us][from] & sq_bb(to));
        if (target != NO_PIECE) return false;
        if (flag == F_DOUBLE)
            return relative_rank(us, from) == 1 && to == from + 2 * push && board[from + push] == NO_PIECE;
        return to == from + push;
    }
    if (flag == F_EP || flag == F_DOUBLE || is_promo(m)) return false;
    if (is_capture(m) != (target != NO_PIECE)) return false;
    return attacks_of(pt, from, occ) & sq_bb(to);
}

bool Position::is_legal(Move m) const {
    Color us = stm, them = ~us;
    int from = from_sq(m), to = to_sq(m);
    int ksq = king_sq(us);
    if (is_ep(m)) {
        int capsq = to - pawn_push(us);
        Bitboard occ = (pieces() ^ sq_bb(from) ^ sq_bb(capsq)) | sq_bb(to);
        return !((rook_attacks(ksq, occ) & (pieces(them, ROOK) | pieces(them, QUEEN))) ||
                 (bishop_attacks(ksq, occ) & (pieces(them, BISHOP) | pieces(them, QUEEN))) ||
                 (KnightAttacks[ksq] & pieces(them, KNIGHT)) ||
                 (PawnAttacks[us][ksq] & pieces(them, PAWN) & ~sq_bb(capsq)));
    }
    if (from == ksq) {
        if (is_castle(m)) return true;  // fully validated at generation / pseudo-legal test
        return !attacked_by(them, to, pieces() ^ sq_bb(from));
    }
    if (st->checkers) {
        if (more_than_one(st->checkers)) return false;
        int csq = lsb(st->checkers);
        if (!((BetweenBB[ksq][csq] | st->checkers) & sq_bb(to))) return false;
    }
    if (st->pinned & sq_bb(from)) return LineBB[ksq][from] & sq_bb(to);
    return true;
}

bool Position::gives_check(Move m) const {
    int flag = move_flag(m);
    if (flag <= F_DOUBLE || flag == F_CAPTURE) {
        int from = from_sq(m), to = to_sq(m);
        if (st->checkSq[type_of(board[from])] & sq_bb(to)) return true;
        if ((st->dcBlockers & sq_bb(from)) && !(LineBB[from][king_sq(~stm)] & sq_bb(to))) return true;
        return false;
    }
    return gives_check_slow(m);
}

bool Position::gives_check_slow(Move m) const {
    Color us = stm, them = ~us;
    int ksq = king_sq(them);
    int from = from_sq(m), to = to_sq(m), flag = move_flag(m);
    Bitboard occ = pieces() ^ sq_bb(from);
    if (flag == F_KCASTLE || flag == F_QCASTLE) {
        int rfrom = flag == F_KCASTLE ? relative_sq(us, H1) : relative_sq(us, A1);
        int rto = flag == F_KCASTLE ? relative_sq(us, F1) : relative_sq(us, D1);
        occ = (occ ^ sq_bb(rfrom)) | sq_bb(rto) | sq_bb(to);
        return rook_attacks(rto, occ) & sq_bb(ksq);
    }
    occ |= sq_bb(to);
    if (flag == F_EP) occ ^= sq_bb(to - pawn_push(us));
    PieceType pt = is_promo(m) ? promo_type(m) : type_of(board[from]);
    // direct check
    if (pt == PAWN) {
        if (PawnAttacks[us][to] & sq_bb(ksq)) return true;
    } else if (attacks_of(pt, to, occ) & sq_bb(ksq)) {
        return true;
    }
    // discovered check by our sliders (excluding the moved piece)
    Bitboard rq = (pieces(us, ROOK) | pieces(us, QUEEN)) & ~sq_bb(from);
    Bitboard bq = (pieces(us, BISHOP) | pieces(us, QUEEN)) & ~sq_bb(from);
    if (rook_attacks(ksq, occ) & rq) return true;
    if (bishop_attacks(ksq, occ) & bq) return true;
    return false;
}

bool Position::see_ge(Move m, int threshold) const {
    if (is_castle(m)) return 0 >= threshold;
    int from = from_sq(m), to = to_sq(m);
    PieceType captured = is_ep(m) ? PAWN : (board[to] == NO_PIECE ? NO_PT : type_of(board[to]));
    int swap = PieceValueSEE[captured] - threshold;
    PieceType mover = type_of(board[from]);
    if (is_promo(m)) {
        swap += PieceValueSEE[promo_type(m)] - PieceValueSEE[PAWN];
        mover = promo_type(m);
    }
    if (swap < 0) return false;
    swap = PieceValueSEE[mover] - swap;
    if (swap <= 0) return true;

    Bitboard occ = pieces() ^ sq_bb(from) ^ sq_bb(to);
    if (is_ep(m)) occ ^= sq_bb(to - pawn_push(stm));
    Bitboard attackers = attackers_to(to, occ) & occ;
    Color side = stm;
    int res = 1;
    Bitboard bq = byType[BISHOP] | byType[QUEEN];
    Bitboard rq = byType[ROOK] | byType[QUEEN];
    for (;;) {
        side = ~side;
        attackers &= occ;
        Bitboard mine = attackers & byColor[side];
        if (!mine) break;
        res ^= 1;
        Bitboard b;
        if ((b = mine & byType[PAWN])) {
            if ((swap = PieceValueSEE[PAWN] - swap) < res) break;
            occ ^= sq_bb(lsb(b));
            attackers |= bishop_attacks(to, occ) & bq;
        } else if ((b = mine & byType[KNIGHT])) {
            if ((swap = PieceValueSEE[KNIGHT] - swap) < res) break;
            occ ^= sq_bb(lsb(b));
        } else if ((b = mine & byType[BISHOP])) {
            if ((swap = PieceValueSEE[BISHOP] - swap) < res) break;
            occ ^= sq_bb(lsb(b));
            attackers |= bishop_attacks(to, occ) & bq;
        } else if ((b = mine & byType[ROOK])) {
            if ((swap = PieceValueSEE[ROOK] - swap) < res) break;
            occ ^= sq_bb(lsb(b));
            attackers |= rook_attacks(to, occ) & rq;
        } else if ((b = mine & byType[QUEEN])) {
            if ((swap = PieceValueSEE[QUEEN] - swap) < res) break;
            occ ^= sq_bb(lsb(b));
            attackers |= (bishop_attacks(to, occ) & bq) | (rook_attacks(to, occ) & rq);
        } else {  // king
            return (attackers & ~byColor[side]) ? res ^ 1 : res;
        }
    }
    return bool(res);
}

Move Position::parse_uci(const std::string& s) const {
    MoveList list;
    generate_legal(*this, list);
    for (int i = 0; i < list.size; i++)
        if (move_to_uci(list.moves[i].move) == s) return list.moves[i].move;
    return MOVE_NONE;
}

void Position::compact_history() {
    int idx = int(st - states);
    if (idx < MAX_STATES / 2) return;
    int keep = st->rule50 + 1;
    if (keep > idx + 1) keep = idx + 1;
    if (keep > 200) keep = 200;  // rule50 >= 100 ends the game anyway
    std::memmove(states, st - keep + 1, sizeof(StateInfo) * keep);
    st = states + keep - 1;
    if (st->pliesFromNull > keep - 1) st->pliesFromNull = keep - 1;
    // earlier states keep consistent pliesFromNull bounds relative to new base
    for (int i = 0; i < keep; i++)
        if (states[i].pliesFromNull > i) states[i].pliesFromNull = i;
}

bool Position::verify() const {
    Bitboard t[6] = {}, c[2] = {};
    for (int s = 0; s < 64; s++) {
        Piece p = board[s];
        if (p == NO_PIECE) continue;
        t[type_of(p)] |= sq_bb(s);
        c[color_of(p)] |= sq_bb(s);
    }
    for (int i = 0; i < 6; i++) if (t[i] != byType[i]) return false;
    for (int i = 0; i < 2; i++) if (c[i] != byColor[i]) return false;
    if (byColor[0] & byColor[1]) return false;
    if (popcount(pieces(WHITE, KING)) != 1 || popcount(pieces(BLACK, KING)) != 1) return false;
    if (compute_key() != st->key) return false;
    if (compute_pawn_key() != st->pawnKey) return false;
    int np[2] = {0, 0};
    for (int s = 0; s < 64; s++)
        if (board[s] != NO_PIECE) np[color_of(board[s])] += NonPawnValue[type_of(board[s])];
    if (np[0] != st->nonPawn[0] || np[1] != st->nonPawn[1]) return false;
    if ((attackers_to(king_sq(stm), pieces()) & byColor[~stm]) != st->checkers) return false;
    if (compute_pinned(stm) != st->pinned) return false;
    if (compute_dc_blockers() != st->dcBlockers) return false;
    if (attacked_by(stm, king_sq(~stm))) return false;
    return true;
}
