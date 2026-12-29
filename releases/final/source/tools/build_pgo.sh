#!/usr/bin/env bash
# Profile guided Release build: instrumented build, run the benchmark, rebuild.
# Usage: tools/build_pgo.sh BUILD_DIR [extra cmake options...]
# On Windows run it in the MSYS2 UCRT64 shell or Git Bash with GCC on PATH.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"
shift
cmake -S "$root" -B "$dir" -G Ninja -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=Release -DQUILLON_PGO=generate "$@"
cmake --build "$dir" --target quillon
"$dir/quillon" bench 14 > "$dir/pgo-train.log" 2>&1
tail -1 "$dir/pgo-train.log"
if [ -z "$(find "$dir" -name '*.gcda' | head -1)" ]; then
    echo "profile guided build failed: the training run wrote no profile (see $dir/pgo-train.log)" >&2
    exit 1
fi
cmake -S "$root" -B "$dir" -DQUILLON_PGO=use
cmake --build "$dir" --target quillon
