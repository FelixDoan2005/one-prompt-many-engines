// Tidewater - hand-crafted tapered evaluation (original parameters, set by hand)
#include "eval.h"
#include "nnue.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>

bool UseNNUE = false;

namespace {

const int PieceValue[6] = {S(100, 125), S(390, 380), S(410, 400), S(560, 640), S(1200, 1230), 0};
const int PhaseInc[6] = {0, 1, 1, 2, 4, 0};

int PST[12][64];  // includes material, white = +, black = - (stored with sign)

// Mobility: per-square weight and centring offset
const int MobW[6] = {0, S(5, 5), S(6, 6), S(3, 7), S(2, 4), 0};
const int MobOff[6] = {0, 4, 6, 6, 12, 0};

const int PassedBonus[8] = {S(0, 0), S(2, 8), S(5, 12), S(10, 22), S(28, 45), S(50, 80), S(80, 125), S(0, 0)};
const int PassedFree[8] = {S(0, 0), S(0, 0), S(0, 2), S(0, 5), S(5, 15), S(10, 30), S(15, 50), S(0, 0)};
const int Isolated = S(-10, -12);
const int Doubled = S(-10, -22);
const int Backward = S(-7, -8);
const int ConnectedBonus[8] = {S(0, 0), S(2, 0), S(5, 3), S(8, 5), S(14, 12), S(25, 25), S(40, 45), S(0, 0)};
const int BishopPair = S(30, 55);
const int RookOpen = S(30, 12);
const int RookSemi = S(14, 8);
const int KnightOutpost = S(25, 15);
const int BishopOutpost = S(15, 8);
const int ThreatByPawn = S(55, 35);
const int ThreatByMinor[6] = {S(0, 0), S(20, 25), S(20, 25), S(45, 35), S(45, 40), S(0, 0)};
const int ThreatByRook[6] = {S(0, 0), S(10, 18), S(10, 18), S(0, 0), S(45, 30), S(0, 0)};
const int Hanging = S(25, 15);
const int Tempo = S(18, 6);
const int KingAttackWeight[6] = {0, 18, 16, 28, 45, 0};
const int SafeCheck[6] = {0, 60, 40, 70, 60, 0};
const int ShieldBonus[4] = {-30, -10, 5, 15};  // index: count of shield pawns capped at 3 (mg)

int cdist(int s) {  // 1..7, distance-like measure from the centre
    int f = file_of(s), r = rank_of(s);
    return (std::abs(2 * f - 7) + std::abs(2 * r - 7)) / 2;
}

void init_pst() {
    for (int s = 0; s < 64; s++) {
        int f = file_of(s), r = rank_of(s);  // white-relative
        int c = cdist(s);
        int pst[6][2];
        // Pawns
        static const int pr_mg[8] = {0, 0, 2, 6, 14, 28, 50, 0};
        static const int pr_eg[8] = {0, 0, 2, 6, 14, 30, 50, 0};
        int centre = (f == 3 || f == 4) ? (r == 3 || r == 4 ? 14 : r == 2 ? 6 : 0) : (f == 2 || f == 5) ? (r == 3 || r == 4 ? 6 : 2) : 0;
        int edge = (f == 0 || f == 7) ? -4 : 0;
        pst[PAWN][0] = pr_mg[r] + centre + edge - ((f == 3 || f == 4) && r == 1 ? 6 : 0);
        pst[PAWN][1] = pr_eg[r];
        // Knights
        pst[KNIGHT][0] = 22 - 7 * c + (r >= 4 && r <= 5 ? 8 : 0) - (r == 0 ? 6 : 0);
        pst[KNIGHT][1] = 16 - 6 * c;
        // Bishops
        bool longDiag = (f == r) || (f + r == 7);
        pst[BISHOP][0] = 10 - 3 * c + (longDiag ? 6 : 0) - (r == 0 ? 6 : 0);
        pst[BISHOP][1] = 8 - 3 * c;
        // Rooks
        pst[ROOK][0] = (r == 6 ? 18 : 0) + (f == 3 || f == 4 ? 5 : 0) + (f == 0 || f == 7 ? -3 : 0);
        pst[ROOK][1] = (r == 6 ? 14 : 0) + (r == 0 ? -2 : 0);
        // Queens
        pst[QUEEN][0] = 4 - 2 * c + (r == 0 ? 0 : 0) - (r >= 5 ? 4 : 0);
        pst[QUEEN][1] = 12 - 4 * c;
        // King
        static const int kf_mg[8] = {18, 28, 8, -12, -12, 8, 28, 18};
        static const int kr_mg[8] = {0, -16, -40, -60, -75, -85, -90, -90};
        pst[KING][0] = kf_mg[f] + kr_mg[r];
        pst[KING][1] = 34 - 9 * c + (r == 0 ? -8 : 0);
        for (int pt = 0; pt < 6; pt++) {
            int v = PieceValue[pt] + S(pst[pt][0], pst[pt][1]);
            PST[make_piece(WHITE, PieceType(pt))][s] = v;
            PST[make_piece(BLACK, PieceType(pt))][s ^ 56] = -v;
        }
    }
}

// Pawn hash
struct PawnEntry {
    Key key;
    int score;  // white perspective, packed
    Bitboard passed[2];
    Bitboard attacks[2];
    Bitboard attackSpan[2];
};
constexpr int PAWN_HASH_SIZE = 1 << 14;
PawnEntry PawnTable[PAWN_HASH_SIZE];

Bitboard FrontSpan[2][64];     // squares in front on same file
Bitboard PassedMask[2][64];    // squares in front on same and adjacent files
Bitboard AdjFiles[8];
Bitboard KingZone[2][64];

void init_masks() {
    for (int f = 0; f < 8; f++)
        AdjFiles[f] = (f > 0 ? file_bb(f - 1) : 0) | (f < 7 ? file_bb(f + 1) : 0);
    for (int s = 0; s < 64; s++) {
        int f = file_of(s), r = rank_of(s);
        Bitboard aheadW = 0, aheadB = 0;
        for (int rr = r + 1; rr < 8; rr++) aheadW |= rank_bb(rr);
        for (int rr = r - 1; rr >= 0; rr--) aheadB |= rank_bb(rr);
        FrontSpan[WHITE][s] = aheadW & file_bb(f);
        FrontSpan[BLACK][s] = aheadB & file_bb(f);
        PassedMask[WHITE][s] = aheadW & (file_bb(f) | AdjFiles[f]);
        PassedMask[BLACK][s] = aheadB & (file_bb(f) | AdjFiles[f]);
        for (int c = 0; c < 2; c++) {
            Bitboard z = KingAttacks[s] | sq_bb(s);
            z |= c == WHITE ? (z << 8) : (z >> 8);
            KingZone[c][s] = z;
        }
    }
}

PawnEntry* probe_pawns(const Position& pos) {
    Key k = pos.st->pawnKey;
    PawnEntry* e = &PawnTable[k & (PAWN_HASH_SIZE - 1)];
    if (e->key == k) return e;
    e->key = k;
    int score = 0;
    for (int c = 0; c < 2; c++) {
        Color us = Color(c), them = ~us;
        Bitboard ours = pos.pieces(us, PAWN), theirs = pos.pieces(them, PAWN);
        e->attacks[us] = pawn_attacks_bb(us, ours);
        e->passed[us] = 0;
        Bitboard span = 0;
        Bitboard b = ours;
        int sc = 0;
        while (b) {
            int s = pop_lsb(b);
            int f = file_of(s), rr = relative_rank(us, s);
            span |= PassedMask[us][s] & ~file_bb(f);
            bool passed = !(PassedMask[us][s] & theirs);
            bool isolated = !(AdjFiles[f] & ours);
            bool doubled = FrontSpan[us][s] & ours;
            Bitboard support = PawnAttacks[them][s] & ours;
            Bitboard phalanx = (shift_east(sq_bb(s)) | shift_west(sq_bb(s))) & ours;
            if (passed && !doubled) e->passed[us] |= sq_bb(s);
            if (isolated) sc += Isolated;
            if (doubled) sc += Doubled;
            if (support || phalanx) sc += ConnectedBonus[rr] * (phalanx ? 2 : 1) / (support ? 1 : 1);
            else if (!isolated) {
                // backward: no own pawn behind on adjacent files and stop square attacked by enemy pawn
                int stop = s + pawn_push(us);
                Bitboard behind = PassedMask[them][stop] & AdjFiles[f];
                if (!(behind & ours) && (PawnAttacks[us][stop] & theirs)) sc += Backward;
            }
        }
        e->attackSpan[us] = span;
        score += us == WHITE ? sc : -sc;
    }
    e->score = score;
    return e;
}

struct EvalInfo {
    Bitboard attacked[2][7];  // [color][pt], index 6 = all
    Bitboard attacked2[2];    // squares attacked at least twice
    Bitboard mobArea[2];
    int kingAttackers[2];
    int kingWeight[2];
    int phase;
};

inline void add_attacks(EvalInfo& ei, Color c, PieceType pt, Bitboard att) {
    ei.attacked2[c] |= ei.attacked[c][6] & att;
    ei.attacked[c][pt] |= att;
    ei.attacked[c][6] |= att;
}

template <Color Us>
int eval_pieces(const Position& pos, EvalInfo& ei, PawnEntry* pe) {
    constexpr Color Them = ~Us;
    int score = 0;
    Bitboard occ = pos.pieces();
    Bitboard ourPawns = pos.pieces(Us, PAWN), theirPawns = pos.pieces(Them, PAWN);
    int theirK = pos.king_sq(Them);
    Bitboard zone = KingZone[Them][theirK];
    for (int pt = KNIGHT; pt <= QUEEN; pt++) {
        Bitboard b = pos.pieces(Us, PieceType(pt));
        while (b) {
            int s = pop_lsb(b);
            Bitboard att;
            if (pt == BISHOP) att = bishop_attacks(s, occ ^ pos.pieces(Us, QUEEN));
            else if (pt == ROOK) att = rook_attacks(s, occ ^ pos.pieces(Us, QUEEN) ^ pos.pieces(Us, ROOK));
            else if (pt == QUEEN) att = queen_attacks(s, occ);
            else att = KnightAttacks[s];
            add_attacks(ei, Us, PieceType(pt), att);
            int mob = popcount(att & ei.mobArea[Us]);
            score += MobW[pt] * (mob - MobOff[pt]);
            if (att & zone) {
                ei.kingAttackers[Us]++;
                ei.kingWeight[Us] += KingAttackWeight[pt] * popcount(att & zone);
            }
            if (pt == KNIGHT || pt == BISHOP) {
                int rr = relative_rank(Us, s);
                if (rr >= 3 && rr <= 5 && (PawnAttacks[Them][s] & ourPawns) && !(pe->attackSpan[Them] & sq_bb(s)))
                    score += pt == KNIGHT ? KnightOutpost : BishopOutpost;
            } else if (pt == ROOK) {
                Bitboard fileBB = file_bb(file_of(s));
                if (!(fileBB & ourPawns)) score += (fileBB & theirPawns) ? RookSemi : RookOpen;
            }
        }
    }
    if (popcount(pos.pieces(Us, BISHOP)) >= 2) score += BishopPair;
    return score;
}

template <Color Us>
int eval_king(const Position& pos, EvalInfo& ei) {
    constexpr Color Them = ~Us;
    int ksq = pos.king_sq(Us);
    int score = 0;
    // Pawn shield (mg)
    int kf = std::clamp(file_of(ksq), 1, 6);
    int shieldCount = 0;
    Bitboard ourPawns = pos.pieces(Us, PAWN);
    for (int f = kf - 1; f <= kf + 1; f++) {
        Bitboard filePawns = ourPawns & file_bb(f);
        Bitboard close = filePawns & (KingZone[Us][ksq] | shift_up<Us>(KingZone[Us][ksq]));
        if (close) shieldCount++;
        else if (!(filePawns)) score += S(-12, 0);  // open file near king
    }
    if (relative_rank(Us, ksq) <= 1) score += S(ShieldBonus[std::min(shieldCount, 3)], 0);
    // Attack danger
    int attackers = ei.kingAttackers[Them];
    int danger = 0;
    if (attackers >= 1) {
        Bitboard occ = pos.pieces();
        Bitboard safe = ~pos.pieces(Them) & (~ei.attacked[Us][6] | (ei.attacked2[Them] & ~ei.attacked2[Us] & KingAttacks[ksq]));
        Bitboard rookChecks = rook_attacks(ksq, occ) & safe;
        Bitboard bishopChecks = bishop_attacks(ksq, occ) & safe;
        int checks = 0;
        if (rookChecks & ei.attacked[Them][ROOK]) checks += SafeCheck[ROOK];
        if ((rookChecks | bishopChecks) & ei.attacked[Them][QUEEN]) checks += SafeCheck[QUEEN];
        if (bishopChecks & ei.attacked[Them][BISHOP]) checks += SafeCheck[BISHOP];
        if (KnightAttacks[ksq] & safe & ei.attacked[Them][KNIGHT]) checks += SafeCheck[KNIGHT];
        Bitboard weak = KingAttacks[ksq] & ei.attacked[Them][6] & ~ei.attacked2[Us];
        danger = ei.kingWeight[Them] * std::min(attackers, 4) / 2 + checks + 12 * popcount(weak)
                 - (pos.pieces(Them, QUEEN) ? 0 : 120) - 6 * std::min(shieldCount, 3) * 4;
        if (danger > 0) score -= S(danger * danger / 900 + danger / 4, danger / 10);
    }
    return score;
}

template <Color Us>
int eval_threats(const Position& pos, EvalInfo& ei) {
    constexpr Color Them = ~Us;
    int score = 0;
    Bitboard nonPawn = pos.pieces(Them) & ~pos.pieces(Them, PAWN) & ~pos.pieces(Them, KING);
    Bitboard byPawn = ei.attacked[Us][PAWN] & nonPawn;
    score += ThreatByPawn * popcount(byPawn);
    Bitboard minorAtt = ei.attacked[Us][KNIGHT] | ei.attacked[Us][BISHOP];
    Bitboard b = minorAtt & (pos.pieces(Them) & ~pos.pieces(Them, KING)) & ~byPawn;
    while (b) {
        int s = pop_lsb(b);
        PieceType pt = type_of(pos.piece_on(s));
        if (pt == PAWN && (ei.attacked[Them][6] & sq_bb(s))) continue;
        score += ThreatByMinor[pt];
    }
    b = ei.attacked[Us][ROOK] & (pos.pieces(Them, QUEEN) | ((pos.pieces(Them, KNIGHT) | pos.pieces(Them, BISHOP)) & ~ei.attacked[Them][6]));
    while (b) {
        int s = pop_lsb(b);
        score += ThreatByRook[type_of(pos.piece_on(s))];
    }
    Bitboard hanging = pos.pieces(Them) & ~pos.pieces(Them, KING) & ei.attacked[Us][6] & ~ei.attacked[Them][6];
    score += Hanging * popcount(hanging & ~pos.pieces(Them, PAWN));
    return score;
}

template <Color Us>
int eval_passed(const Position& pos, EvalInfo& ei, PawnEntry* pe) {
    constexpr Color Them = ~Us;
    int score = 0;
    Bitboard b = pe->passed[Us];
    int ourK = pos.king_sq(Us), theirK = pos.king_sq(Them);
    while (b) {
        int s = pop_lsb(b);
        int rr = relative_rank(Us, s);
        score += PassedBonus[rr];
        int stop = s + pawn_push(Us);
        if (rr >= 3) {
            int w = (rr - 2) * (rr - 2);
            score += S(0, (SqDist[stop][theirK] * 5 - SqDist[stop][ourK] * 2) * w / 2);
            if (!(FrontSpan[Us][s] & pos.pieces())) {
                score += PassedFree[rr];
                if (!(FrontSpan[Us][s] & ei.attacked[Them][6])) score += PassedFree[rr];
            } else if (pos.piece_on(stop) != NO_PIECE && color_of(pos.piece_on(stop)) == Them) {
                score -= S(rr * 2, rr * 4);
            }
        }
    }
    return score;
}

int scale_factor(const Position& pos, int eg) {
    Color strong = eg > 0 ? WHITE : BLACK;
    Color weak = ~strong;
    int strongPawns = popcount(pos.pieces(strong, PAWN));
    int npStrong = pos.st->nonPawn[strong], npWeak = pos.st->nonPawn[weak];
    if (strongPawns == 0) {
        if (npStrong - npWeak <= 3) return npStrong <= 3 ? 4 : 16;  // up a minor at most: drawish
        if (npStrong == 6 && popcount(pos.pieces(strong, KNIGHT)) == 2 && npWeak == 0) return 4;  // KNN
    }
    // Opposite coloured bishops
    if (popcount(pos.pieces(WHITE, BISHOP)) == 1 && popcount(pos.pieces(BLACK, BISHOP)) == 1) {
        constexpr Bitboard DARK = 0xAA55AA55AA55AA55ULL;
        bool wDark = pos.pieces(WHITE, BISHOP) & DARK, bDark = pos.pieces(BLACK, BISHOP) & DARK;
        if (wDark != bDark) {
            if (npStrong == 3 && npWeak == 3) return 30;
            return 48;
        }
    }
    if (strongPawns == 1 && npStrong <= npWeak) return 40;
    return 64;
}

}  // namespace

void eval_init() {
    init_pst();
    init_masks();
    std::memset(PawnTable, 0, sizeof(PawnTable));
}

int evaluate_hce(const Position& pos) {
    int score = 0;
    int phase = 0;
    for (int s = 0; s < 64; s++) {
        Piece p = pos.piece_on(s);
        if (p == NO_PIECE) continue;
        score += PST[p][s];
        phase += PhaseInc[type_of(p)];
    }
    phase = std::min(phase, 24);
    PawnEntry* pe = probe_pawns(pos);
    score += pe->score;

    EvalInfo ei;
    std::memset(&ei, 0, sizeof(ei));
    for (int c = 0; c < 2; c++) {
        Color us = Color(c);
        ei.attacked[c][PAWN] = pe->attacks[c];
        ei.attacked[c][KING] = KingAttacks[pos.king_sq(us)];
        ei.attacked2[c] = pe->attacks[c] & ei.attacked[c][KING];
        ei.attacked[c][6] = pe->attacks[c] | ei.attacked[c][KING];
        ei.mobArea[c] = ~(pos.pieces(us, PAWN) | pos.pieces(us, KING) | pe->attacks[~us]);
    }
    score += eval_pieces<WHITE>(pos, ei, pe) - eval_pieces<BLACK>(pos, ei, pe);
    score += eval_king<WHITE>(pos, ei) - eval_king<BLACK>(pos, ei);
    score += eval_threats<WHITE>(pos, ei) - eval_threats<BLACK>(pos, ei);
    score += eval_passed<WHITE>(pos, ei, pe) - eval_passed<BLACK>(pos, ei, pe);
    score += pos.stm == WHITE ? Tempo : -Tempo;

    int mg = mg_value(score), eg = eg_value(score);
    int sf = scale_factor(pos, eg);
    int v = (mg * phase + eg * (24 - phase) * sf / 64) / 24;
    return pos.stm == WHITE ? v : -v;
}

// Lone king against mating material: drive the king to the edge (to the right corner with B+N)
// and bring the attacking king closer. Returns true and sets v (side to move) when it applies.
bool mopup_eval(const Position& pos, int& v) {
    for (int c = 0; c < 2; c++) {
        Color strong = Color(c), weak = ~strong;
        if (pos.pieces(weak) != pos.pieces(weak, KING)) continue;
        int q = popcount(pos.pieces(strong, QUEEN)), r = popcount(pos.pieces(strong, ROOK));
        int b = popcount(pos.pieces(strong, BISHOP)), n = popcount(pos.pieces(strong, KNIGHT));
        int p = popcount(pos.pieces(strong, PAWN));
        bool mating = q || r || (b >= 2) || (b && n);
        if (!mating || p) continue;  // with pawns the regular evaluation handles promotion races
        int wk = pos.king_sq(weak), sk = pos.king_sq(strong);
        int edge = cdist(wk);  // 1 (centre) .. 7 (corner)
        int score = 1500 + 900 * q + 500 * r + 330 * (b + n) + 30 * edge + 12 * (7 - SqDist[wk][sk]);
        if (b == 1 && n >= 1 && !q && !r) {
            constexpr Bitboard DARK = 0xAA55AA55AA55AA55ULL;
            bool darkB = pos.pieces(strong, BISHOP) & DARK;
            // distance to the nearest corner of the bishop's colour (a1/h8 are dark)
            int d1 = darkB ? std::min(SqDist[wk][A1], SqDist[wk][H8]) : std::min(SqDist[wk][H1], SqDist[wk][A8]);
            score += 40 * (7 - d1);
        }
        v = pos.stm == strong ? score : -score;
        return true;
    }
    return false;
}

int finalize_eval(const Position& pos, int v) {
    int m;
    if (mopup_eval(pos, m)) v = m;
    // damp towards zero as the fifty-move counter rises
    v = v * (200 - pos.rule50()) / 200;
    return std::clamp(v, VALUE_MATED_IN_MAX + 1, VALUE_MATE_IN_MAX - 1);
}

int evaluate(const Position& pos) {
    return finalize_eval(pos, UseNNUE ? NNUE::evaluate(pos) : evaluate_hce(pos));
}

void eval_trace(const Position& pos) {
    std::printf("hce eval (stm): %d\n", evaluate_hce(pos));
}
