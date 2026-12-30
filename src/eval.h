// Tidewater - hand-crafted evaluation
#pragma once
#include "position.h"

// Packed middlegame/endgame score
constexpr int S(int mg, int eg) { return int((unsigned)eg << 16) + mg; }
inline int mg_value(int s) { return int16_t(uint16_t(unsigned(s))); }
inline int eg_value(int s) { return int16_t(uint16_t(unsigned(s + 0x8000) >> 16)); }

void eval_init();
int evaluate(const Position& pos);       // side-to-move perspective, centipawns
int evaluate_hce(const Position& pos);   // classical evaluation (side to move)
void eval_trace(const Position& pos);    // debug print
extern bool UseNNUE;
int finalize_eval(const Position& pos, int v);  // fifty-move damping + clamp
