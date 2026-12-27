// One full copy of the engine, compiled once per instruction set. The build
// sets LARK_NS and the matching compiler flags for each copy.
#include "uci.h"

namespace LARK_NS {
int run_engine(int argc, char** argv) {
#if defined(LARK_COPY)
    init_tables();
#endif
    return engine_main(argc, argv);
}
}  // namespace LARK_NS
