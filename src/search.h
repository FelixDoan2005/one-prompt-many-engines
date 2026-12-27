// Single-threaded principal variation search with iterative deepening.
#pragma once

#include "classical.h"
#include "endings.h"
#include "movepick.h"
#include "nnue.h"
#include "tt.h"

namespace LARK_NS {

// Test builds define LARK_PLAIN to turn off every selective technique, leaving
// a principal variation search that must match a brute-force minimax.
#if defined(LARK_PLAIN)
constexpr bool SELECTIVE = false;
#else
constexpr bool SELECTIVE = true;
#endif

struct Limits {
    bool clock = false;      // time_ms and inc_ms are valid
    i64 time_ms = 0;
    i64 inc_ms = 0;
    int moves_to_go = 0;
    i64 move_time_ms = -1;
    int depth = 0;
    u64 nodes = 0;           // hard node limit
    u64 soft_nodes = 0;      // checked between iterations (data generation)
    u64 soft_noisy = 0;      // the same while the best move is a capture
    bool infinite = false;
    std::vector<Move> search_moves;
};

struct SearchResult {
    Move best{};
    int score = 0;
    int depth = 0;
    u64 nodes = 0;
};

// `now` points at the current key inside the list of earlier keys. Repeating a
// position that arose inside the search counts at once; one from the game must
// have occurred twice already. `limit` stops at the last irreversible or null
// move.
inline bool repeats(const u64* now, int limit, int ply) {
    int seen = 0;
    for (int back = 4; back <= limit; back += 2)
        if (now[-back] == *now && (back < ply || ++seen == 2)) return true;
    return false;
}

class Searcher {
    enum NodeType { NON_PV, PV, ROOT };

    struct Stack {
        PieceTo* cont = nullptr;  // continuation table of the move made here
        PieceTo* corr = nullptr;
        Move move{};              // move made from this node, NO_MOVE for null
        Move excluded{};
        Move killer{};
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
    int root_window_ = 1;
    // With at most four pieces at the root, mates and zugzwang matter more than
    // the static evaluation, so the first few iterations search every move, as
    // long as they take only a small part of the time or nodes allowed.
    static constexpr int FULL_WIDTH_DEPTH = 7;
    bool tiny_ = false;
    bool full_width_ = false;
    MoveList root_moves_;
    u64 root_nodes_[4096]{};
    Move root_best_{};
    int root_score_ = 0;
    std::vector<Move> root_pv_;
    int optimism_[2]{};       // small evaluation bonus for the side that stands better
    int last_score_ = SCORE_NONE;  // result of the previous search in this game
    // Milliseconds lately lost to other programs: the longest pause between two
    // looks at the clock, or time that passed outside this program.
    double stall_ms_ = 0;
    double expected_ms_ = -1;  // our clock at the next move if nothing is lost
    int expected_ply_ = -1;
    i64 last_poll_us_ = 0;

    i32 lmr_[2][64][64];

   public:
    TranspositionTable tt;
    std::unique_ptr<Histories> hist = std::make_unique<Histories>();
    std::unique_ptr<nnue::Evaluator> net = std::make_unique<nnue::Evaluator>();
    std::atomic<bool> stop{false};
    bool verbose = true;
    bool use_nnue = nnue::AVAILABLE;
    int overhead_ms = 30;
    int contempt = 0;
    u64 nodes = 0;

    explicit Searcher(std::size_t mb = 32) : tt(mb) {
        new_game();
        init_reductions();
    }

    void init_reductions() {
#if defined(LARK_TUNE)
        const int values[4] = {param::see_knight, param::see_bishop, param::see_rook, param::see_queen};
        std::copy(values, values + 4, SEE_VALUE + KNIGHT);
#endif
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
        last_score_ = SCORE_NONE;
        stall_ms_ = 0;
        expected_ms_ = -1;
    }

    i64 elapsed_us() const {
#if defined(LARK_TUNE)
        // Test builds can count nodes instead of time, so that clock handling
        // is tuned reproducibly on a busy machine.
        if (param::node_clock) return i64(nodes) * 1000 / param::node_clock;
#endif
        return now_us() - start_us_;
    }

    // Static evaluation of any position, outside a search.
    int evaluate_position(const Position& p) {
        pos_[0] = p;
        net->reset(p);
        return evaluate(0);
    }

    // Score of a position after captures are settled, outside a search.
    int settled_score(const Position& p) {
        if (!stack_[0].cont) reset_stack();
        pos_[0] = p;
        net->reset(p);
        root_key_ = 0;
        keys_[0] = p.key;
        stopped_ = false;
        next_poll_ = ~0ULL;
        return qsearch<PV>(-SCORE_INF, SCORE_INF, 0);
    }

    // `history` holds the keys of the positions before the root, oldest first.
    SearchResult run(const Position& root, const std::vector<u64>& history, const Limits& limits, i64 start_us) {
        lim_ = limits;
        start_us_ = start_us;
        stopped_ = false;
        nodes = 0;
        nmp_min_ply_ = 0;
        sel_depth_ = 0;
        tiny_ = root.piece_count() <= 4;
        tt.new_search();

        const std::size_t keep = std::min<std::size_t>(history.size(), MAX_KEYS);
        std::copy(history.end() - std::ptrdiff_t(keep), history.end(), keys_.begin());
        root_key_ = int(keep);
        keys_[keep] = root.key;
        pos_[0] = root;
        net->reset(root);

        reset_stack();
        if (lim_.clock) std::memset(root_nodes_, 0, sizeof(root_nodes_));  // only the clock looks at them
        std::memset(hist->low_ply, 0, sizeof(hist->low_ply));
        if (param::quiet_fade)
            for (auto& side : hist->quiet)
                for (auto& t : side)
                    for (i16& v : t) v = i16(v - std::clamp<int>(v * param::quiet_fade / 256, -HIST_MAX / 8, HIST_MAX / 8));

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
        last_poll_us_ = 0;
        root_best_ = root_moves_[0];
        root_score_ = 0;
        root_pv_.assign(1, root_best_);
        optimism_[WHITE] = optimism_[BLACK] = 0;

        iterate(result);
        expected_ms_ = lim_.clock && !lim_.moves_to_go ? double(lim_.time_ms + lim_.inc_ms) - double(elapsed_us()) / 1000 : -1;
        last_score_ = is_mate(result.score) ? SCORE_NONE : result.score;
        result.best = root_best_;
        result.nodes = nodes;
        return result;
    }

   private:
    void reset_stack() {
        for (Stack& s : stack_) {
            s = Stack{};
            s.cont = &hist->cont[12 * 64];
            s.corr = &hist->corr_cont[12 * 64];
        }
    }

    // ---- clock -------------------------------------------------------------

    void plan_time() {
        soft_us_ = hard_us_ = INT64_MAX / 4;
        if (lim_.move_time_ms >= 0) {
            hard_us_ = std::max<i64>(1, lim_.move_time_ms - std::min<i64>(overhead_ms / 2, lim_.move_time_ms / 8 + 1)) * 1000;
            soft_us_ = hard_us_;
        } else if (lim_.clock) {
            const double left = double(std::max<i64>(1, lim_.time_ms - overhead_ms));
            const double inc = double(lim_.inc_ms);
            const int ply = 2 * (pos_[0].full_move - 1) + pos_[0].stm;
            stall_ms_ *= 0.95;
            if (expected_ms_ >= 0 && ply == expected_ply_) stall_ms_ = std::max(stall_ms_, std::min(1000.0, expected_ms_ - double(lim_.time_ms)));
            expected_ply_ = ply + 2;
            double soft, hard;
            if (lim_.moves_to_go > 0) {
                const double n = std::min(lim_.moves_to_go, 40);
                soft = left / (n + 1.0) + 0.75 * inc;
                hard = lim_.moves_to_go == 1 ? 0.8 * left : std::min(0.5 * left, 4.0 * soft);
            } else {
                soft = left * 10.0 / param::tm_div + inc * param::tm_inc / 100.0;
                // Later moves may get a larger share of what is left.
                if (param::tm_ply) soft *= 1.0 + param::tm_ply * (std::min(ply, 100) - 40) / 10000.0;
                hard = std::min(0.4 * left, soft * param::tm_hard / 10.0);
                // Keep a reserve, because an interruption by other programs can
                // last long. Where that has happened, keep a larger one and think
                // less than the increment gives back until the clock has recovered.
                if (stall_ms_ > 8) {
                    const double reserve = 8.0 * overhead_ms + 4 * stall_ms_;
                    soft *= std::clamp(left / (1.5 * reserve), 0.15, 1.0);
                    hard = std::min(hard, std::max(left - reserve, 0.1 * left));
                }
                hard = std::min(hard, std::max(left - 8.0 * overhead_ms, 0.25 * left));
            }
            soft = std::min(soft, 0.7 * left);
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
        } else if (hard_us_ < INT64_MAX / 4) {
            const i64 now = elapsed_us();
            stall_ms_ = std::max(stall_ms_, double(now - last_poll_us_) / 1000);
            last_poll_us_ = now;
            if (now >= hard_us_) stopped_ = true;
        }
    }

    bool barely_started() const {
        if (lim_.nodes && nodes > lim_.nodes / 32) return false;
        if (lim_.soft_nodes && nodes > lim_.soft_nodes / 32) return false;
        return elapsed_us() < soft_us_ / 32;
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
            full_width_ = tiny_ && root_depth_ <= FULL_WIDTH_DEPTH && barely_started();
            int alpha = -SCORE_INF, beta = SCORE_INF, delta = param::asp_delta;
            if (root_depth_ >= 4 && !is_mate(average)) {
                delta += average * average / (100 * param::asp_avg);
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
            if (param::eval_optimism) {
                const int us = pos_[0].stm;
                optimism_[us] = param::eval_optimism * average / (std::abs(average) + 100);
                optimism_[us ^ 1] = -optimism_[us];
            }
            stability = root_best_ == previous_best ? stability + 1 : 0;
            previous_best = root_best_;

            if (lim_.infinite) continue;
            if (lim_.soft_nodes && nodes >= (lim_.soft_noisy && root_best_.is_noisy() ? lim_.soft_noisy : lim_.soft_nodes)) break;
            if (lim_.clock) {
                const double used = double(elapsed_us());
                if (root_moves_.size == 1 && root_depth_ >= 6) break;
                if (is_mate(score) && root_depth_ > 2 * (SCORE_MATE - std::abs(score)) + 4) break;
                double scale = 1.0;
                if (root_depth_ >= 6) {
                    const double share = double(root_nodes_[root_best_.from_to()]) / double(std::max<u64>(1, nodes));
                    scale *= param::tm_node_base / 100.0 - share * param::tm_node_mult / 100.0;
                    scale *= 1.0 + param::tm_stability / 1000.0 * (4 - std::min(stability, 8));
                    scale *= std::clamp(1.0 + (previous_score - score) * param::tm_drop / 10000.0, 0.85, 1.45);
                    if (param::tm_fall && last_score_ != SCORE_NONE)
                        scale *= std::clamp(1.0 + (last_score_ - score) * param::tm_fall / 10000.0, 0.85, 1.45);
                }
                if (used >= double(soft_us_) * scale) break;
            }
            previous_score = root_depth_ < 3 ? score : (previous_score * 2 + score) / 3;
        }
        // An interrupted iteration may already have proven a better move. Report
        // either way so the last line carries the final node count and time.
        if (stopped_) {
            if (root_best_ != reported || !result.depth) result.score = root_score_;
            report(std::max(1, result.depth), result.score, root_pv_);
        }
    }

    // ---- helpers ---------------------------------------------------------------

    int evaluate(int ply) {
        const Position& p = pos_[ply];
        // Not damped by the fifty-move counter: older hash entries with a lower count
        // would look better and lead back to earlier positions.
        if (const int s = bare_king_score(p); s != SCORE_NONE) return s;
        int v = use_nnue ? net->evaluate(pos_.data(), ply) : classical_eval(p);
        const int material = popcount(p.by_type[PAWN]) + 3 * popcount(p.by_type[KNIGHT] | p.by_type[BISHOP]) +
                             5 * popcount(p.by_type[ROOK]) + 9 * popcount(p.by_type[QUEEN]);
        v = v * (param::mat_base + param::mat_mult * material) / 1024;
        if (SELECTIVE && param::eval_optimism) v += optimism_[p.stm] * material / 64;
        v = v * (param::rule50_div - std::min<int>(p.rule50, 100)) / param::rule50_div;
        return std::clamp(v, -EVAL_LIMIT + 1, EVAL_LIMIT - 1);
    }

    // Own pieces that a cheaper enemy piece attacks, or that hang. Only known
    // where this node computed its evaluation; otherwise nothing is reported.
    u64 threatened(const Position& p, int ply) const {
        const AttackMaps* const m = net->attacks(ply);
        if (!m) return 0;
        const int us = p.stm, them = us ^ 1;
        const u64* const a = m->by[them];
        const u64 minor = a[PAWN], rook = minor | a[KNIGHT] | a[BISHOP], queen = rook | a[ROOK];
        const u64 pieces = p.by_color[us] & ~p.by_type[PAWN] & ~p.by_type[KING];
        return ((p.by_type[KNIGHT] | p.by_type[BISHOP]) & minor & pieces) | (p.by_type[ROOK] & rook & pieces) |
               (p.by_type[QUEEN] & queen & pieces) | (pieces & m->every[them] & ~m->every[us]);
    }

    // A tiny jitter keeps the search from being blind to different drawing lines.
    // With contempt set, the side at the root counts a draw as slightly bad.
    int draw_score(int ply) const {
        return SELECTIVE ? int(nodes & 2) - 1 + (ply & 1 ? contempt : -contempt) : SCORE_DRAW;
    }

    bool repeated(int ply) const {
        const Position& p = pos_[ply];
        const int here = root_key_ + ply;
        return repeats(keys_.data() + here, std::min<int>({p.rule50, p.null_plies, here}), ply);
    }

    // Can the side to move reach an earlier position with one reversible move?
    bool can_repeat(int ply) const {
        const Position& p = pos_[ply];
        const int here = root_key_ + ply;
        const int limit = std::min<int>({p.rule50, p.null_plies, here});
        for (int back = 3; back <= limit; back += 2) {
            const int s = CYCLES.find(p.key ^ keys_[here - back]);
            if (!s || (ATT.between[s & 63][s >> 6] & p.occ())) continue;
            if (back < ply) return true;
            // Before the root the earlier position must itself be a repeat.
            for (int b = back + 4; b <= limit; b += 2)
                if (keys_[here - b] == keys_[here - back]) return true;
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
        const Position& q = pos_[ply + 1];
        const Histories& h = *hist;
        __builtin_prefetch(&h.corr_pawn[q.stm][q.pawn_key % CORR_SIZE]);
        __builtin_prefetch(&h.corr_minor[q.stm][q.minor_key % CORR_SIZE]);
        __builtin_prefetch(&h.corr_non_pawn[q.stm][WHITE][q.non_pawn_key[WHITE] % CORR_SIZE]);
        __builtin_prefetch(&h.corr_non_pawn[q.stm][BLACK][q.non_pawn_key[BLACK] % CORR_SIZE]);
        __builtin_prefetch(&(*(ss - 1)->corr)[piece_to >> 6][piece_to & 63]);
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
                                                          [(ss - 1)->piece_to & 63] +
                      (param::corr_cont4 ? param::corr_cont4 * (*(ss - 4)->corr)[(ss - 1)->piece_to >> 6 == 12 ? 0 : (ss - 1)->piece_to >> 6]
                                                                                [(ss - 1)->piece_to & 63]
                                         : 0);
        return c / 2048;
    }

    void update_correction(const Position& p, const Stack* ss, int diff, int depth) {
        const int us = p.stm;
        Histories& h = *hist;
        const int bonus = std::clamp(diff * depth * param::corr_rate / 256, -param::corr_step, param::corr_step);
        gravity<CORR_MAX>(h.corr_pawn[us][p.pawn_key % CORR_SIZE], bonus);
        gravity<CORR_MAX>(h.corr_minor[us][p.minor_key % CORR_SIZE], bonus);
        gravity<CORR_MAX>(h.corr_non_pawn[us][WHITE][p.non_pawn_key[WHITE] % CORR_SIZE], bonus);
        gravity<CORR_MAX>(h.corr_non_pawn[us][BLACK][p.non_pawn_key[BLACK] % CORR_SIZE], bonus);
        if ((ss - 1)->move) gravity<CORR_MAX>((*(ss - 2)->corr)[(ss - 1)->piece_to >> 6][(ss - 1)->piece_to & 63], bonus);
        if (param::corr_cont4 && (ss - 1)->move)
            gravity<CORR_MAX>((*(ss - 4)->corr)[(ss - 1)->piece_to >> 6][(ss - 1)->piece_to & 63], bonus);
    }

    static int corrected(int raw, int correction) {
        return std::clamp(raw + correction, -EVAL_LIMIT + 1, EVAL_LIMIT - 1);
    }

    void update_continuations(Stack* ss, int pc, int to, int bonus) {
        constexpr int BACK[5] = {1, 2, 3, 4, 6};
#if !defined(LARK_TUNE)
        constexpr
#endif
            int SHARE[5] = {param::share_1, param::share_2, param::share_3, param::share_4, param::share_6};
        for (int i = 0; i < 5; ++i)
            if ((ss - BACK[i])->move) gravity((*(ss - BACK[i])->cont)[pc][to], bonus * SHARE[i] / 64);
    }

    void update_quiet(const Position& p, Stack* ss, Move m, int bonus) {
        const int pc = p.board[m.from()];
        gravity(hist->quiet_entry(p, m), bonus * param::share_quiet / 64);
        const int ply = int(ss - stack_.data()) - BEFORE;
        if (ply < 4) gravity(hist->low_ply[ply][m.from_to()], bonus * param::share_low / 64);
        gravity(hist->pawn_table(p)[pc][m.to()], bonus * param::share_pawn / 64);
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
            if (drawn(ply)) return draw_score(ply);
            if (ply >= MAX_PLY - 2) return in_check ? SCORE_DRAW : evaluate(ply);
            alpha = std::max(alpha, -SCORE_MATE + ply);
            beta = std::min(beta, SCORE_MATE - ply - 1);
            if (alpha >= beta) return alpha;
            if (SELECTIVE && alpha < (ply & 1 ? contempt : -contempt) && pos.rule50 >= 3 && can_repeat(ply)) {
                alpha = draw_score(ply);
                if (alpha >= beta) return alpha;
            }
        }
        const int alpha_in = alpha;
        if constexpr (ROOT_NODE) root_window_ = std::max(1, beta - alpha);
        const bool selective = SELECTIVE && !full_width_;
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

        // At low depth a table result only cuts if it agrees with what this node
        // is expected to do; a surprise is cheap to verify and often pays off.
        if (SELECTIVE && !PV_NODE && tte.score != SCORE_NONE && tte.depth >= depth &&
            (tte.bound & (tte.score >= beta ? BOUND_LOWER : BOUND_UPPER)) && pos.rule50 < 90 &&
            (cut_node == (tte.score >= beta) || depth > param::tt_free_depth)) {
            if (tte.score >= beta && tte.move && !tt_noisy && pos.is_legal(tte.move))
                update_quiet(pos, ss, tte.move, history_bonus(depth) * param::bonus_hash / 64);
            if (param::malus_parent_hash && tte.score >= beta && (ss - 1)->move && !(ss - 1)->move.is_noisy() && (ss - 1)->move_count < 4)
                update_continuations(ss - 1, (ss - 1)->piece_to >> 6, (ss - 1)->move.to(), -history_malus(depth) * param::malus_parent_hash / 64);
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
        const bool worse = parent_known && ss->static_eval + (ss - 1)->static_eval > 0;  // the last move did not help the opponent

        // Quiet moves that improve the evaluation at once are worth trying earlier.
        if (selective && param::gain_mult && parent_known && (ss - 1)->move && !(ss - 1)->move.is_noisy()) {
            const int gain = -(ss->static_eval + (ss - 1)->static_eval) * param::gain_mult / 4 + param::gain_base;
            gravity(hist->quiet_entry(pos_[std::size_t(ply - 1)], (ss - 1)->move), std::clamp(gain, -param::gain_max, param::gain_max));
        }

        // Undo part of a reduction that the evaluation does not support.
        if (selective && parent_known && !PV_NODE) {
            if ((ss - 1)->reduction >= 3 && ss->static_eval + (ss - 1)->static_eval < param::hindsight_up) ++depth;
            else if ((ss - 1)->reduction >= 1 && depth >= 2 && ss->static_eval + (ss - 1)->static_eval > param::hindsight_down) --depth;
        }

        // ---- whole-node pruning ----
        if (selective && !PV_NODE && !in_check && !excluded && !is_mate(beta)) {
            if (depth <= param::razor_depth && eval + param::razor_base + param::razor_mult * depth * depth <= alpha) {
                const int s = qsearch<NON_PV>(alpha, alpha + 1, ply);
                if (stopped_) return 0;
                if (s <= alpha) return s;
            }

            const int margin = param::rfp_margin * depth - param::rfp_improving * improving - param::rfp_worse * worse +
                               (ss - 1)->hist_score * param::rfp_parent / 8192 + std::abs(corr) * param::rfp_corr / 64 +
                               (param::rfp_threat && threatened(pos, ply) ? param::rfp_threat : 0);
            if (!ss->tt_pv && depth <= param::rfp_depth && eval - std::max(margin, param::rfp_floor) >= beta && !is_mate(eval) &&
                (!tte.move || tt_noisy))
                return beta + (eval - beta) * param::blend_rfp / 192;

            if (cut_node && (ss - 1)->move && eval >= beta && ply >= nmp_min_ply_ &&
                ss->static_eval >= beta + param::nmp_margin - param::nmp_depth_margin * depth +
                                       (param::nmp_threat && threatened(pos, ply) ? param::nmp_threat : 0) &&
                pos.has_non_pawns(us)) {
                const int r = (param::nmp_base + param::nmp_depth * depth + std::min((eval - beta) * 1024 / param::nmp_div, 3072) +
                               param::nmp_improving * improving + param::nmp_noisy * tt_noisy) / 1024;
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

        // A slightly shallower result far above beta is trusted.
        if (selective && param::hash_cut < 800 && !PV_NODE && !excluded && !is_mate(beta) && tte.score != SCORE_NONE && (tte.bound & BOUND_LOWER) &&
            tte.depth >= depth - 4 && tte.score >= beta + param::hash_cut && !is_mate(tte.score) && pos.rule50 < 90)
            return beta + param::hash_cut;

        // Without a hash move the ordering is poor, so search shallower.
        if (selective && !excluded && !tte.move && depth >= param::iir_depth && (PV_NODE || cut_node))
            depth -= 1 + (param::iir_cut < 16 && cut_node && depth >= param::iir_cut);

        const PieceTo* cont[6];
        for (int i = 0; i < 6; ++i) cont[i] = (ss - 1 - i)->cont;

        // ---- ProbCut: a capture that beats beta by a margin at low depth ----
        const int pc_beta = beta + param::probcut_margin - param::probcut_improving * improving;
        if (selective && !PV_NODE && !in_check && !excluded && depth >= param::probcut_depth && !is_mate(beta) && ss->static_eval != SCORE_NONE &&
            !(tte.score != SCORE_NONE && tte.depth >= depth - 3 && tte.score < pc_beta)) {
            MovePicker picker(pos, *hist, cont, tt_noisy ? tte.move : NO_MOVE, NO_MOVE, true, 0);
            const int need = pc_beta - ss->static_eval;
            while (const Move m = picker.next(true)) {
                if (picker.in_bad_noisy()) break;
                if (!pos.see_ge(m, need)) continue;
                make(ply, ss, m);
                int s = -qsearch<NON_PV>(-pc_beta, -pc_beta + 1, ply + 1);
                if (s >= pc_beta && depth > param::probcut_reduce)
                    s = -search<NON_PV>(-pc_beta, -pc_beta + 1, depth - param::probcut_reduce, ply + 1, !cut_node);
                if (stopped_) return 0;
                if (s >= pc_beta) {
                    tt.store(slot, tt_key, s, raw, m, depth - 4, BOUND_LOWER, ss->tt_pv, ply);
                    return is_mate(s) ? s : s - (pc_beta - beta);
                }
            }
        }

        // ---- moves ----
        const AttackMaps* const maps = net->attacks(ply);
        const Position::CheckInfo checks = maps ? pos.check_info(&maps->diagonal[us ^ 1], &maps->straight[us ^ 1]) : pos.check_info();
        MovePicker picker(pos, *hist, cont, tte.move, ss->killer, false, 0, ply, &checks, maps);
        int best = -SCORE_INF, moves = 0;
        Move best_move{};
        Move quiets[64], noisies[32];
        int quiet_count = 0, noisy_count = 0;
        bool skip_quiets = false;
        const bool can_prune = selective && !ROOT_NODE && pos.has_non_pawns(us);
        const PieceTo& pawn_table = hist->pawn_table(pos);
        const u64 loose = param::lmr_threat != 0 || param::lmr_escape != 0 ? threatened(pos, ply) : 0;

        while (const Move m = picker.next(skip_quiets)) {
            if (m == excluded) continue;
            if constexpr (ROOT_NODE)
                if (!root_moves_.contains(m)) continue;
            ss->move_count = ++moves;

            const bool quiet = !m.is_noisy();
            const int pc = pos.board[m.from()], to = m.to();
            const int history = quiet ? (param::lmr_main * hist->quiet_entry(pos, m) + param::lmr_cont0 * (*cont[0])[pc][to] +
                                         param::lmr_cont1 * (*cont[1])[pc][to] + param::lmr_pawn * pawn_table[pc][to]) / 16
                                      : hist->capture_entry(pos, m) * param::cap_hist / 32;
            const bool gives_check = pos.gives_check(checks, m);
            int r = lmr_[quiet][std::min(depth, 63)][std::min(moves, 63)];

            // ---- shallow pruning ----
            if (can_prune && best > -MATE_BOUND) {
                const int lmr_depth = std::max(0, depth - 1 - (r - history * 1024 / param::lmr_hist_div / 2) / 1024);
                if (quiet) {
                    if (moves >= (param::lmp_base + param::lmp_mult * depth * depth) / (64 * (2 - improving))) skip_quiets = true;
                    if (!in_check && !gives_check && lmr_depth < param::fut_depth &&
                        ss->static_eval + param::fut_base + param::fut_mult * lmr_depth + history * param::fut_hist / 8192 + param::fut_no_best * !best_move +
                                param::fut_improving * improving + std::abs(corr) * param::fut_corr / 64 <= alpha) {
                        skip_quiets = true;
                        continue;
                    }
                    if (depth < param::hist_prune_depth && history < -param::hist_prune * depth - param::hist_prune_base) continue;
                    if (!pos.see_ge(m, -param::see_quiet * lmr_depth * lmr_depth - (param::see_quiet_hist ? std::clamp(history * param::see_quiet_hist / 1024, -200, 200) : 0))) continue;
                } else {
                    if (!in_check && !gives_check && lmr_depth < param::cap_fut_depth && !m.is_promo() &&
                        ss->static_eval + param::cap_fut_base + param::cap_fut_mult * lmr_depth + SEE_VALUE[pos.captured_type(m)] +
                                history * param::cap_fut_hist / 1008 <= alpha)
                        continue;
                    if (!pos.see_ge(m, -param::see_noisy * depth - std::clamp(history * param::see_noisy_hist / 1024, -200, 200))) continue;
                }
            }

            // ---- singular extension of the hash move ----
            int extension = 0;
            if (selective && !ROOT_NODE && m == tte.move && !excluded && depth >= param::sing_depth + ss->tt_pv && ply < 2 * root_depth_ &&
                tte.depth >= depth - param::sing_hash_depth && (tte.bound & BOUND_LOWER) && !is_mate(tte.score)) {
                const int s_beta = tte.score - (param::sing_mult + param::sing_pv * (ss->tt_pv && !PV_NODE)) * depth / 64;
                const int doubt = std::abs(corr) * param::sing_corr / 64;  // an unreliable evaluation extends sooner
                ss->excluded = m;
                const int s = search<NON_PV>(s_beta - 1, s_beta, (depth - 1) * param::sing_part / 64, ply, cut_node);
                ss->excluded = NO_MOVE;
                ss->move_count = moves;
                if (stopped_) return 0;
                if (s < s_beta) {
                    extension = 1;
                    if (!PV_NODE && s < s_beta - param::sing_double + doubt) extension = 2 + (quiet && s < s_beta - param::sing_triple + doubt);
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
            if (selective && depth >= 2 && moves > 1 + ROOT_NODE) {
                if (ss->tt_pv) r -= param::lmr_pv + param::lmr_pv_score * (tte.score != SCORE_NONE && tte.score > alpha_in) + param::lmr_pv_depth * (tte.depth >= depth);
                if (PV_NODE) r -= param::lmr_pv_node;
                if (ROOT_NODE) r -= param::lmr_root;
                if (param::lmr_loses && quiet && !pos.see_ge(m, 0)) r += param::lmr_loses;
                if (cut_node) r += param::lmr_cut + param::lmr_no_hash * !tte.move;
                if (!improving) r += param::lmr_improving;
                if (worse) r += param::lmr_worse;
                if (PV_NODE && param::lmr_window) r -= param::lmr_window * std::min(beta - alpha, root_window_) / root_window_;
                if (!in_check) {
                    const int gap = std::clamp(alpha_in - ss->static_eval, -400, 400);
                    if (gap > param::lmr_low_margin) r += param::lmr_low_eval;
                    if (!PV_NODE && gap < -150) r += param::lmr_high_eval;
                    r += gap * param::lmr_gap / 32;
                    if (improving && (ss - 2)->static_eval != SCORE_NONE && ss->static_eval > (ss - 2)->static_eval + 80)
                        r -= param::lmr_rising;
                }
                if (!PV_NODE && !cut_node) r += param::lmr_all_node;
                if (picker.in_bad_noisy()) r += param::lmr_bad_noisy;
                if (!PV_NODE && tte.score != SCORE_NONE && tte.score <= alpha_in && (tte.bound & BOUND_UPPER)) r += param::lmr_hash_low;
                if (!ROOT_NODE && (ss - 1)->move_count > 10) r -= param::lmr_parent_late;
                if (tt_noisy && quiet) r += param::lmr_tt_noisy;
                if (gives_check) r -= param::lmr_check;
                if (in_check) r -= param::lmr_in_check;
                if ((ss + 1)->cutoffs > param::cutoff_count) r += param::lmr_cutoffs;
                if (m == ss->killer) r -= param::lmr_killer;
                if (loose) r -= param::lmr_threat;
                if (quiet && loose & bit(m.from())) r -= param::lmr_escape;
                r -= std::abs(corr) * param::lmr_corr / 64;
                if (param::lmr_depth_gap && tte.move) r += std::clamp(tte.depth - depth, -4, 4) * param::lmr_depth_gap;
                r -= history * 1024 / param::lmr_hist_div;
                if (param::lmr_victim && !quiet) r -= SEE_VALUE[pos.captured_type(m)] * param::lmr_victim / 8;

                const int reduced = std::clamp(new_depth - r / 1024, 1, new_depth + PV_NODE);
                ss->reduction = std::max(0, new_depth - reduced);
                score = -search<NON_PV>(-alpha - 1, -alpha, reduced, ply + 1, true);
                ss->reduction = 0;
                if (score > alpha && reduced < new_depth) {
                    new_depth += (score > best + param::lmr_deeper + 2 * new_depth) - (score < best + param::lmr_shallower);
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
                    if (selective && depth > 2 && depth < param::raise_below && !is_mate(score)) depth -= 1;
                }
            }
            if (m != best_move) {
                if (quiet && quiet_count < 64) quiets[quiet_count++] = m;
                if (!quiet && noisy_count < 32) noisies[noisy_count++] = m;
            }
        }

        if (!moves) return excluded ? alpha : in_check ? -SCORE_MATE + ply : SCORE_DRAW;

        // ---- learning ----
        if (param::malus_parent && best >= beta && !ROOT_NODE && (ss - 1)->move && !(ss - 1)->move.is_noisy() && (ss - 1)->move_count == 1)
            update_continuations(ss - 1, (ss - 1)->piece_to >> 6, (ss - 1)->move.to(), -history_malus(depth) * param::malus_parent / 64);
        if (best_move) {
            const int bonus = history_bonus(depth + (best >= beta + param::bonus_big)), malus = history_malus(depth);
            if (!best_move.is_noisy()) {
                ss->killer = best_move;
                update_quiet(pos, ss, best_move, bonus);
                for (int i = 0; i < quiet_count; ++i) update_quiet(pos, ss, quiets[i], -malus * 64 / (64 + i * param::malus_step));
            } else {
                gravity(hist->capture_entry(pos, best_move), bonus * param::cap_bonus / 64);
                if (param::malus_noisy_cut)
                    for (int i = 0; i < std::min(quiet_count, 8); ++i) update_quiet(pos, ss, quiets[i], -malus * param::malus_noisy_cut / 64);
            }
            for (int i = 0; i < noisy_count; ++i) gravity(hist->capture_entry(pos, noisies[i]), -malus * param::cap_malus / 64);
        } else if (!ROOT_NODE && (ss - 1)->move && !(ss - 1)->move.is_noisy()) {
            // Every reply failed low: the opponent's quiet move was good.
            const int bonus = history_bonus(depth);
            const Move prior = (ss - 1)->move;
            gravity(hist->quiet_entry(pos_[ply - 1], prior), bonus * param::bonus_parent / 64);
            update_continuations(ss - 1, (ss - 1)->piece_to >> 6, prior.to(), bonus * param::bonus_parent_cont / 64);
        } else if (param::bonus_parent_cap && !ROOT_NODE && (ss - 1)->move) {
            gravity(hist->capture_entry(pos_[std::size_t(ply - 1)], (ss - 1)->move), history_bonus(depth) * param::bonus_parent_cap / 64);
        }

        if (SELECTIVE && best >= beta && !is_mate(best) && !is_mate(beta) && !is_mate(alpha))
            best = (best * depth * 64 + beta * param::blend_main) / (depth * 64 + param::blend_main);
        const int bound = best >= beta ? BOUND_LOWER : PV_NODE && best_move ? BOUND_EXACT : BOUND_UPPER;
        // A refutation that fails may bring its parent back onto the main line.
        if (selective && param::pv_inherit < 16 && !ROOT_NODE && bound == BOUND_UPPER && depth > param::pv_inherit && (ss - 1)->tt_pv) ss->tt_pv = true;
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

        if (drawn(ply)) return draw_score(ply);
        if (ply >= MAX_PLY - 2) return in_check ? SCORE_DRAW : evaluate(ply);
        if (!SELECTIVE) return has_legal_move(pos) ? evaluate(ply) : in_check ? -SCORE_MATE + ply : SCORE_DRAW;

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
                if (!is_mate(best) && !is_mate(beta)) best = (best * (64 - param::blend_qs) + beta * param::blend_qs) / 64;
                if (!tte.hit) tt.store(slot, tt_key, best, raw, NO_MOVE, DEPTH_QS, BOUND_LOWER, false, ply);
                return best;
            }
            alpha = std::max(alpha, best);
            futility = ss->static_eval + param::qs_futility;
        }

        const PieceTo* cont[6];
        for (int i = 0; i < 6; ++i) cont[i] = (ss - 1 - i)->cont;
        MovePicker picker(pos, *hist, cont, tte.move, NO_MOVE, !in_check, 0);
        Move best_move{};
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
                        if (param::qs_moves < 12 && moves > param::qs_moves) continue;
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

        if (best >= beta && !is_mate(best) && !is_mate(beta)) best = (best * (64 - param::blend_qs) + beta * param::blend_qs) / 64;
        tt.store(slot, tt_key, best, raw, best_move, DEPTH_QS, best >= beta ? BOUND_LOWER : BOUND_UPPER, tt_pv, ply);
        return best;
    }
};

}  // namespace LARK_NS
