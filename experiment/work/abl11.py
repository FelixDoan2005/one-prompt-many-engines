A="            count_attacks(p, f.maps, counts);\n"
B="                f.maps.find(p);\n"
VARIANTS={
 "x1":[],
 "x2maps":[("nnue.h",B,B+"                __asm__ volatile(\"\" : : \"r\"(&f.maps) : \"memory\"); f.maps.find(p);\n")],
 "x2count":[("nnue.h",A,A+"            __asm__ volatile(\"\" : : \"r\"(counts) : \"memory\"); count_attacks(p, f.maps, counts);\n")],
}
