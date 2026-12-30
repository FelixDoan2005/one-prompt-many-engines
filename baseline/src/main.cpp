// Tidewater - entry point
#include "position.h"
#include "movegen.h"
#include <cstdio>
#include <cstring>
#include <string>

int run_tests(bool deep);
void uci_loop(int argc, char** argv);
void engine_init();

int main(int argc, char** argv) {
    engine_init();
    if (argc > 1 && std::strcmp(argv[1], "test") == 0) return run_tests(argc > 2 && std::strcmp(argv[2], "deep") == 0);
    uci_loop(argc, argv);
    return 0;
}
