// Self-contained regression tests. Exit code 0 means every check passed.
//   tests [quick]
#include "../src/uci.h"

using namespace LARK_NS;

static int failures = 0;
static int checks = 0;

#define CHECK(cond, ...)                                      \
    do {                                                      \
        ++checks;                                             \
        if (!(cond)) {                                        \
            if (++failures < 40) {                            \
                std::printf("FAIL line %d: %s  ", __LINE__, #cond); \
                std::printf(__VA_ARGS__);                     \
                std::printf("\n");                            \
            }                                                 \
        }                                                     \
    } while (0)

static Position at(const std::string& fen) {
    Position p;
    CHECK(p.set_fen(fen), "%s", fen.c_str());
    return p;
}

// Rank-flipped position with colours exchanged.
static Position mirrored(const Position& p) {
    std::string fen = p.fen(), board, out;
    std::istringstream in(fen);
    std::string stm, castle, ep, rest;
    in >> board >> stm >> castle >> ep;
    std::getline(in, rest);
    std::vector<std::string> rows(1);
    for (char c : board) {
        if (c == '/') rows.emplace_back();
        else rows.back() += std::isalpha(u8(c)) ? char(c ^ 32) : c;
    }
    for (std::size_t i = rows.size(); i--;) out += rows[i] + (i ? "/" : "");
    if (castle != "-")
        for (char& c : castle) c ^= 32;
    if (ep != "-") ep[1] = char('1' + '8' - ep[1]);
    return at(out + (stm == "w" ? " b " : " w ") + castle + " " + ep + rest);
}

[[maybe_unused]] static void test_attacks() {
    Rng r(1);
    for (int i = 0; i < 200000; ++i) {
        const int s = int(r.below(64));
        const u64 occ = r.next() & (i & 1 ? r.next() : ~0ULL);
        CHECK(rook_attacks(s, occ) == ray_attacks(s, occ, false), "rook %d", s);
        CHECK(bishop_attacks(s, occ) == ray_attacks(s, occ, true), "bishop %d", s);
    }
}

[[maybe_unused]] static void test_perft(bool quick) {
    struct Case {
        const char* fen;
        std::vector<u64> totals;
    };
    const std::vector<Case> cases = {
        {START_FEN, {20, 400, 8902, 197281, 4865609}},
        {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", {48, 2039, 97862, 4085603}},
        {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", {14, 191, 2812, 43238, 674624}},
        {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", {6, 264, 9467, 422333}},
        {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", {44, 1486, 62379, 2103487}},
    };
    for (const Case& c : cases) {
        const Position p = at(c.fen), m = mirrored(p);
        for (std::size_t d = 0; d < c.totals.size() - quick; ++d) {
            const u64 n = perft(p, int(d) + 1);
            CHECK(n == c.totals[d], "perft %zu of %s gives %llu", d + 1, c.fen, (unsigned long long)n);
            CHECK(perft(m, int(d) + 1) == n, "mirrored perft %zu of %s", d + 1, c.fen);
        }
        CHECK(perft(p, 0) == 1, "depth zero");
    }
}

static bool same(const Position& a, const Position& b) {
    // The threat map is filled on first use, so make sure both sides have it.
    return a.threats() == b.threats() && std::memcmp(static_cast<const void*>(&a), &b, sizeof(Position)) == 0;
}

[[maybe_unused]] static void test_random_games(int games) {
    Rng r(7);
    std::vector<bool> listed(65536);
    for (int g = 0; g < games; ++g) {
        std::vector<Position> line{at(START_FEN)};
        while (line.size() < 220) {
            const Position before = line.back();
            const MoveList l = legal_moves(before);
            if (!l.size || before.rule50 >= 100) break;
            CHECK(before.consistent(), "%s", before.fen().c_str());
            CHECK(before.checkers == (before.attackers_to(before.king(before.stm), before.occ()) & before.by_color[before.stm ^ 1]), "%s",
                  before.fen().c_str());
            CHECK(at(before.fen()).key == before.key, "FEN round trip %s", before.fen().c_str());

            MoveList noisy, quiet;
            generate<GEN_NOISY>(before, noisy);
            generate<GEN_QUIET>(before, quiet);
            CHECK(noisy.size + quiet.size == l.size, "staged generation %s", before.fen().c_str());
            const Position::CheckInfo info = before.check_info();
            for (Move m : l) {
                CHECK(m.is_noisy() ? noisy.contains(m) : quiet.contains(m), "%s", m.uci().c_str());
                Position child = before;
                child.make(m);
                CHECK(!(child.attackers_to(child.king(before.stm), child.occ()) & child.by_color[child.stm]), "king left en prise by %s in %s",
                      m.uci().c_str(), before.fen().c_str());
                if (m.flag() != EN_PASSANT)
                    CHECK(before.gives_check(info, m) == child.in_check(), "check detection %s in %s", m.uci().c_str(), before.fen().c_str());
                if (!m.is_castle() && !m.is_promo() && m.flag() != DOUBLE_PUSH && m.flag() != EN_PASSANT && child.castling == before.castling)
                    CHECK(before.key_after(m) == child.key, "prefetch key %s", m.uci().c_str());
            }
            if (line.size() % 8 == 1) {
                std::fill(listed.begin(), listed.end(), false);
                for (Move m : l) listed[m.raw] = true;
                for (int raw = 1; raw < 65536; ++raw)
                    CHECK(before.is_legal(Move(u16(raw))) == listed[std::size_t(raw)], "%s flag %d in %s", Move(u16(raw)).uci().c_str(), raw >> 12,
                          before.fen().c_str());
            }
            CHECK(same(before, line.back()), "parent changed");
            Position next = before;
            next.make(l[int(r.below(u32(l.size)))]);
            line.push_back(next);
        }
        // Undoing is dropping copies; replaying from the start must agree.
        while (line.size() > 1) line.pop_back();
        CHECK(same(line.front(), at(START_FEN)), "start state changed");
    }
}

[[maybe_unused]] static void test_rules() {
    // Stalemating promotions and the unique mate.
    const Position promo = at("8/1PQ5/k7/8/K7/8/8/8 w - - 0 1");
    for (Move m : legal_moves(promo))
        if (m.is_promo()) {
            Position q = promo;
            q.make(m);
            CHECK(!has_legal_move(q), "%s", m.uci().c_str());
            CHECK(q.in_check() == (m.promo() == KNIGHT), "%s", m.uci().c_str());
        }
    // En passant identity.
    const Position pinned = at("7k/8/8/r4pPK/8/8/8/8 w - f6 0 2"), without = at("7k/8/8/r4pPK/8/8/8/8 w - - 0 2");
    CHECK(!parse_uci(pinned, "g5f6"), "pinned en passant");
    CHECK(pinned.key == without.key && pinned.ep == NO_SQ, "identity ignores an illegal capture");
    const Position check = at("4r2k/8/8/4PpP1/4K3/8/8/8 w - f6 0 2"), check_without = at("4r2k/8/8/4PpP1/4K3/8/8/8 w - - 0 2");
    CHECK(bool(parse_uci(check, "g5f6")) && !parse_uci(check, "e5f6"), "en passant evasion");
    CHECK(check.key != check_without.key, "identity includes a legal capture");
    // The same identities must arise by playing the double push.
    Position push = at("7k/5p2/8/r5PK/8/8/8/8 b - - 0 1");
    push.make(parse_uci(push, "f7f5"));
    CHECK(push.key == pinned.key, "played double push, pinned capture");
    Position push2 = at("4r2k/5p2/8/4P1P1/4K3/8/8/8 b - - 0 1");
    push2.make(parse_uci(push2, "f7f5"));
    CHECK(push2.key == check.key && push2.ep == check.ep, "played double push, legal capture");
    // Castling past an attacked square by a pinned piece.
    const Position castle = at("7k/8/8/8/8/8/7n/R3K2R w KQ - 0 1");
    CHECK(bool(parse_uci(castle, "e1c1")) && !parse_uci(castle, "e1g1"), "castling through attack");
    // Rook captures remove castling rights.
    Position rights = at("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    rights.make(parse_uci(rights, "a1a8"));
    CHECK(rights.castling == (WK | BK), "rights %d", rights.castling);
    // Dead material.
    CHECK(at("8/8/4k3/8/8/3KN3/8/8 w - - 0 1").dead_material(), "lone knight");
    CHECK(at("8/8/4k3/2b5/8/3KB3/8/8 w - - 0 1").dead_material(), "same-coloured bishops");
    CHECK(!at("8/8/4k3/3b4/8/3KB3/8/8 w - - 0 1").dead_material(), "opposite bishops");
    CHECK(!at("8/8/4k3/8/8/3KN2n/8/8 w - - 0 1").dead_material(), "two knights can still mate");
    CHECK(!at("8/8/4k3/8/4P3/3K4/8/8 w - - 0 1").dead_material(), "pawn");
    // Malformed positions are refused.
    Position bad;
    for (const char* f : {"", "8/8/8/8/8/8/8/8 w - - 0 1", "k7/8/8/8/8/8/8/K6R3 w - - 0 1", "k7/8/8/8/8/8/8/KR w - - 0 1",
                          "kR6/8/8/8/8/8/8/K7 w - - 0 1", "k7/8/8/8/8/8/8/KP6 w - - 0 1"})
        CHECK(!bad.set_fen(f), "accepted %s", f);
}

[[maybe_unused]] static void test_repetition() {
    Position p = at(START_FEN);
    std::vector<u64> keys{p.key};
    const u64 start = p.key;
    const char* cycle[4] = {"g1f3", "g8f6", "f3g1", "f6g8"};
    const auto third = [&] { return repeats(&keys.back(), std::min<int>({p.rule50, p.null_plies, int(keys.size()) - 1}), 0); };
    for (int i = 0; i < 8; ++i) {
        p.make(parse_uci(p, cycle[i % 4]));
        keys.push_back(p.key);
        CHECK(third() == (i == 7), "after ply %d", i + 1);
    }
    CHECK(p.key == start && std::count(keys.begin(), keys.end(), start) == 3, "third occurrence");
    // Reloading the FEN alone carries no history.
    const Position fresh = at(p.fen());
    CHECK(fresh.key == start && fresh.null_plies == 0, "no invented history");
    CHECK(!repeats(&fresh.key, std::min<int>(fresh.rule50, fresh.null_plies), 0), "FEN cannot repeat");
    // One earlier occurrence counts inside the search but not from the game.
    const u64 k[9] = {1, 2, 3, 4, 1, 5, 6, 7, 1};
    CHECK(repeats(&k[4], 4, 5) && !repeats(&k[4], 4, 4) && repeats(&k[8], 8, 0), "cycle rules");
    // A null move blocks the scan.
    Position n = p;
    n.make_null();
    CHECK(n.null_plies == 0 && n.key != p.key, "null move");
    n.make_null();
    CHECK(n.key == p.key, "null move hash");
}

[[maybe_unused]] static void test_see() {
    struct Case {
        const char *fen, *move;
        int value;
    };
    // Written in terms of the piece values, which are tuned.
    const int P = SEE_VALUE[PAWN], N = SEE_VALUE[KNIGHT], R = SEE_VALUE[ROOK], Q = SEE_VALUE[QUEEN];
    const Case cases[] = {
        {"1k1r4/1pp4p/p7/4p3/8/P5P1/1PP4P/2K1R3 w - - 0 1", "e1e5", P},
        {"1k1r3q/1ppn3p/p4b2/4p3/8/P2N2P1/1PP1R1BP/2K1Q3 w - - 0 1", "d3e5", P - N},
        {"4k3/8/8/3p4/8/8/3R4/3RK3 w - - 0 1", "d2d5", P},                        // nothing defends
        {"3rk3/3r4/8/3p4/8/8/3R4/3RK3 w - - 0 1", "d2d5", P - R},                 // x-rays on both sides
        {"3rk3/8/8/3p4/8/8/3R4/3RK3 w - - 0 1", "d2d5", P},                       // our x-ray wins the exchange
        {"4k3/8/8/2pP4/8/8/8/4K3 w - c6 0 2", "d5c6", P},                         // en passant
        {"4k3/1p6/8/2pP4/8/8/8/4K3 w - c6 0 2", "d5c6", 0},                       // en passant, recaptured
        {"4k3/P7/8/8/8/8/8/4K3 w - - 0 1", "a7a8q", Q - P},                      // safe promotion
        {"1r2k3/P7/8/8/8/8/8/4K3 w - - 0 1", "a7a8q", -P},                        // promoted piece is taken
        {"1r2k3/P7/8/8/8/8/8/4K3 w - - 0 1", "a7b8q", R + Q - P},                 // capture with promotion
        {"4k3/8/3p4/4p3/5P2/8/8/4K3 w - - 0 1", "f4e5", 0},
    };
    for (const Case& c : cases) {
        const Position p = at(c.fen);
        const Move m = parse_uci(p, c.move);
        CHECK(bool(m), "%s in %s", c.move, c.fen);
        CHECK(p.see_ge(m, c.value), "%s should reach %d in %s", c.move, c.value, c.fen);
        CHECK(!p.see_ge(m, c.value + 1), "%s should not exceed %d in %s", c.move, c.value, c.fen);
        const Position q = mirrored(p);
        std::string u = c.move;
        u[1] = char('1' + '8' - u[1]);
        u[3] = char('1' + '8' - u[3]);
        CHECK(q.see_ge(parse_uci(q, u), c.value) && !q.see_ge(parse_uci(q, u), c.value + 1), "mirrored %s", c.fen);
    }
}

[[maybe_unused]] static void test_table() {
    TranspositionTable tt(1);
    for (int ply : {0, 7, 40})
        for (int s : {0, 250, -900, SCORE_MATE - ply - 5, -SCORE_MATE + ply + 8}) {
            TTData d;
            TTEntry* e = tt.probe(0x123456789ABCDEFULL, d, ply, 0);
            tt.store(e, 0x123456789ABCDEFULL, s, 33, Move(12, 28, DOUBLE_PUSH), 9, BOUND_EXACT, true, ply);
            TTData r;
            tt.probe(0x123456789ABCDEFULL, r, ply, 0);
            CHECK(r.hit && r.score == s && r.eval == 33 && r.depth == 9 && r.bound == BOUND_EXACT && r.pv && r.move == Move(12, 28, DOUBLE_PUSH),
                  "round trip of %d at ply %d gives %d", s, ply, r.score);
            if (s == SCORE_MATE - ply - 5) {
                TTData other;
                tt.probe(0x123456789ABCDEFULL, other, ply + 2, 0);
                CHECK(other.score == s - 2, "mate distance follows the probing ply");
                TTData late;
                tt.probe(0x123456789ABCDEFULL, late, ply, 97);
                CHECK(!is_mate(late.score), "mate beyond the fifty-move limit is not proven");
            }
            tt.clear();
        }
    Position p = at("8/8/4k3/8/8/3K3R/8/8 w - - 10 1"), q = at("8/8/4k3/8/8/3K3R/8/8 w - - 90 1");
    CHECK(p.key == q.key && p.tt_key() != q.tt_key(), "clock-aware table key");
}

[[maybe_unused]] static void test_symmetry() {
    Rng r(3);
    Searcher s(1);
    for (int g = 0; g < 60; ++g) {
        Position p = at(START_FEN);
        for (int i = 0; i < 100; ++i) {
            const MoveList l = legal_moves(p);
            if (!l.size) break;
            p.make(l[int(r.below(u32(l.size)))]);
            const Position m = mirrored(p);
            CHECK(classical_eval(p) == classical_eval(m), "classical %d %d %s", classical_eval(p), classical_eval(m), p.fen().c_str());
            const int a = s.evaluate_position(p), b = s.evaluate_position(m);
            CHECK(a == b, "evaluation %d %d %s", a, b, p.fen().c_str());
        }
    }
}

[[maybe_unused]] static void test_limits() {
    Searcher s(4);
    s.verbose = false;
    const Position p = at("r2q1rk1/pp2bppp/2n1bn2/3p4/3N4/1PN1P3/PB2BPPP/R2Q1RK1 b - - 2 12");
    for (u64 n : {1ULL, 100ULL, 2000ULL, 77777ULL}) {
        Limits l;
        l.nodes = n;
        const SearchResult r = s.run(p, {}, l, now_us());
        CHECK(p.is_legal(r.best) && r.nodes <= n, "asked for %llu nodes, used %llu", (unsigned long long)n, (unsigned long long)r.nodes);
    }
    for (int ms : {1, 20, 100}) {
        Limits l;
        l.move_time_ms = ms;
        const i64 t = now_us();
        const SearchResult r = s.run(p, {}, l, t);
        const double used = double(now_us() - t) / 1000;
        CHECK(p.is_legal(r.best) && used <= ms + 5, "movetime %d took %.1f", ms, used);
    }
    // Low clocks must never be overrun.
    for (int ms : {1, 5, 30, 200}) {
        Limits l;
        l.clock = true;
        l.time_ms = ms;
        const i64 t = now_us();
        s.run(p, {}, l, t);
        CHECK(double(now_us() - t) / 1000 <= std::max(ms, 3), "clock %d", ms);
    }
    s.stop = true;
    Limits l;
    l.infinite = true;
    CHECK(p.is_legal(s.run(p, {}, l, now_us()).best), "immediate stop still returns a legal move");
    s.stop = false;
    // Terminal roots.
    CHECK(!s.run(at("7k/8/5KQ1/8/8/8/8/8 b - - 99 70"), {}, l, now_us()).best, "stalemate has no move");
}

// Rook pawns that a king next to their corner holds, against similar won endings.
[[maybe_unused]] static void test_corner_draws() {
    Searcher s(1);
    const struct { const char* fen; bool draw; } cases[] = {
        {"k7/8/8/8/P7/8/1K1B4/8 w - - 0 1", true},     // the bishop does not control a8
        {"k7/8/8/8/P7/8/1K2B3/8 w - - 0 1", false},    // it does
        {"8/1k6/8/P7/P7/8/1K1B4/8 b - - 0 1", true},
        {"8/8/2k5/P7/8/8/1K1B4/8 b - - 0 1", false},   // the king is not there yet
        {"6k1/8/7P/7P/8/8/6K1/8 w - - 0 1", true},
        {"6k1/8/6PP/8/8/8/6K1/8 w - - 0 1", false},    // pawns on two files
        {"k7/8/8/8/P7/2N5/1K6/8 w - - 0 1", false},
    };
    for (const auto& c : cases) {
        const Position p = at(c.fen);
        const int a = s.evaluate_position(p), b = s.evaluate_position(mirrored(p));
        CHECK((a == SCORE_DRAW) == c.draw && (b == SCORE_DRAW) == c.draw, "%s: %d, colours exchanged %d", c.fen, a, b);
    }
}

// Basic mates have to be found within the fifty-move rule even with little time.
[[maybe_unused]] static void test_mates() {
    Searcher s(4);
    s.verbose = false;
    for (const char* fen : {"8/6K1/8/1k6/8/8/8/2Q5 w - - 0 1", "8/8/4K3/8/8/2Q5/k7/8 w - - 13 104", "8/8/8/3k4/8/8/8/R3K3 w - - 0 1",
                            "7K/8/8/3k4/8/8/8/r7 b - - 0 1", "8/8/3k4/8/8/3K4/2BB4/8 w - - 0 1", "5N2/7K/8/8/8/8/8/1B4k1 w - - 0 1",
                            "8/4k3/8/8/1N6/3B4/8/4K3 w - - 0 1", "8/8/8/4b3/5k2/8/K6n/8 b - - 0 1"}) {
        Position p = at(fen);
        std::vector<u64> keys;
        s.new_game();
        Limits l;
        l.nodes = 5000;
        while (p.rule50 < 100 && has_legal_move(p)) {
            const Move m = s.run(p, keys, l, now_us()).best;
            keys.push_back(p.key);
            p.make(m);
        }
        CHECK(p.in_check() && !has_legal_move(p), "not mated: %s, stopped at %s", fen, p.fen().c_str());
    }
}

#if defined(LARK_PLAIN)
// Brute-force minimax with the same leaves as the engine's plain mode.
static Searcher* leaf;
static int minimax(const Position& p, int depth, int ply) {
    const MoveList l = legal_moves(p);
    if (!l.size) return p.in_check() ? -SCORE_MATE + ply : SCORE_DRAW;
    if (ply && (p.dead_material() || p.rule50 >= 100)) return SCORE_DRAW;
    if (!depth) return leaf->evaluate_position(p);
    int best = -SCORE_INF;
    for (Move m : l) {
        Position q = p;
        q.make(m);
        best = std::max(best, -minimax(q, depth - 1, ply + 1));
    }
    return best;
}
static void test_reference() {
    Searcher s(1), e(1);
    leaf = &e;
    s.verbose = false;
    for (const char* fen : BENCH_FENS)
        for (int depth = 1; depth <= 3; ++depth) {
            const Position p = at(fen);
            s.new_game();
            Limits l;
            l.depth = depth;
            const int got = s.run(p, {}, l, now_us()).score, want = minimax(p, depth, 0);
            CHECK(got == want, "depth %d: search %d, minimax %d in %s", depth, got, want, fen);
        }
}
#endif

int main(int argc, char** argv) {
    const bool quick = argc > 1 && std::string(argv[1]) == "quick";
    const auto run = [](const char* name, auto&& f) {
        const int before = failures;
        const i64 t = now_us();
        f();
        std::printf("%s %-14s %.2f s\n", failures == before ? "PASS" : "FAIL", name, double(now_us() - t) / 1e6);
        std::fflush(stdout);
    };
#if defined(LARK_PLAIN)
    (void)quick;
    run("reference", test_reference);
#else
    run("attacks", test_attacks);
    run("perft", [&] { test_perft(quick); });
    run("random games", [&] { test_random_games(quick ? 10 : 60); });
    run("rules", test_rules);
    run("repetition", test_repetition);
    run("exchange", test_see);
    run("hash table", test_table);
    run("symmetry", test_symmetry);
    run("limits", test_limits);
    run("corner draws", test_corner_draws);
    run("basic mates", test_mates);
#endif
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
