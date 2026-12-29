#include "uci.h"

#include <atomic>
#include <cstdio>
#include <deque>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>

#include "bench.h"
#include "movegen.h"
#include "nnue.h"
#include "search.h"

namespace {

std::mutex outputMutex;

void say(const std::string& line) {
    std::lock_guard<std::mutex> lock(outputMutex);
    std::fputs(line.c_str(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

class Session {
public:
    Session() {
        tt.resize(32);  // competition default
        searcher = std::make_unique<Searcher>(tt);
        searcher->output = [](const std::string& s) { say(s); };
        pos.set(Position::StartFen);
    }
    ~Session() { stopSearch(); }

    bool handle(const std::string& line, Clock::time_point received) {
        std::istringstream in(line);
        std::string cmd;
        if (!(in >> cmd))
            return true;
        if (cmd == "uci") {
            identify();
        } else if (cmd == "isready") {
            say("readyok");
        } else if (cmd == "setoption") {
            setOption(in);
        } else if (cmd == "ucinewgame") {
            stopSearch();
            tt.clear();
            searcher->clear();
            pos.set(Position::StartFen);
        } else if (cmd == "position") {
            stopSearch();
            setPosition(in);
        } else if (cmd == "go") {
            stopSearch();
            go(in, received);
        } else if (cmd == "stop") {
            stopSearch();
        } else if (cmd == "quit") {
            stopSearch();
            return false;
        } else if (cmd == "ponderhit") {
            stopSearch();
        } else if (cmd == "d") {
            say("fen " + pos.fen());
            char buf[32];
            std::snprintf(buf, sizeof(buf), "key %016llx", static_cast<unsigned long long>(pos.key()));
            say(buf);
        } else if (cmd == "eval") {
            say("eval " + std::to_string(searcher->evaluate(pos)));
        } else if (cmd == "bench") {
            int depth = 0;
            in >> depth;
            stopSearch();
            runBench(depth, *searcher, tt);
        } else if (cmd == "wait") {
            join();
        }
        return true;
    }

private:
    Position pos;
    TranspositionTable tt;
    std::unique_ptr<Searcher> searcher;
    std::thread worker;
    std::atomic<bool> stopFlag{false};
    int moveOverhead = 30;

    void join() {
        if (worker.joinable())
            worker.join();
    }
    void stopSearch() {
        stopFlag = true;
        join();
    }

    void identify() {
        say(std::string("id name ") + ENGINE_NAME + " " + QUILLON_VERSION);
        say("id author Felix Doan and Claude");
        say("option name Hash type spin default 32 min 1 max 4096");
        say("option name Threads type spin default 1 min 1 max 1");
        say("option name Move Overhead type spin default 30 min 0 max 5000");
        say("option name Clear Hash type button");
        say("option name UseNNUE type check default true");
        say("option name EvalFile type string default <embedded>");
#ifdef QUILLON_TUNE
        for (const auto& p : paramInfos())
            say(std::string("option name ") + p.name + " type spin default " + std::to_string(p.def) + " min " +
                std::to_string(p.min) + " max " + std::to_string(p.max));
#endif
        say("uciok");
    }

    void setOption(std::istringstream& in) {
        std::string token, name, value;
        in >> token;  // "name"
        while (in >> token && token != "value")
            name += (name.empty() ? "" : " ") + token;
        while (in >> token)
            value += (value.empty() ? "" : " ") + token;
        stopSearch();
#ifdef QUILLON_TUNE
        for (const auto& p : paramInfos()) {
            if (name == p.name) {
                (*searcher).*p.member = std::clamp(int(std::strtol(value.c_str(), nullptr, 10)), p.min, p.max);
                searcher->initTables();
                return;
            }
        }
#endif
        for (auto& c : name)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        if (name == "hash") {
            const long mb = std::strtol(value.c_str(), nullptr, 10);
            tt.resize(std::size_t(std::clamp(mb, 1L, 4096L)));
        } else if (name == "move overhead") {
            moveOverhead = std::clamp(int(std::strtol(value.c_str(), nullptr, 10)), 0, 5000);
        } else if (name == "clear hash") {
            tt.clear();
        } else if (name == "usennue") {
            searcher->useNnue = value == "true";
            tt.clear();
        } else if (name == "evalfile") {
            if (value != "<embedded>" && !value.empty()) {
                if (nnue::loadFromFile(value))
                    tt.clear();
                else
                    say("info string failed to load network " + value);
            }
        }
    }

    void setPosition(std::istringstream& in) {
        std::string token, fen;
        in >> token;
        Position next;
        if (token == "startpos") {
            next.set(Position::StartFen);
            in >> token;  // possibly "moves"
        } else if (token == "fen") {
            while (in >> token && token != "moves")
                fen += token + " ";
            if (!next.set(fen)) {
                say("info string invalid fen " + fen);
                return;
            }
        } else {
            return;
        }
        if (token == "moves") {
            while (in >> token) {
                const Move m = uciToMove(next, token);
                if (!m) {
                    say("info string illegal move " + token);
                    break;
                }
                next.doMove(m);
            }
        }
        pos = next;
    }

    void perftDivide(int depth) {
        if (depth <= 0) {
            say("nodes 1");
            return;
        }
        MoveList list;
        generate<ALL_MOVES>(pos, list);
        u64 total = 0;
        for (const Move m : list) {
            pos.doMove(m);
            const u64 n = perft(pos, depth - 1);
            pos.undoMove();
            total += n;
            say(moveToUci(m) + ": " + std::to_string(n));
        }
        say("nodes " + std::to_string(total));
    }

    void go(std::istringstream& in, Clock::time_point received) {
        SearchLimits limits;
        limits.start = received;
        limits.moveOverhead = moveOverhead;
        std::string token;
        auto number = [&in]() {
            long long v = 0;
            in >> v;
            return v;
        };
        bool any = false;
        while (in >> token) {
            if (token == "perft") {
                perftDivide(int(number()));
                return;
            }
            if (token == "wtime") limits.time[WHITE] = int(number()), limits.useClock = true, any = true;
            else if (token == "btime") limits.time[BLACK] = int(number()), limits.useClock = true, any = true;
            else if (token == "winc") limits.inc[WHITE] = int(number());
            else if (token == "binc") limits.inc[BLACK] = int(number());
            else if (token == "movestogo") limits.movestogo = int(number());
            else if (token == "depth") limits.depth = int(number()), any = true;
            else if (token == "nodes") limits.nodes = u64(std::max(1LL, number())), any = true;
            else if (token == "movetime") limits.movetime = int(std::max(1LL, number())), any = true;
            else if (token == "mate") limits.mate = int(number()), any = true;
            else if (token == "infinite" || token == "ponder") limits.infinite = true, any = true;
            else if (token == "searchmoves") {
                std::string mv;
                while (in >> mv) {
                    const Move m = uciToMove(pos, mv);
                    if (m)
                        limits.searchMoves.push_back(m);
                }
            }
        }
        if (!any)
            limits.infinite = true;
        if (limits.mate > 0 && !limits.depth)
            limits.depth = 2 * limits.mate + 8;
        if (limits.infinite)
            limits.useClock = false;

        stopFlag = false;
        const Position root = pos;
        worker = std::thread([this, root, limits]() {
            const SearchResult r = searcher->run(root, limits, &stopFlag);
            if (limits.infinite) {
                while (!stopFlag.load())
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            std::string out = "bestmove " + moveToUci(r.best);
            if (r.ponder)
                out += " ponder " + moveToUci(r.ponder);
            say(out);
        });
    }
};

}  // namespace

void uciLoop(const std::vector<std::string>& initialCommands) {
    Session session;
    for (const auto& c : initialCommands)
        if (!session.handle(c, Clock::now()))
            return;
    if (!initialCommands.empty())
        return;
    std::string line;
    while (std::getline(std::cin, line)) {
        const auto received = Clock::now();
        if (!session.handle(line, received))
            return;
    }
}
