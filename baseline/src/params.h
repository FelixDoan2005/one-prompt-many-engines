// Search constants. Release builds see compile-time constants; builds with
// LARK_TUNE expose every one as a UCI spin option for the tuner.
#pragma once

#include "common.h"

// name, value, minimum, maximum, tuning step
#define LARK_PARAMS(X)                    \
    X(asp_delta, 13, 5, 40, 3)            \
    X(asp_grow, 48, 16, 128, 8)           \
    X(rfp_margin, 82, 40, 140, 8)         \
    X(rfp_improving, 70, 0, 160, 12)      \
    X(razor_base, 320, 100, 700, 40)      \
    X(razor_mult, 230, 80, 450, 25)       \
    X(nmp_base, 4, 2, 6, 1)               \
    X(nmp_div, 210, 80, 400, 25)          \
    X(nmp_margin, 180, 0, 400, 25)        \
    X(nmp_depth_margin, 18, 0, 40, 3)     \
    X(probcut_margin, 190, 80, 350, 20)   \
    X(probcut_improving, 50, 0, 120, 10)  \
    X(lmp_base, 4, 1, 10, 1)              \
    X(fut_base, 110, 20, 300, 20)         \
    X(fut_mult, 95, 40, 180, 10)          \
    X(cap_fut_base, 240, 80, 500, 30)     \
    X(cap_fut_mult, 210, 80, 400, 25)     \
    X(hist_prune, 4200, 1000, 9000, 500)  \
    X(see_quiet, 26, 8, 60, 4)            \
    X(see_noisy, 120, 50, 250, 14)        \
    X(sing_mult, 60, 20, 130, 8)          \
    X(sing_double, 18, 2, 60, 4)          \
    X(sing_triple, 110, 40, 250, 16)      \
    X(lmr_quiet_base, 860, 300, 1800, 90) \
    X(lmr_quiet_div, 2250, 1500, 3500, 120) \
    X(lmr_noisy_base, 100, -500, 900, 90) \
    X(lmr_noisy_div, 3100, 2000, 4500, 150) \
    X(lmr_pv, 1000, 200, 2200, 120)       \
    X(lmr_cut, 1700, 400, 3200, 160)      \
    X(lmr_improving, 800, 0, 2000, 110)   \
    X(lmr_tt_noisy, 850, 0, 2000, 110)    \
    X(lmr_check, 900, 0, 2200, 120)       \
    X(lmr_cutoffs, 900, 0, 2200, 120)     \
    X(lmr_corr, 1100, 0, 3000, 160)       \
    X(lmr_hist_div, 8600, 4000, 18000, 800) \
    X(lmr_deeper, 44, 10, 120, 8)         \
    X(bonus_mult, 165, 60, 350, 18)       \
    X(bonus_base, 80, -100, 400, 30)      \
    X(bonus_max, 1750, 700, 3500, 170)    \
    X(malus_mult, 210, 60, 500, 25)       \
    X(malus_base, 40, -200, 400, 30)      \
    X(malus_max, 1500, 500, 3500, 170)    \
    X(corr_pawn, 100, 0, 250, 12)         \
    X(corr_minor, 70, 0, 250, 12)         \
    X(corr_non_pawn, 95, 0, 250, 12)      \
    X(corr_cont, 80, 0, 250, 12)          \
    X(qs_futility, 170, 50, 400, 25)      \
    X(qs_see, 40, 0, 150, 12)             \
    X(hindsight, 160, 40, 400, 25)        \
    X(tm_soft, 100, 50, 200, 8)           \
    X(tm_node_base, 165, 110, 240, 8)     \
    X(tm_node_mult, 130, 60, 200, 10)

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
#define X(name, value, low, high, step) {#name, value, low, high, step, &name},
inline const Info TABLE[] = {LARK_PARAMS(X)};
#undef X
#endif

}  // namespace LARK_NS::param
