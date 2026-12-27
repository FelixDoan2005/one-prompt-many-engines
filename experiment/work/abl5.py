S, H, M, P, R = "search.h", "history.h", "movepick.h", "position.h", "params.h"
VARIANTS = {
 "b5": [],
 "ttnode": [(S, "(tte.bound & (tte.score >= beta ? BOUND_LOWER : BOUND_UPPER)) && pos.rule50 < 90) {\n            if (tte.score >= beta && tte.move", "(tte.bound & (tte.score >= beta ? BOUND_LOWER : BOUND_UPPER)) && pos.rule50 < 90 && (cut_node == (tte.score >= beta) || depth > 5)) {\n            if (tte.score >= beta && tte.move")],
 "lmr3": [(S, "if (selective && depth >= 2 && moves > 1 + ROOT_NODE) {", "if (selective && depth >= 2 && moves > 1 + PV_NODE + ROOT_NODE) {")],
 "cutneg3": [(S, "extension = -2;", "extension = -3;")],
 "pvnobase": [(S, "if (PV_NODE) r -= 512;", "")],
 "improve2": [(S, "if (!improving) r += param::lmr_improving;", "if (!improving) r += param::lmr_improving;\n                if (!in_check && ss->static_eval + param::fut_base < alpha_in) r += 400;")],
 "corrw": [(S, "const int bonus = std::clamp(diff * depth / 8, -CORR_MAX / 4, CORR_MAX / 4);", "const int bonus = std::clamp(diff * std::min(depth, 16) / 5, -CORR_MAX / 4, CORR_MAX / 4);")],
 "corrslow": [(S, "const int bonus = std::clamp(diff * depth / 8, -CORR_MAX / 4, CORR_MAX / 4);", "const int bonus = std::clamp(diff * depth / 13, -CORR_MAX / 4, CORR_MAX / 4);")],
 "blend": [(S, "            best = (best * depth + beta) / (depth + 1);", "            best = (best * depth + beta * 3) / (depth + 3);")],
 "qsblend": [(S, "        if (best >= beta && !is_mate(best) && !is_mate(beta)) best = (best + beta) / 2;\n        tt.store(", "        tt.store(")],
 "hind_pv": [(S, "if (selective && parent_known && !PV_NODE) {", "if (selective && parent_known) {")],
 "faillow_half": [(S, "            const int bonus = history_bonus(depth);\n            const Move prior", "            const int bonus = history_bonus(depth) / 2;\n            const Move prior")],
 "faillow_more": [(S, "gravity(hist->quiet_entry(pos_[ply - 1], prior), bonus / 2);", "gravity(hist->quiet_entry(pos_[ply - 1], prior), bonus);\n            if (type_of((ss - 1)->piece_to >> 6) != PAWN) gravity(hist->pawn_table(pos_[ply - 1])[(ss - 1)->piece_to >> 6][prior.to()], bonus);")],
 "ttdepth_ext": [(S, "tte.depth >= depth - 3 && (tte.bound & BOUND_LOWER) && !is_mate(tte.score)) {", "tte.depth >= depth - 4 && (tte.bound & BOUND_LOWER) && !is_mate(tte.score)) {")],
 "seeq": [(S, "if (!pos.see_ge(m, -param::see_quiet * lmr_depth * lmr_depth)) continue;", "if (!pos.see_ge(m, -param::see_quiet * lmr_depth * lmr_depth - 20 * lmr_depth)) continue;")],
}
