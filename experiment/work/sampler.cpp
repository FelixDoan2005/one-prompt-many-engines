// Samples the instruction pointer of a searching thread; output is hex addresses.
#include "../src/uci.h"
#undef NOMINMAX
#define NOMINMAX
#include <windows.h>
using namespace LARK_NS;
int main(int argc, char** argv) {
    static Searcher s(32);
    std::atomic<bool> done{false};
    HANDLE h = nullptr;
    std::atomic<HANDLE> handle{nullptr};
    const int depth = argc > 1 ? std::atoi(argv[1]) : 13;
    std::thread t([&] {
        HANDLE d; DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &d, 0, FALSE, DUPLICATE_SAME_ACCESS);
        handle = d;
        run_bench(s, depth, false);
        done = true;
    });
    while (!handle) Sleep(1);
    h = handle;
    timeBeginPeriod(1);
    std::vector<unsigned long long> rips;
    LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f);
    while (!done) {
        QueryPerformanceCounter(&a);
        do { QueryPerformanceCounter(&b); } while ((b.QuadPart - a.QuadPart) * 10000 < f.QuadPart);
        CONTEXT c; c.ContextFlags = CONTEXT_CONTROL;
        if (SuspendThread(h) == (DWORD)-1) break;
        if (GetThreadContext(h, &c)) rips.push_back(c.Rip);
        ResumeThread(h);
    }
    t.join();
    FILE* o = fopen("work/rips.txt", "w");
    for (auto r : rips) fprintf(o, "0x%llx\n", r);
    fclose(o);
    printf("%zu samples\n", rips.size());
}
