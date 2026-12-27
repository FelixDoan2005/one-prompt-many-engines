// Search constants. Release builds see compile-time constants; builds with
// LARK_TUNE expose every one as a UCI spin option for the tuner.
#pragma once

#include "common.h"

// name, value, minimum, maximum, tuning step
#define LARK_PARAMS(X)                        \
    X(asp_delta, 14, 5, 40, 3)                \
    X(asp_grow, 43, 16, 128, 8)               \
    X(tt_free_depth, 7, 0, 12, 1)             \
    X(rfp_depth, 11, 6, 16, 1)                \
    X(rfp_worse, 17, -60, 60, 6)              \
    X(rfp_parent, -6, -40, 40, 5)             \
    X(rfp_margin, 48, 10, 140, 8)             \
    X(rfp_improving, 70, 0, 160, 12)          \
    X(razor_base, 328, 100, 700, 40)          \
    X(razor_mult, 274, 80, 450, 25)           \
    X(nmp_base, 3822, 2000, 6500, 300)        \
    X(nmp_depth, 414, 100, 650, 40)           \
    X(nmp_div, 183, 80, 400, 25)              \
    X(nmp_margin, 116, 0, 400, 25)            \
    X(nmp_depth_margin, 18, 0, 40, 3)         \
    X(probcut_margin, 218, 80, 350, 20)       \
    X(probcut_improving, 46, 0, 120, 10)      \
    X(iir_depth, 4, 2, 9, 1)                  \
    X(probcut_reduce, 5, 3, 7, 1)             \
    X(fut_depth, 12, 5, 16, 1)                \
    X(fut_hist, 58, 0, 200, 14)               \
    X(cap_fut_depth, 7, 3, 12, 1)             \
    X(hist_prune_depth, 6, 3, 12, 1)          \
    X(lmp_base, 290, 60, 640, 40)             \
    X(lmp_mult, 79, 25, 130, 8)               \
    X(fut_base, 31, 20, 300, 20)              \
    X(fut_mult, 55, 40, 180, 10)              \
    X(cap_fut_base, 252, 80, 500, 30)         \
    X(cap_fut_mult, 236, 80, 400, 25)         \
    X(hist_prune, 4542, 1000, 9000, 500)      \
    X(see_quiet, 32, 8, 60, 4)                \
    X(see_noisy, 112, 50, 250, 14)            \
    X(sing_depth, 5, 3, 10, 1)                \
    X(sing_part, 26, 20, 44, 3)               \
    X(sing_hash_depth, 5, 1, 7, 1)            \
    X(sing_mult, 69, 20, 130, 8)              \
    X(sing_double, 20, 2, 60, 4)              \
    X(sing_triple, 110, 40, 250, 16)          \
    X(lmr_quiet_base, 635, 300, 1800, 90)     \
    X(lmr_quiet_div, 2348, 1500, 3500, 120)   \
    X(lmr_noisy_base, 334, -500, 900, 90)     \
    X(lmr_noisy_div, 3092, 2000, 4500, 150)   \
    X(lmr_high_eval, -140, -800, 800, 110)    \
    X(lmr_gap, 41, -128, 256, 24)             \
    X(lmr_all_node, 190, -600, 900, 100)      \
    X(lmr_rising, -73, -400, 1000, 100)       \
    X(lmr_bad_noisy, -28, -400, 1400, 120)    \
    X(lmr_hash_low, 9, -400, 1000, 100)       \
    X(lmr_parent_late, 22, -500, 900, 100)    \
    X(lmr_low_eval, 488, 0, 1600, 110)        \
    X(lmr_low_margin, 120, 0, 300, 20)        \
    X(lmr_pv_node, 453, 0, 1600, 110)         \
    X(lmr_in_check, 573, 0, 1500, 110)        \
    X(lmr_killer, 509, 0, 2200, 130)          \
    X(lmr_pv, 1243, 200, 2200, 120)           \
    X(lmr_cut, 1982, 400, 3200, 160)          \
    X(lmr_no_hash, 1336, 0, 2400, 140)        \
    X(lmr_improving, 705, 0, 2000, 110)       \
    X(lmr_tt_noisy, 940, 0, 2000, 110)        \
    X(lmr_check, 1227, 0, 2200, 120)          \
    X(lmr_cutoffs, 830, 0, 2200, 120)         \
    X(lmr_corr, 885, 0, 3000, 160)            \
    X(lmr_hist_div, 9346, 4000, 18000, 800)   \
    X(lmr_deeper, 74, 10, 120, 8)             \
    X(bonus_mult, 222, 60, 350, 18)           \
    X(bonus_base, 16, -100, 400, 30)          \
    X(bonus_max, 2133, 700, 3500, 170)        \
    X(malus_mult, 385, 60, 500, 25)           \
    X(malus_base, 277, -200, 400, 30)         \
    X(malus_max, 1424, 500, 3500, 170)        \
    X(malus_step, 3, 0, 24, 2)                \
    X(malus_noisy_cut, 14, 0, 64, 6)          \
    X(malus_parent, 30, 0, 96, 9)             \
    X(malus_parent_hash, 14, 0, 96, 9)        \
    X(bonus_hash, 31, 0, 80, 6)               \
    X(bonus_parent, 59, 0, 100, 7)            \
    X(bonus_parent_cont, 80, 0, 130, 9)       \
    X(corr_rate, 48, 8, 90, 7)                \
    X(corr_pawn, 72, 0, 250, 12)              \
    X(corr_minor, 86, 0, 250, 12)             \
    X(corr_non_pawn, 88, 0, 250, 12)          \
    X(corr_cont, 129, 0, 250, 12)             \
    X(qs_futility, 114, 50, 400, 25)          \
    X(qs_see, 19, 0, 150, 12)                 \
    X(hindsight_down, 115, 40, 400, 25)       \
    X(mat_base, 908, 600, 1000, 30)           \
    X(mat_mult, 6, 0, 8, 1)                   \
    X(pick_main, 14, 0, 80, 5)                \
    X(pick_pawn, 13, 0, 80, 5)                \
    X(pick_cont0, 23, 0, 80, 5)               \
    X(pick_cont1, 11, 0, 60, 4)               \
    X(pick_cont2, 3, 0, 40, 3)                \
    X(pick_cont3, 19, 0, 60, 4)               \
    X(pick_cont5, 8, 0, 40, 3)                \
    X(pick_low, 132, 0, 300, 20)              \
    X(pick_check, 19013, 0, 30000, 2000)      \
    X(pick_victim, 175, 40, 300, 16)          \
    X(lmr_main, 5, 0, 80, 5)                  \
    X(lmr_cont0, 16, 0, 60, 4)                \
    X(lmr_cont1, 16, 0, 60, 4)                \
    X(lmr_pawn, 4, 0, 60, 4)                  \
    X(rfp_corr, 43, 0, 100, 7)                \
    X(rfp_threat, 0, -60, 120, 10)            \
    X(nmp_threat, 8, -80, 200, 16)            \
    X(lmr_threat, 8, -600, 600, 80)           \
    X(lmr_escape, -51, -600, 1200, 90)        \
    X(lmr_pv_score, 827, 0, 1400, 110)        \
    X(lmr_pv_depth, 638, 0, 1400, 110)        \
    X(cap_fut_hist, 6, 0, 80, 6)              \
    X(see_noisy_hist, 30, 0, 100, 7)          \
    X(lmr_shallower, 8, 0, 40, 4)             \
    X(raise_below, 12, 3, 20, 1)              \
    X(bonus_big, 75, 10, 250, 16)             \
    X(sing_pv, 53, 0, 150, 10)                \
    X(worth_minor, 7801, 0, 20000, 1400)      \
    X(worth_rook, 8438, 0, 30000, 2000)       \
    X(worth_queen, 9304, 0, 45000, 3000)      \
    X(see_knight, 278, 200, 450, 14)          \
    X(see_bishop, 355, 200, 450, 14)          \
    X(see_rook, 491, 350, 750, 22)            \
    X(see_queen, 1092, 650, 1400, 40)         \
    X(share_1, 68, 0, 130, 9)                 \
    X(share_2, 80, 0, 130, 9)                 \
    X(share_3, 24, 0, 100, 8)                 \
    X(share_4, 72, 0, 130, 9)                 \
    X(share_6, 38, 0, 100, 8)                 \
    X(share_quiet, 63, 16, 160, 12)           \
    X(share_pawn, 40, 16, 160, 12)            \
    X(share_low, 90, 16, 200, 12)             \
    X(cap_bonus, 50, 10, 160, 12)             \
    X(cap_malus, 76, 10, 160, 12)             \
    X(cap_hist, 41, 0, 160, 12)               \
    X(pick_cap_hist, 40, 0, 100, 8)           \
    X(pick_good, 11, 0, 80, 7)                \
    X(pick_see_check, 50, 0, 200, 14)         \
    X(blend_main, 58, 0, 200, 14)             \
    X(blend_qs, 26, 0, 60, 5)                 \
    X(blend_rfp, 78, 0, 180, 14)              \
    X(rfp_floor, 25, 0, 60, 5)                \
    X(start_cont, 114, 0, 1500, 110)          \
    X(start_pawn, 858, 0, 2000, 140)          \
    X(corr_step, 233, 64, 600, 40)            \
    X(asp_avg, 157, 40, 400, 25)              \
    X(eval_optimism, 10, -40, 80, 6)          \
    X(nmp_improving, 37, -1024, 1024, 100)    \
    X(nmp_noisy, 99, -1024, 1024, 100)        \
    X(fut_no_best, -26, -60, 160, 14)         \
    X(fut_improving, 48, -100, 100, 12)       \
    X(hist_prune_base, 988, -4000, 4000, 400) \
    X(see_quiet_hist, 18, -60, 100, 9)        \
    X(probcut_depth, 5, 3, 9, 1)              \
    X(razor_depth, 5, 1, 10, 1)               \
    X(sing_corr, -11, -60, 100, 9)            \
    X(hindsight_up, 13, -100, 160, 14)        \
    X(cutoff_count, 3, 0, 8, 1)               \
    X(lmr_depth_gap, -229, -400, 400, 40)     \
    X(gain_mult, 16, -16, 60, 4)              \
    X(gain_base, -17, -400, 800, 50)          \
    X(gain_max, 821, 200, 3000, 120)          \
    X(lmr_worse, 9, -600, 800, 90)            \
    X(lmr_window, -100, -400, 1400, 110)      \
    X(bonus_parent_cap, 10, -32, 130, 9)      \
    X(corr_cont4, 9, -40, 160, 10)            \
    X(quiet_fade, 34, 0, 200, 12)             \
    X(lmr_victim, 1, -8, 16, 2)               \
    X(pv_inherit, 9, 2, 16, 1)                \
    X(qs_moves, 5, 2, 12, 1)                  \
    X(rule50_div, 228, 120, 400, 25)          \
    X(iir_cut, 12, 4, 16, 1)                  \
    X(hash_cut, 435, 100, 800, 60)            \
    X(fut_corr, 3, -60, 100, 9)               \
    X(lmr_root, -30, -600, 1200, 110)         \
    X(lmr_loses, 215, -400, 1200, 100)        \
    X(pick_attack, 2242, 0, 16000, 1200)      \
    X(tt_age, 4, 1, 12, 1)                    \
    X(tt_keep, 4, 0, 10, 1)                   \
    X(tm_div, 288, 120, 400, 16)              \
    X(tm_inc, 76, 30, 100, 6)                 \
    X(tm_hard, 56, 20, 90, 6)                 \
    X(tm_stability, 48, 0, 100, 8)            \
    X(tm_drop, 78, 0, 150, 12)                \
    X(tm_fall, 22, -40, 120, 10)              \
    X(tm_ply, 47, -60, 100, 10)               \
    X(tm_node_base, 205, 110, 240, 8)         \
    X(tm_node_mult, 146, 60, 200, 10)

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
