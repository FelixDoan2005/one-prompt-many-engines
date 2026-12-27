A="            if (m == excluded) continue;\n"
M="        tt.prefetch(p.key_after(m));\n        const int piece_to"
Q="            ++moves;\n            if (best > -MATE_BOUND) {\n                if (in_check) {"
VARIANTS={
 "base":[],
 "pf_main":[("search.h",A,A+"            tt.prefetch(pos.key_after(m));\n"),("search.h",M,"        if constexpr (FETCH) tt.prefetch(p.key_after(m));\n        const int piece_to"),
            ("search.h","    void make(int ply, Stack* ss, Move m) {","    template <bool FETCH = true>\n    void make(int ply, Stack* ss, Move m) {"),
            ("search.h","            ss->hist_score = history;\n            make(ply, ss, m);","            ss->hist_score = history;\n            make<false>(ply, ss, m);")],
 "pf_both":[("search.h",A,A+"            tt.prefetch(pos.key_after(m));\n"),("search.h",M,"        if constexpr (FETCH) tt.prefetch(p.key_after(m));\n        const int piece_to"),
            ("search.h","    void make(int ply, Stack* ss, Move m) {","    template <bool FETCH = true>\n    void make(int ply, Stack* ss, Move m) {"),
            ("search.h","            ss->hist_score = history;\n            make(ply, ss, m);","            ss->hist_score = history;\n            make<false>(ply, ss, m);"),
            ("search.h",Q,"            tt.prefetch(pos.key_after(m));\n"+Q),
            ("search.h","            make(ply, ss, m);\n            const int score = -qsearch<NT>","            make<false>(ply, ss, m);\n            const int score = -qsearch<NT>")],
}
