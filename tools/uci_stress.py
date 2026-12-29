#!/usr/bin/env python3
"""UCI robustness checks: go/stop cycles, tiny clocks, node and time limits,
isready during search, bad input, quit and EOF while searching.

Usage: python tools/uci_stress.py ENGINE [--cycles 200]
Needs python-chess (the version the public scripts use) for legality checks.
"""
import argparse
import os
import queue
import random
import re
import subprocess
import sys
import threading
import time

import chess

FAILURES = []


def check(ok, what):
    if not ok:
        FAILURES.append(what)
        print("FAIL", what, flush=True)


class Engine:
    def __init__(self, path):
        self.p = subprocess.Popen([os.path.abspath(path)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  text=True, bufsize=1)
        self.lines = queue.Queue()
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for line in self.p.stdout:
            self.lines.put((time.perf_counter(), line.rstrip("\n")))

    def send(self, text):
        self.p.stdin.write(text + "\n")
        self.p.stdin.flush()

    def wait(self, prefix, timeout=10.0):
        """Returns (arrival time, line, skipped lines) of the next line starting with prefix."""
        seen = []
        end = time.perf_counter() + timeout
        while True:
            left = end - time.perf_counter()
            if left <= 0:
                return None, None, seen
            try:
                t, line = self.lines.get(timeout=left)
            except queue.Empty:
                return None, None, seen
            if line.startswith(prefix):
                return t, line, seen
            seen.append(line)

    def go(self, command, board, label, limit_s, timeout=20.0):
        start = time.perf_counter()
        self.send(command)
        t, line, info = self.wait("bestmove", timeout)
        if line is None:
            check(False, f"{label}: no bestmove after {command}")
            return None, []
        check(t - start <= limit_s, f"{label}: {command} took {t - start:.3f} s (limit {limit_s})")
        move = line.split()[1]
        if board is not None:
            legal = {m.uci() for m in board.legal_moves}
            check(move in legal or (not legal and move == "0000"), f"{label}: illegal bestmove {move} in {board.fen()}")
        return move, info


def random_line(rng, plies):
    board = chess.Board()
    moves = []
    for _ in range(plies):
        legal = list(board.legal_moves)
        if not legal:
            break
        m = rng.choice(legal)
        board.push(m)
        moves.append(m.uci())
    return board, "position startpos" + (" moves " + " ".join(moves) if moves else "")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("engine")
    ap.add_argument("--cycles", type=int, default=200)
    args = ap.parse_args()
    rng = random.Random(20261228)

    e = Engine(args.engine)
    e.send("uci")
    check(e.wait("uciok")[1] is not None, "uciok")
    e.send("setoption name Hash value 32")
    e.send("isready")
    check(e.wait("readyok")[1] is not None, "readyok")

    # go infinite / stop, with isready during some searches
    for i in range(args.cycles):
        if i % 50 == 0:
            e.send("ucinewgame")
        board, pos = random_line(rng, rng.randrange(0, 80))
        e.send(pos)
        e.send("go infinite")
        time.sleep(rng.random() * 0.02)
        if i % 4 == 0:
            start = time.perf_counter()
            e.send("isready")
            t, line, _ = e.wait("readyok", 5)
            check(line is not None and t - start < 0.2, f"cycle {i}: isready during search")
        if board.legal_moves.count() == 0:
            time.sleep(0.01)
        e.go("stop", board, f"cycle {i}", 0.25)

    # tiny and odd clocks must still produce a legal move quickly
    clocks = ["wtime 1 btime 1", "wtime 0 btime 0", "wtime -20 btime -20", "wtime 30 btime 30 winc 50 binc 50",
              "wtime 100 btime 100 winc 1 binc 1", "wtime 40 btime 40 movestogo 1", "movetime 1",
              "wtime 5 btime 5 winc 0 binc 0"]
    for i, clock in enumerate(clocks * 5):
        board, pos = random_line(rng, rng.randrange(0, 60))
        e.send(pos)
        e.go("go " + clock, board, f"tiny clock {i}", 0.25)

    # movetime and normal clock budgets
    for movetime in (50, 100, 300, 1000):
        board, pos = random_line(rng, 20)
        e.send(pos)
        e.go(f"go movetime {movetime}", board, f"movetime {movetime}", movetime / 1000 + 0.02)
    for clock, limit in (("wtime 5000 btime 5000 winc 50 binc 50", 1.2),
                         ("wtime 30000 btime 30000 winc 300 binc 300", 8.0),
                         ("wtime 1000 btime 1000 movestogo 2", 0.95)):
        board, pos = random_line(rng, 16)
        e.send(pos)
        e.go("go " + clock, board, f"clock {clock}", limit)

    # node limits are respected
    for nodes in (1, 100, 5000, 200000):
        board, pos = random_line(rng, 12)
        e.send("ucinewgame")
        e.send(pos)
        _, info = e.go(f"go nodes {nodes}", board, f"nodes {nodes}", 10)
        counts = [int(m.group(1)) for line in info for m in [re.search(r" nodes (\d+)", line)] if m]
        # the first iteration is always completed, so allow a little slack
        if counts:
            check(counts[-1] <= nodes + 200, f"nodes {nodes}: reported {counts[-1]}")

    # no legal move, searchmoves, bad input
    board = chess.Board("7k/5KQ1/8/8/8/8/8/8 b - - 0 1")
    e.send("position fen " + board.fen())
    e.go("go wtime 1000 btime 1000", board, "checkmated", 0.25)
    e.send("position fen 8/8/8 w - - 0 1")
    e.send("position fen this is not a fen")
    e.send("position startpos moves e2e4 e2e4 zz99")
    board = chess.Board()
    board.push_uci("e2e4")
    e.go("go depth 4", board, "illegal move in list", 5)
    e.send("position startpos")
    move, _ = e.go("go depth 5 searchmoves a2a3 h2h3", chess.Board(), "searchmoves", 5)
    check(move in ("a2a3", "h2h3"), f"searchmoves gave {move}")
    e.send("setoption name Hash value 1")
    e.send("setoption name Hash value 32")
    e.send("nonsense command")
    e.send("isready")
    check(e.wait("readyok")[1] is not None, "readyok after bad input")

    # quit while searching
    e.send("position startpos")
    e.send("go infinite")
    time.sleep(0.05)
    e.send("quit")
    try:
        e.p.wait(timeout=2)
    except subprocess.TimeoutExpired:
        check(False, "quit while searching did not exit")
        e.p.kill()

    # end of input while searching
    e2 = Engine(args.engine)
    e2.send("position startpos")
    e2.send("go wtime 60000 btime 60000")
    time.sleep(0.05)
    e2.p.stdin.close()
    try:
        e2.p.wait(timeout=5)
    except subprocess.TimeoutExpired:
        check(False, "EOF while searching did not exit")
        e2.p.kill()
    check(e2.p.returncode == 0, f"EOF exit code {e2.p.returncode}")

    print(f"{len(FAILURES)} failures")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    sys.exit(main())
