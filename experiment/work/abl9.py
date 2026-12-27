H="        if constexpr (EXTRAS > 0) summarise(p, h + 2 * L2);"
VARIANTS={
 "ex_none":[("nnue.h",H,"        std::memset(h + 2 * L2, 0, EXTRAS * 4); (void)p;")],
 "ex_calc":[("nnue.h",H,"        summarise(p, h + 2 * L2); __asm__ volatile(\"\" : : \"r\"(h) : \"memory\"); std::memset(h + 2 * L2, 0, EXTRAS * 4);")],
 "ex_nodense":[("nnue.h",H,"        std::memset(h + 2 * L2, 0, EXTRAS * 4); (void)p;"),("nnue.h","        for (int j = 0; j < 2 * L2 + EXTRAS; ++j) {\n            const __m256 x","        for (int j = 0; j < 2 * L2; ++j) {\n            const __m256 x")],
}
