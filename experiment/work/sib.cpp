// sib.cpp IN.bin OUT.bin COUNT NODES THREADS SEED : all quiet replies of sampled positions with search scores; the ply field holds the parent number
#include "../src/search.h"
#include <fstream>
#include <mutex>
#include <thread>
using namespace LARK_NS;
struct Record { u64 occ; u8 pieces[16]; i16 score; u8 result; u8 rule50; u16 ply; u8 stm; u8 aside; };
static Record pack(const Position& p, int score, int ply) {
    Record r{}; const int flip = p.stm == WHITE ? 0 : 56; r.occ = p.stm == WHITE ? p.occ() : __builtin_bswap64(p.occ()); int i = 0;
    for (u64 b = r.occ; b; ++i) { const int pc = p.board[pop_lsb(b) ^ flip] ^ p.stm; r.pieces[i / 2] |= u8(pc << (4 * (i & 1))); }
    r.score = i16(score); r.rule50 = u8(std::min<int>(p.rule50, 255)); r.ply = u16(ply); r.stm = p.stm; r.result = 1; return r;
}
static std::string fen_of(const Record& r) {
    char b[64]; std::fill(b, b + 64, 0); int i = 0;
    for (u64 o = r.occ; o; ++i) { const int s = pop_lsb(o), pc = r.pieces[i / 2] >> (4 * (i & 1)) & 15; b[s] = "PpNnBbRrQqKk"[pc]; }
    std::string f; for (int y = 7; y >= 0; --y) { int e = 0; for (int x = 0; x < 8; ++x) { const char c = b[y * 8 + x]; if (!c) { ++e; continue; } if (e) f += char('0' + e), e = 0; f += c; } if (e) f += char('0' + e); if (y) f += '/'; }
    return f + " w - - 0 1";
}
int main(int, char** v) {
    std::ifstream in(v[1], std::ios::binary); in.seekg(0, std::ios::end); const u64 n = u64(in.tellg()) / 32; const int count = std::atoi(v[3]), threads = std::atoi(v[5]); const u64 nodes = std::stoull(v[4]);
    std::vector<Record> pick(static_cast<std::size_t>(count)); u64 x = std::stoull(v[6]) * 0x9E3779B97F4A7C15ULL + 1;
    for (Record& r : pick) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; in.seekg(std::streamoff(x % n * 32)); in.read(reinterpret_cast<char*>(&r), 32); }
    std::ofstream out(v[2], std::ios::binary); std::mutex m; std::atomic<int> next{0}; std::atomic<long long> kept{0}; std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t) pool.emplace_back([&] {
        Searcher s(4); s.verbose = false; std::vector<Record> mine;
        while (true) {
            const int k = next++; if (k >= count) break;
            Position p; if (!p.set_fen(fen_of(pick[std::size_t(k)]))) continue;
            s.new_game(); mine.clear();
            for (Move mv : legal_moves(p)) {
                Position q = p; q.make(mv); if (q.in_check() || !has_legal_move(q) || q.dead_material()) continue;
                Limits l; l.soft_nodes = nodes; s.stop = false; const SearchResult r = s.run(q, {}, l, now_us());
                if (r.best.is_noisy() || std::abs(r.score) > 3000) continue;
                mine.push_back(pack(q, r.score, k));
            }
            const std::lock_guard<std::mutex> lock(m); out.write(reinterpret_cast<const char*>(mine.data()), std::streamsize(mine.size() * 32)); kept += (long long)mine.size();
        }
    });
    for (auto& t : pool) t.join();
    std::printf("%d parents, %lld replies\n", count, kept.load());
}
