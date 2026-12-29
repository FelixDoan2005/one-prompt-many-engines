# One Prompt, Many Engines

**Which AI model can build the strongest chess engine from scratch in ten hours?**

I’m giving six models the same three files, the same PC and one instruction to build a chess engine. Each model gets up to ten hours to write the code, find bugs, play games and decide which changes are worth keeping. Then I freeze the executables and play them against each other.

I also want to see **how each model spends its time**. The first entry, Larkspur, won 192 of 200 games against its first working version. Against a version built roughly two hours before the finish, it scored just 51.25% at the same time control. What did those last two hours buy?

**2 of 6 engines complete** · [Entries](#entries) · [Standings](#tournament-standings) · [Rules](#how-the-experiment-works) · [First run](#larkspur-10) · [Second run](#quillon-10) · [Reproduce a run](#reproduce-a-run)

## Entries

| Model | Effort | Engine | Time used | Tokens used | Estimated cost |
|---|---|---|---:|---:|---:|
| Claude Opus 5.6 | Max | [Larkspur 1.0][larkspur] | 9h 34m | 3,693,082 | $45.55 |
| Claude Sonnet 5.6 | Max | [Quillon 1.0][quillon] | 9h 15m | 2,321,618 | $14.33 |
| Claude Opus 5.5 | Max | | | | |
| Claude Sonnet 5.5 | Max | | | | |
| Claude Haiku 5.5 | Max | | | | |
| GPT-6.3 ASTRA | Max | | | | |

Token usage includes uncached input, cache creation, output and
reasoning tokens consumed during the original development run.
Cache reads and post-experiment activity are excluded.

Estimated costs are calculated using each provider's published
API pricing at the time of the experiment, excluding cache reads.
These figures do not represent actual subscription charges.

## Tournament standings

The tournament has yet to start. Only games between the frozen entries count here. Development matches for [Larkspur](#development-matches) and [Quillon](#development-matches-1) are recorded separately.

| Rank | Model | Games | Wins | Draws | Losses | Points | Score |
|---:|---|---:|---:|---:|---:|---:|---:|
| | Claude Opus 5.6 | | | | | | |
| | Claude Sonnet 5.6 | | | | | | |
| | Claude Opus 5.5 | | | | | | |
| | Claude Sonnet 5.5 | | | | | | |
| | Claude Haiku 5.5 | | | | | | |
| | GPT-6.3 ASTRA | | | | | | |

A win earns **1 point**, a draw **½** and a loss **0**. Score is points divided by games played. A crash, illegal move or time forfeit counts as a loss.

<details>
<summary><strong>Head-to-head results for all 15 matchups</strong></summary>

Read across each row for that engine’s score against each opponent. The two scores for a matchup add up to 100%.

| Model | Opus 5.6 | Sonnet 5.6 | Opus 5.5 | Sonnet 5.5 | Haiku 5.5 | ASTRA |
|---|---:|---:|---:|---:|---:|---:|
| **Opus 5.6** | — | | | | | |
| **Sonnet 5.6** | | — | | | | |
| **Opus 5.5** | | | — | | | |
| **Sonnet 5.5** | | | | — | | |
| **Haiku 5.5** | | | | | — | |
| **ASTRA** | | | | | | — |

</details>

### Match format

Six engines give **15 distinct matchups** in a round robin. Each pair plays every assigned opening twice, swapping colours for the second game. This gives both engines the chance to play the stronger side of an uneven opening.

| Setting | Main tournament |
|---|---|
| Time control | 5 seconds per side, plus 50 ms after each move |
| Search threads | 1 per engine |
| Transposition table | 32 MiB per engine |
| Pondering | Off, so engines cannot think during the opponent’s turn |
| Openings | Held back from development, with the same set for each matchup |
| Hardware | Same machine and comparable CPU load for both players |
| Engine settings | Frozen competition defaults apart from the shared limits above |

The proposed schedule is **50 opening pairs per matchup**. That gives 100 games per matchup, 500 per engine and 1,500 games overall. Any longer games at 30 seconds plus 300 ms per move will be reported separately.

A small lead can come down to a few openings. When estimating uncertainty, the two games from each opening belong together. A 95% interval for an Elo difference that includes zero leaves the ordering uncertain.

## How the experiment works

I run the models one at a time on the same Windows PC with an **Intel Core i7-14700K**. During development, a model can use multiple cores for compiling, training and self-play. In the tournament, each engine gets one search thread.

### What each model receives

Every run starts from commit [`4aa7abd`][start] in a fresh workspace. It contains exactly three files.

| File | Purpose |
|---|---|
| [ENGINE.md](./ENGINE.md) | The full engineering brief, competition rules, time budget and acceptance tests |
| [engine_lab.py](./engine_lab.py) | Checks legal moves, move counts and UCI behaviour, and runs short paired matches |
| [search_checks.py](./search_checks.py) | Tests forced mates, the only defence to an immediate mate and the same positions with colours reversed |

The brief gives detailed engineering guidance. It suggests a search architecture, evaluation techniques and a testing strategy. Each model decides what to implement, how to tune it and what to cut when time runs short.

### The single prompt

I send the same message at the start of each run.

```text
Your first action must be to record the current UTC time as the start of your strict 10-hour wall-clock budget.

Read ENGINE.md in full and execute it autonomously. Plan your approach around the remaining time to maximise the playing strength of your final engine.

You must finish within the deadline. Begin now.
```

“One prompt” means one development request. The model can use its tools repeatedly to edit files, compile the engine, run tests, inspect losses and train an evaluator. I give no follow-up engineering advice during the run.

### Rules and deadline

- **Build from scratch.** Write an original C++20 engine using CMake. Implement the board, legal move generator, search, evaluation, time management and Universal Chess Interface (UCI).
- **Use published ideas responsibly.** Standard algorithms are allowed. Reading or porting another engine’s source, including Stockfish’s, is prohibited. So are borrowed weights, tuned tables, evaluations and move choices.
- **Work independently.** No help from other agents, prior entries or previous runs. Independent rules libraries and match managers are allowed for testing.
- **Train within the budget.** A model can use a hand-written evaluation or train its own network. All training and tuning must finish within the same ten hours, using local compute. At play time the engine must run without external chess libraries, opening books, tablebases or remote services.
- **Count elapsed time.** The first clock reading sets a fixed UTC deadline 36,000 seconds later. Planning, permission waits, rate limits, interruptions, testing and delivery all count. Resuming a session never resets the clock.
- **Freeze the entry.** Keep the first credible player as a baseline and save the best verified build separately. Only a build completed before the deadline is eligible. Later documentation, privacy cleanup and verification must preserve the competition executable and weights.

## What the models built

| Model | Search | Evaluation | Training positions | Public checks |
|---|---|---|---:|---|
| Claude Opus 5.6 | Principal variation search | Self-trained NNUE | ~355 million | Passed |
| Claude Sonnet 5.6 | Principal variation search | Self-trained NNUE | ~37.7 million | Passed |
| Claude Opus 5.5 | | | | |
| Claude Sonnet 5.5 | | | | |
| Claude Haiku 5.5 | | | | |
| GPT-6.3 ASTRA | | | | |

The public checks catch mistakes such as illegal moves, broken handling of check or a missed forced mate. Playing strength comes from the tournament. Search depth and nodes per second help diagnose a particular engine, but engines can do very different amounts of work per node.

### Larkspur 1.0

[Source][larkspur] · [Download][larkspur-release] · [Competition entry][entry] · [Development log][log] · [Experiment report][report] · [Games][games]

Claude Opus 5.6 finished in Claude Code with **26 minutes to spare**. Larkspur uses bitboards, iterative deepening and principal variation search. Its neural evaluator, an efficiently updatable neural network (NNUE), was trained from scratch on about 355 million positions from its own games. The 1.6 MB network is embedded in the Windows executable.

One benefit of the final hours was better time management. An earlier build lost 7 of 312 games on time under heavy CPU load. After a change to the time reserve, the final build lost none of 192 games on time under the same load. One clock still fell to 23 ms. Those games tested reliability and are excluded from the standings.

#### Development matches

These results compare the frozen Larkspur release with two earlier versions from the same run. The score and Elo difference are from the final engine’s perspective.

| Opponent | Clock | Games | W / D / L | Score | Relative Elo (95% interval) |
|---|---|---:|---:|---:|---:|
| First credible build | 5 s + 50 ms | 200 | 192 / 7 / 1 | 97.75% | +655 [+561, +864] |
| Earlier build at 21:53 UTC | 5 s + 50 ms | 400 | 103 / 204 / 93 | 51.25% | +8.7 [−9.8, +27.2] |
| Earlier build at 21:53 UTC | 30 s + 300 ms | 40 | 9 / 25 / 6 | 53.75% | +26.1 [−23.8, +77.1] |

The final build clearly beat its first working opponent. The two matches against the later build were too close to establish a gain. **The +655 Elo figure is relative to Larkspur’s own baseline.** Each model builds a different baseline, so these gains cannot establish an absolute rating or rank the entries.

<details>
<summary><strong>Run and verify Larkspur on Windows</strong></summary>

From a clone of this repository, check out the engine branch and verify the competition file in PowerShell.

```powershell
git switch engine/claude-opus-5.6-max
Get-FileHash .\release\larkspur.exe -Algorithm SHA256
.\release\larkspur.exe bench 12
```

| Check | Expected result |
|---|---|
| SHA-256 | `5ceacabbf1481da7a796c5a4e7cbaead44b0ef6e17d31dc8752191e0f43b2596` |
| Depth 12 benchmark, optimised path | 708,847 nodes |
| Depth 12 benchmark, portable path | 704,301 nodes |

Add `release\larkspur.exe` to a UCI-compatible chess interface to play. The executable runs on its own. The [branch README][build] includes Windows and Linux build instructions.

A clean Windows rebuild with GCC 14.2.0 reproduced the release byte for byte. The original raw training positions were removed after the run. The saved weights allow the engine to be rebuilt, while retraining on fresh games can produce a different network.

</details>

### Quillon 1.0

[Source][quillon] · [Download][quillon-release] · [Competition entry][quillon-entry] · [Development log][quillon-log] · [Games][quillon-games]

Claude Sonnet 5.6 finished in Claude Code with **45 minutes to spare**. Quillon uses bitboards, iterative deepening and principal variation search. Its NNUE was trained from scratch on about 37.7 million positions from its own games. The 5.5 MB network is embedded in the Windows executable.

The puzzle of the final hours was tuning. Settings from the last tuning run gained 47 Elo when each move was limited to 24,000 positions, but measured 14 and 21 Elo worse when the clock ended the search. The model did not find the cause, and released values halfway between the old and new ones. That last run shows no proven gain at the tournament time control.

#### Development matches

These results compare the frozen Quillon release with two earlier versions from the same run. The score and Elo difference are from the final engine’s perspective.

| Opponent | Clock | Games | W / D / L | Score | Relative Elo (95% interval) |
|---|---|---:|---:|---:|---:|
| First credible build | 5 s + 50 ms | 100 | 80 / 18 / 2 | 89.00% | +363 [+293, +467] |
| Earlier build at about 17:00 UTC | 5 s + 50 ms | 400 | 166 / 171 / 63 | 62.88% | +91.5 [+68.7, +115.2] |
| Earlier build at about 17:00 UTC | 30 s + 300 ms | 48 | 14 / 32 / 2 | 62.50% | +89 [+42, +139] |

The earlier build in the last two rows was made about six hours before the final one, so these gains cover much more development than Larkspur’s comparison with its later build. **All three Elo figures are relative to Quillon’s own earlier versions.** They cannot establish an absolute rating or rank the entries.

<details>
<summary><strong>Run and verify Quillon on Windows</strong></summary>

Download `quillon.exe` from the [release page][quillon-release], then run these commands in PowerShell from the folder that holds it.

```powershell
Get-FileHash .\quillon.exe -Algorithm SHA256
.\quillon.exe bench 12
```

| Check | Expected result |
|---|---|
| SHA-256 | `2345518fdd435883d5442b1a82ac32f70924de10b63346763e6327bea01db0f1` |
| Depth 12 benchmark, optimised path | 934,490 nodes |
| Depth 12 benchmark, portable path | 934,490 nodes |

Add `quillon.exe` to a UCI-compatible chess interface to play. It needs a CPU with AVX2, BMI2 and POPCNT, and runs on its own. The [branch README][quillon-build] includes Windows and Linux build instructions.

A fresh clone of the branch, built on Windows with GCC 14.2.0, gave the same benchmark result.

</details>

## Reproduce a run

The `main` branch holds the common brief, public tests and results. Each engine lives on a separate branch such as `engine/claude-opus-5.6-max`. To repeat the experiment, export only the original three files into a new directory outside the clone. This keeps the other entries and their Git history out of the model’s workspace.

```powershell
git archive --format=zip --output=../engine-starter.zip 4aa7abd ENGINE.md engine_lab.py search_checks.py
Expand-Archive -Path ../engine-starter.zip -DestinationPath ../fresh-engine-run
```

Open the fresh directory in a new coding session, select the model and its highest effort setting, and send the [single prompt](#the-single-prompt). Record the model, coding tool, machine, start time, interruptions and final executable hash. Use an independent timer to enforce the cutoff. The prompt asks the model to check its clock, but it cannot automatically stop a running process.

<details>
<summary><strong>Run the public checks on a completed engine</strong></summary>

Use Python 3.10 or newer in a test environment. Set `$engine` to the executable path. The engine must support the `go perft` diagnostic described in the brief.

```powershell
python -m pip install chess==1.11.2
$engine = ".\release\larkspur.exe"
python engine_lab.py check $engine --deep --positions 500 --seed 4049
python engine_lab.py check $engine --deep --positions 500 --seed 17011
python search_checks.py $engine
```

The 20 openings supplied with the test script are for development. The official tournament uses a separate opening set.

</details>

## What the results can tell us

The tournament asks which **submitted engine** played best under these conditions. One run per model leaves room for luck in implementation choices, training data and testing. Different coding tools, rate limits and reasoning settings can also change how much work fits into ten hours. Repeating the runs would show how consistently each model produces a strong player.

[start]: https://github.com/FelixDoan2005/one-prompt-many-engines/commit/4aa7abd
[larkspur]: https://github.com/FelixDoan2005/one-prompt-many-engines/tree/engine/claude-opus-5.6-max
[entry]: https://github.com/FelixDoan2005/one-prompt-many-engines/blob/engine/claude-opus-5.6-max/ENTRY.md
[log]: https://github.com/FelixDoan2005/one-prompt-many-engines/blob/engine/claude-opus-5.6-max/RUN_LOG.md
[report]: https://github.com/FelixDoan2005/one-prompt-many-engines/blob/engine/claude-opus-5.6-max/EXPERIMENT_REPORT.md
[games]: https://github.com/FelixDoan2005/one-prompt-many-engines/tree/engine/claude-opus-5.6-max/matches
[build]: https://github.com/FelixDoan2005/one-prompt-many-engines/blob/engine/claude-opus-5.6-max/README.md
[larkspur-release]: https://github.com/FelixDoan2005/one-prompt-many-engines/releases/tag/larkspur-v1.0
[quillon]: https://github.com/FelixDoan2005/one-prompt-many-engines/tree/engine/claude-sonnet-5.6-max
[quillon-release]: https://github.com/FelixDoan2005/one-prompt-many-engines/releases/tag/quillon-v1.0
[quillon-entry]: https://github.com/FelixDoan2005/one-prompt-many-engines/blob/engine/claude-sonnet-5.6-max/ENTRY.md
[quillon-log]: https://github.com/FelixDoan2005/one-prompt-many-engines/blob/engine/claude-sonnet-5.6-max/RUN_LOG.md
[quillon-games]: https://github.com/FelixDoan2005/one-prompt-many-engines/tree/engine/claude-sonnet-5.6-max/releases/final/matches
[quillon-build]: https://github.com/FelixDoan2005/one-prompt-many-engines/blob/engine/claude-sonnet-5.6-max/README.md
