// Placeholder until the first network is trained.
#pragma once

#include "position.h"

namespace LARK_NS::nnue {

constexpr bool AVAILABLE = false;

class Evaluator {
    Dirty dirty_;

   public:
    void reset(const Position&) {}
    Dirty& push(int) { return dirty_; }
    int evaluate(const Position&, int) { return 0; }
};

}  // namespace LARK_NS::nnue
