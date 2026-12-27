S, H, M, P, R, T = "search.h", "history.h", "movepick.h", "position.h", "params.h", "tt.h"
VARIANTS = {
 "b8": [],
 "sing_shallow": [(S, "depth >= 6 + ss->tt_pv && ply < 2 * root_depth_", "depth >= 5 + ss->tt_pv && ply < 2 * root_depth_")],
 "pv_double": [(S, "if (!PV_NODE && s < s_beta - param::sing_double) extension = 2 + (quiet && s < s_beta - param::sing_triple);", "if (s < s_beta - param::sing_double - 60 * PV_NODE) extension = 2 + (quiet && !PV_NODE && s < s_beta - param::sing_triple);")],
 "malus_dep": [(S, "for (int i = 0; i < quiet_count; ++i) update_quiet(pos, ss, quiets[i], -malus);", "for (int i = 0; i < quiet_count; ++i) update_quiet(pos, ss, quiets[i], -malus * 32 / (32 + i * 2));")],
 "check_ext": [(S, "            const u64 nodes_before = nodes;\n            ss->hist_score = history;", "            if (!extension && gives_check && PV_NODE && !ROOT_NODE && ply < 2 * root_depth_ && pos.see_ge(m, 0)) extension = 1;\n            const u64 nodes_before = nodes;\n            ss->hist_score = history;")],
 "sing_d45": [(S, "search<NON_PV>(s_beta - 1, s_beta, (depth - 1) / 2, ply, cut_node);", "search<NON_PV>(s_beta - 1, s_beta, (depth - 1) * 4 / 9, ply, cut_node);")],
 "sing_neg1": [(S, "                } else if (cut_node) {\n                    extension = -2;", "                } else if (cut_node) {\n                    extension = -2;\n                } else if (tte.score <= alpha) {\n                    extension = -1;")],
 "qs_count": [(S, "                    if (!m.is_promo() && m.to() != (ss - 1)->move.to()) {\n", "                    if (!m.is_promo() && m.to() != (ss - 1)->move.to()) {\n                        if (moves > 3) continue;\n")],
 "futcont": [(S, "                        skip_quiets = true;\n                        continue;\n                    }\n                    if (depth < 7", "                        continue;\n                    }\n                    if (depth < 7")],
 "aging": [(S, "        std::memset(hist->low_ply, 0, sizeof(hist->low_ply));", "        std::memset(hist->low_ply, 0, sizeof(hist->low_ply));\n        for (auto& a : hist->quiet)\n            for (auto& b : a)\n                for (i16& v : b) v = i16(v * 3 / 4);")],
 "ttup_red": [(S, "if (tt_noisy && quiet) r += param::lmr_tt_noisy;", "if (tt_noisy && quiet) r += param::lmr_tt_noisy;\n                if (!PV_NODE && tte.score != SCORE_NONE && tte.score <= alpha_in && (tte.bound & BOUND_UPPER)) r += 400;")],
 "parent_mc": [(S, "if (tt_noisy && quiet) r += param::lmr_tt_noisy;", "if (tt_noisy && quiet) r += param::lmr_tt_noisy;\n                if (!ROOT_NODE && (ss - 1)->move_count > 10) r -= 300;")],
 "deeper2": [(S, "new_depth += (score > best + param::lmr_deeper + 2 * new_depth) - (score < best + 8);", "new_depth += (score > best + param::lmr_deeper + 2 * new_depth) - (score < best + 8 + new_depth);")],
 "corr_lmr0": [(R, "X(lmr_corr, 1100,", "X(lmr_corr, 0,")],
 "hash_ext": [(S, "            const u64 nodes_before = nodes;\n            ss->hist_score = history;", "            if (!extension && PV_NODE && !ROOT_NODE && moves == 1 && m.to() == (ss - 1)->move.to() && m.is_capture() && (ss - 1)->move && ply < 2 * root_depth_) extension = 1;\n            const u64 nodes_before = nodes;\n            ss->hist_score = history;")],
}
