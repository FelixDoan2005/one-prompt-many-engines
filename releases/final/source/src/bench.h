#pragma once

#include "search.h"

// Fixed depth search over a frozen set of positions. The total node count is a
// deterministic signature of the search and evaluation.
void runBench(int depth, Searcher& searcher, TranspositionTable& tt);
