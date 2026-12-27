S, H, M, P, R, T = "search.h", "history.h", "movepick.h", "position.h", "params.h", "tt.h"
VARIANTS = {
 "b7": [],
 "low800": [(R, "X(lmr_low_eval, 400,", "X(lmr_low_eval, 800,")],
 "lowgrad": [(S, "if (!in_check && ss->static_eval + param::lmr_low_margin < alpha_in) r += param::lmr_low_eval;", "if (!in_check && !is_mate(alpha_in)) r += std::clamp((alpha_in - ss->static_eval) * 4, -500, 1200);")],
 "evalhigh": [(S, "if (!in_check && ss->static_eval + param::lmr_low_margin < alpha_in) r += param::lmr_low_eval;", "if (!in_check && ss->static_eval + param::lmr_low_margin < alpha_in) r += param::lmr_low_eval;\n                if (!in_check && !PV_NODE && ss->static_eval - 150 > alpha_in) r += 400;")],
 "allnode": [(S, "if (!improving) r += param::lmr_improving;\n", "if (!improving) r += param::lmr_improving;\n                if (!PV_NODE && !cut_node) r += 300;\n")],
 "impgrad": [(S, "if (!improving) r += param::lmr_improving;\n", "if (!improving) r += param::lmr_improving;\n                else if (!in_check && (ss - 2)->static_eval != SCORE_NONE && ss->static_eval > (ss - 2)->static_eval + 80) r -= 300;\n")],
 "losing_cap": [(S, "if (in_check) r -= param::lmr_in_check;", "if (in_check) r -= param::lmr_in_check;\n                if (picker.in_bad_noisy()) r += 600;")],
 "nmpany2": [(S, "if (cut_node && (ss - 1)->move && eval >= beta", "if ((ss - 1)->move && eval >= beta")],
 "nmpcap": [(S, "if (cut_node && (ss - 1)->move && eval >= beta", "if (cut_node && !(tte.move && tte.move.is_capture() && SEE_VALUE[pos.captured_type(tte.move)] > 300) && (ss - 1)->move && eval >= beta")],
 "pcdeep": [(S, "if (s >= pc_beta && depth > 5) s = -search<NON_PV>(-pc_beta, -pc_beta + 1, depth - 5, ply + 1, !cut_node);", "if (s >= pc_beta && depth > 4) s = -search<NON_PV>(-pc_beta, -pc_beta + 1, depth - 4, ply + 1, !cut_node);")],
 "dbl_quiet2": [(S, "extension = 2 + (quiet && s < s_beta - param::sing_triple);", "extension = 2 + (s < s_beta - param::sing_triple - 80 * !quiet);")],
 "extroot": [(S, "ply < 2 * root_depth_", "ply < root_depth_ * 3 / 2")],
 "tt3deep": [(S, "tte.depth >= depth - 3 && (tte.bound & BOUND_LOWER)", "tte.depth >= depth - 3 - (depth > 12) && (tte.bound & BOUND_LOWER)")],
 "histdiv": [(S, "if (!in_check && !gives_check && lmr_depth < 10 &&", "if (!in_check && !gives_check && lmr_depth < 14 &&")],
}
