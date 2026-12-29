// Both players of a game run on the same thread, one move after the other, so
// they always get the same core speed. Games come in pairs from one opening with
// colours reversed. Scores are kept from the first player's point of view.
#include "arena.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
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
    double uniform() { return double(next() >> 11) * 0x1.0p-53; }
};

std::string argValue(int argc, char** argv, const char* name, const std::string& fallback) {
    for (int i = 2; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], name) == 0)
            return argv[i + 1];
    return fallback;
}

struct Settings {
    u64 nodes = 10000;  // soft node limit per move, unless a clock is used
    int baseMs = 0, incMs = 0;
    int overheadMs = 10;  // reserve per move when a clock is used
    int hashMb = 4;
};

struct Player {
    TranspositionTable tt;
    std::unique_ptr<Searcher> searcher;
    explicit Player(int hashMb) {
        tt.resize(std::size_t(hashMb));
        searcher = std::make_unique<Searcher>(tt);
    }
    void newGame() {
        tt.clear();
        searcher->clear();
    }
};

struct Outcome {
    int white = 1;  // 2 win, 1 draw, 0 loss
    bool timeForfeit = false;
    bool illegal = false;
};

Outcome playGame(Player& white, Player& black, const std::string& fen, const Settings& s) {
    Outcome out;
    Position pos;
    pos.set(fen);
    white.newGame();
    black.newGame();
    i64 clock[2] = {s.baseMs, s.baseMs};
    int winCount = 0, winSign = 0, drawCount = 0;
    for (int ply = 0;; ++ply) {
        MoveList legal;
        generate<ALL_MOVES>(pos, legal);
        if (!legal.size) {
            out.white = pos.inCheck() ? (pos.side() == WHITE ? 0 : 2) : 1;
            return out;
        }
        if (pos.halfmoveClock() >= 100 || pos.insufficientMaterial() || pos.isRepetition(0) || ply >= 400)
            return out;
        const Color us = pos.side();
        Player& p = us == WHITE ? white : black;
        SearchLimits l;
        if (s.baseMs) {
            l.useClock = true;
            l.time[WHITE] = int(std::max<i64>(clock[WHITE], 1));
            l.time[BLACK] = int(std::max<i64>(clock[BLACK], 1));
            l.inc[WHITE] = l.inc[BLACK] = s.incMs;
            l.moveOverhead = s.overheadMs;
        } else {
            l.softNodes = s.nodes;
            l.nodes = s.nodes * 8;
        }
        l.start = Clock::now();
        const SearchResult r = p.searcher->run(pos, l, nullptr);
        if (s.baseMs) {
            clock[us] -= std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - l.start).count();
            if (clock[us] < 0) {
                out.white = us == WHITE ? 0 : 2;
                out.timeForfeit = true;
                return out;
            }
            clock[us] += s.incMs;
        }
        if (!r.best || !pos.isLegal(r.best)) {
            out.white = us == WHITE ? 0 : 2;
            out.illegal = true;
            return out;
        }
        // adjudication on the scores of both players in turn
        const int score = us == WHITE ? r.score : -r.score;
        const int sign = score > 1000 ? 1 : score < -1000 ? -1 : 0;
        winCount = sign != 0 && sign == winSign ? winCount + 1 : sign != 0 ? 1 : 0;
        winSign = sign;
        drawCount = std::abs(score) <= 10 && ply >= 70 ? drawCount + 1 : 0;
        if (std::abs(r.score) >= VALUE_MATE_IN_MAX) {
            out.white = score > 0 ? 2 : 0;
            return out;
        }
        if (winCount >= 6) {
            out.white = winSign > 0 ? 2 : 0;
            return out;
        }
        if (drawCount >= 12)
            return out;
        pos.doMove(r.best);
    }
}

std::vector<std::string> readOpenings(const std::string& path) {
    std::ifstream in(path);
    std::vector<std::string> fens;
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        Position p;
        if (!line.empty() && p.set(line))
            fens.push_back(line);
    }
    return fens;
}

void shuffle(std::vector<std::string>& v, u64 seed) {
    Random rng{seed * 7919 + 17};
    for (std::size_t i = v.size(); i > 1; --i)
        std::swap(v[i - 1], v[rng.next() % i]);
}

bool readSettings(int argc, char** argv, Settings& s) {
    s.nodes = std::strtoull(argValue(argc, argv, "--nodes", "10000").c_str(), nullptr, 10);
    s.hashMb = std::atoi(argValue(argc, argv, "--hash", "4").c_str());
    s.overheadMs = std::atoi(argValue(argc, argv, "--overhead", "10").c_str());
    const std::string tc = argValue(argc, argv, "--tc", "");
    if (!tc.empty()) {
        const auto plus = tc.find('+');
        s.baseMs = int(std::atof(tc.substr(0, plus).c_str()) * 1000);
        s.incMs = plus == std::string::npos ? 0 : int(std::atof(tc.substr(plus + 1).c_str()) * 1000);
        if (s.baseMs <= 0)
            return false;
    }
    return true;
}

// "Name=value,Name=value" or a file with "name value" lines.
bool parseOverrides(const std::string& text, std::vector<std::pair<int SearchParams::*, int>>& out) {
    std::string all = text;
    if (!all.empty() && all[0] == '@') {
        std::ifstream in(all.substr(1));
        if (!in)
            return false;
        std::string line;
        all.clear();
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            std::string name;
            double value;
            if (ls >> name >> value)
                all += name + "=" + std::to_string(int(std::lround(value))) + ",";
        }
    }
    for (auto& c : all)
        if (c == ',')
            c = ' ';
    std::istringstream in(all);
    std::string token;
    while (in >> token) {
        const auto eq = token.find('=');
        if (eq == std::string::npos)
            return false;
        const std::string name = token.substr(0, eq);
        bool found = false;
        for (const auto& info : paramInfos())
            if (name == info.name) {
                out.emplace_back(info.member, std::atoi(token.c_str() + eq + 1));
                found = true;
            }
        if (!found) {
            std::fprintf(stderr, "unknown parameter %s\n", name.c_str());
            return false;
        }
    }
    return true;
}

void configure(Searcher& s, const std::vector<std::pair<int SearchParams::*, int>>& overrides) {
    static_cast<SearchParams&>(s) = SearchParams{};
    for (const auto& [member, value] : overrides)
        s.*member = value;
    s.initTables();
}

double eloOf(double score) {
    score = std::clamp(score, 1e-6, 1 - 1e-6);
    return -400 * std::log10(1 / score - 1);
}

struct Tally {
    int wins = 0, draws = 0, losses = 0, forfeits[2] = {0, 0}, illegal = 0;  // [first, second player]
    int penta[5] = {0, 0, 0, 0, 0};  // pair score of the first player, in half points

    int pairs() const { return penta[0] + penta[1] + penta[2] + penta[3] + penta[4]; }
    void stats(double& mean, double& var) const {
        const int n = pairs();
        mean = 0;
        var = 0;
        for (int i = 0; i < 5; ++i)
            mean += penta[i] * (i / 4.0);
        mean /= std::max(n, 1);
        for (int i = 0; i < 5; ++i)
            var += penta[i] * (i / 4.0 - mean) * (i / 4.0 - mean);
        var /= std::max(n, 1);
    }
    double llr(double elo0, double elo1) const {
        double mean, var;
        stats(mean, var);
        const double s0 = 1 / (1 + std::pow(10, -elo0 / 400)), s1 = 1 / (1 + std::pow(10, -elo1 / 400));
        return var <= 0 ? 0 : pairs() * (s1 - s0) * (2 * mean - s0 - s1) / (2 * var);
    }
    std::string report() const {
        double mean, var;
        stats(mean, var);
        const double se = std::sqrt(var / std::max(pairs(), 1));
        char buf[256];
        std::snprintf(buf, sizeof(buf),
                      "pairs %d  W/D/L %d/%d/%d  score %.4f  elo %+.1f [%+.1f, %+.1f]  penta %d/%d/%d/%d/%d"
                      "  forfeits %d/%d  illegal %d",
                      pairs(), wins, draws, losses, mean, eloOf(mean), eloOf(mean - 1.96 * se),
                      eloOf(mean + 1.96 * se), penta[0], penta[1], penta[2], penta[3], penta[4], forfeits[0],
                      forfeits[1], illegal);
        return buf;
    }
};

}  // namespace

int runArena(int argc, char** argv) {
    Settings s;
    if (!readSettings(argc, argv, s))
        return 1;
    const int threads = std::max(1, std::atoi(argValue(argc, argv, "--threads", "1").c_str()));
    const int maxPairs = std::atoi(argValue(argc, argv, "--pairs", "100").c_str());
    const double seconds = std::atof(argValue(argc, argv, "--seconds", "1e9").c_str());
    const u64 seed = std::strtoull(argValue(argc, argv, "--seed", "1").c_str(), nullptr, 10);
    auto openings = readOpenings(argValue(argc, argv, "--openings", ""));
    if (openings.empty()) {
        std::fprintf(stderr, "arena needs --openings FILE\n");
        return 1;
    }
    shuffle(openings, seed);
    std::vector<std::pair<int SearchParams::*, int>> aParams, bParams;
    if (!parseOverrides(argValue(argc, argv, "--a", ""), aParams) ||
        !parseOverrides(argValue(argc, argv, "--b", ""), bParams))
        return 1;
    std::shared_ptr<const nnue::Network> netA, netB;
    const std::string pathA = argValue(argc, argv, "--net-a", ""), pathB = argValue(argc, argv, "--net-b", "");
    if (!pathA.empty() && !(netA = nnue::readFile(pathA)))
        return std::fprintf(stderr, "cannot load %s\n", pathA.c_str()), 1;
    if (!pathB.empty() && !(netB = nnue::readFile(pathB)))
        return std::fprintf(stderr, "cannot load %s\n", pathB.c_str()), 1;
    double elo0 = 0, elo1 = 0;
    const std::string sprt = argValue(argc, argv, "--sprt", "");
    if (!sprt.empty()) {
        const auto colon = sprt.find(':');
        elo0 = std::atof(sprt.substr(0, colon).c_str());
        elo1 = std::atof(sprt.substr(colon + 1).c_str());
    }

    Tally tally;
    std::mutex mutex;
    std::atomic<int> nextPair{0};
    std::atomic<bool> stop{false};
    const auto start = std::chrono::steady_clock::now();
    auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); };
    double lastReport = 0;

    auto work = [&] {
        Player a(s.hashMb), b(s.hashMb);
        a.searcher->network = netA.get();
        b.searcher->network = netB.get();
        configure(*a.searcher, aParams);
        configure(*b.searcher, bParams);
        for (;;) {
            const int k = nextPair++;
            if (k >= maxPairs || stop || elapsed() > seconds)
                return;
            const std::string& fen = openings[std::size_t(k) % openings.size()];
            const Outcome g1 = playGame(a, b, fen, s);
            const Outcome g2 = playGame(b, a, fen, s);
            const int r1 = g1.white, r2 = 2 - g2.white;  // half points of the first player
            std::lock_guard<std::mutex> lock(mutex);
            for (const int r : {r1, r2})
                (r == 2 ? tally.wins : r == 1 ? tally.draws : tally.losses)++;
            tally.penta[r1 + r2]++;
            // the loser of a forfeited game is the one that overstepped
            if (g1.timeForfeit)
                tally.forfeits[g1.white == 0 ? 0 : 1]++;
            if (g2.timeForfeit)
                tally.forfeits[g2.white == 0 ? 1 : 0]++;
            tally.illegal += g1.illegal + g2.illegal;
            if (!sprt.empty() && std::abs(tally.llr(elo0, elo1)) >= std::log(19.0))
                stop = true;
            if (elapsed() - lastReport > 20) {
                lastReport = elapsed();
                std::printf("t %.0f s  %s", lastReport, tally.report().c_str());
                if (!sprt.empty())
                    std::printf("  llr %.2f", tally.llr(elo0, elo1));
                std::printf("\n");
                std::fflush(stdout);
            }
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < threads; ++i)
        pool.emplace_back(work);
    for (auto& t : pool)
        t.join();
    std::printf("final %s", tally.report().c_str());
    if (!sprt.empty()) {
        const double llr = tally.llr(elo0, elo1);
        std::printf("  llr %.2f (elo0 %.1f elo1 %.1f: %s)", llr, elo0, elo1,
                    llr >= std::log(19.0) ? "H1 accepted" : llr <= -std::log(19.0) ? "H0 accepted" : "inconclusive");
    }
    std::printf("  time %.0f s\n", elapsed());
    return 0;
}

int runSpsa(int argc, char** argv) {
    Settings s;
    if (!readSettings(argc, argv, s))
        return 1;
    const int threads = std::max(1, std::atoi(argValue(argc, argv, "--threads", "1").c_str()));
    const int iterations = std::atoi(argValue(argc, argv, "--iterations", "10000").c_str());
    const double seconds = std::atof(argValue(argc, argv, "--seconds", "1e9").c_str());
    const double rEnd = std::atof(argValue(argc, argv, "--r-end", "0.002").c_str());
    const u64 seed = std::strtoull(argValue(argc, argv, "--seed", "1").c_str(), nullptr, 10);
    const std::string outPath = argValue(argc, argv, "--out", "spsa.txt");
    const std::string init = argValue(argc, argv, "--init", "");
    const std::string exclude = "," + argValue(argc, argv, "--exclude", "TmSoftDiv,TmIncPct,TmNodeBase,TmNodeMult") + ",";
    auto openings = readOpenings(argValue(argc, argv, "--openings", ""));
    if (openings.empty()) {
        std::fprintf(stderr, "spsa needs --openings FILE\n");
        return 1;
    }
    shuffle(openings, seed);
    std::shared_ptr<const nnue::Network> net;
    const std::string netPath = argValue(argc, argv, "--net", "");
    if (!netPath.empty() && !(net = nnue::readFile(netPath)))
        return std::fprintf(stderr, "cannot load %s\n", netPath.c_str()), 1;

    std::vector<std::pair<int SearchParams::*, int>> initial;
    if (!parseOverrides(init.empty() ? "" : "@" + init, initial))
        return 1;
    SearchParams start{};
    for (const auto& [member, value] : initial)
        start.*member = value;

    struct Tunable {
        const ParamInfo* info;
        double theta, tail;
        bool active;
    };
    std::vector<Tunable> params;
    for (const auto& info : paramInfos()) {
        const bool active = exclude.find("," + std::string(info.name) + ",") == std::string::npos;
        params.push_back({&info, double(start.*info.member), 0.0, active});
    }

    constexpr double Alpha = 0.602, Gamma = 0.101;
    const double bigA = 0.1 * iterations;
    std::mutex mutex;
    std::atomic<int> next{0};
    int done = 0, tailCount = 0;
    const auto begin = std::chrono::steady_clock::now();
    auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count(); };
    double lastReport = 0;

    auto write = [&](const std::string& path, bool average) {
        std::ofstream out(path);
        for (const auto& p : params)
            out << p.info->name << ' '
                << std::lround(average && tailCount && p.active ? p.tail / tailCount : p.theta) << '\n';
    };

    auto work = [&](int id) {
        Player plus(s.hashMb), minus(s.hashMb);
        plus.searcher->network = minus.searcher->network = net.get();
        Random rng{seed * 1000003 + u64(id) * 65537 + 3};
        std::vector<int> delta(params.size());
        for (;;) {
            const int k = next++;
            if (k >= iterations || elapsed() > seconds)
                return;
            const double ckScale = std::pow(iterations, Gamma) / std::pow(k + 1.0, Gamma);
            std::vector<std::pair<int SearchParams::*, int>> up, down;
            {
                std::lock_guard<std::mutex> lock(mutex);
                for (std::size_t i = 0; i < params.size(); ++i) {
                    const Tunable& p = params[i];
                    delta[i] = p.active ? ((rng.next() & 1) ? 1 : -1) : 0;
                    const double ck = p.info->step * ckScale;
                    auto value = [&](double v) {
                        v = std::clamp(v, double(p.info->min), double(p.info->max));
                        return int(std::floor(v + (p.active ? rng.uniform() : 0.5)));
                    };
                    up.emplace_back(p.info->member, value(p.theta + ck * delta[i]));
                    down.emplace_back(p.info->member, value(p.theta - ck * delta[i]));
                }
            }
            configure(*plus.searcher, up);
            configure(*minus.searcher, down);
            const std::string& fen = openings[std::size_t(k) % openings.size()];
            const Outcome g1 = playGame(plus, minus, fen, s);
            const Outcome g2 = playGame(minus, plus, fen, s);
            const int result = (g1.white - 1) + (1 - g2.white);  // wins minus losses of "plus"

            std::lock_guard<std::mutex> lock(mutex);
            for (std::size_t i = 0; i < params.size(); ++i) {
                Tunable& p = params[i];
                if (!p.active)
                    continue;
                const double cEnd = p.info->step;
                const double ck = cEnd * ckScale;
                const double a = rEnd * cEnd * cEnd * std::pow(bigA + iterations, Alpha);
                const double ak = a / std::pow(bigA + k + 1.0, Alpha);
                p.theta = std::clamp(p.theta + ak / ck * result * delta[i], double(p.info->min),
                                     double(p.info->max));
            }
            ++done;
            if (done > iterations * 2 / 3) {
                for (auto& p : params)
                    p.tail += p.theta;
                ++tailCount;
            }
            if (elapsed() - lastReport > 60) {
                lastReport = elapsed();
                write(outPath, false);
                write(outPath + ".avg", true);
                std::printf("t %.0f s  iterations %d  games/s %.1f\n", lastReport, done, 2.0 * done / lastReport);
                std::fflush(stdout);
            }
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < threads; ++i)
        pool.emplace_back(work, i);
    for (auto& t : pool)
        t.join();
    write(outPath, false);
    write(outPath + ".avg", true);
    std::printf("done: %d iterations in %.0f s\n", done, elapsed());
    for (const auto& p : params)
        if (p.active)
            std::printf("%s %d -> %.1f (avg %.1f)\n", p.info->name, start.*p.info->member, p.theta,
                        tailCount ? p.tail / tailCount : p.theta);
    return 0;
}
