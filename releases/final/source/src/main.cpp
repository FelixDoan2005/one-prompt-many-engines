#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "arena.h"
#include "bench.h"
#include "datagen.h"
#include "eval.h"
#include "nnue.h"
#include "uci.h"

namespace {

bool cpuSupported() {
#if defined(__AVX2__)
    __builtin_cpu_init();
    return __builtin_cpu_supports("avx2") && __builtin_cpu_supports("bmi2") &&
           __builtin_cpu_supports("popcnt");
#else
    return true;
#endif
}

std::string argValue(int argc, char** argv, const char* name, const std::string& fallback) {
    for (int i = 2; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], name) == 0)
            return argv[i + 1];
    return fallback;
}

}  // namespace

int main(int argc, char** argv) {
    if (!cpuSupported()) {
        std::printf("info string this build needs an x86-64-v3 CPU (AVX2, BMI2, POPCNT)\n");
        return 1;
    }
    initBitboards();
    Zobrist::init();
    initClassicalEval();
    nnue::loadEmbedded();

    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "datagen") {
        DatagenOptions o;
        o.threads = std::atoi(argValue(argc, argv, "--threads", "1").c_str());
        o.nodes = std::strtoull(argValue(argc, argv, "--nodes", "5000").c_str(), nullptr, 10);
        o.seconds = std::atoi(argValue(argc, argv, "--seconds", "60").c_str());
        o.seed = std::strtoull(argValue(argc, argv, "--seed", "1").c_str(), nullptr, 10);
        o.hashMb = std::atoi(argValue(argc, argv, "--hash", "8").c_str());
        o.out = argValue(argc, argv, "--out", "data");
        o.net = argValue(argc, argv, "--net", "");
        return runDatagen(o);
    }
    if (mode == "genfens") {
        const std::string net = argValue(argc, argv, "--net", "");
        if (!net.empty() && !nnue::loadFromFile(net)) {
            std::fprintf(stderr, "cannot load net %s\n", net.c_str());
            return 1;
        }
        return runGenfens(std::atoi(argValue(argc, argv, "--count", "1000").c_str()),
                          std::strtoull(argValue(argc, argv, "--seed", "1").c_str(), nullptr, 10),
                          std::atoi(argValue(argc, argv, "--plies", "8").c_str()),
                          std::atoi(argValue(argc, argv, "--max-score", "120").c_str()),
                          argValue(argc, argv, "--out", "openings.fen"));
    }

#ifdef QUILLON_TUNE
    if (mode == "arena" || mode == "spsa") {
        const std::string net = argValue(argc, argv, "--default-net", "");
        if (!net.empty() && !nnue::loadFromFile(net)) {
            std::fprintf(stderr, "cannot load net %s\n", net.c_str());
            return 1;
        }
        return mode == "arena" ? runArena(argc, argv) : runSpsa(argc, argv);
    }
#endif

    // Any other arguments are executed as UCI commands, e.g. "bench 12".
    std::vector<std::string> commands;
    if (argc > 1) {
        std::string joined;
        for (int i = 1; i < argc; ++i)
            joined += (i > 1 ? " " : "") + std::string(argv[i]);
        commands.push_back(joined);
        commands.push_back("wait");
    }
    uciLoop(commands);
    return 0;
}
