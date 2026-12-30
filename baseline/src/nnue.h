// Tidewater - NNUE evaluation (768 -> HIDDEN x2 -> 1), own architecture and training
#pragma once
#include "position.h"

namespace NNUE {
bool available();                     // a network is embedded / loaded
int evaluate(const Position& pos);    // side to move, centipawns (full refresh)
bool load_file(const std::string& path);
}  // namespace NNUE
