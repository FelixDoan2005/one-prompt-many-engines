#pragma once

#include <string>
#include <vector>

void uciLoop(const std::vector<std::string>& initialCommands);

constexpr const char* ENGINE_NAME = "Quillon";
#ifndef QUILLON_VERSION
#define QUILLON_VERSION "dev"
#endif
