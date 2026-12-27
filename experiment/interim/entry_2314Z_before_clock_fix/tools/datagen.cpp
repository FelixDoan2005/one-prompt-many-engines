// Self-play training data and opening books, produced by this engine only.
//
//   datagen play --out DIR --threads 28 --seconds 1200 --nodes 5000 --seed 1
//   datagen book --out openings.epd --count 5000 --seed 7
//
// --natural P starts P percent of the games from sampled sensible openings
// instead of random moves.
#include "../src/search.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

using namespace LARK_NS;

// 32 bytes per position, always seen from the side to move: with Black to move
// the board is flipped and the colours are exchanged.
struct Record {
    u64 occ;
    u8 pieces[16];  // one nibble per occupied square, lowest square first
    i16 score;      // centipawns for the side to move
    u8 result;      // 0 loss, 1 draw, 2 win for the side to move
    u8 rule50;
    u16 ply;
    u8 stm;
    u8 aside;  // 1 for a position beside the game, which has no result
};
static_assert(sizeof(Record) == 32);

static Record pack(const Position& p, int score, int ply) {
    Record r{};
    const int flip = p.stm == WHITE ? 0 : 56;
    r.occ = p.stm == WHITE ? p.occ() : __builtin_bswap64(p.occ());
    int i = 0;
    for (u64 b = r.occ; b; ++i) {
        const int pc = p.board[pop_lsb(b) ^ flip] ^ p.stm;
        r.pieces[i / 2] |= u8(pc << (4 * (i & 1)));
    }
    r.score = i16(score);
    r.rule50 = u8(std::min<int>(p.rule50, 255));
    r.ply = u16(ply);
    r.stm = p.stm;
    return r;
}

struct Args {
    std::string mode, out;
    int threads = 28;
    double seconds = 60;
    u64 nodes = 5000, seed = 1;
    int count = 1000;
    int limit = 100;
    int hash_kb = 4096;
    int natural = 0;                  // percentage of games with sampled sensible openings
    int aside = 0;                    // percentage of moves with an extra position
    int cpu_low = -1, cpu_high = -1;  // restrict the process to these cores
};

// Independent stream for every seed and thread. Both go through the mixing
// function: the generator steps by a constant, so plainly related start values
// would replay each other's games.
static Rng stream(u64 seed, int id) {
    u64 a = seed + 0x6C61726B73707572ULL, b = u64(id) + 0x5EEDULL;
    a = splitmix64(a);
    b = splitmix64(b);
    a ^= b >> 7 ^ b << 19;
    return Rng(splitmix64(a));
}

// Random legal moves from the start position. Returns false on a dead end.
static bool random_opening(Rng& rng, Position& p, std::vector<u64>& keys, int plies) {
    p.set_fen(START_FEN);
    keys.clear();
    for (int i = 0; i < plies; ++i) {
        const MoveList l = legal_moves(p);
        if (!l.size) return false;
        const Move m = l[int(rng.below(u32(l.size)))];
        keys.push_back(p.key);
        p.make(m);
    }
    return has_legal_move(p);
}

// Openings made of sensible moves. A quiescence search scores each move, which is
// then drawn with a chance that falls with the score it gives up. The first few
// positions come back in every game, so their scores are kept.
class OpeningSampler {
    std::unordered_map<u64, std::vector<i16>> known_;

   public:
    bool play(Rng& rng, Searcher& s, Position& p, std::vector<u64>& keys, int plies) {
        const double temperature = 6 + 14 * rng.unit();  // centipawns; varies how orthodox a game is
        p.set_fen(START_FEN);
        keys.clear();
        for (int i = 0; i < plies; ++i) {
            const MoveList l = legal_moves(p);
            if (!l.size) return false;
            std::vector<i16> scores;
            if (const auto it = known_.find(p.key); it != known_.end()) scores = it->second;
            else {
                for (Move m : l) {
                    Position q = p;
                    q.make(m);
                    scores.push_back(i16(-s.settled_score(q)));
                }
                if (i < 5 && known_.size() < 200000) known_.emplace(p.key, scores);
            }
            const int best = *std::max_element(scores.begin(), scores.end());
            double total = 0, share[MAX_MOVES];
            for (int k = 0; k < l.size; ++k) total += share[k] = std::exp((scores[std::size_t(k)] - best) / temperature);
            double at = rng.unit() * total;
            int pick = 0;
            while (pick + 1 < l.size && (at -= share[pick]) > 0) ++pick;
            keys.push_back(p.key);
            p.make(l[pick]);
        }
        return has_legal_move(p);
    }
};

static int run_play(const Args& a) {
    std::filesystem::create_directories(a.out);
    std::atomic<u64> written{0}, games{0}, searched{0}, results[3]{};
    const i64 begin = now_us();
    const auto seconds = [&] { return double(now_us() - begin) / 1e6; };

    const auto worker = [&](int id) {
        Rng rng = stream(a.seed, id);
        Searcher s(1);
        s.tt.resize_kb(std::size_t(a.hash_kb));
        s.verbose = false;
        std::ofstream file(a.out + "/s" + std::to_string(a.seed) + "_t" + std::to_string(id) + ".bin", std::ios::binary);
        std::vector<Record> buffer, game;
        std::vector<u64> keys;
        OpeningSampler sampler;
        Position p;
        while (seconds() < a.seconds) {
            if (int(rng.below(100)) < a.natural) {
                if (!sampler.play(rng, s, p, keys, 6 + int(rng.below(9)))) continue;
            } else if (!random_opening(rng, p, keys, 7 + int(rng.below(3)))) {
                continue;
            }
            // A quick look rejects lopsided openings. Tables carry over from game
            // to game: clearing megabytes for each short game costs more than it helps.
            Limits check;
            check.soft_nodes = 200;
            check.nodes = 600;
            if (std::abs(s.run(p, keys, check, now_us()).score) > 350) continue;
            game.clear();
            int white_result = -1, win_count = 0, win_sign = 0, draw_count = 0;
            // Decided games teach little, so most stop early; one in ten is
            // played out to keep simple wins in the data.
            const int decided = rng.below(10) ? 550 : 1200;
            for (int ply = int(keys.size());; ++ply) {
                if (!has_legal_move(p)) {
                    white_result = !p.in_check() ? 1 : p.stm == WHITE ? 0 : 2;
                    break;
                }
                if (p.rule50 >= 100 || p.dead_material() || ply >= 500 ||
                    std::count(keys.end() - std::min<std::ptrdiff_t>(p.rule50, std::ptrdiff_t(keys.size())), keys.end(), p.key) >= 2) {
                    white_result = 1;
                    break;
                }
                Limits l;
                // Positions in check or with a capture as best move are played but
                // not recorded, so they get by with a shorter search.
                l.soft_noisy = a.nodes * 2 / 5;
                l.soft_nodes = p.in_check() ? l.soft_noisy : a.nodes;
                l.nodes = a.nodes * 8;
                const SearchResult r = s.run(p, keys, l, now_us());
                searched += r.nodes;
                const int white_score = p.stm == WHITE ? r.score : -r.score;
                if (!p.in_check() && !r.best.is_noisy() && std::abs(r.score) < 4000) game.push_back(pack(p, r.score, ply));

                const int sign = white_score > decided ? 1 : white_score < -decided ? -1 : 0;
                win_count = sign && sign == win_sign ? win_count + 1 : sign ? 1 : 0;
                win_sign = sign;
                draw_count = std::abs(white_score) <= 8 && ply > 70 ? draw_count + 1 : 0;
                if (is_mate(white_score) || win_count >= 5) {
                    white_result = white_score > 0 ? 2 : 0;
                    break;
                }
                if (draw_count >= 10) {
                    white_result = 1;
                    break;
                }
                keys.push_back(p.key);
                if (int(rng.below(100)) < a.aside) {
                    // Label a position one ordinary move away from the game: the
                    // search evaluates far more of those than of best moves.
                    MoveList l2 = legal_moves(p);
                    Move other = NO_MOVE;
                    for (int tries = 0; tries < 6 && !other; ++tries) {
                        const Move m = l2[int(rng.below(u32(l2.size)))];
                        if (m != r.best && p.see_ge(m, 0)) other = m;
                    }
                    if (other) {
                        Position q = p;
                        q.make(other);
                        if (!q.in_check() && q.rule50 < 90 && has_legal_move(q) && !q.dead_material()) {
                            l.soft_nodes = a.nodes;
                            const SearchResult x = s.run(q, keys, l, now_us());
                            searched += x.nodes;
                            if (!x.best.is_noisy() && std::abs(x.score) < 4000) {
                                game.push_back(pack(q, x.score, ply + 1));
                                game.back().aside = 1;
                            }
                        }
                    }
                }
                p.make(r.best);
            }
            for (Record& r : game) r.result = u8(r.stm == WHITE ? white_result : 2 - white_result);
            buffer.insert(buffer.end(), game.begin(), game.end());
            written += game.size();
            ++games;
            ++results[white_result];
            if (buffer.size() > 1 << 15) {
                file.write(reinterpret_cast<const char*>(buffer.data()), std::streamsize(buffer.size() * sizeof(Record)));
                buffer.clear();
            }
        }
        file.write(reinterpret_cast<const char*>(buffer.data()), std::streamsize(buffer.size() * sizeof(Record)));
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < a.threads; ++i) pool.emplace_back(worker, i);
    std::thread monitor([&] {
        double shown = 0;
        while (seconds() < a.seconds) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            if (seconds() - shown < 60) continue;
            shown = seconds();
            std::printf("%.0fs games %llu positions %llu (%.0f/s) nodes/s %.1fM W/D/L %llu/%llu/%llu\n", shown, (unsigned long long)games,
                        (unsigned long long)written, double(written) / shown, double(searched) / shown / 1e6, (unsigned long long)results[2],
                        (unsigned long long)results[1], (unsigned long long)results[0]);
            std::fflush(stdout);
        }
    });
    for (std::thread& t : pool) t.join();
    monitor.join();
    std::printf("done %.0fs games %llu positions %llu nodes/s %.1fM\n", seconds(), (unsigned long long)games, (unsigned long long)written,
                double(searched) / seconds() / 1e6);
    return 0;
}

static int run_book(const Args& a) {
    std::ofstream file(a.out);
    std::mutex mutex;
    std::set<u64> seen;
    std::atomic<int> made{0};
    const auto worker = [&](int id) {
        Rng rng = stream(~a.seed, id);
        Searcher s(8);
        s.verbose = false;
        Position p;
        std::vector<u64> keys;
        OpeningSampler sampler;
        while (made < a.count) {
            if (int(rng.below(100)) < a.natural) {
                if (!sampler.play(rng, s, p, keys, 6 + int(rng.below(9)))) continue;
            } else if (!random_opening(rng, p, keys, 6 + int(rng.below(5)))) {
                continue;
            }
            if (p.in_check()) continue;
            s.new_game();
            Limits l;
            l.nodes = 60000;
            if (std::abs(s.run(p, keys, l, now_us()).score) > a.limit) continue;
            const std::lock_guard<std::mutex> lock(mutex);
            if (made >= a.count || !seen.insert(p.key).second) continue;
            ++made;
            Position clean = p;
            clean.rule50 = 0;
            file << clean.fen() << "\n";
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < a.threads; ++i) pool.emplace_back(worker, i);
    for (std::thread& t : pool) t.join();
    std::printf("wrote %d openings\n", int(made));
    return 0;
}

int main(int argc, char** argv) {
#if defined(_WIN32)
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
#endif
    Args a;
    a.mode = argc > 1 ? argv[1] : "";
    for (int i = 2; i + 1 < argc; i += 2) {
        const std::string k = argv[i], v = argv[i + 1];
        if (k == "--out") a.out = v;
        else if (k == "--threads") a.threads = std::stoi(v);
        else if (k == "--seconds") a.seconds = std::stod(v);
        else if (k == "--nodes") a.nodes = std::stoull(v);
        else if (k == "--seed") a.seed = std::stoull(v);
        else if (k == "--count") a.count = std::stoi(v);
        else if (k == "--limit") a.limit = std::stoi(v);
        else if (k == "--hash") a.hash_kb = std::stoi(v) * 1024;
        else if (k == "--hash-kb") a.hash_kb = std::stoi(v);
        else if (k == "--aside") a.aside = std::stoi(v);
        else if (k == "--natural") a.natural = std::stoi(v);
        else if (k == "--cpus") {
            a.cpu_low = std::stoi(v);
            a.cpu_high = std::stoi(v.substr(v.find('-') + 1));
        }
        else {
            std::fprintf(stderr, "unknown argument %s\n", k.c_str());
            return 2;
        }
    }
#if defined(_WIN32)
    if (a.cpu_low >= 0) SetProcessAffinityMask(GetCurrentProcess(), ((DWORD_PTR(2) << (a.cpu_high - a.cpu_low)) - 1) << a.cpu_low);
#endif
    if (a.mode == "play" && !a.out.empty()) return run_play(a);
    if (a.mode == "book" && !a.out.empty()) return run_book(a);
    std::fprintf(stderr, "usage: datagen play|book --out PATH (see the header)\n");
    return 2;
}
