A="""            if (!f.mapped) {
                f.maps.find(p);
                f.mapped = true;
                if (!p.in_check()) p.set_threats(f.maps.every[p.stm ^ 1]);
            }
            count_attacks(p, f.maps, counts);
"""
D="            for (int j = 0; j < EXTRAS / 2; ++j) {\n                i32 two;"
VARIANTS={
 "w_none":[("nnue.h",A,"            std::memset(counts, 0, sizeof(counts));\n"),("nnue.h",D,"            for (int j = 0; j < 0; ++j) {\n                i32 two;")],
 "w_maps":[("nnue.h",A,A.replace("count_attacks(p, f.maps, counts);","std::memset(counts, 0, sizeof(counts));")),("nnue.h",D,"            for (int j = 0; j < 0; ++j) {\n                i32 two;")],
 "w_count":[("nnue.h",A,A+"            __asm__ volatile(\"\" : : \"r\"(counts) : \"memory\"); std::memset(counts, 0, sizeof(counts));\n"),("nnue.h",D,"            for (int j = 0; j < 0; ++j) {\n                i32 two;")],
 "w_full":[("nnue.h",A,A+"            __asm__ volatile(\"\" : : \"r\"(counts) : \"memory\"); std::memset(counts, 0, sizeof(counts));\n")],
}
