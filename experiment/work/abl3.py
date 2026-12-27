S, H, M, P, R = "search.h", "history.h", "movepick.h", "position.h", "params.h"
VARIANTS = {
 # history weights in ordering and pruning
 "ord_c2": [(M, "s += 2 * (*cont_[0])[pc][to] + (*cont_[1])[pc][to] +", "s += 2 * (*cont_[0])[pc][to] + 2 * (*cont_[1])[pc][to] +")],
 "deeper_ttpv": [(S, "        const int bound = best >= beta ? BOUND_LOWER : PV_NODE", "        if (best <= alpha_in && !excluded) ss->tt_pv = ss->tt_pv || ((ss - 1)->tt_pv && depth > 3);\n        const int bound = best >= beta ? BOUND_LOWER : PV_NODE"),],
 "lmr_less": [(R, "X(lmr_quiet_base, 860,", "X(lmr_quiet_base, 500,")],
 "lmr_more": [(R, "X(lmr_quiet_base, 860,", "X(lmr_quiet_base, 1250,")],
 "rfp_tight": [(R, "X(rfp_margin, 82,", "X(rfp_margin, 62,")],
 "rfp_wide": [(R, "X(rfp_margin, 82,", "X(rfp_margin, 105,")],
 "asp_wide": [(R, "X(asp_delta, 13,", "X(asp_delta, 22,")],
 "fut_tight": [(R, "X(fut_base, 110,", "X(fut_base, 50,")],
 "qs_tight": [(R, "X(qs_futility, 170,", "X(qs_futility, 100,")],
 "lmp_more": [(R, "X(lmp_base, 4,", "X(lmp_base, 2,")],
}
SW_OFF = (S, "if (parent_known && (ss - 1)->move && !(ss - 1)->move.is_noisy()) {", "if (false && (ss - 1)->move && !(ss - 1)->move.is_noisy()) {")
VARIANTS = {
 "b3": [SW_OFF],
 "swing_small": [(S, "std::clamp(-8 * ((ss - 1)->static_eval + ss->static_eval), -1400, 1100) + 200;", "std::clamp(-3 * ((ss - 1)->static_eval + ss->static_eval), -500, 400);")],
 "swing_first": [(S, "if (parent_known && (ss - 1)->move && !(ss - 1)->move.is_noisy()) {", "if (parent_known && !tte.hit && (ss - 1)->move && !(ss - 1)->move.is_noisy()) {")],
 **{k: [SW_OFF] + v for k, v in VARIANTS.items()},
}
