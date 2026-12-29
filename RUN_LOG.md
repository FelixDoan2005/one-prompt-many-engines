# Run log

Clock: see RUN_CLOCK.json. Start 2026-12-28T13:56:29Z, deadline 23:56:29Z (36,000 s).

## Host
i7-14700K (8P+12E, 28 threads), 15.8 GB RAM, RTX 5060 8 GB, C: 96 GB free, Windows 10.
GCC 14.2.0 (MSYS2 UCRT64), CMake 4.4.4, Ninja, Python 3.11 with chess 1.11.2.
No match runner or PyTorch preinstalled. PyTorch 2.11+cu128 goes into the ignored venv work/venv.

## Plan (UTC milestones)
- 14:15 clock, inspection, plan.
- 15:40 engine core, search, classical eval, UCI, public checks pass. Freeze baseline (classical).
- 15:45 start self-play data with the classical player; NNUE inference + GPU trainer.
- 16:45 first own-data NNUE tested against baseline. Keep the winner.
- 16:45-21:30 iterate: self-play with best net, retrain, search experiments (paired SPRT).
- 22:00 final net selection, time-control checks. Stop experiments.
- 22:30 freeze features, PGO release build, public checks, ASan/UBSan, smoke matches.
- 23:40 submission complete. Reserve until 23:56.

Fallback: the last verified release binary is always kept in work/releases/.

## Log

### 14:00-14:45 (engine core)
Rules, search, classical eval, UCI, tests. Public checks and engine_lab perft/special/random/UCI pass.
Baseline frozen in releases/baseline (bench 12: 549383 nodes, signature 4b1753074705705b).
After baseline: upcoming-repetition detection (cuckoo), tunable params header, safer time management
(overhead 30 ms, soft = avail/24 + 0.66 inc, hard <= 30% of avail).

### 14:16-14:49 gen0 data (classical eval self-play)
`work/bin/datagen0.exe datagen --threads 26 --nodes 5000 --seed 1 --out work/data/gen0`
6,425,777 quiet positions from 73,352 games (W/D/L for Black/draw/White 26679/20374/26299).

### NNUE pipeline and first nets (HL 256, 4 king buckets, 768x4 -> 256x2 -> 8 outputs)
tools/verify_net.py: engine eval matches NumPy reference on 300/300 positions.
Fixed-node (10k) matches vs classical engine, python-chess referee, random balanced openings:

| net | data | lambda (result weight) | pairs | W/D/L | Elo [95%] |
|---|---|---|---|---|---|
| net1 | 3.3M | 0.40 | 120 | 48/34/158 | -172 [-221,-129] |
| expB | 4.0M | 0.15 | 100 | 87/40/73 | +24 [-18,+68] |
| exp_w0.25 | 5.4M | 0.25 | 100 | 93/18/89 | +7 [-37,+51] |
| exp_w0.0 | 5.4M | 0.00 | 100 | 121/39/40 | +149 [+109,+194] |

Decision: train on the search score only (lambda 0) while data is small. exp_w0.0 = gen1 net.
Note: fixed nodes hides the NNUE speed cost (2.2M vs 3.3M nps).

### 14:50 gen1 data (NNUE gen1 self-play, PGO build)
`work/bin/datagen1.exe datagen --threads 22 --nodes 5000 --seed 2 --out work/data/gen1` (stop file work/data/gen1.stop).
About 3200 positions/s.

### 14:52-15:25 tooling, endgames, architecture
- Search constants moved into a per-searcher SearchParams struct (src/params.inc); bench unchanged.
- New src/arena.cpp (tune builds only): in-process paired matches and SPSA on fixed nodes,
  both players of a game on one thread.
- Lone-king endgames (no pawns, mating material vs bare king) get a mop-up evaluation:
  KRK/KQK/KBBK/KBNK engine-vs-engine 16/16 converted at 100k nodes (work/mopup_test.py).
  Full-width mode for <=5 men now only to depth 6: at depth 8 it consumed the node budget in KRK.
  Public search checks 6/6 and unit tests (168257 checks) pass.
- FEN with more than 16 men a side is rejected (would overflow fixed buffers). Default Hash now 32.
- SPSA run1 (6 threads, r_end 0.002) stopped after ~1000 iterations; run2 with r_end 0.008 running.
- gen1 stopped at 5,192,623 positions (59,472 games).

Architecture on gen0+gen1 (12 epochs, lambda 0, held-out gen1 games), loss |p-t|^2.5:
HL256/4kb 0.000624, HL256/7kb 0.000562, HL512/4kb 0.000502, HL768/4kb 0.000432.
Speed (bench nps, loaded machine): HL768 only about 15-20% slower than HL256.
net2a (HL512, 7 king buckets, gen0+gen1 10.5M, 24 epochs): val 0.000311.
Match net2a vs gen1 engine at 5000 nodes: 58/20/42, Elo +47 [-16,+112] over 60 pairs -> new data net.

### 15:26 gen2 data
`work/bin/datagen2.exe datagen --threads 22 --nodes 5000 --seed 3 --out work/data/gen2`

### 15:30-16:17 training recipe, tests
- ASan+UBSan build (WSL GCC 13, HL512 net2a): unit tests, bench 9, UCI session and 45 s datagen clean.
- Reference search test added: with selectivity off the engine matches an independent negamax on
  30 position/depth pairs. 168317 checks, 0 failures.
- Magic numbers are now embedded (found by the engine's own seeded search): startup ~300 -> ~50 ms.
- gprof: NNUE forward ~1% of search, update+refresh ~25%, move ordering/generation ~30%.
- Training recipe on gen0+gen1 (HL512/7kb), arena at 5-8k nodes:
  lambda 0.15 vs 0: -78 Elo (600 games). 40 vs 20 epochs: -40/-41 Elo (500+500 games) despite lower
  held-out loss. MSE vs |p-t|^2.5: +31/+28 Elo (500+500). MSE 40 vs 20 epochs: -53 Elo.
  Output scales nearly equal (slope 0.96), so the differences are not a scale effect.
  -> squared error, lambda 0, about 20 epochs. Sweeping fewer epochs / weight decay / exponent 1.5.

### 16:17-16:40 SPSA run2 and training sweep
- SPSA run2 (8,800 iterations, 10k nodes, 6 threads, ~80 min) on top of run1.
  Tuned (tail average) vs previous defaults, HL512 build: +93 [+72,+115] at 10k nodes (712 games),
  +73 [+35,+112] at 40k nodes (160 games). Adopted (65 constants; RfpImproving set to the tuned RfpMargin).
  Unit, reference-search and public search checks pass afterwards.
- Net recipe (arena, same data, HL512/7kb): 10 vs 20 epochs +22; 6 vs 10 +13 (ns); weight decay 0.2 vs
  0.005 +48 [+25,+71]; 0.05 +6 (ns); loss exponent 1.5 vs 2.0 +31 [+7,+54].
  -> exponent 1.5, weight decay 0.2, ~10 epochs.
- Training net3 (HL768 and HL512) on gen0+gen1+gen2.

### 16:40-17:05 net3, gen3, fallback promotion
- gen2 finished: 11,008,951 positions (HL512 net2a). Totals: gen0 6.4M, gen1 5.2M, gen2 11.0M.
- net3 = all data, lambda 0, loss exponent 1.5, weight decay 0.2, 10 epochs.
  net3 HL512 vs net2a: +155 [+125,+187] (388 games, 8k nodes). HL768 vs HL512 at 8k nodes:
  -18 [-50,+13] (300 games) and slower -> stay with 512. Recipe combo vs weight decay only: +27 (ns);
  exponent 1.2 + weight decay 0.5: -9 (ns).
- gen3: `work/bin/datagen3.exe datagen --threads 21 --seed 4 --out work/data/gen3` (net3 + tuned search, PGO).
- SPSA run3: all constants including new switches, 16k nodes, 6 threads (work/tune/run3).
- Promoted fallback releases/fallback-net3 (public checks pass; 3s+50ms vs baseline 26/4/2).

### 17:05-17:20 recipe sweep, label scale finding, small fixes
- Sweep3 (HL512, p1.5, wd0.2, gen0-2): EMA(0.999) vs raw weights -3.5 [-26,+19] (600 games, 8k): no effect.
  Same recipe retrained vs net3_512: +21 [+1,+42] (600 games) = seed/run noise level.
- Finding: game results follow sigmoid(score/150), not /400 (stm score +250 -> mean result 0.85,
  3.0M gen2 positions). Mixing results into a /400 target inflated evaluations, which explains the
  large losses seen with lambda > 0. Sweep4 retrains with scale 150/200 and lambda 0/0.3/0.5.
- Code: capture futility no longer prunes queen promotions; MoveList ignores moves past 256 (only
  possible with impossible material FENs); prior-move history bonuses now use the threat bits of the
  position the move was made in; LmrInCheck parameter added (0 = off). 168317 checks, search_checks 6/6.

### 17:20-17:50 label mixing, data growth, fourth-generation data
Arena = work/build-tune512 `arena`, 300 pairs (600 games) at 8k nodes, fresh openings per seed.
- 13 vs 7 king buckets (22.6M): -13 [-33,+7] although validation loss was lower -> keep 7.
- lambda 0.3 with scale-150 targets: -61 [-86,-38]; lambda 0.1 at scale 400: -9 [-29,+11];
  scale 150 with lambda 0: -6 [-28,+15]; scale 300: -2 [-24,+19]. -> lambda 0, scale 400 stays.
  (The result labels, not the sigmoid scale, cause the loss; ~250k games are too few outcomes.)
- All data including gen3 (26.2M) vs 22.6M: +37 [+16,+57] -> net4a. Without gen0: -7.5 [-29,+14]
  -> gen0 stays. gen3 totals 4,866,807 positions.
- gen4: `work/bin/datagen4.exe datagen --threads 21 --nodes 5000 --seconds 20000 --seed 5 --hash 8
  --out work/data/gen4` (net4a, PGO, current search).
- Running: sweep6 (weight decay 0.4/0.1, learning rate 2e-3) on gen0-2 + gen3 snapshot; SPSA run3.

### 17:50-18:00 portability checks
- `-DQUILLON_ARCH=portable` (net4a) and x86-64-v3 PGO: identical bench 12 (491,994 nodes,
  76c5a1f07c4b5ab7); portable ~40% slower.
- WSL Ubuntu, `work/linux_build.sh`: g++ 13.3 and clang++ 18.1.3 Release builds, both bench 12
  76c5a1f07c4b5ab7 and 168317 unit checks, 0 failures (one unused-field warning under Clang, fixed).
- Sweep6 (27M, arena 600 games vs identical-recipe base): weight decay 0.4: +2 [-20,+25].
- Sweep6 also: weight decay 0.1: -23 [-45,-2]; learning rate 2e-3: -2 [-24,+20]. Recipe unchanged.

### 18:00-18:10 rejected: layer-stack output (2x512 -> 16 -> 32 -> 1, int8 + float)
Implemented in engine, trainer and verifier (400-position check matched). Same data as the sweep6
base: validation loss 0.0057 vs 0.0066, but -16 [-39,+6] at 8k nodes and ~20% slower (AVX-VNNI did
not help, the four-wide loop was latency bound). Removed from the sources.

### 18:10-18:35 ordering features, time-use check
Arena, 1,200 games at 8k nodes, net4a, fresh openings per seed:
- Quiet-move bonus for attacking a more valuable piece (OrderThreat 6000): +8.7 [-6,+24]; kept at
  5000 as an SPSA start value. Ordering weights and RfpWorsening are now tunable constants.
- History bonus for a capture after an all-fail-low node: -7.2 [-22,+8] -> removed.
- Time use in a 5 s + 50 ms self game: moves 1-10 averaged 276 ms (max 910), ~1 s left after move 20.
  Testing TmSoftDiv 32 vs 24 on real clocks (3 s + 30 ms, 600 pairs).

### 18:35-18:45 robustness
- New unit test: classical and network evaluation are identical for colour-mirrored positions over
  2,000+ random-game positions. 173,040 checks, 0 failures.
- New `tools/uci_stress.py`: 200 go infinite/stop cycles (with isready during search), tiny, zero and
  negative clocks, movetime, clock budgets, node limits, searchmoves, bad FEN/moves, quit and EOF
  during search: 0 failures (net4a PGO build, machine loaded).
- Diagnostic (instrumented copy, bench 14, net4a): 87.1% of beta cutoffs on the first move; 5.0% of
  reduced searches and 4.0% of PV zero-window searches re-searched.

### 18:50 sanitizers
- WSL GCC 13 ASan+UBSan of the current sources (net4a): 173,040 unit checks, bench 9, UCI session
  (timed, depth, infinite/stop, movetime) and 45 s datagen with 4 threads: no reports.

### 19:00-19:10 final recipe checks (gen0-3 + 5.2M gen4 = 32.7M, weight decay 0.25, 600 games each)
- net4a (26.2M) vs the 32.7M 10-epoch net: -25 [-46,-4] -> more data still pays.
- 14 vs 10 epochs: -17 [-37,+2]; 10 vs 7 king buckets: -2 [-24,+19]. -> 10 epochs, 7 buckets.

### 19:20 tuning restart (323 min)
- Run3 mid values (about 6500 iterations) against the current defaults at 16k nodes, 600 games: +57 [+37,+78].
- Stopped run3 at 7523 iterations and gen4 data at 8,529,958 positions.
- Started run4 from the run3 average (12 threads, 16k nodes, seed 21, s8_e10 net, 8500 iterations) and gen5 data
  (14 threads, seed 6). Time-use test TmSoftDiv 32 vs 24 still running (+15 [-7,+37] after 252 pairs).

### 19:39 time use, threat terms (342 min)
- TmSoftDiv 32 vs 24 at 3 s + 30 ms (overhead 15 ms, 2 threads): 370 pairs, +13.2 [-5.0,+31.4], no forfeits.
  Adopted 32 (the old value left about 1 s on the clock after move 20 of a 5+0.05 game).
- New threat-aware terms, all 0 by default (bench signature unchanged, 173,040 checks pass): RfpThreat,
  NmpThreat, FutThreat, LmrEscape, LmrUnsafe, LmrOppWorsening. They are to be set by the next tuning run.

### 19:47 recipe variants (350 min), 600 games each at 8k nodes against s8_e10 (32.8M, 10 epochs)
- batch 8192: -3.5 [-24,+17]; drop |score| > 3000: -7.5 [-28,+13]; 7 epochs: -9 [-30,+12]. Recipe unchanged.
- final_a trained on all data so far (37.3M positions, `work/train_final.sh final_a`); match against s8_e10 running.

### 19:49 final data and net (352 min)
- Stopped gen5 at 1,715,920 positions. All self-play data: 37,740,036 positions (gen0-gen5).
- final_a (37.3M) vs s8_e10 (32.8M): +14.8 [-3.7,+33.3] (800 games, 8k nodes) -> final_a is the current net.
  Training two more seeds (final_b, final_c) on all 37.7M to choose between.
- Stopped tuning run4a after about 3,000 iterations; started run4b from its values with all terms (including the
  new threat terms at 0) on final_a: 24 threads, 24k nodes, seed 31, up to 25,000 iterations (work/tune/run4b).

### 20:05 final net seeds (368 min), 800 games each vs final_a at 8k nodes
- final_b (seed 8, 37.7M): +0.4 [-18,+19]; final_c (seed 9): +4.3 [-14,+22] and lowest validation loss
  -> final_c is the release net. (Seed differences are within noise.)
- Linux/WSL ASan+UBSan of the current sources with final_a: 173,040 unit checks, bench 9, UCI session,
  45 s datagen: no reports.
- Time-use test TmSoftDiv 40 vs 32 started on 4 spare threads (work/arena_tm3.log).

### 20:34 status (397 min)
- Tuning run4b: 7,568 of 25,000 iterations at 24k nodes (ends about 504 min). Current-best build for release
  is still releases/fallback-net3 until the tuned build passes its checks.
- TmSoftDiv 40 vs 32: +6.4 [-10.5,+23.3] after 410 pairs, no forfeits; still running.

### 21:30 time use (453 min)
- TmSoftDiv 40 vs 32, 3 s + 30 ms: +0.4 [-9,+10] over 1,196 pairs (the +6 seen at 800 pairs faded), no
  forfeits. Kept 32 and stopped the test.

### 22:23 final tuning result (501-507 min)
- Run4b finished 25,000 iterations (8,992 s, 24k nodes). Tail average vs the previous constants, final net,
  2,000 games at 24k nodes: +47.2 [+37.1,+57.4] (penta 22/180/387/328/83). Adopted (81 constants changed,
  work/tune/run4b/final_avg.txt). New threat terms: RfpThreat 7, NmpThreat 16, FutThreat -1, LmrEscape 80,
  LmrUnsafe -7, LmrOppWorsening -75.
- Unit tests with final net and constants: 173,040 checks, 0 failures.
- Running: 5+0.05 check of the new against the old constants, and `tools/make_release.sh final`.

### 22:31 release build problem found and fixed (507-509 min)
- The first releases/final build printed "Cannot open" for every profile file: the full gcda path was 262
  characters, over the Windows limit, so the binary had no PGO. Fixed in CMakeLists.txt
  (-fprofile-prefix-path, native path) and tools/build_pgo.sh now fails when no profile is written.
  Rebuilt: profile written for all 12 files; public checks pass (SHA-256 4d1efc04...).
- Linux WSL g++ 13.3 and clang++ 18.1.3: 0 warnings, bench 12 1,042,039 nodes 8775716611163ade (same as
  Windows), 173,040 checks, 0 failures.

### 22:34 real-clock check disagrees (514 min)
- New against previous constants at 5+0.05 (tune build, 14 threads): -14.3 [-35.6,+7.0], 438 games, no
  forfeits, against +47 at 24k nodes. Suspected depth-sensitive settings. Checking at 80k nodes: full set,
  and the set with DoubleMargin, TripleMargin, UseCheckExt and IirDepth reverted.
- 80k nodes, new against previous constants: full set +37.7 [+10,+66] (222 games); reverted-extension set
  +13 [-17,+43] (212 games) -> keep the full set. ASan+UBSan on the final sources: 173,040 checks, bench 9,
  UCI, datagen: no reports.
- Speed (bench 13, tune build): previous 2.60M nps, new 2.43M nps; new searches 53% more nodes per depth.
- Larger real-clock match running (5+0.05, 28 threads, work/verify_tc2.log) to settle the 219-pair result.
- Real-clock samples, new vs previous constants at 5+0.05: -14 [-36,+7] (219 pairs) and -21 [-47,+5]
  (157 pairs, idle machine). Time per move similar (298 vs 282 ms at 5 s), 1 ply less depth. Testing fixed
  150k nodes with 32 MB hash (work/verify_150k.log) before deciding.

### 22:52 blend (530 min)
- 150k nodes, 32 MB, new vs previous: +34 [+5,+64] (162 games), so depth and hash size do not explain the
  real-clock result (-14 and -21); the difference appears only when searches are stopped by the clock.
- Halfway blend of previous and tuned values (switches: check extension on, TT probcut off), vs previous at
  5+0.05: +8.9 [-12,+30] after 233 pairs (work/tune/run4b/blend.txt, work/verify_tc_blend.log).

### 22:52-22:54 release build and checks (533-538 min)
- Blend applied to src/params.inc (`python tools/apply_params.py work/tune/run4b/blend.txt`); tuned values
  kept in work/params_tuned_full.inc. `tools/make_release.sh final`: 12 profile files, 0 errors, all five
  public checks pass. SHA-256 2345518fdd435883d5442b1a82ac32f70924de10b63346763e6327bea01db0f1,
  bench 12 934490 nodes ed84d77ca48bf81b. ENTRY.md now points at releases/final.
- Blend vs old constants at 80k nodes, 32 MB (seed 651): +26.2 [+0.4,+52.2], 133 pairs, no forfeits.
- Unit tests 173,040/0. ASan+UBSan (WSL GCC 13): tests, bench 9, UCI session, datagen: no reports.
  Linux g++ 13.3 and clang++ 18.1.3: 0 warnings, same bench signature, tests pass.
- work/mate_probe.py (50 ms per move): KQK, KRK, KBBK 6/6, KBNK 4/6, KPK 5/6 (one drawn by material).
- Release matches: `bash work/release_matches.sh releases/final/quillon.exe releases/final/matches`
  (smoke 10-2-0 against baseline, no faults; the rest running).

### 22:54-23:10 release matches (538-554 min)
- `bash work/release_matches.sh releases/final/quillon.exe releases/final/matches` (copy of the script and of
  the 700 openings kept there; tools/match.py, 1 thread, 32 MB, concurrency 12, seeds 11-13). All 560 games
  finished with no faults.
  - smoke, engine_lab.py 2 s+20 ms vs baseline: 10-2-0 (12 games)
  - vs fallback-net3 5 s+50 ms: W/D/L 166/171/63, pentanomial [2,20,81,67,30], +91.5 [+68.7,+115.2]
  - vs baseline 5 s+50 ms: 80/18/2, pentanomial [0,1,2,15,32], +363 [+293,+467]
  - vs fallback-net3 30 s+300 ms: 14/32/2, pentanomial [0,1,11,11,1], +89 [+42,+139]
- `tools/uci_stress.py`: 0 failures. `tools/bench.py --depth 12 --repeats 7` (idle): median 0.382 s,
  2,444,825 nps, 934490 nodes ed84d77ca48bf81b every run.
- WSL keepalive and monitors stopped; no engine, match or build processes left.

### 09:14 elapsed: submission complete
- ENTRY.md updated for releases/final (SHA-256 2345518f...). No further changes to the binary: the
  remaining time is too short to validate a challenger properly. All jobs stopped.
