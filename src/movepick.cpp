#include "movepick.h"

namespace {
constexpr int CaptureValue[7] = {100, 320, 330, 500, 950, 0, 0};
}

MovePicker::MovePicker(const Position& p, const Histories& h, Move tt, const PieceToHistory* const* c,
                       Move k, const Threats& th, const SearchParams& sp)
    : pos(p), hist(h), cont(c), ttMove(tt), killer(k), threats(th), params(&sp) {
    const bool ttOk = tt && pos.isLegal(tt);
    if (!ttOk)
        ttMove = MOVE_NONE;
    stage = pos.inCheck() ? EVASION_TT : TT_MOVE;
    if (!ttMove)
        ++stage;
}

MovePicker::MovePicker(const Position& p, const Histories& h, Move tt, const PieceToHistory* const* c)
    : pos(p), hist(h), cont(c), ttMove(tt), killer(MOVE_NONE) {
    bool ttOk = tt && (pos.inCheck() || pos.isNoisy(tt)) && pos.isLegal(tt);
    if (!ttOk)
        ttMove = MOVE_NONE;
    stage = pos.inCheck() ? EVASION_TT : QS_TT;
    if (!ttMove)
        ++stage;
}

MovePicker::MovePicker(const Position& p, const Histories& h, Move tt, int th)
    : pos(p), hist(h), cont(nullptr), ttMove(tt), killer(MOVE_NONE), threshold(th) {
    bool ttOk = tt && pos.isLegal(tt) && pos.isNoisy(tt) && pos.seeGE(tt, th);
    if (!ttOk)
        ttMove = MOVE_NONE;
    stage = PC_TT;
    if (!ttMove)
        ++stage;
}

void MovePicker::scoreNoisy() {
    for (int i = 0; i < list.size; ++i) {
        const Move m = list.moves[i];
        const PieceType victim = pos.capturedType(m);
        const Piece pc = pos.movedPiece(m);
        int s = CaptureValue[victim] * 16 + hist.capture[pc][m.to()][victim];
        if (m.type() == PROMOTION)
            s += 8000;
        scores[i] = s;
    }
}

void MovePicker::scoreQuiets() {
    const Color us = pos.side(), them = ~us;
    const Bitboard occ = pos.pieces();
    const int ksq = pos.kingSq(them);
    const Bitboard bishopRays = bishopAttacks(ksq, occ), rookRays = rookAttacks(ksq, occ);
    const Bitboard checkSquares[6] = {PawnAttackTable[them][ksq], KnightAttackTable[ksq], bishopRays,
                                      rookRays, bishopRays | rookRays, 0};

    // squares attacked by cheaper enemy pieces
    const Bitboard lesser[6] = {0, threats.pawn, threats.pawn, threats.minor, threats.rook, 0};
    const int escape[6] = {0, params->OrderEscapeMinor, params->OrderEscapeMinor, params->OrderEscapeRook,
                           params->OrderEscapeQueen, 0};
    const int threatBonus = params->OrderThreat;

    // destinations from which a piece would attack a more valuable one
    Bitboard attacking[6] = {};
    if (threatBonus) {
        const Bitboard majors = pos.pieces(them, ROOK) | pos.pieces(them, QUEEN);
        attacking[PAWN] = pawnAttacksBB(them, majors | pos.pieces(them, KNIGHT) | pos.pieces(them, BISHOP));
        for (Bitboard t = majors; t;) {
            const int s = popLsb(t);
            attacking[KNIGHT] |= KnightAttackTable[s];
            attacking[BISHOP] |= bishopAttacks(s, occ);
        }
        for (Bitboard t = pos.pieces(them, QUEEN); t;)
            attacking[ROOK] |= rookAttacks(popLsb(t), occ);
    }

    const auto& pawnTable = hist.pawn[pos.state().pawnKey & 511];
    for (int i = 0; i < list.size; ++i) {
        const Move m = list.moves[i];
        const int from = m.from(), to = m.to();
        const Piece pc = pos.movedPiece(m);
        const int pt = typeOf(pc);

        int s = 2 * hist.butterfly[us][(threats.all >> from) & 1][(threats.all >> to) & 1][m.fromTo()];
        s += pawnTable[pc][to];
        s += 2 * cont[0]->t[pc][to];
        s += cont[1]->t[pc][to];
        s += cont[3]->t[pc][to];
        s += cont[5]->t[pc][to];

        if ((checkSquares[pt] & bit(to)) && pos.seeGE(m, -75))
            s += params->OrderCheck;
        if (lesser[pt] & bit(from))
            s += escape[pt];
        if (lesser[pt] & bit(to))
            s -= escape[pt];
        else if (attacking[pt] & bit(to))
            s += threatBonus;
        if (m.type() == PROMOTION)  // under-promotions go last
            s -= 60000;
        scores[i] = s;
    }
}

void MovePicker::scoreEvasions() {
    const Color us = pos.side();
    for (int i = 0; i < list.size; ++i) {
        const Move m = list.moves[i];
        const Piece pc = pos.movedPiece(m);
        if (pos.isNoisy(m)) {
            const PieceType victim = pos.capturedType(m);
            scores[i] = (1 << 24) + CaptureValue[victim] * 16 + hist.capture[pc][m.to()][victim];
        } else {
            scores[i] = hist.butterfly[us][(threats.all >> m.from()) & 1][(threats.all >> m.to()) & 1][m.fromTo()] +
                        (cont ? cont[0]->t[pc][m.to()] : 0);
        }
    }
}

Move MovePicker::pickBest() {
    int best = cur;
    for (int i = cur + 1; i < list.size; ++i)
        if (scores[i] > scores[best])
            best = i;
    std::swap(list.moves[cur], list.moves[best]);
    std::swap(scores[cur], scores[best]);
    return list.moves[cur++];
}

Move MovePicker::next(bool skipQuiets) {
    switch (stage) {
    case TT_MOVE:
        ++stage;
        return ttMove;

    case GEN_NOISY:
        generate<NOISY_MOVES>(pos, list);
        scoreNoisy();
        cur = 0;
        ++stage;
        [[fallthrough]];

    case GOOD_NOISY:
        while (cur < list.size) {
            const Move m = pickBest();
            if (m == ttMove)
                continue;
            if (!pos.seeGE(m, -scores[cur - 1] / (params ? params->GoodNoisyDiv : 32)) && badCount < 64) {
                bad[badCount++] = m;
                continue;
            }
            return m;
        }
        ++stage;
        [[fallthrough]];

    case KILLER_MOVE:
        stage = GEN_QUIET;
        if (!skipQuiets && killer && killer != ttMove && !pos.isNoisy(killer) && pos.isLegal(killer))
            return killer;
        [[fallthrough]];

    case GEN_QUIET:
        if (!skipQuiets) {
            list.size = 0;
            generate<QUIET_MOVES>(pos, list);
            scoreQuiets();
            cur = 0;
        }
        stage = QUIETS;
        [[fallthrough]];

    case QUIETS:
        if (!skipQuiets) {
            while (cur < list.size) {
                const Move m = pickBest();
                if (m == ttMove || m == killer)
                    continue;
                return m;
            }
        }
        stage = BAD_NOISY;
        badCur = 0;
        [[fallthrough]];

    case BAD_NOISY:
        if (badCur < badCount)
            return bad[badCur++];
        stage = DONE;
        return MOVE_NONE;

    case EVASION_TT:
        ++stage;
        return ttMove;

    case GEN_EVASIONS:
        generate<ALL_MOVES>(pos, list);
        scoreEvasions();
        cur = 0;
        ++stage;
        [[fallthrough]];

    case EVASIONS:
        while (cur < list.size) {
            const Move m = pickBest();
            if (m != ttMove)
                return m;
        }
        stage = DONE;
        return MOVE_NONE;

    case QS_TT:
        ++stage;
        return ttMove;

    case QS_GEN:
        generate<NOISY_MOVES>(pos, list);
        scoreNoisy();
        cur = 0;
        ++stage;
        [[fallthrough]];

    case QS_NOISY:
        while (cur < list.size) {
            const Move m = pickBest();
            if (m != ttMove)
                return m;
        }
        stage = DONE;
        return MOVE_NONE;

    case PC_TT:
        ++stage;
        return ttMove;

    case PC_GEN:
        generate<NOISY_MOVES>(pos, list);
        scoreNoisy();
        cur = 0;
        ++stage;
        [[fallthrough]];

    case PC_NOISY:
        while (cur < list.size) {
            const Move m = pickBest();
            if (m != ttMove && pos.seeGE(m, threshold))
                return m;
        }
        stage = DONE;
        return MOVE_NONE;

    default:
        return MOVE_NONE;
    }
}
