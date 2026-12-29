// Classical evaluation. All weights are original hand chosen values; the
// piece-square terms are generated from geometric formulas at startup.
#include "eval.h"

#include <algorithm>

namespace {

using Score = i32;  // packed (eg << 16) + mg
constexpr Score S(int mg, int eg) { return Score(u32(eg) << 16) + mg; }
int mgOf(Score s) { return i16(u16(u32(s))); }
int egOf(Score s) { return i16(u16(u32(s + 0x8000) >> 16)); }

constexpr Score Material[6] = {S(85, 115), S(325, 305), S(340, 325), S(475, 540), S(960, 1010), S(0, 0)};
constexpr int PhaseWeight[6] = {0, 1, 1, 2, 4, 0};

Score Psqt[6][64];
Bitboard ForwardFile[2][64];   // squares ahead on the same file
Bitboard PassedMask[2][64];    // squares ahead on the same and adjacent files
Bitboard AdjacentFiles[8];

void buildTables() {
    for (int s = 0; s < 64; ++s) {
        const int f = fileOf(s), r = rankOf(s);
        const int fc = std::min(f, 7 - f);
        const int rc = std::min(r, 7 - r);
        const int center = fc + rc;
        const bool longDiag = f == r || f == 7 - r;

        static const int pawnMg[8] = {0, 0, 2, 4, 14, 30, 55, 0};
        static const int pawnEg[8] = {0, 2, 2, 6, 14, 28, 50, 0};
        int pmg = pawnMg[r], peg = pawnEg[r];
        if ((f == 3 || f == 4) && r == 3) pmg += 18;
        if ((f == 3 || f == 4) && r == 2) pmg += 6;
        if ((f == 3 || f == 4) && r == 1) pmg -= 8;
        if ((f == 2 || f == 5) && r == 3) pmg += 8;
        if (f == 0 || f == 7) pmg -= 6;
        Psqt[PAWN][s] = S(pmg, peg);
        Psqt[KNIGHT][s] = S(-34 + 11 * center + (r >= 4 && r <= 5 ? 8 : 0) - (r == 0 ? 10 : 0),
                            -24 + 8 * center);
        Psqt[BISHOP][s] = S(-9 + 4 * center + (longDiag ? 8 : 0) - (r == 0 ? 12 : 0),
                            -8 + 3 * center);
        Psqt[ROOK][s] = S((r == 6 ? 18 : 0) + (fc >= 2 ? (fc - 1) * 5 : -2), r == 6 ? 14 : (r >= 4 ? 4 : 0));
        Psqt[QUEEN][s] = S(-4 + 2 * center - (r >= 2 && fc == 0 ? 4 : 0), -18 + 7 * center);
        int kmg = r == 0 ? ((f <= 2 || f >= 6) ? 28 - 4 * fc : -4) : r == 1 ? -8 + (fc <= 1 ? 6 : -8) : -24 - 12 * std::min(r, 5);
        Psqt[KING][s] = S(kmg, -36 + 14 * center);

        ForwardFile[WHITE][s] = ForwardFile[BLACK][s] = 0;
        for (int rr = r + 1; rr < 8; ++rr) ForwardFile[WHITE][s] |= bit(makeSquare(f, rr));
        for (int rr = r - 1; rr >= 0; --rr) ForwardFile[BLACK][s] |= bit(makeSquare(f, rr));
    }
    for (int f = 0; f < 8; ++f)
        AdjacentFiles[f] = (f > 0 ? fileBB(f - 1) : 0) | (f < 7 ? fileBB(f + 1) : 0);
    for (int s = 0; s < 64; ++s) {
        for (int c = 0; c < 2; ++c) {
            Bitboard m = ForwardFile[c][s];
            Bitboard side = 0;
            if (fileOf(s) > 0) side |= ForwardFile[c][s - 1];
            if (fileOf(s) < 7) side |= ForwardFile[c][s + 1];
            PassedMask[c][s] = m | side;
        }
    }
}

int distance(int a, int b) {
    return std::max(std::abs(fileOf(a) - fileOf(b)), std::abs(rankOf(a) - rankOf(b)));
}

struct EvalData {
    Bitboard attackedBy[2][7];
    Bitboard attacked[2];
    int attackUnits[2] = {0, 0};
    int attackerCount[2] = {0, 0};
    Bitboard kingZone[2];
};

template <Color Us>
Score evalPieces(const Position& pos, EvalData& ed) {
    constexpr Color Them = ~Us;
    Score score = 0;
    const Bitboard occ = pos.pieces();
    const Bitboard ours = pos.pieces(Us);
    const Bitboard ourPawns = pos.pieces(Us, PAWN);
    const Bitboard theirPawns = pos.pieces(Them, PAWN);
    const Bitboard theirPawnAtt = pawnAttacksBB(Them, theirPawns);
    const Bitboard mobilityArea = ~(ours & (pos.pieces(KING) | ourPawns)) & ~theirPawnAtt;
    const int theirKing = pos.kingSq(Them);

    for (int pt = KNIGHT; pt <= QUEEN; ++pt) {
        Bitboard b = pos.pieces(Us, PieceType(pt));
        while (b) {
            const int s = popLsb(b);
            Bitboard att;
            if (pt == KNIGHT)
                att = KnightAttackTable[s];
            else if (pt == BISHOP)
                att = bishopAttacks(s, occ ^ pos.pieces(Us, QUEEN));
            else if (pt == ROOK)
                att = rookAttacks(s, occ ^ pos.pieces(Us, QUEEN) ^ pos.pieces(Us, ROOK));
            else
                att = queenAttacks(s, occ);
            ed.attackedBy[Us][pt] |= att;
            ed.attacked[Us] |= att;

            const int mob = popcount(att & mobilityArea);
            if (pt == KNIGHT) score += S(4, 4) * (mob - 4);
            else if (pt == BISHOP) score += S(5, 5) * (mob - 6);
            else if (pt == ROOK) score += S(2, 4) * (mob - 7);
            else score += S(1, 3) * (mob - 12);

            const Bitboard zoneHits = att & ed.kingZone[Them];
            if (zoneHits) {
                static const int w[6] = {0, 2, 2, 3, 5, 0};
                ++ed.attackerCount[Us];
                ed.attackUnits[Us] += w[pt] + popcount(zoneHits);
            }

            if (pt == KNIGHT || pt == BISHOP) {
                const int rr = relativeRank(Us, s);
                if (rr >= 3 && rr <= 5 && (PawnAttackTable[Them][s] & ourPawns) &&
                    !(PassedMask[Us][s] & ~ForwardFile[Us][s] & theirPawns))
                    score += pt == KNIGHT ? S(22, 12) : S(14, 6);
                if (pt == BISHOP) {
                    const Bitboard sameColor = (bit(s) & DARK_SQUARES_BB) ? DARK_SQUARES_BB : ~DARK_SQUARES_BB;
                    score -= S(2, 4) * popcount(ourPawns & sameColor);
                }
            }
            if (pt == ROOK) {
                const Bitboard file = fileBB(fileOf(s));
                if (!(file & ourPawns))
                    score += (file & theirPawns) ? S(14, 8) : S(30, 12);
                if (relativeRank(Us, s) == 6 && relativeRank(Us, theirKing) == 7)
                    score += S(12, 24);
            }
            if (pt == QUEEN) {
                if (relativeRank(Us, s) == 6 && relativeRank(Us, theirKing) == 7)
                    score += S(5, 12);
            }
        }
    }
    if (moreThanOne(pos.pieces(Us, BISHOP)))
        score += S(28, 55);
    return score;
}

template <Color Us>
Score evalPawns(const Position& pos) {
    constexpr Color Them = ~Us;
    constexpr int Up = Us == WHITE ? 8 : -8;
    Score score = 0;
    const Bitboard ourPawns = pos.pieces(Us, PAWN);
    const Bitboard theirPawns = pos.pieces(Them, PAWN);
    Bitboard b = ourPawns;
    while (b) {
        const int s = popLsb(b);
        const int f = fileOf(s), rr = relativeRank(Us, s);
        const Bitboard neighbours = ourPawns & AdjacentFiles[f];
        const Bitboard phalanx = neighbours & rankBB(rankOf(s));
        const Bitboard support = PawnAttackTable[Them][s] & ourPawns;
        const bool doubled = ForwardFile[Us][s] & ourPawns;
        if (doubled)
            score -= S(8, 20);
        if (!neighbours) {
            score -= S(11, 14);
        } else if (!(neighbours & ~(PassedMask[Us][s])) && (PawnAttackTable[Us][s + Up] & theirPawns)) {
            score -= S(9, 10);  // backward
        }
        if (support || phalanx) {
            static const int bonus[8] = {0, 6, 8, 12, 20, 34, 55, 0};
            score += S(bonus[rr], bonus[rr] * (rr - 1) / 4) + S(5, 2) * popcount(support);
        }
    }
    return score;
}

template <Color Us>
Score evalPassers(const Position& pos, const EvalData& ed) {
    constexpr Color Them = ~Us;
    constexpr int Up = Us == WHITE ? 8 : -8;
    Score score = 0;
    const Bitboard theirPawns = pos.pieces(Them, PAWN);
    const int ourKing = pos.kingSq(Us), theirKing = pos.kingSq(Them);
    Bitboard b = pos.pieces(Us, PAWN);
    while (b) {
        const int s = popLsb(b);
        if (PassedMask[Us][s] & theirPawns)
            continue;
        if (ForwardFile[Us][s] & pos.pieces(Us, PAWN))
            continue;
        const int rr = relativeRank(Us, s);
        static const int mg[8] = {0, 4, 6, 10, 24, 48, 90, 0};
        static const int eg[8] = {0, 14, 18, 30, 52, 92, 150, 0};
        score += S(mg[rr], eg[rr]);
        if (rr >= 3) {
            const int stop = s + Up;
            const int w = (rr - 2) * (rr - 1) / 2 + 1;
            score += S(0, (distance(theirKing, stop) * 5 - distance(ourKing, stop) * 2) * w / 2);
            if (!(pos.pieces() & bit(stop))) {
                const Bitboard path = ForwardFile[Us][s];
                if (!(path & (ed.attacked[Them] | pos.pieces())))
                    score += S(3, 8) * w;
                else if (!(bit(stop) & ed.attacked[Them]))
                    score += S(2, 4) * w;
                if (bit(stop) & ed.attacked[Us])
                    score += S(1, 2) * w;
            }
        }
        // rook behind the passer
        const Bitboard behind = ForwardFile[Them][s];
        if (behind & pos.pieces(Us, ROOK))
            score += S(8, 20);
    }
    return score;
}

template <Color Us>
Score evalKing(const Position& pos, const EvalData& ed) {
    constexpr Color Them = ~Us;
    Score score = 0;
    const int ksq = pos.kingSq(Us);
    const Bitboard ourPawns = pos.pieces(Us, PAWN);
    const int kf = std::clamp(fileOf(ksq), 1, 6);
    for (int f = kf - 1; f <= kf + 1; ++f) {
        const Bitboard filePawns = ourPawns & fileBB(f) & PassedMask[Us][makeSquare(f, rankOf(ksq))];
        if (filePawns) {
            const int s = Us == WHITE ? lsb(filePawns) : 63 - std::countl_zero(filePawns);
            const int d = std::abs(rankOf(s) - rankOf(ksq));
            score += S(d == 1 ? 18 : d == 2 ? 10 : 2, 0);
        } else {
            score -= S(16, 0);
            if (!(pos.pieces(Them, PAWN) & fileBB(f)))
                score -= S(12, 0);
        }
    }

    // attack on our king
    int units = ed.attackUnits[Them];
    const Bitboard occ = pos.pieces();
    const Bitboard safe = ~pos.pieces(Them) & (~ed.attacked[Us] | (ed.attackedBy[Us][KING] & ~ed.attackedBy[Us][PAWN]));
    const Bitboard rookLines = rookAttacks(ksq, occ), bishopLines = bishopAttacks(ksq, occ);
    if (KnightAttackTable[ksq] & ed.attackedBy[Them][KNIGHT] & safe) units += 4;
    if (bishopLines & ed.attackedBy[Them][BISHOP] & safe) units += 3;
    if (rookLines & ed.attackedBy[Them][ROOK] & safe) units += 5;
    if ((rookLines | bishopLines) & ed.attackedBy[Them][QUEEN] & safe) units += 6;
    units += popcount(ed.kingZone[Us] & ed.attacked[Them] & ~ed.attackedBy[Us][PAWN] & ~pos.pieces(Them)) / 2;

    if (ed.attackerCount[Them] >= 2 || (ed.attackerCount[Them] >= 1 && pos.pieces(Them, QUEEN))) {
        if (!pos.pieces(Them, QUEEN))
            units = units * 2 / 5;
        const int penalty = std::min(units * units * 2 / 5, 550);
        score -= S(penalty, penalty / 10);
    }
    return score;
}

template <Color Us>
Score evalThreats(const Position& pos, const EvalData& ed) {
    constexpr Color Them = ~Us;
    Score score = 0;
    const Bitboard theirPieces = pos.pieces(Them) & ~pos.pieces(Them, PAWN) & ~pos.pieces(Them, KING);
    score += S(55, 40) * popcount(ed.attackedBy[Us][PAWN] & theirPieces);
    const Bitboard minorAtt = ed.attackedBy[Us][KNIGHT] | ed.attackedBy[Us][BISHOP];
    score += S(35, 25) * popcount(minorAtt & (pos.pieces(Them, ROOK) | pos.pieces(Them, QUEEN)));
    score += S(35, 15) * popcount(ed.attackedBy[Us][ROOK] & pos.pieces(Them, QUEEN));
    const Bitboard hanging = pos.pieces(Them) & ed.attacked[Us] & ~ed.attacked[Them] & ~pos.pieces(Them, KING);
    score += S(20, 22) * popcount(hanging);
    return score;
}

int endgameScale(const Position& pos, int eg) {
    const Color strong = eg > 0 ? WHITE : BLACK;
    const Color weak = ~strong;
    const int strongNpm = popcount(pos.pieces(strong, KNIGHT)) * 3 + popcount(pos.pieces(strong, BISHOP)) * 3 +
                          popcount(pos.pieces(strong, ROOK)) * 5 + popcount(pos.pieces(strong, QUEEN)) * 9;
    const int weakNpm = popcount(pos.pieces(weak, KNIGHT)) * 3 + popcount(pos.pieces(weak, BISHOP)) * 3 +
                        popcount(pos.pieces(weak, ROOK)) * 5 + popcount(pos.pieces(weak, QUEEN)) * 9;
    if (!pos.pieces(strong, PAWN) && strongNpm - weakNpm <= 3)
        return strongNpm < 5 ? 0 : weakNpm <= 3 ? 4 : 10;
    if (popcount(pos.pieces(WHITE, BISHOP)) == 1 && popcount(pos.pieces(BLACK, BISHOP)) == 1) {
        const bool wDark = pos.pieces(WHITE, BISHOP) & DARK_SQUARES_BB;
        const bool bDark = pos.pieces(BLACK, BISHOP) & DARK_SQUARES_BB;
        if (wDark != bDark)
            return strongNpm == 3 && weakNpm == 3 ? 32 : 48;
    }
    return 64;
}

}  // namespace

void initClassicalEval() {
    static bool done = false;
    if (!done) {
        buildTables();
        done = true;
    }
}

int evaluateClassical(const Position& pos) {
    Score score = 0;
    int phase = 0;
    for (int pt = PAWN; pt <= KING; ++pt) {
        Bitboard w = pos.pieces(WHITE, PieceType(pt));
        Bitboard b = pos.pieces(BLACK, PieceType(pt));
        phase += PhaseWeight[pt] * popcount(w | b);
        score += Material[pt] * (popcount(w) - popcount(b));
        while (w)
            score += Psqt[pt][popLsb(w)];
        while (b)
            score -= Psqt[pt][popLsb(b) ^ 56];
    }

    EvalData ed{};
    for (int c = 0; c < 2; ++c) {
        const Color col = Color(c);
        const int ksq = pos.kingSq(col);
        ed.attackedBy[c][PAWN] = pawnAttacksBB(col, pos.pieces(col, PAWN));
        ed.attackedBy[c][KING] = KingAttackTable[ksq];
        ed.attacked[c] = ed.attackedBy[c][PAWN] | ed.attackedBy[c][KING];
        ed.kingZone[c] = KingAttackTable[ksq] | bit(ksq) | shiftUp(col, KingAttackTable[ksq]);
    }

    score += evalPieces<WHITE>(pos, ed) - evalPieces<BLACK>(pos, ed);
    score += evalPawns<WHITE>(pos) - evalPawns<BLACK>(pos);
    score += evalPassers<WHITE>(pos, ed) - evalPassers<BLACK>(pos, ed);
    score += evalKing<WHITE>(pos, ed) - evalKing<BLACK>(pos, ed);
    score += evalThreats<WHITE>(pos, ed) - evalThreats<BLACK>(pos, ed);

    const int mg = mgOf(score);
    int eg = egOf(score);
    eg = eg * endgameScale(pos, eg) / 64;
    phase = std::min(phase, 24);
    int v = (mg * phase + eg * (24 - phase)) / 24;
    v = pos.side() == WHITE ? v : -v;
    return v + 14;  // tempo
}

bool evaluateLoneKing(const Position& pos, int& score) {
    if (pos.pieces(PAWN))
        return false;
    const bool whiteBare = !moreThanOne(pos.pieces(WHITE));
    const bool blackBare = !moreThanOne(pos.pieces(BLACK));
    if (whiteBare == blackBare)
        return false;
    const Color strong = whiteBare ? BLACK : WHITE;
    const Bitboard bishops = pos.pieces(strong, BISHOP), knights = pos.pieces(strong, KNIGHT);
    const Bitboard majors = pos.pieces(strong, ROOK) | pos.pieces(strong, QUEEN);
    const bool bishopPair = (bishops & DARK_SQUARES_BB) && (bishops & ~DARK_SQUARES_BB);
    const bool bishopKnight = bishops && knights;
    if (!majors && !bishopPair && !bishopKnight && popcount(knights) < 3)
        return false;

    const int sk = pos.kingSq(strong), wk = pos.kingSq(~strong);
    const int apart = std::max(std::abs(fileOf(sk) - fileOf(wk)), std::abs(rankOf(sk) - rankOf(wk)));
    const int fileEdge = std::max(3 - fileOf(wk), fileOf(wk) - 4);
    const int rankEdge = std::max(3 - rankOf(wk), rankOf(wk) - 4);
    int drive = 50 * (fileEdge + rankEdge);
    if (!majors && !bishopPair && popcount(knights) < 3) {
        // the mate is only possible in a corner of the bishop's colour: push away
        // from the long diagonal that joins the two wrong corners
        const bool dark = bishops & DARK_SQUARES_BB;
        const int f = fileOf(wk), r = rankOf(wk);
        drive = 90 * std::abs(dark ? f + r - 7 : f - r) + 15 * (fileEdge + rankEdge);
    }

    // squares still open to the bare king (sliders see through it)
    const Bitboard occ = pos.pieces() & ~bit(wk);
    Bitboard covered = KingAttackTable[sk];
    for (Bitboard b = knights; b;)
        covered |= KnightAttackTable[popLsb(b)];
    for (Bitboard b = bishops | pos.pieces(strong, QUEEN); b;)
        covered |= bishopAttacks(popLsb(b), occ);
    for (Bitboard b = majors; b;)
        covered |= rookAttacks(popLsb(b), occ);
    const int freedom = popcount(KingAttackTable[wk] & ~covered & ~pos.pieces(strong));

    const int material = 950 * popcount(pos.pieces(strong, QUEEN)) + 500 * popcount(pos.pieces(strong, ROOK)) +
                         330 * popcount(bishops) + 320 * popcount(knights);
    const int value = std::min(2000 + material + drive + 25 * (7 - apart) + 20 * (8 - freedom), 20000);
    score = pos.side() == strong ? value : -value;
    return true;
}
