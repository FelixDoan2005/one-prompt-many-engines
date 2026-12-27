// Picks the fastest engine copy the processor supports, then runs it. This
// file is compiled for plain x86-64 so it starts anywhere.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined(LARK_DISPATCH)
#include <cpuid.h>

namespace lark_base {
int run_engine(int, char**);
}
namespace lark_avx2 {
int run_engine(int, char**);
}

namespace {

unsigned long long xgetbv0() {
    unsigned lo, hi;
    __asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
    return (static_cast<unsigned long long>(hi) << 32) | lo;
}

// 0: baseline, 1: AVX2 with BMI2, FMA and LZCNT.
int cpu_level() {
    unsigned a, b, c, d;
    if (!__get_cpuid(1, &a, &b, &c, &d)) return 0;
    const bool popcnt = c >> 23 & 1, fma = c >> 12 & 1, osxsave = c >> 27 & 1, avx = c >> 28 & 1;
    if (!popcnt || !fma || !osxsave || !avx || (xgetbv0() & 6) != 6) return 0;
    if (!__get_cpuid_count(7, 0, &a, &b, &c, &d)) return 0;
    const bool bmi1 = b >> 3 & 1, avx2 = b >> 5 & 1, bmi2 = b >> 8 & 1;
    if (!bmi1 || !avx2 || !bmi2) return 0;
    if (!__get_cpuid(0x80000001u, &a, &b, &c, &d) || !(c >> 5 & 1)) return 0;  // lzcnt
    return 1;
}

}  // namespace

int main(int argc, char** argv) {
    int level = cpu_level();
    // LARK_CPU=0 selects the baseline copy for testing.
    if (const char* force = std::getenv("LARK_CPU")) {
        const int wanted = std::atoi(force);
        if (wanted >= 0 && wanted < level) level = wanted;
    }
    if (argc > 1 && !std::strcmp(argv[1], "cpu")) {
        std::printf("%s\n", level == 1 ? "avx2+bmi2" : "x86-64");
        return 0;
    }
    if (level == 1) return lark_avx2::run_engine(argc, argv);
    return lark_base::run_engine(argc, argv);
}

#else

namespace lark {
int run_engine(int, char**);
}
int main(int argc, char** argv) { return lark::run_engine(argc, argv); }

#endif
