S, H, M, P, R = "search.h", "history.h", "movepick.h", "position.h", "params.h"
VARIANTS = {
 "b4": [],
 # shallow bound far above beta from the table is enough
 "smallpc": [(S, "        // ---- moves ----\n        MovePicker picker(pos, *hist, cont, tte.move, ss->killer, false, 0);", '''        if (selective && !PV_NODE && !excluded && tte.score != SCORE_NONE && (tte.bound & BOUND_LOWER) && tte.depth >= depth - 4 &&
            tte.score >= beta + 380 && !is_mate(beta) && !is_mate(tte.score))
            return beta + 380;

        // ---- moves ----
        MovePicker picker(pos, *hist, cont, tte.move, ss->killer, false, 0);''')],
 "oppworse": [(S, "const int margin = param::rfp_margin * depth - param::rfp_improving * improving + std::abs(corr) / 2;",
   "const bool worsening = parent_known && ss->static_eval + (ss - 1)->static_eval > 0;\n            const int margin = param::rfp_margin * depth - param::rfp_improving * improving - 25 * worsening + std::abs(corr) / 2;")],
 "nottcut": [(S, "if (cut_node) r += param::lmr_cut;", "if (cut_node) r += param::lmr_cut + 900 * !tte.move;")],
 "statrfp": [(S, "const int margin = param::rfp_margin * depth - param::rfp_improving * improving + std::abs(corr) / 2;",
   "const int margin = param::rfp_margin * depth - param::rfp_improving * improving + std::abs(corr) / 2 + (ss - 1)->hist_score / 400;")],
 "qschecks": [(S, "        MovePicker picker(pos, *hist, cont, tte.move, NO_MOVE, !in_check, 0);\n        Move best_move;\n        int moves = 0;", "        MovePicker picker(pos, *hist, cont, tte.move, NO_MOVE, !in_check, 0);\n        Move best_move;\n        int moves = 0;"),],
 "nmp_nomargin": [(S, "ss->static_eval >= beta + param::nmp_margin - param::nmp_depth_margin * depth", "ss->static_eval >= beta - 30 - param::nmp_depth_margin * depth")],
 "nmp_more": [(R, "X(nmp_base, 4,", "X(nmp_base, 5,")],
 "rfp_noimp_tt": [(S, "eval - std::max(margin, 12) >= beta && !is_mate(eval) &&\n                (!tte.move || tt_noisy))", "eval - std::max(margin, 12) >= beta && !is_mate(eval))")],
 "sing_shallow": [(S, "depth >= 6 + ss->tt_pv && ply < 2 * root_depth_", "depth >= 5 + ss->tt_pv && ply < 2 * root_depth_")],
 "pv_double": [(S, "if (!PV_NODE && s < s_beta - param::sing_double) extension = 2 + (quiet && s < s_beta - param::sing_triple);", "if (s < s_beta - param::sing_double - 60 * PV_NODE) extension = 2 + (quiet && !PV_NODE && s < s_beta - param::sing_triple);")],
 "malus_depth": [(S, "for (int i = 0; i < quiet_count; ++i) update_quiet(pos, ss, quiets[i], -malus);", "for (int i = 0; i < quiet_count; ++i) update_quiet(pos, ss, quiets[i], -malus * 32 / (32 + i * 2));")],
 "hist_main1": [(M, "int s = 2 * hist_.quiet_entry(pos_, m) + 2 * pawn[pc][to];", "int s = hist_.quiet_entry(pos_, m) + 2 * pawn[pc][to];")],
 "check_ext": [(S, "            const u64 nodes_before = nodes;\n            ss->hist_score = history;", "            if (!extension && gives_check && PV_NODE && !ROOT_NODE && ply < 2 * root_depth_ && pos.see_ge(m, 0)) extension = 1;\n            const u64 nodes_before = nodes;\n            ss->hist_score = history;")],
 "corr_lmr0": [(R, "X(lmr_corr, 1100,", "X(lmr_corr, 0,")],
 "fail_soft_tt": [(S, "            best = (best * depth + beta) / (depth + 1);", "            best = (best + beta) / 2;")],
}
del VARIANTS["qschecks"]
