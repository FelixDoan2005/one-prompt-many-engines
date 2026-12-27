// Single-threaded principal variation search with iterative deepening.
#pragma once

#include "classical.h"
#include "movepick.h"
#include "nnue.h"
#include "tt.h"

namespace LARK_NS {

struct Limits {
    bool clock = false;      // time_ms and inc_ms are valid
    i64 time_ms = 0;
    i64 inc_ms = 0;
    int moves_to_go = 0;
    i64 move_time_ms = -1;
    int depth = 0;
    u64 nodes = 0;           // hard node limit
    u64 soft_nodes = 0;      // checked between iterations (data generation)
    bool infinite = false;
    std::vector<Move> search_moves;
};

struct SearchResult {
    Move best;
    int score = 0;
    int depth = 0;
    u64 nodes = 0;
};

class Searcher {
    enum NodeType { NON_PV, PV, ROOT };

    struct Stack {
        PieceTo* cont = nullptr;  // continuation table of the move made here
        PieceTo* corr = nullptr;
        Move move;                // move made from this node, NO_MOVE for null
        Move excluded;
        Move killer;
        int piece_to = 0;
        int static_eval = SCORE_NONE;
        int hist_score = 0;
        int move_count = 0;
        int reduction = 0;
        int cutoffs = 0;
        bool in_check = false;
        bool tt_pv = false;
    };

    static constexpr int BEFORE = 8;       // sentinel entries below the root
    static constexpr int MAX_KEYS = 1024;  // history copied from the game

    std::array<Position, MAX_PLY + 4> pos_;
    std::array<Stack, MAX_PLY + BEFORE + 4> stack_;
    std::array<u64, MAX_KEYS + MAX_PLY + 4> keys_;
    int root_key_ = 0;  // index of the root position in keys_

    Move pv_[MAX_PLY + 4][MAX_PLY + 4];
    int pv_len_[MAX_PLY + 4]{};

    Limits lim_;
    i64 start_us_ = 0;
    i64 soft_us_ = 0, hard_us_ = 0;
    u64 next_poll_ = 0;
    bool stopped_ = false;
    int root_depth_ = 0;
    int sel_depth_ = 0;
    int nmp_min_ply_ = 0;
    MoveList root_moves_;
    u64 root_nodes_[4096]{};
    Move root_best_;
    int root_score_ = 0;
    std::vector<Move> root_pv_;

    i32 lmr_[2][64][64];

   public:
    TranspositionTable tt;
    std::unique_ptr<Histories> hist = std::make_unique<Histories>();
    std::unique_ptr<nnue::Evaluator> net = std::make_unique<nnue::Evaluator>();
    std::atomic<bool> stop{false};
    bool verbose = true;
    bool use_nnue = nnue::AVAILABLE;
    int overhead_ms = 12;
    u64 nodes = 0;

    explicit Searcher(std::size_t mb = 32) : tt(mb) {
        new_game();
        init_reductions();
    }

    void init_reductions() {
        for (int d = 0; d < 64; ++d)
            for (int m = 0; m < 64; ++m) {
                const double l = d && m ? std::log(d) * std::log(m) : 0;
                lmr_[0][d][m] = d && m ? int(param::lmr_noisy_base + 1024.0 * 1024.0 * l / param::lmr_noisy_div) : 0;
                lmr_[1][d][m] = d && m ? int(param::lmr_quiet_base + 1024.0 * 1024.0 * l / param::lmr_quiet_div) : 0;
            }
    }

    void new_game() {
        tt.clear();
        hist->clear();
    }

    i64 elapsed_us() const { return now_us() - start_us_; }

    // Static evaluation of any position, outside a search.
    int evaluate_position(const Position& p) {
        pos_[0] = p;
        net->reset(p);
        return evaluate(0);
    }

    // `history` holds the keys of the positions before the root, oldest first.
    SearchResult run(const Position& root, const std::vector<u64>& history, const Limits& limits, i64 start_us) {
        lim_ = limits;
        start_us_ = start_us;
        stopped_ = false;
        nodes = 0;
        nmp_min_ply_ = 0;
        sel_depth_ = 0;
        tt.new_search();

        const std::size_t keep = std::min<std::size_t>(history.size(), MAX_KEYS);
        std::copy(history.end() - std::ptrdiff_t(keep), history.end(), keys_.begin());
        root_key_ = int(keep);
        keys_[keep] = root.key;
        pos_[0] = root;
        net->reset(root);

        for (Stack& s : stack_) {
            s = Stack{};
            s.cont = &hist->cont[12 * 64];
            s.corr = &hist->corr_cont[12 * 64];
        }
        std::memset(root_nodes_, 0, sizeof(root_nodes_));

        root_moves_ = legal_moves(root);
        if (!lim_.search_moves.empty()) {
            MoveList l;
            for (Move m : root_moves_)
                if (std::find(lim_.search_moves.begin(), lim_.search_moves.end(), m) != lim_.search_moves.end())
                    l.moves[l.size++] = m;
            if (l.size) root_moves_ = l;
        }
        SearchResult result;
        if (!root_moves_.size) {
            result.score = root.in_check() ? -SCORE_MATE : SCORE_DRAW;
            if (verbose) {
                std::printf("info depth 0 score %s 0\n", root.in_check() ? "mate" : "cp");
                std::fflush(stdout);
            }
            return result;
        }
        plan_time();
        next_poll_ = 0;
        root_best_ = root_moves_[0];
        root_score_ = 0;
        root_pv_.assign(1, root_best_);

        iterate(result);
        result.best = root_best_;
        result.nodes = nodes;
        return result;
    }

   private:
    // ---- clock -------------------------------------------------------------

    void plan_time() {
        soft_us_ = hard_us_ = INT64_MAX / 4;
        if (lim_.move_time_ms >= 0) {
            hard_us_ = std::max<i64>(1, lim_.move_time_ms - overhead_ms / 2) * 1000;
            soft_us_ = hard_us_;
        } else if (lim_.clock) {
            const double left = double(std::max<i64>(1, lim_.time_ms - overhead_ms));
            const double inc = double(lim_.inc_ms);
            double soft, hard;
            if (lim_.moves_to_go > 0) {
                const double n = std::min(lim_.moves_to_go, 40);
                soft = left / (n + 1.0) + 0.75 * inc;
                hard = lim_.moves_to_go == 1 ? 0.8 * left : std::min(0.5 * left, 4.0 * soft);
            } else {
                soft = left / 24.0 + 0.7 * inc;
                hard = std::min(0.4 * left, 4.5 * soft);
            }
            soft = std::min(soft * param::tm_soft / 100.0, 0.7 * left);
            hard = std::max(hard, 0.5);
            soft_us_ = i64(soft * 1000);
            hard_us_ = i64(std::min(hard, left) * 1000);
        }
    }

    void poll() {
        next_poll_ = nodes + 1024;
        if (lim_.nodes) next_poll_ = std::min(next_poll_, lim_.nodes);
        if (stop.load(std::memory_order_relaxed) || (lim_.nodes && nodes >= lim_.nodes)) {
            stopped_ = true;
        } else if (hard_us_ < INT64_MAX / 4 && elapsed_us() >= hard_us_) {
            stopped_ = true;
        }
    }

    // ---- iterative deepening ---------------------------------------------

    void report(int depth, int score, const std::vector<Move>& pv) {
        if (!verbose) return;
        const i64 us = std::max<i64>(1, elapsed_us());
        std::string line = "info depth " + std::to_string(depth) + " seldepth " + std::to_string(sel_depth_) + " score ";
        if (is_mate(score)) {
            line += "mate " + std::to_string(score > 0 ? (SCORE_MATE - score + 1) / 2 : -(SCORE_MATE + score) / 2);
        } else {
            line += "cp " + std::to_string(score);
        }
        line += " nodes " + std::to_string(nodes) + " nps " + std::to_string(u64(double(nodes) * 1e6 / double(us))) +
                " hashfull " + std::to_string(tt.hashfull()) + " time " + std::to_string(us / 1000) + " pv";
        for (Move m : pv) line += ' ' + m.uci();
        line += '\n';
        std::fwrite(line.data(), 1, line.size(), stdout);
        std::fflush(stdout);
    }

    void iterate(SearchResult& result) {
        const int max_depth = lim_.depth > 0 ? std::min(lim_.depth, MAX_PLY - 10) : MAX_PLY - 10;
        int average = 0, stability = 0;
        int previous_score = 0;
        Move previous_best = NO_MOVE;
        Move reported = NO_MOVE;

        for (root_depth_ = 1; root_depth_ <= max_depth; ++root_depth_) {
            int alpha = -SCORE_INF, beta = SCORE_INF, delta = param::asp_delta;
            if (root_depth_ >= 4 && !is_mate(average)) {
                delta += average * average / 14000;
                alpha = std::max(average - delta, -SCORE_INF);
                beta = std::min(average + delta, SCORE_INF);
            }
            int failed_high = 0, score = 0;
            sel_depth_ = 0;
            while (true) {
                score = search<ROOT>(alpha, beta, std::max(1, root_depth_ - failed_high), 0, false);
                if (stopped_) break;
                if (score <= alpha && alpha > -SCORE_INF) {
                    beta = (alpha + beta) / 2;
                    alpha = std::max(score - delta, -SCORE_INF);
                    failed_high = 0;
                } else if (score >= beta && beta < SCORE_INF) {
                    beta = std::min(score + delta, SCORE_INF);
                    if (failed_high < 3 && !is_mate(score)) ++failed_high;
                } else {
                    break;
                }
                delta += delta * param::asp_grow / 64 + 2;
                if (delta > 700) {
                    alpha = -SCORE_INF;
                    beta = SCORE_INF;
                }
            }
            if (stopped_) break;

            result.score = root_score_ = score;
            result.depth = root_depth_;
            report(root_depth_, score, root_pv_);
            reported = root_best_;

            average = root_depth_ == 1 || is_mate(score) || is_mate(average) ? score : (score + average) / 2;
            stability = root_best_ == previous_best ? stability + 1 : 0;
            previous_best = root_best_;

            if (lim_.infinite) continue;
            if (lim_.soft_nodes && nodes >= lim_.soft_nodes) break;
            if (lim_.clock) {
                const double used = double(elapsed_us());
                if (root_moves_.size == 1 && root_depth_ >= 6) break;
                if (is_mate(score) && root_depth_ > 2 * (SCORE_MATE - std::abs(score)) + 4) break;
                double scale = 1.0;
                if (root_depth_ >= 6) {
                    const double share = double(root_nodes_[root_best_.from_to()]) / double(std::max<u64>(1, nodes));
                    scale *= param::tm_node_base / 100.0 - share * param::tm_node_mult / 100.0;
                    scale *= 1.18 - 0.045 * std::min(stability, 8);
                    scale *= std::clamp(1.0 + (previous_score - score) * 0.006, 0.85, 1.45);
                }
                if (used >= double(soft_us_) * scale) break;
            }
            previous_score = root_depth_ < 3 ? score : (previous_score * 2 + score) / 3;
        }
        // An interrupted iteration may already have proven a better move.
        if (stopped_ && root_best_ != reported) {
            result.score = root_score_;
            report(std::max(1, root_depth_), root_score_, root_pv_);
        }
        if (stopped_ && !result.depth) result.score = root_score_;
    }

    // ---- helpers ---------------------------------------------------------------

    int evaluate(int ply) {
        const Position& p = pos_[ply];
        int v = use_nnue ? net->evaluate(p, ply) : classical_eval(p);
        v = v * (220 - std::min<int>(p.rule50, 100)) / 220;
        return std::clamp(v, -EVAL_LIMIT + 1, EVAL_LIMIT - 1);
    }

    int draw_score() const { return int(nodes & 2) - 1; }

    // Repetition of a position inside the search tree counts at once; one from
    // the game needs to have occurred twice already.
    bool repeated(int ply) const {
        const Position& p = pos_[ply];
        const int here = root_key_ + ply;
        const int limit = std::min<int>({p.rule50, p.null_plies, here});
        int seen = 0;
        for (int back = 4; back <= limit; back += 2) {
            if (keys_[here - back] == p.key) {
                if (back < ply || ++seen == 2) return true;
            }
        }
        return false;
    }

    bool drawn(int ply) const {
        const Position& p = pos_[ply];
        if (p.rule50 >= 100 && (!p.in_check() || has_legal_move(p))) return true;
        return repeated(ply) || p.dead_material();
    }

    void make(int ply, Stack* ss, Move m) {
        const Position& p = pos_[ply];
        tt.prefetch(p.key_after(m));
        const int piece_to = p.board[m.from()] * 64 + m.to();
        ss->move = m;
        ss->piece_to = piece_to;
        ss->cont = &hist->cont[piece_to];
        ss->corr = &hist->corr_cont[piece_to];
        pos_[ply + 1] = p;
        pos_[ply + 1].make(m, net->push(ply + 1));
        keys_[root_key_ + ply + 1] = pos_[ply + 1].key;
        ++nodes;
    }

    void make_null(int ply, Stack* ss) {
        ss->move = NO_MOVE;
        ss->piece_to = 12 * 64;
        ss->cont = &hist->cont[12 * 64];
        ss->corr = &hist->corr_cont[12 * 64];
        pos_[ply + 1] = pos_[ply];
        pos_[ply + 1].make_null();
        Dirty& d = net->push(ply + 1);
        d.adds = d.subs = 0;
        keys_[root_key_ + ply + 1] = pos_[ply + 1].key;
        tt.prefetch(pos_[ply + 1].key);
        ++nodes;
    }

    void update_pv(int ply, Move m) {
        pv_[ply][0] = m;
        const int n = pv_len_[ply + 1];
        std::copy(pv_[ply + 1], pv_[ply + 1] + n, pv_[ply] + 1);
        pv_len_[ply] = n + 1;
    }

    int correction(const Position& p, const Stack* ss) const {
        const int us = p.stm;
        const Histories& h = *hist;
        const int c = param::corr_pawn * h.corr_pawn[us][p.pawn_key % CORR_SIZE] +
                      param::corr_minor * h.corr_minor[us][p.minor_key % CORR_SIZE] +
                      param::corr_non_pawn * (h.corr_non_pawn[us][WHITE][p.non_pawn_key[WHITE] % CORR_SIZE] +
                                              h.corr_non_pawn[us][BLACK][p.non_pawn_key[BLACK] % CORR_SIZE]) +
                      param::corr_cont * (*(ss - 2)->corr)[(ss - 1)->piece_to >> 6 == 12 ? 0 : (ss - 1)->piece_to >> 6]
                                                          [(ss - 1)->piece_to & 63];
        return c / 2048;
    }

    void update_correction(const Position& p, const Stack* ss, int diff, int depth) {
        const int us = p.stm;
        Histories& h = *hist;
        const int bonus = std::clamp(diff * depth / 8, -CORR_MAX / 4, CORR_MAX / 4);
        gravity<CORR_MAX>(h.corr_pawn[us][p.pawn_key % CORR_SIZE], bonus);
        gravity<CORR_MAX>(h.corr_minor[us][p.minor_key % CORR_SIZE], bonus);
        gravity<CORR_MAX>(h.corr_non_pawn[us][WHITE][p.non_pawn_key[WHITE] % CORR_SIZE], bonus);
        gravity<CORR_MAX>(h.corr_non_pawn[us][BLACK][p.non_pawn_key[BLACK] % CORR_SIZE], bonus);
        if ((ss - 1)->move) gravity<CORR_MAX>((*(ss - 2)->corr)[(ss - 1)->piece_to >> 6][(ss - 1)->piece_to & 63], bonus);
    }

    static int corrected(int raw, int correction) {
        return std::clamp(raw + correction, -EVAL_LIMIT + 1, EVAL_LIMIT - 1);
    }

    void update_continuations(Stack* ss, int pc, int to, int bonus) {
        constexpr int BACK[5] = {1, 2, 3, 4, 6};
        constexpr int SHARE[5] = {8, 8, 3, 6, 4};
        for (int i = 0; i < 5; ++i)
            if ((ss - BACK[i])->move) gravity((*(ss - BACK[i])->cont)[pc][to], bonus * SHARE[i] / 8);
    }

    void update_quiet(const Position& p, Stack* ss, Move m, int bonus) {
        const int pc = p.board[m.from()];
        gravity(hist->quiet_entry(p, m), bonus);
        gravity(hist->pawn_table(p)[pc][m.to()], bonus);
        update_continuations(ss, pc, m.to(), bonus);
    }

    static int history_bonus(int depth) { return std::min(param::bonus_mult * depth + param::bonus_base, param::bonus_max); }
    static int history_malus(int depth) { return std::min(param::malus_mult * depth + param::malus_base, param::malus_max); }

    // ---- main search -------------------------------------------------------------

    template <NodeType NT>
    int search(int alpha, int beta, int depth, int ply, bool cut_node) {
        constexpr bool PV_NODE = NT != NON_PV;
        constexpr bool ROOT_NODE = NT == ROOT;

        if (depth <= 0) return qsearch<PV_NODE ? PV : NON_PV>(alpha, beta, ply);
        depth = std::min(depth, MAX_PLY - 1);

        const Position& pos = pos_[ply];
        Stack* const ss = &stack_[std::size_t(ply + BEFORE)];
        const bool in_check = ss->in_check = pos.in_check();
        const int us = pos.stm;

        pv_len_[ply] = 0;
        if (nodes >= next_poll_) poll();
        if (stopped_) return 0;
        if constexpr (PV_NODE) sel_depth_ = std::max(sel_depth_, ply + 1);

        if constexpr (!ROOT_NODE) {
            if (drawn(ply)) return draw_score();
            if (ply >= MAX_PLY - 2) return in_check ? SCORE_DRAW : evaluate(ply);
            alpha = std::max(alpha, -SCORE_MATE + ply);
            beta = std::min(beta, SCORE_MATE - ply - 1);
            if (alpha >= beta) return alpha;
        }
        const int alpha_in = alpha;
        (ss + 1)->killer = NO_MOVE;
        (ss + 2)->cutoffs = 0;
        ss->move_count = 0;

        const Move excluded = ss->excluded;
        const u64 tt_key = pos.tt_key();
        TTData tte;
        TTEntry* slot = nullptr;
        if (!excluded) {
            slot = tt.probe(tt_key, tte, ply, pos.rule50);
            ss->tt_pv = PV_NODE || tte.pv;
        }
        if constexpr (ROOT_NODE)
            if (root_depth_ > 1) tte.move = root_best_;
        const bool tt_noisy = tte.move && tte.move.is_noisy();

        if (!PV_NODE && tte.score != SCORE_NONE && tte.depth >= depth &&
            (tte.bound & (tte.score >= beta ? BOUND_LOWER : BOUND_UPPER)) && pos.rule50 < 90) {
            if (tte.score >= beta && tte.move && !tt_noisy && pos.is_legal(tte.move))
                update_quiet(pos, ss, tte.move, history_bonus(depth) / 2);
            return tte.score;
        }

        // ---- static evaluation ----
        int raw = SCORE_NONE, eval = SCORE_NONE, corr = 0;
        if (in_check) {
            ss->static_eval = SCORE_NONE;
        } else if (excluded) {
            eval = ss->static_eval;
        } else {
            raw = tte.eval != SCORE_NONE ? tte.eval : evaluate(ply);
            corr = correction(pos, ss);
            eval = ss->static_eval = corrected(raw, corr);
            if (!tte.hit) tt.store(slot, tt_key, SCORE_NONE, raw, NO_MOVE, DEPTH_NONE, BOUND_NONE, ss->tt_pv, ply);
            if (tte.score != SCORE_NONE && (tte.bound & (tte.score > eval ? BOUND_LOWER : BOUND_UPPER))) eval = tte.score;
        }
        bool improving = false;
        if (!in_check) {
            if ((ss - 2)->static_eval != SCORE_NONE)
                improving = ss->static_eval > (ss - 2)->static_eval;
            else if ((ss - 4)->static_eval != SCORE_NONE)
                improving = ss->static_eval > (ss - 4)->static_eval;
            else
                improving = true;
        }
        const bool parent_known = !ROOT_NODE && !in_check && !excluded && (ss - 1)->static_eval != SCORE_NONE;

        // A quiet move that improved its side's evaluation deserves credit.
        if (parent_known && (ss - 1)->move && !(ss - 1)->move.is_noisy()) {
            const int swing = std::clamp(-8 * ((ss - 1)->static_eval + ss->static_eval), -1400, 1100) + 200;
            gravity(hist->quiet_entry(pos_[ply - 1], (ss - 1)->move), swing);
        }

        // Undo part of a reduction that the evaluation does not support.
        if (parent_known && !PV_NODE) {
            if ((ss - 1)->reduction >= 3 && ss->static_eval + (ss - 1)->static_eval < 0) ++depth;
            else if ((ss - 1)->reduction >= 1 && depth >= 2 && ss->static_eval + (ss - 1)->static_eval > param::hindsight) --depth;
        }

        // With almost no material left, mates and zugzwang matter more than the
        // static evaluation and the tree is small, so prune nothing.
        const bool sparse = pos.piece_count() <= 4;

        // ---- whole-node pruning ----
        if (!PV_NODE && !in_check && !excluded && !sparse && !is_mate(beta)) {
            if (depth <= 6 && eval + param::razor_base + param::razor_mult * depth * depth <= alpha) {
                const int s = qsearch<NON_PV>(alpha, alpha + 1, ply);
                if (stopped_) return 0;
                if (s <= alpha) return s;
            }

            const int margin = param::rfp_margin * depth - param::rfp_improving * improving + std::abs(corr) / 2;
            if (!ss->tt_pv && depth <= 11 && eval - std::max(margin, 12) >= beta && !is_mate(eval) &&
                (!tte.move || tt_noisy))
                return beta + (eval - beta) / 3;

            if (cut_node && (ss - 1)->move && eval >= beta && ply >= nmp_min_ply_ &&
                ss->static_eval >= beta + param::nmp_margin - param::nmp_depth_margin * depth && pos.has_non_pawns(us)) {
                const int r = param::nmp_base + depth / 3 + std::min((eval - beta) / param::nmp_div, 3);
                make_null(ply, ss);
                const int s = -search<NON_PV>(-beta, -beta + 1, depth - r, ply + 1, false);
                if (stopped_) return 0;
                if (s >= beta && !is_mate(s)) {
                    if (nmp_min_ply_ || depth < 15) return s;
                    // Verify deep cutoffs without null moves to catch zugzwang.
                    nmp_min_ply_ = ply + 3 * (depth - r) / 4;
                    const int v = search<NON_PV>(beta - 1, beta, depth - r, ply, false);
                    nmp_min_ply_ = 0;
                    if (stopped_) return 0;
                    if (v >= beta) return s;
                }
            }
        }

        // Without a hash move the ordering is poor, so search shallower.
        if (!excluded && !tte.move && depth >= 4 && (PV_NODE || cut_node)) --depth;

        const PieceTo* cont[6];
        for (int i = 0; i < 6; ++i) cont[i] = (ss - 1 - i)->cont;

        // ---- ProbCut: a capture that beats beta by a margin at low depth ----
        const int pc_beta = beta + param::probcut_margin - param::probcut_improving * improving;
        if (!PV_NODE && !in_check && !excluded && depth >= 5 && !is_mate(beta) && ss->static_eval != SCORE_NONE &&
            !(tte.score != SCORE_NONE && tte.depth >= depth - 3 && tte.score < pc_beta)) {
            MovePicker picker(pos, *hist, cont, tt_noisy ? tte.move : NO_MOVE, NO_MOVE, true, 0);
            const int need = pc_beta - ss->static_eval;
            while (const Move m = picker.next(true)) {
                if (picker.in_bad_noisy()) break;
                if (!pos.see_ge(m, need)) continue;
                make(ply, ss, m);
                int s = -qsearch<NON_PV>(-pc_beta, -pc_beta + 1, ply + 1);
                if (s >= pc_beta && depth > 5) s = -search<NON_PV>(-pc_beta, -pc_beta + 1, depth - 5, ply + 1, !cut_node);
                if (stopped_) return 0;
                if (s >= pc_beta) {
                    tt.store(slot, tt_key, s, raw, m, depth - 4, BOUND_LOWER, ss->tt_pv, ply);
                    return is_mate(s) ? s : s - (pc_beta - beta);
                }
            }
        }

        // ---- moves ----
        MovePicker picker(pos, *hist, cont, tte.move, ss->killer, false, 0);
        int best = -SCORE_INF, moves = 0;
        Move best_move;
        Move quiets[64], noisies[32];
        int quiet_count = 0, noisy_count = 0;
        bool skip_quiets = false;
        const bool can_prune = !ROOT_NODE && !sparse && pos.has_non_pawns(us);
        const PieceTo& pawn_table = hist->pawn_table(pos);
        const Position::CheckInfo checks = pos.check_info();

        while (const Move m = picker.next(skip_quiets)) {
            if (m == excluded) continue;
            if constexpr (ROOT_NODE)
                if (!root_moves_.contains(m)) continue;
            ss->move_count = ++moves;

            const bool quiet = !m.is_noisy();
            const int pc = pos.board[m.from()], to = m.to();
            const int history = quiet ? 2 * hist->quiet_entry(pos, m) + (*cont[0])[pc][to] + (*cont[1])[pc][to] + pawn_table[pc][to]
                                      : 2 * hist->capture_entry(pos, m);
            const bool gives_check = pos.gives_check(checks, m);
            int r = lmr_[quiet][std::min(depth, 63)][std::min(moves, 63)];

            // ---- shallow pruning ----
            if (can_prune && best > -MATE_BOUND) {
                const int lmr_depth = std::max(0, depth - 1 - (r - history * 1024 / param::lmr_hist_div / 2) / 1024);
                if (quiet) {
                    if (moves >= (param::lmp_base + depth * depth) / (2 - improving)) skip_quiets = true;
                    if (!in_check && !gives_check && lmr_depth < 10 &&
                        ss->static_eval + param::fut_base + param::fut_mult * lmr_depth + history / 128 <= alpha) {
                        skip_quiets = true;
                        continue;
                    }
                    if (depth < 7 && history < -param::hist_prune * depth) continue;
                    if (!pos.see_ge(m, -param::see_quiet * lmr_depth * lmr_depth)) continue;
                } else {
                    if (!in_check && !gives_check && lmr_depth < 7 && !m.is_promo() &&
                        ss->static_eval + param::cap_fut_base + param::cap_fut_mult * lmr_depth + SEE_VALUE[pos.captured_type(m)] +
                                history / 48 <= alpha)
                        continue;
                    if (!pos.see_ge(m, -param::see_noisy * depth - std::clamp(history / 32, -200, 200))) continue;
                }
            }

            // ---- singular extension of the hash move ----
            int extension = 0;
            if (!ROOT_NODE && m == tte.move && !excluded && depth >= 6 + ss->tt_pv && ply < 2 * root_depth_ &&
                tte.depth >= depth - 3 && (tte.bound & BOUND_LOWER) && !is_mate(tte.score)) {
                const int s_beta = tte.score - (param::sing_mult + 50 * (ss->tt_pv && !PV_NODE)) * depth / 64;
                ss->excluded = m;
                const int s = search<NON_PV>(s_beta - 1, s_beta, (depth - 1) / 2, ply, cut_node);
                ss->excluded = NO_MOVE;
                ss->move_count = moves;
                if (stopped_) return 0;
                if (s < s_beta) {
                    extension = 1;
                    if (!PV_NODE && s < s_beta - param::sing_double) extension = 2 + (quiet && s < s_beta - param::sing_triple);
                } else if (s >= beta && !is_mate(s)) {
                    return s;
                } else if (tte.score >= beta) {
                    extension = -3 + PV_NODE;
                } else if (cut_node) {
                    extension = -2;
                }
            }

            const u64 nodes_before = nodes;
            ss->hist_score = history;
            make(ply, ss, m);
            int new_depth = depth - 1 + extension;
            int score = 0;

            // ---- late move reductions ----
            if (depth >= 2 && moves > 1 + ROOT_NODE && !sparse) {
                if (ss->tt_pv) r -= param::lmr_pv + 512 * (tte.score != SCORE_NONE && tte.score > alpha_in) + 512 * (tte.depth >= depth);
                if (PV_NODE) r -= 512;
                if (cut_node) r += param::lmr_cut;
                if (!improving) r += param::lmr_improving;
                if (tt_noisy && quiet) r += param::lmr_tt_noisy;
                if (gives_check) r -= param::lmr_check;
                if (in_check) r -= 400;
                if ((ss + 1)->cutoffs > 3) r += param::lmr_cutoffs;
                if (m == ss->killer) r -= 1024;
                r -= std::abs(corr) * param::lmr_corr / 64;
                r -= history * 1024 / param::lmr_hist_div;

                const int reduced = std::clamp(new_depth - r / 1024, 1, new_depth + PV_NODE);
                ss->reduction = std::max(0, new_depth - reduced);
                score = -search<NON_PV>(-alpha - 1, -alpha, reduced, ply + 1, true);
                ss->reduction = 0;
                if (score > alpha && reduced < new_depth) {
                    new_depth += (score > best + param::lmr_deeper + 2 * new_depth) - (score < best + 8);
                    if (reduced < new_depth) score = -search<NON_PV>(-alpha - 1, -alpha, new_depth, ply + 1, !cut_node);
                    if (quiet && !stopped_) update_continuations(ss, pc, to, score >= beta ? history_bonus(depth) : score <= alpha ? -history_malus(depth) : 0);
                }
            } else if (!PV_NODE || moves > 1) {
                score = -search<NON_PV>(-alpha - 1, -alpha, new_depth, ply + 1, !cut_node);
            }
            if (PV_NODE && (moves == 1 || score > alpha)) score = -search<PV>(-beta, -alpha, new_depth, ply + 1, false);

            if (stopped_) return 0;
            if constexpr (ROOT_NODE) root_nodes_[m.from_to()] += nodes - nodes_before;

            if (score > best) {
                best = score;
                if (score > alpha) {
                    best_move = m;
                    if constexpr (PV_NODE) update_pv(ply, m);
                    if constexpr (ROOT_NODE) {
                        root_best_ = m;
                        root_score_ = score;
                        root_pv_.assign(pv_[0], pv_[0] + pv_len_[0]);
                    }
                    if (score >= beta) {
                        ss->cutoffs += extension < 2 || PV_NODE;
                        break;
                    }
                    alpha = score;
                    if (depth > 2 && depth < 13 && !is_mate(score)) depth -= 1;
                }
            }
            if (m != best_move) {
                if (quiet && quiet_count < 64) quiets[quiet_count++] = m;
                if (!quiet && noisy_count < 32) noisies[noisy_count++] = m;
            }
        }

        if (!moves) return excluded ? alpha : in_check ? -SCORE_MATE + ply : SCORE_DRAW;

        // ---- learning ----
        if (best_move) {
            const int bonus = history_bonus(depth + (best >= beta + 90)), malus = history_malus(depth);
            if (!best_move.is_noisy()) {
                ss->killer = best_move;
                update_quiet(pos, ss, best_move, bonus);
                for (int i = 0; i < quiet_count; ++i) update_quiet(pos, ss, quiets[i], -malus);
            } else {
                gravity(hist->capture_entry(pos, best_move), bonus);
            }
            for (int i = 0; i < noisy_count; ++i) gravity(hist->capture_entry(pos, noisies[i]), -malus);
        } else if (!ROOT_NODE && (ss - 1)->move && !(ss - 1)->move.is_noisy()) {
            // Every reply failed low: the opponent's quiet move was good.
            const int bonus = history_bonus(depth);
            const Move prior = (ss - 1)->move;
            gravity(hist->quiet_entry(pos_[ply - 1], prior), bonus / 2);
            update_continuations(ss - 1, (ss - 1)->piece_to >> 6, prior.to(), bonus);
        }

        if (best >= beta && !is_mate(best) && !is_mate(beta) && !is_mate(alpha)) best = (best * depth + beta) / (depth + 1);
        const int bound = best >= beta ? BOUND_LOWER : PV_NODE && best_move ? BOUND_EXACT : BOUND_UPPER;
        if (!excluded) {
            tt.store(slot, tt_key, best, raw, best_move, depth, bound, ss->tt_pv, ply);
            if (!in_check && !(best_move && best_move.is_noisy()) && !is_mate(best) &&
                !(bound == BOUND_LOWER && best <= ss->static_eval) && !(bound == BOUND_UPPER && best >= ss->static_eval))
                update_correction(pos, ss, best - ss->static_eval, depth);
        }
        return best;
    }

    // ---- quiescence ----------------------------------------------------------------

    template <NodeType NT>
    int qsearch(int alpha, int beta, int ply) {
        constexpr bool PV_NODE = NT != NON_PV;
        const Position& pos = pos_[ply];
        Stack* const ss = &stack_[std::size_t(ply + BEFORE)];
        const bool in_check = ss->in_check = pos.in_check();

        pv_len_[ply] = 0;
        if (nodes >= next_poll_) poll();
        if (stopped_) return 0;
        if constexpr (PV_NODE) sel_depth_ = std::max(sel_depth_, ply + 1);

        if (drawn(ply)) return draw_score();
        if (ply >= MAX_PLY - 2) return in_check ? SCORE_DRAW : evaluate(ply);

        const u64 tt_key = pos.tt_key();
        TTData tte;
        TTEntry* slot = tt.probe(tt_key, tte, ply, pos.rule50);
        const bool tt_pv = PV_NODE || tte.pv;
        if (!PV_NODE && tte.score != SCORE_NONE && (tte.bound & (tte.score >= beta ? BOUND_LOWER : BOUND_UPPER)) &&
            pos.rule50 < 90)
            return tte.score;

        int raw = SCORE_NONE, best, futility;
        if (in_check) {
            ss->static_eval = SCORE_NONE;
            best = futility = -SCORE_INF;
        } else {
            raw = tte.eval != SCORE_NONE ? tte.eval : evaluate(ply);
            best = ss->static_eval = corrected(raw, correction(pos, ss));
            if (tte.score != SCORE_NONE && !is_mate(tte.score) && (tte.bound & (tte.score > best ? BOUND_LOWER : BOUND_UPPER)))
                best = tte.score;
            if (best >= beta) {
                if (!is_mate(best) && !is_mate(beta)) best = (best + beta) / 2;
                if (!tte.hit) tt.store(slot, tt_key, best, raw, NO_MOVE, DEPTH_QS, BOUND_LOWER, false, ply);
                return best;
            }
            alpha = std::max(alpha, best);
            futility = ss->static_eval + param::qs_futility;
        }

        const PieceTo* cont[6];
        for (int i = 0; i < 6; ++i) cont[i] = (ss - 1 - i)->cont;
        MovePicker picker(pos, *hist, cont, tte.move, NO_MOVE, !in_check, 0);
        Move best_move;
        int moves = 0;
        bool skip_quiets = false;

        while (const Move m = picker.next(skip_quiets)) {
            ++moves;
            if (best > -MATE_BOUND) {
                if (in_check) {
                    if (picker.in_bad_noisy() && moves > 2) break;
                } else {
                    if (picker.in_bad_noisy()) break;
                    if (!m.is_promo() && m.to() != (ss - 1)->move.to()) {
                        const int gain = futility + SEE_VALUE[pos.captured_type(m)];
                        if (gain <= alpha) {
                            best = std::max(best, gain);
                            continue;
                        }
                        if (futility <= alpha && !pos.see_ge(m, 1)) {
                            best = std::max(best, futility);
                            continue;
                        }
                    }
                    if (!pos.see_ge(m, -param::qs_see)) continue;
                }
            }
            make(ply, ss, m);
            const int score = -qsearch<NT>(-beta, -alpha, ply + 1);
            if (stopped_) return 0;
            if (score > best) {
                best = score;
                if (score > alpha) {
                    best_move = m;
                    if constexpr (PV_NODE) update_pv(ply, m);
                    if (score >= beta) break;
                    alpha = score;
                }
            }
            // One quiet evasion is enough once we are not getting mated.
            if (in_check && best > -MATE_BOUND) skip_quiets = true;
        }

        if (in_check && !moves) return -SCORE_MATE + ply;
        // Only bare king-and-pawn sides are realistically stalemated here.
        if (!in_check && !moves && !pos.has_non_pawns(pos.stm) && !has_legal_move(pos)) return SCORE_DRAW;

        if (best >= beta && !is_mate(best) && !is_mate(beta)) best = (best + beta) / 2;
        tt.store(slot, tt_key, best, raw, best_move, DEPTH_QS, best >= beta ? BOUND_LOWER : BOUND_UPPER, tt_pv, ply);
        return best;
    }
};

}  // namespace LARK_NS
