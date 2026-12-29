// Self play data generation: random opening plies, then fixed node searches.
#include "datagen.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include "movegen.h"
#include "nnue.h"
#include "search.h"

namespace {

struct Random {
    u64 s;
    u64 next() {
        u64 z = (s += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
    int below(int n) { return int(next() % u64(n)); }
};

// Plays random legal moves from the start position. False if the game ended.
bool randomOpening(Position& pos, Random& rng, int plies) {
    pos.set(Position::StartFen);
    for (int i = 0; i < plies; ++i) {
        MoveList list;
        generate<ALL_MOVES>(pos, list);
        if (!list.size)
            return false;
        // prefer pawn and minor piece moves so openings stay plausible
        Move m = list.moves[rng.below(list.size)];
        for (int tries = 0; tries < 2; ++tries) {
            const PieceType pt = typeOf(pos.pieceOn(m.from()));
            if (pt != KING && pt != ROOK && pt != QUEEN)
                break;
            m = list.moves[rng.below(list.size)];
        }
        pos.doMove(m);
    }
    MoveList list;
    generate<ALL_MOVES>(pos, list);
    return list.size > 0;
}

PackedPosition pack(const Position& pos, int whiteScore) {
    PackedPosition p{};
    p.occupancy = pos.pieces();
    Bitboard occ = p.occupancy;
    int i = 0;
    while (occ) {
        const int s = popLsb(occ);
        p.pieces[i / 2] |= u8(int(pos.pieceOn(s)) << (4 * (i & 1)));
        ++i;
    }
    p.score = i16(std::clamp(whiteScore, -32000, 32000));
    p.stm = u8(pos.side());
    p.halfmove = u8(std::min(pos.halfmoveClock(), 255));
    return p;
}

struct Shared {
    std::atomic<u64> positions{0};
    std::atomic<u64> games{0};
    std::atomic<bool> stop{false};
    std::atomic<int> results[3] = {{0}, {0}, {0}};
};

void worker(int id, const DatagenOptions& opt, Shared& shared) {
    Random rng{opt.seed * 1000003ULL + u64(id) * 7919ULL + 12345};
    auto tt = std::make_unique<TranspositionTable>();
    tt->resize(std::size_t(opt.hashMb));
    auto searcher = std::make_unique<Searcher>(*tt);

    const std::string path = opt.out + "_s" + std::to_string(opt.seed) + "_t" + std::to_string(id) + ".bin";
    FILE* f = std::fopen(path.c_str(), "ab");
    if (!f) {
        std::fprintf(stderr, "cannot open %s\n", path.c_str());
        return;
    }
    std::vector<PackedPosition> records;
    Position pos;

    while (!shared.stop.load(std::memory_order_relaxed)) {
        const int plies = 8 + rng.below(2);
        if (!randomOpening(pos, rng, plies))
            continue;
        tt->clear();
        searcher->clear();

        // reject openings that are already decided
        {
            SearchLimits l;
            l.softNodes = opt.nodes * 2;
            l.nodes = opt.nodes * 20;
            l.start = Clock::now();
            const SearchResult r = searcher->run(pos, l, nullptr);
            if (std::abs(r.score) > 400)
                continue;
        }

        records.clear();
        int result = -1;
        int winCount = 0, winSign = 0, drawCount = 0;
        for (int ply = plies;; ++ply) {
            MoveList legal;
            generate<ALL_MOVES>(pos, legal);
            if (!legal.size) {
                result = pos.inCheck() ? (pos.side() == WHITE ? 0 : 2) : 1;
                break;
            }
            if (pos.halfmoveClock() >= 100 || pos.insufficientMaterial() || pos.isRepetition(0) || ply >= 400) {
                result = 1;
                break;
            }
            SearchLimits l;
            l.softNodes = opt.nodes;
            l.nodes = opt.nodes * 8;
            l.start = Clock::now();
            const SearchResult r = searcher->run(pos, l, nullptr);
            const int white = pos.side() == WHITE ? r.score : -r.score;

            const bool quiet = !pos.inCheck() && !pos.isNoisy(r.best) && std::abs(r.score) < 20000;
            if (quiet) {
                PackedPosition p = pack(pos, white);
                p.ply = u16(ply);
                records.push_back(p);
            }

            // adjudication
            const int sign = white > 1200 ? 1 : white < -1200 ? -1 : 0;
            winCount = sign != 0 && sign == winSign ? winCount + 1 : sign != 0 ? 1 : 0;
            winSign = sign;
            drawCount = std::abs(white) <= 8 && ply >= 80 ? drawCount + 1 : 0;
            if (std::abs(r.score) >= VALUE_MATE_IN_MAX) {
                result = white > 0 ? 2 : 0;
                break;
            }
            if (winCount >= 5) {
                result = winSign > 0 ? 2 : 0;
                break;
            }
            if (drawCount >= 12) {
                result = 1;
                break;
            }
            pos.doMove(r.best);
            if (shared.stop.load(std::memory_order_relaxed))
                break;
        }
        if (result < 0)
            continue;  // stopped mid game
        for (auto& p : records)
            p.result = u8(result);
        if (!records.empty()) {
            std::fwrite(records.data(), sizeof(PackedPosition), records.size(), f);
            std::fflush(f);
        }
        shared.positions += records.size();
        shared.games += 1;
        shared.results[result] += 1;
    }
    std::fclose(f);
}

}  // namespace

int runDatagen(const DatagenOptions& opt) {
    if (!opt.net.empty() && !nnue::loadFromFile(opt.net)) {
        std::fprintf(stderr, "cannot load net %s\n", opt.net.c_str());
        return 1;
    }
    Shared shared;
    std::vector<std::thread> threads;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < opt.threads; ++i)
        threads.emplace_back(worker, i, std::cref(opt), std::ref(shared));

    const std::string stopFile = opt.out + ".stop";
    double lastReport = 0;
    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        const bool stopRequested = std::filesystem::exists(stopFile);
        if (t - lastReport >= 30 || t >= opt.seconds || stopRequested) {
            lastReport = t;
            std::printf("t %.0f s  games %llu  positions %llu  pos/s %.0f  results b/d/w %d/%d/%d\n", t,
                        static_cast<unsigned long long>(shared.games.load()),
                        static_cast<unsigned long long>(shared.positions.load()),
                        double(shared.positions.load()) / std::max(t, 1.0), shared.results[0].load(),
                        shared.results[1].load(), shared.results[2].load());
            std::fflush(stdout);
        }
        if (t >= opt.seconds || stopRequested)
            break;
    }
    shared.stop = true;
    for (auto& th : threads)
        th.join();
    std::printf("done: %llu positions\n", static_cast<unsigned long long>(shared.positions.load()));
    return 0;
}

int runGenfens(int count, u64 seed, int plies, int maxScore, const std::string& out) {
    FILE* f = std::fopen(out.c_str(), "wb");
    if (!f)
        return 1;
    Random rng{seed * 2654435761ULL + 17};
    TranspositionTable tt;
    tt.resize(16);
    auto searcher = std::make_unique<Searcher>(tt);
    std::set<u64> seen;
    int written = 0;
    Position pos;
    while (written < count) {
        if (!randomOpening(pos, rng, plies + rng.below(2)) || pos.inCheck())
            continue;
        if (!seen.insert(pos.key()).second)
            continue;
        tt.clear();
        searcher->clear();
        SearchLimits l;
        l.softNodes = 40000;
        l.nodes = 400000;
        l.start = Clock::now();
        const SearchResult r = searcher->run(pos, l, nullptr);
        if (std::abs(r.score) > maxScore)
            continue;
        std::fprintf(f, "%s\n", pos.fen().c_str());
        ++written;
    }
    std::fclose(f);
    return 0;
}
