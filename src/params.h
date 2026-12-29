#pragma once

// Search constants (listed in params.inc). In the normal build they are compile
// time constants; with -DQUILLON_TUNE=ON every Searcher owns a mutable copy that
// can be set over UCI or by the in-process tuner (src/arena.cpp).

#ifdef QUILLON_TUNE
#include <vector>
#define QUILLON_PARAM_MEMBER(name, def) int name = def;
#else
#define QUILLON_PARAM_MEMBER(name, def) static constexpr int name = def;
#endif

struct SearchParams {
#define PARAM(name, def, lo, hi, step) QUILLON_PARAM_MEMBER(name, def)
#include "params.inc"
#undef PARAM
};

#ifdef QUILLON_TUNE
struct ParamInfo {
    const char* name;
    int SearchParams::*member;
    int def, min, max;
    double step;  // SPSA perturbation
};

inline const std::vector<ParamInfo>& paramInfos() {
    static const std::vector<ParamInfo> list = {
#define PARAM(name, def, lo, hi, step) {#name, &SearchParams::name, def, lo, hi, step},
#include "params.inc"
#undef PARAM
    };
    return list;
}
#endif
