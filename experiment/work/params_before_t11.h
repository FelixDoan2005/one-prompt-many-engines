// Search constants. Release builds see compile-time constants; builds with
// LARK_TUNE expose every one as a UCI spin option for the tuner.
#pragma once

#include "common.h"

// name, value, minimum, maximum, tuning step
#define LARK_PARAMS(X)                    \
    X(asp_delta, 15, 5, 40, 3)            \
    X(asp_grow, 35, 16, 128, 8)           \
    X(tt_free_depth, 6, 0, 12, 1)         \
    X(rfp_depth, 11, 6, 16, 1)            \
    X(rfp_worse, 22, -60, 60, 6)           \
    X(rfp_parent, -6, -40, 40, 5)          \
    X(rfp_margin, 49, 10, 140, 8)         \
    X(rfp_improving, 83, 0, 160, 12)      \
    X(razor_base, 345, 100, 700, 40)      \
    X(razor_mult, 251, 80, 450, 25)       \
    X(nmp_base, 3797, 2000, 6500, 300)    \
    X(nmp_depth, 417, 100, 650, 40)       \
    X(nmp_div, 212, 80, 400, 25)          \
    X(nmp_margin, 129, 0, 400, 25)        \
    X(nmp_depth_margin, 18, 0, 40, 3)     \
    X(probcut_margin, 241, 80, 350, 20)   \
    X(probcut_improving, 59, 0, 120, 10)  \
    X(iir_depth, 4, 2, 9, 1)              \
    X(probcut_reduce, 5, 3, 7, 1)         \
    X(fut_depth, 12, 5, 16, 1)            \
    X(fut_hist, 66, 0, 200, 14)           \
    X(cap_fut_depth, 7, 3, 12, 1)         \
    X(hist_prune_depth, 6, 3, 12, 1)      \
    X(lmp_base, 272, 60, 640, 40)         \
    X(lmp_mult, 78, 25, 130, 8)           \
    X(fut_base, 49, 20, 300, 20)         \
    X(fut_mult, 79, 40, 180, 10)          \
    X(cap_fut_base, 255, 80, 500, 30)     \
    X(cap_fut_mult, 229, 80, 400, 25)     \
    X(hist_prune, 4707, 1000, 9000, 500)  \
    X(see_quiet, 31, 8, 60, 4)            \
    X(see_noisy, 113, 50, 250, 14)        \
    X(sing_depth, 5, 3, 10, 1)            \
    X(sing_part, 28, 20, 44, 3)           \
    X(sing_hash_depth, 5, 1, 7, 1)        \
    X(sing_mult, 66, 20, 130, 8)          \
    X(sing_double, 19, 2, 60, 4)          \
    X(sing_triple, 110, 40, 250, 16)      \
    X(lmr_quiet_base, 916, 300, 1800, 90) \
    X(lmr_quiet_div, 2484, 1500, 3500, 120) \
    X(lmr_noisy_base, 201, -500, 900, 90) \
    X(lmr_noisy_div, 3128, 2000, 4500, 150) \
    X(lmr_high_eval, -14, -800, 800, 110)   \
    X(lmr_gap, 19, -128, 256, 24)          \
    X(lmr_all_node, 79, -600, 900, 100)    \
    X(lmr_rising, -40, -400, 1000, 100)     \
    X(lmr_bad_noisy, -21, -400, 1400, 120)  \
    X(lmr_hash_low, 69, -400, 1000, 100)   \
    X(lmr_parent_late, 187, -500, 900, 100) \
    X(lmr_low_eval, 404, 0, 1600, 110)    \
    X(lmr_low_margin, 106, 0, 300, 20)    \
    X(lmr_pv_node, 417, 0, 1600, 110)     \
    X(lmr_in_check, 560, 0, 1500, 110)    \
    X(lmr_killer, 715, 0, 2200, 130)     \
    X(lmr_pv, 1241, 200, 2200, 120)       \
    X(lmr_cut, 1989, 400, 3200, 160)      \
    X(lmr_no_hash, 1110, 0, 2400, 140)     \
    X(lmr_improving, 703, 0, 2000, 110)   \
    X(lmr_tt_noisy, 882, 0, 2000, 110)    \
    X(lmr_check, 1071, 0, 2200, 120)       \
    X(lmr_cutoffs, 867, 0, 2200, 120)     \
    X(lmr_corr, 959, 0, 3000, 160)       \
    X(lmr_hist_div, 9737, 4000, 18000, 800) \
    X(lmr_deeper, 61, 10, 120, 8)         \
    X(bonus_mult, 199, 60, 350, 18)       \
    X(bonus_base, 36, -100, 400, 30)      \
    X(bonus_max, 1853, 700, 3500, 170)    \
    X(malus_mult, 383, 60, 500, 25)       \
    X(malus_base, 238, -200, 400, 30)      \
    X(malus_max, 1389, 500, 3500, 170)    \
    X(malus_step, 3, 0, 24, 2)            \
    X(malus_noisy_cut, 12, 0, 64, 6)       \
    X(malus_parent, 24, 0, 96, 9)          \
    X(malus_parent_hash, 13, 0, 96, 9)     \
    X(bonus_hash, 26, 0, 80, 6)           \
    X(bonus_parent, 49, 0, 100, 7)        \
    X(bonus_parent_cont, 78, 0, 130, 9)   \
    X(corr_rate, 43, 8, 90, 7)            \
    X(corr_pawn, 71, 0, 250, 12)         \
    X(corr_minor, 82, 0, 250, 12)         \
    X(corr_non_pawn, 109, 0, 250, 12)      \
    X(corr_cont, 129, 0, 250, 12)          \
    X(qs_futility, 110, 50, 400, 25)      \
    X(qs_see, 21, 0, 150, 12)             \
    X(hindsight_down, 130, 40, 400, 25)   \
    X(mat_base, 874, 600, 1000, 30)       \
    X(mat_mult, 6, 0, 8, 1)               \
    X(pick_main, 16, 0, 80, 5)            \
    X(pick_pawn, 16, 0, 80, 5)            \
    X(pick_cont0, 26, 0, 80, 5)           \
    X(pick_cont1, 12, 0, 60, 4)           \
    X(pick_cont2, 5, 0, 40, 3)            \
    X(pick_cont3, 14, 0, 60, 4)           \
    X(pick_cont5, 5, 0, 40, 3)            \
    X(pick_low, 136, 0, 300, 20)          \
    X(pick_check, 16748, 0, 30000, 2000)  \
    X(pick_victim, 142, 40, 300, 16)      \
    X(lmr_main, 3, 0, 80, 5)             \
    X(lmr_cont0, 13, 0, 60, 4)            \
    X(lmr_cont1, 19, 0, 60, 4)            \
    X(lmr_pawn, 2, 0, 60, 4)             \
    X(rfp_corr, 33, 0, 100, 7)            \
    X(rfp_threat, -12, -60, 120, 10)        \
    X(nmp_threat, -19, -80, 200, 16)        \
    X(lmr_threat, -46, -600, 600, 80)       \
    X(lmr_escape, -5, -600, 1200, 90)      \
    X(lmr_pv_score, 642, 0, 1400, 110)    \
    X(lmr_pv_depth, 459, 0, 1400, 110)    \
    X(cap_fut_hist, 8, 0, 80, 6)         \
    X(see_noisy_hist, 33, 0, 100, 7)      \
    X(lmr_shallower, 7, 0, 40, 4)         \
    X(raise_below, 12, 3, 20, 1)          \
    X(bonus_big, 80, 10, 250, 16)         \
    X(sing_pv, 55, 0, 150, 10)            \
    X(worth_minor, 6122, 0, 20000, 1400)  \
    X(worth_rook, 7490, 0, 30000, 2000)  \
    X(worth_queen, 15570, 0, 45000, 3000) \
    X(see_knight, 274, 200, 450, 14)      \
    X(see_bishop, 349, 200, 450, 14)      \
    X(see_rook, 497, 350, 750, 22)        \
    X(see_queen, 1033, 650, 1400, 40)      \
    X(share_1, 63, 0, 130, 9)             \
    X(share_2, 64, 0, 130, 9)             \
    X(share_3, 25, 0, 100, 8)             \
    X(share_4, 57, 0, 130, 9)             \
    X(share_6, 36, 0, 100, 8)             \
    X(share_quiet, 58, 16, 160, 12)       \
    X(share_pawn, 59, 16, 160, 12)        \
    X(share_low, 77, 16, 200, 12)         \
    X(cap_bonus, 54, 10, 160, 12)         \
    X(cap_malus, 74, 10, 160, 12)         \
    X(cap_hist, 41, 0, 160, 12)           \
    X(pick_cap_hist, 39, 0, 100, 8)       \
    X(pick_good, 13, 0, 80, 7)            \
    X(pick_see_check, 62, 0, 200, 14)     \
    X(blend_main, 77, 0, 200, 14)         \
    X(blend_qs, 27, 0, 60, 5)             \
    X(blend_rfp, 82, 0, 180, 14)          \
    X(rfp_floor, 23, 0, 60, 5)            \
    X(start_cont, 187, 0, 1500, 110)      \
    X(start_pawn, 756, 0, 2000, 140)      \
    X(corr_step, 267, 64, 600, 40)        \
    X(asp_avg, 137, 40, 400, 25)          \
    X(eval_optimism, 6, -40, 80, 6)       \
    X(nmp_improving, -33, -1024, 1024, 100) \
    X(nmp_noisy, 5, -1024, 1024, 100)     \
    X(fut_no_best, -25, -60, 160, 14)       \
    X(fut_improving, 28, -100, 100, 12)    \
    X(hist_prune_base, 396, -4000, 4000, 400) \
    X(see_quiet_hist, 20, -60, 100, 9)     \
    X(probcut_depth, 5, 3, 9, 1)          \
    X(razor_depth, 5, 1, 10, 1)           \
    X(sing_corr, 1, -60, 100, 9)          \
    X(hindsight_up, 30, -100, 160, 14)     \
    X(cutoff_count, 3, 0, 8, 1)           \
    X(lmr_depth_gap, -150, -400, 400, 40)    \
    X(gain_mult, 9, -16, 60, 4)           \
    X(gain_base, 1, -400, 800, 50)        \
    X(gain_max, 760, 200, 3000, 120)      \
    X(lmr_worse, 2, -600, 800, 90)        \
    X(lmr_window, -92, -400, 1400, 110)     \
    X(bonus_parent_cap, 10, -32, 130, 9)   \
    X(corr_cont4, 4, -40, 160, 10)        \
    X(quiet_fade, 11, 0, 200, 12)          \
    X(lmr_victim, 1, -8, 16, 2)           \
    X(lmr_extend, 0, 0, 2, 1)             \
    X(pv_keep, 0, 0, 1, 1)                \
    X(pv_inherit, 9, 2, 16, 1)           \
    X(qs_moves, 5, 2, 12, 1)             \
    X(rule50_div, 220, 120, 400, 25)      \
    X(rule50_steps, 0, 0, 1, 1)           \
    X(eval_grain, 1, 1, 12, 1)            \
    X(iir_cut, 16, 4, 16, 1)              \
    X(hash_cut, 800, 100, 800, 60)        \
    X(fut_corr, 0, -60, 100, 9)           \
    X(lmr_root, 0, -600, 1200, 110)       \
    X(lmr_loses, 0, -400, 1200, 100)      \
    X(pick_attack, 0, 0, 16000, 1200)     \
    X(tt_age, 4, 1, 12, 1)                \
    X(tt_keep, 4, 0, 10, 1)               \
    X(tm_div, 273, 120, 400, 16)          \
    X(tm_inc, 70, 30, 100, 6)             \
    X(tm_hard, 46, 20, 90, 6)             \
    X(tm_stability, 42, 0, 100, 8)        \
    X(tm_drop, 68, 0, 150, 12)            \
    X(tm_fall, 21, -40, 120, 10)           \
    X(tm_ply, 22, -60, 100, 10)            \
    X(tm_node_base, 204, 110, 240, 8)     \
    X(tm_node_mult, 140, 60, 200, 10)

namespace LARK_NS::param {

#if defined(LARK_TUNE)
#define X(name, value, low, high, step) inline int name = value;
#else
#define X(name, value, low, high, step) inline constexpr int name = value;
#endif
LARK_PARAMS(X)
#undef X

struct Info {
    const char* name;
    int value, low, high, step;
    int* target;
};

#if defined(LARK_TUNE)
inline int node_clock = 0;  // nodes per millisecond, 0 for the real clock
#define X(name, value, low, high, step) {#name, value, low, high, step, &name},
inline const Info TABLE[] = {LARK_PARAMS(X)};
#undef X
#endif

}  // namespace LARK_NS::param
