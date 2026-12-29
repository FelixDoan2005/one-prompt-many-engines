#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "history.h"
#include "movegen.h"
#include "nnue.h"
#include "position.h"
#include "tt.h"

using Clock = std::chrono::steady_clock;

struct SearchLimits {
    int depth = 0;
    u64 nodes = 0;      // hard node limit
    u64 softNodes = 0;  // no new iteration after this many nodes
    int movetime = 0;
    int time[2] = {0, 0};
    int inc[2] = {0, 0};
    int movestogo = 0;
    int mate = 0;
    bool infinite = false;
    bool useClock = false;
    int moveOverhead = 10;
    std::vector<Move> searchMoves;
    Clock::time_point start = Clock::now();
};

struct RootMove {
    Move move;
    int score = -VALUE_INFINITE;
    int prevScore = -VALUE_INFINITE;
    int selDepth = 0;
    u64 nodes = 0;
    int pvLen = 0;
    Move pv[MAX_PLY];
};

struct SearchResult {
    Move best = MOVE_NONE;
    Move ponder = MOVE_NONE;
    int score = 0;  // side to move perspective
    int depth = 0;
    u64 nodes = 0;
};

struct Stack {
    Move move;       // move made from this ply
    Move excluded;   // singular verification
    Move killer;
    Piece piece;     // piece moved by 'move'
    PieceToHistory* cont;
    int staticEval;
    int ply;
    int reduction;
    int cutoffCount;
    int doubleExtensions;
    bool ttPv;
};

class Searcher {
public:
    explicit Searcher(TranspositionTable& table);
    void clear();  // forget everything from previous games

    SearchResult run(const Position& root, const SearchLimits& limits, const std::atomic<bool>* stopFlag);

    // Called with a complete "info ..." line. Null disables output.
    std::function<void(const std::string&)> output;
    bool useNnue = true;

    u64 nodes() const { return nodeCount; }
    int evaluate(const Position& pos);  // raw static evaluation of a position

private:
    template <bool PvNode>
    int search(int alpha, int beta, int depth, bool cutNode, Stack* ss);
    template <bool PvNode>
    int qsearch(int alpha, int beta, Stack* ss);

    int rawEval();
    int adjustEval(int raw, const Stack* ss) const;
    int correctionValue(const Stack* ss) const;
    void updateCorrections(const Stack* ss, int diff, int depth);
    void updateContinuation(Stack* ss, Piece pc, int to, int bonus, bool inCheck);
    void updateQuietHistories(Stack* ss, Move m, int bonus, Bitboard threats);
    void updatePv(int ply, Move m);
    void makeMove(Move m);
    void unmakeMove();
    u64 ttKey() const;
    bool shouldStop();
    int drawScore() const { return int(nodeCount & 2) - 1; }
    i64 elapsedMs() const;
    void setupTime();
    void printInfo(int depth);

    TranspositionTable& tt;
    std::unique_ptr<Histories> hist;
    nnue::Evaluator evaluator;
    Position pos;
    SearchLimits limits;
    const std::atomic<bool>* stopFlag = nullptr;
    bool stopped = false;
    bool useNet = false;
    int pollCountdown = 1024;
    u64 nodeCount = 0;
    int rootDepth = 0;
    int selDepth = 0;
    int nmpMinPly = 0;
    i64 softTime = 0;
    i64 hardTime = 0;
    int bestMoveChanges = 0;
    std::vector<RootMove> rootMoves;
    Move pvTable[MAX_PLY + 1][MAX_PLY + 1];
    int pvLength[MAX_PLY + 1];
    int lmrTable[2][64][64];
};
