# Competition entry

| Field | Value |
|---|---|
| Engine | Quillon 1.0 |
| Executable | `releases/final/quillon.exe` |
| SHA-256 | `2345518fdd435883d5442b1a82ac32f70924de10b63346763e6327bea01db0f1` |
| Required assets | none (the network is inside the executable). Source copy: `releases/final/source/nets/quillon.nnue`, SHA-256 `613e77b01318d19d2e98820facd086a9a44496a9d9cea5ae093ec400e0f8664e` |
| Build (Windows, Git Bash, MSYS2 UCRT64 GCC 14.2 on PATH) | `tools/make_release.sh final` (profile guided, `-march=x86-64-v3`, static); it will not overwrite an existing release, so give another name to rebuild; source snapshot in `releases/final/source` |
| Launch | `releases\final\quillon.exe` (UCI on stdin/stdout, works from any directory) |
| Competition settings | `Threads 1`, `Hash 32` (both defaults), pondering off, `Move Overhead 30` (default) |
| Benchmark signature | `bench 12`: 934490 nodes, `ed84d77ca48bf81b` (median 0.38 s, 2.44M nodes/s over 7 runs on an idle i7-14700K) |

The executable needs AVX2, BMI2 and POPCNT and says so at startup if they are missing.
`-DQUILLON_ARCH=portable` builds a plain x86-64 version (same search, about 40% slower).

## Times

Start 2026-12-28T13:56:29Z, deadline 2026-12-28T23:56:29Z (`RUN_CLOCK.json`).
Release built and selected at 08:55 elapsed. Last recorded elapsed: 09:14.
No restart and no fallback. Four context compactions of the session; the clock was kept.
Earlier builds are kept: `releases/fallback-net3` (previous verified release) and
`releases/baseline` (first credible player, classical evaluation).

## Checks on this exact executable (`releases/final/checks`)

- `engine_lab.py check --deep --positions 500` (seed 4049): pass.
- `engine_lab.py check --positions 200 --seed 17011`: pass.
- `search_checks.py`: 6 of 6.
- `bench 12` and startup from an unrelated directory: pass.
- `tools/uci_stress.py` (200 go/stop cycles, tiny and zero clocks, node and time limits, bad input,
  quit and end of input during search): 0 failures.

On the same sources: unit tests 173,040 checks, 0 failures; ASan and UBSan build (WSL GCC 13:
unit tests, bench 9, a UCI session, 45 s of data generation) with no reports; Linux GCC 13.3 and
Clang 18.1.3 builds with 0 warnings, the same benchmark signature and passing unit tests.

## Timed games on this executable

PGNs, result files, commands and openings are in `releases/final/matches`. Openings come from a set of
700 generated for these matches (not used for training or tuning), both colours, one thread and 32 MB
each, 12 games at once on an i7-14700K.
`tools/match.py` ends a game early when both engines agree on it (800 cp for 6 plies, or 8 cp or less
for 12 plies after move 40).

| opponent | time control | games | W / D / L | Elo [95%] | faults |
|---|---|---|---|---|---|
| baseline (smoke, `engine_lab.py`, own openings, one game at a time) | 2 s + 20 ms | 12 | 10 / 2 / 0 | too few | none |
| previous verified release | 5 s + 50 ms | 400 | 166 / 171 / 63 | +92 [+69,+115] | none |
| baseline (first credible player) | 5 s + 50 ms | 100 | 80 / 18 / 2 | +363 [+293,+467] | none |
| previous verified release | 30 s + 300 ms | 48 | 14 / 32 / 2 | +89 [+42,+139] | none |

## Measured changes from the first credible player

Paired matches between successive versions (Elo, 95% interval):

| change | Elo | games, limit per move |
|---|---|---|
| first own-data network against the classical evaluation | +149 [+109,+194] | 200, 10k nodes |
| constants tuned by SPSA (runs 1-2) | +93 [+72,+115] | 712, 10k nodes |
| network on 22.6M positions | +155 [+125,+187] | 388, 8k nodes |
| network on 26.2M positions | +37 [+16,+57] | 600, 8k nodes |
| network on 32.8M positions | +25 [+4,+46] | 600, 8k nodes |
| SPSA run 3 | +57 [+37,+78] | 600, 16k nodes |
| network on 37.7M positions (released) | +15 [-4,+33] | 800, 8k nodes |
| time manager: soft limit divisor 24 to 32 | +13 [-5,+31] | 740, 3 s + 30 ms |
| released constants (halfway values of SPSA run 4) against those before it | +26 [0,+52] | 266, 80k nodes |
| same two | +0.4 [-15,+16] | 914, 5 s + 50 ms |

The last SPSA run (25,000 iterations at 24,000 nodes per move) produced values that measured +47
[+37,+57] at 24,000 nodes and +38 [+10,+66] at 80,000, but -14 [-36,+7] and -21 [-47,+5] when the clock
stopped the searches (5 s + 50 ms). The cause was not found. The released values are halfway between
the old and the tuned ones. At the competition time control that last run shows no proven gain.

## Rejected experiments

- Game results mixed into the training target (several weights and score scales): -9 to -78.
- Network: 768 hidden units (-18 at equal nodes, and slower), 10 or 13 king buckets (-2, -13), a deeper
  output stack (-16, 20% slower), 14 epochs (-17), 7 epochs (-9), batch 8192 (-4), dropping positions
  beyond 3000 centipawns (-8), weight decay 0.1 (-23).
- Search: a history bonus for captures after an all-fail-low node (-7).
- Time manager: soft limit divisor 40 (+0.4 over 32, not adopted).
- The fully tuned SPSA run 4 values (lost on the real clock, see above).

## Known weaknesses and missing evidence

- How the constants behave when the clock, not a node count, ends a search is not understood (above).
- All strength evidence is against earlier versions of this engine. No other engine was played, so there
  is no rating, and self-play differences usually overstate gains against other engines.
- The 30 s + 300 ms evidence is small.
- King, bishop and knight against king is not always converted (4 of 6 random positions at 50 ms per
  move; queen, rook and two bishop endings 6 of 6).
- One thread, no pondering, no tablebases.
- The portable and Linux builds were not match tested.
