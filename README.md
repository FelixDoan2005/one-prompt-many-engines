# Quillon

An original C++20 UCI chess engine, written from scratch in one ten hour run.
`ENTRY.md` identifies the competition build; `RUN_LOG.md` records the run.

## Build

Windows x64 (MSYS2 UCRT64 GCC 14) or Linux (GCC 13 / Clang 18 used), CMake 3.20+, Ninja:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/quillon_tests            # rules, search, network and regression tests
tools/build_pgo.sh build-pgo     # profile guided release build
```

The network in `nets/quillon.nnue` is embedded into the binary, which needs no
other files. Options: `QUILLON_ARCH` (`x86-64-v3` default, `portable`,
`native`), `QUILLON_NET`, `QUILLON_HL` (hidden size of that network),
`QUILLON_PGO`, `QUILLON_SANITIZE`, `QUILLON_TUNE`. The `x86-64-v3` build needs
AVX2, BMI2 and POPCNT and checks for them at startup.

UCI options: `Hash` (default 32 MiB), `Threads` (1 only), `Move Overhead`
(default 30 ms), `Clear Hash`, `UseNNUE`, `EvalFile`. Besides the standard
commands: `go perft D`, `bench [depth]`, `eval`, `d`.

## Design

- Bitboards, magic sliding attacks (magic numbers found by the engine's own
  seeded search), fully legal move generation, deterministic Zobrist keys, legal
  en passant only in the key, cuckoo hashing for upcoming repetitions.
- Principal variation search with aspiration windows; clustered transposition
  table with ageing; staged move ordering with butterfly (threat indexed),
  capture, continuation and pawn histories, with bonuses for safe checks, for
  threatening a more valuable piece and for escaping a cheaper attacker;
  correction histories; null move pruning with verification, reverse futility,
  razoring, ProbCut, late move reductions and pruning, futility, history and SEE
  pruning, singular and double extensions, multicut. Some margins and reductions
  also look at whether a piece is attacked by a cheaper one.
- Time management with soft and hard limits that react to best move stability,
  the share of nodes spent on the best move and score drops.
- Evaluation: an efficiently updatable network,
  (768 piece-square inputs x king buckets, mirrored) -> hidden x 2 -> SCReLU ->
  8 outputs by piece count, int16 quantised, AVX2. Trained only on this engine's
  own self-play (`quillon datagen`, `tools/train.py`); a hand written tapered
  evaluation bootstrapped the first games and remains selectable (`UseNNUE`
  false). Lone king endings use a mating drive instead.
- Search constants (`src/params.inc`) tuned by SPSA with the in-process runner
  `src/arena.cpp` (`QUILLON_TUNE` builds).

## Tools

| Tool | Purpose |
|---|---|
| `quillon datagen ...` | multi threaded self-play data generation |
| `quillon genfens ...` | random balanced opening positions |
| `quillon arena ...` | in-process paired matches, two parameter sets or networks (tune build) |
| `quillon spsa ...` | in-process SPSA tuning (tune build) |
| `tools/train.py` | GPU trainer for the network (PyTorch) |
| `tools/verify_net.py` | checks quantised inference against a NumPy reference |
| `tools/match.py` | paired matches between two binaries, pentanomial SPRT |
| `tools/apply_params.py` | writes tuned values into `src/params.inc` |
| `tools/build_pgo.sh` | profile guided build |
| `tools/release_check.sh` | public checks and identity of a release binary |
| `tools/make_release.sh` | fresh PGO build from `nets/quillon.nnue`, source snapshot and checks |
| `tools/uci_stress.py` | go/stop cycles, tiny clocks, limits and bad input |
| `tools/bench.py` | median benchmark timing and signature |

The supplied `ENGINE.md`, `engine_lab.py` and `search_checks.py` are unchanged.

## Sources

Published techniques only; no engine source code, data, weights or books were
used: the Chess Programming Wiki (perft results, magic bitboards, search and
evaluation techniques, SPSA), the UCI protocol description
(backscattering.de/chess/uci), M. van Kervinck's cuckoo method for upcoming
repetitions, and Yu Nasu's NNUE idea.
