#pragma once

#include "position.h"

// Hand written tapered classical evaluation, in centipawns from the side to move.
int evaluateClassical(const Position& pos);
// Pieces against a bare king (no pawns, mating material): drive the king to the
// edge, or to the bishop's corner with bishop and knight. False otherwise.
bool evaluateLoneKing(const Position& pos, int& score);
void initClassicalEval();
