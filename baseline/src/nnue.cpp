// Tidewater - NNUE placeholder (no network yet)
#include "nnue.h"
#include "eval.h"

namespace NNUE {
bool available() { return false; }
int evaluate(const Position& pos) { return evaluate_hce(pos); }
bool load_file(const std::string&) { return false; }
}  // namespace NNUE
