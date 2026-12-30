// Tidewater - search: iterative deepening, aspiration windows, PVS, quiescence,
// staged move ordering, null move, LMR, pruning, singular extensions, histories.
#include "search.h"
#include "eval.h"
#include "nnue.h"
#include "tt.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

SearchOptions SearchOpts;
int DisableMask = 0;

// Tunable search parameters (hidden UCI options "T_<name>") for experiments
TunableParam Tunables[] = {
    {"RfpMargin", 80}, {"RfpImproving", 70}, {"RazorMul", 220}, {"RazorBase", 100},
    {"NmpBase", 4}, {"NmpDiv", 3}, {"NmpEvalDiv", 200}, {"ProbcutMargin", 200},
    {"FutBase", 100}, {"FutMul", 110}, {"HistPrune", 2500}, {"SeeQuiet", 25},
    {"SeeNoisy", 90}, {"SeMargin", 32}, {"CheckExt", 1}, {"LmrHistDiv", 8000},
    {"AspDelta", 12}, {"LmrBase", 80}, {"LmrDiv", 220}, {"TmSoftDiv", 32},
    {"TmIncPct", 80}, {"TmHardPct", 32}, {"TmHardMul", 45},
};
const int NumTunables = sizeof(Tunables) / sizeof(Tunables[0]);  // debug: bit flags switching off selectivity (see search.h)
std::atomic<bool> StopRequested{false};
std::atomic<bool> PonderOrInfinite{false};

void uci_send(const std::string& s);

namespace {

int LMRTable[2][64][64];  // [quiet][depth][moveCount]
int LMPLimit[2][16];      // [improving][depth]

constexpr int HIST_MAX = 16384;
constexpr int CORR_SIZE = 16384;
constexpr int CORR_GRAIN = 256;
constexpr int CORR_MAX = 64 * CORR_GRAIN;

inline void hist_update(int16_t& h, int bonus) {
    int b = std::clamp(bonus, -HIST_MAX, HIST_MAX);
    h += int16_t(b - h * std::abs(b) / HIST_MAX);
}

struct Stack {
    Move currentMove;
    Move excluded;
    Move killers[2];
    int staticEval;
    int moveCount;
    int16_t (*contHist)[64];
    bool inCheck;
    int doubleExt;
};

struct Searcher;

struct Searcher {
    Position pos;
    SearchLimits limits;
    Clock::time_point start;
    int64_t softMs = 0, hardMs = 0;
    bool timeLimited = false;
    uint64_t nodes = 0;
    int seldepth = 0;
    bool stopped = false;
    int rootDepth = 0;
    int nmpMinPly = 0;
    Move rootBest = MOVE_NONE;
    int rootScore = 0;
    int rootBestDepth = 0;
    Move pv[MAX_PLY + 4][MAX_PLY + 4];
    int pvLen[MAX_PLY + 4];
    Move lastPv[MAX_PLY + 4];
    int lastPvLen = 0;
    Stack stackBuf[MAX_PLY + 10];
    uint64_t rootMoveNodes[4096];

    int16_t mainHist[2][64][64];
    int16_t captHist[12][64][7];
    int16_t contHist[13][64][12][64];
    Move counter[13][64];
    int16_t pawnCorr[2][CORR_SIZE];
    int16_t npCorr[2][2][CORR_SIZE];
    NNUE::Accumulator accStack[MAX_PLY + 10];
    NNUE::DirtyPiece dirtyStack[MAX_PLY + 10];

    // make/unmake wrappers keeping the NNUE accumulator stack in sync (lazy updates)
    inline void make(Move m, int ply) {
        if (UseNNUE) {
            NNUE::DirtyPiece& dp = dirtyStack[ply + 1];
            NNUE::dirty_for_move(pos, m, dp);
            accStack[ply + 1].computed[WHITE] = accStack[ply + 1].computed[BLACK] = false;
            pos.make_move(m);
            // a king crossing an input-bucket boundary rebuilds that perspective now (rare)
            if (dp.refresh[WHITE]) NNUE::refresh_persp(accStack[ply + 1], pos, WHITE);
            if (dp.refresh[BLACK]) NNUE::refresh_persp(accStack[ply + 1], pos, BLACK);
            return;
        }
        pos.make_move(m);
    }
    inline void make_null(int ply) {
        if (UseNNUE) {
            dirtyStack[ply + 1].n = 0;
            dirtyStack[ply + 1].refresh[WHITE] = dirtyStack[ply + 1].refresh[BLACK] = false;
            accStack[ply + 1].computed[WHITE] = accStack[ply + 1].computed[BLACK] = false;
        }
        pos.make_null();
    }
    int static_eval(int ply) {
        if (!UseNNUE) return evaluate(pos);
        // lazy: from the nearest computed ancestor, apply the moves since (no bucket change in between,
        // since a bucket change marks its ply computed)
        for (Color c : {WHITE, BLACK}) {
            int q = ply;
            while (q > 0 && !accStack[q].computed[c]) q--;
            if (!accStack[q].computed[c]) NNUE::refresh_persp(accStack[q], pos, c);  // only reachable at q == 0
            for (int i = q + 1; i <= ply; i++) NNUE::update_persp(accStack[i - 1], accStack[i], dirtyStack[i], c, pos);
        }
        return finalize_eval(pos, NNUE::output(accStack[ply], pos.stm, popcount(pos.pieces())));
    }

    void clear_history() {
        std::memset(mainHist, 0, sizeof(mainHist));
        std::memset(captHist, 0, sizeof(captHist));
        std::memset(contHist, 0, sizeof(contHist));
        std::memset(counter, 0, sizeof(counter));
        std::memset(pawnCorr, 0, sizeof(pawnCorr));
        std::memset(npCorr, 0, sizeof(npCorr));
    }

    int64_t elapsed() const {
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
    }

    void check_stop() {
        if (StopRequested.load(std::memory_order_relaxed)) stopped = true;
        if (timeLimited && elapsed() >= hardMs) stopped = true;
    }

    inline void count_node() {
        nodes++;
        if (limits.nodes && nodes >= limits.nodes) stopped = true;
        if ((nodes & 1023) == 0) check_stop();
    }

    Key np_key(Color c) const {
        // hash of non-pawn piece placement for colour c
        Key k = 0;
        for (int pt = KNIGHT; pt <= KING; pt++) {
            Bitboard b = pos.pieces(c, PieceType(pt));
            while (b) {
                int s = pop_lsb(b);
                k ^= Zobrist::psq[make_piece(c, PieceType(pt))][s];
            }
        }
        return k;
    }

    int corrected_eval(int raw) {
        int c = pos.stm;
        int corr = pawnCorr[c][pos.st->pawnKey % CORR_SIZE];
        int v = raw + corr / CORR_GRAIN;
        return std::clamp(v, VALUE_MATED_IN_MAX + 1, VALUE_MATE_IN_MAX - 1);
    }

    void update_corr(int raw, int searchScore, int depth) {
        int c = pos.stm;
        int diff = (searchScore - raw) * CORR_GRAIN;
        int w = std::min(depth + 1, 16);
        int16_t& e = pawnCorr[c][pos.st->pawnKey % CORR_SIZE];
        int nv = (e * (256 - w) + diff * w) / 256;
        e = int16_t(std::clamp(nv, -CORR_MAX, CORR_MAX));
    }

    int quiet_score(Stack* ss, Move m) const {
        Piece pc = pos.piece_on(from_sq(m));
        int to = to_sq(m);
        return mainHist[pos.stm][from_sq(m)][to] + (ss - 1)->contHist[pc][to] + (ss - 2)->contHist[pc][to] +
               (ss - 4)->contHist[pc][to] / 2;
    }

    int capture_score(Move m) const {
        Piece pc = pos.piece_on(from_sq(m));
        PieceType cap = is_ep(m) ? PAWN : (pos.piece_on(to_sq(m)) == NO_PIECE ? NO_PT : type_of(pos.piece_on(to_sq(m))));
        return captHist[pc][to_sq(m)][cap];
    }

    template <bool PV>
    int search(int alpha, int beta, int depth, int ply, bool cutNode);
    template <bool PV>
    int qsearch(int alpha, int beta, int ply);
    void iterate();
    void report(int depth, int score, bool final);
    void update_quiet_histories(Stack* ss, Move best, int bonus, Move* quiets, int nq);
};


// ---------------------------------------------------------------- move picker
enum Stage {
    ST_TT, ST_GEN_NOISY, ST_GOOD_NOISY, ST_KILLER1, ST_KILLER2, ST_COUNTER, ST_GEN_QUIET, ST_QUIET, ST_BAD_NOISY, ST_DONE,
    ST_QS_TT, ST_QS_GEN, ST_QS_NOISY
};

const int MVV[7] = {100, 320, 330, 500, 950, 0, 950};

struct MovePicker {
    Searcher& s;
    const Position& pos;
    Stack* ss;
    Move ttMove, killer1, killer2, counterMove;
    int stage;
    MoveList list;
    int cur = 0;
    Move bad[MAX_MOVES];
    int nbad = 0, badCur = 0;

    MovePicker(Searcher& se, Stack* st, Move tt, bool qs)
        : s(se), pos(se.pos), ss(st), ttMove(tt) {
        killer1 = ss->killers[0];
        killer2 = ss->killers[1];
        Move prev = (ss - 1)->currentMove;
        counterMove = (prev != MOVE_NONE && prev != MOVE_NULL) ? s.counter[pos.piece_on(to_sq(prev))][to_sq(prev)] : MOVE_NONE;
        if (qs && !pos.in_check()) {
            stage = ST_QS_TT;
            if (ttMove && !is_noisy(ttMove)) ttMove = MOVE_NONE;
        } else {
            stage = ST_TT;
        }
        if (ttMove && !pos.is_pseudo_legal(ttMove)) ttMove = MOVE_NONE;
    }

    void score_noisy() {
        for (int i = cur; i < list.size; i++) {
            Move m = list.moves[i].move;
            PieceType cap = is_ep(m) ? PAWN : (pos.piece_on(to_sq(m)) == NO_PIECE ? NO_PT : type_of(pos.piece_on(to_sq(m))));
            int v = cap == NO_PT ? 0 : MVV[cap];
            if (is_promo(m)) v += MVV[promo_type(m)];
            list.moves[i].score = v * 16 + s.capture_score(m) / 8;
        }
    }

    void score_quiet() {
        for (int i = cur; i < list.size; i++) list.moves[i].score = s.quiet_score(ss, list.moves[i].move);
    }

    Move pick_best() {
        int best = cur;
        for (int i = cur + 1; i < list.size; i++)
            if (list.moves[i].score > list.moves[best].score) best = i;
        std::swap(list.moves[cur], list.moves[best]);
        return list.moves[cur++].move;
    }

    void sort_rest() {  // insertion sort descending from cur
        for (int i = cur + 1; i < list.size; i++) {
            ExtMove x = list.moves[i];
            int j = i - 1;
            while (j >= cur && list.moves[j].score < x.score) { list.moves[j + 1] = list.moves[j]; j--; }
            list.moves[j + 1] = x;
        }
    }

    Move next(bool skipQuiets) {
        for (;;) {
            switch (stage) {
                case ST_TT:
                    stage = ST_GEN_NOISY;
                    if (ttMove) return ttMove;
                    break;
                case ST_GEN_NOISY:
                    list.size = 0; cur = 0;
                    generate<GEN_NOISY>(pos, list);
                    score_noisy();
                    stage = ST_GOOD_NOISY;
                    break;
                case ST_GOOD_NOISY:
                    while (cur < list.size) {
                        Move m = pick_best();
                        if (m == ttMove) continue;
                        if (!pos.see_ge(m, -list.moves[cur - 1].score / 64 + 0)) { bad[nbad++] = m; continue; }
                        return m;
                    }
                    stage = ST_KILLER1;
                    break;
                case ST_KILLER1:
                    stage = ST_KILLER2;
                    if (!skipQuiets && killer1 && killer1 != ttMove && !is_noisy(killer1) && pos.is_pseudo_legal(killer1)) return killer1;
                    break;
                case ST_KILLER2:
                    stage = ST_COUNTER;
                    if (!skipQuiets && killer2 && killer2 != ttMove && killer2 != killer1 && !is_noisy(killer2) && pos.is_pseudo_legal(killer2)) return killer2;
                    break;
                case ST_COUNTER:
                    stage = ST_GEN_QUIET;
                    if (!skipQuiets && counterMove && counterMove != ttMove && counterMove != killer1 && counterMove != killer2 &&
                        !is_noisy(counterMove) && pos.is_pseudo_legal(counterMove))
                        return counterMove;
                    break;
                case ST_GEN_QUIET:
                    if (skipQuiets) { stage = ST_BAD_NOISY; break; }
                    list.size = 0; cur = 0;
                    generate<GEN_QUIET>(pos, list);
                    score_quiet();
                    sort_rest();
                    stage = ST_QUIET;
                    break;
                case ST_QUIET:
                    while (!skipQuiets && cur < list.size) {
                        Move m = list.moves[cur++].move;
                        if (m == ttMove || m == killer1 || m == killer2 || m == counterMove) continue;
                        return m;
                    }
                    stage = ST_BAD_NOISY;
                    break;
                case ST_BAD_NOISY:
                    while (badCur < nbad) {
                        Move m = bad[badCur++];
                        if (m == ttMove) continue;
                        return m;
                    }
                    stage = ST_DONE;
                    break;
                case ST_DONE:
                    return MOVE_NONE;
                case ST_QS_TT:
                    stage = ST_QS_GEN;
                    if (ttMove) return ttMove;
                    break;
                case ST_QS_GEN:
                    list.size = 0; cur = 0;
                    generate<GEN_NOISY>(pos, list);
                    score_noisy();
                    stage = ST_QS_NOISY;
                    break;
                case ST_QS_NOISY:
                    while (cur < list.size) {
                        Move m = pick_best();
                        if (m == ttMove) continue;
                        return m;
                    }
                    stage = ST_DONE;
                    break;
            }
        }
    }
};

bool has_legal_move(const Position& pos) {
    MoveList l;
    generate_legal(pos, l);
    return l.size > 0;
}

// ---------------------------------------------------------------- search
template <bool PV>
int Searcher::qsearch(int alpha, int beta, int ply) {
    Stack* ss = &stackBuf[ply + 4];
    if (PV) pvLen[ply] = 0;
    count_node();
    if (stopped) return 0;
    if (PV && ply > seldepth) seldepth = ply;
    bool inCheck = pos.in_check();
    if (pos.is_repetition(ply) || pos.insufficient_material()) return VALUE_DRAW;
    if (pos.rule50() >= 100) return (inCheck && !has_legal_move(pos)) ? mated_in(ply) : VALUE_DRAW;
    if (ply >= MAX_PLY - 4) return inCheck ? VALUE_DRAW : static_eval(ply);

    bool found;
    TTEntry* tte = TT.probe(pos.key(), found);
    int ttScore = found ? score_from_tt(tte->score, ply) : VALUE_NONE;
    Bound ttBound = found ? tte->bound() : BOUND_NONE;
    Move ttMove = found ? tte->move : MOVE_NONE;
    if (!PV && found && ttScore != VALUE_NONE && pos.rule50() < 90 &&
        (ttBound & (ttScore >= beta ? BOUND_LOWER : BOUND_UPPER)))
        return ttScore;

    int bestScore, rawEval = VALUE_NONE, standPat = -VALUE_INF;
    if (inCheck) {
        bestScore = -VALUE_INF;
    } else {
        rawEval = (found && tte->eval != VALUE_NONE) ? tte->eval : static_eval(ply);
        standPat = corrected_eval(rawEval);
        if (found && ttScore != VALUE_NONE && (ttBound & (ttScore > standPat ? BOUND_LOWER : BOUND_UPPER)))
            standPat = ttScore;
        if (standPat >= beta) {
            if (!found) TT.store(tte, pos.key(), score_to_tt(standPat, ply), rawEval, BOUND_LOWER, 0, MOVE_NONE, false);
            return standPat;
        }
        if (standPat > alpha) alpha = standPat;
        bestScore = standPat;
    }

    MovePicker mp(*this, ss, ttMove, true);
    int moveCount = 0;
    Move bestMove = MOVE_NONE;
    Move m;
    while ((m = mp.next(false)) != MOVE_NONE) {
        TT.prefetch(pos.key_after(m));
        if (!pos.is_legal(m)) continue;
        moveCount++;
        if (!inCheck) {
            if (!(DisableMask & DIS_QSFUT) && !is_promo(m) && !pos.gives_check(m)) {
                PieceType cap = is_ep(m) ? PAWN : type_of(pos.piece_on(to_sq(m)));
                int futility = standPat + 180 + PieceValueSEE[cap];
                if (futility <= alpha) {
                    bestScore = std::max(bestScore, futility);
                    continue;
                }
            }
            if (!pos.see_ge(m, 0)) continue;
        } else if (bestScore > VALUE_MATED_IN_MAX && moveCount > 3 && !is_noisy(m)) {
            // keep evasions: only skip late quiet evasions once a non-losing reply exists
            if (!pos.see_ge(m, 0)) continue;
        }
        Piece pc = pos.piece_on(from_sq(m));
        ss->currentMove = m;
        ss->contHist = contHist[pc][to_sq(m)];
        make(m, ply);
        int score = -qsearch<PV>(-beta, -alpha, ply + 1);
        pos.unmake_move(m);
        if (stopped) return 0;
        if (score > bestScore) {
            bestScore = score;
            if (score > alpha) {
                bestMove = m;
                if (PV) {
                    pv[ply][0] = m;
                    std::memcpy(&pv[ply][1], pv[ply + 1], sizeof(Move) * pvLen[ply + 1]);
                    pvLen[ply] = pvLen[ply + 1] + 1;
                }
                if (score >= beta) break;
                alpha = score;
            }
        }
    }
    if (inCheck && moveCount == 0) return mated_in(ply);
    Bound b = bestScore >= beta ? BOUND_LOWER : BOUND_UPPER;
    TT.store(tte, pos.key(), score_to_tt(bestScore, ply), rawEval, b, 0, bestMove, false);
    return bestScore;
}

void Searcher::update_quiet_histories(Stack* ss, Move best, int bonus, Move* quiets, int nq) {
    Color c = pos.stm;
    auto upd = [&](Move m, int b) {
        Piece pc = pos.piece_on(from_sq(m));
        int to = to_sq(m);
        hist_update(mainHist[c][from_sq(m)][to], b);
        hist_update((ss - 1)->contHist[pc][to], b);
        hist_update((ss - 2)->contHist[pc][to], b);
        hist_update((ss - 4)->contHist[pc][to], b / 2);
    };
    upd(best, bonus);
    for (int i = 0; i < nq; i++) upd(quiets[i], -bonus);
    if (ss->killers[0] != best) {
        ss->killers[1] = ss->killers[0];
        ss->killers[0] = best;
    }
    Move prev = (ss - 1)->currentMove;
    if (prev != MOVE_NONE && prev != MOVE_NULL) counter[pos.piece_on(to_sq(prev))][to_sq(prev)] = best;
}

template <bool PV>
int Searcher::search(int alpha, int beta, int depth, int ply, bool cutNode) {
    Stack* ss = &stackBuf[ply + 4];
    const bool root = ply == 0;
    if (PV) pvLen[ply] = 0;
    if (depth <= 0) return qsearch<PV>(alpha, beta, ply);
    count_node();
    if (stopped) return 0;
    if (PV && ply > seldepth) seldepth = ply;
    bool inCheck = pos.in_check();

    if (!root) {
        if (pos.is_repetition(ply) || pos.insufficient_material()) return VALUE_DRAW;
        if (pos.rule50() >= 100) return (inCheck && !has_legal_move(pos)) ? mated_in(ply) : VALUE_DRAW;
        if (ply >= MAX_PLY - 4) return inCheck ? VALUE_DRAW : static_eval(ply);
        alpha = std::max(alpha, mated_in(ply));
        beta = std::min(beta, mate_in(ply + 1));
        if (alpha >= beta) return alpha;
    }

    Move excluded = ss->excluded;
    bool found = false;
    TTEntry* tte = nullptr;
    if (!excluded) tte = TT.probe(pos.key(), found);
    int ttScore = found ? score_from_tt(tte->score, ply) : VALUE_NONE;
    Bound ttBound = found ? tte->bound() : BOUND_NONE;
    int ttDepth = found ? tte->depth() : -99;
    Move ttMove = root ? rootBest : (found ? tte->move : MOVE_NONE);
    if (ttMove && !pos.is_pseudo_legal(ttMove)) ttMove = MOVE_NONE;

    if (!PV && found && ttDepth >= depth && ttScore != VALUE_NONE && pos.rule50() < 90 &&
        (ttBound & (ttScore >= beta ? BOUND_LOWER : BOUND_UPPER))) {
        if (ttMove && ttScore >= beta && !is_noisy(ttMove) && pos.is_legal(ttMove)) {
            int bonus = std::min(150 * depth - 50, 1500);
            Piece pc = pos.piece_on(from_sq(ttMove));
            hist_update(mainHist[pos.stm][from_sq(ttMove)][to_sq(ttMove)], bonus);
            hist_update((ss - 1)->contHist[pc][to_sq(ttMove)], bonus);
        }
        return ttScore;
    }

    ss->inCheck = inCheck;
    (ss + 1)->killers[0] = (ss + 1)->killers[1] = MOVE_NONE;
    (ss + 1)->excluded = MOVE_NONE;
    ss->doubleExt = root ? 0 : (ss - 1)->doubleExt;
    int rawEval = VALUE_NONE, eval = VALUE_NONE;
    bool improving = false;
    if (inCheck) {
        ss->staticEval = VALUE_NONE;
    } else {
        if (excluded) {
            eval = ss->staticEval;
            rawEval = eval;
        } else {
            rawEval = (found && tte->eval != VALUE_NONE) ? tte->eval : static_eval(ply);
            ss->staticEval = eval = corrected_eval(rawEval);
            if (found && ttScore != VALUE_NONE && (ttBound & (ttScore > eval ? BOUND_LOWER : BOUND_UPPER)))
                eval = ttScore;
        }
        if (ply >= 2 && (ss - 2)->staticEval != VALUE_NONE) improving = ss->staticEval > (ss - 2)->staticEval;
        else if (ply >= 4 && (ss - 4)->staticEval != VALUE_NONE) improving = ss->staticEval > (ss - 4)->staticEval;
    }

    // Mop-up positions (a side with at most one minor and no pawns): small trees where
    // precise mate search matters more than selectivity.
    const bool mopUp = (pos.st->nonPawn[WHITE] <= 3 && !pos.pieces(WHITE, PAWN)) ||
                       (pos.st->nonPawn[BLACK] <= 3 && !pos.pieces(BLACK, PAWN));

    if (!PV && !inCheck && !excluded && !mopUp) {
        // reverse futility pruning
        if (!(DisableMask & DIS_RFP) && depth <= 8 && eval - (TP(RfpMargin) * depth - TP(RfpImproving) * improving) >= beta && eval < VALUE_MATE_IN_MAX &&
            std::abs(beta) < VALUE_MATE_IN_MAX)
            return (eval + beta) / 2;
        // razoring
        if (!(DisableMask & DIS_RAZOR) && depth <= 3 && eval + TP(RazorMul) * depth + TP(RazorBase) <= alpha && std::abs(alpha) < VALUE_MATE_IN_MAX) {
            int v = qsearch<false>(alpha, alpha + 1, ply);
            if (stopped) return 0;
            if (v <= alpha) return v;
        }
        // null move pruning
        if (!(DisableMask & DIS_NMP) && depth >= 3 && eval >= beta && ss->staticEval >= beta - 20 * depth + 100 && ply >= nmpMinPly &&
            (ss - 1)->currentMove != MOVE_NULL && pos.has_non_pawn(pos.stm) && beta > VALUE_MATED_IN_MAX) {
            int R = TP(NmpBase) + depth / TP(NmpDiv) + std::min((eval - beta) / TP(NmpEvalDiv), 3);
            ss->currentMove = MOVE_NULL;
            ss->contHist = contHist[12][0] - 0;  // sentinel table
            make_null(ply);
            int v = -search<false>(-beta, -beta + 1, depth - R, ply + 1, !cutNode);
            pos.unmake_null();
            if (stopped) return 0;
            if (v >= beta) {
                if (v >= VALUE_MATE_IN_MAX) v = beta;
                if (depth < 12 || nmpMinPly) return v;
                nmpMinPly = ply + 3 * (depth - R) / 4;
                int w = search<false>(beta - 1, beta, depth - R, ply, false);
                nmpMinPly = 0;
                if (stopped) return 0;
                if (w >= beta) return v;
            }
        }
        // ProbCut
        int pcBeta = beta + TP(ProbcutMargin) - 50 * improving;
        if (!(DisableMask & DIS_PROBCUT) && depth >= 5 && std::abs(beta) < VALUE_MATE_IN_MAX &&
            !(found && ttDepth >= depth - 3 && ttScore != VALUE_NONE && ttScore < pcBeta)) {
            MovePicker mp(*this, ss, ttMove && is_capture(ttMove) ? ttMove : MOVE_NONE, true);
            Move m;
            while ((m = mp.next(false)) != MOVE_NONE) {
                if (!is_capture(m) || !pos.is_legal(m)) continue;
                if (!pos.see_ge(m, pcBeta - ss->staticEval)) continue;
                Piece pc = pos.piece_on(from_sq(m));
                ss->currentMove = m;
                ss->contHist = contHist[pc][to_sq(m)];
                make(m, ply);
                int v = -qsearch<false>(-pcBeta, -pcBeta + 1, ply + 1);
                if (v >= pcBeta) v = -search<false>(-pcBeta, -pcBeta + 1, depth - 4, ply + 1, !cutNode);
                pos.unmake_move(m);
                if (stopped) return 0;
                if (v >= pcBeta) {
                    TT.store(tte, pos.key(), score_to_tt(v, ply), rawEval, BOUND_LOWER, depth - 3, m, false);
                    return v;
                }
            }
        }
    }

    // internal iterative reduction
    if (!(DisableMask & DIS_IIR) && depth >= 4 && !ttMove && (PV || cutNode)) depth--;

    MovePicker mp(*this, ss, ttMove, false);
    int bestScore = -VALUE_INF;
    Move bestMove = MOVE_NONE;
    int moveCount = 0;
    Move quiets[64], noisies[32];
    int nq = 0, nn = 0;
    bool skipQuiets = false;
    Move m;
    while ((m = mp.next(skipQuiets)) != MOVE_NONE) {
        if (m == excluded) continue;
        TT.prefetch(pos.key_after(m));
        if (!pos.is_legal(m)) continue;
        moveCount++;
        ss->moveCount = moveCount;
        bool quiet = !is_noisy(m);
        bool givesCheck = pos.gives_check(m);
        int hist = quiet ? quiet_score(ss, m) : capture_score(m);

        if (!root && bestScore > VALUE_MATED_IN_MAX && pos.has_non_pawn(pos.stm) && !mopUp) {
            int r = LMRTable[quiet][std::min(depth, 63)][std::min(moveCount, 63)];
            int lmrDepth = std::max(depth - 1 - r, 0);
            if (quiet && !inCheck) {
                if (!givesCheck) {
                    // late move pruning: quiet checks are still examined
                    if (!(DisableMask & DIS_LMP) && depth <= 8 && moveCount >= LMPLimit[improving][depth]) continue;
                    if (!(DisableMask & DIS_FUT) && lmrDepth <= 8 && ss->staticEval + TP(FutBase) + TP(FutMul) * lmrDepth <= alpha &&
                        alpha < VALUE_MATE_IN_MAX)
                        continue;
                    if (!(DisableMask & DIS_HIST) && lmrDepth <= 4 && hist < -TP(HistPrune) * depth) continue;
                }
                if (!(DisableMask & DIS_SEE) && !pos.see_ge(m, -TP(SeeQuiet) * lmrDepth * lmrDepth - 20 * lmrDepth)) continue;
            } else if (!quiet && depth <= 8) {
                if (!(DisableMask & DIS_SEE) && !pos.see_ge(m, -TP(SeeNoisy) * depth)) continue;
            }
        }

        int extension = 0;
        if (!(DisableMask & DIS_SE) && !root && depth >= 7 && m == ttMove && !excluded && ttDepth >= depth - 3 && (ttBound & BOUND_LOWER) &&
            std::abs(ttScore) < VALUE_MATE_IN_MAX && ply < 2 * rootDepth) {
            int sBeta = ttScore - TP(SeMargin) * depth / 16;
            int sDepth = (depth - 1) / 2;
            ss->excluded = m;
            int v = search<false>(sBeta - 1, sBeta, sDepth, ply, cutNode);
            ss->excluded = MOVE_NONE;
            if (stopped) return 0;
            if (v < sBeta) {
                extension = 1;
                if (!PV && v < sBeta - 25 && ss->doubleExt < 6) {
                    extension = 2;
                    ss->doubleExt++;
                }
            } else if (sBeta >= beta) {
                return sBeta;
            } else if (ttScore >= beta) {
                extension = -1;
            }
        } else if (TP(CheckExt) && givesCheck && ply < 2 * rootDepth) {
            extension = 1;
        }

        int newDepth = depth - 1 + extension;
        Piece pc = pos.piece_on(from_sq(m));
        ss->currentMove = m;
        ss->contHist = contHist[pc][to_sq(m)];
        uint64_t nodesBefore = nodes;
        make(m, ply);
        TT.prefetch(pos.key());
        int score = 0;
        if (!(DisableMask & DIS_LMR) && depth >= 2 && moveCount > 1 + root && !mopUp) {
            int r = LMRTable[quiet][std::min(depth, 63)][std::min(moveCount, 63)];
            if (quiet) {
                r += !PV;
                r += cutNode;
                r += !improving;
                r -= givesCheck;
                r -= hist / TP(LmrHistDiv);
                r -= (m == mp.killer1 || m == mp.killer2 || m == mp.counterMove);
                r += (ttMove && is_noisy(ttMove));
            } else {
                r += cutNode;
                r -= hist / 6000;
                r -= givesCheck;
            }
            int d = std::clamp(newDepth - r, 1, newDepth + 1);
            score = -search<false>(-alpha - 1, -alpha, d, ply + 1, true);
            if (score > alpha && d < newDepth) score = -search<false>(-alpha - 1, -alpha, newDepth, ply + 1, !cutNode);
        } else if (!PV || moveCount > 1) {
            score = -search<false>(-alpha - 1, -alpha, newDepth, ply + 1, !cutNode);
        }
        if (PV && (moveCount == 1 || score > alpha)) score = -search<true>(-beta, -alpha, newDepth, ply + 1, false);
        pos.unmake_move(m);
        if (root) rootMoveNodes[m & 4095] += nodes - nodesBefore;
        if (stopped) return 0;

        if (score > bestScore) {
            bestScore = score;
            if (score > alpha) {
                bestMove = m;
                if (PV) {
                    pv[ply][0] = m;
                    std::memcpy(&pv[ply][1], pv[ply + 1], sizeof(Move) * pvLen[ply + 1]);
                    pvLen[ply] = pvLen[ply + 1] + 1;
                }
                if (root) {
                    rootBest = m;
                    rootScore = score;
                    rootBestDepth = rootDepth;
                }
                if (score >= beta) break;
                alpha = score;
            }
        }
        if (m != bestMove) {
            if (quiet && nq < 64) quiets[nq++] = m;
            else if (!quiet && nn < 32) noisies[nn++] = m;
        }
    }

    if (moveCount == 0) return excluded ? alpha : (inCheck ? mated_in(ply) : VALUE_DRAW);

    if (bestScore >= beta && bestMove) {
        int bonus = std::min(150 * depth - 50, 1500);
        if (!is_noisy(bestMove)) {
            update_quiet_histories(ss, bestMove, bonus, quiets, nq);
        } else {
            Piece pc = pos.piece_on(from_sq(bestMove));
            PieceType cap = is_ep(bestMove) ? PAWN : (pos.piece_on(to_sq(bestMove)) == NO_PIECE ? NO_PT : type_of(pos.piece_on(to_sq(bestMove))));
            hist_update(captHist[pc][to_sq(bestMove)][cap], bonus);
        }
        for (int i = 0; i < nn; i++) {
            Move x = noisies[i];
            Piece pc = pos.piece_on(from_sq(x));
            PieceType cap = is_ep(x) ? PAWN : (pos.piece_on(to_sq(x)) == NO_PIECE ? NO_PT : type_of(pos.piece_on(to_sq(x))));
            hist_update(captHist[pc][to_sq(x)][cap], -bonus);
        }
    }

    if (excluded) return bestScore;

    Bound b = bestScore >= beta ? BOUND_LOWER : (PV && bestMove ? BOUND_EXACT : BOUND_UPPER);
    if (!inCheck && (!bestMove || !is_noisy(bestMove)) && std::abs(bestScore) < VALUE_MATE_IN_MAX &&
        !(b == BOUND_LOWER && bestScore <= ss->staticEval) && !(b == BOUND_UPPER && bestScore >= ss->staticEval))
        update_corr(rawEval, bestScore, depth);
    TT.store(tte, pos.key(), score_to_tt(bestScore, ply), rawEval, b, depth, bestMove, PV);
    return bestScore;
}

std::string score_str(int v) {
    if (v >= VALUE_MATE_IN_MAX) return "mate " + std::to_string((VALUE_MATE - v + 1) / 2);
    if (v <= VALUE_MATED_IN_MAX) return "mate " + std::to_string(-(VALUE_MATE + v) / 2);
    return "cp " + std::to_string(v);
}

void Searcher::report(int depth, int score, bool final) {
    if (SearchOpts.silent) return;
    int64_t ms = elapsed();
    uint64_t nps = ms > 0 ? nodes * 1000 / ms : nodes * 1000;
    std::string s = "info depth " + std::to_string(depth) + " seldepth " + std::to_string(std::max(seldepth, 1)) +
                    " multipv 1 score " + score_str(score) + " nodes " + std::to_string(nodes) + " nps " +
                    std::to_string(nps) + " hashfull " + std::to_string(TT.hashfull()) + " time " + std::to_string(ms) +
                    " pv";
    // Validate the PV by replaying it on a copy of the root position
    Position p = pos;
    int n = 0;
    for (int i = 0; i < pvLen[0]; i++) {
        Move m = pv[0][i];
        if (!p.is_pseudo_legal(m) || !p.is_legal(m)) break;
        s += " " + move_to_uci(m);
        p.make_move(m);
        n++;
    }
    if (n == 0 && rootBest) s += " " + move_to_uci(rootBest);
    (void)final;
    uci_send(s);
}

void Searcher::iterate() {
    MoveList legal;
    generate_legal(pos, legal);
    stopped = false;
    nodes = 0;
    seldepth = 0;
    nmpMinPly = 0;
    rootBest = MOVE_NONE;
    rootScore = 0;
    rootBestDepth = 0;
    std::memset(rootMoveNodes, 0, sizeof(rootMoveNodes));
    for (int i = 0; i < MAX_PLY + 10; i++) {
        stackBuf[i].currentMove = MOVE_NONE;
        stackBuf[i].excluded = MOVE_NONE;
        stackBuf[i].killers[0] = stackBuf[i].killers[1] = MOVE_NONE;
        stackBuf[i].staticEval = VALUE_NONE;
        stackBuf[i].moveCount = 0;
        stackBuf[i].contHist = contHist[12][0] - 0;
        stackBuf[i].inCheck = false;
        stackBuf[i].doubleExt = 0;
    }
    pvLen[0] = 0;
    lastPvLen = 0;
    if (legal.size == 0) {
        if (!SearchOpts.silent)
            uci_send(std::string("info depth 0 score ") + (pos.in_check() ? "mate 0" : "cp 0"));
        rootScore = pos.in_check() ? -VALUE_MATE : 0;
        return;
    }
    rootBest = legal.moves[0].move;
    TT.new_search();
    if (UseNNUE) NNUE::refresh(accStack[0], pos);
    int maxDepth = limits.depth > 0 ? std::min(limits.depth, MAX_PLY - 8) : MAX_PLY - 8;
    int prevScore = 0;
    Move prevBest = MOVE_NONE;
    int stability = 0;
    int lastCompleted = 0;
    int scoreHist[MAX_PLY] = {};
    for (int d = 1; d <= maxDepth; d++) {
        rootDepth = d;
        seldepth = 0;
        int alpha = -VALUE_INF, beta = VALUE_INF, delta = 15;
        if (d >= 4) {
            delta = TP(AspDelta) + std::abs(prevScore) / 80;
            alpha = std::max(prevScore - delta, -VALUE_INF);
            beta = std::min(prevScore + delta, VALUE_INF);
        }
        int score;
        int failHighs = 0;
        for (;;) {
            int sd = std::max(1, d - failHighs);
            score = search<true>(alpha, beta, sd, 0, false);
            if (stopped) break;
            if (score <= alpha) {
                beta = (alpha + beta) / 2;
                alpha = std::max(score - delta, -VALUE_INF);
                failHighs = 0;
            } else if (score >= beta) {
                beta = std::min(score + delta, VALUE_INF);
                failHighs = std::min(failHighs + 1, 3);
            } else {
                break;
            }
            delta += delta / 2 + 5;
            if (delta > 1500) { alpha = -VALUE_INF; beta = VALUE_INF; }
        }
        if (stopped) break;
        lastCompleted = d;
        rootScore = score;
        rootBestDepth = d;
        if (pvLen[0] > 0) rootBest = pv[0][0];
        scoreHist[d] = score;
        report(d, score, false);
        lastPvLen = pvLen[0];
        std::memcpy(lastPv, pv[0], sizeof(Move) * pvLen[0]);

        if (rootBest == prevBest) stability = std::min(stability + 1, 8);
        else stability = 0;
        prevBest = rootBest;

        if (limits.nodes && nodes >= limits.nodes) break;
        if (timeLimited) {
            int64_t el = elapsed();
            if (legal.size == 1 && el >= softMs / 8) break;
            double frac = nodes ? double(rootMoveNodes[rootBest & 4095]) / double(nodes) : 0.5;
            double nodeScale = (1.6 - frac) * 1.25;
            static const double stab[9] = {1.45, 1.25, 1.10, 1.0, 0.94, 0.88, 0.84, 0.80, 0.78};
            double stabScale = stab[stability];
            double scoreScale = 1.0;
            if (d >= 4) {
                int drop = scoreHist[d - 3 > 0 ? d - 3 : 1] - score;
                if (drop > 0) scoreScale = 1.0 + std::min(drop, 120) / 200.0;
            }
            double scale = std::clamp(nodeScale * stabScale * scoreScale, 0.4, 2.5);
            if (el >= int64_t(softMs * scale)) break;
        }
        prevScore = score;
        if (std::abs(score) >= VALUE_MATE_IN_MAX && d > 10 && limits.depth == 0 && !limits.infinite && timeLimited &&
            lastCompleted >= (VALUE_MATE - std::abs(score)) * 2 + 4)
            break;
    }
    // final report so the last PV line always starts with the chosen move
    if (!SearchOpts.silent) {
        if (pvLen[0] == 0 || pv[0][0] != rootBest) {
            if (lastPvLen > 0 && lastPv[0] == rootBest) {  // keep the last completed iteration's line
                std::memcpy(pv[0], lastPv, sizeof(Move) * lastPvLen);
                pvLen[0] = lastPvLen;
            } else {
                pv[0][0] = rootBest;
                pvLen[0] = 1;
            }
        }
        report(std::max(rootBestDepth, 1), rootScore, true);
    }
}

Searcher& searcher() {
    static Searcher* s = new Searcher();
    return *s;
}

}  // namespace

void search_init_tables() {
    for (int d = 0; d < 64; d++)
        for (int m = 0; m < 64; m++) {
            if (d == 0 || m == 0) { LMRTable[0][d][m] = LMRTable[1][d][m] = 0; continue; }
            LMRTable[1][d][m] = int(TP(LmrBase) / 100.0 + std::log(d) * std::log(m) / (TP(LmrDiv) / 100.0));
            LMRTable[0][d][m] = int(0.10 + std::log(d) * std::log(m) / 3.30);
        }
    for (int d = 0; d < 16; d++) {
        LMPLimit[0][d] = (3 + d * d) / 2 + 1;
        LMPLimit[1][d] = 4 + d * d;
    }
}

void search_init() {
    search_init_tables();
    searcher().clear_history();
}

void search_clear() { searcher().clear_history(); }

SearchResult think(const Position& pos, const SearchLimits& limits) {
    Searcher& s = searcher();
    s.start = Clock::now();
    s.pos = pos;
    s.limits = limits;
    s.timeLimited = false;
    Color us = pos.stm;
    int overhead = SearchOpts.moveOverhead;
    if (!limits.infinite) {
        if (limits.movetime > 0) {
            s.timeLimited = true;
            s.softMs = s.hardMs = std::max<int64_t>(1, limits.movetime - overhead);
        } else if (limits.time[us] >= 0) {
            s.timeLimited = true;
            int64_t t = limits.time[us], inc = limits.inc[us];
            int64_t avail = std::max<int64_t>(1, t - overhead);
            int mtg = limits.movestogo > 0 ? std::min(limits.movestogo, 40) : TP(TmSoftDiv);
            double soft = double(avail) / mtg + TP(TmIncPct) / 100.0 * inc;
            double hardCap = limits.movestogo == 1 ? 0.85 : TP(TmHardPct) / 100.0;
            double hard = std::min(double(avail) * hardCap, soft * TP(TmHardMul) / 10.0);
            soft = std::min(soft, double(avail) * 0.6);
            if (hard < soft) hard = soft;
            s.softMs = std::max<int64_t>(1, int64_t(soft));
            s.hardMs = std::max<int64_t>(1, int64_t(hard));
        }
    }
    s.iterate();
    if (limits.infinite && !SearchOpts.silent) {
        while (!StopRequested.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    SearchResult r;
    r.best = s.rootBest;
    r.score = s.rootScore;
    r.depth = s.rootBestDepth;
    r.nodes = s.nodes;
    return r;
}

void bench(int depth) {
    static const char* fens[] = {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
        "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
        "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
        "r1bq1rk1/pp2bppp/2n2n2/3p4/3P4/2NB1N2/PP3PPP/R1BQ1RK1 b - - 3 10",
        "2r2rk1/1bqnbppp/pp1ppn2/8/2PNP3/1PN1B3/P3BPPP/2RQ1RK1 w - - 0 14",
        "r1b2rk1/2q1bppp/p2p1n2/np2p3/3PP3/5N1P/PPBN1PP1/R1BQR1K1 w - - 0 14",
        "3r1rk1/p1q2ppp/1pn1p3/2p5/2PPP3/P3BP2/3Q2PP/R4RK1 b - - 0 19",
        "8/8/4k3/3p4/3P4/4K3/8/8 w - - 0 1",
        "8/5pk1/6p1/8/8/4B1P1/5PK1/3b4 w - - 0 40",
        "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1",
        "r5k1/pp3ppp/8/8/8/8/PP3PPP/4R1K1 b - - 0 30",
        "4rrk1/pp1n1pp1/q5p1/P1pP4/2n3P1/7P/1P3PB1/R1BQ1RK1 w - - 3 22",
        "r2q1rk1/pb2bppp/1pn1pn2/2pp4/3P4/1PN1PN2/PBQ1BPPP/R4RK1 w - - 0 11",
        "8/8/1p1k4/p1p5/P1P2K2/1P6/8/8 b - - 0 50",
        "1r4k1/5ppp/p7/1p1Bp3/1P2P1b1/P4N2/5PPP/6K1 b - - 0 28",
        "2kr3r/ppp2ppp/2n1b3/2b1p3/4P3/2NB1N2/PPP2PPP/R4RK1 w - - 0 12",
        "rn3rk1/pbppq1pp/1p2pb2/4N2Q/3PN3/3B4/PPP2PPP/R3K2R w KQ - 7 11",
    };
    SearchOptions saved = SearchOpts;
    SearchOpts.silent = true;
    uint64_t total = 0;
    auto t0 = Clock::now();
    uint64_t sig = 0;
    for (const char* f : fens) {
        Position p;
        if (!p.set_fen(f)) { std::printf("bad bench fen %s\n", f); continue; }
        TT.clear();
        search_clear();
        SearchLimits lim;
        lim.depth = depth;
        StopRequested = false;
        SearchResult r = think(p, lim);
        total += r.nodes;
        sig = sig * 31 + r.nodes + r.best;
        std::printf("%-75s %-6s %6d %10llu\n", f, move_to_uci(r.best).c_str(), r.score, (unsigned long long)r.nodes);
    }
    double secs = std::chrono::duration<double>(Clock::now() - t0).count();
    std::printf("bench depth %d: nodes %llu time %.3fs nps %.0f signature %016llx\n", depth, (unsigned long long)total, secs,
                total / std::max(secs, 1e-9), (unsigned long long)sig);
    SearchOpts = saved;
    TT.clear();
    search_clear();
}
