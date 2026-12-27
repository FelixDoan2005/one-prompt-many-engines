// Board state. A Position is a small value type: making a move copies the
// parent and updates the copy, so undoing a move is dropping the copy.
#pragma once

#include "bitboard.h"
#include "params.h"

namespace LARK_NS {

enum : int { WK = 1, WQ = 2, BK = 4, BQ = 8 };

struct ZobristKeys {
    u64 psq[13][64];
    u64 castle[16];
    u64 ep[8];
    u64 side;
    u64 clock[32];

    constexpr ZobristKeys() : psq{}, castle{}, ep{}, side(0), clock{} {
        u64 s = 0x4C61726B73707572ULL;
        for (int p = 0; p < 12; ++p)
            for (u64& k : psq[p]) k = splitmix64(s);
        u64 right[4]{};
        for (u64& k : right) k = splitmix64(s);
        for (int i = 0; i < 16; ++i)
            for (int b = 0; b < 4; ++b)
                if (i >> b & 1) castle[i] ^= right[b];
        for (u64& k : ep) k = splitmix64(s);
        side = splitmix64(s);
        for (u64& k : clock) k = splitmix64(s);
    }
};
inline constexpr ZobristKeys ZOBRIST;

struct CastleMasks {
    u8 keep[64];
    constexpr CastleMasks() : keep{} {
        for (u8& k : keep) k = 15;
        keep[0] = 15 & ~WQ;
        keep[4] = 15 & ~(WK | WQ);
        keep[7] = 15 & ~WK;
        keep[56] = 15 & ~BQ;
        keep[60] = 15 & ~(BK | BQ);
        keep[63] = 15 & ~BK;
    }
};
inline constexpr CastleMasks CASTLE;

// Piece changes made by one move, consumed by the incremental evaluator.
struct Dirty {
    struct Item {
        u8 pc, sq;
    };
    Item add[2], sub[2];
    u8 adds = 0, subs = 0;
};

// Piece values for exchanges, in centipawns.
#if defined(LARK_TUNE)
inline int SEE_VALUE[7] = {100, param::see_knight, param::see_bishop, param::see_rook, param::see_queen, 0, 0};
#else
inline constexpr int SEE_VALUE[7] = {100, param::see_knight, param::see_bishop, param::see_rook, param::see_queen, 0, 0};
#endif

struct alignas(32) Position {
    u64 by_type[6]{};
    u64 by_color[2]{};
    u8 board[64]{};
    u64 key = 0;            // full identity used for repetitions
    u64 pawn_key = 0;       // pawns
    u64 minor_key = 0;      // knights, bishops and kings
    u64 non_pawn_key[2]{};  // everything but pawns, per colour
    u64 checkers = 0;       // pieces giving check to the side to move
    u64 pinned = 0;         // own pieces pinned to the side to move's king
    mutable u64 threat_map = 0;
    u16 rule50 = 0;
    u16 null_plies = 0;  // plies since the last null move or the root set-up
    u16 full_move = 1;
    u8 stm = WHITE;
    u8 castling = 0;
    u8 ep = NO_SQ;  // set only when an en passant capture is legal
    mutable bool threats_known = false;

    u64 occ() const { return by_color[0] | by_color[1]; }
    u64 pieces(int color, int type) const { return by_color[color] & by_type[type]; }
    u64 diagonal() const { return by_type[BISHOP] | by_type[QUEEN]; }
    u64 straight() const { return by_type[ROOK] | by_type[QUEEN]; }
    int king(int color) const { return lsb(pieces(color, KING)); }
    bool in_check() const { return checkers; }
    int piece_count() const { return popcount(occ()); }
    bool has_non_pawns(int color) const {
        return by_color[color] & ~(by_type[PAWN] | by_type[KING]);
    }

    // ---- piece placement -------------------------------------------------

    LARK_INLINE void toggle_keys(int pc, int sq) {
        const u64 k = ZOBRIST.psq[pc][sq];
        const int t = type_of(pc);
        key ^= k;
        if (t == PAWN) {
            pawn_key ^= k;
        } else {
            non_pawn_key[color_of(pc)] ^= k;
            if (t == KNIGHT || t == BISHOP || t == KING) minor_key ^= k;
        }
    }
    LARK_INLINE void put(int pc, int sq) {
        by_type[type_of(pc)] |= bit(sq);
        by_color[color_of(pc)] |= bit(sq);
        board[sq] = u8(pc);
        toggle_keys(pc, sq);
    }
    LARK_INLINE void remove(int pc, int sq) {
        by_type[type_of(pc)] ^= bit(sq);
        by_color[color_of(pc)] ^= bit(sq);
        board[sq] = NO_PIECE;
        toggle_keys(pc, sq);
    }

    // ---- attack information ------------------------------------------------

    u64 attackers_to(int sq, u64 occupied) const {
        return (ATT.pawn[BLACK][sq] & pieces(WHITE, PAWN)) | (ATT.pawn[WHITE][sq] & pieces(BLACK, PAWN)) |
               (ATT.knight[sq] & by_type[KNIGHT]) | (ATT.king[sq] & by_type[KING]) |
               (rook_attacks(sq, occupied) & straight()) | (bishop_attacks(sq, occupied) & diagonal());
    }

    // Squares the opponent attacks, looking through our own king. Many nodes end
    // before anyone asks, so this is worked out on first use.
    LARK_INLINE u64 threats() const {
        if (!threats_known) find_threats();
        return threat_map;
    }
    void set_threats(u64 map) const {
        threat_map = map;
        threats_known = true;
    }
    void find_threats() const {
        const int them = stm ^ 1;
        const u64 opp = by_color[them];
        const u64 through_king = occ() ^ bit(king(stm));
        u64 t = pawn_attacks_bb(them, pieces(them, PAWN)) | ATT.king[king(them)];
        for (u64 b = pieces(them, KNIGHT); b;) t |= ATT.knight[pop_lsb(b)];
        for (u64 b = opp & diagonal(); b;) t |= bishop_attacks(pop_lsb(b), through_king);
        for (u64 b = opp & straight(); b;) t |= rook_attacks(pop_lsb(b), through_king);
        threat_map = t;
        threats_known = true;
    }

    // Checks and pins against the side to move.
    void refresh_king_info() {
        threats_known = false;
        const int us = stm, them = us ^ 1;
        const int ksq = king(us);
        const u64 opp = by_color[them];
        const u64 occupied = occ();
        checkers = (ATT.pawn[us][ksq] & opp & by_type[PAWN]) | (ATT.knight[ksq] & opp & by_type[KNIGHT]);
        pinned = 0;
        u64 snipers = (rook_attacks(ksq, opp) & opp & straight()) | (bishop_attacks(ksq, opp) & opp & diagonal());
        while (snipers) {
            const int s = pop_lsb(snipers);
            const u64 blockers = ATT.between[ksq][s] & occupied;
            if (!blockers)
                checkers |= bit(s);
            else if (!several(blockers))
                pinned |= blockers;
        }
    }

    // Would capturing en passant from `from` onto `target` leave our king safe?
    bool ep_capture_legal(int from, int target) const {
        const int us = stm;
        const int victim = target ^ 8;
        const u64 after = (occ() ^ bit(from) ^ bit(victim)) | bit(target);
        const u64 opp = by_color[us ^ 1] & ~bit(victim);
        const int ksq = king(us);
        return !((rook_attacks(ksq, after) & opp & straight()) | (bishop_attacks(ksq, after) & opp & diagonal()) |
                 (ATT.knight[ksq] & opp & by_type[KNIGHT]) | (ATT.pawn[us][ksq] & opp & by_type[PAWN]));
    }

    // Records an en passant square only if some legal capture exists.
    void set_ep_if_legal(int target) {
        for (u64 b = ATT.pawn[stm ^ 1][target] & pieces(stm, PAWN); b;) {
            if (ep_capture_legal(pop_lsb(b), target)) {
                ep = u8(target);
                key ^= ZOBRIST.ep[file_of(target)];
                return;
            }
        }
    }

    // ---- making moves ------------------------------------------------------

    // Key after an ordinary move; only used to prefetch the hash entry.
    LARK_INLINE u64 key_after(Move m) const {
        const int pc = board[m.from()];
        const int victim = board[m.to()];
        u64 k = key ^ ZOBRIST.side ^ ZOBRIST.psq[pc][m.from()] ^ ZOBRIST.psq[pc][m.to()] ^ ZOBRIST.psq[victim][m.to()];
        if (ep != NO_SQ) k ^= ZOBRIST.ep[file_of(ep)];
        return k;
    }

    void make(Move m, Dirty& d) {
        const int us = stm, them = us ^ 1;
        const int from = m.from(), to = m.to(), flag = m.flag();
        const int pc = board[from];

        key ^= ZOBRIST.side ^ ZOBRIST.castle[castling];
        if (ep != NO_SQ) {
            key ^= ZOBRIST.ep[file_of(ep)];
            ep = NO_SQ;
        }
        ++rule50;
        ++null_plies;
        full_move += u16(us);

        d.subs = 0;
        d.sub[d.subs++] = {u8(pc), u8(from)};
        if (m.is_capture()) {
            const int victim_sq = flag == EN_PASSANT ? to ^ 8 : to;
            const int victim = board[victim_sq];
            remove(victim, victim_sq);
            d.sub[d.subs++] = {u8(victim), u8(victim_sq)};
            rule50 = 0;
        }
        const int placed = m.is_promo() ? make_piece(us, m.promo()) : pc;
        remove(pc, from);
        put(placed, to);
        d.adds = 0;
        d.add[d.adds++] = {u8(placed), u8(to)};

        if (m.is_castle()) {
            const int rook = make_piece(us, ROOK);
            const int rfrom = flag == CASTLE_K ? to + 1 : to - 2;
            const int rto = flag == CASTLE_K ? to - 1 : to + 1;
            remove(rook, rfrom);
            put(rook, rto);
            d.sub[d.subs++] = {u8(rook), u8(rfrom)};
            d.add[d.adds++] = {u8(rook), u8(rto)};
        }
        if (type_of(pc) == PAWN) rule50 = 0;

        castling &= CASTLE.keep[from] & CASTLE.keep[to];
        key ^= ZOBRIST.castle[castling];
        stm = u8(them);
        if (flag == DOUBLE_PUSH) set_ep_if_legal(to ^ 8);
        refresh_king_info();
    }

    void make(Move m) {
        Dirty d;
        make(m, d);
    }

    void make_null() {
        key ^= ZOBRIST.side;
        if (ep != NO_SQ) {
            key ^= ZOBRIST.ep[file_of(ep)];
            ep = NO_SQ;
        }
        ++rule50;
        null_plies = 0;
        stm ^= 1;
        refresh_king_info();
    }

    // ---- move queries --------------------------------------------------------

    int captured_type(Move m) const { return m.flag() == EN_PASSANT ? PAWN : type_of(board[m.to()]); }

    bool castle_legal(int flag) const {
        const int base = stm == WHITE ? 0 : 56;
        const int right = (flag == CASTLE_K ? WK : WQ) << (stm == WHITE ? 0 : 2);
        if (!(castling & right) || checkers) return false;
        const u64 empty = (flag == CASTLE_K ? 0x60ULL : 0x0EULL) << base;
        const u64 path = (flag == CASTLE_K ? 0x60ULL : 0x0CULL) << base;
        return !(occ() & empty) && !(threats() & path);
    }

    // Full legality test for an arbitrary 16-bit move, such as one read from
    // the hash table. Agrees with membership in the generated list.
    bool is_legal(Move m) const {
        const int us = stm, from = m.from(), to = m.to(), flag = m.flag();
        const int pc = board[from];
        if (!m || pc == NO_PIECE || color_of(pc) != us || flag == 6 || flag == 7) return false;
        const int type = type_of(pc), victim = board[to];
        if (m.is_capture() && flag != EN_PASSANT) {
            if (victim == NO_PIECE || color_of(victim) == us || type_of(victim) == KING) return false;
        } else if (victim != NO_PIECE) {
            return false;
        }
        if (type == KING) {
            if (m.is_castle()) {
                const int home = us == WHITE ? 4 : 60;
                return from == home && to == (flag == CASTLE_K ? home + 2 : home - 2) && castle_legal(flag);
            }
            return (flag == QUIET || flag == CAPTURE) && (ATT.king[from] & bit(to)) && !(threats() & bit(to));
        }
        if (several(checkers)) return false;
        const int ksq = king(us);
        if (type == PAWN) {
            const int up = us == WHITE ? 8 : -8;
            if (flag == EN_PASSANT)
                return to == ep && (ATT.pawn[us][from] & bit(to)) && ep_capture_legal(from, to);
            if (m.is_castle() || m.is_promo() != (rel_rank(us, to) == 7)) return false;
            if (m.is_capture()) {
                if (!(ATT.pawn[us][from] & bit(to))) return false;
            } else if (flag == DOUBLE_PUSH) {
                if (rel_rank(us, from) != 1 || to != from + 2 * up || board[from + up] != NO_PIECE) return false;
            } else if (to != from + up) {
                return false;
            }
        } else {
            if (flag != QUIET && flag != CAPTURE) return false;
            if (!(piece_attacks(type, from, occ()) & bit(to))) return false;
        }
        if (checkers && !((ATT.between[ksq][lsb(checkers)] | checkers) & bit(to))) return false;
        return !(pinned & bit(from)) || (ATT.line[ksq][from] & bit(to));
    }

    // Squares from which each piece type would check the enemy king, and own
    // pieces whose departure uncovers a check.
    struct CheckInfo {
        u64 squares[7];
        u64 discover;
        int ksq;
    };
    // The open lines leaving the enemy king may be passed in if known.
    CheckInfo check_info(const u64* diagonal_lines = nullptr, const u64* straight_lines = nullptr) const {
        CheckInfo c;
        const int us = stm, them = us ^ 1;
        const u64 occupied = occ(), own = by_color[us], opp = by_color[them];
        const int k = c.ksq = king(them);
        c.squares[PAWN] = ATT.pawn[them][k];
        c.squares[KNIGHT] = ATT.knight[k];
        c.squares[BISHOP] = diagonal_lines ? *diagonal_lines : bishop_attacks(k, occupied);
        c.squares[ROOK] = straight_lines ? *straight_lines : rook_attacks(k, occupied);
        c.squares[QUEEN] = c.squares[BISHOP] | c.squares[ROOK];
        c.squares[KING] = c.squares[NO_TYPE] = 0;
        c.discover = 0;
        for (u64 b = own & ((rook_attacks(k, opp) & straight()) | (bishop_attacks(k, opp) & diagonal())); b;) {
            const u64 between = ATT.between[k][pop_lsb(b)] & occupied;
            if (between && !several(between)) c.discover |= between;
        }
        return c;
    }
    // Exact except for checks uncovered by removing an en passant victim.
    LARK_INLINE bool gives_check(const CheckInfo& c, Move m) const {
        const int from = m.from(), to = m.to();
        if (m.is_castle()) return c.squares[ROOK] & bit(m.flag() == CASTLE_K ? to - 1 : to + 1);
        const int type = m.is_promo() ? m.promo() : type_of(board[from]);
        if (c.squares[type] & bit(to)) return true;
        if ((c.discover & bit(from)) && !(ATT.line[c.ksq][from] & bit(to))) return true;
        // A promoted slider can check backwards through its vacated square.
        return m.is_promo() && type != KNIGHT && (piece_attacks(type, to, occ() ^ bit(from)) & bit(c.ksq));
    }

    // Static exchange evaluation: does the capture sequence on m.to() win at
    // least `threshold`? Includes x-rays, promotions, en passant and pins.
    bool see_ge(Move m, int threshold) const {
        if (m.is_castle()) return threshold <= 0;
        const int from = m.from(), to = m.to();
        const int type = type_of(board[from]);
        int next = m.is_promo() ? m.promo() : type;
        int balance = -threshold;
        if (m.is_capture()) balance += SEE_VALUE[captured_type(m)];
        if (m.is_promo()) balance += SEE_VALUE[next] - SEE_VALUE[PAWN];
        if (balance < 0) return false;
        balance -= SEE_VALUE[next];
        if (balance >= 0) return true;
        // No enemy piece sees the squares involved, not even behind the mover.
        if (!m.is_noisy() && threats_known && !(threat_map & (bit(from) | bit(to)))) return true;

        u64 occupied = occ() ^ bit(from);
        if (m.flag() == EN_PASSANT) occupied ^= bit(to ^ 8);
        occupied |= bit(to);
        const u64 diag = diagonal(), rook_like = straight();
        u64 attackers = attackers_to(to, occupied) & occupied;
        const int us = stm;
        int side = us ^ 1;
        while (true) {
            attackers &= occupied;
            u64 mine = attackers & by_color[side];
            // Own pinned pieces may not leave the pin line while the pin holds.
            if (side == us && pinned) {
                const u64 held = mine & pinned & ~ATT.line[king(us)][to];
                mine &= ~held;
            }
            if (!mine) break;
            int t = PAWN;
            while (!(mine & by_type[t])) ++t;
            side ^= 1;
            balance = -balance - 1 - SEE_VALUE[t];
            if (balance >= 0) {
                // The king may only take last.
                if (t == KING && (attackers & by_color[side])) side ^= 1;
                break;
            }
            occupied ^= bit(lsb(mine & by_type[t]));
            if (t == PAWN || t == BISHOP || t == QUEEN) attackers |= bishop_attacks(to, occupied) & diag;
            if (t == ROOK || t == QUEEN) attackers |= rook_attacks(to, occupied) & rook_like;
        }
        return side != us;
    }

    // Neither side can ever mate: bare kings, a lone minor, or only bishops of
    // one square colour.
    bool dead_material() const {
        if (by_type[PAWN] | by_type[ROOK] | by_type[QUEEN]) return false;
        const u64 minors = by_type[KNIGHT] | by_type[BISHOP];
        if (!several(minors)) return true;
        return !by_type[KNIGHT] && (!(by_type[BISHOP] & LIGHT_SQUARES) || !(by_type[BISHOP] & ~LIGHT_SQUARES));
    }

    // Hash table key: positions close to the fifty-move limit get their own
    // entries so their scores do not leak to younger clocks.
    u64 tt_key() const { return rule50 < 24 ? key : key ^ ZOBRIST.clock[std::min((rule50 - 16) >> 3, 31)]; }

    // ---- FEN -------------------------------------------------------------------

    bool set_fen(const std::string& fen);
    std::string fen() const;
    Position recomputed() const;
    bool consistent() const;
};

inline bool Position::set_fen(const std::string& fen) {
    std::vector<std::string> part;
    for (std::size_t i = 0; i < fen.size();) {
        while (i < fen.size() && std::isspace(u8(fen[i]))) ++i;
        std::size_t j = i;
        while (j < fen.size() && !std::isspace(u8(fen[j]))) ++j;
        if (j > i) part.push_back(fen.substr(i, j - i));
        i = j;
    }
    if (part.empty()) return false;
    Position p;
    std::fill(std::begin(p.board), std::end(p.board), u8(NO_PIECE));
    int f = 0, r = 7;
    for (char c : part[0]) {
        if (c == '/') {
            if (f != 8 || --r < 0) return false;
            f = 0;
        } else if (c >= '1' && c <= '8') {
            f += c - '0';
            if (f > 8) return false;
        } else {
            const char* names = "PpNnBbRrQqKk";
            const char* at = std::strchr(names, c);
            if (!at || !c || f > 7) return false;
            p.put(int(at - names), make_sq(f++, r));
        }
    }
    if (r != 0 || f != 8) return false;
    if (popcount(p.pieces(WHITE, KING)) != 1 || popcount(p.pieces(BLACK, KING)) != 1) return false;
    if (p.by_type[PAWN] & (RANK_1 | RANK_8)) return false;

    p.stm = part.size() > 1 && part[1] == "b" ? BLACK : WHITE;
    if (p.stm == BLACK) p.key ^= ZOBRIST.side;
    if (part.size() > 2)
        for (char c : part[2]) {
            const auto has = [&](int color, int type, int sq) { return p.board[sq] == make_piece(color, type); };
            if (c == 'K' && has(WHITE, KING, 4) && has(WHITE, ROOK, 7)) p.castling |= WK;
            if (c == 'Q' && has(WHITE, KING, 4) && has(WHITE, ROOK, 0)) p.castling |= WQ;
            if (c == 'k' && has(BLACK, KING, 60) && has(BLACK, ROOK, 63)) p.castling |= BK;
            if (c == 'q' && has(BLACK, KING, 60) && has(BLACK, ROOK, 56)) p.castling |= BQ;
        }
    p.key ^= ZOBRIST.castle[p.castling];
    const auto number = [&](std::size_t i, int low, int high, int fallback) {
        if (part.size() <= i) return fallback;
        const long v = std::strtol(part[i].c_str(), nullptr, 10);
        return int(std::clamp<long>(v, low, high));
    };
    p.rule50 = u16(number(4, 0, 1000, 0));
    p.full_move = u16(number(5, 1, 30000, 1));
    p.null_plies = 0;

    // The side that just moved must not be in check.
    if (p.attackers_to(p.king(p.stm ^ 1), p.occ()) & p.by_color[p.stm]) return false;

    if (part.size() > 3 && part[3].size() == 2) {
        const int ef = part[3][0] - 'a', er = part[3][1] - '1';
        if (ef >= 0 && ef < 8 && er == (p.stm == WHITE ? 5 : 2)) {
            const int target = make_sq(ef, er);
            if (p.board[target] == NO_PIECE && p.board[target ^ 8] == make_piece(p.stm ^ 1, PAWN))
                p.set_ep_if_legal(target);
        }
    }
    p.refresh_king_info();
    *this = p;
    return true;
}

inline std::string Position::fen() const {
    std::string s;
    for (int r = 7; r >= 0; --r) {
        int gap = 0;
        for (int f = 0; f < 8; ++f) {
            const int pc = board[make_sq(f, r)];
            if (pc == NO_PIECE) {
                ++gap;
                continue;
            }
            if (gap) s += char('0' + gap);
            gap = 0;
            s += "PpNnBbRrQqKk"[pc];
        }
        if (gap) s += char('0' + gap);
        if (r) s += '/';
    }
    s += stm == WHITE ? " w " : " b ";
    if (!castling) s += '-';
    if (castling & WK) s += 'K';
    if (castling & WQ) s += 'Q';
    if (castling & BK) s += 'k';
    if (castling & BQ) s += 'q';
    s += ' ';
    if (ep == NO_SQ) {
        s += '-';
    } else {
        s += char('a' + file_of(ep));
        s += char('1' + rank_of(ep));
    }
    return s + ' ' + std::to_string(rule50) + ' ' + std::to_string(full_move);
}

// Rebuilds everything derivable from the mailbox. Used by the tests.
inline Position Position::recomputed() const {
    Position p;
    std::fill(std::begin(p.board), std::end(p.board), u8(NO_PIECE));
    for (int s = 0; s < 64; ++s)
        if (board[s] != NO_PIECE) p.put(board[s], s);
    p.stm = stm;
    p.castling = castling;
    p.rule50 = rule50;
    p.null_plies = null_plies;
    p.full_move = full_move;
    if (stm == BLACK) p.key ^= ZOBRIST.side;
    p.key ^= ZOBRIST.castle[castling];
    if (ep != NO_SQ) p.set_ep_if_legal(ep);
    p.refresh_king_info();
    return p;
}

inline bool Position::consistent() const {
    const Position p = recomputed();
    return std::equal(std::begin(by_type), std::end(by_type), std::begin(p.by_type)) && by_color[0] == p.by_color[0] &&
           by_color[1] == p.by_color[1] && key == p.key && pawn_key == p.pawn_key && minor_key == p.minor_key &&
           non_pawn_key[0] == p.non_pawn_key[0] && non_pawn_key[1] == p.non_pawn_key[1] && checkers == p.checkers &&
           pinned == p.pinned && threats() == p.threats() && ep == p.ep && !(by_color[0] & by_color[1]) &&
           checkers == (attackers_to(king(stm), occ()) & by_color[stm ^ 1]);
}

// Every reversible move, hashed by the key change it causes. Lets the search
// see that a repetition is one move away.
struct CycleTable {
    static constexpr int SIZE = 8192;
    u64 keys[SIZE]{};
    u16 squares[SIZE]{};

    static int first(u64 k) { return int(k & (SIZE - 1)); }
    static int second(u64 k) { return int(k >> 16 & (SIZE - 1)); }

    void init() {
        for (int pc = 2; pc < 12; ++pc)
            for (int a = 0; a < 64; ++a)
                for (int b = a + 1; b < 64; ++b)
                    if (piece_attacks(type_of(pc), a, 0) & bit(b)) {
                        u64 k = ZOBRIST.psq[pc][a] ^ ZOBRIST.psq[pc][b] ^ ZOBRIST.side;
                        u16 s = u16(a | b << 6);
                        int at = first(k);
                        while (true) {
                            std::swap(keys[at], k);
                            std::swap(squares[at], s);
                            if (!k) break;
                            at = at == first(k) ? second(k) : first(k);
                        }
                    }
    }
    // Returns the squares of the move with this key change, or 0.
    int find(u64 k) const {
        if (keys[first(k)] == k) return squares[first(k)];
        if (keys[second(k)] == k) return squares[second(k)];
        return 0;
    }
};
inline CycleTable CYCLES;

// Fills the lookup tables. A program holding several copies of the engine calls
// this for the chosen copy only, because the others may use instructions the
// processor lacks.
inline void init_tables() {
    ATT.init();
    CYCLES.init();
}
#if !defined(LARK_COPY)
inline const bool TABLES_READY = (init_tables(), true);
#endif

inline const char* const START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

}  // namespace LARK_NS
