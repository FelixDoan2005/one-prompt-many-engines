// Iterative deepening principal variation search with a transposition table,
// staged move ordering and the usual selectivity (null move, reductions,
// futility style pruning, singular extensions). All constants are original.
#include "search.h"

#include <cmath>
#include <cstring>
#include <sstream>

#include "eval.h"
#include "movepick.h"

namespace {

constexpr int PieceValue[7] = {100, 320, 330, 500, 950, 0, 0};

int scoreToTT(int v, int ply) {
    return v >= VALUE_MATE_IN_MAX ? v + ply : v <= -VALUE_MATE_IN_MAX ? v - ply : v;
}

int scoreFromTT(int v, int ply, int halfmove) {
    if (v == VALUE_NONE)
        return VALUE_NONE;
    if (v >= VALUE_MATE_IN_MAX) {
        if (VALUE_MATE - v > 100 - halfmove)
            return VALUE_MATE_IN_MAX - 1;  // mate may be cut off by the 50 move rule
        return v - ply;
    }
    if (v <= -VALUE_MATE_IN_MAX) {
        if (VALUE_MATE + v > 100 - halfmove)
            return -VALUE_MATE_IN_MAX + 1;
        return v + ply;
    }
    return v;
}

bool boundAllows(int bound, int score, int ref) {
    return bound & (score >= ref ? BOUND_LOWER : BOUND_UPPER);
}

}  // namespace

Searcher::Searcher(TranspositionTable& table) : tt(table), hist(std::make_unique<Histories>()) {
    initClassicalEval();
    hist->clear();
    initTables();
    pos.set(Position::StartFen);
}

void Searcher::initTables() {
    for (int quiet = 0; quiet < 2; ++quiet) {
        for (int d = 0; d < 64; ++d) {
            for (int m = 0; m < 64; ++m) {
                const double l = std::log(std::max(d, 1)) * std::log(std::max(m, 1));
                const double base = quiet ? LmrQuietBase : LmrNoisyBase;
                const double div = quiet ? LmrQuietDiv : LmrNoisyDiv;
                lmrTable[quiet][d][m] = int(base * 1.024 + l * 1024 * 1000 / div);
            }
        }
    }
}

void Searcher::clear() {
    hist->clear();
}

i64 Searcher::elapsedMs() const {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - limits.start).count();
}

void Searcher::setupTime() {
    softTime = hardTime = 0;
    const Color us = pos.side();
    if (limits.movetime > 0) {
        softTime = hardTime = std::max(1, limits.movetime - limits.moveOverhead);
    } else if (limits.useClock) {
        const i64 inc = limits.inc[us];
        const i64 avail = std::max<i64>(1, limits.time[us] - limits.moveOverhead);
        i64 soft, hard;
        if (limits.movestogo > 0) {
            const int mtg = std::min(limits.movestogo, 40);
            soft = avail / (mtg + 2) + inc * 2 / 3;
            hard = std::min(avail * (mtg > 1 ? 4 : 9) / 10, soft * 4);
        } else {
            soft = avail / TmSoftDiv + inc * TmIncPct / 100;
            hard = std::min(avail * 3 / 10, soft * 4);
        }
        hardTime = std::max<i64>(1, hard);
        softTime = std::clamp<i64>(soft, 1, hardTime);
    }
}

bool Searcher::shouldStop() {
    if (stopped)
        return true;
    if (rootDepth <= 1)
        return false;  // always complete the first iteration
    if (limits.nodes && nodeCount >= limits.nodes)
        return stopped = true;
    if (--pollCountdown <= 0) {
        pollCountdown = 1024;
        if (stopFlag && stopFlag->load(std::memory_order_relaxed))
            stopped = true;
        else if (hardTime && elapsedMs() >= hardTime)
            stopped = true;
    }
    return stopped;
}

int Searcher::rawEval() {
    int v;
    if (!evaluateLoneKing(pos, v))
        v = useNet ? evaluator.evaluate(pos) : evaluateClassical(pos);
    return std::clamp(v, -VALUE_EVAL_MAX + 1, VALUE_EVAL_MAX - 1);
}

int Searcher::evaluate(const Position& p) {
    int v;
    if (evaluateLoneKing(p, v))
        return v;
    if (useNnue && (network || nnue::loaded())) {
        nnue::Evaluator tmp;
        tmp.setNetwork(network);
        tmp.reset(p);
        return tmp.evaluate(p);
    }
    return evaluateClassical(p);
}

int Searcher::correctionValue(const Stack* ss) const {
    const Color us = pos.side();
    const State& st = pos.state();
    const int pawn = hist->corrPawn[us][st.pawnKey & (CORR_SIZE - 1)];
    const int minor = hist->corrMinor[us][st.minorKey & (CORR_SIZE - 1)];
    const int npw = hist->corrNonPawn[WHITE][us][st.nonPawnKey[WHITE] & (CORR_SIZE - 1)];
    const int npb = hist->corrNonPawn[BLACK][us][st.nonPawnKey[BLACK] & (CORR_SIZE - 1)];
    int cont = 0;
    if ((ss - 1)->move && (ss - 2)->move)
        cont = hist->corrCont[(ss - 2)->piece][(ss - 2)->move.to()][(ss - 1)->piece][(ss - 1)->move.to()];
    return (pawn * CorrPawn + minor * CorrMinor + (npw + npb) * CorrNonPawn + cont * CorrCont) /
           (CORR_GRAIN * 16);
}

void Searcher::updateCorrections(const Stack* ss, int diff, int depth) {
    const Color us = pos.side();
    const State& st = pos.state();
    const int w = std::min(depth + 1, 16);
    updateCorrection(hist->corrPawn[us][st.pawnKey & (CORR_SIZE - 1)], diff, w);
    updateCorrection(hist->corrMinor[us][st.minorKey & (CORR_SIZE - 1)], diff, w);
    updateCorrection(hist->corrNonPawn[WHITE][us][st.nonPawnKey[WHITE] & (CORR_SIZE - 1)], diff, w);
    updateCorrection(hist->corrNonPawn[BLACK][us][st.nonPawnKey[BLACK] & (CORR_SIZE - 1)], diff, w);
    if ((ss - 1)->move && (ss - 2)->move)
        updateCorrection(
            hist->corrCont[(ss - 2)->piece][(ss - 2)->move.to()][(ss - 1)->piece][(ss - 1)->move.to()], diff, w);
}

int Searcher::adjustEval(int raw, int correction) const {
    // scale by the material left, then towards zero as the 50 move rule approaches
    const int material = 3 * popcount(pos.pieces(KNIGHT) | pos.pieces(BISHOP)) +
                         5 * popcount(pos.pieces(ROOK)) + 9 * popcount(pos.pieces(QUEEN));
    int v = raw * (EvalBase + EvalMat * material) / 1024;
    v = v * (220 - std::min(pos.halfmoveClock(), 100)) / 220;
    v += correction;
    return std::clamp(v, -VALUE_EVAL_MAX + 1, VALUE_EVAL_MAX - 1);
}

void Searcher::updateContinuation(Stack* ss, Piece pc, int to, int bonus, bool inCheck) {
    for (int i : {1, 2, 4, 6}) {
        if (i > 2 && inCheck)
            break;
        if ((ss - i)->move)
            updateHistory((ss - i)->cont->t[pc][to], i <= 2 ? bonus : bonus / 2);
    }
}

void Searcher::updateQuietHistories(Stack* ss, Move m, int bonus, Bitboard threats) {
    const Color us = pos.side();
    const Piece pc = pos.movedPiece(m);
    updateHistory(hist->butterfly[us][(threats >> m.from()) & 1][(threats >> m.to()) & 1][m.fromTo()], bonus);
    updateHistory(hist->pawn[pos.state().pawnKey & 511][pc][m.to()], bonus);
    updateContinuation(ss, pc, m.to(), bonus, pos.inCheck());
}

// history of the opponent's quiet move that led here
void Searcher::updatePriorQuiet(const Stack* ss, int bonus) {
    const Move prev = (ss - 1)->move;
    const Bitboard threats = (ss - 1)->threats;
    updateHistory(hist->butterfly[~pos.side()][(threats >> prev.from()) & 1][(threats >> prev.to()) & 1][prev.fromTo()],
                  bonus);
}

void Searcher::updatePv(int ply, Move m) {
    pvTable[ply][0] = m;
    const int childLen = std::min(pvLength[ply + 1], MAX_PLY - 1);
    std::memcpy(&pvTable[ply][1], &pvTable[ply + 1][0], sizeof(Move) * childLen);
    pvLength[ply] = childLen + 1;
}

void Searcher::makeMove(Move m) {
    if (useNet) {
        DirtyPieces dp;
        pos.doMove(m, &dp);
        evaluator.push(dp);
    } else {
        pos.doMove(m);
    }
}

void Searcher::unmakeMove() {
    pos.undoMove();
    if (useNet)
        evaluator.pop();
}

// positions close to the 50 move rule are stored apart from fresh ones
static u64 rule50Key(int halfmove) {
    return halfmove >= 14 ? Zobrist::rule50[((halfmove - 14) / 8) & 15] : 0;
}

u64 Searcher::ttKey() const {
    return pos.key() ^ rule50Key(pos.halfmoveClock());
}

u64 Searcher::ttKeyAfter(Move m) const {
    const bool resets = pos.isCapture(m) || typeOf(pos.movedPiece(m)) == PAWN;
    return pos.keyAfter(m) ^ rule50Key(resets ? 0 : pos.halfmoveClock() + 1);
}

template <bool PvNode>
int Searcher::search(int alpha, int beta, int depth, bool cutNode, Stack* ss) {
    if (depth <= 0)
        return qsearch<PvNode>(alpha, beta, ss);

    const int ply = ss->ply;
    const bool rootNode = PvNode && ply == 0;
    if (PvNode)
        pvLength[ply] = 0;
    if (shouldStop())
        return 0;
    if (PvNode && selDepth < ply + 1)
        selDepth = ply + 1;

    if (!rootNode) {
        if (pos.isDraw(ply))
            return drawScore();
        if (ply >= MAX_PLY - 2)
            return pos.inCheck() ? 0 : adjustEval(rawEval(), correctionValue(ss));
        // a repetition is within reach: we can do at least as well as a draw
        if (!plain && alpha < 0 && pos.upcomingRepetition(ply)) {
            alpha = drawScore();
            if (alpha >= beta)
                return alpha;
        }
        // mate distance pruning
        alpha = std::max(alpha, matedIn(ply));
        beta = std::min(beta, mateIn(ply + 1));
        if (alpha >= beta)
            return alpha;
    }

    const Color us = pos.side();
    const bool inCheck = pos.inCheck();
    const Move excluded = ss->excluded;
    // Sparse endings in the first iterations are searched full width: the trees are
    // tiny and quiet mating moves and zugzwangs must not be missed.
    const bool exact = plain || (rootDepth <= 6 && popcount(pos.pieces()) <= 5);
    (ss + 1)->excluded = MOVE_NONE;
    (ss + 1)->reduction = 0;
    (ss + 2)->killer = MOVE_NONE;
    (ss + 2)->cutoffCount = 0;
    ss->doubleExtensions = (ss - 1)->doubleExtensions;

    // transposition table
    const u64 key = ttKey();
    bool hit;
    TTEntry* tte = tt.probe(key, hit);
    const int ttScore = hit ? scoreFromTT(tte->score, ply, pos.halfmoveClock()) : VALUE_NONE;
    Move ttMove = rootNode ? rootMoves[0].move : hit ? Move(tte->move) : MOVE_NONE;
    if (ttMove && !rootNode && !pos.isLegal(ttMove))
        ttMove = MOVE_NONE;
    const int ttDepth = hit ? tte->depth() : -2;
    const int ttBound = hit ? tte->bound() : BOUND_NONE;
    const int ttEval = hit ? tte->eval : VALUE_NONE;
    const bool ttPv = excluded ? ss->ttPv : PvNode || (hit && tte->isPv());
    ss->ttPv = ttPv;
    const bool ttNoisy = ttMove && pos.isNoisy(ttMove);

    if (!PvNode && !plain && !excluded && hit && ttDepth >= depth && ttScore != VALUE_NONE &&
        boundAllows(ttBound, ttScore, beta) && pos.halfmoveClock() < 90 &&
        (!UseTtNodeType || cutNode == (ttScore >= beta) || depth > 5)) {
        if (ttMove && ttScore >= beta && !ttNoisy)
            updateQuietHistories(ss, ttMove, statBonus(depth), pos.attacksBy(~us));
        return ttScore;
    }

    // static evaluation
    int rawStatic = VALUE_NONE;
    int eval = VALUE_NONE;
    const int correction = inCheck ? 0 : correctionValue(ss);
    if (inCheck) {
        ss->staticEval = VALUE_NONE;
    } else if (excluded) {
        eval = ss->staticEval;
        rawStatic = ttEval;
    } else {
        rawStatic = ttEval != VALUE_NONE ? ttEval : rawEval();
        ss->staticEval = eval = adjustEval(rawStatic, correction);
        if (hit && ttScore != VALUE_NONE && !isDecisive(ttScore) && boundAllows(ttBound, ttScore, eval))
            eval = ttScore;
        if (!hit)
            tt.store(tte, key, MOVE_NONE, VALUE_NONE, rawStatic, -1, BOUND_NONE, ttPv);
    }

    bool improving = false;
    if (!inCheck) {
        if ((ss - 2)->staticEval != VALUE_NONE)
            improving = ss->staticEval > (ss - 2)->staticEval;
        else if ((ss - 4)->staticEval != VALUE_NONE)
            improving = ss->staticEval > (ss - 4)->staticEval;
        else
            improving = true;
    }
    const bool oppEvalKnown = !inCheck && (ss - 1)->staticEval != VALUE_NONE;
    const bool opponentWorsening = oppEvalKnown && ss->staticEval + (ss - 1)->staticEval > 2;

    // adjust the depth after a reduced search of this node
    if (oppEvalKnown && !excluded && !exact) {
        if ((ss - 1)->reduction >= 3 && !opponentWorsening)
            ++depth;
        else if ((ss - 1)->reduction >= 2 && depth >= 2 && ss->staticEval + (ss - 1)->staticEval > HindsightMargin)
            --depth;
    }

    // use the change of static eval to reorder the previous quiet move
    if (oppEvalKnown && !excluded && (ss - 1)->move && pos.state().captured == NO_PIECE &&
        (ss - 1)->move.type() != PROMOTION) {
        const int bonus = std::clamp(-EvalHistMult * (ss->staticEval + (ss - 1)->staticEval), -1500, 1500);
        updatePriorQuiet(ss, bonus);
    }

    // Attack maps of the opponent, needed for move ordering. Computed before the
    // pruning block only if a pruning term reads them (constant in release builds).
    const bool earlyThreats = RfpThreat != 0 || NmpThreat != 0;
    Threats enemy;
    if (earlyThreats)
        enemy = pos.threatsBy(~us);
    // one of our pieces is attacked by a cheaper one (false if not computed)
    const bool threatened = (((pos.pieces(us, KNIGHT) | pos.pieces(us, BISHOP)) & enemy.pawn) |
                             (pos.pieces(us, ROOK) & enemy.minor) | (pos.pieces(us, QUEEN) & enemy.rook)) != 0;

    if (!PvNode && !inCheck && !excluded && !exact) {
        // reverse futility pruning
        if (depth <= RfpDepth && eval >= beta && !(UseRfpTtPv && ttPv) &&
            eval - RfpMargin * depth + RfpImproving * improving - RfpWorsening * (depth == 1 && !opponentWorsening) -
                    std::abs(correction) * RfpCorr / 16 - RfpThreat * threatened >=
                beta &&
            !isDecisive(eval) && !isDecisive(beta))
            return (eval + beta) / 2;

        // razoring
        if (depth <= RazorDepth && eval + RazorMargin * depth + RazorBase < alpha) {
            const int v = qsearch<false>(alpha, alpha + 1, ss);
            if (v <= alpha)
                return v;
        }

        // null move pruning
        if (cutNode && (ss - 1)->move && eval >= beta &&
            !(UseNmpTtCheck && hit && ttBound == BOUND_UPPER && ttScore != VALUE_NONE && ttScore < beta) &&
            ss->staticEval >= beta - NmpMarginDepth * depth + NmpMarginBase + NmpThreat * threatened &&
            pos.hasNonPawnMaterial(us) &&
            !isDecisive(beta) && ply >= nmpMinPly) {
            const int R = NmpBaseR + depth / NmpDepthDiv + std::min((eval - beta) / NmpEvalDiv, NmpEvalMax);
            ss->move = MOVE_NONE;
            ss->piece = NO_PIECE;
            ss->cont = &hist->continuation[NO_PIECE][0];
            tt.prefetch(pos.key() ^ Zobrist::side);
            pos.doNullMove();
            if (useNet)
                evaluator.pushNull();
            int v = -search<false>(-beta, -beta + 1, depth - R, false, ss + 1);
            pos.undoNullMove();
            if (useNet)
                evaluator.pop();
            if (stopped)
                return 0;
            if (v >= beta) {
                if (v >= VALUE_MATE_IN_MAX)
                    v = beta;
                if (nmpMinPly || depth < 14)
                    return v;
                // verify at high depth with null move disabled for the near subtree
                nmpMinPly = ply + 3 * (depth - R) / 4;
                const int vv = search<false>(beta - 1, beta, depth - R, false, ss);
                nmpMinPly = 0;
                if (vv >= beta)
                    return v;
            }
        }
    }

    // a stored lower bound far above beta, from a nearly deep enough search
    if (UseTtProbcut && !PvNode && !excluded && !exact && hit && (ttBound & BOUND_LOWER) &&
        ttDepth >= depth - 4 && ttScore != VALUE_NONE && ttScore >= beta + TtProbcutMargin && !isDecisive(beta) &&
        !isDecisive(ttScore))
        return beta + TtProbcutMargin;

    // internal iterative reduction
    if (!rootNode && (PvNode || cutNode) && depth >= IirDepth && !ttMove && !excluded && !exact)
        --depth;
    else if (UseIirShallowTt && cutNode && depth >= IirDepth + 3 && ttDepth + 4 <= depth && !excluded && !exact)
        --depth;

    if (!earlyThreats)
        enemy = pos.threatsBy(~us);
    const Bitboard threats = enemy.all;
    ss->threats = threats;

    // ProbCut: a good capture that beats beta by a margin in a shallow search
    const int probBeta = beta + ProbcutMargin - ProbcutImproving * improving;
    if (!PvNode && !inCheck && !excluded && !exact && depth >= 5 && !isDecisive(beta) &&
        !(hit && ttDepth >= depth - 3 && ttScore != VALUE_NONE && ttScore < probBeta)) {
        MovePicker mp(pos, *hist, ttMove, probBeta - ss->staticEval);
        Move m;
        while ((m = mp.next())) {
            ss->move = m;
            ss->piece = pos.movedPiece(m);
            ss->cont = &hist->continuation[ss->piece][m.to()];
            tt.prefetch(ttKeyAfter(m));
            makeMove(m);
            ++nodeCount;
            int v = -qsearch<false>(-probBeta, -probBeta + 1, ss + 1);
            if (v >= probBeta)
                v = -search<false>(-probBeta, -probBeta + 1, depth - 4, !cutNode, ss + 1);
            unmakeMove();
            if (stopped)
                return 0;
            if (v >= probBeta) {
                tt.store(tte, key, m, scoreToTT(v, ply), rawStatic, depth - 3, BOUND_LOWER, ttPv);
                return isDecisive(v) ? v : v - (probBeta - beta);
            }
        }
    }

    PieceToHistory* contHist[6] = {(ss - 1)->cont, (ss - 2)->cont, (ss - 3)->cont,
                                   (ss - 4)->cont, (ss - 5)->cont, (ss - 6)->cont};
    MovePicker mp(pos, *hist, ttMove, contHist, ss->killer, enemy, *this);

    Move bestMove = MOVE_NONE;
    int bestScore = -VALUE_INFINITE;
    int moveCount = 0;
    Move quietsTried[64];
    Move noisyTried[32];
    int quietCount = 0, noisyCount = 0;

    Move m;
    while ((m = mp.next())) {
        if (m == excluded)
            continue;
        if (rootNode) {
            bool found = false;
            for (const auto& rm : rootMoves)
                found |= rm.move == m;
            if (!found)
                continue;
        }
        ++moveCount;

        const bool quiet = !pos.isNoisy(m);
        const bool givesCheck = pos.givesCheck(m);
        const Piece pc = pos.movedPiece(m);
        const PieceType victim = pos.capturedType(m);
        const int from = m.from(), to = m.to();
        const Bitboard unsafe = enemy.cheaper(typeOf(pc));
        const bool escapes = quiet && (unsafe & bit(from)) && !(unsafe & bit(to));
        const int histScore =
            quiet ? 2 * hist->butterfly[us][(threats >> from) & 1][(threats >> to) & 1][m.fromTo()] +
                        contHist[0]->t[pc][to] + contHist[1]->t[pc][to]
                  : hist->capture[pc][to][victim];

        int r = lmrTable[quiet][std::min(depth, 63)][std::min(moveCount, 63)];

        // shallow depth pruning
        if (!rootNode && !exact && bestScore > -VALUE_MATE_IN_MAX && pos.hasNonPawnMaterial(us)) {
            // late move pruning; checking moves are always searched
            if (quiet && !givesCheck &&
                moveCount >= (LmpBase + depth * depth * LmpQuad / 16) * (improving ? 100 : LmpNotImproving) / 100)
                continue;
            const int lmrDepth = std::max(0, depth - 1 - r / 1024 + (quiet ? histScore / 8192 : 0));
            if (quiet) {
                if (!givesCheck && !inCheck && lmrDepth <= 8) {
                    const int fv = ss->staticEval + FutBase + FutDepth * lmrDepth + histScore / FutHistDiv +
                                   FutImproving * improving + FutThreat * escapes;
                    if (fv <= alpha) {
                        if (bestScore < fv && !isDecisive(fv))
                            bestScore = fv;
                        continue;
                    }
                }
                if (lmrDepth <= 4 && !givesCheck && histScore < -HistPruneMargin * depth)
                    continue;
                if (lmrDepth <= 9 && !pos.seeGE(m, -SeeQuietQuad * lmrDepth * lmrDepth - SeeQuietLin * lmrDepth -
                                                       histScore * SeeQuietHist / 4096))
                    continue;
            } else {
                if (CaptHistPrune && !givesCheck && lmrDepth <= 4 && histScore < -CaptHistPrune * depth)
                    continue;
                if (!givesCheck && !inCheck && lmrDepth <= 5 && m.type() != PROMOTION &&
                    ss->staticEval + CaptFutBase + CaptFutDepth * lmrDepth + PieceValue[victim] + histScore / 16 <= alpha)
                    continue;
                if (depth <= 8 && mp.inBadNoisyStage() && !pos.seeGE(m, -SeeNoisy * depth - histScore / 64))
                    continue;
            }
        }

        // singular extension of the hash move
        int extension = 0;
        if (!rootNode && !plain && m == ttMove && !excluded && depth >= SingularDepth && ply < 2 * rootDepth &&
            ttDepth >= depth - 3 && (ttBound & BOUND_LOWER) && ttScore != VALUE_NONE && !isDecisive(ttScore)) {
            const int singularBeta = ttScore - depth * SingularMargin * (1 + (ttPv && !PvNode)) / 16;
            const int singularDepth = (depth - 1) / 2;
            ss->excluded = m;
            const int v = search<false>(singularBeta - 1, singularBeta, singularDepth, cutNode, ss);
            ss->excluded = MOVE_NONE;
            if (stopped)
                return 0;
            if (v < singularBeta) {
                extension = 1;
                if (!PvNode && v < singularBeta - DoubleMargin && ss->doubleExtensions <= 6) {
                    extension = 2 + (quiet && v < singularBeta - TripleMargin);
                    ++ss->doubleExtensions;
                }
            } else if (singularBeta >= beta && !isDecisive(singularBeta)) {
                return singularBeta;  // multicut
            } else if (ttScore >= beta) {
                extension = -2 + PvNode;
            } else if (cutNode) {
                extension = -1;
            } else if (UseNegExtFailLow && ttScore <= alpha) {
                extension = -1;
            }
        }

        // extend checks that do not lose material
        if (UseCheckExt && !extension && !plain && givesCheck && ply < 2 * rootDepth && pos.seeGE(m, 0))
            extension = 1;

        const u64 nodesBefore = nodeCount;
        tt.prefetch(ttKeyAfter(m));
        ss->move = m;
        ss->piece = pc;
        ss->cont = &hist->continuation[pc][to];
        makeMove(m);
        ++nodeCount;

        int newDepth = depth - 1 + extension;
        int score = 0;

        if (depth >= 2 && moveCount > 1 + rootNode && !exact) {
            r -= LmrPv * ttPv;
            r += LmrCutNode * cutNode;
            r += LmrAllNode * (!PvNode && !cutNode);
            r += LmrImproving * !improving;
            r -= LmrCheck * givesCheck;
            r -= LmrInCheck * inCheck;
            r += LmrTtNoisy * ttNoisy;
            r -= LmrKiller * (m == ss->killer);
            r += LmrCutoffs * ((ss + 1)->cutoffCount > 3);
            r -= quiet ? histScore / LmrQuietHist : histScore / LmrNoisyHist;
            r -= std::abs(correction) * LmrCorr;
            r -= LmrTtDepth * (hit && ttDepth >= depth);
            r += LmrTtFailLow * (ttPv && hit && ttScore != VALUE_NONE && ttScore <= alpha);
            r += LmrEvalBelow * (!inCheck && ss->staticEval + 200 < alpha);
            r -= LmrEscape * escapes;
            r += LmrUnsafe * (quiet && (unsafe & bit(to)));
            r += LmrOppWorsening * opponentWorsening;
            const int d = std::max(1, std::min(newDepth - r / 1024, newDepth + PvNode));
            ss->reduction = newDepth - d;
            score = -search<false>(-alpha - 1, -alpha, d, true, ss + 1);
            ss->reduction = 0;
            if (score > alpha && d < newDepth) {
                const bool deeper = score > bestScore + DeeperMargin + 2 * newDepth;
                const bool shallower = score < bestScore + ShallowerMargin;
                newDepth += deeper - shallower;
                if (newDepth > d)
                    score = -search<false>(-alpha - 1, -alpha, newDepth, !cutNode, ss + 1);
                if (quiet) {
                    const int bonus = score >= beta ? statBonus(depth) : score <= alpha ? -statMalus(depth) : 0;
                    updateContinuation(ss, pc, to, bonus, inCheck);
                }
            }
        } else if (!PvNode || moveCount > 1) {
            score = -search<false>(-alpha - 1, -alpha, newDepth - (!exact && r > 4096), !cutNode, ss + 1);
        }

        if (PvNode && (moveCount == 1 || score > alpha))
            score = -search<true>(-beta, -alpha, newDepth, false, ss + 1);

        unmakeMove();
        if (stopped)
            return 0;

        if (rootNode) {
            for (auto& rm : rootMoves) {
                if (rm.move != m)
                    continue;
                rm.nodes += nodeCount - nodesBefore;
                if (moveCount == 1 || score > alpha) {
                    rm.score = score;
                    rm.selDepth = selDepth;
                    rm.pv[0] = m;
                    const int len = std::min(pvLength[1], MAX_PLY - 1);
                    std::memcpy(&rm.pv[1], &pvTable[1][0], sizeof(Move) * len);
                    rm.pvLen = len + 1;
                }
                break;
            }
        }

        if (score > bestScore) {
            bestScore = score;
            if (score > alpha) {
                bestMove = m;
                if (PvNode)
                    updatePv(ply, m);
                if (score >= beta) {
                    ss->cutoffCount += 1;
                    break;
                }
                alpha = score;
                if (!rootNode && !exact && depth > 2 && depth < 12 && !isDecisive(score))
                    --depth;
            }
        }

        if (m != bestMove) {
            if (quiet && quietCount < 64)
                quietsTried[quietCount++] = m;
            else if (!quiet && noisyCount < 32)
                noisyTried[noisyCount++] = m;
        }
    }

    if (moveCount == 0)
        return excluded ? alpha : inCheck ? matedIn(ply) : 0;

    if (!plain && bestScore >= beta && !isDecisive(bestScore) && !isDecisive(beta) && !isDecisive(alpha))
        bestScore = (bestScore * depth + beta) / (depth + 1);

    if (bestMove) {
        const int bonus = statBonus(depth + (bestScore > beta + BonusBetaMargin));
        const int malus = statMalus(depth);
        if (!pos.isNoisy(bestMove)) {
            ss->killer = bestMove;
            updateQuietHistories(ss, bestMove, bonus, threats);
            for (int i = 0; i < quietCount; ++i)
                updateQuietHistories(ss, quietsTried[i], -malus, threats);
        } else {
            updateHistory(hist->capture[pos.movedPiece(bestMove)][bestMove.to()][pos.capturedType(bestMove)], bonus);
        }
        for (int i = 0; i < noisyCount; ++i) {
            const Move n = noisyTried[i];
            updateHistory(hist->capture[pos.movedPiece(n)][n.to()][pos.capturedType(n)], -malus);
        }
    } else if (!rootNode && (ss - 1)->move && pos.state().captured == NO_PIECE &&
               (ss - 1)->move.type() != PROMOTION) {
        // every move failed low: the opponent's last quiet move was good
        const Move prev = (ss - 1)->move;
        const int bonus = statBonus(depth);
        updatePriorQuiet(ss, bonus / 2);
        const Piece prevPc = (ss - 1)->piece;
        if ((ss - 2)->move)
            updateHistory((ss - 2)->cont->t[prevPc][prev.to()], bonus / 2);
        if ((ss - 3)->move)
            updateHistory((ss - 3)->cont->t[prevPc][prev.to()], bonus / 4);
    }

    if (!excluded)
        tt.store(tte, key, bestMove, scoreToTT(bestScore, ply), rawStatic, depth,
                 bestScore >= beta ? BOUND_LOWER : PvNode && bestMove ? BOUND_EXACT : BOUND_UPPER, ttPv);

    if (!inCheck && !excluded && !(bestMove && pos.isNoisy(bestMove)) &&
        !(bestScore >= beta && bestScore <= ss->staticEval) && !(!bestMove && bestScore >= ss->staticEval) &&
        !isDecisive(bestScore))
        updateCorrections(ss, bestScore - ss->staticEval, depth);

    return bestScore;
}

template <bool PvNode>
int Searcher::qsearch(int alpha, int beta, Stack* ss) {
    const int ply = ss->ply;
    if (PvNode)
        pvLength[ply] = 0;
    if (shouldStop())
        return 0;
    if (PvNode && selDepth < ply + 1)
        selDepth = ply + 1;
    if (pos.isDraw(ply))
        return drawScore();
    if (!plain && alpha < 0 && pos.upcomingRepetition(ply)) {
        alpha = drawScore();
        if (alpha >= beta)
            return alpha;
    }

    const bool inCheck = pos.inCheck();
    if (ply >= MAX_PLY - 2)
        return inCheck ? 0 : adjustEval(rawEval(), correctionValue(ss));

    const u64 key = ttKey();
    bool hit;
    TTEntry* tte = tt.probe(key, hit);
    const int ttScore = hit ? scoreFromTT(tte->score, ply, pos.halfmoveClock()) : VALUE_NONE;
    const int ttBound = hit ? tte->bound() : BOUND_NONE;
    const int ttEval = hit ? tte->eval : VALUE_NONE;
    const Move ttMove = hit ? Move(tte->move) : MOVE_NONE;
    const bool ttPv = PvNode || (hit && tte->isPv());

    if (!PvNode && !plain && hit && ttScore != VALUE_NONE && boundAllows(ttBound, ttScore, beta))
        return ttScore;

    int rawStatic = VALUE_NONE;
    int bestScore;
    int futilityBase = -VALUE_INFINITE;
    if (inCheck) {
        ss->staticEval = VALUE_NONE;
        bestScore = -VALUE_INFINITE;
    } else {
        rawStatic = ttEval != VALUE_NONE ? ttEval : rawEval();
        ss->staticEval = bestScore = plain ? rawStatic : adjustEval(rawStatic, correctionValue(ss));
        if (!plain && hit && ttScore != VALUE_NONE && !isDecisive(ttScore) && boundAllows(ttBound, ttScore, bestScore))
            bestScore = ttScore;
        if (bestScore >= beta) {
            if (!pos.hasLegalMove())
                return 0;  // stalemate
            if (!plain && !isDecisive(bestScore))
                bestScore = (bestScore + beta) / 2;
            if (!hit)
                tt.store(tte, key, MOVE_NONE, scoreToTT(bestScore, ply), rawStatic, -1, BOUND_LOWER, false);
            return bestScore;
        }
        alpha = std::max(alpha, bestScore);
        futilityBase = ss->staticEval + QsFutility;
    }

    PieceToHistory* contHist[6] = {(ss - 1)->cont, (ss - 2)->cont, (ss - 3)->cont,
                                   (ss - 4)->cont, (ss - 5)->cont, (ss - 6)->cont};
    MovePicker mp(pos, *hist, ttMove, contHist);

    Move bestMove = MOVE_NONE;
    int moveCount = 0;
    const int prevTo = (ss - 1)->move ? (ss - 1)->move.to() : SQ_NONE;

    Move m;
    while ((m = mp.next())) {
        ++moveCount;
        if (!plain && bestScore > -VALUE_MATE_IN_MAX) {
            if (!inCheck) {
                if (m.to() != prevTo && futilityBase > -VALUE_MATE_IN_MAX && m.type() != PROMOTION &&
                    !pos.givesCheck(m)) {
                    if (moveCount > QsMoveCount)
                        continue;
                    const int fv = futilityBase + PieceValue[pos.capturedType(m)];
                    if (fv <= alpha) {
                        bestScore = std::max(bestScore, fv);
                        continue;
                    }
                    if (futilityBase <= alpha && !pos.seeGE(m, 1)) {
                        bestScore = std::max(bestScore, futilityBase);
                        continue;
                    }
                }
                if (!pos.seeGE(m, -QsSee))
                    continue;
            } else {
                if (!pos.isCapture(m) && moveCount > 2)
                    continue;
                if (!pos.seeGE(m, -QsSee))
                    continue;
            }
        }

        tt.prefetch(ttKeyAfter(m));
        ss->move = m;
        ss->piece = pos.movedPiece(m);
        ss->cont = &hist->continuation[ss->piece][m.to()];
        makeMove(m);
        ++nodeCount;
        const int score = -qsearch<PvNode>(-beta, -alpha, ss + 1);
        unmakeMove();
        if (stopped)
            return 0;

        if (score > bestScore) {
            bestScore = score;
            if (score > alpha) {
                bestMove = m;
                if (PvNode)
                    updatePv(ply, m);
                if (score >= beta)
                    break;
                alpha = score;
            }
        }
    }

    if (moveCount == 0) {
        if (inCheck)
            return matedIn(ply);
        if (!pos.hasLegalMove())
            return 0;  // stalemate
    }

    if (!plain && bestScore >= beta && !isDecisive(bestScore) && !isDecisive(beta))
        bestScore = (bestScore + beta) / 2;

    tt.store(tte, key, bestMove, scoreToTT(bestScore, ply), rawStatic, 0,
             bestScore >= beta ? BOUND_LOWER : BOUND_UPPER, ttPv);
    return bestScore;
}

void Searcher::printInfo(int depth) {
    const RootMove& rm = rootMoves[0];
    const int score = rm.score != -VALUE_INFINITE ? rm.score : rm.prevScore;
    std::ostringstream out;
    out << "info depth " << depth << " seldepth " << std::max(rm.selDepth, 1);
    if (isDecisive(score)) {
        const int mate = score > 0 ? (VALUE_MATE - score + 1) / 2 : -(VALUE_MATE + score) / 2;
        out << " score mate " << mate;
    } else {
        out << " score cp " << score;
    }
    const i64 t = elapsedMs();
    out << " nodes " << nodeCount << " nps " << nodeCount * 1000 / u64(std::max<i64>(t, 1)) << " hashfull "
        << tt.hashfull() << " time " << t << " pv";
    for (int i = 0; i < std::max(rm.pvLen, 1); ++i)
        out << ' ' << moveToUci(rm.pvLen ? rm.pv[i] : rm.move);
    output(out.str());
}

SearchResult Searcher::run(const Position& root, const SearchLimits& lim, const std::atomic<bool>* stop) {
    pos = root;
    limits = lim;
    stopFlag = stop;
    stopped = false;
    nodeCount = 0;
    nmpMinPly = 0;
    rootDepth = 0;
    pollCountdown = 1024;
    tt.newSearch();
    useNet = useNnue && (network || nnue::loaded());
    if (useNet) {
        evaluator.setNetwork(network);
        evaluator.reset(pos);
    }

    MoveList legal;
    generate<ALL_MOVES>(pos, legal);
    rootMoves.clear();
    for (const Move m : legal) {
        bool wanted = limits.searchMoves.empty();
        for (const Move s : limits.searchMoves)
            wanted |= s == m;
        if (wanted) {
            RootMove rm;
            rm.move = m;
            rm.pv[0] = m;
            rm.pvLen = 1;
            rootMoves.push_back(rm);
        }
    }

    SearchResult result;
    if (rootMoves.empty()) {
        if (output)
            output(pos.inCheck() ? "info depth 0 score mate 0" : "info depth 0 score cp 0");
        return result;
    }
    setupTime();

    Stack stack[MAX_PLY + 12];
    std::memset(static_cast<void*>(stack), 0, sizeof(stack));
    Stack* ss = stack + 8;
    for (int i = -8; i < MAX_PLY + 4; ++i) {
        Stack& s = ss[i];
        s.move = MOVE_NONE;
        s.excluded = MOVE_NONE;
        s.killer = MOVE_NONE;
        s.piece = NO_PIECE;
        s.cont = &hist->continuation[NO_PIECE][0];
        s.staticEval = VALUE_NONE;
        s.threats = 0;
        s.ply = i;
    }
    pvLength[0] = 0;

    const int maxDepth = limits.depth > 0 ? std::min(limits.depth, MAX_PLY - 8) : MAX_PLY - 8;
    int avgScore = VALUE_NONE;
    int stability = 0;
    Move previousBest = MOVE_NONE;
    int lastPrintedDepth = 0;

    for (rootDepth = 1; rootDepth <= maxDepth; ++rootDepth) {
        for (auto& rm : rootMoves)
            rm.prevScore = rm.score != -VALUE_INFINITE ? rm.score : rm.prevScore;
        selDepth = 0;
        int delta = AspDelta;
        int alpha = -VALUE_INFINITE, beta = VALUE_INFINITE;
        const int prev = rootMoves[0].prevScore;
        if (!plain && rootDepth >= 4 && prev != -VALUE_INFINITE) {
            delta = AspDelta - 2 + prev * prev / 15000;
            alpha = std::max(prev - delta, -VALUE_INFINITE);
            beta = std::min(prev + delta, VALUE_INFINITE);
        }

        int failHighs = 0;
        for (;;) {
            for (auto& rm : rootMoves)
                rm.score = -VALUE_INFINITE;
            const int v = search<true>(alpha, beta, std::max(1, rootDepth - failHighs), false, ss);
            std::stable_sort(rootMoves.begin(), rootMoves.end(),
                             [](const RootMove& a, const RootMove& b) { return a.score > b.score; });
            if (stopped)
                break;
            if (v <= alpha) {
                beta = (alpha + beta) / 2;
                alpha = std::max(v - delta, -VALUE_INFINITE);
                failHighs = 0;
            } else if (v >= beta) {
                beta = std::min(v + delta, VALUE_INFINITE);
                failHighs = std::min(failHighs + 1, 3);
            } else {
                break;
            }
            delta += delta * AspGrowth / 100;
        }

        if (stopped)
            break;

        const int score = rootMoves[0].score;
        result.depth = rootDepth;
        if (output) {
            printInfo(rootDepth);
            lastPrintedDepth = rootDepth;
        }

        if (limits.softNodes && nodeCount >= limits.softNodes)
            break;
        if (limits.mate > 0 && score >= mateIn(2 * limits.mate))
            break;

        if (rootMoves[0].move == previousBest)
            stability = std::min(stability + 1, 4);
        else
            stability = 0;
        previousBest = rootMoves[0].move;

        if (limits.useClock && !limits.infinite) {
            if (rootMoves.size() == 1 && rootDepth >= 1)
                break;  // forced move
            if (isDecisive(score) && rootDepth >= 2 * (VALUE_MATE - std::abs(score)) + 8)
                break;
            if (rootDepth >= 5) {
                static const double stabilityScale[5] = {1.9, 1.3, 1.05, 0.9, 0.8};
                const double nodeFraction = double(rootMoves[0].nodes) / double(std::max<u64>(nodeCount, 1));
                const double nodeScale = (TmNodeBase / 100.0 - nodeFraction) * (TmNodeMult / 100.0);
                const double scoreScale =
                    avgScore == VALUE_NONE ? 1.0 : std::clamp(1.0 + (avgScore - score) / 100.0, 0.85, 1.6);
                if (double(elapsedMs()) > double(softTime) * stabilityScale[stability] * nodeScale * scoreScale)
                    break;
            }
        }
        avgScore = avgScore == VALUE_NONE ? score : (avgScore + score) / 2;
    }

    const RootMove& best = rootMoves[0];
    result.best = best.move;
    result.ponder = best.pvLen > 1 ? best.pv[1] : MOVE_NONE;
    result.score = best.score != -VALUE_INFINITE ? best.score : best.prevScore;
    result.nodes = nodeCount;
    if (output && stopped && best.score != -VALUE_INFINITE && lastPrintedDepth < rootDepth)
        printInfo(rootDepth);
    return result;
}
