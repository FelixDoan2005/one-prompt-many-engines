// Tidewater - search
#pragma once
#include "position.h"
#include "movegen.h"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>

struct SearchLimits {
    int depth = 0;           // 0 = no limit
    uint64_t nodes = 0;      // 0 = no limit
    int movetime = 0;        // ms
    int time[2] = {-1, -1};  // ms, -1 = not given
    int inc[2] = {0, 0};
    int movestogo = 0;
    bool infinite = false;
};

struct SearchResult {
    Move best = MOVE_NONE;
    int score = 0;
    int depth = 0;
    uint64_t nodes = 0;
};

using Clock = std::chrono::steady_clock;

struct SearchOptions {
    int moveOverhead = 20;  // ms
    bool silent = false;    // no UCI output (datagen)
};

extern SearchOptions SearchOpts;
// Debug switches for isolating regressions (UCI option DisableMask)
enum : int {
    DIS_RFP = 1, DIS_RAZOR = 2, DIS_NMP = 4, DIS_PROBCUT = 8, DIS_LMP = 16, DIS_FUT = 32, DIS_HIST = 64,
    DIS_SEE = 128, DIS_LMR = 256, DIS_SE = 512, DIS_IIR = 1024, DIS_QSFUT = 2048
};
extern int DisableMask;
extern std::atomic<bool> StopRequested;
extern std::atomic<bool> PonderOrInfinite;  // true while a "go infinite" search must wait for stop

void search_init();
void search_clear();  // ucinewgame: clear histories (TT cleared separately)
// Runs a full iterative-deepening search on pos (copied). Prints UCI output unless silent.
SearchResult think(const Position& pos, const SearchLimits& limits);
// Run the fixed benchmark and print the signature
void bench(int depth);
