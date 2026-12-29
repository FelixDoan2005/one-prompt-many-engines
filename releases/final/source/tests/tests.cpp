// Unit and regression tests. Run without arguments, or "--deep" for larger perft.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include "eval.h"
#include "movegen.h"
#include "nnue.h"
#include "position.h"
#include "search.h"

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        ++checks;                                                            \
        if (!(cond)) {                                                       \
            ++failures;                                                      \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
        }                                                                    \
    } while (0)

struct Rng {
    u64 s;
    u64 next() {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return s;
    }
};

void testSliders() {
    Rng rng{0x1234567812345678ULL};
    bool ok = true;
    for (int i = 0; i < 20000; ++i) {
        const int sq = int(rng.next() % 64);
        const Bitboard occ = rng.next() & rng.next();
        ok &= bishopAttacks(sq, occ) == slidingAttacksSlow(sq, occ, true);
        ok &= rookAttacks(sq, occ) == slidingAttacksSlow(sq, occ, false);
    }
    CHECK(ok);
}

void testPerft(bool deep) {
    struct Case {
        const char* fen;
        u64 counts[5];
    };
    const Case cases[] = {
        {Position::StartFen, {20, 400, 8902, 197281, 4865609}},
        {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
         {48, 2039, 97862, 4085603, 0}},
        {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", {14, 191, 2812, 43238, 674624}},
        {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
         {6, 264, 9467, 422333, 0}},
        {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", {44, 1486, 62379, 2103487, 0}},
        {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
         {46, 2079, 89890, 3894594, 0}},
    };
    for (const auto& c : cases) {
        Position pos;
        CHECK(pos.set(c.fen));
        const int maxDepth = deep ? 5 : 4;
        for (int d = 1; d <= maxDepth; ++d) {
            if (!c.counts[d - 1])
                continue;
            const u64 n = perft(pos, d);
            CHECK(n == c.counts[d - 1]);
            if (n != c.counts[d - 1])
                std::printf("  %s depth %d: got %llu\n", c.fen, d, static_cast<unsigned long long>(n));
        }
    }
}

// isLegal must agree with the generator for every possible 16 bit move.
void testLegality(const Position& pos) {
    MoveList list;
    generate<ALL_MOVES>(pos, list);
    int legalCount = 0;
    bool ok = true;
    for (int data = 0; data < 65536; ++data) {
        const Move m{u16(data)};
        const bool legal = pos.isLegal(m);
        if (legal)
            ++legalCount;
        ok &= legal == list.contains(m);
    }
    CHECK(ok);
    CHECK(legalCount == list.size);
    MoveList noisy, quiet;
    generate<NOISY_MOVES>(pos, noisy);
    generate<QUIET_MOVES>(pos, quiet);
    CHECK(noisy.size + quiet.size == list.size);
    for (const Move m : noisy)
        CHECK(pos.isNoisy(m));
    for (const Move m : quiet)
        CHECK(!pos.isNoisy(m));
}

void testGivesCheckAndKeys(Position& pos) {
    MoveList list;
    generate<ALL_MOVES>(pos, list);
    bool checkOk = true, restoreOk = true, consistentOk = true;
    const std::string fen = pos.fen();
    const u64 key = pos.key();
    for (const Move m : list) {
        const bool predicted = pos.givesCheck(m);
        pos.doMove(m);
        checkOk &= predicted == pos.inCheck();
        consistentOk &= pos.consistent();
        pos.undoMove();
        restoreOk &= pos.key() == key && pos.fen() == fen && pos.consistent();
    }
    CHECK(checkOk);
    CHECK(restoreOk);
    CHECK(consistentOk);
}

void testRandomGames() {
    Rng rng{0x9E3779B97F4A7C15ULL};
    int positions = 0;
    for (int game = 0; game < 200; ++game) {
        Position pos;
        pos.set(game % 3 == 0 ? "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
                              : Position::StartFen);
        const std::string start = pos.fen();
        const u64 startKey = pos.key();
        int made = 0;
        for (int ply = 0; ply < 300; ++ply) {
            MoveList list;
            generate<ALL_MOVES>(pos, list);
            if (!list.size || pos.halfmoveClock() >= 100)
                break;
            if (rng.next() % 16 == 0) {
                testLegality(pos);
                testGivesCheckAndKeys(pos);
                // FEN round trip reproduces the same key
                Position copy;
                CHECK(copy.set(pos.fen()));
                CHECK(copy.key() == pos.key());
                CHECK(copy.state().pawnKey == pos.state().pawnKey);
            }
            pos.doMove(list.moves[rng.next() % list.size]);
            ++made;
            ++positions;
            CHECK(pos.consistent());
        }
        while (made--)
            pos.undoMove();
        CHECK(pos.fen() == start);
        CHECK(pos.key() == startKey);
    }
    std::printf("  random games: %d positions\n", positions);
}

u64 keyOf(const char* fen) {
    Position p;
    CHECK(p.set(fen));
    return p.key();
}

void testSpecialRules() {
    Position pos;
    // en passant identity: only a legal capture counts
    CHECK(keyOf("7k/8/8/r4pPK/8/8/8/8 w - f6 0 2") == keyOf("7k/8/8/r4pPK/8/8/8/8 w - - 0 2"));
    CHECK(keyOf("4r2k/8/8/4PpP1/4K3/8/8/8 w - f6 0 2") != keyOf("4r2k/8/8/4PpP1/4K3/8/8/8 w - - 0 2"));
    pos.set("7k/8/8/r4pPK/8/8/8/8 w - f6 0 2");
    CHECK(!uciToMove(pos, "g5f6"));
    pos.set("4r2k/8/8/4PpP1/4K3/8/8/8 w - f6 0 2");
    CHECK(pos.inCheck());
    CHECK(uciToMove(pos, "g5f6"));
    CHECK(!uciToMove(pos, "e5f6"));
    // the same through make move: no ep square when the capture would be illegal
    pos.set("7k/5p2/8/r5PK/8/8/8/8 b - - 0 1");
    pos.doMove(uciToMove(pos, "f7f5"));
    CHECK(pos.state().epSquare == SQ_NONE);
    pos.set("7k/8/8/4PpP1/4K3/8/8/4r3 b - - 0 1");

    // castling through attack
    pos.set("7k/8/8/8/8/8/7n/R3K2R w KQ - 0 1");
    CHECK(uciToMove(pos, "e1c1"));
    CHECK(!uciToMove(pos, "e1g1"));
    // rook captured removes the right
    pos.set("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    pos.doMove(uciToMove(pos, "a1a8"));
    CHECK((pos.state().castling & (BLACK_OOO | WHITE_OOO)) == 0);

    // fifty move boundary
    pos.set("7k/8/5KQ1/8/8/8/8/8 w - - 99 70");
    pos.doMove(uciToMove(pos, "g6g7"));
    CHECK(pos.inCheck());
    CHECK(!pos.isDraw(1));  // checkmate has priority
    pos.set("7k/8/5KQ1/8/8/8/8/8 b - - 99 70");
    MoveList list;
    generate<ALL_MOVES>(pos, list);
    CHECK(list.size == 0 && !pos.inCheck());

    // insufficient material
    pos.set("8/8/8/4k3/8/4K3/4N3/8 w - - 0 1");
    CHECK(pos.insufficientMaterial());
    pos.set("8/8/8/4k3/8/4K3/3BB3/8 w - - 0 1");
    CHECK(!pos.insufficientMaterial());
    pos.set("8/8/3b4/4k3/8/4B3/8/4K3 w - - 0 1");  // same coloured bishops
    CHECK(pos.insufficientMaterial());

    // invalid input is rejected and leaves the position unchanged
    pos.set(Position::StartFen);
    const u64 k = pos.key();
    CHECK(!pos.set("8/8/8/8/8/8/8/8 w - - 0 1"));
    CHECK(!pos.set("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR x KQkq - 0 1"));
    CHECK(!pos.set("4k3/8/8/8/8/8/8/4R1K1 w - - 0 1"));  // side not to move in check
    CHECK(!pos.set("4k3/8/8/8/8/QQQQQQQQ/QQQQQQQQ/K7 w - - 0 1"));  // too many men
    CHECK(pos.key() == k);
}

int loneKing(const char* fen) {
    Position pos;
    int score = 0;
    CHECK(pos.set(fen));
    CHECK(evaluateLoneKing(pos, score));
    return score;
}

void testLoneKing() {
    // strong side positive, mirrored colours give the same value
    CHECK(loneKing("4k3/8/8/8/8/8/8/R3K3 w - - 0 1") > 2000);
    CHECK(loneKing("r3k3/8/8/8/8/8/8/4K3 b - - 0 1") == loneKing("4k3/8/8/8/8/8/8/R3K3 w - - 0 1"));
    CHECK(loneKing("4k3/8/8/8/8/8/8/R3K3 b - - 0 1") < -2000);
    // the bare king is driven towards the edge
    CHECK(loneKing("k7/8/8/8/8/8/8/R3K3 b - - 0 1") < loneKing("8/8/8/3k4/8/8/8/R3K3 b - - 0 1"));
    // bishop and knight: the dark squared bishop mates in a1 or h8, not in h1
    CHECK(loneKing("8/8/8/8/8/2K5/8/k1B1N3 w - - 0 1") > loneKing("8/8/8/8/8/5K2/8/2B1N2k w - - 0 1"));
    // pawns or two knights: leave the position to the normal evaluation
    Position pos;
    int score = 0;
    pos.set("4k3/8/8/8/8/8/4P3/R3K3 w - - 0 1");
    CHECK(!evaluateLoneKing(pos, score));
    pos.set("4k3/8/8/8/8/8/8/1N2K1N1 w - - 0 1");
    CHECK(!evaluateLoneKing(pos, score));
}

void testRepetition() {
    Position pos;
    pos.set(Position::StartFen);
    const u64 start = pos.key();
    const char* cycle[] = {"g1f3", "g8f6", "f3g1", "f6g8"};
    for (const char* m : cycle)
        pos.doMove(uciToMove(pos, m));
    CHECK(pos.key() == start);
    CHECK(!pos.isRepetition(0));  // second occurrence only
    CHECK(pos.isRepetition(5));   // but a cycle inside a search tree counts
    for (const char* m : cycle)
        pos.doMove(uciToMove(pos, m));
    CHECK(pos.isRepetition(0));  // third occurrence
    CHECK(pos.isDraw(0));
    Position fresh;
    fresh.set(pos.fen());
    CHECK(!fresh.isRepetition(0));
    // upcoming repetition: after g1f3 g8f6 f3g1, black can repeat with f6g8
    pos.set(Position::StartFen);
    for (const char* m : {"g1f3", "g8f6", "f3g1"})
        pos.doMove(uciToMove(pos, m));
    CHECK(pos.upcomingRepetition(10));
    CHECK(!pos.upcomingRepetition(1));  // only inside the search tree
    pos.set(Position::StartFen);
    for (const char* m : {"e2e4", "g8f6", "g1f3"})
        pos.doMove(uciToMove(pos, m));
    CHECK(!pos.upcomingRepetition(10));
    // a null move never creates a repetition
    pos.set(Position::StartFen);
    pos.doNullMove();
    pos.doNullMove();
    CHECK(!pos.isRepetition(10));
}

void testSee() {
    struct Case {
        const char* fen;
        const char* move;
        int value;  // exact exchange value
    };
    const Case cases[] = {
        {"1k1r4/1pp4p/p7/4p3/8/P5P1/1PP4P/2K1R3 w - - 0 1", "e1e5", 100},
        {"1k1r3q/1ppn3p/p4b2/4p3/8/P2N2P1/1PP1R1BP/2K1Q3 w - - 0 1", "d3e5", -200},
        {"4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1", "e5d6", 100},
        {"4k3/2p5/8/3pP3/8/8/8/4K3 w - d6 0 1", "e5d6", 0},
        {"4k3/4r3/4r3/8/8/8/4R3/4R2K w - - 0 1", "e2e6", 500},
        {"3r3k/4P3/8/8/8/8/8/4K3 w - - 0 1", "e7d8q", 1300},
        {"3r3k/4P3/8/8/8/8/8/4K3 w - - 0 1", "e7e8q", -100},
        {"4k3/8/3p4/4n3/8/8/4R3/4K3 w - - 0 1", "e2e5", -200},
        {"6k1/8/8/3p4/4P3/8/8/6K1 w - - 0 1", "e4d5", 100},
    };
    for (const auto& c : cases) {
        Position pos;
        CHECK(pos.set(c.fen));
        const Move m = uciToMove(pos, c.move);
        CHECK(bool(m));
        const bool atValue = pos.seeGE(m, c.value), above = pos.seeGE(m, c.value + 1);
        CHECK(atValue);
        CHECK(!above);
        if (!atValue || above)
            std::printf("  SEE %s %s expected %d\n", c.fen, c.move, c.value);
    }
}

// A plain negamax with a full quiescence search, sharing only the rules and the
// static evaluation with the engine. The engine with selectivity switched off
// must return exactly the same scores.
struct Reference {
    Searcher& searcher;
    Position pos;

    // captures of valuable pieces first, or alpha-beta would take for ever
    void order(MoveList& list) {
        auto key = [this](Move m) {
            static const int value[7] = {1, 3, 3, 5, 9, 0, 0};
            const PieceType victim = pos.capturedType(m);
            return victim < 6 ? 10 * value[victim] - value[typeOf(pos.pieceOn(m.from()))] : 0;
        };
        std::stable_sort(list.begin(), list.end(), [&](Move a, Move b) { return key(a) > key(b); });
    }

    int quiesce(int alpha, int beta, int ply) {
        if (pos.isDraw(ply))
            return 0;
        MoveList list;
        generate<ALL_MOVES>(pos, list);
        if (!list.size)
            return pos.inCheck() ? -(VALUE_MATE - ply) : 0;
        int best = -VALUE_INFINITE;
        if (!pos.inCheck()) {
            best = searcher.evaluate(pos);
            if (best >= beta)
                return best;
            alpha = std::max(alpha, best);
            list.size = 0;
            generate<NOISY_MOVES>(pos, list);
        }
        order(list);
        for (const Move m : list) {
            pos.doMove(m);
            const int v = -quiesce(-beta, -alpha, ply + 1);
            pos.undoMove();
            best = std::max(best, v);
            alpha = std::max(alpha, v);
            if (alpha >= beta)
                break;
        }
        return best;
    }

    int search(int alpha, int beta, int depth, int ply) {
        if (depth <= 0)
            return quiesce(alpha, beta, ply);
        if (ply > 0 && pos.isDraw(ply))
            return 0;
        MoveList list;
        generate<ALL_MOVES>(pos, list);
        if (!list.size)
            return pos.inCheck() ? -(VALUE_MATE - ply) : 0;
        order(list);
        int best = -VALUE_INFINITE;
        for (const Move m : list) {
            pos.doMove(m);
            const int v = -search(-beta, -alpha, depth - 1, ply + 1);
            pos.undoMove();
            best = std::max(best, v);
            alpha = std::max(alpha, v);
            if (alpha >= beta)
                break;
        }
        return best;
    }
};

void testReferenceSearch() {
    const char* fens[] = {
        Position::StartFen,
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
        "r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5Q2/PPPP1PPP/RNB1K1NR w KQkq - 4 4",
        "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1",
        "8/1k6/1p3p2/p2p1Pp1/P2P2P1/1P3K2/8/8 b - - 1 45",
        "7k/8/5KQ1/8/8/8/8/8 w - - 98 70",
        "4k3/8/8/8/8/8/4q3/3QK3 w - - 0 1",
        "2kr3r/ppp2ppp/2n5/2b1q3/4n3/2P2N2/PP2BPPP/R1BQ1RK1 w - - 0 12",
    };
    TranspositionTable tt;
    tt.resize(8);
    Searcher searcher(tt);
    searcher.plain = true;
    for (const char* fen : fens) {
        std::printf("  reference search: %s\n", fen);
        std::fflush(stdout);
        for (int depth = 1; depth <= 3; ++depth) {
            Position pos;
            CHECK(pos.set(fen));
            tt.clear();
            searcher.clear();
            SearchLimits limits;
            limits.depth = depth;
            limits.start = Clock::now();
            const SearchResult r = searcher.run(pos, limits, nullptr);
            Reference ref{searcher, pos};
            const int expected = ref.search(-VALUE_INFINITE, VALUE_INFINITE, depth, 0);
            if (r.score != expected)
                std::printf("  reference mismatch %s depth %d: %d expected %d\n", fen, depth, r.score, expected);
            CHECK(r.score == expected);
        }
    }
}

// flip ranks and swap colours
std::string mirrorFen(const std::string& fen) {
    std::istringstream in(fen);
    std::string placement, side, castling, ep, rest, word;
    in >> placement >> side >> castling >> ep;
    while (in >> word)
        rest += " " + word;
    std::vector<std::string> rows(1);
    for (const char ch : placement)
        if (ch == '/')
            rows.emplace_back();
        else
            rows.back() += ch;
    auto swapCase = [](char ch) {
        return std::isupper(ch) ? char(std::tolower(ch)) : std::isalpha(ch) ? char(std::toupper(ch)) : ch;
    };
    std::string out;
    for (int r = int(rows.size()) - 1; r >= 0; --r) {
        for (const char ch : rows[r])
            out += swapCase(ch);
        if (r)
            out += '/';
    }
    std::string rights;
    for (const char ch : castling)
        rights += swapCase(ch);
    if (ep.size() == 2)
        ep[1] = char('9' - (ep[1] - '0'));
    return out + (side == "w" ? " b " : " w ") + rights + " " + ep + rest;
}

// Both evaluations must give the mirrored position the same score.
void testSymmetry() {
    nnue::Evaluator ev;
    Rng rng{0x5EEDED5EEDULL};
    bool classicalOk = true, networkOk = true;
    int compared = 0;
    for (int game = 0; game < 40; ++game) {
        Position pos;
        pos.set(game % 2 ? "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
                         : Position::StartFen);
        for (int step = 0; step < 120; ++step) {
            MoveList list;
            generate<ALL_MOVES>(pos, list);
            if (!list.size)
                break;
            pos.doMove(list.moves[rng.next() % list.size]);
            Position other;
            CHECK(other.set(mirrorFen(pos.fen())));
            classicalOk &= evaluateClassical(pos) == evaluateClassical(other);
            ev.reset(pos);
            const int a = ev.evaluateScratch(pos);
            ev.reset(other);
            networkOk &= a == ev.evaluateScratch(other);
            ++compared;
        }
    }
    CHECK(classicalOk);
    CHECK(networkOk);
    CHECK(compared > 2000);
}

void testSearch() {
    struct Case {
        const char* fen;
        const char* best;
        int mate;  // 0 = not required
    };
    const Case cases[] = {
        {"8/1PQ5/k7/8/K7/8/8/8 w - - 0 1", "b7b8n", 1},
        {"7k/8/5KQ1/8/8/8/8/8 w - - 99 70", "g6g7", 1},
        {"8/8/8/1Q6/8/8/8/k2K3b w - - 0 1", "d1c1", 2},
        {"8/8/8/8/k7/8/5Q2/2K5 w - - 0 1", "f2b6", 3},
        {"7k/8/6K1/8/2R2Q2/8/8/6b1 b - - 0 1", "g1c5", 0},
    };
    TranspositionTable tt;
    tt.resize(16);
    Searcher searcher(tt);
    for (const auto& c : cases) {
        for (int mirrored = 0; mirrored < 2; ++mirrored) {
            std::string fen = c.fen, best = c.best;
            if (mirrored) {
                fen = mirrorFen(fen);
                best[1] = char('9' - (best[1] - '0'));
                best[3] = char('9' - (best[3] - '0'));
            }
            Position pos;
            CHECK(pos.set(fen));
            tt.clear();
            searcher.clear();
            SearchLimits limits;
            limits.depth = 8;
            limits.start = Clock::now();
            const SearchResult r = searcher.run(pos, limits, nullptr);
            const bool moveOk = moveToUci(r.best) == best;
            const bool mateOk = !c.mate || r.score == mateIn(2 * c.mate - 1);
            CHECK(moveOk);
            CHECK(mateOk);
            if (!moveOk || !mateOk)
                std::printf("  %s: got %s score %d\n", fen.c_str(), moveToUci(r.best).c_str(), r.score);
        }
    }
    // stalemate has no move
    Position pos;
    pos.set("7k/8/5KQ1/8/8/8/8/8 b - - 99 70");
    SearchLimits limits;
    limits.depth = 4;
    limits.start = Clock::now();
    CHECK(!searcher.run(pos, limits, nullptr).best);
}

// Loads a random network and checks incremental updates against refreshes.
void testAccumulator() {
    std::vector<unsigned char> data(64);
    Rng rng{0xC0FFEE1234567ULL};
    const u32 header[7] = {1, nnue::HL, 4, nnue::OUTPUT_BUCKETS, nnue::QA, nnue::QB, nnue::SCALE};
    std::memcpy(data.data(), "QNN1", 4);
    std::memcpy(data.data() + 4, header, sizeof(header));
    const u8 layout[32] = {0, 0, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3,
                           3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
    std::memcpy(data.data() + 32, layout, 32);
    const size_t weights = size_t(4) * 768 * nnue::HL + nnue::HL + nnue::OUTPUT_BUCKETS * 2 * nnue::HL +
                           nnue::OUTPUT_BUCKETS;
    for (size_t i = 0; i < weights; ++i) {
        const i16 v = i16(int(rng.next() % 101) - 50);
        data.push_back(u8(v & 0xFF));
        data.push_back(u8((v >> 8) & 0xFF));
    }
    CHECK(nnue::loadFromMemory(data.data(), data.size()));

    nnue::Evaluator ev;
    bool ok = true;
    int compared = 0;
    for (int game = 0; game < 100; ++game) {
        Position pos;
        pos.set(game % 2 ? "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
                         : "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8");
        ev.reset(pos);
        int depth = 0;
        for (int step = 0; step < 400; ++step) {
            MoveList list;
            generate<ALL_MOVES>(pos, list);
            if (!list.size || depth >= MAX_PLY - 2 || (depth > 0 && rng.next() % 4 == 0)) {
                if (!depth)
                    break;
                pos.undoMove();
                ev.pop();
                --depth;
            } else {
                DirtyPieces dp;
                pos.doMove(list.moves[rng.next() % list.size], &dp);
                ev.push(dp);
                ++depth;
            }
            if (rng.next() % 3 == 0) {  // evaluate lazily
                ok &= ev.evaluate(pos) == ev.evaluateScratch(pos);
                ++compared;
            }
        }
    }
    CHECK(ok);
    CHECK(compared > 1000);
}

}  // namespace

int main(int argc, char** argv) {
    initBitboards();
    Zobrist::init();
    initClassicalEval();
    const bool deep = argc > 1 && std::strcmp(argv[1], "--deep") == 0;

    testSliders();
    testPerft(deep);
    testRandomGames();
    testSpecialRules();
    testRepetition();
    testSee();
    testLoneKing();
    testSearch();
    testReferenceSearch();
    testAccumulator();
    testSymmetry();  // uses the network loaded by testAccumulator

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
