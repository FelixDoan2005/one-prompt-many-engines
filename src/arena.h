#pragma once

// In-process testing tools, built only with QUILLON_TUNE: paired matches between
// two parameter sets (arena) and SPSA tuning of the search constants (spsa).

int runArena(int argc, char** argv);
int runSpsa(int argc, char** argv);
