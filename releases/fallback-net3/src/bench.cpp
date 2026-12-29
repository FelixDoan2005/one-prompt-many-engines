#include "bench.h"

#include <cstdio>
#include <functional>
#include <string>

namespace {

// Opening, middlegame, tactical, check and ending positions for both sides.
const char* BenchPositions[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "rnbqkb1r/pp2pppp/3p1n2/8/3NP3/2N5/PPP2PPP/R1BQKB1R b KQkq - 0 5",
    "r1bqkbnr/pppp1ppp/2n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R b KQkq - 3 3",
    "rnbqk2r/ppp1bppp/4pn2/3p4/2PP4/2N2N2/PP2PPPP/R1BQKB1R w KQkq - 4 5",
    "r2q1rk1/pb1nbppp/1p2pn2/2pp4/3P4/1P1BPN2/PBPNQPPP/R4RK1 w - - 0 10",
    "2rq1rk1/pp1bppbp/3p1np1/4n3/3NP3/1BN1BP2/PPPQ2PP/2KR3R w - - 6 12",
    "r1bq1rk1/pp3ppp/2n1pn2/2bp4/2B5/2N1PN2/PP3PPP/R1BQ1RK1 w - - 2 10",
    "3r1rk1/p4ppp/1pq1p3/8/2P1n3/1P2PNP1/P1Q2P1P/3R1RK1 w - - 0 21",
    "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1",
    "8/8/4kpp1/3p4/p2P4/P3KPP1/8/8 w - - 0 40",
    "8/5pk1/6p1/3R4/8/6P1/r4P1P/6K1 b - - 0 35",
    "4k3/8/8/8/8/8/4P3/4K3 w - - 0 1",
    "8/8/8/4k3/8/4K3/4BN2/8 w - - 0 1",
    "5rk1/1p1q1ppp/p2p4/3Pn3/1PP1b3/P3B3/4BPPP/Q4RK1 b - - 0 22",
    "1r4k1/p4ppp/8/3Q4/8/2P3P1/5qBP/4R2K b - - 0 30",
    "r1b2rk1/2q1bppp/p2p1n2/np2p3/3PP3/5N1P/PPBN1PP1/R1BQR1K1 b - - 0 13",
    "2kr3r/ppp2ppp/2n5/2b1q3/4n3/2P2N2/PP2BPPP/R1BQ1RK1 w - - 0 12",
    "8/1k6/1p3p2/p2p1Pp1/P2P2P1/1P3K2/8/8 b - - 1 45",
    "r2qkb1r/pp2nppp/3p4/2pNN1B1/2BnP3/3P4/PPP2PPP/R2bK2R w KQkq - 1 1",
    "3q2k1/pb3pp1/4p2p/2r5/8/1P2PQ1P/P4PPN/3R2K1 b - - 0 27",
    "8/2k5/3p4/p2P1p2/P2P1P2/8/3K4/8 w - - 0 1",
    "6k1/p4p1p/4p1p1/8/1P6/P3q2P/5rPK/2R1Q3 w - - 0 35",
    "r5k1/pp4pp/4p3/3nPp2/3P1r2/P4N2/1P4PP/2R2RK1 w - - 0 22",
};

}  // namespace

void runBench(int depth, Searcher& searcher, TranspositionTable& tt) {
    if (depth <= 0)
        depth = 12;
    const auto savedOutput = searcher.output;
    searcher.output = nullptr;
    u64 total = 0;
    u64 signature = 0;
    double seconds = 0;
    int index = 0;
    for (const char* fen : BenchPositions) {
        Position pos;
        if (!pos.set(fen)) {
            std::printf("bad bench position %d\n", index);
            continue;
        }
        tt.clear();
        searcher.clear();
        SearchLimits limits;
        limits.depth = depth;
        limits.start = Clock::now();
        const SearchResult r = searcher.run(pos, limits, nullptr);
        seconds += std::chrono::duration<double>(Clock::now() - limits.start).count();
        total += r.nodes;
        signature = signature * 1099511628211ULL ^ (r.nodes + (u64(u16(r.best.data)) << 32) + u64(u16(r.score)));
        std::printf("position %2d  nodes %9llu  score %6d  best %s\n", ++index,
                    static_cast<unsigned long long>(r.nodes), r.score, moveToUci(r.best).c_str());
    }
    searcher.output = savedOutput;
    std::printf("depth %d  total nodes %llu  time %.3f s  nps %.0f  signature %016llx\n", depth,
                static_cast<unsigned long long>(total), seconds, double(total) / std::max(seconds, 1e-9),
                static_cast<unsigned long long>(signature));
    std::fflush(stdout);
}
