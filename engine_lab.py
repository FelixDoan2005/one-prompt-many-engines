#!/usr/bin/env python3
"""Independent UCI checks and small paired chess matches. Python 3.10+.

Install the test-only dependency in a virtual environment:
    python -m pip install chess==1.11.2
Run python engine_lab.py --help for usage. Engine arguments are executable
paths (or .py entry points run by the current Python). No shell is invoked.
Use a tournament manager for long matches or statistical strength claims.
"""
from __future__ import annotations

import argparse
import os
import queue
import random
import re
import subprocess
import sys
import threading
import time
from contextlib import ExitStack
from pathlib import Path

try:
    import chess
    import chess.pgn
except ImportError:
    sys.exit("Install in your test environment with python -m pip install chess==1.11.2")

# Standard perft positions 1-4, https://www.chessprogramming.org/Perft_Results
PERFT = [
    (chess.STARTING_FEN, [20, 400, 8902, 197281, 4865609]),
    ("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
     [48, 2039, 97862, 4085603]),
    ("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", [14, 191, 2812, 43238, 674624]),
    ("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
     [6, 264, 9467, 422333]),
]
SPECIAL = [
    "8/1PQ5/k7/8/K7/8/8/8 w - - 0 1",
    "7k/8/8/r4pPK/8/8/8/8 w - f6 0 2",
    "4r2k/8/8/4PpP1/4K3/8/8/8 w - f6 0 2",
    "7k/8/8/8/8/8/7n/R3K2R w KQ - 0 1",
    "7k/8/5KQ1/8/8/8/8/8 w - - 99 70",
    "7k/8/5KQ1/8/8/8/8/8 b - - 99 70",
    "7k/6Q1/5K2/8/8/8/8/8 b - - 100 70",
]
CLOCK = time.monotonic


class Failure(Exception):
    pass


def require(ok, reason):
    if not ok:
        raise Failure(reason)


def pump(stream, inbox):
    try:
        for line in stream:
            inbox.put(line.strip())
    finally:
        inbox.put(None)


def position(board, history=True):
    if history and board.root().fen() == chess.STARTING_FEN:
        moves = " ".join(m.uci() for m in board.move_stack)
        return "position startpos" + (" moves " + moves if moves else "")
    return "position fen " + board.fen(en_passant="fen")


class Engine:
    """Line-oriented driver. Deadlines include time spent on irrelevant output."""

    def __init__(self, path, hash_mb):
        path = Path(path).expanduser().resolve(strict=True)
        self.name = path.stem
        cmd = ([sys.executable] if path.suffix.lower() == ".py" else []) + [str(path)]
        self.inbox = queue.Queue()
        self.proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     encoding="utf-8", errors="replace", bufsize=1)
        self.reader = threading.Thread(target=pump, args=(self.proc.stdout, self.inbox), daemon=True)
        self.reader.start()
        try:
            self.send("uci")
            end = CLOCK() + 12
            options = set()
            while True:
                line = self.read(end)
                if line == "uciok":
                    break
                if line.startswith("id name "):
                    self.name = line[8:]
                m = re.match(r"option name (.+?) type ", line, re.I)
                if m:
                    options.add(m[1].lower())
            self.settings = {}
            for key, value in (("Threads", 1), ("Hash", hash_mb)):
                if key.lower() in options:
                    self.send(f"setoption name {key} value {value}")
                    self.settings[key] = value
            self.ready(15)
        except BaseException:
            self.close()
            raise

    def send(self, line):
        self.last = line
        self.proc.stdin.write(line + "\n")
        self.proc.stdin.flush()

    def read(self, end):
        left = end - CLOCK()
        if left > 0:
            try:
                line = self.inbox.get(timeout=left)
                require(line is not None, f"{self.name} exited after {self.last!r}")
                return line
            except queue.Empty:
                pass
        raise Failure(f"{self.name} timed out after {self.last!r}")

    def ready(self, seconds=3):
        self.send("isready")
        end = CLOCK() + seconds
        while (line := self.read(end)) != "readyok":
            require(not line.startswith("bestmove"), f"Unexpected {line!r} while awaiting readyok")

    def newgame(self):
        self.send("ucinewgame")
        self.ready(10)

    def best(self, board, seconds, check_pv=False):
        end = CLOCK() + seconds
        while True:
            fields = self.read(end).split()
            if not fields:
                continue
            if fields[0] == "bestmove":
                self.best_received = CLOCK()  # Exclude referee legality checks from the clock.
                require(len(fields) >= 2, "Missing bestmove argument")
                move = fields[1]
                if move == "0000":
                    require(not any(board.legal_moves), f"Null move in playable position {board.fen()}")
                else:
                    require(move in {m.uci() for m in board.legal_moves},
                            f"Illegal bestmove {move} in {board.fen()}")
                return move
            if check_pv and fields[0] == "info" and "pv" in fields and "string" not in fields:
                temp = board.copy(stack=False)
                for uci in fields[fields.index("pv") + 1:]:
                    require(uci != "0000", "Null move in PV")
                    try:
                        temp.push_uci(uci)
                    except ValueError as exc:
                        raise Failure(f"Illegal PV move {uci} in {temp.fen()}") from exc

    def close(self):
        try:
            if self.proc.poll() is None:
                self.send("quit")
                self.proc.wait(timeout=2)
        except (OSError, subprocess.TimeoutExpired):
            self.proc.kill()
            self.proc.wait()
        finally:
            self.reader.join(timeout=1)
            self.proc.stdin.close()
            self.proc.stdout.close()


def divide(engine, board, depth, expected, history=False):
    command = position(board, history)
    engine.send(command)
    engine.send(f"go perft {depth}")
    limit = CLOCK() + (5 if depth == 1 else 90)
    found = {}
    while True:
        raw = engine.read(limit)
        if m := re.fullmatch(r"([a-h][1-8][a-h][1-8][qrbn]?)\s*:\s*(\d+)", raw):
            require(m[1] not in found, f"Duplicate {m[1]} at {command}")
            found[m[1]] = int(m[2])
        elif m := re.fullmatch(r"nodes\s+(\d+)", raw, flags=re.I):
            total = int(m[1])
            break
        elif raw and not raw.startswith("info "):
            raise Failure(f"Expected divide rows and 'nodes N'. Received {raw!r}")
    legal = {m.uci() for m in board.legal_moves}
    require(legal == set(found),
            f"{command} depth {depth} missing {sorted(legal - found.keys())}, "
            f"extra {sorted(found.keys() - legal)}")
    if depth == 1:
        require(all(n == 1 for n in found.values()), f"Depth-1 count other than one at {command}")
    require(total == expected == sum(found.values()),
            f"{command} depth {depth} reported {total}, divide sums to {sum(found.values())}, "
            f"expected {expected}")


def check(engine, args):
    engine.newgame()
    for n, (fen, counts) in enumerate(PERFT, 1):
        board = chess.Board(fen)
        depths = counts if args.deep else counts[:3]
        for depth, expected in enumerate(depths, 1):
            divide(engine, board, depth, expected)
        print(f"PASS perft {n} through depth {len(depths)}", flush=True)
    for i, fen in enumerate(SPECIAL):
        board = chess.Board(fen)
        divide(engine, board, 1, board.legal_moves.count())
        for variant in (board, board.mirror()):
            engine.send(position(variant))
            engine.send("go depth 2")
            move = engine.best(variant, 10, check_pv=True)
            if i in (0, 4):
                variant.push_uci(move)
                require(variant.is_checkmate(), f"Missed mate in one with {move} from {fen} (or mirror)")
            engine.ready()
    print("PASS special positions, legal bestmoves and mirrored tests", flush=True)
    rng = random.Random(args.seed)
    board = chess.Board()
    for i in range(args.positions):
        if board.is_game_over() or board.ply() >= 180:
            board.reset()
        board.push(rng.choice(sorted(board.legal_moves, key=lambda m: m.uci())))
        count = board.legal_moves.count()
        divide(engine, board, 1, count, history=True)
        divide(engine, board, 1, count, history=False)
    print(f"PASS {args.positions} random positions via history and FEN, seed {args.seed}", flush=True)
    board.reset()
    engine.newgame()
    for delay in (0, 0.05, 0.01, 0.1):
        engine.send(position(board))
        engine.send("go infinite")
        if delay:
            time.sleep(delay)
            engine.ready(2)
        engine.send("stop")
        engine.best(board, 2, check_pv=True)
        engine.ready()
    engine.newgame()
    for limit in ("nodes 2000", "movetime 100", "wtime 500 btime 500 winc 0 binc 0 movestogo 20"):
        engine.send(position(board))
        start = CLOCK()
        engine.send("go " + limit)
        engine.best(board, 5 if limit.startswith("nodes") else 1, check_pv=True)
        elapsed = (engine.best_received - start) * 1000
        engine.ready()
        print(f"  go {limit} returned in {elapsed:.1f} ms")
    print("PASS UCI readiness, interruption and basic search smoke tests. Check timing separately.")


# Small, fixed opening pool for exploratory games only. Keep a separate
# set of opening positions for any confirmatory match.
OPENINGS = """
e4 e5 Nf3 Nc6 Bb5 a6 Ba4 Nf6 O-O Be7
e4 e5 Nf3 Nc6 Bc4 Bc5 c3 Nf6 d3 d6
e4 e5 Nf3 Nc6 d4 exd4 Nxd4 Nf6
e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 a6
e4 c5 Nf3 Nc6 Bb5 g6 O-O Bg7
e4 e6 d4 d5 Nc3 Bb4 e5 c5
e4 c6 d4 d5 e5 Bf5 Nf3 e6
e4 d6 d4 Nf6 Nc3 g6 Be3 Bg7
d4 d5 c4 e6 Nc3 Nf6 Bg5 Be7
d4 d5 c4 c6 Nf3 Nf6 Nc3 dxc4 a4 Bf5
d4 Nf6 c4 e6 Nc3 Bb4 e3 O-O
d4 Nf6 c4 g6 Nc3 Bg7 e4 d6
d4 Nf6 c4 g6 Nc3 d5 cxd5 Nxd5 e4 Nxc3 bxc3 Bg7
d4 Nf6 c4 e6 g3 d5 Bg2 Be7
d4 d5 Nf3 Nf6 Bf4 c5 e3 Nc6
d4 f5 g3 Nf6 Bg2 g6 Nf3 Bg7
c4 e5 Nc3 Nf6 Nf3 Nc6 g3 Bb4
c4 c5 Nc3 Nc6 g3 g6 Bg2 Bg7
Nf3 d5 g3 Nf6 Bg2 c6 O-O Bf5
Nf3 Nf6 c4 e6 g3 d5 Bg2 dxc4
""".strip().splitlines()


def play(white, black, opening, args, output, number):
    b = chess.Board()
    for san in opening.split():
        b.push_san(san)
    clocks = [float(args.base_ms)] * 2
    result, reason = "*", "unfinished"
    try:
        white.newgame()
        black.newgame()
        while True:
            outcome = b.outcome()
            if outcome:
                result, reason = outcome.result(), outcome.termination.name
                break
            if b.is_repetition(3) or b.is_fifty_moves():
                result, reason = "1/2-1/2", "threefold or fifty moves on board"
                break
            if b.ply() >= 500:
                result, reason = "1/2-1/2", "500-ply test cap"
                break
            side = b.turn
            engine = white if side else black
            limit = (f"go wtime {max(1, int(clocks[1]))} btime {max(1, int(clocks[0]))} "
                     f"winc {args.inc_ms} binc {args.inc_ms}")
            engine.send(position(b))
            start = CLOCK()
            engine.send(limit)
            uci = engine.best(b, clocks[side] / 1000 + 2)
            elapsed = (engine.best_received - start) * 1000
            clocks[side] -= elapsed
            require(clocks[side] >= 0,
                    f"{engine.name} exceeded clock by {-clocks[side]:.1f} ms at {b.fen()}")
            clocks[side] += args.inc_ms
            b.push_uci(uci)
    except (Failure, OSError) as exc:
        reason = f"aborted at ply {b.ply()} for {('White' if b.turn else 'Black')} - {exc}"
        raise Failure(f"Game {number} {reason}") from exc
    finally:
        game = chess.pgn.Game.from_board(b)
        game.headers.update({"Event": "Local paired smoke match", "Round": str(number),
                             "White": white.name, "Black": black.name, "Result": result,
                             "Termination": reason.replace('"', "'").replace("\n", " "),
                             "TimeControl": f"{args.base_ms/1000:g}+{args.inc_ms/1000:g}",
                             "OpeningLine": opening})
        print(game, file=output, end="\n\n", flush=True)
    print(f"  Game {number:2}  {result:7}  {reason} in {b.ply()} plies", flush=True)
    return {"1-0": 2, "1/2-1/2": 1, "0-1": 0}[result]


def match(new, base, args, resources):
    output = resources.enter_context(open(args.out, "x", encoding="utf-8"))
    openings = random.Random(args.seed).sample(OPENINGS, args.pairs)
    scores, pairs = [0, 0, 0], [0] * 5
    print(f"Seed {args.seed}, clocks {args.base_ms}+{args.inc_ms} ms. Saving {args.out}.")
    print("Draws on threefold, 50 moves, dead material, stalemate or 500 plies. Faults abort.")
    for i, opening in enumerate(openings):
        print(f"Pair {i+1}  {opening}", flush=True)
        pts = 0
        for j in range(2):
            is_white = (i + j) % 2 == 0
            white, black = (new, base) if is_white else (base, new)
            white_score = play(white, black, opening, args, output, 2*i + j + 1)
            score = white_score if is_white else 2 - white_score
            scores[score] += 1
            pts += score
        pairs[pts] += 1
        print(f"  Candidate W/D/L {scores[2]}/{scores[1]}/{scores[0]}, "
              f"pair counts (0 to 2) {pairs}", flush=True)
    print("Exploratory only. Use fresh openings and a larger controlled match for strength claims.")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    subs = parser.add_subparsers(dest="mode", required=True)
    verify = subs.add_parser("check", help="Check UCI, legal moves and perft",
                             description="Requires 'go perft D' with 'e2e4: N' rows then 'nodes N'.")
    verify.add_argument("engine")
    verify.add_argument("--positions", type=int, default=100)
    verify.add_argument("--deep", action="store_true", help="Run all 18 totals instead of depths 1 to 3")
    games = subs.add_parser("match", help="Exploratory paired match between two UCI binaries")
    games.add_argument("candidate")
    games.add_argument("baseline")
    games.add_argument("--pairs", type=int, default=4)
    games.add_argument("--base-ms", type=int, default=2000)
    games.add_argument("--inc-ms", type=int, default=20)
    games.add_argument("--out", default="smoke.pgn", help="New output file, never overwritten")
    for p in (verify, games):
        p.add_argument("--seed", type=int, default=4049)
        p.add_argument("--hash-mb", type=int, default=32, help="Requested Hash option if advertised")
    args = parser.parse_args()
    require(args.hash_mb > 0, "Hash must be positive")
    with ExitStack() as resources:
        def launch(path, label):
            engine = Engine(path, args.hash_mb)
            resources.callback(engine.close)
            print(f"{label} {path}  {engine.name}  requested {engine.settings or 'defaults'}")
            return engine

        if args.mode == "check":
            require(args.positions >= 0, "Negative position count")
            check(launch(args.engine, "Testing"), args)
        else:
            require(1 <= args.pairs <= len(OPENINGS), f"Use 1 to {len(OPENINGS)} pairs")
            require(args.base_ms > 0 and args.inc_ms >= 0, "Invalid clock")
            require(not os.path.exists(args.out), f"Choose a new --out path. {args.out} already exists")
            new = launch(args.candidate, "Candidate")
            base = launch(args.baseline, "Baseline")
            if new.settings != base.settings:
                print("WARNING: supported settings differ. Verify effective limits before comparing.")
            if new.name == base.name:
                new.name += " (candidate)"
                base.name += " (baseline)"
            match(new, base, args, resources)


if __name__ == "__main__":
    try:
        main()
    except (Failure, OSError, ValueError) as error:
        sys.exit(f"FAIL - {error}")
