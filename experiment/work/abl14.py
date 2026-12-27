ns={}
exec(open("work/abl13.py").read(),ns)
MK,MKN,TT,TTN=ns["MK"],ns["MKN"],ns["TT"],ns["TTN"]
A="""            for (int j = 0; j < EXTRAS / 2; ++j) {
                i32 two;
                std::memcpy(&two, counts + 2 * j, 4);
                const __m256i x = _mm256_set1_epi32(two);
"""
B="""            alignas(16) u16 live[EXTRAS / 2 + 16];
            int filled = 0;
            __m128i first = _mm_setzero_si128();
            for (int j = 0; j < EXTRAS / 2; j += 8) {
                const __m256i empty = _mm256_cmpeq_epi32(simd::load(counts + 2 * j), lo);
                const unsigned mask = unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(empty))) ^ 255u;
                _mm_storeu_si128(reinterpret_cast<__m128i*>(live + filled),
                                 _mm_add_epi16(first, _mm_load_si128(reinterpret_cast<const __m128i*>(BITS.at[mask]))));
                filled += popcount(mask);
                first = _mm_add_epi16(first, eight);
            }
            for (int i = 0; i < filled; ++i) {
                const int j = live[i];
                i32 two;
                std::memcpy(&two, counts + 2 * j, 4);
                const __m256i x = _mm256_set1_epi32(two);
"""
C="            count_attacks(p, f.maps, counts);\n"
D="            std::memset(counts + EXTRAS, 0, sizeof(counts) - EXTRAS * sizeof(i16));\n"+C
skip=[("nnue.h",A,B),("nnue.h",C,D)]
PF=[("search.h",MK,MKN)]; PH=[("search.h",TT,TTN)]
EARLY=[("search.h","            if (m == excluded) continue;\n            tt.prefetch(pos.key_after(m));\n","            if (m == excluded) continue;\n"),
       ("search.h","            ss->hist_score = history;\n            make<false>(ply, ss, m);","            ss->hist_score = history;\n            make(ply, ss, m);")]
VARIANTS={"base":[],"skip":skip,"pc":PF,"ph":PH,"skpch":skip+PF+PH,"late":EARLY}
