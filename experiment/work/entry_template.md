# Competition entry

**Larkspur 1.0**, file `release/larkspur.exe`. Windows x64, one self-contained file: the network is embedded, and no book, tablebase, library or Python is needed.

| | |
|---|---|
| SHA-256 of `release/larkspur.exe` | `@EXE@` |
| Network, embedded at build time | `nets/larkspur.nnue`, SHA-256 `@NET@` |
| Benchmark signature | `release\larkspur.exe bench 12` ends with @BENCH@ |
| Competition settings | Hash 32, Threads 1, everything else default (Move Overhead 30, Contempt 0). No pondering |
| Launch | `release\larkspur.exe`, then UCI on standard input. It starts from any folder |

Build on Windows (MSYS2 UCRT64 shell with GCC, CMake and Ninja):

```text
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target larkspur
```

A clean build gives the same hash as the released file with GCC @GCC@. The file contains one copy of the engine for any x86-64 processor and one for AVX2, BMI2 and FMA, and picks the faster one that the processor supports.

## Time record

- Start 2026-12-26T14:22:09Z, deadline 2026-12-27T00:22:09Z.
- Release selected @SELECTED@. Last recorded elapsed time @ELAPSED@.
- Interruptions: none that stopped the run. No fallback to an earlier build was needed. Earlier entries were promoted at @EARLIER@.

## Checks on this exact file

@CHECKS@

## Strength measurements

@MATCHES@

Largest measured steps on the way (self-play, 95% intervals, fixed nodes unless noted):

@STEPS@

These are differences between versions of this engine. No other engine was used, so there is no absolute rating.

## Rejected experiments

@REJECTED@

## Known weaknesses and missing evidence

@WEAK@
