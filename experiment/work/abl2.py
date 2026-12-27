S, H, M, P = "search.h", "history.h", "movepick.h", "position.h"
CUCKOO = [
 (P, "inline const char* const START_FEN", '''// Every reversible move, hashed by the key change it causes. Lets the search
// see that a repetition is one move away.
struct CycleTable {
    static constexpr int SIZE = 8192;
    u64 keys[SIZE]{};
    u16 squares[SIZE]{};

    static int first(u64 k) { return int(k & (SIZE - 1)); }
    static int second(u64 k) { return int(k >> 16 & (SIZE - 1)); }

    CycleTable() {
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
inline const CycleTable CYCLES;

inline const char* const START_FEN'''),
 (S, "    bool drawn(int ply) const {", '''    // Can the side to move reach an earlier position with one reversible move?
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

    bool drawn(int ply) const {'''),
 (S, '''            if (alpha >= beta) return alpha;
        }
        const int alpha_in = alpha;''', '''            if (alpha >= beta) return alpha;
            if (SELECTIVE && alpha < SCORE_DRAW && pos.rule50 >= 3 && can_repeat(ply)) {
                alpha = draw_score();
                if (alpha >= beta) return alpha;
            }
        }
        const int alpha_in = alpha;'''),
]
LOWPLY = [
 (H, "    PieceTo corr_cont[13 * 64];\n", "    PieceTo corr_cont[13 * 64];\n    i16 low_ply[4][4096];  // quiet moves close to the root, cleared per search\n"),
 (S, "        std::memset(root_nodes_, 0, sizeof(root_nodes_));", "        std::memset(root_nodes_, 0, sizeof(root_nodes_));\n        std::memset(hist->low_ply, 0, sizeof(hist->low_ply));"),
 (S, "        gravity(hist->quiet_entry(p, m), bonus);\n", "        gravity(hist->quiet_entry(p, m), bonus);\n        const int ply = int(ss - stack_.data()) - BEFORE;\n        if (ply < 4) gravity(hist->low_ply[ply][m.from_to()], bonus);\n"),
 (M, "    MovePicker(const Position& p, Histories& h, const PieceTo* const* cont, Move hash, Move killer, bool noisy_only, int see_margin)\n        : pos_(p),", "    MovePicker(const Position& p, Histories& h, const PieceTo* const* cont, Move hash, Move killer, bool noisy_only, int see_margin, int ply = 99)\n        : ply_(ply), pos_(p),"),
 (M, "    const Position& pos_;\n", "    int ply_;\n    const Position& pos_;\n"),
 (M, "            if (type != PAWN && type != KING) {", "            if (ply_ < 4) s += 8 * hist_.low_ply[ply_][m.from_to()] / (1 + ply_);\n            if (type != PAWN && type != KING) {"),
 (S, "MovePicker picker(pos, *hist, cont, tte.move, ss->killer, false, 0);", "MovePicker picker(pos, *hist, cont, tte.move, ss->killer, false, 0, ply);"),
]
MAT = [(S, "        v = v * (220 - std::min<int>(p.rule50, 100)) / 220;", '''        const int material = popcount(p.by_type[PAWN]) + 3 * popcount(p.by_type[KNIGHT] | p.by_type[BISHOP]) + 5 * popcount(p.by_type[ROOK]) +
                             9 * popcount(p.by_type[QUEEN]);
        v = v * (820 + 4 * material) / 1024;
        v = v * (220 - std::min<int>(p.rule50, 100)) / 220;''')]
VARIANTS = {
 "cuckoo": CUCKOO, "lowply": LOWPLY, "mat": MAT,
 "qsnofut": [(S, "                        if (gain <= alpha) {", "                        if (false && gain <= alpha) {")],
 "ttcutdepth": [(S, "tte.depth >= depth &&\n            (tte.bound & (tte.score >= beta ? BOUND_LOWER : BOUND_UPPER)) && pos.rule50 < 90) {", "tte.depth >= depth + (tte.score >= beta) &&\n            (tte.bound & (tte.score >= beta ? BOUND_LOWER : BOUND_UPPER)) && pos.rule50 < 90) {")],
 "adecr2": [(S, "if (selective && depth > 2 && depth < 13 && !is_mate(score)) depth -= 1;", "if (selective && depth > 2 && depth < 13 && !is_mate(score)) depth -= 2;")],
 "nmpany": [(S, "if (cut_node && (ss - 1)->move && eval >= beta", "if ((ss - 1)->move && eval >= beta")],
 "iir2": [(S, "if (selective && !excluded && !tte.move && depth >= 4 && (PV_NODE || cut_node)) --depth;", "if (selective && !excluded && !tte.move && depth >= 6 && cut_node) depth -= 2;\n        else if (selective && !excluded && !tte.move && depth >= 4 && PV_NODE) --depth;")],
 "nokiller": [(S, "MovePicker picker(pos, *hist, cont, tte.move, ss->killer, false, 0);", "MovePicker picker(pos, *hist, cont, tte.move, NO_MOVE, false, 0);")],
}
