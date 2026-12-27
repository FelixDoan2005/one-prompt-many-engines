S = "search.h"
VARIANTS = {
 "base": [],
 "no_hind": [(S, "if (selective && parent_known && !PV_NODE) {", "if (false && parent_known && !PV_NODE) {")],
 "no_razor": [(S, "if (depth <= 6 && eval + param::razor_base", "if (false && eval + param::razor_base")],
 "no_probcut": [(S, "if (selective && !PV_NODE && !in_check && !excluded && depth >= 5 &&", "if (false && !PV_NODE && !in_check && !excluded && depth >= 5 &&")],
 "no_sing": [(S, "if (selective && !ROOT_NODE && m == tte.move && !excluded", "if (false && !ROOT_NODE && m == tte.move && !excluded")],
 "no_corr": [(S, "        return c / 2048;", "        return c * 0;")],
 "no_swing": [(S, "if (parent_known && (ss - 1)->move && !(ss - 1)->move.is_noisy()) {", "if (false && (ss - 1)->move && !(ss - 1)->move.is_noisy()) {")],
 "no_nmp": [(S, "if (cut_node && (ss - 1)->move && eval >= beta", "if (false && (ss - 1)->move && eval >= beta")],
 "no_iir": [(S, "if (selective && !excluded && !tte.move && depth >= 4 && (PV_NODE || cut_node)) --depth;", "")],
 "no_prior": [(S, "} else if (!ROOT_NODE && (ss - 1)->move && !(ss - 1)->move.is_noisy()) {", "} else if (false) {")],
 "no_adecr": [(S, "if (selective && depth > 2 && depth < 13 && !is_mate(score)) depth -= 1;", "")],
 "no_rfp": [(S, "if (!ss->tt_pv && depth <= 11 && eval - std::max(margin, 12) >= beta", "if (false && eval - std::max(margin, 12) >= beta")],
}
