#!/usr/bin/env python3
"""Independent search regressions for an orthodox UCI engine.

Python 3.10+, chess==1.11.2. Run with "python search_checks.py PATH_TO_ENGINE".
These are public development cases. Never use them to rank playing strength.
"""

import argparse
import asyncio
from pathlib import Path
import sys

try:
    import chess
    import chess.engine
except ImportError:
    sys.exit("Use the referee's test environment, with python -m pip install chess==1.11.2")


# (description, FEN, unique move, mate distance in moves if required).
# Each is also tested with ranks and piece colours reversed.
CASES = (
    ("quiet mate in two", "8/8/8/1Q6/8/8/8/k2K3b w - - 0 1", "d1c1", 2),
    ("quiet mate in three", "8/8/8/8/k7/8/5Q2/2K5 w - - 0 1", "f2b6", 3),
    ("only defence to immediate mate", "7k/8/6K1/8/2R2Q2/8/8/6b1 b - - 0 1", "g1c5", None),
)


def positions():
    for label, fen, move, distance in CASES:
        b = chess.Board(fen)
        m = chess.Move.from_uci(move)
        yield label, b, m, distance
        yield label + " (reversed)", b.mirror(), chess.Move(
            chess.square_mirror(m.from_square), chess.square_mirror(m.to_square)
        ), distance


async def run_test(engine, board, expected, distance):
    errors = []
    # Changing game object makes the UCI client request a new game each time.
    result = await asyncio.wait_for(
        engine.play(board, chess.engine.Limit(depth=6), game=object(), info=chess.engine.INFO_ALL),
        timeout=30
    )
    if result.move != expected:
        errors.append(f"expected {expected}, got {result.move}")
    score = result.info.get("score")
    if distance is not None:
        actual = score.pov(board.turn).mate() if score is not None else None
        if actual != distance:
            errors.append(f"expected UCI mate {distance}, got {score}")
    pv = result.info.get("pv", [])
    if not pv or pv[0] != result.move:
        errors.append("missing PV or first move differs from bestmove")
    replay = board.copy()
    for move in pv:
        if not replay.is_legal(move):
            errors.append(f"illegal PV move {move}")
            break
        replay.push(move)
    return errors


async def main():
    args = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    args.add_argument("engine", help="Path to a local executable or a .py UCI entry point")
    path = Path(args.parse_args().engine).expanduser().resolve(strict=True)
    command = [sys.executable, str(path)] if path.suffix.lower() == ".py" else [str(path)]
    failures = 0
    transport, engine = await asyncio.wait_for(chess.engine.popen_uci(command), timeout=15)
    try:
        options = {}
        for key, value in (("Hash", 32), ("Threads", 1)):
            if key in engine.options:
                options[key] = value
        await asyncio.wait_for(engine.configure(options), timeout=10)
        print(f"Requested {options or 'engine defaults'} at depth 6. Verify the effective settings.")
        for name, board, expected, distance in positions():
            errors = await run_test(engine, board, expected, distance)
            if errors:
                failures += 1
                print(f"FAIL {name} | {board.fen()} | {', '.join(errors)}", flush=True)
            else:
                print(f"PASS {name} | {expected}", flush=True)
        await asyncio.wait_for(engine.quit(), timeout=3)
    finally:
        transport.close()
        await asyncio.sleep(0.05)
    print(f"{failures} failures in {2*len(CASES)} public search cases.")
    return int(bool(failures))


if __name__ == "__main__":
    try:
        sys.exit(asyncio.run(main()))
    except (OSError, ValueError, asyncio.TimeoutError, chess.engine.EngineError) as exc:
        sys.exit(f"FAIL {type(exc).__name__} - {exc}")
