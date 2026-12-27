#include "../src/uci.h"
#include <cstdio>
int main(){ using namespace lark; std::printf("Position %zu align %zu, MovePicker %zu, CheckInfo %zu\n", sizeof(Position), alignof(Position), sizeof(MovePicker), sizeof(Position::CheckInfo)); }
