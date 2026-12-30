// Tidewater - internal self tests (run with: tidewater test)
#include "position.h"
#include "movegen.h"
#include "nnue.h"
#include <cstring>
#include <cstdio>
#include <chrono>
#include <vector>

namespace {

int failures = 0;

void expect(bool ok, const char* what) {
    if (!ok) {
        failures++;
        std::printf("FAIL: %s\n", what);
    }
}

struct PerftCase {
    const char* fen;
    std::vector<uint64_t> counts;
};

void test_magics() {
    uint64_t x = 12345;
    auto rnd = [&]() { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return x; };
    bool ok = true;
    for (int i = 0; i < 200000 && ok; i++) {
        int s = int(rnd() & 63);
        Bitboard occ = rnd() & rnd();
        if (rook_attacks(s, occ) != slow_rook_attacks(s, occ)) ok = false;
        if (bishop_attacks(s, occ) != slow_bishop_attacks(s, occ)) ok = false;
    }
    expect(ok, "magic attacks match ray walker");
}

void test_perft(bool deep) {
    std::vector<PerftCase> cases = {
        {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", {20, 400, 8902, 197281, 4865609}},
        {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", {48, 2039, 97862, 4085603}},
        {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", {14, 191, 2812, 43238, 674624}},
        {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", {6, 264, 9467, 422333}},
        {"r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1", {6, 264, 9467, 422333}},
        {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", {44, 1486, 62379, 2103487}},
        {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", {46, 2079, 89890, 3894594}},
    };
    auto t0 = std::chrono::steady_clock::now();
    uint64_t total = 0;
    for (auto& c : cases) {
        Position pos;
        expect(pos.set_fen(c.fen), "perft fen parses");
        size_t maxd = deep ? c.counts.size() : std::min<size_t>(3, c.counts.size());
        for (size_t d = 1; d <= maxd; d++) {
            uint64_t n = perft(pos, int(d));
            total += n;
            if (n != c.counts[d - 1]) {
                std::printf("FAIL perft %s depth %zu: got %llu expected %llu\n", c.fen, d,
                            (unsigned long long)n, (unsigned long long)c.counts[d - 1]);
                failures++;
            }
        }
    }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("perft suite: %llu nodes in %.2fs (%.1f Mnps)\n", (unsigned long long)total, secs,
                total / secs / 1e6);
}

void test_random_games() {
    uint64_t x = 0xC0FFEE;
    auto rnd = [&]() { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return x; };
    bool ok = true;
    for (int g = 0; g < 400 && ok; g++) {
        Position pos;
        std::string startFen = pos.fen();
        Key startKey = pos.key();
        std::vector<Move> played;
        for (int ply = 0; ply < 300; ply++) {
            MoveList list;
            generate_legal(pos, list);
            if (!list.size) break;
            // cross-check: pseudo-legal test accepts every generated legal move
            for (int i = 0; i < list.size; i++)
                if (!pos.is_pseudo_legal(list.moves[i].move)) { ok = false; std::printf("pseudo-legal reject %s in %s\n", move_to_uci(list.moves[i].move).c_str(), pos.fen().c_str()); }
            // cross-check gives_check against make
            for (int i = 0; i < list.size; i++) {
                Move m = list.moves[i].move;
                bool gc = pos.gives_check(m);
                pos.make_move(m);
                bool ic = pos.in_check();
                pos.unmake_move(m);
                if (gc != ic) { ok = false; std::printf("gives_check mismatch %s in %s\n", move_to_uci(m).c_str(), pos.fen().c_str()); }
            }
            Move m = list.moves[rnd() % list.size].move;
            pos.make_move(m);
            played.push_back(m);
            if (!pos.verify()) { ok = false; std::printf("verify failed after %s: %s\n", move_to_uci(m).c_str(), pos.fen().c_str()); break; }
            // FEN round trip must give the same key
            Position p2;
            if (!p2.set_fen(pos.fen()) || p2.key() != pos.key()) { ok = false; std::printf("fen roundtrip key mismatch %s\n", pos.fen().c_str()); break; }
            if (pos.rule50() >= 100 || pos.insufficient_material()) break;
        }
        for (int i = int(played.size()) - 1; i >= 0; i--) {
            pos.unmake_move(played[i]);
            if (!pos.verify()) { ok = false; std::printf("verify failed on undo\n"); break; }
        }
        if (pos.fen() != startFen || pos.key() != startKey) { ok = false; std::printf("undo did not restore start\n"); }
    }
    expect(ok, "random games: incremental state == recomputed, undo restores start");
}

void test_rules() {
    Position pos;
    // Repetition: g1f3 g8f6 f3g1 f6g8 twice from startpos
    const char* seq[] = {"g1f3", "g8f6", "f3g1", "f6g8"};
    for (int c = 0; c < 2; c++) {
        for (int i = 0; i < 4; i++) {
            Move m = pos.parse_uci(seq[i]);
            expect(m != MOVE_NONE, "repetition move legal");
            pos.make_move(m);
        }
        if (c == 0) expect(!pos.is_repetition(0), "second occurrence of startpos is not a threefold");
    }
    expect(pos.is_repetition(0), "third occurrence of startpos detected after second cycle");
    {
        Position p2;
        p2.set_fen(pos.fen());
        expect(!p2.is_repetition(0), "FEN reload has no history");
        expect(p2.key() == pos.key(), "FEN reload has the same key");
    }
    // En passant identity
    {
        Position a, b;
        a.set_fen("7k/8/8/r4pPK/8/8/8/8 w - f6 0 2");
        b.set_fen("7k/8/8/r4pPK/8/8/8/8 w - - 0 2");
        expect(a.key() == b.key(), "illegal ep target does not change identity");
        expect(a.parse_uci("g5f6") == MOVE_NONE, "g5f6 illegal (horizontal pin)");
    }
    {
        Position a, b;
        a.set_fen("4r2k/8/8/4PpP1/4K3/8/8/8 w - f6 0 2");
        b.set_fen("4r2k/8/8/4PpP1/4K3/8/8/8 w - - 0 2");
        expect(a.key() != b.key(), "legal ep target changes identity");
        expect(a.parse_uci("g5f6") != MOVE_NONE, "g5f6 legal in check");
        expect(a.parse_uci("e5f6") == MOVE_NONE, "e5f6 illegal (pinned on e-file)");
    }
    {
        Position a;
        a.set_fen("7k/8/8/8/8/8/7n/R3K2R w KQ - 0 1");
        expect(a.parse_uci("e1c1") != MOVE_NONE, "e1c1 legal");
        expect(a.parse_uci("e1g1") == MOVE_NONE, "e1g1 illegal: pinned knight attacks f1");
    }
    {
        Position a;
        a.set_fen("7k/8/5KQ1/8/8/8/8/8 b - - 99 70");
        MoveList l;
        generate_legal(a, l);
        expect(l.size == 0 && !a.in_check(), "stalemate position has no moves and no check");
        a.set_fen("7k/6Q1/5K2/8/8/8/8/8 b - - 100 70");
        generate_legal(a, l);
        expect(l.size == 0 && a.in_check(), "checkmate with rule50 = 100");
    }
    {
        // SEE sanity
        Position a;
        a.set_fen("1k1r4/1pp4p/p7/4p3/8/P5P1/1PP4P/2K1R3 w - - 0 1");
        expect(a.see_ge(a.parse_uci("e1e5"), 0), "SEE RxP undefended pawn >= 0");
        a.set_fen("1k1r3q/1ppn3p/p4b2/4p3/8/P2N2P1/1PP1R1BP/2K1Q3 w - - 0 1");
        expect(!a.see_ge(a.parse_uci("d3e5"), 0), "SEE NxP defended loses");
        a.set_fen("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1");
        expect(a.see_ge(a.parse_uci("e5d6"), 100), "SEE ep wins a pawn");
        a.set_fen("4k3/1P6/8/8/8/8/8/4K3 w - - 0 1");
        expect(a.see_ge(a.parse_uci("b7b8q"), 800), "SEE promotion gains");
        a.set_fen("1r2k3/P7/8/8/8/8/8/4K3 w - - 0 1");
        expect(!a.see_ge(a.parse_uci("a7a8q"), 1), "SEE promotion into capture");
        a.set_fen("3qk3/8/8/3r4/8/8/3R4/3QK3 w - - 0 1");  // x-ray: RxR, QxR, QxQ
        expect(a.see_ge(a.parse_uci("d2d5"), 0), "SEE x-ray rook exchange");
    }
}

void test_nnue() {
    if (!NNUE::available()) {
        std::printf("nnue: no network loaded, incremental test skipped\n");
        return;
    }
    uint64_t x = 0xBADC0DE;
    auto rnd = [&]() { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return x; };
    bool ok = true;
    static NNUE::Accumulator stack[600];
    for (int g = 0; g < 200 && ok; g++) {
        Position pos;
        NNUE::refresh(stack[0], pos);
        for (int ply = 0; ply < 300; ply++) {
            MoveList list;
            generate_legal(pos, list);
            if (!list.size) break;
            Move m = list.moves[rnd() % list.size].move;
            NNUE::DirtyPiece dp;
            NNUE::dirty_for_move(pos, m, dp);
            pos.make_move(m);
            NNUE::update(stack[ply], stack[ply + 1], dp, pos);
            NNUE::Accumulator full;
            NNUE::refresh(full, pos);
            if (std::memcmp(full.v, stack[ply + 1].v, sizeof(full.v)) != 0) {
                ok = false;
                std::printf("nnue incremental mismatch after %s: %s\n", move_to_uci(m).c_str(), pos.fen().c_str());
                break;
            }
            if (NNUE::output(stack[ply + 1], pos.stm, popcount(pos.pieces())) != NNUE::evaluate(pos)) { ok = false; break; }
            if (pos.rule50() >= 100) break;
        }
    }
    expect(ok, "nnue incremental accumulators == full refresh");
    // lazy scheme as used by the search: flags per perspective, eager rebuild on bucket change,
    // evaluation only at some plies, with random unmakes
    for (int g = 0; g < 200 && ok; g++) {
        Position pos;
        NNUE::DirtyPiece dps[600];
        Move played[600];
        NNUE::refresh(stack[0], pos);
        int ply = 0;
        for (int step = 0; step < 400 && ply < 500; step++) {
            if (ply > 0 && rnd() % 4 == 0) {  // unmake
                pos.unmake_move(played[ply]);
                ply--;
                continue;
            }
            MoveList list;
            generate_legal(pos, list);
            if (!list.size || pos.rule50() >= 100) break;
            Move m = list.moves[rnd() % list.size].move;
            NNUE::DirtyPiece& dp = dps[ply + 1];
            NNUE::dirty_for_move(pos, m, dp);
            stack[ply + 1].computed[WHITE] = stack[ply + 1].computed[BLACK] = false;
            pos.make_move(m);
            played[++ply] = m;
            for (Color c : {WHITE, BLACK})
                if (dp.refresh[c]) NNUE::refresh_persp(stack[ply], pos, c);
            if (rnd() % 3 == 0) {
                for (Color c : {WHITE, BLACK}) {
                    int q = ply;
                    while (q > 0 && !stack[q].computed[c]) q--;
                    for (int i = q + 1; i <= ply; i++) NNUE::update_persp(stack[i - 1], stack[i], dps[i], c, pos);
                }
                NNUE::Accumulator full;
                NNUE::refresh(full, pos);
                if (std::memcmp(full.v, stack[ply].v, sizeof(full.v)) != 0) {
                    ok = false;
                    std::printf("nnue lazy mismatch at %s\n", pos.fen().c_str());
                    break;
                }
            }
        }
    }
    expect(ok, "nnue lazy per-perspective accumulator scheme == full refresh");
    // colour symmetry: mirrored position with colours swapped evaluates identically
    const char* fens[] = {"r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3",
                          "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"};
    const char* mirrored[] = {"rnbqkb1r/pppp1ppp/5n2/4p3/4P3/2N5/PPPP1PPP/R1BQKBNR b KQkq - 2 3",
                              "r3k2r/pppbbppp/2n2q1P/1P2p3/3pn3/BN2PNP1/P1PPQPB1/R3K2R b KQkq - 0 1"};
    for (int i = 0; i < 2; i++) {
        Position a, b;
        a.set_fen(fens[i]);
        b.set_fen(mirrored[i]);
        if (NNUE::evaluate(a) != NNUE::evaluate(b)) {
            std::printf("nnue symmetry: %d vs %d\n", NNUE::evaluate(a), NNUE::evaluate(b));
            expect(false, "nnue colour symmetry");
        }
    }
}

}  // namespace

int run_tests(bool deep) {
    failures = 0;
    test_magics();
    test_rules();
    test_perft(deep);
    test_random_games();
    test_nnue();
    std::printf("%s (%d failures)\n", failures ? "TESTS FAILED" : "ALL TESTS PASSED", failures);
    return failures ? 1 : 0;
}
