// Search constants. Release builds see compile-time constants; builds with
// LARK_TUNE expose every one as a UCI spin option for the tuner.
#pragma once

#include "common.h"

// name, value, minimum, maximum, tuning step
#define LARK_PARAMS(X)                    \
    X(asp_delta, 15, 5, 40, 3)            \
    X(asp_grow, 33, 16, 128, 8)           \
    X(tt_free_depth, 5, 0, 12, 1)         \
    X(rfp_depth, 11, 6, 16, 1)            \
    X(rfp_worse, 19, -60, 60, 6)           \
    X(rfp_parent, -3, -40, 40, 5)          \
    X(rfp_margin, 44, 10, 140, 8)         \
    X(rfp_improving, 97, 0, 160, 12)      \
    X(razor_base, 365, 100, 700, 40)      \
    X(razor_mult, 231, 80, 450, 25)       \
    X(nmp_base, 4001, 2000, 6500, 300)    \
    X(nmp_depth, 412, 100, 650, 40)       \
    X(nmp_div, 206, 80, 400, 25)          \
    X(nmp_margin, 126, 0, 400, 25)        \
    X(nmp_depth_margin, 18, 0, 40, 3)     \
    X(probcut_margin, 223, 80, 350, 20)   \
    X(probcut_improving, 55, 0, 120, 10)  \
    X(iir_depth, 4, 2, 9, 1)              \
    X(probcut_reduce, 5, 3, 7, 1)         \
    X(fut_depth, 12, 5, 16, 1)            \
    X(fut_hist, 67, 0, 200, 14)           \
    X(cap_fut_depth, 7, 3, 12, 1)         \
    X(hist_prune_depth, 6, 3, 12, 1)      \
    X(lmp_base, 270, 60, 640, 40)         \
    X(lmp_mult, 75, 25, 130, 8)           \
    X(fut_base, 51, 20, 300, 20)         \
    X(fut_mult, 90, 40, 180, 10)          \
    X(cap_fut_base, 278, 80, 500, 30)     \
    X(cap_fut_mult, 227, 80, 400, 25)     \
    X(hist_prune, 4612, 1000, 9000, 500)  \
    X(see_quiet, 30, 8, 60, 4)            \
    X(see_noisy, 117, 50, 250, 14)        \
    X(sing_depth, 5, 3, 10, 1)            \
    X(sing_part, 28, 20, 44, 3)           \
    X(sing_hash_depth, 5, 1, 7, 1)        \
    X(sing_mult, 60, 20, 130, 8)          \
    X(sing_double, 20, 2, 60, 4)          \
    X(sing_triple, 105, 40, 250, 16)      \
    X(lmr_quiet_base, 870, 300, 1800, 90) \
    X(lmr_quiet_div, 2327, 1500, 3500, 120) \
    X(lmr_noisy_base, 187, -500, 900, 90) \
    X(lmr_noisy_div, 3141, 2000, 4500, 150) \
    X(lmr_high_eval, 25, -800, 800, 110)   \
    X(lmr_gap, 41, -128, 256, 24)          \
    X(lmr_all_node, 78, -600, 900, 100)    \
    X(lmr_rising, -132, -400, 1000, 100)     \
    X(lmr_bad_noisy, -78, -400, 1400, 120)  \
    X(lmr_hash_low, -42, -400, 1000, 100)   \
    X(lmr_parent_late, 152, -500, 900, 100) \
    X(lmr_low_eval, 392, 0, 1600, 110)    \
    X(lmr_low_margin, 106, 0, 300, 20)    \
    X(lmr_pv_node, 405, 0, 1600, 110)     \
    X(lmr_in_check, 465, 0, 1500, 110)    \
    X(lmr_killer, 695, 0, 2200, 130)     \
    X(lmr_pv, 1204, 200, 2200, 120)       \
    X(lmr_cut, 1958, 400, 3200, 160)      \
    X(lmr_no_hash, 1034, 0, 2400, 140)     \
    X(lmr_improving, 741, 0, 2000, 110)   \
    X(lmr_tt_noisy, 883, 0, 2000, 110)    \
    X(lmr_check, 982, 0, 2200, 120)       \
    X(lmr_cutoffs, 914, 0, 2200, 120)     \
    X(lmr_corr, 832, 0, 3000, 160)       \
    X(lmr_hist_div, 10164, 4000, 18000, 800) \
    X(lmr_deeper, 60, 10, 120, 8)         \
    X(bonus_mult, 177, 60, 350, 18)       \
    X(bonus_base, 40, -100, 400, 30)      \
    X(bonus_max, 1846, 700, 3500, 170)    \
    X(malus_mult, 359, 60, 500, 25)       \
    X(malus_base, 209, -200, 400, 30)      \
    X(malus_max, 1185, 500, 3500, 170)    \
    X(malus_step, 3, 0, 24, 2)            \
    X(malus_noisy_cut, 13, 0, 64, 6)       \
    X(malus_parent, 23, 0, 96, 9)          \
    X(malus_parent_hash, 6, 0, 96, 9)     \
    X(bonus_hash, 26, 0, 80, 6)           \
    X(bonus_parent, 46, 0, 100, 7)        \
    X(bonus_parent_cont, 72, 0, 130, 9)   \
    X(corr_rate, 41, 8, 90, 7)            \
    X(corr_pawn, 77, 0, 250, 12)         \
    X(corr_minor, 80, 0, 250, 12)         \
    X(corr_non_pawn, 93, 0, 250, 12)      \
    X(corr_cont, 116, 0, 250, 12)          \
    X(qs_futility, 111, 50, 400, 25)      \
    X(qs_see, 25, 0, 150, 12)             \
    X(hindsight_down, 145, 40, 400, 25)   \
    X(mat_base, 870, 600, 1000, 30)       \
    X(mat_mult, 6, 0, 8, 1)               \
    X(pick_main, 15, 0, 80, 5)            \
    X(pick_pawn, 13, 0, 80, 5)            \
    X(pick_cont0, 28, 0, 80, 5)           \
    X(pick_cont1, 14, 0, 60, 4)           \
    X(pick_cont2, 4, 0, 40, 3)            \
    X(pick_cont3, 19, 0, 60, 4)           \
    X(pick_cont5, 8, 0, 40, 3)            \
    X(pick_low, 113, 0, 300, 20)          \
    X(pick_check, 13636, 0, 30000, 2000)  \
    X(pick_victim, 141, 40, 300, 16)      \
    X(lmr_main, 1, 0, 80, 5)             \
    X(lmr_cont0, 13, 0, 60, 4)            \
    X(lmr_cont1, 17, 0, 60, 4)            \
    X(lmr_pawn, 6, 0, 60, 4)             \
    X(rfp_corr, 30, 0, 100, 7)            \
    X(rfp_threat, -13, -60, 120, 10)        \
    X(nmp_threat, -2, -80, 200, 16)        \
    X(lmr_threat, -39, -600, 600, 80)       \
    X(lmr_escape, -33, -600, 1200, 90)      \
    X(lmr_pv_score, 476, 0, 1400, 110)    \
    X(lmr_pv_depth, 448, 0, 1400, 110)    \
    X(cap_fut_hist, 15, 0, 80, 6)         \
    X(see_noisy_hist, 34, 0, 100, 7)      \
    X(lmr_shallower, 7, 0, 40, 4)         \
    X(raise_below, 11, 3, 20, 1)          \
    X(bonus_big, 86, 10, 250, 16)         \
    X(sing_pv, 51, 0, 150, 10)            \
    X(worth_minor, 6551, 0, 20000, 1400)  \
    X(worth_rook, 8158, 0, 30000, 2000)  \
    X(worth_queen, 14822, 0, 45000, 3000) \
    X(see_knight, 300, 200, 450, 14)      \
    X(see_bishop, 341, 200, 450, 14)      \
    X(see_rook, 517, 350, 750, 22)        \
    X(see_queen, 995, 650, 1400, 40)      \
    X(share_1, 63, 0, 130, 9)             \
    X(share_2, 60, 0, 130, 9)             \
    X(share_3, 28, 0, 100, 8)             \
    X(share_4, 53, 0, 130, 9)             \
    X(share_6, 38, 0, 100, 8)             \
    X(share_quiet, 57, 16, 160, 12)       \
    X(share_pawn, 55, 16, 160, 12)        \
    X(share_low, 73, 16, 200, 12)         \
    X(cap_bonus, 64, 10, 160, 12)         \
    X(cap_malus, 73, 10, 160, 12)         \
    X(cap_hist, 51, 0, 160, 12)           \
    X(pick_cap_hist, 39, 0, 100, 8)       \
    X(pick_good, 19, 0, 80, 7)            \
    X(pick_see_check, 61, 0, 200, 14)     \
    X(blend_main, 72, 0, 200, 14)         \
    X(blend_qs, 27, 0, 60, 5)             \
    X(blend_rfp, 82, 0, 180, 14)          \
    X(rfp_floor, 20, 0, 60, 5)            \
    X(start_cont, 297, 0, 1500, 110)      \
    X(start_pawn, 808, 0, 2000, 140)      \
    X(corr_step, 273, 64, 600, 40)        \
    X(asp_avg, 153, 40, 400, 25)          \
    X(eval_optimism, 3, -40, 80, 6)       \
    X(nmp_improving, 6, -1024, 1024, 100) \
    X(nmp_noisy, -64, -1024, 1024, 100)     \
    X(fut_no_best, -18, -60, 160, 14)       \
    X(fut_improving, 6, -100, 100, 12)    \
    X(hist_prune_base, -13, -4000, 4000, 400) \
    X(see_quiet_hist, 18, -60, 100, 9)     \
    X(probcut_depth, 5, 3, 9, 1)          \
    X(razor_depth, 5, 1, 10, 1)           \
    X(sing_corr, 1, -60, 100, 9)          \
    X(hindsight_up, 20, -100, 160, 14)     \
    X(cutoff_count, 3, 0, 8, 1)           \
    X(lmr_depth_gap, -53, -400, 400, 40)    \
    X(gain_mult, 0, -16, 60, 4)           \
    X(gain_base, 0, -400, 800, 50)        \
    X(gain_max, 800, 200, 3000, 120)      \
    X(lmr_worse, 0, -600, 800, 90)        \
    X(lmr_window, 0, -400, 1400, 110)     \
    X(bonus_parent_cap, 0, -32, 130, 9)   \
    X(corr_cont4, 0, -40, 160, 10)        \
    X(quiet_fade, 0, 0, 200, 12)          \
    X(lmr_victim, 0, -8, 16, 2)           \
    X(lmr_extend, 0, 0, 2, 1)             \
    X(pv_keep, 0, 0, 1, 1)                \
    X(pv_inherit, 16, 2, 16, 1)           \
    X(qs_moves, 12, 2, 12, 1)             \
    X(tm_div, 268, 120, 400, 16)          \
    X(tm_inc, 69, 30, 100, 6)             \
    X(tm_hard, 45, 20, 90, 6)             \
    X(tm_stability, 38, 0, 100, 8)        \
    X(tm_drop, 63, 0, 150, 12)            \
    X(tm_fall, 13, -40, 120, 10)           \
    X(tm_ply, 0, -60, 100, 10)            \
    X(tm_node_base, 189, 110, 240, 8)     \
    X(tm_node_mult, 133, 60, 200, 10)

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
