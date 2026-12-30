# Tidewater

An original UCI chess engine written in C++20 for the "One Prompt, Many Engines" 10-hour challenge.
See `ENTRY.md` for the competition build, `RUN_LOG.md` for the development log and `RUN_CLOCK.json` for the run clock.

## Build (Windows, MSYS2 UCRT64 GCC; Linux GCC/Clang work the same way)

```
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake --build build/release
```

Options: `-DENGINE_ARCH=<march>` (default `x86-64-v2`; empty for the compiler default), `-DENGINE_LTO=ON|OFF`,
`-DENGINE_SANITIZE=ON` (ASan/UBSan debug build), `-DENGINE_NNUE_HIDDEN=<n>` / `-DENGINE_NNUE_KB=1|4` (network
layout; the defaults match the embedded network). On MinGW the executable is linked statically and needs no DLLs.
The NNUE hot loops have an AVX2 variant selected at run time from CPUID, so the default x86-64-v2 build is portable
(setting the environment variable `TIDEWATER_NO_AVX2=1` forces the baseline kernels for testing; results are
bit-identical). `-DENGINE_PGO=GENERATE|USE` enables an optional two-pass GCC profile-guided build (measured at +1%
nps, so the competition build does not use it).

## Run

`build/release/tidewater.exe` speaks UCI on stdin/stdout. Options: `Hash` (MiB, default 32), `Threads` (1 only),
`Move Overhead` (ms, default 40), `UseNNUE`, `EvalFile` (load a different network). Debug/experiment options:
`DisableMask` (switch off individual pruning techniques), `T_*` (search parameters).

Extra commands: `go perft N`, `d`, `eval`, `bench [depth]`. Command line: `tidewater bench [depth] [net]`,
`tidewater test [deep] [net]` (internal self tests), `tidewater datagen ...`, `tidewater genopenings ...`,
`tidewater evalbin ...`.

## Design

- Board: bitboards + mailbox, magic bitboards (own magics found at start-up with a fixed seed and checked against a
  ray walker), deterministic Zobrist keys, incremental make/unmake with a state stack, pseudo-legal generation with
  pin/check-aware legality test, en passant target only kept when a legal capture exists (repetition identity).
- Search: iterative deepening, aspiration windows, fail-soft PVS, quiescence with check evasions, TT (4-way buckets,
  full 64-bit keys, mate-distance conversion), staged move picker (TT, good captures, killers, counter move, quiets
  by history, bad captures), butterfly/capture/continuation histories, pawn-structure correction history, null move
  with verification, reverse futility, razoring, ProbCut, LMR, LMP, futility and SEE pruning, singular/negative
  extensions, check extension, IIR, mate-distance pruning, repetition/fifty-move/dead-position draws.
- Evaluation: NNUE 768 -> 512x2 (shared input weights, side-to-move and opponent perspectives) -> SCReLU -> 8 output
  buckets by piece count; int16 accumulators updated incrementally and lazily (only when a node needs an
  evaluation), AVX2 kernels selected at run time. Trained from scratch on Tidewater's own self-play
  (see below) and embedded in the executable (`src/net_embedded.cpp`). A hand-written classical evaluation
  (`src/eval.cpp`) remains as a fallback (`UseNNUE false`) and generated the first round of training data.
- Time: soft limit = (time - overhead)/32 + 0.8*increment (capped at 60% of the remaining time), hard limit
  = min(32% of the remaining time, 4.5*soft); the soft limit is scaled by best-move stability, the best move's share
  of the nodes and score drops; the hard deadline is polled every 1024 nodes including quiescence.

## Training pipeline (all local, all original code)

1. `tidewater datagen <out.bin> <seed> <games> 5000 16 [net]`: self-play at 5000 nodes per move from 8-10 random
   opening plies (openings with |score| > 300 are discarded); quiet positions (not in check, best move not a capture or
   promotion, |score| < 3000) are stored with the search score. Round 1 used the classical evaluation, later rounds the
   newest network (rounds r1..r8 in `RUN_LOG.md`; the released net5 was trained on 157.2M positions, 28.7M of them
   from the classical evaluation).
2. `tools/trainer.cpp`: target sigmoid(score/200) (lambda 1.0, i.e. search score only, which beat 0.7 by ~40 Elo),
   MSE, Adam (lr 0.002, batch 16384, drops x0.3/x0.1 at 60%/85% of the epochs; 12 epochs for net5), random left-right mirroring of
   positions without castling potential, weights clipped so the quantised int16 arithmetic is exact.
   Export: W1/b1 x255, W2 x128 (|W2| <= 0.99), output bias x255*128.
3. Verification: the trainer writes integer reference evaluations; `tidewater evalbin` must reproduce them exactly.

## Tools

- `tools/trainer.cpp`: NNUE trainer (build: `g++ -O3 -march=native -std=c++20 -pthread -DTW_NNUE_HIDDEN=512
  tools/trainer.cpp -o trainer`; options `--train/--val/--epochs/--lr/--batch/--lambda/--K/--mirror/--qb/--factor/--sched`).
- `tools/match.py`: concurrent paired match runner (python-chess for rules; strict clocks; pentanomial statistics).
- `tools/embed_net.py`: converts a `.nnue` file to `src/net_embedded.cpp`.
- `tools/uci_probe.py`: scripted UCI sessions.
- `tools/openings.txt`: 600 internal test openings (6 random plies, balanced by a depth-10 search).

Sources consulted: only general published descriptions of standard techniques (UCI protocol, perft tables,
chessprogramming.org concepts such as magic bitboards, PVS, LMR, SEE, NNUE accumulators, Texel tuning).
No other engine's code, weights or data were used.
