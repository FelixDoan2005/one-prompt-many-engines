# One Prompt, Many Engines · 10-hour challenge

Build the strongest original C++20 UCI engine for standard chess that you can deliver in **10 hours of elapsed wall time**. Work autonomously from this single prompt. Make your own engineering decisions, implement them in this repository, test them, and leave a competition-ready player. Optimise for playing strength within the deadline.

## The clock is part of the task

1. **Start once.** Use the UTC timestamp captured by your first tool call for this prompt. If you have not captured it yet, read the system clock immediately, before planning, inspecting the toolchain or doing any other work. Set the deadline to that start plus exactly **36,000 seconds**. Save both UTC timestamps and their Unix seconds in `RUN_CLOCK.json` at the repository root. Never overwrite an existing start or extend the deadline. Honour an earlier cutoff supplied by the organiser.
2. **Count everything.** Planning, thinking, coding, building, self-play, training, testing, permission waits, rate limits, pauses, interruptions, context changes and the final response all consume the same budget. There is no extra time for cleanup, a last match or a fix. After a resume or context change, check the saved deadline against the system clock before doing anything else. If time has expired, stop immediately.
3. **Plan backwards.** Inspect local resources briefly. Write a short plan with UTC milestones, a fallback build, a point at which to stop experiments and a realistic reserve for validation and delivery. Then implement it without waiting for approval of the plan. Adjust milestones using measured throughput and actual time remaining. The deadline never moves. If no clock was saved before an interruption, recover the original start from a reliable timestamp. Never start a new ten-hour budget on resume.
4. **Check real time.** Use the host clock, for example `python -c "import time; print(int(time.time()))"`. Calculate seconds remaining from the saved deadline before each substantial job, after each job, at every milestone and at least every 15 minutes while working. Check more often near the end. Log elapsed time, remaining time, current best build and next decision at milestones. Never estimate elapsed time from tokens or turns.
5. **Bound the work.** Pilot expensive jobs on a small sample. Budget for startup, slow cases, cancellation and collecting results. Give long commands and their child processes explicit timeouts that leave room for the next milestone. Use bounded batches, checkpoints and short waits so you can replan. Finish or cancel every job before the cutoff, including background work. Stop only processes you started for this task.
6. **Finish before the cutoff.** Keep a verified fallback intact while testing each challenger. Aim to have a complete submission on disk by 09:45 elapsed. Use the margin to resolve delivery issues and report results. End the run early if no worthwhile, safe improvement fits. Never idle to fill time. At 10:00 elapsed cease all work, including file edits, tests and reporting. Only work completed before the cutoff counts.

## What wins

Maximise points against unknown opponents on unseen openings under equal clocks. A win scores 1, a draw ½ and a loss 0. An illegal move, crash or time forfeit loses the game. **The main target is 5 seconds per side plus 50 ms per move, one search thread per engine, 32 MiB of transposition table per engine, pondering off.** Also check 30 seconds plus 300 ms per move if the budget permits. Both colours matter.

Optimise for the quality of the move you can actually return before the deadline. Measure speed on identical work. Search depth and nodes per second are useful diagnostics within a build family. Never rank different engines by either number. If a slower evaluation wins more at equal time, prefer the stronger player.

The organiser will run the final tournament separately. Deliver one clearly identified Release build with competition defaults. Treat all supplied positions and the referee's opening pool as public development data. Do not look for other entries, tournament positions or results. Do not tune for an opponent's identity or recognise test inputs.

## Ground rules

- Implement the board, move generator, search, evaluator, time management and UCI interface yourself. Published algorithms and protocol descriptions are fair game. Generate your own data tables, parameters and deterministic Zobrist keys. Record important sources briefly.
- Do not read, fetch, copy, translate or port another engine's source, including Stockfish. Do not use another engine's weights, tuned tables, labels, move choices or evaluation. No external chess library, opening book, tablebase, remote service or other engine at playing time. You can use independent rules libraries and match runners for testing.
- Work as the assigned model. Do not delegate design, implementation, testing or review to another agent, model or human. Use only this fresh run. Do not consult previous runs, project memories, neighbouring repositories or other entries. Keep the supplied files unchanged. Preserve unrelated work. Use local resources and bounded jobs. No paid compute, uploads, commits or pushes. Keep generated builds, training data and caches out of version control.
- Use CMake and C++20. Target Windows x64 with MSYS2 UCRT64 GCC and Linux GCC/Clang. Build on the available host. Make the portable build work first. Put CPU-specific instructions behind a checked path or a separate native target. State what you actually ran.

## Allocate the ten hours

Use these as **planning targets**, with each time shown as hours and minutes since the start. Adapt the split to the hardware, measured costs and your own progress. If behind, simplify the design and shorten experiments first. If ahead, spend the surplus challenging the best build at the target clock. Keep the release reserve.

| Elapsed time | Intended outcome |
|---|---|
| 00:00–00:15 | Record the clock, inspect CPU, memory, disk and toolchain, plan backwards and start coding. |
| 00:15–02:00 | Implement make/unmake, FEN, history, legal moves and perft. Check shallow totals immediately and diagnose the first divergent branch. |
| 02:00–03:00 | Complete a timed UCI game with iterative deepening, alpha-beta, quiescence, move ordering, a transposition table and a credible evaluation. Freeze the first sound player as the baseline. |
| 03:00–08:30 | Profile, improve and compare. Prioritise high-impact search, evaluation and clock decisions. Start any data collection early enough to train, validate and compete within the budget. Keep the best verified player after each cycle. |
| 08:30–09:45 | Select the strongest supported build. Clean-build, check the exact executable, play timed games, verify the package and write the results. Move this phase earlier if measured costs demand it. |
| 09:45–10:00 | Keep the finished submission safe, stop remaining jobs and finish the final response with time to spare. |

Maintain a short local `RUN_LOG.md` with the plan, exact commands, results and next decision. Keep the first credible baseline immutable. Never weaken it deliberately. Save recoverable source, build flags, executable identity and any required assets for both the baseline and the current best. Build challengers separately. If a challenger fails or overruns its allocation, retain the last verified release. On context recovery, reread the clock, this brief and the log. Continue the same run.

Estimate the full cost of collecting data, training, integration and head-to-head testing before committing. Keep the classical player available. Bound disk use, monitor free space and keep disposable data under `work/` outside the release. The final engine must never depend on that directory.

## Critical implementation details

### Position and rules

Use compact moves, 64-bit bitboards, efficient square lookup, incremental make/unmake and per-ply buffers with safe bounds. Keep the inner loop allocation-free. Compare sliding attacks to a simple ray walker. In debug tests, independently recompute the hash, pieces, occupancies, king locations, material and incremental evaluation after moves and undos. Undo long random games back to their exact starting states.

Cover pins, double check, king moves under changed occupancy, castling through attack, rook captures affecting castling rights, en passant discovered checks and every promotion. Track pre-root history from UCI moves. For repetition, include en passant only if a legal capture exists. Separate repetition identity from transposition-table reuse near the move-count boundary. Distinguish search cycles, claimable and automatic draws, dead material, stalemate and checkmate. Never let a null move manufacture a real repetition or a history-specific draw become an unconditional table score.

### Search and evaluation

Use these as strong starting choices. Replace a technique when you can justify and test a better approach. Spend your effort on improvements you can get into play.

- Start with a correct fail-soft negamax search, side-to-move scores, mate distances by ply and a bounded stack. Handle terminal positions at the horizon. In quiescence, search all legal evasions in check and forbid stand pat there. Otherwise search tactical captures and promotions including quiet ones. Distinguish stalemate from the absence of captures.
- Build principal variation search, aspiration windows and correct re-search. Use a cache-friendly transposition table with verified keys, depths, exact/lower/upper bounds, replacement and mate-score conversion on store and probe. Avoid publishing incomplete results on cancellation. Compare shallow scores against a plain reference search with identical leaf evaluation, full windows and selectivity disabled.
- Order moves in stages. Try the legal hash move, sound captures and promotions, high-value quiets and losing captures. Test static exchange evaluation on x-rays, en passant and promotions. Track first-move cutoffs and re-search rates. Try bounded quiet, capture and continuation histories with rewards and penalties.
- Prioritise late move reductions with full-depth verification on improvement. Test null-move pruning with zugzwang guards, reverse futility, late move pruning, SEE pruning and quiescence delta pruning. Protect evasions and mate bounds. Never prune away all legal choices. Consider correction history, singular extensions or ProbCut if the evidence warrants them. Cap extensions. Keep ways to isolate regressions.
- Build an original tapered middlegame/endgame evaluation. Start with material, piece-square values, mobility, pawn structure, passed pawns and king safety. Test bishop pair, rook activity, threats, tempo and endgame scaling. Verify colour/rank symmetry and score signs. With enough diverse games, try regularised Texel-style tuning on quiet positions, separating whole games into training and validation sets.
- Train a compact original NNUE only if you have the data and time to challenge the classical build. Use your own self-play or permitted raw game data. Train from scratch within this run. Keep splits disjoint, test incremental accumulators against full refresh and verify quantised inference. Compare at equal nodes and equal time before switching. Otherwise invest in the classical player. Avoid building unused neural infrastructure.
- Profile representative Release searches. Optimise costly paths and memory traffic. Test native instructions, SIMD, LTO or profile-guided optimisation against the same work. Keep the exact search result stable for pure speed changes. Additional search threads earn no credit in the main event. Leave parallel search until the single-thread entry is complete.

### UCI and the clock

Support `uci`, `isready`, `ucinewgame`, `setoption`, `position startpos` and `position fen` with move lists, `go depth`, `go nodes`, `go movetime`, `go infinite`, `wtime`, `btime`, `winc`, `binc`, `movestogo`, `stop` and `quit`. Support Hash including 32 MiB. Default to one search worker. If Threads is advertised it must support 1. Include configurable move overhead.

Use a monotonic clock with a soft iteration budget and a hard deadline. Reserve time for communication and stopping. Adapt to root instability, score swings, forced moves and remaining clock. Poll through quiescence. Keep stdin responsive and answer isready during search. For infinite search wait for stop. Preserve the last completed result or a legal immediate fallback. Emit one bestmove for each completed or stopped normal search, using 0000 only when no move is legal.

Flush output. Emit UCI info with depth, score in cp or mate from the root player's perspective, nodes including quiescence, time, NPS and a legal PV starting with the selected move. Put the PV last. Test new games, repeated go/stop, shutdown, very short clocks and increment handling. Compare reported nodes and elapsed time with actual limits. A timely reply alone does not prove the engine respects them.

## Public checks

Implement the **diagnostic extension** `go perft D`. At positive depth print one line per legal root move such as `e2e4: 123`, including zero counts, then exactly `nodes N`. At depth zero print `nodes 1`. For this diagnostic only, do not append bestmove. Count legal paths of exactly D plies, ignoring draw adjudication. Expected totals start at depth 1.

| Position | Consecutive totals |
|---|---|
| startpos | 20, 400, 8902, 197281, 4865609 |
| r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1 | 48, 2039, 97862, 4085603 |
| 8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1 | 14, 191, 2812, 43238, 674624 |
| r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1 | 6, 264, 9467, 422333 |

Run every row below. For the final three, run `go depth 6` on both the supplied position and the position mirrored by rank with colours exchanged. Check the best move, mate distance where specified and legal PV. A legal move alone is insufficient.

| FEN | Required behaviour |
|---|---|
| 8/1PQ5/k7/8/K7/8/8/8 w - - 0 1 | b7b8n is the only mate in one. Every other promotion stalemates. |
| 7k/8/8/r4pPK/8/8/8/8 w - f6 0 2 | g5f6 is illegal. Repetition identity equals that with no en passant target. |
| 4r2k/8/8/4PpP1/4K3/8/8/8 w - f6 0 2 | In check, g5f6 is legal and e5f6 is illegal. Removing the target changes repetition identity. |
| 7k/8/8/8/8/8/7n/R3K2R w KQ - 0 1 | e1c1 is legal. The pinned knight still attacks f1, so e1g1 is illegal. |
| 7k/8/5KQ1/8/8/8/8/8 w - - 99 70 | g6g7 is mate in one even as the halfmove clock reaches 100. |
| 7k/8/5KQ1/8/8/8/8/8 b - - 99 70 | Stalemate. Return bestmove 0000. |
| 8/8/8/1Q6/8/8/8/k2K3b w - - 0 1 | Only d1c1 forces mate in two. Report mate 2. |
| 8/8/8/8/k7/8/5Q2/2K5 w - - 0 1 | Only f2b6 forces mate in three. Report mate 3. |
| 7k/8/6K1/8/2R2Q2/8/8/6b1 b - - 0 1 | Only g1c5 avoids mate on White's next turn. This does not promise a draw. |

Test repetition inside the engine. From startpos play `g1f3 g8f6 f3g1 f6g8` twice. The starting position occurs for the third time only after the second cycle. Reloading the resulting FEN alone must not create that history. Also assert the en passant identity cases above directly. External move checks cannot see internal keys.

Use the supplied scripts unchanged in a local Python 3.10+ test environment. Replace ENGINE, CANDIDATE and BASELINE with executable paths. Choose a fresh PGN name each time. Budget and time-limit these commands before running them.

```text
python -m pip install chess==1.11.2
python engine_lab.py check ENGINE --deep --positions 500
python search_checks.py ENGINE
python engine_lab.py match CANDIDATE BASELINE --pairs 6 --base-ms 2000 --inc-ms 20 --out smoke-01.pgn
```

If a helper or dependency is missing, reproduce the tests independently using available tools and flag any gaps. Repeat the random checks with a second seed, for example `--seed 17011`, in addition to the default 4049. Treat a mismatch as a debugging lead. Isolate it with a smaller case, fix the cause and rerun. Never hard-code answers or weaken checks. The playing binary must run without Python.

## Decide which changes survive

1. Freeze a small mixed benchmark before tuning. Include tactical positions, quiet middlegames, checks, endings and both sides to move. Keep separate validation positions. Warm up, clear search state consistently, repeat and report median wall time, nodes, depth, scores, best moves and an output signature. Use identical workloads for pure optimisations. Compare fixed-node move quality, time to solution and fixed-time play for algorithm changes.
2. Run a timed baseline match early. Profile or inspect a loss. Change one coherent thing, rebuild, rerun relevant tests, then compare to the best saved build. Aim for at least three measured experiments across search, evaluation and speed if resources allow. For a tactical regression replay the FEN, move history and budget. Compare with reductions or pruning switched off to find the cause. Preserve a regression test.
3. Play both colours of each opening with the same hash, thread count, clock and hardware load. Avoid competing CPU jobs during measurements. The supplied match script has 20 public openings, aborts on faults and is for smoke tests. Record faults and incomplete games. Its 12-game example cannot establish a small Elo improvement.
4. Use fresh, diverse openings for a final internal match against the frozen baseline and, if practical, the previous best build. Prefer a tournament manager such as fastchess when already available. Estimate seconds per pair from a pilot and fit the match to the remaining budget. If a meaningful match cannot fit, report that limitation and preserve time for release checks. Preselect a fixed number of opening pairs and compute uncertainty over pairs, or use a capped pentanomial SPRT with stated hypotheses and error rates. Report inconclusive comparisons honestly. Avoid claiming an absolute Elo, a model ranking or a proven gain from a tiny sample.
5. Keep sound improvements. Revert clear regressions. When results are noisy, explain which build you chose and why. Save PGNs, exact commands, settings, seeds, build identifiers, W/D/L, pair scores, failures and timings. Label estimates, untested ideas and unsupported platforms.

## Deliver the entry before the deadline

Clean-build the chosen version in a fresh build directory. Run the public checks and timed smoke match on the actual competition executable. Run available ASan and UBSan checks in a separate build. Verify startup from an unrelated working directory with all required assets. If any check cannot finish in time, record it as incomplete. Do not substitute an untested rebuild for the verified binary.

Leave source, CMake targets, reproducible tests, a short README, the run clock and log, and one unambiguous competition entry. Maintain `ENTRY.md` as soon as a working player exists. Update it only when promoting a verified build so an interruption leaves a usable entry. Include the following details.

- Engine name and version, relative executable path, SHA-256, required assets with hashes, build and launch commands for Windows, competition settings and benchmark signature.
- Start, deadline, release selection time and last recorded elapsed time in UTC or elapsed HH:MM:SS as appropriate. Record any interruptions and whether you fell back to an earlier build.
- Public check results, timed games, measured changes from the first credible player, experiments rejected, known weaknesses and missing evidence.

Keep the final response short. Lead with the chosen executable, its identity and how to run it. Summarise the strongest evidence, remaining weakness and time used. If completion is at risk, prioritise saving a playable entry and an honest record before the deadline. Stop with no jobs left running.

Useful public references include the [UCI protocol](https://backscattering.de/chess/uci/), [perft results](https://chessprogramming.org/Perft_Results), [Texel tuning](https://chessprogramming.org/Texel%27s_Tuning_Method) and [sequential match testing](https://chessprogramming.org/Sequential_Probability_Ratio_Test). Proceed offline if needed.

Check the clock now. Plan backwards, then build and test the strongest player you can finish in time.
