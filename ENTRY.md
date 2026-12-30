# Competition entry

**Status: FINAL release. Selected at 07:56 elapsed (20:34:39Z) and promoted at 08:13 elapsed (20:51Z) after the checks below passed on this exact executable.**

| Item | Value |
|---|---|
| Engine | Tidewater 2.0 (`id name Tidewater 2.0`), NNUE evaluation |
| Executable | `build/final/tidewater.exe` (single static Windows x64 executable, no DLLs, no files needed at run time) |
| SHA-256 | `515efb6d6f5a5f0c853bf9a2ad66595675aa3996a8f6d2be90d4a8a06e6e8a37` |
| Required assets | none: the network is compiled in (`src/net_embedded.cpp`, generated from net5 by `tools/embed_net.py`; net5 sha256 `7bd2b9b157f5e65a6b86be9012653459d0e747e64fd70c3dc6349f2ae85fa4c2`, 768->512x2 SCReLU, 8 output buckets). Nothing under `work/` is used. |
| Build (Windows) | MSYS2 UCRT64 g++ 14.2, CMake, Ninja: `cmake -S . -B build/final -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++` then `cmake --build build/final`. Defaults: `-march=x86-64-v2` with AVX2 kernels picked at run time by CPUID, LTO, static linking, `ENGINE_NNUE_HIDDEN=512` (matches the embedded net). No Python needed to build or run. |
| Launch | run `build/final/tidewater.exe` with no arguments; UCI on stdin/stdout; works from any working directory |
| Competition settings | Hash 32, Threads 1 (the only value supported), Move Overhead 40 ms (default), pondering off |
| Bench signature | `tidewater bench 13`: 1188665 nodes, signature 59c2671aff35f6c0 (identical from the WSL Ubuntu g++ build; bench 8: 73128 nodes, de55aff9259c45ba). A rebuild with the commands above reproduces this signature; its SHA-256 differs because the linker writes a timestamp into the PE header. |

## Run clock
- Start 2026-12-30T12:38:32Z, deadline 2026-12-30T22:38:32Z (`RUN_CLOCK.json`).
- Release selection: 20:34:39Z (07:56:07 elapsed); verified and promoted: 20:51Z (08:13 elapsed).
- Last recorded elapsed time: 08:14:27 at 20:52:59Z, when the submission was complete and no jobs were running.
- Interruptions: none. One context compaction (the clock was re-checked and the same run continued). No fallback to an earlier build was needed. Two smoke matches on a fully loaded host (RC1, first RC4 attempt) were aborted because the frozen *baseline* overran its clock; both re-ran cleanly on a quiet host.

## Public checks on this executable (quiet host)
- `python engine_lab.py check build/final/tidewater.exe --deep --positions 500`: all PASS (perft 1-4, special positions, 500 random positions, UCI readiness/interruption).
- Same with `--seed 17011`: all PASS.
- `python search_checks.py build/final/tidewater.exe`: 0 failures in 6 public search cases.
- `python engine_lab.py match build/final/tidewater.exe baseline/tidewater-baseline.exe --pairs 6 --base-ms 2000 --inc-ms 20 --out work/smoke-final.pgn`: 10/2/0, no faults.
- `tidewater test deep` (perft suite, rules, 400 random games, NNUE incremental/lazy/symmetry): PASS. `TIDEWATER_NO_AVX2=1` (baseline kernels): same bench signature.
- WSL Ubuntu g++ 13.3 ASan+UBSan Debug build of this tree: `tidewater test` PASS, bench 8 identical to Windows, UCI session (new game, depth/movetime/clock searches, `go perft 4` = 197281, `go infinite` + `stop`, `isready`) with no sanitizer report. Linux -O3 build: same bench 13 signature.
- Start-up from an unrelated working directory (`C:\`): `id name Tidewater 2.0`, `readyok`, embedded net with AVX2, legal `bestmove`.

## Timed games with this executable (`tools/match.py`, Hash 32, 1 thread each, paired colours, openings from `tools/openings_final.txt`, generated fresh for these matches)
- 5+0.05 vs the frozen baseline (`baseline/tidewater-baseline.exe`, first credible player): 100 pairs, **+502.6 [+434.2, +609.4]**, 179/21/0, 0 faults, lowest remaining clock 146 ms.
- 5+0.05 vs RC4 (previous best, net4): 150 pairs, **+8.1 [-15.9, +32.2]**, 64/179/57, 0 faults.
- 30+0.3 vs RC4: 30 pairs, +17.4 [-35.3, +70.9], 15/33/12, 0 faults, longest think 5.29 s, lowest remaining clock 678 ms.

## Measured changes from the first credible player (frozen baseline, classical evaluation, 00:27 elapsed)
Each step was measured against the step before it (Elo with 95% interval; "20k nodes" = fixed 20,000 nodes per move,
paired openings from `tools/openings.txt`; real time controls with Hash 32 and Move Overhead 40).
| Step | Result |
|---|---|
| First NNUE (768->256, 12.9M classical self-play positions) vs classical eval, same binary | +98.7 [+64.9, +134.4] (20k nodes) |
| Target = search score only (lambda 1.0) vs 0.7 | +41.9 [+12.2, +72.2] (20k nodes) |
| net1a: 28.7M classical self-play positions | +92.5 [+64.6, +121.6] (20k nodes) |
| Time management: soft limit divisor 32 vs 26 | +19.1 [-9.1, +47.6] (5+0.05) |
| net1m: random left-right mirroring augmentation | +5.8 [-22.4, +34.1] (20k nodes) |
| **RC2 (net1m) vs the frozen baseline** | **+304.8 [+261.4, +357.4]** (5+0.05, 200 games) |
| net2: 57.7M positions incl. NNUE self-play | +116.5 [+94.6, +139.4] (20k nodes) |
| Hidden layer 512 vs 256 on equal data | +46.6 [+26.0, +67.6] (20k nodes) |
| net3 (512, 79.4M) vs net2 (256) | +52.5 [+29.0, +76.5] (5+0.05, 300 games) |
| RC3 vs RC2 | +179.5 [+110.8, +264.2] (30+0.3, 40 games) |
| net4 (121.9M) vs net3 | +36.0 [+14.0, +58.4] (5+0.05, 300 games) |
| net5 (157.2M, 12 epochs) vs net4 | +10.4 [-10.3, +31.2] (5+0.05, 400 games) |
| **Final build vs RC4** (executables, fresh openings) | **+8.1 [-15.9, +32.2]** (5+0.05, 300 games); +17.4 [-35.3, +70.9] (30+0.3, 60 games) |
| **Final build vs the frozen baseline** (fresh openings) | **+502.6 [+434.2, +609.4]** (5+0.05, 200 games, 179/21/0) |

## Experiments rejected
- 4 king buckets + horizontal mirroring (with and without a factoriser): -59.6 [-94.5, -26.0] at 12.9M positions and higher validation loss at 28.7M (overfits at this data size).
- Hidden layer 512 on 12.9M positions: -22.0 (adopted later, once 57.7M positions existed).
- WDL blend lambda 0.7 instead of score-only targets: -41.9.
- Time management: soft divisor 20 (-24.4), 40 (+10.4 vs 26, below 32), increment share 100% (-38.4, 5 time forfeits), hard multiplier 3.0 (-13.9), hard cap 22% (-15.6).
- Search parameter screen at 20k nodes, 300 pairs each: RFP margin 60/100, null-move base 3, LMR divisor 190/250, futility 80, singular margin 12/20 (+15.1 then -23.2 on fresh openings), history pruning 1500/4000: all within noise, defaults kept.
- Trainer: cosine learning-rate decay (validation +0.9% worse than step drops), batch 8192 (no gain), 8 instead of 12 epochs (worse).
- GCC profile-guided optimisation: +1.1% nps (within noise) and non-reproducible executables; not used.

## Known weaknesses
- Single-threaded search only (Threads = 1); no opening book or tablebases (by the rules), so endgames rely on the network, search and a small mop-up rule.
- The network learned only from Tidewater's own self-play at 5000 nodes per move with score-only targets; the last round gave a smaller gain (validation loss -0.6%, about +9 Elo) than earlier rounds.
- Time management was tuned at 5+0.05 only. 30+0.3 has 100 games in total (RC3 vs RC2, final vs RC4), all without forfeits.
- Move Overhead 40 ms suits a local referee; a slow interface needs a larger value.

## Missing evidence
- The final build's edge over RC4 is not statistically significant (700 games pooled across net5-vs-net4 and final-vs-RC4: about +9 Elo). net5 was chosen by a rule fixed before the match: more and newer data, lower validation loss, and no clearly negative result.
- All Elo figures come from games between Tidewater builds. They are not ratings, and the 94.8% score against the baseline makes that estimate imprecise.
- Not tested on a CPU without AVX2 (the baseline kernel path was checked with the `TIDEWATER_NO_AVX2` hook). Timed games ran only on Windows 10 (i7-14700K); Linux builds were checked for bench equality only.

## Fallback builds (kept, verified earlier)
- RC4: `build/rc4/tidewater.exe`, sha256 3461308b039651751bf77099630176396c6268681e9b2ef3e7aef7c51d29633b, net4, bench 13 signature 9c2182e2937615b8 (public checks PASS, smoke 11/1/0).
- RC3: `build/rc3/tidewater.exe`, sha256 85e4e9abffeb831713a1b74f344a6ab1a4215dad77ab4e53ab5e18aac889ec85, net3, bench 13 signature 6caca82258096f31.
- Frozen baseline (classical evaluation): `baseline/tidewater-baseline.exe` (source snapshot in `baseline/src`).
