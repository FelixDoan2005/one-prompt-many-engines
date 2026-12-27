# Larkspur

Larkspur is a UCI chess engine written from scratch in C++20: bitboard move generation, a principal variation search and a
small neural network evaluation. The network was trained from zero on games the engine played against itself. The playing
binary is a single file. It needs no network file, library, book or Python.

The entry to run is named in [ENTRY.md](ENTRY.md). [RUN_LOG.md](RUN_LOG.md) records how it was built and measured.

## Build

Windows x64 (MSYS2 UCRT64 GCC) or Linux (GCC or Clang), with CMake 3.20 or newer:

```text
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target larkspur
```

The executable holds two copies of the engine, one for any x86-64 processor and one for AVX2, BMI2 and FMA. It picks one
from CPUID when it starts. Setting the environment variable `LARK_CPU=0` forces the portable copy. Other options:

| Option | Effect |
|---|---|
| `-DLARK_NATIVE=ON` | One copy tuned for the build machine |
| `-DLARK_DISPATCH=OFF` | One portable copy |
| `-DLARK_SANITIZE=ON` | AddressSanitizer and UndefinedBehaviorSanitizer |
| `-DLARK_TOOLS=ON` | Also build the match runner and the self-play data generator |

## Use

Any UCI interface works. The options are `Hash` (default 32 MiB), `Threads` (always 1), `Move Overhead` (default 30 ms),
`Contempt` (default 0, in centipawns), `Clear Hash` and `UseNNUE`, which switches to the hand-written evaluation. Extra
commands: `go perft N`, `bench [depth]`, `eval` and `d` (show the board).

The engine keeps a time reserve of eight move overheads. If other programs interrupt it for long, or if time disappears
between its moves, it notices, keeps a larger reserve for the next moves and lets the
clock recover.

## Test

```text
cmake --build build --target check_tools
ctest --test-dir build --output-on-failure
python tests/uci_checks.py build/larkspur.exe
python engine_lab.py check build/larkspur.exe --deep --positions 500
python search_checks.py build/larkspur.exe
```

`tests` covers attacks, perft, hash and undo consistency over random games, repetition, exchanges, the hash table, drawn
rook-pawn endings and basic mates at 5000 nodes per move.
`tests_plain` turns every selective technique off and compares the search with a brute-force minimax. `test_net` compares
the incremental network with a full refresh and with the trainer's own output.

## How it works

The evaluation network sees each piece on its square from both sides, mirrored so that the own king stands on the left half
(768 inputs, 768 neurons per side, updated incrementally). Pairs of neurons are multiplied, and two small layers follow, with
eight sets of weights chosen by the number of pieces. 134 attack statistics (mobility, threats, loose pieces, king pressure,
safe checks) enter the second of these layers. A bare king is scored by simple rules in `endings.h` instead.

The search is a principal variation search with the usual selective techniques. Its roughly 190 constants were tuned together
by self-play (SPSA) and stand in `params.h`.

The network learned only from this engine's own games: search scores of quiet positions, blended with a small share of the
game result. Early networks learned from games of the hand-written evaluation, and each stronger network then produced the
next set of games.

## Layout

| Path | Content |
|---|---|
| `src/` | The engine, mostly headers. `engine.cpp` is compiled once per instruction set |
| `nets/` | The network embedded in the binary and its shape |
| `tests/` | Regression tests |
| `tools/` | `datagen.cpp` (self-play data), `train.py` and `average.py` (network training, need PyTorch), `arena.cpp` (matches and tuning), `find_magics.cpp` |
| `release/` | The competition executable |
| `matches/` | Final match games (PGN), the exact commands and the openings |

## Sources

All code, tables, parameters and network weights are original to this project. The techniques are published ones, described
on the Chess Programming Wiki and in public discussions: PVS, null move, late move reductions, static exchange evaluation,
singular extensions, ProbCut, correction history, magic and PEXT bitboards, cycle detection with cuckoo hashing, and
efficiently updated neural networks (Yu Nasu, 2018). Matches use the pentanomial SPRT and tuning uses SPSA (Spall).
