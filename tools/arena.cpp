// Match runner for two UCI executables. Test-only; the engine never needs it.
//
//   arena match --a NEW --b OLD --book openings.epd --tc 5000+50 --pairs 500
//         [--concurrency 20] [--sprt 0 5] [--nodes N] [--pgn out.pgn]
//         [--opt-a Name=Value] [--opt-b Name=Value] [--no-adjudication]
//         [--node-clock NODES_PER_MS] (LARK_TUNE builds only)
//   arena spsa --a TUNE_BUILD --book openings.epd --tc 1000+10 --pairs 20000
//         [--only name,name] [--state file] [--learn R]
//
// Every worker is pinned to one core and plays both colours of an opening on
// it, so the two engines always see the same hardware.
#include "../src/movegen.h"

#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <csignal>
#include <sched.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace LARK_NS;

// ---- child processes ---------------------------------------------------------

class Process {
#if defined(_WIN32)
    HANDLE process_ = nullptr, in_ = nullptr, out_ = nullptr;
#else
    pid_t process_ = -1;
    int in_ = -1, out_ = -1;
#endif
    std::string buffer_;

   public:
    std::atomic<i64> deadline_us{0};  // the watchdog kills the process after this

    Process(const std::string& path, int cpu) {
#if defined(_WIN32)
        static std::mutex spawn;  // keeps pipe ends from leaking into siblings
        const std::lock_guard<std::mutex> lock(spawn);
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE child_in, child_out;
        CreatePipe(&child_in, &in_, &sa, 1 << 16);
        CreatePipe(&out_, &child_out, &sa, 1 << 16);
        SetHandleInformation(in_, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(out_, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOA si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = child_in;
        si.hStdOutput = child_out;
        si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        PROCESS_INFORMATION pi{};
        std::string cmd = "\"" + path + "\"";
        if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            std::fprintf(stderr, "cannot start %s\n", path.c_str());
            std::exit(1);
        }
        if (cpu >= 0) SetProcessAffinityMask(pi.hProcess, DWORD_PTR(1) << cpu);
        ResumeThread(pi.hThread);
        CloseHandle(pi.hThread);
        CloseHandle(child_in);
        CloseHandle(child_out);
        process_ = pi.hProcess;
#else
        int a[2], b[2];
        if (pipe(a) || pipe(b)) std::exit(1);
        process_ = fork();
        if (process_ == 0) {
            dup2(a[0], 0);
            dup2(b[1], 1);
            for (int fd : {a[0], a[1], b[0], b[1]}) close(fd);
#if defined(__linux__)
            if (cpu >= 0) {
                cpu_set_t set;
                CPU_ZERO(&set);
                CPU_SET(cpu, &set);
                sched_setaffinity(0, sizeof(set), &set);
            }
#endif
            execl(path.c_str(), path.c_str(), nullptr);
            _exit(127);
        }
        close(a[0]);
        close(b[1]);
        in_ = a[1];
        out_ = b[0];
#endif
    }

    void kill() {
#if defined(_WIN32)
        TerminateProcess(process_, 1);
#else
        ::kill(process_, SIGKILL);
#endif
    }

    ~Process() {
        send("quit");
#if defined(_WIN32)
        if (WaitForSingleObject(process_, 2000) != WAIT_OBJECT_0) kill();
        CloseHandle(process_);
        CloseHandle(in_);
        CloseHandle(out_);
#else
        close(in_);
        close(out_);
        waitpid(process_, nullptr, 0);
#endif
    }

    bool send(std::string s) {
        s += '\n';
#if defined(_WIN32)
        DWORD n = 0;
        return WriteFile(in_, s.data(), DWORD(s.size()), &n, nullptr) && n == s.size();
#else
        return write(in_, s.data(), s.size()) == ssize_t(s.size());
#endif
    }

    bool read_line(std::string& line) {
        while (true) {
            const std::size_t at = buffer_.find('\n');
            if (at != std::string::npos) {
                line = buffer_.substr(0, at);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                buffer_.erase(0, at + 1);
                return true;
            }
            char chunk[4096];
#if defined(_WIN32)
            DWORD n = 0;
            if (!ReadFile(out_, chunk, sizeof(chunk), &n, nullptr) || !n) return false;
#else
            const ssize_t n = read(out_, chunk, sizeof(chunk));
            if (n <= 0) return false;
#endif
            buffer_.append(chunk, std::size_t(n));
        }
    }
};

struct Watchdog {
    std::mutex mutex;
    std::vector<Process*> list;
    std::atomic<bool> done{false};
    std::thread thread{[this] {
        while (!done) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            const std::lock_guard<std::mutex> lock(mutex);
            for (Process* p : list) {
                const i64 d = p->deadline_us;
                if (d && now_us() > d) {
                    p->deadline_us = 0;
                    p->kill();
                }
            }
        }
    }};
    ~Watchdog() {
        done = true;
        thread.join();
    }
    void add(Process* p) {
        const std::lock_guard<std::mutex> lock(mutex);
        list.push_back(p);
    }
    void drop(Process* p) {
        const std::lock_guard<std::mutex> lock(mutex);
        std::erase(list, p);
    }
};
static Watchdog watchdog;

using Options = std::vector<std::pair<std::string, std::string>>;

struct EngineProcess {
    std::unique_ptr<Process> p;
    std::string path;
    Options options;
    int cpu;

    EngineProcess(std::string path_, Options opts, int cpu_) : path(std::move(path_)), options(std::move(opts)), cpu(cpu_) { start(); }
    ~EngineProcess() { watchdog.drop(p.get()); }

    void start() {
        if (p) watchdog.drop(p.get());
        p = std::make_unique<Process>(path, cpu);
        watchdog.add(p.get());
        p->send("uci");
        wait("uciok", 20000);
        for (const auto& [k, v] : options) p->send("setoption name " + k + " value " + v);
        ready();
    }
    void set(const std::string& name, const std::string& value) { p->send("setoption name " + name + " value " + value); }
    bool wait(const std::string& token, int ms) {
        p->deadline_us = now_us() + i64(ms) * 1000;
        std::string line;
        while (p->read_line(line))
            if (line.rfind(token, 0) == 0) {
                p->deadline_us = 0;
                return true;
            }
        return false;
    }
    bool ready() {
        p->send("isready");
        return wait("readyok", 20000);
    }
};

// ---- games ----------------------------------------------------------------------

struct Settings {
    i64 base_ms = 5000, inc_ms = 50;
    u64 nodes = 0;
    double node_clock = 0;  // count this many nodes as one millisecond (tuning builds)
    bool adjudicate = true;
};

struct GameRecord {
    int white_points = 1;  // 0, 1, 2
    std::string reason;
    std::string fen;
    std::vector<std::string> san;
    int fault = -1;  // colour at fault for a crash, illegal move or time loss
    int plies = 0;
    i64 least_ms[2] = {1 << 30, 1 << 30};
};

static std::string to_san(const Position& p, Move m) {
    const int type = type_of(p.board[m.from()]);
    std::string s;
    const std::string uci = m.uci();
    if (m.is_castle()) {
        s = m.flag() == CASTLE_K ? "O-O" : "O-O-O";
    } else if (type == PAWN) {
        if (m.is_capture()) s = std::string(1, uci[0]) + "x";
        s += uci.substr(2, 2);
        if (m.is_promo()) s += std::string("=") + "NBRQ"[m.promo() - KNIGHT];
    } else {
        s = std::string(1, " NBRQK"[type]);
        bool other = false, file = false, rank = false;
        for (Move o : legal_moves(p))
            if (o != m && o.to() == m.to() && type_of(p.board[o.from()]) == type) {
                other = true;
                file |= file_of(o.from()) == file_of(m.from());
                rank |= rank_of(o.from()) == rank_of(m.from());
            }
        if (other && (!file || rank)) s += uci[0];
        if (other && file) s += uci[1];
        if (m.is_capture()) s += 'x';
        s += uci.substr(2, 2);
    }
    Position q = p;
    q.make(m);
    if (q.in_check()) s += has_legal_move(q) ? '+' : '#';
    return s;
}

static GameRecord play(EngineProcess* side[2], const std::string& fen, const Settings& set) {
    GameRecord g;
    g.fen = fen;
    Position pos;
    if (!pos.set_fen(fen)) {
        g.reason = "bad opening";
        return g;
    }
    std::vector<u64> keys{pos.key};
    std::string moves;
    double clock[2] = {double(set.base_ms), double(set.base_ms)};
    int win_streak = 0, win_sign = 0, draw_streak = 0;
    for (int c = 0; c < 2; ++c) {
        side[c]->p->send("ucinewgame");
        if (!side[c]->ready()) {
            g.fault = c;
            g.white_points = c == WHITE ? 0 : 2;
            g.reason = "engine died before the game";
            return g;
        }
    }
    const auto finish = [&](int white_points, const std::string& why) {
        g.white_points = white_points;
        g.reason = why;
        return g;
    };
    while (true) {
        const int us = pos.stm;
        const MoveList legal = legal_moves(pos);
        if (!legal.size) return pos.in_check() ? finish(us == WHITE ? 0 : 2, "checkmate") : finish(1, "stalemate");
        if (pos.dead_material()) return finish(1, "insufficient material");
        if (pos.rule50 >= 100) return finish(1, "fifty moves");
        if (std::count(keys.begin(), keys.end(), pos.key) >= 3) return finish(1, "threefold repetition");
        if (g.plies >= 600) return finish(1, "length cap");

        Process& e = *side[us]->p;
        e.send("position fen " + fen + (moves.empty() ? "" : " moves" + moves));
        std::string go;
        if (set.nodes) {
            go = "go nodes " + std::to_string(set.nodes);
        } else {
            go = "go wtime " + std::to_string(std::max<i64>(1, i64(clock[0]))) + " btime " + std::to_string(std::max<i64>(1, i64(clock[1]))) +
                 " winc " + std::to_string(set.inc_ms) + " binc " + std::to_string(set.inc_ms);
        }
        const i64 allowed = set.nodes || set.node_clock > 0 ? 60000 : i64(clock[us]) + 5000;
        e.deadline_us = now_us() + allowed * 1000;
        const i64 begin = now_us();
        e.send(go);
        std::string line, best;
        int score = 0;
        bool known = false;
        double searched = 0;
        while (e.read_line(line)) {
            if (line.rfind("bestmove", 0) == 0) {
                std::istringstream in(line);
                in >> best >> best;
                break;
            }
            if (const std::size_t n = line.find(" nodes "); set.node_clock > 0 && n != std::string::npos)
                searched = std::atof(line.c_str() + n + 7);
            const std::size_t at = line.find(" score ");
            if (at != std::string::npos) {
                std::istringstream in(line.substr(at + 7));
                std::string kind;
                in >> kind >> score;
                if (kind == "mate") score = score > 0 ? 30000 : -30000;
                known = true;
            }
        }
        const double used = set.node_clock > 0 ? searched / set.node_clock : double(now_us() - begin) / 1000.0;
        e.deadline_us = 0;
        if (best.empty()) {
            g.fault = us;
            return finish(us == WHITE ? 0 : 2, "engine stopped responding");
        }
        if (!set.nodes) {
            clock[us] -= used;
            g.least_ms[us] = std::min(g.least_ms[us], i64(clock[us]));
            if (clock[us] < 0) {
                g.fault = us;
                return finish(us == WHITE ? 0 : 2, "time forfeit by " + std::to_string(-clock[us]) + " ms");
            }
            clock[us] += double(set.inc_ms);
        }
        const Move m = parse_uci(pos, best);
        if (!m) {
            g.fault = us;
            return finish(us == WHITE ? 0 : 2, "illegal move " + best);
        }
        g.san.push_back(to_san(pos, m));
        pos.make(m);
        keys.push_back(pos.key);
        moves += ' ' + best;
        ++g.plies;

        if (set.adjudicate && known) {
            const int white_score = us == WHITE ? score : -score;
            const int sign = white_score >= 900 ? 1 : white_score <= -900 ? -1 : 0;
            win_streak = sign && sign == win_sign ? win_streak + 1 : sign ? 1 : 0;
            win_sign = sign;
            draw_streak = std::abs(white_score) <= 10 && g.plies >= 60 ? draw_streak + 1 : 0;
            if (win_streak >= 6) return finish(win_sign > 0 ? 2 : 0, "win adjudication");
            if (draw_streak >= 12) return finish(1, "draw adjudication");
        }
    }
}

// ---- statistics -----------------------------------------------------------------------

struct Tally {
    i64 wdl[3]{};     // losses, draws, wins of A
    i64 pairs[5]{};   // pair points 0 to 4 halves
    i64 faults[2]{};  // per engine

    i64 games() const { return wdl[0] + wdl[1] + wdl[2]; }
    i64 count() const {
        i64 n = 0;
        for (i64 p : pairs) n += p;
        return n;
    }
    void moments(double& mean, double& var) const {
        const double n = std::max<double>(1.0, double(count()));
        mean = var = 0;
        for (int i = 0; i < 5; ++i) mean += double(pairs[i]) * i / 4.0 / n;
        for (int i = 0; i < 5; ++i) var += double(pairs[i]) * (i / 4.0 - mean) * (i / 4.0 - mean) / n;
        var = std::max(var, 1e-6);
    }
    static double elo(double s) {
        s = std::clamp(s, 1e-6, 1 - 1e-6);
        return -400.0 * std::log10(1.0 / s - 1.0);
    }
    double llr(double e0, double e1) const {
        double m, v;
        moments(m, v);
        const double s0 = 1 / (1 + std::pow(10, -e0 / 400)), s1 = 1 / (1 + std::pow(10, -e1 / 400));
        if (count() < 8) return 0;
        return double(count()) * (s1 - s0) * (2 * m - s0 - s1) / (2 * v);
    }
    std::string text() const {
        double m, v;
        moments(m, v);
        const double se = std::sqrt(v / std::max<double>(1.0, double(count())));
        const double los = 0.5 * (1 + std::erf((m - 0.5) / se / std::sqrt(2.0)));
        char b[400];
        std::snprintf(b, sizeof(b),
                      "games %lld W/D/L %lld/%lld/%lld pairs [%lld %lld %lld %lld %lld] elo %+.1f [%+.1f, %+.1f] LOS %.1f%% faults A %lld B %lld",
                      (long long)games(), (long long)wdl[2], (long long)wdl[1], (long long)wdl[0], (long long)pairs[0], (long long)pairs[1],
                      (long long)pairs[2], (long long)pairs[3], (long long)pairs[4], elo(m), elo(m - 1.96 * se), elo(m + 1.96 * se), 100 * los,
                      (long long)faults[0], (long long)faults[1]);
        return b;
    }
};

// ---- program -----------------------------------------------------------------------------

struct Args {
    std::string mode, a, b, book, pgn, state, only;
    Options opt_a, opt_b;
    Settings set;
    int pairs = 100, concurrency = 20, skip = 0, report = 50;
    u64 seed = 1;
    bool sprt = false;
    double elo0 = 0, elo1 = 5;
    int hash = 32;
    std::vector<int> cpus;
    double max_seconds = 1e9;
    double learn = 0.0025;
};

static std::string full_path(const std::string& p) { return std::filesystem::absolute(p).make_preferred().string(); }

static Args parse(int argc, char** argv) {
    Args a;
    a.mode = argc > 1 ? argv[1] : "";
    const auto option = [](const std::string& s) {
        const std::size_t at = s.find('=');
        return std::make_pair(s.substr(0, at), s.substr(at + 1));
    };
    for (int i = 2; i < argc; ++i) {
        const std::string k = argv[i];
        const auto next = [&] { return std::string(i + 1 < argc ? argv[++i] : ""); };
        if (k == "--a") a.a = full_path(next());
        else if (k == "--b") a.b = full_path(next());
        else if (k == "--book") a.book = next();
        else if (k == "--pgn") a.pgn = next();
        else if (k == "--state") a.state = next();
        else if (k == "--only") a.only = next();
        else if (k == "--opt-a") a.opt_a.push_back(option(next()));
        else if (k == "--opt-b") a.opt_b.push_back(option(next()));
        else if (k == "--pairs") a.pairs = std::stoi(next());
        else if (k == "--concurrency") a.concurrency = std::stoi(next());
        else if (k == "--skip") a.skip = std::stoi(next());
        else if (k == "--report") a.report = std::stoi(next());
        else if (k == "--seed") a.seed = std::stoull(next());
        else if (k == "--hash") a.hash = std::stoi(next());
        else if (k == "--nodes") a.set.nodes = std::stoull(next());
        else if (k == "--node-clock") {
            const std::string v = next();
            a.set.node_clock = std::stod(v);
            a.opt_a.push_back({"NodeClock", v});
            a.opt_b.push_back({"NodeClock", v});
        }
        else if (k == "--max-seconds") a.max_seconds = std::stod(next());
        else if (k == "--learn") a.learn = std::stod(next());
        else if (k == "--no-adjudication") a.set.adjudicate = false;
        else if (k == "--tc") {
            const std::string t = next();
            const std::size_t at = t.find('+');
            a.set.base_ms = std::stoll(t.substr(0, at));
            a.set.inc_ms = at == std::string::npos ? 0 : std::stoll(t.substr(at + 1));
        } else if (k == "--sprt") {
            a.sprt = true;
            a.elo0 = std::stod(next());
            a.elo1 = std::stod(next());
        } else if (k == "--cpus") {
            std::istringstream in(next());
            std::string part;
            while (std::getline(in, part, ',')) {
                const std::size_t dash = part.find('-');
                const int lo = std::stoi(part.substr(0, dash)), hi = dash == std::string::npos ? lo : std::stoi(part.substr(dash + 1));
                for (int c = lo; c <= hi; ++c) a.cpus.push_back(c);
            }
        } else {
            std::fprintf(stderr, "unknown argument %s\n", k.c_str());
            std::exit(2);
        }
    }
    return a;
}

static std::vector<std::string> load_book(const Args& a) {
    std::vector<std::string> v;
    std::ifstream f(a.book);
    std::string s;
    while (std::getline(f, s)) {
        while (!s.empty() && std::isspace(u8(s.back()))) s.pop_back();
        Position p;
        if (!s.empty() && p.set_fen(s)) v.push_back(s);
    }
    if (v.empty()) {
        std::fprintf(stderr, "no openings in %s\n", a.book.c_str());
        std::exit(2);
    }
    Rng r(a.seed);
    for (std::size_t i = v.size(); i > 1; --i) std::swap(v[i - 1], v[r.below(u32(i))]);
    return v;
}

static void write_pgn(std::ofstream& f, const GameRecord& g, const std::string& white, const std::string& black, const Settings& s, int round) {
    static const char* const R[3] = {"0-1", "1/2-1/2", "1-0"};
    f << "[Event \"Local match\"]\n[Round \"" << round << "\"]\n[White \"" << white << "\"]\n[Black \"" << black << "\"]\n[Result \""
      << R[g.white_points] << "\"]\n[FEN \"" << g.fen << "\"]\n[SetUp \"1\"]\n[Termination \"" << g.reason << "\"]\n[TimeControl \"";
    if (s.nodes) f << s.nodes << " nodes";
    else f << double(s.base_ms) / 1000 << "+" << double(s.inc_ms) / 1000;
    f << "\"]\n\n";
    Position p;
    p.set_fen(g.fen);
    int number = p.full_move;
    bool black_to_move = p.stm == BLACK;
    std::string line;
    for (std::size_t i = 0; i < g.san.size(); ++i) {
        std::string t;
        if (!black_to_move) t = std::to_string(number) + ". ";
        else if (!i) t = std::to_string(number) + "... ";
        t += g.san[i];
        if (black_to_move) ++number;
        black_to_move = !black_to_move;
        if (line.size() + t.size() > 100) {
            f << line << "\n";
            line.clear();
        }
        line += (line.empty() ? "" : " ") + t;
    }
    f << line << (line.empty() ? "" : " ") << R[g.white_points] << "\n\n" << std::flush;
}

static int run_match(const Args& args) {
    const std::vector<std::string> book = load_book(args);
    std::ofstream pgn;
    if (!args.pgn.empty()) pgn.open(args.pgn);
    std::mutex mutex;
    Tally tally;
    std::map<std::string, int> reasons;
    std::atomic<int> next{0};
    std::atomic<bool> done{false};
    const i64 begin = now_us();
    i64 least[2] = {1 << 30, 1 << 30};
    const auto file_name = [](const std::string& p) { return p.substr(p.find_last_of("/\\") + 1); };

    const auto worker = [&](int id) {
        const int cpu = args.cpus.empty() ? -1 : args.cpus[std::size_t(id) % args.cpus.size()];
        Options oa{{"Hash", std::to_string(args.hash)}, {"Threads", "1"}}, ob = oa;
        oa.insert(oa.end(), args.opt_a.begin(), args.opt_a.end());
        ob.insert(ob.end(), args.opt_b.begin(), args.opt_b.end());
        EngineProcess a(args.a, oa, cpu), b(args.b, ob, cpu);
        while (!done) {
            const int n = next++;
            if (n >= args.pairs || double(now_us() - begin) / 1e6 > args.max_seconds) break;
            const std::string& fen = book[std::size_t(n + args.skip) % book.size()];
            int pair_points = 0;
            GameRecord games[2];
            for (int k = 0; k < 2 && !done; ++k) {
                EngineProcess* side[2] = {k ? &b : &a, k ? &a : &b};
                games[k] = play(side, fen, args.set);
                if (games[k].fault >= 0) {
                    std::fprintf(stderr, "FAULT %s: %s in %s\n", file_name(side[games[k].fault]->path).c_str(), games[k].reason.c_str(), fen.c_str());
                    side[games[k].fault]->start();
                }
                pair_points += k ? 2 - games[k].white_points : games[k].white_points;
            }
            if (done) break;
            const std::lock_guard<std::mutex> lock(mutex);
            ++tally.pairs[pair_points];
            for (int k = 0; k < 2; ++k) {
                ++tally.wdl[k ? 2 - games[k].white_points : games[k].white_points];
                if (games[k].fault >= 0) ++tally.faults[games[k].fault ^ k];
                for (int c = 0; c < 2; ++c) least[c ^ k] = std::min(least[c ^ k], games[k].least_ms[c]);
                ++reasons[games[k].reason.substr(0, 20)];
                if (pgn.is_open()) {
                    const std::string na = "A " + file_name(args.a), nb = "B " + file_name(args.b);
                    write_pgn(pgn, games[k], k ? nb : na, k ? na : nb, args.set, 2 * n + k + 1);
                }
            }
            if (tally.count() % args.report == 0) {
                std::printf("%s", tally.text().c_str());
                if (args.sprt) std::printf(" LLR %.2f", tally.llr(args.elo0, args.elo1));
                std::printf(" %.0fs\n", double(now_us() - begin) / 1e6);
                std::fflush(stdout);
            }
            if (args.sprt && std::abs(tally.llr(args.elo0, args.elo1)) > std::log(19.0)) done = true;
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < args.concurrency; ++i) pool.emplace_back(worker, i);
    for (std::thread& t : pool) t.join();

    std::printf("FINAL %s", tally.text().c_str());
    if (args.sprt) {
        const double l = tally.llr(args.elo0, args.elo1);
        std::printf(" LLR %.2f (%s)", l, l > std::log(19.0) ? "H1 accepted" : l < -std::log(19.0) ? "H0 accepted" : "inconclusive");
    }
    std::printf(" %.0fs\n", double(now_us() - begin) / 1e6);
    if (!args.set.nodes) std::printf("lowest clock seen: A %lld ms, B %lld ms\n", (long long)least[0], (long long)least[1]);
    std::printf("endings:");
    for (const auto& [k, v] : reasons) std::printf(" %s=%d", k.c_str(), v);
    std::printf("\n");
    return 0;
}

// Simultaneous perturbation tuning: each pair plays theta+ against theta-.
static int run_spsa(const Args& args) {
    struct Param {
        std::string name;
        double value, low, high, step;
    };
    std::vector<Param> ps;
    {
        Process probe(args.a, -1);
        probe.send("uci");
        std::string line;
        while (probe.read_line(line) && line != "uciok") {
            std::istringstream in(line);
            std::string w, name, d1, d2, d3;
            in >> w;
            if (w != "option") continue;
            in >> w >> name;
            if (name == "Hash" || name == "Threads" || name.find('_') == std::string::npos) continue;
            Param p;
            p.name = name;
            while (in >> w) {
                if (w == "default") in >> p.value;
                if (w == "min") in >> p.low;
                if (w == "max") in >> p.high;
            }
            p.step = std::max(0.6, (p.high - p.low) / 10.0);
            if (args.only.empty() || ("," + args.only + ",").find("," + name + ",") != std::string::npos) ps.push_back(p);
        }
    }
    if (!args.state.empty()) {
        std::ifstream f(args.state);
        std::string name;
        double v;
        while (f >> name >> v)
            for (Param& p : ps)
                if (p.name == name) p.value = v;
    }
    std::printf("tuning %zu parameters over %d pairs\n", ps.size(), args.pairs);
    const std::vector<std::string> book = load_book(args);
    std::mutex mutex;
    std::atomic<int> next{0};
    const i64 begin = now_us();
    Tally tally;
    const double A = 0.1 * args.pairs;
    const auto save = [&] {
        if (args.state.empty()) return;
        std::ofstream f(args.state);
        for (const Param& p : ps) f << p.name << ' ' << p.value << '\n';
    };
    const auto worker = [&](int id) {
        const int cpu = args.cpus.empty() ? -1 : args.cpus[std::size_t(id) % args.cpus.size()];
        Options base{{"Hash", std::to_string(args.hash)}, {"Threads", "1"}};
        base.insert(base.end(), args.opt_a.begin(), args.opt_a.end());
        EngineProcess plus(args.a, base, cpu), minus(args.a, base, cpu);
        Rng rng(args.seed * 1000003 + u64(id));
        while (true) {
            const int n = next++;
            if (n >= args.pairs || double(now_us() - begin) / 1e6 > args.max_seconds) break;
            std::vector<int> sign(ps.size());
            const double ck = std::pow(double(args.pairs) / (n + 1), 0.101);
            const double ak = args.learn * std::pow((A + args.pairs) / (A + n + 1), 0.602) / std::pow(ck, 2);
            {
                const std::lock_guard<std::mutex> lock(mutex);
                for (std::size_t i = 0; i < ps.size(); ++i) {
                    sign[i] = rng.next() & 1 ? 1 : -1;
                    const double c = ps[i].step * ck * sign[i];
                    const auto text = [&](double v) {
                        v = std::clamp(v, ps[i].low, ps[i].high);
                        return std::to_string(int(std::floor(v + rng.unit())));
                    };
                    plus.set(ps[i].name, text(ps[i].value + c));
                    minus.set(ps[i].name, text(ps[i].value - c));
                }
            }
            const std::string& fen = book[std::size_t(n + args.skip) % book.size()];
            int points = 0;
            for (int k = 0; k < 2; ++k) {
                EngineProcess* side[2] = {k ? &minus : &plus, k ? &plus : &minus};
                const GameRecord g = play(side, fen, args.set);
                if (g.fault >= 0) {
                    std::fprintf(stderr, "FAULT %s in %s\n", g.reason.c_str(), fen.c_str());
                    side[g.fault]->start();
                }
                points += k ? 2 - g.white_points : g.white_points;
            }
            const std::lock_guard<std::mutex> lock(mutex);
            ++tally.pairs[points];
            for (std::size_t i = 0; i < ps.size(); ++i)
                ps[i].value = std::clamp(ps[i].value + ak * ck * ps[i].step * sign[i] * (points - 2), ps[i].low, ps[i].high);
            if (tally.count() % args.report == 0) {
                std::printf("pair %lld %.0fs:", (long long)tally.count(), double(now_us() - begin) / 1e6);
                for (const Param& p : ps) std::printf(" %s=%.1f", p.name.c_str(), p.value);
                std::printf("\n");
                std::fflush(stdout);
                save();
            }
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < args.concurrency; ++i) pool.emplace_back(worker, i);
    for (std::thread& t : pool) t.join();
    save();
    std::printf("FINAL after %lld pairs\n", (long long)tally.count());
    for (const Param& p : ps) std::printf("%s %.2f\n", p.name.c_str(), p.value);
    return 0;
}

int main(int argc, char** argv) {
#if !defined(_WIN32)
    std::signal(SIGPIPE, SIG_IGN);
#endif
    const Args a = parse(argc, argv);
    if (a.mode == "match" && !a.a.empty() && !a.b.empty()) return run_match(a);
    if (a.mode == "spsa" && !a.a.empty()) return run_spsa(a);
    std::fprintf(stderr, "usage: arena match|spsa --a ENGINE [--b ENGINE] --book FILE --tc MS+MS --pairs N (see the header)\n");
    return 2;
}
