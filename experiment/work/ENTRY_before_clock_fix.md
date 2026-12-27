# Competition entry

**Larkspur 1.0**, file `release/larkspur.exe`. Windows x64, one self-contained file: the network is embedded, and no book, tablebase, library or Python is needed.

| | |
|---|---|
| SHA-256 of `release/larkspur.exe` | `c975a584f24543ed77737c5e07cf847c15ea7555ca2f48fc75aeabb2fbc3f43e` |
| Network, embedded at build time | `nets/larkspur.nnue`, SHA-256 `c5893fd441025122cce8838eac51a382c647169101fcdbd565746976f5143a61` |
| Benchmark signature | `release\larkspur.exe bench 12` ends with 708,847 nodes. With `LARK_CPU=0`, which forces the portable copy, it is 704,301, because the last floating-point layer rounds differently (1 of 4,000 test evaluations differed, by 0.01 pawn) |
| Competition settings | Hash 32, Threads 1, everything else default (Move Overhead 30, Contempt 0). No pondering |
| Launch | `release\larkspur.exe`, then UCI on standard input. It starts from any folder |

Build on Windows (MSYS2 UCRT64 shell with GCC, CMake and Ninja):

```text
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target larkspur
```

A clean build gives the same hash as the released file with GCC 14.2.0. The file contains one copy of the engine for any x86-64 processor and one for AVX2, BMI2 and FMA, and picks the faster one that the processor supports.

## Time record

- Start 2026-12-26T14:22:09Z, deadline 2026-12-27T00:22:09Z.
- Release selected 2026-12-26T23:14:47Z. Last recorded elapsed time 9:07 (23:29Z).
- Interruptions: none that stopped the run. No fallback to an earlier build was needed. Earlier entries were promoted at 16:06Z, 18:50Z, 20:47Z and 21:53Z.

## Checks on this exact file

All on `release/larkspur.exe`, with the same hash before and after:

| Check | Result |
|---|---|
| `python engine_lab.py check release/larkspur.exe --deep --positions 500`, seeds 4049 and 17011 | PASS, both seeds |
| `python search_checks.py release/larkspur.exe` | 6 of 6 |
| `python tests/uci_checks.py release/larkspur.exe` | 0 failures |
| `python engine_lab.py match release/larkspur.exe work/baseline/baseline.exe --pairs 6 --base-ms 2000 --inc-ms 20 --out matches/smoke-01.pgn` | 11 wins, 1 loss, no faults |
| Start from an empty unrelated folder without a user environment | Works, leaves no files |

The test programs of the same clean build:

| Program | Result |
|---|---|
| `tests` (attacks, perft, 60 random games, repetition, exchanges, hash table, limits, drawn rook-pawn endings, basic mates) | 106,086,106 checks, 0 failures |
| `tests_plain` (search without selectivity against brute-force minimax) | 144 checks, 0 failures |
| `test_net` (incremental network against full refresh) | 19,100 comparisons, 0 failures |

On Linux (WSL), GCC and Clang builds of the same source give the same benchmark signature. An AddressSanitizer and UndefinedBehaviorSanitizer build ran the benchmark, `tests quick` and `test_net` without a report.

## Strength measurements

Final matches, played by the released file after it was chosen, on an otherwise idle i7-14700K. Twenty games ran at once, each on its own physical core. Hash was 32 MiB, and the numbers of pairs were fixed in advance. The openings (`matches/openings.epd`, 434 positions from this engine's own varied opening moves) were not used before. Each opening was played twice with colours exchanged.

| Opponent | Time control | Win / draw / loss | Pairs scoring 0 / 0.5 / 1 / 1.5 / 2 | Elo difference, 95% interval from pairs | Faults (this engine and opponent) | Lowest clock | Games |
|---|---|---|---|---|---|---|---|
| First credible player, `work/baseline/baseline.exe` (`5a50c143...`) | 5 s + 50 ms | 193 / 7 / 0 | 0 / 0 / 0 / 7 / 93 | +699.7 [+603.8, +919.6] | 0 and 0 | 193 ms | `matches/final_vs_baseline_5s.pgn` |
| Entry of 21:53Z (`1cb85137...`) | 5 s + 50 ms | 56 / 312 / 32 | 0 / 23 / 131 / 45 / 1 | +20.9 [+6.7, +35.1] | 0 and 0 | 176 ms | `matches/final_vs_avg2_5s.pgn` |
| Entry of 21:53Z | 30 s + 300 ms | 3 / 35 / 2 | 1 / 0 / 16 / 3 / 0 | +8.7 [-36.3, +54.0] | 0 and 0 | 479 ms | `matches/final_vs_avg2_30s.pgn` |

A fault is a crash, an illegal move or a loss on time. The exact commands stand in the first line of the `.txt` file next to each PGN file. Every game was played to its end by the rules of chess, without adjudication.

Largest measured steps on the way (self-play, 95% intervals, fixed nodes unless noted):

| Step | Elo | Games |
|---|---|---|
| Training scores mapped to expected result with scale 200 instead of 400 | +31.0 [+12.0, +50.1] | 900 |
| Deeper network and more data (v2a) | +67.6 [+49.2, +86.5] | 900 |
| 134 attack statistics as extra network inputs (v3w) | +95.3 [+79.1, +111.8] | 1200 |
| First joint tuning of the search constants | +97.3 [+86.5, +108.4] | 2000 |
| Wider last layer and 231M positions (v4) | +60.5 [+45.1, +76.2] | 1200 |
| Longer training without the shallowest labels (v5a) | +30.5 [+16.3, +44.8] | 1200 |
| Short fine-tuning on the newest, better searched positions (ft7) | +23.5 [+9.5, +37.5] | 1200 |
| Tuning rounds 4 and 5, 300 ms + 3 ms counted in nodes | +20.5 [+10.9, +30.1] | 1800 |
| Tuning round 8, same clock | +18.0 [+5.9, +30.1] | 1200 |

These are differences between versions of this engine. No other engine was used, so there is no absolute rating.

## Rejected experiments

- Shallow training labels (100 nodes per move): -23.2 [-38.1, -8.4].
- A larger share of the game result in the training target, 0.6 instead of 0.3: -98.3 [-118.6, -78.6]. The final share is 0.12.
- Contempt 15 against equal opponents: -7.6 [-22.3, +7.0], and no gain against a build 370 Elo weaker. The option stays, with default 0.
- Fifty-move damping in steps of eight plies instead of every ply: -3.3 [-7.0, +0.5] from unbalanced endings.
- Four king buckets and a 1024-wide network: no better loss for the extra cost. Networks taught by an average of earlier ones: no gain in fine-tuning.
- AVX-VNNI, profile-guided optimisation and splitting inputs by attacked state: no gain in speed or loss.

## Known weaknesses and missing evidence

- Only self-play was available. All comparisons are between versions of this engine, so strength against other engines is unknown.
- The tuning used about 90,000 nodes per move, while the 5 s + 50 ms control gives about 300,000. Constants may not be ideal for long time controls, and the 30 s + 300 ms control got only a short check.
- The recent networks are equal within the error of the matches. Their averages were chosen partly by offline measures.
- When several programs compete for one CPU, moves can take longer than planned. The engine then keeps a larger reserve. In a stress test with two games per CPU it lost none of 192 games on time, but heavier overload was not tested.
- The network can misjudge drawn fortresses. Before an exact rule was added it scored some dead-drawn endings (rook pawns with the wrong bishop) at up to +6.7 pawns. Similar cases may remain.
- The copy for processors without AVX2 passes the same tests but searches fewer nodes per second.
