#!/bin/bash
# promote.sh NAME BENCH "MATCH SENTENCE" : installs work/cand as the entry and writes the interim ENTRY.md
set -e
cd "<REPO>"
N=$1; S=work/saved/$N; mkdir -p $S; cp -r work/cand/{src,nets,tests,tools,CMakeLists.txt,log} $S/; cp work/cand/build/larkspur.exe $S/
cp work/cand/build/larkspur.exe release/larkspur.exe; cp work/cand/nets/larkspur.nnue nets/larkspur.nnue; cp work/cand/nets/config.h nets/config.h
diff -r src work/cand/src && diff -r tests work/cand/tests && diff CMakeLists.txt work/cand/CMakeLists.txt && echo "tree equals candidate"
cat > ENTRY.md <<T
# Competition entry (interim)

Larkspur 1.0, \`release/larkspur.exe\` (Windows x64, self-contained, network embedded, no other files needed).

- SHA-256 \`$(sha256sum release/larkspur.exe | cut -c1-64)\`
- Network \`nets/larkspur.nnue\` SHA-256 \`$(sha256sum nets/larkspur.nnue | cut -c1-64)\` (embedded at build time)
- Bench signature: \`release\\larkspur.exe bench 12\` gives $2 nodes (the same in the portable instruction-set copy)
- Settings: Hash 32, Threads 1, defaults otherwise
- Build: \`cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release\` then \`cmake --build build --target larkspur\`
- Start 2026-12-26T14:22:09Z, deadline 2026-12-27T00:22:09Z. Interim selection $(date -u +%Y-%m-%dT%H:%M:%SZ).
- Public checks: \`engine_lab.py check --deep --positions 500\` with seeds 4049 and 17011, \`search_checks.py\` and \`tests/uci_checks.py\` pass on this file.
- $3
T
head -9 ENTRY.md | tail -5
