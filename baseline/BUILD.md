# Frozen baseline

The first credible player of the experiment, frozen on 2026-12-26 at 14:41 UTC (0:19 elapsed): the Larkspur search with a
hand-written evaluation and no neural network. During the run it lived in `work/baseline/`, which is the path that `ENTRY.md`,
`RUN_LOG.md` and the match records use.

| | |
|---|---|
| File | `baseline.exe` (Windows x64, needs AVX2 and BMI2, no other files) |
| SHA-256 | `5a50c143bea20342c0b5f2a622bcf21111378a3c4f61333bb2949eff319adae0` |
| Signature | `baseline.exe bench` ends with 1,202,914 nodes |
| Source | `src/`, unchanged since the freeze |

## Build

In an MSYS2 UCRT64 shell with GCC 14.2.0, from this folder:

```text
g++ -std=c++20 -O3 -march=native -DLARK_PEXT -DNDEBUG -static main_dev.cpp -o rebuilt.exe
```

## What was reconstructed after the experiment

The run did not save the baseline's build command or its two-line entry file. Both were recovered afterwards. `main_dev.cpp` is
the development entry file kept from the run, with its include path adjusted to this folder. The command was found by trying
flag sets and comparing the results. On the original machine (i7-14700K) it reproduces `baseline.exe` exactly, except for the
link time stamp and the checksum derived from it.

`-march=native` depends on the processor. On another one, `-march=x86-64-v3` without `-DLARK_PEXT` gives different bytes and the
same signature.
