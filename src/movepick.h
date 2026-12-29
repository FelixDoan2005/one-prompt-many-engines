#pragma once

#include "history.h"
#include "movegen.h"
#include "params.h"
#include "position.h"

// Staged move ordering. Every move returned is legal.
class MovePicker {
public:
    // main search: cont[i] is the continuation table i+1 plies back
    MovePicker(const Position& pos, const Histories& hist, Move ttMove, const PieceToHistory* const* cont,
               Move killer, const Threats& threats, const SearchParams& params);
    // quiescence search
    MovePicker(const Position& pos, const Histories& hist, Move ttMove, const PieceToHistory* const* cont);
    // probcut: noisy moves with static exchange value of at least threshold
    MovePicker(const Position& pos, const Histories& hist, Move ttMove, int threshold);

    Move next(bool skipQuiets = false);
    // True when the last returned move came from the losing capture stage.
    bool inBadNoisyStage() const { return stage == BAD_NOISY; }

private:
    enum Stage {
        TT_MOVE, GEN_NOISY, GOOD_NOISY, KILLER_MOVE, GEN_QUIET, QUIETS, BAD_NOISY,
        EVASION_TT, GEN_EVASIONS, EVASIONS,
        QS_TT, QS_GEN, QS_NOISY,
        PC_TT, PC_GEN, PC_NOISY,
        DONE
    };

    void scoreNoisy();
    void scoreQuiets();
    void scoreEvasions();
    Move pickBest();

    const Position& pos;
    const Histories& hist;
    const PieceToHistory* const* cont;
    Move ttMove;
    Move killer;
    Threats threats;
    int threshold = 0;
    const SearchParams* params = nullptr;  // main search ordering weights
    int stage;
    int cur = 0;
    int badCount = 0;
    int badCur = 0;
    MoveList list;
    int scores[MAX_MOVES];
    Move bad[64];
};
