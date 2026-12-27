// Samples the instruction pointer of a data-generation worker thread.
#define main datagen_main
#include "../tools/datagen.cpp"
#undef main
#undef NOMINMAX
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
int main(int argc, char** argv) {
    Args a; a.out = "work/data/tmpprof"; a.threads = 1; a.seconds = 14; a.nodes = 300; a.seed = 777; a.hash_kb = 1024; a.natural = 100;
    if (argc > 1) a.nodes = std::atoi(argv[1]);
    SetProcessAffinityMask(GetCurrentProcess(), DWORD_PTR(3) << 21);
    std::atomic<bool> done{false};
    std::thread t([&] { run_play(a); done = true; });
    Sleep(2000);
    DWORD best = 0; ULONGLONG most = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 e; e.dwSize = sizeof(e);
    for (BOOL ok = Thread32First(snap, &e); ok; ok = Thread32Next(snap, &e)) {
        if (e.th32OwnerProcessID != GetCurrentProcessId()) continue;
        HANDLE h = OpenThread(THREAD_ALL_ACCESS, FALSE, e.th32ThreadID);
        FILETIME c, x, k, u; GetThreadTimes(h, &c, &x, &k, &u);
        const ULONGLONG v = (ULONGLONG(u.dwHighDateTime) << 32) + u.dwLowDateTime + (ULONGLONG(k.dwHighDateTime) << 32) + k.dwLowDateTime;
        if (v > most) most = v, best = e.th32ThreadID;
        CloseHandle(h);
    }
    HANDLE h = OpenThread(THREAD_ALL_ACCESS, FALSE, best);
    std::vector<unsigned long long> rips; std::vector<unsigned long long> outside;
    LARGE_INTEGER f, p, b; QueryPerformanceFrequency(&f);
    const ULONGLONG base = 0x140000000ULL;
    while (!done && rips.size() < 60000) {
        QueryPerformanceCounter(&p);
        do { QueryPerformanceCounter(&b); } while ((b.QuadPart - p.QuadPart) * 5000 < f.QuadPart);
        CONTEXT c; c.ContextFlags = CONTEXT_CONTROL;
        if (SuspendThread(h) == (DWORD)-1) break;
        if (GetThreadContext(h, &c)) rips.push_back(c.Rip);
        ResumeThread(h);
    }
    t.join();
    FILETIME c, x, k, u; GetThreadTimes(h, &c, &x, &k, &u);
    printf("kernel %.2f s user %.2f s\n", ((ULONGLONG(k.dwHighDateTime) << 32) + k.dwLowDateTime) / 1e7, ((ULONGLONG(u.dwHighDateTime) << 32) + u.dwLowDateTime) / 1e7);
    FILE* o = fopen("work/rips.txt", "w");
    for (auto r : rips) fprintf(o, "0x%llx\n", r);
    fclose(o);
    printf("%zu samples\n", rips.size());
}
