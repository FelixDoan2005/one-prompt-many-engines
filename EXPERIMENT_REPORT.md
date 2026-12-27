# Experiment report: Larkspur 1.0

> **Post-experiment documentation.** This report was written on 2026-12-27, after the ten-hour run had ended. It is not part of
> the competition entry. The records made during the run are [ENTRY.md](ENTRY.md), [RUN_LOG.md](RUN_LOG.md),
> [RUN_CLOCK.json](RUN_CLOCK.json) and [matches/](matches/). They are unchanged and take precedence if anything here differs.

Every Elo figure is a difference between two versions of this engine. No other engine was played, so nothing here says how strong
Larkspur is in absolute terms. Brackets hold 95% intervals computed from game pairs. "Measured" means that a log or game file
exists; estimates are marked.

## 1. Summary

| | |
|---|---|
| Task | Build the strongest original C++20 UCI engine possible within ten hours, from one prompt ([ENGINE.md](ENGINE.md)) |
| Model | Claude Opus 5.6, reasoning effort Max (stated by the organiser; the run's own files do not record it) |
| Result | Larkspur 1.0, `release/larkspur.exe` |
| SHA-256 | `5ceacabbf1481da7a796c5a4e7cbaead44b0ef6e17d31dc8752191e0f43b2596` |
| Signature | `bench 12`: 708,847 nodes (AVX2 copy), 704,301 (portable copy) |
| Against the first credible player | 192 wins, 7 draws, 1 loss at 5 s + 50 ms |
| Faults in the final matches | None in 640 games: no crash, illegal move or loss on time |

## 2. Environment

| | |
|---|---|
| Processor | Intel i7-14700K, 8 P-cores and 12 E-cores, 28 threads |
| Memory, graphics | 16 GB RAM, RTX 5060 with 8 GB |
| System | Windows 10 x64; WSL for the Linux checks |
| Engine tools | MSYS2 UCRT64 GCC 14.2.0, CMake 4.4.4, Ninja 1.13.2 |
| Test tools | Python 3.11.9, `chess` 1.11.2 |
| Training only | PyTorch 2.14.1 (CUDA 13.0), NumPy 2.4.6, downloaded during the run |

## 3. Time

| Event | UTC | Elapsed | Evidence |
|---|---|---|---|
| Start | 2026-12-26 14:22:09 | 0:00:00 | `RUN_CLOCK.json` |
| Released file written | 23:37:53 | 9:15:44 | `ENTRY.md`, file time |
| Last match or test result written | 23:55:07 | 9:32:58 | file time of `matches/robust_1s.txt` |
| Last file written | 23:56:21 | 9:34:12 | file time of `README.md` |
| Last log entry | "23:57" | "9:35" | `RUN_LOG.md` |
| Deadline | 2026-12-27 00:22:09 | 10:00:00 | `RUN_CLOCK.json` |

The budget was 36,000 seconds of wall time, with everything counted. About 9 h 34 min of it was used. The moment the model gave
its final answer is not recorded in the repository. No file in the project carried a time after 23:56:21 when the
post-experiment work began.

### Interruptions and deviations

- `ENTRY.md` records no interruption that stopped the run and no fallback to an earlier build.
- **Late engine change.** The version was frozen at 23:14. At 23:33 a stress test showed losses on time with two games per core.
  A clock-rule fix was tested, adopted and released at 23:37, and the final checks and matches were repeated on the new file.
- **Matches stopped early.** Several development matches were ended before their planned length, among them tuning rounds 8, 11
  and 12 and network avg7. Their intervals are not corrected for this and are somewhat too optimistic.
- **Loaded machine.** Most development matches ran beside data generation and tuning. They mostly used fixed node counts, or a
  clock counted in nodes, which load does not affect. The final matches ran on an otherwise idle machine.
- **Void experiments.** A random-seed fault (section 6) invalidated the experiments on sibling positions and data halving made
  before 17:33. They were repeated.

## 4. Engine

### Search

Single-threaded principal variation search with iterative deepening, on bitboards with magic or PEXT move generation:

- aspiration windows, transposition table, internal reductions without a hash move
- null-move pruning with verification, reverse futility pruning, razoring, ProbCut
- late move reductions and pruning, futility pruning, static exchange pruning
- singular extensions with multiple extension steps and negative extensions
- quiet, capture and continuation histories, low-ply history, correction history
- cycle detection with cuckoo hashing, quiescence search with all evasions in check
- a clock that measures time lost to other programs and enlarges its reserve accordingly

`src/params.h` holds 185 tunable constants.

### Evaluation

| Stage | Size |
|---|---|
| Inputs | 768 (piece, colour, square), seen from both sides, mirrored by the own king's side |
| Accumulator | 768 neurons per side, updated incrementally, multiplied in pairs |
| First dense layer | 16 |
| Extra inputs to the second dense layer | 134 attack statistics |
| Second dense layer | 64 |
| Output | 1, with eight weight sets chosen by piece count |

The network file, `nets/larkspur.nnue`, has 1,624,128 bytes and SHA-256
`c5893fd441025122cce8838eac51a382c647169101fcdbd565746976f5143a61`. It is embedded in the executable. Simple rules replace it for a
bare king. The hand-written evaluation of the baseline remains available through the UCI option `UseNNUE`.

## 5. Training

All data came from the engine's own games, with no outside games, engines, tablebases or labels. The first games were
played by the hand-written evaluation. Each stronger network then generated the next data.

**Records** have 32 bytes: position, search score, game result, ply. Games started from random moves, later partly from sampled
sensible openings. The label is the score of a search with a soft limit of 300 to 2,000 nodes.

| Set | Records | Note |
|---|---|---|
| `u` | 64,437,204 | Generations 0 to 3 after removing duplicates |
| `g4` | 35,690,645 | |
| `g4a` | 14,599,505 | Includes sibling positions |
| `g5` | 106,120,551 | |
| `g6` | 50,224,951 | 300-node labels |
| `g7` | 51,437,169 | 500-node labels, 75% natural openings |
| `g8` | 37,805,646 | 500-node labels |
| `g9` | 3,880,619 | 1,000 to 2,000-node labels |
| **Total** | **364,196,290** | 11.65 GB |

The trainer used 354,775,040 of these for the last base networks. The rest was held out: the end of every file served for
validation, with a gap longer than any game. Separate validation sets had deeper labels: `vdeep` (132,590 positions),
`vnat` (109,972) and `vbest` (53,740).

**Target.** 88% search score and 12% game result, mapped to expected score with scale 200. The loss exponent was 2.5 at first and
2.0 to 2.2 in the last networks.

**Final network.** It is an average of networks, not one training run:

```text
v4 -> v5a -> k1 -> k2 -> k3 -> k4     base networks, k2 to k4 on all 354.8M positions
one short pass over g7, g8, g9 from a base network -> ft13a, ft14b, ft17b, ft19b, ft19c
avg5  = mean(k4, k3, ft13a, ft14b, ft17b)
ft20a = one short pass from avg5
avg7  = mean(avg5, ft20a, ft19b, ft19c)   = nets/larkspur.nnue
```

The settings of each network are in `experiment/work/nets/*.json`. In a `.json` file of an average, all fields except
`average_of` are copied from one member.

**Constants.** Twelve rounds of SPSA self-play tuned up to 188 values together. The results were adopted after round 1 and after
rounds 4+5, 8 and 9 to 11.

## 6. Timeline

| UTC | Elapsed | Milestone |
|---|---|---|
| 14:41 | 0:19 | Rules, search, UCI and hand-written evaluation pass the public checks. Baseline frozen |
| 14:50 | 0:28 | First network beats the baseline: +46.3 [+15, +78] |
| 14:58 | 0:36 | First interim entry, run-time choice of instruction set |
| 15:54 | 1:32 | Deeper network becomes the main design |
| 16:03 | 1:41 | Joint check of all single search changes shows no gain. Joint tuning replaces them |
| 16:06 | 1:44 | Interim entry with network v2a |
| 17:33 | 3:11 | Seed fault found: only 64.4M of 199M positions were unique. Fixed, data deduplicated |
| 17:50 | 3:28 | 134 attack statistics as network inputs: +95.3 |
| 18:50 | 4:28 | Interim entry with network v4 and the first tuned constants |
| 20:47 | 6:25 | Interim entry ft10s |
| 21:09 | 6:47 | Clock stress test finds losses on time under overload. Reserve added by 21:21 |
| 21:53 | 7:31 | Interim entry avg2, later the opponent in the final matches |
| 22:21 | 7:59 | Fault in endings against a bare king found and corrected |
| 23:07 | 8:45 | Interim entry with the final network and constants |
| 23:14 | 8:52 | Version frozen, clean build |
| 23:37 | 9:15 | Clock fix released, all final checks and matches repeated |
| 23:57 | 9:35 | Submission complete |

## 7. Experiments

Games were played at equal nodes unless noted. The full record is in `RUN_LOG.md`, `experiment/work/matches.log`,
`experiment/work/m/` and `experiment/work/abl*.log`.

### Successful

| Change | Elo difference | Games |
|---|---|---|
| Score scale 200 instead of 400 | +31.0 [+12.0, +50.1] | 900 |
| Result weight 0.12 instead of 0.30 | +27.9 [+10.4, +45.5] | 900 |
| Deep 768 network and more data (v2a) | +67.6 [+49.2, +86.5] | 900 |
| 134 attack statistics (v3w) | +95.3 [+79.1, +111.8] | 1,200 |
| Tuning round 1 | +97.3 [+86.5, +108.4] | 2,000 |
| Last layer 64, 231M positions (v4) | +60.5 [+45.1, +76.2] | 1,200 |
| Longer training without 100-node labels (v5a) | +30.5 [+16.3, +44.8] | 1,200 |
| Fine-tuning on the newest data (ft7) | +23.5 [+9.5, +37.5] | 1,200 |
| Tuning rounds 4 and 5, clock counted in nodes | +20.5 [+10.9, +30.1] | 1,800 |
| Tuning round 8, same clock, stopped early | +18.0 [+5.9, +30.1] | 1,200 |
| Network average avg5 | +14.5 [+4.8, +24.2] | 2,400 |
| Tuning rounds 9 to 11, same clock, stopped early | +22.6 [+12.7, +32.6] | 1,600 |

These steps had different opponents and conditions, so their sum is not a measure of total progress.

Changes judged by other measurements:

- Skylake scheduling for the AVX2 copy: 2.8% faster. Several later speed changes: 3 to 5% on P-cores, 8% on E-cores.
- Bare-king endings at 5,000 nodes per move: bishop and knight won 20 of 20 (2 before), queen against rook 16 of 16 (14 before).
- Clock reserve: in the final overload test (192 games) the fixed build lost none on time, the build before it lost 2.

### Unsuccessful

| Change | Elo difference | Games |
|---|---|---|
| Result weight 0.6 instead of 0.3 | -98.3 [-118.6, -78.6] | 900 |
| 100-node instead of 300-node labels, 46M positions | -48.3 [-61.6, -35.2] | 1,600 |
| Four king buckets | -32.5 [-51.0, -14.3] | 900 |
| Adding 163M positions with 100-node labels (v5b) | -23.2 [-38.1, -8.4] | 1,200 |

Also rejected: inputs split by attacked state (higher loss), a 1024-wide deep network (no lower loss), profile-guided optimisation
(no faster).

### Inconclusive

| Change | Elo difference | Games | Decision |
|---|---|---|---|
| All single search changes to 15:58 together | +1.2 [-10.4, +12.9] | 2,000 | Kept; method changed to joint tuning |
| 2,000 instead of 1,000 nodes per label | +13.5 [-5.2, +32.4] | 900 | Fewer nodes and more positions chosen |
| Smoothed future scores, repeated | +0.3 [-11.8, +12.4] | 2,000 | Dropped |
| Loss exponent 2.0 (ft14b) | +8.3 [-3.8, +20.3] | 1,600 | Used as a member of averages |
| Loss exponent 1.6 (ft15a) | +1.7 [-10.3, +13.8] | 1,600 | Dropped |
| Contempt 15 | -7.6 [-22.3, +7.0] | 1,000 | Default stays 0 |
| Damping by fifty-move counter in steps | -2.3 [-5.6, +1.1] | 2,000 | Dropped |
| Final network avg7 against avg5 | +4.3 [-7.4, +16.1] | 1,600 | **Adopted**, also on held-out agreement |
| Tuning round 12 | +3.9 [-6.0, +13.8] | 1,600 | Dropped, as decided beforehand |
| Last clock fix, under overload | -12.7 [-40.4, +14.9] | 192 | **Adopted** for safety on the clock |

The joint check at 16:03 is a useful warning. Single tests of 900 games had suggested gains of 10 to 25 Elo each, and together
they showed none. With an error of about 18 Elo per test, picking the best results mostly picked noise.

## 8. Performance

| Measurement | Result |
|---|---|
| `bench 12`, AVX2 copy, idle machine (23:14) | 1.89M nodes/s |
| `bench 12`, portable copy | 1.19M nodes/s |
| Share of time in the network (20:07 profile) | 48.7% |
| Cutoffs on the first move (19:01, `bench 15`) | 82.9% |
| Nodes per move at 5 s + 50 ms | about 300,000 (estimate from 1.65M nodes/s) |

## 9. Match results

The released file, 20 games at once on separate physical cores, 32 MiB hash, one thread. The openings had not been used before,
each was played with both colours, and nothing was adjudicated. Numbers of pairs were fixed beforehand.

| Opponent | Time control | Win / draw / loss | Pairs scoring 0 / 0.5 / 1 / 1.5 / 2 | Elo difference | Lowest clock |
|---|---|---|---|---|---|
| Baseline | 5 s + 50 ms | 192 / 7 / 1 | 0 / 0 / 1 / 7 / 92 | +655.2 [+560.7, +864.3] | 179 ms |
| Entry of 21:53 | 5 s + 50 ms | 103 / 204 / 93 | 5 / 35 / 109 / 47 / 4 | +8.7 [-9.8, +27.2] | 176 ms |
| Entry of 21:53 | 30 s + 300 ms | 9 / 25 / 6 | 0 / 3 / 11 / 6 / 0 | +26.1 [-23.8, +77.1] | 479 ms |

What these matches show:

- The final engine is far stronger than the first credible player. At a score this one-sided the size of the gap is poorly
  determined, which the wide interval reflects.
- They do **not** show that it is stronger than the entry of 21:53. Both intervals include zero.

The build of 23:14, which differs only in the clock rule, had played the same matches from other openings: 193 / 7 / 0 against the
baseline (+699.7 [+603.8, +919.6]), 56 / 312 / 32 against the entry of 21:53 (+20.9 [+6.7, +35.1]) and 3 / 35 / 2 at the longer control
(+8.7 [-36.3, +54.0]). Those games are in `matches/before_clock_fix/`.

## 10. Correctness and robustness

On the released file, during the run:

| Check | Result |
|---|---|
| `engine_lab.py check --deep --positions 500`, seeds 4049 and 17011 | Pass |
| `search_checks.py` | 6 of 6 |
| `tests/uci_checks.py` | 0 failures |
| `tests` | 106,086,106 checks, 0 failures |
| `tests_plain` (against brute-force minimax) | 144 checks, 0 failures |
| `test_net` (incremental against full refresh) | 19,100 comparisons, 0 failures |
| Linux GCC and Clang builds | Same signature |
| AddressSanitizer and UndefinedBehaviorSanitizer | No report |
| Against itself, 28 games at once on 28 threads, 5 s + 50 ms | 168 games, no fault, lowest clock 23 ms |
| Against itself, 1 s + 10 ms | 200 games, no fault, lowest clock 26 ms |
| Portable copy against itself, 5 s + 50 ms | 32 games, no fault |

### Verification after the run (2026-12-27)

No engine file was changed, and no games between versions were played.

- The released file has the recorded hash and both recorded signatures.
- A clean build from a copy of the published files, without `work/`, is byte-identical to the released file.
- The Windows checks above, except the matches, were repeated and passed. `test_net` against the trainer's own outputs: mean
  difference 0.70 centipawns over 4,096 positions.
- The interim builds of 21:53, 23:07 and 23:14 also rebuild to their recorded hashes.
- The baseline rebuilds exactly, apart from its link time stamp and checksum. Its command had to be reconstructed
  ([baseline/BUILD.md](baseline/BUILD.md)).
- The three supplied files are identical to the versions committed before the run.

## 11. Known weaknesses

- Strength against other engines is unknown. All tuning and matches were self-play, which can favour changes that only help
  against close relatives.
- Constants were tuned at up to about 87,000 nodes per move, below the roughly 300,000 of the main time control. The longer control
  had only 40 games.
- One unexpected pause of more than about 240 ms with a low clock can still lose a game.
- In very fast games the engine can lose to far weaker versions. The build of 23:14 lost one of 12 smoke games to the baseline.
- The network can misjudge drawn fortresses.
- Processors without AVX2, BMI2 and FMA run the slower portable copy.

## 12. Reproducibility

| Item | Status |
|---|---|
| Released executable | Byte-identical with GCC 14.2.0 on Windows |
| Signature | Same on Windows, and with GCC and Clang on Linux |
| Final network file | Published, with its training checkpoint |
| Averaging of the final network | Repeatable from the member checkpoints, which are kept offline |
| Training from the original data | **No longer possible.** The 11.65 GB of raw data were deleted after the run |
| Training from new data | Possible with `tools/datagen.cpp`, `tools/train.py` and the recorded settings, with a different result |

What was lost with the raw data: the base networks and fine-tuning passes cannot be retrained on the same positions, training
losses cannot be recomputed, and the label experiments cannot be repeated on the same data. The data cannot be regenerated exactly,
because generation ran for fixed times on several threads. Hashes of every deleted file are in `experiment/manifests/`. The deeper
validation sets are kept offline, so the held-out losses can still be computed.

Some data had already been removed during the run: the generations merged into `u`, and the rejected 100-node set. The early networks
up to v3a and network v5b were therefore not reproducible even before the clean-up.

### Small inconsistencies in the records

- `ENTRY.md` gives the last elapsed time as 9:33 at 23:56; that minute is 9:34.
- For tuning rounds 6 and 9, `RUN_LOG.md` gives 1,400 and 1,200 pairs; the tuning logs end at 1,600 and 1,400.
- `ENTRY.md` and `RUN_LOG.md` name files under `work/`. [experiment/README.md](experiment/README.md) and `README.md` say where
  they are now.
