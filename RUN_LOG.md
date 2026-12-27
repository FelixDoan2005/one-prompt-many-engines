# Run log

Start 2026-12-26T14:22:09Z, deadline 2026-12-27T00:22:09Z (see RUN_CLOCK.json).

Host: i7-14700K (8P+12E, 28 threads, AVX2/BMI2/AVX-VNNI), 16 GB RAM, RTX 5060 8 GB, 78 GB free disk.
Toolchain: MSYS2 UCRT64 GCC 14.2.0, CMake 4.4.4, Ninja 1.13.2, Python 3.11.9, chess 1.11.2.
PyTorch (cu130) is installed only in `work/venv` for training. It is not needed by the engine.

## Plan (UTC, elapsed in brackets)

- 14:22 [0:00] clock, toolchain, plan
- 15:20 [1:00] board, perft, search, classical evaluation, UCI, data generator, match runner
- 15:40 [1:20] freeze classical baseline, start self-play data generation 0
- 16:40 [2:20] first NNUE trained on own self-play, checked against classical at equal nodes and equal time
- 16:40-21:00 [2:20-6:40] self-play generations with the improved net, search tests between batches
- 21:00-22:20 [6:40-8:00] final net training on GPU while CPU tunes and tests search
- 22:20 [8:00] net candidates chosen by games at target clock
- 23:00 [8:40] stop experiments, freeze release, clean build, full checks
- 23:50 [9:28] complete submission on disk
- 00:07 [9:45] only delivery fixes after this point
- 00:22 [10:00] hard stop

Fallback order: last promoted net build, then the classical baseline.

## Log

- 14:41 [0:19] Rules, search, UCI and classical evaluation working. `engine_lab.py check --deep --positions 500` and `search_checks.py` pass.
  First search_checks run failed 6/6: futility and move-count pruning discarded quiet checks and quiet mating moves.
  Fixed by exempting checking moves and by disabling forward pruning with four or fewer pieces.
  Baseline frozen: `work/baseline/` (source and exe), bench 1202914. 80-game self-match at 2+0.02 without faults.
- 14:50 [0:28] First net v0a (768 mirrored x 512 x 2, 8 output buckets, 5.7M HCE self-play positions, 50 s training): +46.3 Elo [+15, +78] over the
  classical baseline, 400 games at 20000 nodes. Quantisation error was 11.6 cp; feature scale 511 and output scale 512 cut it to 2.3 cp (v0b).
  A test-only FEN with 33 pieces overran the refresh lists; lists are now sized for 64 pieces.
- 14:55 [0:33] Data generation: one 28-thread process gives 28M nodes/s, two pinned processes (P16 + E12) give 68M. Generation 1 uses v0b at 2000 soft nodes.
- 14:58 [0:36] CMake build with runtime dispatch (x86-64 and AVX2/BMI2 copies, identical bench 1449878). Regression suite: 106M checks pass,
  plain search equals brute-force minimax on 72 cases. The network build failed mate in three at depth 6 until tiny endings (four pieces or fewer)
  were exempted from all selectivity. Interim entry saved in `release/` and `work/saved/v0`.
- 15:10 [0:48] Ablations at 10000 nodes, 900 games each, error about 18 Elo: without singular -18.5, without correction history -41.9,
  without ProbCut -9.7, without razoring +9.3, without null move -1.2, without hindsight -0.8, without the evaluation-swing history update +28.2
  (so that update is removed). Self-play scores fit results with a 180 cp sigmoid in middlegames, so training moves from scale 400 to 200 after a test.
- 15:17 [0:55] Training target scale 200 beats 400 by +31.0 Elo [+12.0, +50.1], 900 games at 10000 nodes, same data and steps. Adopted.
  The harmful evaluation-swing update is removed from `src/search.h`. Ablation of reverse futility pruning costs 50 Elo, so it stays.
- 15:23 [1:01] Generation 1 finished: 11.8M positions (2000 soft nodes, about 4000 nodes per move in practice). Result weight 0.6 against 0.3 in the
  training target: -98.3 Elo [-118.6, -78.6], so results are too noisy for this much data; 0.12 and 0 are tested next.
  Repetition look-ahead (+8.9 +- 17) and low-ply history (+13.1 +- 18) adopted. Regression suite rerun: 106,086,069 checks, 0 failures.
- 15:29 [1:07] Result weight 0.12 against 0.30: +27.9 Elo [+10.4, +45.5]. Net y_w12 (single 512, 20M positions, validation error 1.2 cp quantised) becomes the
  generator. Generation 2 runs for 25 min: P-cores at 1000 soft nodes, E-cores at 2000, to compare more positions against better labels.
  The trainer gained a target made of exponentially smoothed future search scores (`--ahead`), checked against a slow reference; tests queued.
  Search variants at 10000 nodes (+-18): no gain from small ProbCut +1.2, worsening margin -7.3, parent history in RFP -1.9, null move without
  margin -16.2, larger null reduction -7.3, no quiescence futility -16.6, stricter table cutoffs -14.7, double depth cut on alpha -13.9,
  different IIR -18.2. Positive: more reduction without hash move +12.0 (adopted), material scaling +11.2 (adopted), null move everywhere +7.7 (open).
- 15:34 [1:12] Result weight 0 against 0.30: -8.9 Elo [-26.5, +8.7]; since 0.12 beat 0.30 by +27.9, 0.12 is kept (corrected at 16:18: first written as a test against 0.12). Table cutoffs restricted to the expected node type at depth 5 or less:
  +20.5 [+3.2, +37.9], adopted. Reductions starting one move later: -7.7. Training and matches now run from two job queues (`work/qg`, `work/qp`).
- 15:39 [1:17] Smoothed future scores as half of the target: -12.0 Elo [-29.1, +5.1], rejected; targets stay 0.88 search score + 0.12 result.
  Self-play now ends searches early when the position will not be recorded: +17% positions and +27% games in the same time.
  The threat map is computed on first use and check information is shared (about +3% speed, identical node counts; 106,086,069 checks pass).
  `tools/arena.cpp --node-clock` plus a tuning-build option measure time in nodes, so clock settings can be tuned on a busy machine.
- 15:41 [1:19] More reduction when the static evaluation is far below alpha: +26.3 Elo [+8.5, +44.2], adopted (amount and margin tunable).
  Smoothed future scores at weight 0.9 with a 12-ply horizon: +13.9 [-3.8, +31.7]; conflicts with the 0.5 result, so a 2000-game match on other openings follows.
  Rejected or neutral: lower quiet reduction at PV nodes -1.2, stronger negative extension 0.0.
- 15:45 [1:23] Trainer: large products in bf16 (1.7x faster for single-layer nets) and a hand-written pairwise product whose gradient matches autograd
  exactly after fixing an in-place overwrite the check caught. Pilots on 20M positions, validation loss: single 512 0.003225, single 1024 0.003148,
  deep 768 (768 -> 16 -> 32 -> 1) 0.003072. Single 1024 at equal nodes +5.4 [-12.0, +22.9] but 15% slower, so not worth it at this data size.
- 15:50 [1:28] Smoothed-target rerun on other openings, 2000 games: +0.3 Elo [-11.8, +12.4]; dropped. King buckets (4) do not lower the loss at 20M
  positions (0.00322). bf16 training matches float32 (0.003227 vs 0.003225). Generator hash 1 MB per thread: +12% speed.
  Neutral: faster correction updates +6.6, slower +1.2, stronger blending toward beta -6.2.
- 15:54 [1:32] Deep network (768 mirrored x 768 x 2, pairwise products, 16, 32, 1) against single 512 on the same 20M positions: +20.9 Elo
  [+3.0, +38.9] at equal nodes, about 9% slower. It becomes the main architecture. Learning rate 0.002 lowers the loss 1.2% (0.003188 vs 0.003227).
  Neutral: no quiescence blending -3.5, half fail-low bonus -3.9. Generation 3 starts on E-cores with this network at 1000 soft nodes.
- 15:56 [1:34] Profile-guided optimisation rejected: -2.7% speed against plain -O3 (-O2 is -6.8%), 7 interleaved runs on identical work.
- 15:58 [1:36] King buckets lose 32.5 Elo [-51.0, -14.3] at equal nodes despite the same validation loss: single input set kept. Result weight rising with fewer
  pieces +0.8, dropped. Singular test from table entries four plies shallower +14.7 [-3.1, +32.5], adopted as a tunable value. All adopted search
  changes together are being checked against the earlier search with the same network.
- 16:03 [1:41] Check of all search changes adopted since 15:26 together: +1.2 Elo [-10.4, +12.9] over 2000 games. The single tests (+-18) mostly selected noise.
  Consequence: no more one-at-a-time small tests. Untested ideas are now numeric parameters that default to off (bench unchanged), and one long SPSA run
  tunes 110 values together on CPUs 0-7 at a node clock of 0.3 s + 3 ms (3300 nodes per ms).
- 16:03 Net v2a (deep 768, 31M positions, learning rate 0.002): +67.6 Elo [+49.2, +86.5] over the previous best net at equal nodes. It now generates data
  on CPUs 8-27 (1000 soft nodes).
- 16:06 [1:44] Interim entry promoted: network v2a, bench 1148737 (identical in the portable and AVX2 copies). On that exact file: `engine_lab.py check
  --deep --positions 500` seeds 4049 and 17011 pass, `search_checks.py` 6/6, `tests/uci_checks.py` 0 failures, tests 106,086,069 checks, reference search
  144 checks, network test 0.58 cp mean error. Saved in `work/saved/v2a`.
- 16:09 [1:47] v2b (without the oldest data) +54.5 [+35.7, +73.6] against v2a's +67.6: older positions stay in. Queued: 2.5M vs 5M positions and 1000 vs 2000 nodes.
- 16:11 [1:49] Deep 1024 on the same 31M positions: validation 0.002869, no better than 768 (0.002847). Deep 512 queued.
- 16:15 [1:53] Compiler scheduling for Skylake instead of Haswell: +2.8% speed twice on identical work (9 interleaved runs each); adopted for the AVX2 copy.
- 16:28 [2:06] Data amount against label depth, deep 768 nets at equal nodes: 5M against 2.5M positions +108.4 Elo [+88.8, +128.6]; 2000 against 1000 nodes per
  position at 5M each +13.5 [-5.2, +32.4]. Quantity wins, so the generators move from 1000 to 300 soft nodes (folder g3s) and equal generation time is compared.
  Deep 512 against deep 768 on 31M positions: +8.9 [-8.6, +26.4] at equal nodes and the same speed (1.42 against 1.41 Mnps).
  In progress: inputs split by attacked/protected state (GPU attack maps equal python-chess on 3000 positions).
- 17:02 [2:40] Data generation at 300 soft nodes gives 43k positions/s against 11k at 1000. Decided games now stop at 550 cp (one in ten is played out), because
  the deep network's scores saturate below 800 and the old 1200 cp rule never fired.
- 17:02 Endings test: the engine could not force mate with bishop and knight (2 of 20) or two bishops (2 of 16) at 20000 nodes. A bare-king evaluation
  (`src/endings.h`) fixes it (18 of 20, 16 of 16). Tiny endings are now searched without selectivity only up to root depth 10. Default move overhead 30 ms.
- 17:02 Rejected on 31M positions: inputs split by attacked state (loss 0.002897 against 0.002847, overfits), target scale 140 (-12.7 +- 18), loss power 2.0 (+1.5 +- 18),
  L2 of 32 (0.002846). AVX-VNNI is hidden by the hypervisor and only +1.2%, not used.
- 17:02 New: 38 attack statistics (mobility, threats, loose pieces, king pressure, safe checks) enter the second dense layer. Validation loss 0.002641 against
  0.002847 (-7.2%) on the same data. GPU and engine versions agree with an independent python-chess computation on 2000 positions. Match running.
- 17:33 [3:11] Bug found: the generator's random streams for consecutive seeds were the same sequence shifted by one step, so most segments replayed the same games
  (99.9% shared between neighbours). Only 64.4M of 199M positions were unique; v3a had learned from 49M. Seeds and thread numbers now go through a mixing function,
  existing data is deduplicated (`work/data/u`), and experiments that relied on the duplicated sets are void (sibling positions, data halving, validation folder).
- 17:33 Results that stand: small statistics set +23.2 Elo [+5.7, +40.8] (900 games), wide set of 134 against small +13.9 [-2.8, +30.7] (1200 games), both at equal
  nodes; v3a against a_sum +21.7 [+6.1, +37.5]. Cost of the wide set about 7% speed with shared attack maps and integer weights. Frames of L1 = 1024 no longer
  alias in the low 12 address bits (that alone had cost 1024-wide nets about a quarter of their speed).
- 17:50 [3:28] Regression suite on the current source: 106,086,069 checks and 144 reference checks pass; both instruction-set copies give bench 1410948 with net v2a,
  equal to the Linux builds. One `uci_checks.py` clock case (60 ms left) took 69.8 ms on the fully loaded machine; to be repeated on quiet cores.
- 17:50 Tuning round 1 stopped after 7200 pairs; the mean of its last 1800 pairs is now in `src/params.h` (still to be verified). 13 more constants are tunable.
- 17:50 Net v3w (wide statistics, 75.9M unique positions, 531M samples) against v3a: **+95.3 Elo [+79.1, +111.8]**, 1200 games at 10000 nodes.
  Loss on the common validation set (labels from 3000 nodes) 0.002401 against 0.002783. v3w generates data from 17:51.
- 18:15 [3:53] Label experiments, deep 768 nets with wide statistics, 1200 games each at 10000 nodes: sibling positions against game positions at equal
  count +5.2 [-11.6, +22.0], not worth a change; 1000 against 300 nodes per label at 5.7M positions -11.0 [-27.4, +5.4], so 300 stays.
  Labels of 100 nodes raise the loss by 13% at equal count (0.003849 against 0.003413); match running.
- 18:15 Generator: opening check 2000 -> 200 nodes and no clearing between games: +13% positions. No gain from smaller hash, AVX-VNNI or Gracemont scheduling.
  Speed ideas without effect: skipping empty statistic pairs, prefetching correction and history entries. Adopted: earlier hash prefetch (+1.1%).
- 18:15 Order of work changed: data only helps before the final training (about 21:30), tuning helps until the freeze. All CPUs now generate data
  (CPUs 0-7 give way to matches); tuning resumes from `work/spsa2_saved.txt` on the final network.
- 18:45 [4:23] **Tuning round 1 (7200 pairs) verified: +97.3 Elo [+86.5, +108.4]**, 2000 games at 25000 nodes, same network. Tuning therefore resumes now on CPUs 0-7
  (round 3, from the saved values of round 2, network v4, mixed book), and data generation keeps the other 20 threads.
- 18:45 Twice the data at equal training effort (49M against 98M positions, 293M samples): +35.4 Elo [+20.8, +50.3].
- 18:45 Search fault found through the bench: every subtree with four or fewer pieces was searched without selectivity up to root depth 10, so five-piece endings needed
  millions of nodes for depth 11. The full-width mode now depends on the root position and ends at depth 7: +3.7 Elo [+0.5, +6.9] at 10000 nodes; bench 11 falls
  from 2.46M to 0.35M nodes. 480 game positions at 200000 nodes show no other depth collapse.
- 18:45 The old bench had been dominated by that endgame, so earlier speed tests were repeated on the new one: skipping empty statistic pairs (+1.4% P-core, +5.4% E-core),
  prefetching correction entries (+1.5%), no clearing of move lists, early exit of exchange evaluation for untouched squares; together +3-5% (P) and +8% (E) with
  identical signature. The earlier hash prefetch was neutral and is removed. Profile-guided optimisation tried again: no gain.
- 18:45 Labels of 100 nodes against 300 nodes at 6.3M positions: -10.1 Elo [-27.0, +6.7] for three times the output; a comparison at 46M positions is running.
- 18:45 Continuing training from an earlier network works (loss 0.002329 against 0.002412 from scratch with the same 293M samples). L3 = 64: loss -2%, +7.2 Elo [-6.1, +20.4].
- 18:45 Net v4 (grown from v3w to L3 = 64, 231M positions including siblings and 100-node labels, 673M samples) against v3w: **+60.5 Elo [+45.1, +76.2]**, 1200 games at 10000 nodes.
- 18:45 The public openings are ordinary theory while all own games began with random moves. The generator now draws half of its openings from sensible moves
  (each move with a chance that falls with its quiescence score); `work/book_nat.epd` holds 4000 such positions for tests.
- 18:50 [4:28] Interim entry promoted: network v4, tuned parameters, endings fix. Bench 12 = 509030 (AVX2) / 509031 (portable copy; only float rounding differs).
  Checks on that exact file: rules 106,086,069 (two movetime cases a few ms late under full load; still to be repeated on quiet cores), reference search 144, network test 0.82 cp,
  `uci_checks.py` 5 late replies beside eight other test programs and 0 failures when repeated alone, `search_checks.py` 6/6, `engine_lab.py check --deep --positions 500` seeds 4049 and 17011.
  Against the previous entry at 2 s + 20 ms, 120 games on natural openings: 83/35/2, +285 Elo [+237, +344], no faults. Saved in `work/saved/v4`.
- 18:50 Labels at 46M positions: loss 0.002605 with 300 nodes, 0.003633 with 100 nodes (same generator network); match running.
- 19:01 [4:39] Labels of 100 nodes against 300 nodes at 46M positions: **-48.3 Elo [-61.6, -35.2]**, 1600 games. The short pilot at 6M positions had hidden this. Generators are back
  at 300 nodes, with half of the openings natural and one sibling position for every third move. v5a (without 100-node data) and v5b (with it) show whether the
  136M existing positions of that kind still help the final training.
- 19:01 L1 = 1024 warm-started on the same data: loss 0.002370 against 0.002365 for 768 with L3 = 64: not worth its cost in speed.
- 19:01 Second validation set `vnat` (natural openings, 3000-node labels). v4 has loss 0.002568 there and 0.002333 on random openings; rank correlation 0.908 and 0.946.
- 19:01 29 more search constants are tunable (piece worths, exchange values, history shares, blends). Tuning round 4 with about 150 parameters runs on CPUs 0-7 since 18:50.
- 19:01 Search statistics of the bench at depth 15: 82.9% of cutoffs on the first move, 96.5% within three moves, 5.3% of reduced searches fail high and 68% of those are confirmed,
  null move succeeds in 52%, one third of the nodes are quiescence. No sign of another fault.
- 19:14 [4:52] Net v5a (warm start from v4, 667M samples, no 100-node labels) against v4: **+30.5 Elo [+16.3, +44.8]**, 1200 games at 10000 nodes. Loss 0.002216 on random and
  0.002450 on natural openings (v4: 0.002333 and 0.002568). It generates data since 19:12 (folder g7, 500 soft nodes, 75% natural openings). Matches now start from natural openings.
- 19:17 14 more search terms that are off by default (evaluation bonus for material when ahead, null-move, futility, singular and clock terms); same bench signature.
  Tuning round 5 (net v5a, 162 parameters) continues from the values of round 4 after 1400 pairs.
- 19:20 Trainer bug: buffers allocated in one thread and freed in another were never returned, so memory grew by 36 MB/s and the page file by 14 GB. The final training would have
  run out of disk. Buffers are now reused; memory stays constant.
- 19:20 Queued on the GPU, all warm-started from v5a with 320M samples: k1 (control), k4 (four king buckets grown from the shared weights), w25 (result weight 0.25), f1 (newer labels only).
- 19:28 [5:06] v5b (v5a's data plus 163M positions with 100-node labels) against v5a: **-23.2 Elo [-38.1, -8.4]**. The 100-node data is rejected and deleted.
- 19:33 Loss on trained against held-out positions of the same files: gap 3-10%, so more data still helps a little. k1 (320M more samples from v5a): +4.9 [-10.0, +19.9], no
  further gain from training longer on the same data. k4 (four king buckets grown from shared weights): identical training and validation loss, rejected without a match.
  f1 (only the 152M positions labelled by v3w and v4) against k1: +6.7 [-7.3, +20.7], so the older data can be left out.
- 19:37 Label error against 200000-node searches on 1200 natural positions (mean of |error|^2.5, visited nodes per label): 545 nodes 0.00206, 981 0.00172, 1900 0.00150, 3600 0.00116,
  7000 0.00083. Labels of 200 nodes are no better than the static evaluation. This explains the failure of the 100-node data.
- 19:27 300 positions where matches had adjudicated a win were played out at 15000 nodes per move: 300 of 300 ended in checkmate.
- 19:43 A profile entry of 4.4% in a string instruction looked like slow accumulator copies; replacing them changed nothing (840333 nodes, +0.0% median of 7), it is the hash clearing
  between bench positions. Change reverted.
- 19:47 **ft7: k1 fine-tuned for 80M samples (100 s, learning rate 0.0004) on g7 only (29M positions, 500 soft nodes, 75% natural openings): +23.5 Elo [+9.5, +37.5]** over k1.
  New plan: short cycles. The newest network generates (now ft7, folder g8), and every 15-20 minutes the best network is fine-tuned on the newest data.
  New validation set `vbest`: 53740 natural positions with 5000-node labels by ft7. Loss there: v3w 0.002974, v4 0.002761, v5a 0.002624, k1 0.002600, ft7 0.002473.
- 20:04 [5:42] w25 (result weight 0.25 instead of 0.12, from v5a on all data): +11.3 Elo [-2.7, +25.3] over k1. ft8a (200M more samples on g7, now 50M positions) against ft7:
  +3.2 [-10.5, +16.9]; more passes over the same labels add nothing. ft8d (half of the target from later scores of the same game, keep 0.8 per ply) against ft8a: +0.6 [-12.9, +14.0],
  although such blended labels are 14% closer to 120000-node searches (0.00210 against 0.00244); not adopted for now.
  ft8b (adds the 300-node data g6) raises the loss on `vbest` from 0.00249 to 0.00258, so fine-tuning uses only the newest data. Matches now run on CPUs 8-15.
- 20:07 Inline-stack profile: the network takes 48.7% of the time (first dense layer 11.3%, accumulators 8.3%, statistics layer 6.7%, second dense layer 5.5%, counting 5.5%, packing 4.3%).
  127 of 192 input groups are active. The trainer now has an activation penalty (`--sparse`) to make the layer skip more.
- 20:17 ft9a (100M samples on g7 plus the first part of g8) against ft8a: +11.6 Elo [-2.3, +25.5].
- 20:22 Amount of 500-node data, one pass each from k1, loss on `vbest`: 10M positions 0.002615, 29M 0.002473, 50M 0.002453, 85M (g7+g8) 0.002441. Several rounds of fine-tuning on
  the same files overfit (ft8a 0.002485, ft9a 0.002477), so the recipe is now one pass of about 1.6 epochs from k1 over all of g7, g8, ...
- 20:24 Averaging the weights of networks fine-tuned from the same parent: ft10a+ft10b+ft7y+ft8d 0.002413 against 0.00244-0.00246 for each alone. To be used for the final network.
- 20:26 The worst 5% of the positions hold 54% of the remaining loss; they are tactical positions that a static evaluation cannot resolve. The network is close to what this data allows.
- 20:29 ft10s (one pass over g7+g8 with activation penalty 0.002): loss 0.002431 and 114 instead of 127 active groups.
- 20:32 [6:10] Mean of the last six reports of tuning rounds 4+5 against the round-1 parameters, net ft9a, 300+3 with the clock counted in nodes, 1800 games: **+20.5 Elo [+10.9, +30.1]**.
  Adopted in `src/params.h`; bench 12 with ft10s = 631908.
- 20:32 Tuning round 6 started from these values at the longer clock 600+6 on CPUs 0-15. The E-cores generate with 1000 soft nodes (folder g9).
- 20:35 The fallback copy without AVX2 uses SSE2 in the network output now: 487k instead of 96k nodes/s, same signature.
- 20:36 Candidate ft10s (CMake build): public checks pass (deep perft, 500 positions with seeds 4049 and 17011, 6 of 6 search cases). My own tests failed in two suites:
  the exchange tests contained the old piece values as numbers (8 failures), and the reference search differed by 1-2 cp (20 failures) because the new material bonus depends on the
  running score of the search. The tests now use `SEE_VALUE`, and the bonus is left out in plain mode. Repeated at 20:38: both suites clean except "movetime 20 took 38.8 ms" on fully
  loaded E-cores; to be repeated on idle cores.
- 20:42 The limits suite passes on idle E-cores (movetime and low clocks), so the earlier failure was load.
- 20:47 [6:25] Candidate ft10s against the v4 entry at the real 5 s + 50 ms, 32 MiB, natural openings, 12 E-cores, seed 501, 240 games: **64/152/24, +58.5 Elo [+35.9, +81.5]**, no faults,
  lowest clock 103 ms. **Promoted as the interim entry** (2026-12-26T20:47:33Z, saved in `work/saved/ft10s`). PGN `work/pgn_cand_vs_v4.pgn`.
- 20:48 Networks ft11a-d queued: one pass from k1 over g7+g8+g9 (95M positions) with result weight 0.25, look-ahead labels and a lower learning rate as variants, to be averaged.
- 20:50 Contempt 15 against 0 for equal engines (10000 nodes, 1000 games, no adjudication): -7.6 Elo [-22.3, +7.0]. Tests against a weaker build follow.
- 20:52 [6:30] Eight more search terms, all off by default (evaluation gain of the last quiet move as history, second continuation correction, capture bonus after a fail-low, reduction by
  window size and by the opponent's trend, fading of the quiet history between moves); bench signature unchanged at 631908. Tuning round 6 stopped at 1400 pairs; round 7 continues from the
  mean of its last three reports with the new terms (600+6, CPUs 0-15). The lower limit of `rfp_margin` is now 10, because tuning had reached the old limit of 40.
- 20:53 Contempt 15 against a build about 370 Elo weaker (network v2a): +367.7 with it and +368.8 without it, 800 games each. No benefit in either case, so the default stays 0.
- 20:53 Speed of the interim entry on a quiet P-core: 1.65M nodes/s in bench 14, so 5 s + 50 ms gives about 300,000 nodes per move. The tuning clock (600+6 at 3300 nodes/ms) is about
  87,000 nodes per move, a quarter of that.
- 20:58 Result weight 0.25 against 0.12 in the one-pass recipe: +1.3 Elo [-10.9, +13.5], 1600 games. Stays at 0.12.
- 20:58 ft11a (one pass over g7+g8+g9): loss 0.002413 on `vbest` (ft10s 0.002431). The trainer can now mix the output of an earlier network into the targets (`--teacher`, `--teach`);
  runs queued with the average of ft11a, c and d as teacher, also for a new base network on all 360M positions.
- 20:59 [6:37] Five more search terms, off by default (victim value in the reduction of captures, reductions that may extend, no early drop of the hash move into quiescence, main-line status
  handed down by failing nodes, limit on captures in quiescence); signature unchanged. Tuning round 8 continues from round 7 with 178 parameters: CPUs 0-13, and an independent second run
  on the E-cores from the same start, to be averaged.
- 21:05 [6:43] Networks of the one-pass recipe on g7+g8+g9, loss and rank correlation on `vbest`: ft11a 0.002413 / 0.90852, ft11b (result weight 0.25) 0.002365 / 0.90833, ft11c (half of the
  target from later scores) 0.002374 / 0.90883, ft11d (lower rate) 0.002411 / 0.90846. A higher result weight lowers the loss without changing the order of positions, which agrees with its
  neutral match, so rank correlation is now the guide (k1 0.90165, ft7 0.90617, ft10s 0.90788). The average of the four has 0.90921.
- 21:05 ft12a (half of the target from the average of ft11a, c, d): 0.002408 / 0.90849, no gain from a teacher.
- 21:05 Speed: move picking keeps score and place in one integer and finds the best with vector instructions, +1.5% with the same signature. Only 17% of nodes sort quiet moves and 16% of those
  lists are never used, so there is no more to gain there. First-move cutoffs: 78% without and 92% with a hash move at depth 1-3, 71% and 90% at depth 4-8.
- 21:09 [6:47] Clock stress test: 12 timed games at once at 5 s + 50 ms on the 12 E-cores while tuning keeps the same cores busy (two running threads per core). The interim build lost **10 of about
  30 games on time**, by 7 to 35 ms; it lets the clock fall to about 100 ms. The hard limit of a move now keeps a reserve of several move overheads. With five (150 ms): 1 loss on time in 72 games.
  Raised to eight (240 ms); test running. Without overload there was no loss on time in any match so far.
- 21:09 Linux: GCC and Clang builds of the current source give the same bench 11 = 394120; ASan and UBSan builds of the engine, `tests quick` and `test_net` are clean.
- 21:14 [6:52] Clock stress test with a reserve of eight overheads (240 ms): 2 losses on time in 120 games, against 10 in about 30 before the change. Sending the progress lines of short moves in one
  piece did not help (3 against 2 losses in 72 games) and was reverted. The remaining losses come from interruptions of more than 200 ms on a doubly loaded core.
- 21:14 More one-pass networks: ft11e (result weight 0.25 and later scores 0.4) rank 0.90782, ft11f (result weight 0.4) 0.90555, both worse. Best average so far: ft11b+ft11c+ft11d+ft12a with
  0.90943 (ft10s 0.90788). Queued: later scores with teacher, loss powers 2.0 and 3.0, weaker later scores, and a new base network on all data.
- 21:21 [6:59] The engine now measures time lost to other programs (longest gap between two looks at the clock, and clock time missing between its moves) and keeps twice that much more in reserve,
  thinking a little less while the clock is low. Same stress test, 192 games: **no loss on time for the new version, 4 for the fixed reserve**, equal strength (-5.4 [-33.2, +22.3]). On normally
  loaded cores the measured gaps are 6-28 ms and the reserve hardly changes. Bench signature unchanged (631908).
- 21:21 ft14a (later scores and teacher together): rank 0.90866. `tools/average.py` averages networks and prints loss and rank correlation; ft11b+ft11c+ft11d+ft12a gives 0.90943.
- 21:28 [7:06] **Loss power 2.0 instead of 2.5** in the one-pass recipe (ft14b): rank correlation 0.91104 (all power-2.5 networks 0.9085-0.9088, their best average 0.90943) and also the
  lowest loss of any network, 0.002353. Match against ft10s: **+8.3 Elo [-3.8, +20.3]**, 1600 games at 10000 nodes. The early test of this setting (+1.5 +- 18) had been too short.
  Queued: powers 1.6 and 1.3, more seeds, and a new base network (k2) on all 360M positions with power 2.0 and half of the target from ft14b.
- 21:28 ft14c (later scores 0.3, keep 0.7): rank 0.90862, no effect.
- 21:31 [7:09] Loss power 1.6 (ft15a): rank correlation 0.91278 and loss 0.002323, again clearly better than power 2.0. Match against ft10s running. The queued base network was stopped
  after a few seconds to use the best power; powers 1.3 and 1.0 are trained first.
- 21:31 Release builds no longer carry a time stamp, so the same source gives the same hash.
- 21:36 [7:14] ft15a (loss power 1.6) against ft10s: +1.7 Elo [-10.3, +13.8], 1600 games, although its rank correlation is the best of all. Rank correlation only compares networks trained with the
  same loss power; low powers give up accuracy on large errors, which matters in play. Powers below 2 are dropped, matches decide.
- 21:40 [7:18] Average avg1 (ft11b+ft11c+ft11d+ft12a, power 2.5) against ft10s: +5.4 Elo [-4.5, +15.2], 2400 games at 10000 nodes.
- 21:41 Tuning round 8 stopped after 2800 pairs (CPUs 0-13) and 1100 pairs (E-cores). The weighted mean of the last reports of both runs plays against the current values (300+3, clock in nodes):
  t8a with all new terms, t8b with the three structural ones (main-line status, quiescence move limit, hash move at the horizon) switched off. 2000 games each.
- 21:46 [7:24] **Tuning round 8 confirmed: +18.0 Elo [+5.9, +30.1]** after 1200 games (300+3 in nodes, net ft10s); the variant without the three structural terms gives +8.3 [-5.4, +21.9] after
  800 games. All 178 values, new terms included, are now in `src/params.h` (previous values in `work/params_before_round8.h`). Round 9 continues from them with the averaged network avg2
  (ft11b+ft11c+ft11d+ft12a+ft14b) on CPUs 0-21, again at 600+6.
- 21:47 k2: 400M samples from k1 on all 355M positions, loss power 2.2, half of the target from avg1. Rank correlation 0.90988 before any fine-tuning (k1 0.90165). ft13a fine-tunes it on g7+g8+g9.
- 21:47 [7:25] Candidate avg2 with the new parameters (exe `1cb85137...`, bench 12 = 687971 in both copies): all checks pass without a failure on CPUs 22-27, including the clock limits.
- 21:53 [7:31] Candidate avg2 against the ft10s entry at the real 5 s + 50 ms, seed 521, 144 games on CPUs 22-27: 26/100/18, +19.3 Elo [-7.9, +46.8], no faults, lowest clock 95 ms.
  **Promoted as the interim entry** (saved in `work/saved/avg2`), mainly for the confirmed parameters (+18) and the safer clock. PGN `work/pgn_avg2_vs_ft10s.pgn`.
- 21:53 Basic endings at 20000 nodes: KRK, KQK, KBBK, KRRKR, KQKR all converted, KBNK 16 of 20.
- 21:53 ft13a (one pass from k2, power 2.2): rank 0.91010, loss 0.002367, no better than k2 itself on `vnat` (0.91529). Averages across both training branches work (ft14b+k2 0.91094,
  `vnat` 0.91557).
- 22:01 [7:39] Nine more search terms, off by default (bonus for quiet moves that attack bigger pieces, extra reduction for quiet moves that lose material, second reduction step without a hash
  move, evaluation in steps, fifty-move divisor, futility by correction size, root reduction, two hash replacement weights); signature unchanged (687971). Tuning round 9 stopped after 1200 pairs;
  round 10 continues from its state with 187 parameters on CPUs 0-21 at 600+6.
- 22:01 avg3 (ft14b+k2+ft13a) against avg2: +6.9 Elo [-6.6, +20.5] after 1200 games. ft17a (k2, power 2.5) has rank 0.90860 like the same recipe from k1, so the fine-tuning data sets the
  limit. k3 and k4 (500M samples each on all data, taught by the previous average) are queued.
- 22:07 [7:45] avg3 against avg2: 650/1135/615, +5.1 Elo [-4.8, +14.9] over 2400 games at 10000 nodes. New offline measure for choosing between networks (`work/sib.cpp`, `work/sibrank.py`):
  how well the static score orders all quiet replies of one position, compared with a 2500-node search of each reply.
- 22:11 [7:49] Added one more known technique, off by default: a stored result up to four plies shallower that exceeds beta by `hash_cut` ends the search of a node (signature unchanged, 687971).
  Tuning restarted as round 11 from the round-10 state with 188 parameters. Static ordering of quiet replies (2153 positions, difference to avg2): ft10s -0.0019, ft14b +0.0026,
  k2 +0.0014, avg3 +0.0036, all with a standard error of 0.0015, so the recent networks are equal within noise there too.
- 22:11 Long time control check started on CPUs 22-27: avg2 entry against ft10s entry at 30+0.3, 36 games.
- 22:20 Long time control check done: avg2 entry against ft10s entry at 30+0.3: 2/33/1, +9.7 [-8.7, +28.1], no faults, lowest clock 517 ms.
- 22:21 **Weakness found**: among 171 games not won against a build 380 Elo weaker (1000 games at 10000 nodes) was a queen against a bare king, drawn by the fifty-move rule. Cause: the score of
  bare-king endings shrank with the fifty-move counter, so hash entries from earlier moves (lower counter) looked better and led the king back and forth. Without the damping, at 5000 nodes per move:
  KQK 13.3 instead of 23.0 plies, KRK 21.2 instead of 29.0, KBBK 34.0 instead of 41.5, KBNK 8 of 20 won instead of 2. Adopted for bare-king endings only.
- 22:24 The same idea for the network score (damping in the steps of the hash key instead of every ply) is worse from 1000 unbalanced endings: -3.3 [-7.0, +0.5] over 1600 games, -8.7 at first. Rejected.
- 22:26 `rule50_div` 400 or 150 instead of 220 from the unbalanced endings: 0.0 [-3.4, +3.4] and -1.4 [-4.8, +2.0], so it stays.
- 22:28 k3: rank 0.91002, `vnat` 0.91604; k4: 0.90997, `vnat` 0.91617, both best so far on natural positions. The average of k4, k3, ft13a, ft14b and ft17b orders quiet replies best
  (+0.0062 +- 0.0018 against avg2). Two fine-tuning passes from k4 (ft19a, ft19b) finish the training.
- 22:31 [8:09] Bishop and knight against king: the score now also rewards a knight close to the enemy king (52 to 56 instead of 26 of 120 random positions won at 5000 nodes). The full-width
  iterations with at most four pieces only run while the search has used less than 1/32 of its budget. Together with the change of 22:21, basic endings at 5000 nodes: KBNK 20 of 20 won (2 before),
  KQKR 16 of 16 (14 before), KQK in 10.3 plies (23.0 before), KRK 22.8 (29.0), KBBK 32.5 (41.5), KRRKR 38.0 (48.0). `search_checks.py` 6 of 6, bench 12 now 688952.
- 22:34 New regression test "basic mates" (`tests/tests.cpp`): eight endings played out at 5000 nodes per move. It fails on the old search (two KBNK positions) and passes now.
- 22:35 [8:13] avg5 (k4+k3+ft13a+ft14b+ft17b) against avg2: +10.4 [-6.3, +27.2] after 800 of 2400 games. ft19b is the best single network (rank 0.91097, quiet-reply order +0.0067). Training is
  finished. Linux builds with sanitizers started on the present source.
- 22:39 [8:17] Exact rule added for a bare king next to the corner of rook pawns on one file, without a bishop that controls the corner: the score is a draw. The network had such positions at
  about +230 and up to +670. Random check: 300 covered positions searched with 60000 nodes by the engine without the rule, no mate and nothing above 668. Test "corner draws" added. Scores of
  22 kinds of random pawnless endings (60 each, 20000 nodes) are sensible: rook and bishop against rook 44, rook against bishop 92, rook against knight 95 (medians), so nothing else is scaled.
- 22:39 WSL did not start again under full load (CreateVm timeout); it will be retried when the tuning stops.
- 22:42 [8:20] **avg5 against avg2: 692/1116/592, +14.5 Elo [+4.8, +24.2]**, 2400 games at 10000 nodes, seed 977. avg5 is the network of the final candidate unless a later one beats it. ft19b against
  avg5 runs on CPUs 22-27. Three more fine-tuning passes with loss power 2.0 are queued (ft20a and ft20b from avg5, ft19c from k4), about 10 minutes in total.
- 22:47 [8:25] ft20a (from avg5, power 2.0): rank 0.91099. avg5+ft20a+ft19b: 0.91137 on `vbest` and 0.91588 on `vnat`, best so far on the first. ft19b alone against avg5: -4.8 [-20.7, +11.1]
  after 800 games. Plan: average avg5, ft20a, ft20b, ft19b and ft19c at 22:52, stop the tuner, then two confirming matches on all cores (network at 10000 nodes, constants at 300+3).
- 22:51 [8:29] Tuning round 11 stopped after 4000 pairs. t11 = mean of its last ten reports. Both sides with net avg5 at 300+3 (nodes as clock): +25.7 [+11.7, +39.7] after 800 of 2400 games.
- 22:53 ft19b against avg5: 615/1143/642, -3.9 [-13.5, +5.7], so averages stay ahead of single networks. avg7 (avg5+ft20a+ft19b+ft19c) has the best agreement on both validation sets (0.91140 and
  0.91600); match against avg5 started.
- 22:53 Linux (WSL): GCC and Clang builds give the same bench 11 (401215) on the source of 22:51. AddressSanitizer and UndefinedBehaviorSanitizer: engine, `tests quick` and `test_net` without a report;
  two "limits" checks failed because movetime 1 and 20 took 7 ms too long under sanitizers on the loaded machine.
- 22:56 [8:34] **t11 adopted: 363/978/259, +22.6 Elo [+12.7, +32.6]** after 1600 games (stopped there to free the cores; old values in `work/params_before_t11.h`). `src/params.h` now holds t11.
  A last short tuning round (12) runs from there with net avg7 on CPUs 0-21.
- 22:58 Candidate A: t11, net avg7, endings fixes. `work/cand/build/larkspur.exe` SHA-256 `53e9d905...`, bench 12 = 708847 (AVX2 copy) and 704301 (portable copy). Static evaluation of 4000
  positions: 3999 identical in both copies, one differs by 1 cp, so it is rounding of the last floating-point layer.
- 23:00 [8:38] avg7 against avg5: 423/774/403, +4.3 [-7.4, +16.1], stopped after 1600 games; avg7 is used.
- 23:01 Candidate A on CPUs 22-27, all on the same file: `tests` 106,086,106 checks and 0 failures, `tests_plain` 144 and 0, `test_net` 19,100 and 0, `engine_lab.py check --deep --positions 500` with seeds
  4049 and 17011 PASS, `search_checks.py` 6 of 6, `uci_checks.py` 0 failures. Timed match against the avg2 entry started: 5 s + 50 ms, 72 pairs, seed 641.
- 23:04 [8:42] Clean-up: four switches that the tuner left off (`rule50_steps`, `eval_grain`, `lmr_extend`, `pv_keep`) are removed. Same signatures in both copies (708847 and 704301).
- 23:07 [8:45] Candidate A against the avg2 entry at the real 5 s + 50 ms: **23/105/16, +16.9 Elo [-9.2, +43.1]**, 144 games, no faults, lowest clock 178 ms. Promoted as interim entry
  (`work/saved/t11a`). Tuning round 12 runs until 23:11, then its result is tested against the present constants on all cores. If it is not clearly better it is dropped.
- 23:14 [8:52] Tuning round 12 against the present constants: 303/1012/285, +3.9 Elo [-6.0, +13.8] after 1600 games. Not clearly better, dropped as decided beforehand. **Version frozen**: cleaned source, t11, net avg7.
- 23:14 Clean build in `build/` with the commands of README.md: SHA-256 `c975a584f24543ed77737c5e07cf847c15ea7555ca2f48fc75aeabb2fbc3f43e`, the same as the earlier build of the same source in
  `work/cand2/build`, no warnings. Copied to `release/larkspur.exe`. Bench 12: 708847 (AVX2, 1.89M nodes/s on the idle machine), 704301 (portable, 1.19M nodes/s).
- 23:16 [8:54] **Final checks on `release/larkspur.exe` itself (`work/final_checks.sh`), idle machine**: `tests` 106,086,106 checks and 0 failures; `tests_plain` 144 and 0; `test_net` 19,100 and 0;
  `python engine_lab.py check release/larkspur.exe --deep --positions 500` PASS with seeds 4049 and 17011; `python search_checks.py release/larkspur.exe` 6 of 6; `python tests/uci_checks.py` 0 failures;
  start from an empty unrelated folder with a bare environment works and leaves no files. The hash was the same before and after.
- 23:16 Smoke match `python engine_lab.py match release/larkspur.exe work/baseline/baseline.exe --pairs 6 --base-ms 2000 --inc-ms 20 --out matches/smoke-01.pgn`: 11 wins, 1 loss, no faults. The loss (game 2,
  checkmate after 189 plies) was a misjudged king march and rook sacrifice from a better position at about 25 ms per move, not a clock or rules problem.
- 23:17 [8:55] Linux (WSL) on the final source: GCC and Clang builds both give bench 12 = 708847, as on Windows. AddressSanitizer and UndefinedBehaviorSanitizer: bench 7, `test_net` (0 failures) and
  `tests quick` (18,479,581 checks, 0 failures) without a report.
- 23:17 Final matches started on 20 physical cores with nothing else running (`work/final_matches.sh base prev long`): 100 pairs against the baseline and 200 against the entry of 21:53Z at 5 s + 50 ms,
  20 pairs against that entry at 30 s + 300 ms. Numbers of pairs and seeds (9001, 9002, 9003) fixed beforehand, unused openings, no adjudication.
- 23:20 [8:58] Final match against the baseline at 5 s + 50 ms: **193/7/0, +699.7 Elo [+603.8, +919.6]**, pairs [0 0 0 7 93], no faults, lowest clock 193 ms (`matches/final_vs_baseline_5s.*`).
- 23:25 [9:03] Final match against the entry of 21:53Z at 5 s + 50 ms: **56/312/32, +20.9 Elo [+6.7, +35.1]**, pairs [0 23 131 45 1], no faults, lowest clock 176 ms (`matches/final_vs_avg2_5s.*`).
  The 30 s + 300 ms match runs now. Next: write ENTRY.md, then only robustness checks of the released file (overloaded cores, portable copy, very short clocks). No further changes to the engine.
- 23:30 [9:07] Final match against the entry of 21:53Z at 30 s + 300 ms: 3/35/2, +8.7 Elo [-36.3, +54.0], 40 games, no faults, lowest clock 479 ms (`matches/final_vs_avg2_30s.*`).
  Robustness checks of the released file against itself started (`work/robust.sh`): two games per core at 5 s + 50 ms, the portable copy (`LARK_CPU=0`), and 1 s + 10 ms.
- 23:33 [9:11] Robustness of the released file against itself, no adjudication: portable copy at 5 s + 50 ms 40 games, no faults; 1 s + 10 ms 200 games, no faults, lowest clock 48 ms; 28 games at once on all
  28 logical CPUs without pinning at 5 s + 50 ms, 168 games, no faults, lowest clock 129 ms; **two games on every E-core (two running threads per core), 120 games: 5 losses on time** by 7 to 91 ms.
- 23:35 [9:13] Possible fix, active only after the engine has measured more than 8 ms of lost time: a larger reserve (four instead of two times the longest loss) and shorter thinking while the clock is below it
  (`work/fix`, same signature). Test against the release under the same overload, 96 pairs, seed 9105. If it clearly removes the losses it is adopted and every final check and match is repeated.
- 23:37 [9:15] Under the overload (two games per E-core, 192 games, seed 9105) the fix lost no game on time and never went below 175 ms; the released file lost 2 and went down to -37 ms. Elo -12.7
  [-40.4, +14.9], inconclusive. **Fix adopted.** The rule does nothing while the engine loses less than 8 ms at a time, which is the normal case. The former release stays in `work/saved/final` as fallback, its
  matches in `matches/before_clock_fix/`.
- 23:38 [9:16] Clean build in `build/`: SHA-256 `5ceacabbf1481da7a796c5a4e7cbaead44b0ef6e17d31dc8752191e0f43b2596`, byte-identical to the file of the overload test, no warnings, same signatures
  (708847 and 704301). Copied to `release/larkspur.exe` at 23:37:53Z.
- 23:39 [9:17] `work/final_checks.sh` repeated on that file, idle machine: every check passes as before (106,086,106 / 144 / 19,100 checks, both `engine_lab.py` seeds, 6 of 6, 0 failures, unrelated folder), smoke
  match 12/0/0 (`matches/smoke-01.pgn`). Final matches repeated with unused openings of the random type (`matches/openings.epd`) and seeds 9201 to 9203, same numbers of pairs.
- 23:42 [9:20] Final match of the file `5ceacabb...` against the baseline at 5 s + 50 ms: **192/7/1, +655.2 Elo [+560.7, +864.3]**, pairs [0 0 1 7 92], no faults, lowest clock 179 ms.
- 23:47 [9:25] Final match of the file `5ceacabb...` against the entry of 21:53Z at 5 s + 50 ms, random first moves: 103/204/93, +8.7 Elo [-9.8, +27.2], pairs [5 35 109 47 4], no faults, lowest clock 176 ms.
  On its own inconclusive; the build of 23:14Z (same apart from the clock rule) had +20.9 [+6.7, +35.1] from natural first moves. Both are reported.
- 23:52 [9:30] Final match of the file `5ceacabb...` against the entry of 21:53Z at 30 s + 300 ms: 9/25/6, +26.1 Elo [-23.8, +77.1], pairs [0 3 11 6 0], no faults, lowest clock 479 ms. ENTRY.md written for this file.
  Last robustness run started (`work/robust2.sh`): 28 games at once without pinning, 1 s + 10 ms, portable copy.
- 23:55 [9:33] Robustness of the final file against itself: 28 games at once on 28 logical CPUs 168 games, no faults, lowest clock 23 ms (one pause of more than 200 ms); 1 s + 10 ms 200 games, no faults, lowest
  26 ms; portable copy 32 games, no faults, lowest 178 ms (`matches/robust_*`).
- 23:56 [9:34] Linux (WSL) on the final source: GCC and Clang give bench 12 = 708847; AddressSanitizer and UndefinedBehaviorSanitizer runs of bench 7, `tests quick` (18,479,581 checks) and `test_net` have
  no failure and no report.
- 23:57 [9:35] ENTRY.md completed. Nothing runs any more. The submission is complete; only delivery checks follow.
