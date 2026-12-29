#pragma once

#include "position.h"

// Hand written tapered classical evaluation, in centipawns from the side to move.
int evaluateClassical(const Position& pos);
void initClassicalEval();
