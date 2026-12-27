// Fixed positions for the reproducible node-count signature.
#pragma once

#include "search.h"

namespace LARK_NS {

inline const char* const BENCH_FENS[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r2q1rk1/pp2bppp/2n1bn2/3p4/3N4/1PN1P3/PB2BPPP/R2Q1RK1 b - - 2 12",
    "2rq1rk1/pb1nbppp/1p2pn2/2ppN3/3P1P2/1PPBP3/PB1N2PP/R2Q1RK1 w - - 0 12",
    "r1bq1rk1/2p1bppp/p1np1n2/1p2p3/4P3/1BP2N1P/PP1P1PP1/RNBQR1K1 b - - 0 9",
    "3r1rk1/1bq1bppp/p3pn2/1pn5/3BP3/P1N2P2/1PB3PP/2RQ1R1K w - - 3 19",
    "6k1/5pp1/4p2p/3pP3/1p1P2P1/1P3K1P/1P6/8 w - - 0 36",
    "8/5pk1/4p1p1/3pP2p/3P1P1P/r5P1/4RK2/8 b - - 4 41",
    "4rrk1/pp1b1pp1/2p2n1p/3p4/3P1B2/2NQPN1P/qPP2PP1/2KR3R w - - 0 17",
    "r1b2rk1/ppq2pp1/2n1pn1p/2bp4/8/1NN1P1P1/PP2BP1P/R1BQ1RK1 w - - 2 13",
    "8/8/1p1k1p2/p1p2P1p/P1P1K2P/1P6/8/8 w - - 4 50",
    "2r3k1/pq2rpp1/4p2p/1P1pP3/3Q4/2P3P1/5P1P/1R2R1K1 b - - 0 28",
    "5rk1/q6p/2p3bR/1pPp1rP1/1P1Pp3/P3B1Q1/1K3P2/R7 w - - 93 90",
    "r2qr1k1/pb1nbppp/1p3n2/3p2B1/3N4/P1NBP3/1P3PPP/2RQ1RK1 b - - 5 15",
    "1r4k1/3b1p1p/p1pq2p1/3p4/1P1P4/P1NQP1P1/5P1P/1R4K1 b - - 2 26",
    "8/3k4/3b1p2/1p1P1P1p/pP2K2P/P2B4/8/8 b - - 9 58",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "2k4r/ppp2ppp/2n2n2/2b1pb2/2P1q3/P1N1PN2/1PQ1BPPP/R1B2RK1 w - - 1 12",
    "7k/8/8/r4pPK/8/8/8/8 w - f6 0 2",
    "3rr1k1/pp3pp1/2p2n1p/8/2PN4/1P1RP3/P4PPP/3R2K1 b - - 1 23",
    "rnbq1rk1/ppp1ppbp/3p1np1/8/2PPP3/2N2N2/PP3PPP/R1BQKB1R w KQ - 2 6",
    "8/8/4kpp1/3p1b2/p6P/2B5/6P1/6K1 b - - 0 47",
};

// Returns the total node count, which must not change for pure optimisations.
inline u64 run_bench(Searcher& s, int depth, bool print) {
    const bool verbose = s.verbose;
    s.verbose = false;
    u64 total = 0;
    const i64 begin = now_us();
    int index = 0;
    for (const char* fen : BENCH_FENS) {
        Position p;
        p.set_fen(fen);
        s.new_game();
        Limits l;
        l.depth = depth;
        s.stop = false;
        const SearchResult r = s.run(p, {}, l, now_us());
        total += r.nodes;
        if (print) std::printf("%2d  %10llu  %-6s %6d\n", ++index, (unsigned long long)r.nodes, r.best.uci().c_str(), r.score);
    }
    const double seconds = double(now_us() - begin) / 1e6;
    s.verbose = verbose;
    std::printf("bench depth %d: %llu nodes %.0f nps %.3f s\n", depth, (unsigned long long)total, double(total) / seconds, seconds);
    std::fflush(stdout);
    return total;
}

}  // namespace LARK_NS
