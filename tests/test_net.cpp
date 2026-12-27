// Compares quantised inference with the trainer's floating-point outputs and
// incremental accumulators with full refreshes.
//   test_net SAMPLE.bin SAMPLE.f32
#include "../src/search.h"

#include <fstream>

using namespace LARK_NS;

struct Record {
    u64 occ;
    u8 pieces[16];
    i16 score;
    u8 result, rule50;
    u16 ply;
    u8 stm, spare;
};

int main(int argc, char** argv) {
    static Searcher s(1);
    static nnue::Evaluator fresh, inc;
    int failures = 0;
    if (argc > 2) {
        std::ifstream a(argv[1], std::ios::binary), b(argv[2], std::ios::binary);
        Record r;
        float want;
        double total = 0, worst = 0, sum_label = 0, sum_out = 0;
        int n = 0;
        while (a.read(reinterpret_cast<char*>(&r), sizeof(r)) && b.read(reinterpret_cast<char*>(&want), 4)) {
            Position p;
            std::fill(std::begin(p.board), std::end(p.board), u8(NO_PIECE));
            int i = 0;
            for (u64 o = r.occ; o; ++i) p.put(r.pieces[i / 2] >> (4 * (i & 1)) & 15, pop_lsb(o));
            p.refresh_king_info();
            fresh.reset(p);
            const int got = fresh.evaluate(&p, 0);
            const double err = std::abs(got - want);
            total += err;
            worst = std::max(worst, err / (20 + std::abs(want)));
            sum_label += std::abs(r.score);
            sum_out += std::abs(got);
            if (n < 5) std::printf("  float %.1f quantised %d label %d\n", want, got, r.score);
            ++n;
        }
        std::printf("%d positions: mean error %.2f cp, worst relative error %.3f, mean |label| %.0f, mean |output| %.0f\n", n, total / n, worst,
                    sum_label / n, sum_out / n);
        if (total / n > 4) ++failures;
    }
    // Random games: lazy incremental updates against a rebuild at every ply.
    Rng rng(42);
    static Position line[MAX_PLY + 4];
    int compared = 0;
    for (int g = 0; g < 400; ++g) {
        line[0].set_fen(g % 2 ? START_FEN : "r3k2r/pPppqpb1/bn3np1/3PN3/1p2P3/2N2Q2/PPPBBPpP/R3K2R w KQkq - 0 1");
        inc.reset(line[0]);
        for (int ply = 0; ply < 150; ++ply) {
            const MoveList l = legal_moves(line[ply]);
            if (!l.size) break;
            line[ply + 1] = line[ply];
            line[ply + 1].make(l[int(rng.below(u32(l.size)))], inc.push(ply + 1));
            if (rng.below(3)) continue;  // leave gaps so several plies update at once
            fresh.clear_cache();
            fresh.reset(line[ply + 1]);
            const int a = inc.evaluate(line, ply + 1), b = fresh.evaluate(&line[ply + 1], 0);
            ++compared;
            if (a != b) {
                std::printf("MISMATCH incremental %d fresh %d at %s\n", a, b, line[ply + 1].fen().c_str());
                return 1;
            }
        }
    }
    // Mirrored positions with colours exchanged must evaluate identically.
    for (const char* fen : {"r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3", "8/5pk1/4p1p1/3pP2p/3P1P1P/r5P1/4RK2/8 b - - 4 41"}) {
        Position p, q;
        p.set_fen(fen);
        q = Position{};
        std::fill(std::begin(q.board), std::end(q.board), u8(NO_PIECE));
        for (int sq = 0; sq < 64; ++sq)
            if (p.board[sq] != NO_PIECE) q.put(p.board[sq] ^ 1, sq ^ 56);
        q.stm = p.stm ^ 1;
        q.refresh_king_info();
        fresh.reset(p);
        const int a = fresh.evaluate(&p, 0);
        fresh.reset(q);
        const int b = fresh.evaluate(&q, 0);
        if (a != b || classical_eval(p) != classical_eval(q)) {
            std::printf("ASYMMETRY %d %d %s\n", a, b, fen);
            ++failures;
        }
    }
    std::printf("%d incremental comparisons identical, %d failures\n", compared, failures);
    return failures != 0;
}
