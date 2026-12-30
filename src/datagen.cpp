// Tidewater - self-play data generation for evaluation training.
// Usage: tidewater datagen <out.bin> <seed> <games> <nodes> [hashMB]
// Each game: 8-10 uniformly random opening plies (rejected if |score| > 300 after a
// short search), then self-play at a fixed node budget. Quiet positions (side to move
// not in check, best move not a capture/promotion, non-mate score) are stored with the
// search score and the final game result.
#include "position.h"
#include "movegen.h"
#include "search.h"
#include "tt.h"
#include "eval.h"
#include "packed.h"
#include "nnue.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ULL + 0x1234567ULL) {}
    uint64_t next() {
        s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
        return s * 2685821657736338717ULL;
    }
};

PackedPos pack(const Position& pos, int whiteScore) {
    PackedPos p{};
    Bitboard occ = pos.pieces();
    p.occ = occ;
    int i = 0;
    while (occ) {
        int s = pop_lsb(occ);
        int code = pos.piece_on(s);
        if (i & 1) p.pcs[i >> 1] |= uint8_t(code << 4);
        else p.pcs[i >> 1] = uint8_t(code);
        i++;
    }
    p.score = int16_t(whiteScore);
    p.stm = uint8_t(pos.stm);
    p.ply = uint16_t(pos.gamePly);
    return p;
}

}  // namespace

int datagen_main(int argc, char** argv) {
    if (argc < 6) {
        std::printf("usage: tidewater datagen <out.bin> <seed> <games> <nodes> [hashMB] [net.nnue]\n");
        return 1;
    }
    std::string out = argv[2];
    uint64_t seed = std::strtoull(argv[3], nullptr, 10);
    int games = std::atoi(argv[4]);
    uint64_t nodes = std::strtoull(argv[5], nullptr, 10);
    int hash = argc > 6 ? std::atoi(argv[6]) : 16;
    if (argc > 7) {
        if (!NNUE::load_file(argv[7])) {
            std::printf("cannot load net %s\n", argv[7]);
            return 1;
        }
        UseNNUE = true;
    }
    std::printf("datagen: nodes %llu, eval %s\n", (unsigned long long)nodes, UseNNUE ? NNUE::description().c_str() : "hce");
    TT.resize(hash);
    SearchOpts.silent = true;
    Rng rng(seed);
    FILE* f = std::fopen(out.c_str(), "ab");
    if (!f) {
        std::printf("cannot open %s\n", out.c_str());
        return 1;
    }
    auto t0 = std::chrono::steady_clock::now();
    uint64_t totalPos = 0;
    int results[3] = {0, 0, 0};
    for (int g = 0; g < games; g++) {
        Position pos;
        pos.set_startpos();
        int nrand = 8 + int(rng.next() % 3);
        bool ok = true;
        for (int i = 0; i < nrand; i++) {
            MoveList l;
            generate_legal(pos, l);
            if (l.size == 0) { ok = false; break; }
            pos.make_move(l.moves[rng.next() % l.size].move);
        }
        if (!ok) continue;
        {
            MoveList l;
            generate_legal(pos, l);
            if (l.size == 0) continue;
        }
        TT.clear();
        search_clear();
        StopRequested = false;
        SearchLimits probe;
        probe.nodes = nodes * 2;
        SearchResult pr = think(pos, probe);
        if (std::abs(pr.score) > 300) continue;

        std::vector<PackedPos> recs;
        int result = -1;
        int winPlies = 0, drawPlies = 0;
        for (int ply = 0; ply < 500; ply++) {
            MoveList legal;
            generate_legal(pos, legal);
            if (legal.size == 0) {
                result = pos.in_check() ? (pos.stm == WHITE ? 0 : 2) : 1;
                break;
            }
            if (pos.insufficient_material() || pos.rule50() >= 100 || pos.is_repetition(0)) {
                result = 1;
                break;
            }
            SearchLimits lim;
            lim.nodes = nodes;
            SearchResult r = think(pos, lim);
            if (r.best == MOVE_NONE) { result = 1; break; }
            int ws = pos.stm == WHITE ? r.score : -r.score;
            if (std::abs(r.score) >= 2000) winPlies++;
            else winPlies = 0;
            if (winPlies >= 6) {
                result = ws > 0 ? 2 : 0;
                break;
            }
            if (pos.gamePly > 90 && std::abs(r.score) <= 8) drawPlies++;
            else drawPlies = 0;
            if (drawPlies >= 12) {
                result = 1;
                break;
            }
            if (!pos.in_check() && !is_noisy(r.best) && !is_promo(r.best) && std::abs(r.score) < 3000)
                recs.push_back(pack(pos, ws));
            pos.make_move(r.best);
            pos.compact_history();
        }
        if (result < 0) result = 1;
        results[result]++;
        for (auto& rec : recs) rec.result = uint8_t(result);
        if (!recs.empty()) std::fwrite(recs.data(), sizeof(PackedPos), recs.size(), f);
        std::fflush(f);
        totalPos += recs.size();
        if ((g + 1) % 50 == 0) {
            double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::printf("games %d positions %llu (%.0f pos/s) W/D/L %d/%d/%d\n", g + 1, (unsigned long long)totalPos,
                        totalPos / secs, results[2], results[1], results[0]);
            std::fflush(stdout);
        }
    }
    std::fclose(f);
    return 0;
}

// Opening generator for internal matches: tidewater genopenings <count> <seed> <plies> <maxcp>
// Plays <plies> uniformly random legal moves, keeps positions whose depth-10 score is within maxcp.
int genopenings_main(int argc, char** argv) {
    if (argc < 6) {
        std::printf("usage: tidewater genopenings <count> <seed> <plies> <maxcp>\n");
        return 1;
    }
    int count = std::atoi(argv[2]);
    uint64_t seed = std::strtoull(argv[3], nullptr, 10);
    int plies = std::atoi(argv[4]);
    int maxcp = std::atoi(argv[5]);
    SearchOpts.silent = true;
    Rng rng(seed);
    int made = 0;
    while (made < count) {
        Position pos;
        bool ok = true;
        for (int i = 0; i < plies; i++) {
            MoveList l;
            generate_legal(pos, l);
            if (l.size == 0) { ok = false; break; }
            pos.make_move(l.moves[rng.next() % l.size].move);
        }
        if (!ok) continue;
        MoveList l;
        generate_legal(pos, l);
        if (l.size == 0) continue;
        TT.clear();
        search_clear();
        SearchLimits lim;
        lim.depth = 10;
        SearchResult r = think(pos, lim);
        if (std::abs(r.score) > maxcp) continue;
        std::printf("%s\n", pos.fen().c_str());
        std::fflush(stdout);
        made++;
    }
    return 0;
}

// Cross-check: tidewater evalbin <net.nnue> <data.bin> <count>  -> raw NNUE eval (side to move) per record
#include "nnue.h"
int evalbin_main(int argc, char** argv) {
    if (argc < 5) { std::printf("usage: tidewater evalbin <net> <data.bin> <count>\n"); return 1; }
    if (!NNUE::load_file(argv[2])) { std::printf("cannot load net %s\n", argv[2]); return 1; }
    FILE* f = std::fopen(argv[3], "rb");
    if (!f) return 1;
    int count = std::atoi(argv[4]);
    PackedPos p;
    for (int i = 0; i < count && std::fread(&p, sizeof(p), 1, f) == 1; i++) {
        char board[64];
        for (int s = 0; s < 64; s++) board[s] = 0;
        uint64_t occ = p.occ;
        int n = 0;
        while (occ) {
            int s = pop_lsb(occ);
            int code = (p.pcs[n >> 1] >> ((n & 1) * 4)) & 15;
            board[s] = "PNBRQKpnbrqk"[code];
            n++;
        }
        std::string fen;
        for (int r = 7; r >= 0; r--) {
            int e = 0;
            for (int fl = 0; fl < 8; fl++) {
                char c = board[r * 8 + fl];
                if (!c) { e++; continue; }
                if (e) { fen += char('0' + e); e = 0; }
                fen += c;
            }
            if (e) fen += char('0' + e);
            if (r) fen += '/';
        }
        fen += p.stm ? " b - - 0 1" : " w - - 0 1";
        Position pos;
        if (!pos.set_fen(fen)) { std::printf("bad record %d\n", i); continue; }
        std::printf("%d\n", NNUE::evaluate(pos));
    }
    std::fclose(f);
    return 0;
}
