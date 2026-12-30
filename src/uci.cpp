// Tidewater - UCI protocol front end. The search runs on its own thread so that
// stdin stays responsive (isready / stop) during a search.
#include "position.h"
#include "movegen.h"
#include "search.h"
#include "eval.h"
#include "nnue.h"
#include "tt.h"
#include <atomic>
#include <cstdio>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#ifndef ENGINE_ARCH_NAME
#define ENGINE_ARCH_NAME "default"
#endif

static const char* ENGINE_NAME = "Tidewater";
static const char* ENGINE_VERSION = "2.0";

static std::mutex outMutex;

void uci_send(const std::string& s) {
    std::lock_guard<std::mutex> lock(outMutex);
    std::fwrite(s.data(), 1, s.size(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

int run_tests(bool deep);
int datagen_main(int argc, char** argv);
int genopenings_main(int argc, char** argv);
int evalbin_main(int argc, char** argv);

namespace {

std::thread searchThread;
int hashMb = 32;

void wait_search() {
    if (searchThread.joinable()) searchThread.join();
}

void stop_search() {
    StopRequested = true;
    wait_search();
}

void set_position(Position& pos, std::istringstream& is) {
    std::string t;
    is >> t;
    Position next;
    if (t == "startpos") {
        next.set_startpos();
        if (!(is >> t)) t.clear();
    } else if (t == "fen") {
        std::string fen, w;
        t.clear();
        while (is >> w) {
            if (w == "moves") { t = w; break; }
            fen += w + " ";
        }
        if (!next.set_fen(fen)) {
            uci_send("info string invalid fen: " + fen);
            return;
        }
    } else {
        return;
    }
    if (t == "moves") {
        std::string mv;
        while (is >> mv) {
            Move m = next.parse_uci(mv);
            if (m == MOVE_NONE) {
                uci_send("info string illegal move " + mv + " ignored with the rest of the list");
                break;
            }
            next.make_move(m);
            next.compact_history();
        }
    }
    pos = next;
}

void do_perft(Position& pos, int depth) {
    if (depth <= 0) {
        uci_send("nodes 1");
        return;
    }
    MoveList list;
    generate_legal(pos, list);
    uint64_t total = 0;
    std::string out;
    for (int i = 0; i < list.size; i++) {
        Move m = list.moves[i].move;
        pos.make_move(m);
        uint64_t n = perft(pos, depth - 1);
        pos.unmake_move(m);
        total += n;
        out += move_to_uci(m) + ": " + std::to_string(n) + "\n";
    }
    out += "nodes " + std::to_string(total);
    uci_send(out);
}

void go(Position& pos, std::istringstream& is) {
    SearchLimits lim;
    std::string t;
    while (is >> t) {
        if (t == "perft") {
            int d = 0;
            is >> d;
            do_perft(pos, d);
            return;
        }
        if (t == "depth") is >> lim.depth;
        else if (t == "nodes") is >> lim.nodes;
        else if (t == "movetime") is >> lim.movetime;
        else if (t == "wtime") is >> lim.time[WHITE];
        else if (t == "btime") is >> lim.time[BLACK];
        else if (t == "winc") is >> lim.inc[WHITE];
        else if (t == "binc") is >> lim.inc[BLACK];
        else if (t == "movestogo") is >> lim.movestogo;
        else if (t == "infinite" || t == "ponder") lim.infinite = true;
    }
    for (int c = 0; c < 2; c++) {
        if (lim.inc[c] < 0) lim.inc[c] = 0;
    }
    StopRequested = false;
    Position copy = pos;
    searchThread = std::thread([copy, lim]() {
        SearchResult r = think(copy, lim);
        uci_send("bestmove " + move_to_uci(r.best));
    });
}

}  // namespace

void engine_init() {
    init_bitboards();
    Zobrist::init();
    eval_init();
    search_init();
    TT.resize(hashMb);
    NNUE::load_embedded();
    UseNNUE = NNUE::available();
}

void uci_loop(int argc, char** argv) {
    if (argc > 1) {
        std::string cmd = argv[1];
        if (cmd == "bench") {
            if (argc > 3) {
                if (!NNUE::load_file(argv[3])) { std::printf("cannot load %s\n", argv[3]); return; }
                UseNNUE = true;
            }
            bench(argc > 2 ? std::atoi(argv[2]) : 12);
            return;
        }
        if (cmd == "datagen") {
            datagen_main(argc, argv);
            return;
        }
        if (cmd == "evalbin") {
            evalbin_main(argc, argv);
            return;
        }
        if (cmd == "genopenings") {
            genopenings_main(argc, argv);
            return;
        }
    }
    Position pos;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream is(line);
        std::string tok;
        if (!(is >> tok)) continue;
        if (tok == "uci") {
            uci_send(std::string("id name ") + ENGINE_NAME + " " + ENGINE_VERSION);
            uci_send("id author Tidewater developers");
            uci_send("option name Hash type spin default 32 min 1 max 4096");
            uci_send("option name Threads type spin default 1 min 1 max 1");
            uci_send("option name Move Overhead type spin default 40 min 0 max 5000");
            uci_send("option name DisableMask type spin default 0 min 0 max 65535");
            for (int i = 0; i < NumTunables; i++)
                uci_send(std::string("option name T_") + Tunables[i].name + " type spin default " +
                         std::to_string(Tunables[i].value) + " min -100000 max 100000");
            uci_send("option name EvalFile type string default <embedded>");
            uci_send("option name UseNNUE type check default " + std::string(NNUE::available() ? "true" : "false"));
            if (!NNUE::available()) uci_send("info string NNUE network unavailable: using the classical evaluation");
            uci_send("uciok");
        } else if (tok == "isready") {
            uci_send("readyok");
        } else if (tok == "ucinewgame") {
            stop_search();
            TT.clear();
            search_clear();
        } else if (tok == "setoption") {
            std::string name, value, w;
            is >> w;  // "name"
            while (is >> w && w != "value") name += (name.empty() ? "" : " ") + w;
            std::getline(is, value);
            while (!value.empty() && value.front() == ' ') value.erase(value.begin());
            while (!value.empty() && (value.back() == ' ' || value.back() == '\r' || value.back() == '\t')) value.pop_back();
            for (auto& c : name) c = char(std::tolower(c));
            stop_search();
            if (name == "hash") {
                int mb = std::atoi(value.c_str());
                if (mb < 1) mb = 1;
                if (mb > 4096) mb = 4096;
                hashMb = mb;
                TT.resize(mb);
            } else if (name == "move overhead") {
                int v = std::atoi(value.c_str());
                SearchOpts.moveOverhead = v < 0 ? 0 : (v > 5000 ? 5000 : v);
            } else if (name == "evalfile") {
                if (NNUE::load_file(value)) {
                    UseNNUE = true;
                    uci_send("info string loaded network " + value);
                } else {
                    uci_send("info string failed to load network " + value);
                }
            } else if (name == "usennue") {
                UseNNUE = (value == "true") && NNUE::available();
            } else if (name.rfind("t_", 0) == 0) {
                for (int i = 0; i < NumTunables; i++) {
                    std::string n = std::string("t_") + Tunables[i].name;
                    for (auto& c : n) c = char(std::tolower(c));
                    if (n == name) Tunables[i].value = std::atoi(value.c_str());
                }
                search_init_tables();
            } else if (name == "disablemask") {
                DisableMask = std::atoi(value.c_str());
            } else if (name == "threads") {
                // single-threaded search; value ignored
            }
        } else if (tok == "position") {
            stop_search();
            set_position(pos, is);
        } else if (tok == "go") {
            stop_search();
            go(pos, is);
        } else if (tok == "stop") {
            stop_search();
        } else if (tok == "ponderhit") {
            // pondering is not used; treat as stop of an infinite search
            stop_search();
        } else if (tok == "quit") {
            stop_search();
            break;
        } else if (tok == "d") {
            uci_send(pos.fen());
        } else if (tok == "eval") {
            uci_send("info string eval " + std::to_string(evaluate(pos)) + " hce " + std::to_string(evaluate_hce(pos)) +
                     " nnue " + (NNUE::available() ? std::to_string(NNUE::evaluate(pos)) : std::string("n/a")) +
                     " net " + NNUE::description() + (NNUE::uses_avx2() ? " avx2" : " sse"));
        } else if (tok == "bench") {
            stop_search();
            int d = 12;
            is >> d;
            bench(d);
        } else if (tok == "test") {
            stop_search();
            run_tests(false);
        }
    }
    stop_search();
}
