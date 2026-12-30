// Tidewater - entry point
#include "position.h"
#include "movegen.h"
#include "nnue.h"
#include <cstdio>
#include <cstring>
#include <string>

int run_tests(bool deep);
void uci_loop(int argc, char** argv);
void engine_init();

int main(int argc, char** argv) {
    engine_init();
    if (argc > 1 && std::strcmp(argv[1], "test") == 0) {
        // optional: tidewater test [deep] [net.nnue]
        bool deep = false;
        for (int i = 2; i < argc; i++) {
            if (std::strcmp(argv[i], "deep") == 0) deep = true;
            else if (!NNUE::load_file(argv[i])) std::printf("cannot load %s\n", argv[i]);
        }
        return run_tests(deep);
    }
    uci_loop(argc, argv);
    return 0;
}
