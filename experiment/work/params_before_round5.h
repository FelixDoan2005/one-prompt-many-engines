// Search constants. Release builds see compile-time constants; builds with
// LARK_TUNE expose every one as a UCI spin option for the tuner.
#pragma once

#include "common.h"

// name, value, minimum, maximum, tuning step
#define LARK_PARAMS(X)                    \
    X(asp_delta, 17, 5, 40, 3)            \
    X(asp_grow, 47, 16, 128, 8)           \
    X(tt_free_depth, 5, 0, 12, 1)         \
    X(rfp_depth, 11, 6, 16, 1)            \
    X(rfp_worse, 5, -60, 60, 6)           \
    X(rfp_parent, -3, -40, 40, 5)          \
    X(rfp_margin, 68, 40, 140, 8)         \
    X(rfp_improving, 83, 0, 160, 12)      \
    X(razor_base, 349, 100, 700, 40)      \
    X(razor_mult, 230, 80, 450, 25)       \
    X(nmp_base, 3749, 2000, 6500, 300)    \
    X(nmp_depth, 382, 100, 650, 40)       \
    X(nmp_div, 198, 80, 400, 25)          \
    X(nmp_margin, 146, 0, 400, 25)        \
    X(nmp_depth_margin, 19, 0, 40, 3)     \
    X(probcut_margin, 198, 80, 350, 20)   \
    X(probcut_improving, 47, 0, 120, 10)  \
    X(iir_depth, 4, 2, 9, 1)              \
    X(probcut_reduce, 5, 3, 7, 1)         \
    X(fut_depth, 11, 5, 16, 1)            \
    X(fut_hist, 77, 0, 200, 14)           \
    X(cap_fut_depth, 7, 3, 12, 1)         \
    X(hist_prune_depth, 7, 3, 12, 1)      \
    X(lmp_base, 271, 60, 640, 40)         \
    X(lmp_mult, 70, 25, 130, 8)           \
    X(fut_base, 79, 20, 300, 20)         \
    X(fut_mult, 94, 40, 180, 10)          \
    X(cap_fut_base, 253, 80, 500, 30)     \
    X(cap_fut_mult, 210, 80, 400, 25)     \
    X(hist_prune, 4965, 1000, 9000, 500)  \
    X(see_quiet, 21, 8, 60, 4)            \
    X(see_noisy, 109, 50, 250, 14)        \
    X(sing_depth, 6, 3, 10, 1)            \
    X(sing_part, 30, 20, 44, 3)           \
    X(sing_hash_depth, 5, 1, 7, 1)        \
    X(sing_mult, 62, 20, 130, 8)          \
    X(sing_double, 20, 2, 60, 4)          \
    X(sing_triple, 121, 40, 250, 16)      \
    X(lmr_quiet_base, 955, 300, 1800, 90) \
    X(lmr_quiet_div, 2259, 1500, 3500, 120) \
    X(lmr_noisy_base, 127, -500, 900, 90) \
    X(lmr_noisy_div, 3121, 2000, 4500, 150) \
    X(lmr_high_eval, -9, -800, 800, 110)   \
    X(lmr_gap, 1, -128, 256, 24)          \
    X(lmr_all_node, 17, -600, 900, 100)    \
    X(lmr_rising, -91, -400, 1000, 100)     \
    X(lmr_bad_noisy, -147, -400, 1400, 120)  \
    X(lmr_hash_low, -2, -400, 1000, 100)   \
    X(lmr_parent_late, 102, -500, 900, 100) \
    X(lmr_low_eval, 375, 0, 1600, 110)    \
    X(lmr_low_margin, 108, 0, 300, 20)    \
    X(lmr_pv_node, 391, 0, 1600, 110)     \
    X(lmr_in_check, 533, 0, 1500, 110)    \
    X(lmr_killer, 945, 0, 2200, 130)     \
    X(lmr_pv, 1059, 200, 2200, 120)       \
    X(lmr_cut, 1810, 400, 3200, 160)      \
    X(lmr_no_hash, 1146, 0, 2400, 140)     \
    X(lmr_improving, 828, 0, 2000, 110)   \
    X(lmr_tt_noisy, 837, 0, 2000, 110)    \
    X(lmr_check, 886, 0, 2200, 120)       \
    X(lmr_cutoffs, 844, 0, 2200, 120)     \
    X(lmr_corr, 895, 0, 3000, 160)       \
    X(lmr_hist_div, 10539, 4000, 18000, 800) \
    X(lmr_deeper, 50, 10, 120, 8)         \
    X(bonus_mult, 151, 60, 350, 18)       \
    X(bonus_base, 30, -100, 400, 30)      \
    X(bonus_max, 2030, 700, 3500, 170)    \
    X(malus_mult, 288, 60, 500, 25)       \
    X(malus_base, 107, -200, 400, 30)      \
    X(malus_max, 1461, 500, 3500, 170)    \
    X(malus_step, 1, 0, 24, 2)            \
    X(malus_noisy_cut, 1, 0, 64, 6)       \
    X(malus_parent, 11, 0, 96, 9)          \
    X(malus_parent_hash, 2, 0, 96, 9)     \
    X(bonus_hash, 27, 0, 80, 6)           \
    X(bonus_parent, 31, 0, 100, 7)        \
    X(bonus_parent_cont, 67, 0, 130, 9)   \
    X(corr_rate, 39, 8, 90, 7)            \
    X(corr_pawn, 104, 0, 250, 12)         \
    X(corr_minor, 75, 0, 250, 12)         \
    X(corr_non_pawn, 108, 0, 250, 12)      \
    X(corr_cont, 88, 0, 250, 12)          \
    X(qs_futility, 136, 50, 400, 25)      \
    X(qs_see, 34, 0, 150, 12)             \
    X(hindsight_down, 160, 40, 400, 25)   \
    X(mat_base, 878, 600, 1000, 30)       \
    X(mat_mult, 5, 0, 8, 1)               \
    X(pick_main, 24, 0, 80, 5)            \
    X(pick_pawn, 23, 0, 80, 5)            \
    X(pick_cont0, 33, 0, 80, 5)           \
    X(pick_cont1, 20, 0, 60, 4)           \
    X(pick_cont2, 6, 0, 40, 3)            \
    X(pick_cont3, 18, 0, 60, 4)           \
    X(pick_cont5, 8, 0, 40, 3)            \
    X(pick_low, 116, 0, 300, 20)          \
    X(pick_check, 13414, 0, 30000, 2000)  \
    X(pick_victim, 150, 40, 300, 16)      \
    X(lmr_main, 13, 0, 80, 5)             \
    X(lmr_cont0, 16, 0, 60, 4)            \
    X(lmr_cont1, 19, 0, 60, 4)            \
    X(lmr_pawn, 10, 0, 60, 4)             \
    X(rfp_corr, 32, 0, 100, 7)            \
    X(rfp_threat, 0, -60, 120, 10)        \
    X(nmp_threat, 0, -80, 200, 16)        \
    X(lmr_threat, 0, -600, 600, 80)       \
    X(lmr_escape, 0, -600, 1200, 90)      \
    X(lmr_pv_score, 512, 0, 1400, 110)    \
    X(lmr_pv_depth, 512, 0, 1400, 110)    \
    X(cap_fut_hist, 21, 0, 80, 6)         \
    X(see_noisy_hist, 32, 0, 100, 7)      \
    X(lmr_shallower, 8, 0, 40, 4)         \
    X(raise_below, 13, 3, 20, 1)          \
    X(bonus_big, 90, 10, 250, 16)         \
    X(sing_pv, 50, 0, 150, 10)            \
    X(worth_minor, 6562, 0, 20000, 1400)  \
    X(worth_rook, 10312, 0, 30000, 2000)  \
    X(worth_queen, 16875, 0, 45000, 3000) \
    X(see_knight, 310, 200, 450, 14)      \
    X(see_bishop, 330, 200, 450, 14)      \
    X(see_rook, 500, 350, 750, 22)        \
    X(see_queen, 950, 650, 1400, 40)      \
    X(share_1, 64, 0, 130, 9)             \
    X(share_2, 64, 0, 130, 9)             \
    X(share_3, 24, 0, 100, 8)             \
    X(share_4, 48, 0, 130, 9)             \
    X(share_6, 32, 0, 100, 8)             \
    X(share_quiet, 64, 16, 160, 12)       \
    X(share_pawn, 64, 16, 160, 12)        \
    X(share_low, 64, 16, 200, 12)         \
    X(cap_bonus, 64, 10, 160, 12)         \
    X(cap_malus, 64, 10, 160, 12)         \
    X(cap_hist, 64, 0, 160, 12)           \
    X(pick_cap_hist, 32, 0, 100, 8)       \
    X(pick_good, 26, 0, 80, 7)            \
    X(pick_see_check, 75, 0, 200, 14)     \
    X(blend_main, 64, 0, 200, 14)         \
    X(blend_qs, 32, 0, 60, 5)             \
    X(blend_rfp, 64, 0, 180, 14)          \
    X(rfp_floor, 12, 0, 60, 5)            \
    X(start_cont, 400, 0, 1500, 110)      \
    X(start_pawn, 800, 0, 2000, 140)      \
    X(corr_step, 256, 64, 600, 40)        \
    X(asp_avg, 140, 40, 400, 25)          \
    X(eval_optimism, 0, -40, 80, 6)       \
    X(nmp_improving, 0, -1024, 1024, 100) \
    X(nmp_noisy, 0, -1024, 1024, 100)     \
    X(fut_no_best, 0, -60, 160, 14)       \
    X(fut_improving, 0, -100, 100, 12)    \
    X(hist_prune_base, 0, -4000, 4000, 400) \
    X(see_quiet_hist, 0, -60, 100, 9)     \
    X(probcut_depth, 5, 3, 9, 1)          \
    X(razor_depth, 6, 1, 10, 1)           \
    X(sing_corr, 0, -60, 100, 9)          \
    X(hindsight_up, 0, -100, 160, 14)     \
    X(cutoff_count, 3, 0, 8, 1)           \
    X(lmr_depth_gap, 0, -400, 400, 40)    \
    X(tm_div, 243, 120, 400, 16)          \
    X(tm_inc, 71, 30, 100, 6)             \
    X(tm_hard, 46, 20, 90, 6)             \
    X(tm_stability, 37, 0, 100, 8)        \
    X(tm_drop, 64, 0, 150, 12)            \
    X(tm_fall, 0, -40, 120, 10)           \
    X(tm_ply, 0, -60, 100, 10)            \
    X(tm_node_base, 175, 110, 240, 8)     \
    X(tm_node_mult, 129, 60, 200, 10)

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
