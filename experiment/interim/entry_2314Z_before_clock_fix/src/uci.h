// UCI front end. The calling thread reads stdin; one worker thread searches.
#pragma once

#include <condition_variable>
#include <iostream>
#include <mutex>
#include <sstream>
#include <thread>

#include "bench.h"

#ifndef LARK_VERSION
#define LARK_VERSION "dev"
#endif

namespace LARK_NS {

class Uci {
    Searcher searcher_{32};
    Position pos_;
    std::vector<u64> keys_;  // positions of the game before pos_

    std::mutex mutex_;
    std::condition_variable wake_;
    bool busy_ = false, quit_ = false;
    bool waits_for_stop_ = false;
    Limits limits_;
    int perft_depth_ = -1;
    i64 start_us_ = 0;
    std::thread worker_;

    static void say(const std::string& s) {
        std::fwrite(s.data(), 1, s.size(), stdout);
        std::fflush(stdout);
    }

    u64 stoppable_perft(const Position& p, int depth) {
        if (depth <= 3) return perft(p, depth);
        u64 n = 0;
        for (Move m : legal_moves(p)) {
            if (searcher_.stop.load(std::memory_order_relaxed)) break;
            Position q = p;
            q.make(m);
            n += stoppable_perft(q, depth - 1);
        }
        return n;
    }

    void divide(int depth) {
        u64 total = depth <= 0;
        if (depth > 0)
            for (Move m : legal_moves(pos_)) {
                Position q = pos_;
                q.make(m);
                const u64 n = stoppable_perft(q, depth - 1);
                total += n;
                say(m.uci() + ": " + std::to_string(n) + "\n");
            }
        say("nodes " + std::to_string(total) + "\n");
    }

    void work() {
        std::unique_lock<std::mutex> lock(mutex_);
        while (true) {
            wake_.wait(lock, [&] { return busy_ || quit_; });
            if (!busy_) return;
            lock.unlock();
            if (perft_depth_ >= 0) {
                divide(perft_depth_);
            } else {
                const SearchResult r = searcher_.run(pos_, keys_, limits_, start_us_);
                if (limits_.infinite) {
                    lock.lock();
                    wake_.wait(lock, [&] { return searcher_.stop.load(); });
                    lock.unlock();
                }
                say("bestmove " + r.best.uci() + "\n");
            }
            lock.lock();
            busy_ = false;
            wake_.notify_all();
        }
    }

    void request_stop() {
        const std::lock_guard<std::mutex> lock(mutex_);
        searcher_.stop = true;
        wake_.notify_all();
    }

    // Waits for the worker. An infinite search would never end by itself.
    void wait_idle() {
        if (waits_for_stop_) request_stop();
        std::unique_lock<std::mutex> lock(mutex_);
        wake_.wait(lock, [&] { return !busy_; });
        waits_for_stop_ = false;
    }

    void start(int perft_depth) {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            perft_depth_ = perft_depth;
            searcher_.stop = false;
            waits_for_stop_ = perft_depth < 0 && limits_.infinite;
            busy_ = true;
        }
        wake_.notify_all();
    }

    void position(std::istringstream& in) {
        std::string word, fen;
        in >> word;
        if (word == "startpos") {
            fen = START_FEN;
            in >> word;
        } else if (word == "fen") {
            word.clear();
            while (in >> word && word != "moves") fen += word + ' ';
        } else {
            return;
        }
        Position p;
        if (!p.set_fen(fen)) {
            say("info string invalid position ignored\n");
            return;
        }
        pos_ = p;
        keys_.clear();
        if (word != "moves") return;
        while (in >> word) {
            const Move m = parse_uci(pos_, word);
            if (!m) {
                say("info string illegal move " + word + " ignored with the rest of the line\n");
                return;
            }
            keys_.push_back(pos_.key);
            pos_.make(m);
        }
    }

    void go(std::istringstream& in) {
        const i64 now = now_us();
        Limits l;
        std::string word;
        i64 v = 0;
        bool any = false;
        while (in >> word) {
            const auto number = [&] {
                v = 0;
                if (!(in >> v)) in.clear();
                return v;
            };
            const bool mine = pos_.stm == WHITE;
            if (word == "perft") {
                const int depth = int(std::clamp<i64>(number(), 0, 20));
                start(depth);
                return;
            } else if (word == "wtime" || word == "btime") {
                number();
                if ((word[0] == 'w') == mine) {
                    l.time_ms = v;
                    l.clock = any = true;
                }
            } else if (word == "winc" || word == "binc") {
                number();
                if ((word[0] == 'w') == mine) l.inc_ms = std::max<i64>(0, v);
            } else if (word == "movestogo") {
                l.moves_to_go = int(std::clamp<i64>(number(), 0, 1000));
            } else if (word == "movetime") {
                l.move_time_ms = std::max<i64>(0, number());
                any = true;
            } else if (word == "depth") {
                l.depth = int(std::clamp<i64>(number(), 1, MAX_PLY));
                any = true;
            } else if (word == "nodes") {
                l.nodes = u64(std::max<i64>(1, number()));
                any = true;
            } else if (word == "infinite" || word == "ponder") {
                l.infinite = any = true;
            } else if (word == "searchmoves") {
                const auto at = in.tellg();
                (void)at;
                std::string text;
                while (true) {
                    const auto before = in.tellg();
                    if (!(in >> text)) break;
                    const Move m = parse_uci(pos_, text);
                    if (!m) {
                        in.clear();
                        in.seekg(before);
                        break;
                    }
                    l.search_moves.push_back(m);
                }
            }
        }
        if (!any) l.infinite = true;
        if (l.infinite) l.clock = false;
        limits_ = l;
        start_us_ = now;
        start(-1);
    }

    void set_option(std::istringstream& in) {
        std::string word, name, value;
        in >> word;
        while (in >> word && word != "value") name += (name.empty() ? "" : " ") + word;
        std::getline(in >> std::ws, value);
        while (!value.empty() && std::isspace(u8(value.back()))) value.pop_back();
        std::string key = name;
        for (char& c : key) c = char(std::tolower(u8(c)));
        const auto number = [&](int low, int high) {
            return int(std::clamp<long>(std::strtol(value.c_str(), nullptr, 10), low, high));
        };
        if (key == "hash") {
            searcher_.tt.resize(std::size_t(number(1, 4096)));
        } else if (key == "threads") {
            // Only one search worker exists.
        } else if (key == "move overhead") {
            searcher_.overhead_ms = number(0, 5000);
        } else if (key == "contempt") {
            searcher_.contempt = number(-100, 100);
        } else if (key == "clear hash") {
            searcher_.new_game();
        } else if (key == "usennue") {
            searcher_.use_nnue = nnue::AVAILABLE && value != "false";
            searcher_.new_game();
        } else {
#if defined(LARK_TUNE)
            if (name == "NodeClock") {
                param::node_clock = number(0, 1000000);
                return;
            }
            for (const param::Info& i : param::TABLE)
                if (name == i.name) {
                    *i.target = number(-1000000, 1000000);
                    searcher_.init_reductions();
                    return;
                }
#endif
            say("info string unknown option " + name + "\n");
        }
    }

    void identify() {
        std::string s = std::string("id name Larkspur ") + LARK_VERSION + "\nid author Claude\n";
        s += "option name Hash type spin default 32 min 1 max 4096\n";
        s += "option name Threads type spin default 1 min 1 max 1\n";
        s += "option name Move Overhead type spin default 30 min 0 max 5000\n";
        s += "option name Contempt type spin default 0 min -100 max 100\n";
        s += "option name Clear Hash type button\n";
        if (nnue::AVAILABLE) s += "option name UseNNUE type check default true\n";
#if defined(LARK_TUNE)
        for (const param::Info& i : param::TABLE)
            s += std::string("option name ") + i.name + " type spin default " + std::to_string(i.value) + " min " +
                 std::to_string(i.low) + " max " + std::to_string(i.high) + "\n";
#endif
        say(s + "uciok\n");
    }

   public:
    Uci() {
        pos_.set_fen(START_FEN);
        worker_ = std::thread([this] { work(); });
    }

    ~Uci() {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            quit_ = true;
        }
        wake_.notify_all();
        worker_.join();
    }

    void loop() {
        std::string line, word;
        while (std::getline(std::cin, line)) {
            std::istringstream in(line);
            word.clear();
            in >> word;
            if (word == "uci") {
                identify();
            } else if (word == "isready") {
                say("readyok\n");
            } else if (word == "stop") {
                request_stop();
            } else if (word == "quit") {
                request_stop();
                break;
            } else if (word == "position") {
                wait_idle();
                position(in);
            } else if (word == "go") {
                wait_idle();
                go(in);
            } else if (word == "setoption") {
                wait_idle();
                set_option(in);
            } else if (word == "ucinewgame") {
                wait_idle();
                searcher_.new_game();
            } else if (word == "bench") {
                wait_idle();
                int depth = 12;
                in >> depth;
                run_bench(searcher_, depth <= 0 ? 12 : depth, true);
            } else if (word == "eval") {
                wait_idle();
                say("static evaluation " + std::to_string(searcher_.evaluate_position(pos_)) + " cp for the side to move\n");
            } else if (word == "d") {
                wait_idle();
                say(pos_.fen() + "\n");
            } else if (!word.empty()) {
                say("info string unknown command " + word + "\n");
            }
        }
        wait_idle();
    }
};

inline int engine_main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "bench") {
        Searcher s(32);
        run_bench(s, argc > 2 ? std::max(1, std::atoi(argv[2])) : 12, true);
        return 0;
    }
    Uci uci;
    uci.loop();
    return 0;
}

}  // namespace LARK_NS
