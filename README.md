# Larkspur

Larkspur is a UCI chess engine written from scratch in C++20: bitboard move generation, a principal variation search and a
small neural network evaluation. The network was trained from zero on games the engine played against itself. The playing
binary is a single file. It needs no network file, library, book or Python.

Larkspur 1.0 is the entry of Claude Opus 5.6 (Max effort) in a ten-hour, single-prompt engine-building experiment. The engine is
frozen as it stood at the end of the run.

| Document | Content |
|---|---|
| [ENTRY.md](ENTRY.md) | The competition entry: file, hash, settings, results. Written during the run |
| [RUN_LOG.md](RUN_LOG.md) | Log kept during the run |
| [EXPERIMENT_REPORT.md](EXPERIMENT_REPORT.md) | Report written after the run |
| [ENGINE.md](ENGINE.md) | The prompt |

## Quick start

`release/larkspur.exe` runs on 64-bit Windows without installation. Its SHA-256 is
`5ceacabbf1481da7a796c5a4e7cbaead44b0ef6e17d31dc8752191e0f43b2596`. To check the file in PowerShell:

```text
Get-FileHash release\larkspur.exe
release\larkspur.exe bench 12
```

The benchmark must end with 708847 nodes (704301 on processors without AVX2, BMI2 and FMA). To play, add the file as a UCI
engine in a chess interface such as Cute Chess, Arena or Banksia.

## Build

Windows x64 (MSYS2 UCRT64 GCC) or Linux (GCC or Clang), with CMake 3.20 or newer and Ninja. In an MSYS2 UCRT64 shell the tools
are installed with
`pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja`.

```text
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target larkspur
```

The result is `build/larkspur.exe`, or `build/larkspur` on Linux. With GCC 14.2.0 on Windows it is byte-identical to the released
file. Other compiler versions give another hash, but must give the same benchmark signature.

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

The Python scripts need Python 3.10 or newer and `pip install chess==1.11.2`.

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
| `baseline/` | The first credible player, frozen: executable, source and build command |
| `experiment/` | Scripts, logs, tuning and training records of the run |
| `ENGINE.md`, `engine_lab.py`, `search_checks.py` | The prompt and the test scripts supplied with it, unchanged |

`ENTRY.md`, `RUN_LOG.md` and the match records name files under `work/`, the scratch folder of the run, which is not published.
The baseline is now in `baseline/`, and the source of the 21:53Z opponent in `experiment/interim/entry_2153Z/`.

## Sources

All code, tables, parameters and network weights are original to this project. The techniques are published ones, described
on the Chess Programming Wiki and in public discussions: PVS, null move, late move reductions, static exchange evaluation,
singular extensions, ProbCut, correction history, magic and PEXT bitboards, cycle detection with cuckoo hashing, and
efficiently updated neural networks (Yu Nasu, 2018). Matches use the pentanomial SPRT and tuning uses SPSA (Spall).
