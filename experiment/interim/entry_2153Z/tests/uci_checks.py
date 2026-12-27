#!/usr/bin/env python3
"""UCI protocol, clock and shutdown checks. Uses only the standard library.

    python tests/uci_checks.py PATH_TO_ENGINE
"""
import os
import queue
import re
import subprocess
import sys
import threading
import time

path = os.path.abspath(sys.argv[1])
failures = 0


class Engine:
    def __init__(self):
        self.p = subprocess.Popen([path], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        self.q = queue.Queue()
        threading.Thread(target=self.pump, daemon=True).start()

    def pump(self):
        for line in self.p.stdout:
            self.q.put((time.perf_counter(), line.strip()))
        self.q.put((time.perf_counter(), None))

    def send(self, *lines):
        for s in lines:
            self.p.stdin.write(s + "\n")
        self.p.stdin.flush()
        return time.perf_counter()

    def until(self, prefix, seconds=10):
        """Lines up to the first starting with prefix, and its arrival time."""
        seen, end = [], time.perf_counter() + seconds
        while True:
            t, line = self.q.get(timeout=max(0.001, end - time.perf_counter()))
            if line is None:
                raise RuntimeError(f"engine exited while waiting for {prefix}")
            seen.append(line)
            if line.startswith(prefix):
                return t, seen

    def quiet(self, seconds):
        time.sleep(seconds)
        out = []
        while not self.q.empty():
            out.append(self.q.get()[1])
        return out


def check(ok, name, detail=""):
    global failures
    failures += not ok
    print(("PASS " if ok else "FAIL ") + name + (f"  {detail}" if detail else ""), flush=True)


def number(lines, key):
    for line in reversed(lines):
        m = re.search(rf" {key} (-?\d+)", line)
        if m:
            return int(m[1])
    return None


e = Engine()
e.send("uci")
_, head = e.until("uciok")
check(any(l.startswith("id name") for l in head) and any("name Hash type spin" in l for l in head), "identification")
check(any("Move Overhead" in l for l in head), "configurable move overhead")

for mb in (1, 32, 128, 32):
    e.send(f"setoption name Hash value {mb}", "setoption name Threads value 1", "isready")
    e.until("readyok")
check(True, "hash sizes 1, 32 and 128")

# isready must be answered during a search, and infinite searches must wait.
e.send("position startpos moves e2e4 e7e5", "go infinite")
worst = 0
for _ in range(20):
    t0 = e.send("isready")
    t1, _ = e.until("readyok")
    worst = max(worst, t1 - t0)
check(worst < 0.05, "isready while searching", f"slowest {1000 * worst:.1f} ms")
t0 = e.send("stop")
t1, lines = e.until("bestmove")
check(t1 - t0 < 0.05, "stop latency", f"{1000 * (t1 - t0):.1f} ms")
check("bestmove" not in " ".join(e.quiet(0.1)), "exactly one bestmove")

e.send("position fen 8/8/8/1Q6/8/8/8/k2K3b w - - 0 1", "go infinite")
time.sleep(0.4)
early = e.quiet(0)
check(not any(l.startswith("bestmove") for l in early), "solved infinite search waits for stop")
e.send("stop")
e.until("bestmove")

slowest = 0
for i in range(200):
    e.send("position startpos", "go infinite")
    if i % 4 == 0:
        time.sleep(0.002)
    t0 = e.send("stop")
    t1, lines = e.until("bestmove", 2)
    slowest = max(slowest, t1 - t0)
check(slowest < 0.1 and not e.quiet(0.05), "200 rapid go/stop cycles", f"slowest {1000 * slowest:.1f} ms")

for n in (1, 500, 20000, 300000):
    e.send("ucinewgame", "position startpos moves d2d4 d7d5 c2c4", f"go nodes {n}")
    _, lines = e.until("bestmove", 20)
    used = number(lines, "nodes") or 0
    check(used <= n, f"go nodes {n}", f"reported {used}")

for ms in (1, 10, 50, 250):
    e.send("position startpos moves d2d4 g8f6 c2c4 e7e6 b1c3 f8b4")
    t0 = e.send(f"go movetime {ms}")
    t1, lines = e.until("bestmove")
    used = 1000 * (t1 - t0)
    check(used <= ms + 8, f"go movetime {ms}", f"wall {used:.1f} ms, reported {number(lines, 'time')} ms")

for clock, inc in ((5000, 50), (300, 50), (60, 50), (20, 0), (5, 0), (1, 0), (15, 50)):
    slow = 0
    for moves in ("", " moves e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6"):
        e.send("position startpos" + moves)
        t0 = e.send(f"go wtime {clock} btime {clock} winc {inc} binc {inc}")
        t1, _ = e.until("bestmove")
        slow = max(slow, 1000 * (t1 - t0))
    check(slow <= max(clock, 4), f"clock {clock}+{inc}", f"slowest reply {slow:.1f} ms")

for n in (1, 2, 40):
    e.send("position startpos")
    t0 = e.send(f"go wtime 400 btime 400 movestogo {n}")
    t1, _ = e.until("bestmove")
    check(1000 * (t1 - t0) <= 400, f"movestogo {n}", f"{1000 * (t1 - t0):.1f} ms")

e.send("position startpos", "go depth 9")
_, lines = e.until("bestmove", 30)
infos = [l for l in lines if l.startswith("info depth")]
check(number(lines, "depth") == 9 and all(re.search(r" score (cp|mate) -?\d+ .* pv [a-h]", l) for l in infos), "go depth and info format")
check(infos[-1].split(" pv ")[1].split()[0] == lines[-1].split()[1], "pv starts with bestmove")

e.send("position startpos", "go depth 5 searchmoves a2a3 h2h3")
_, lines = e.until("bestmove")
check(lines[-1].split()[1] in ("a2a3", "h2h3"), "searchmoves", lines[-1])

e.send("position fen 7k/8/5KQ1/8/8/8/8/8 b - - 99 70", "go depth 3")
_, lines = e.until("bestmove")
check(lines[-1] == "bestmove 0000", "stalemated root")
e.send("position fen 7k/6Q1/5K2/8/8/8/8/8 b - - 0 1", "go movetime 50")
_, lines = e.until("bestmove")
check(lines[-1] == "bestmove 0000", "checkmated root")
e.send("position fen 7k/8/5KQ1/8/8/8/8/8 w - - 99 70", "go depth 4")
_, lines = e.until("bestmove")
check(lines[-1].split()[1] == "g6g7" and "score mate 1" in " ".join(lines), "mate on the hundredth halfmove", lines[-1])

# Repetition from the move list: White is a queen up and must avoid the draw.
cycle = "e1f1 g8h8 f1e1 h8g8 "
e.send("position fen 6k1/5ppp/8/8/8/8/4QPPP/4K3 w - - 0 1 moves " + (cycle * 2).strip(), "go depth 8")
_, lines = e.until("bestmove")
check((number(lines, "cp") or 30000) > 300, "history does not hide a winning score", lines[-1])

e.send("nonsense", "position fen bad fen here", "position startpos moves e2e5", "isready")
e.until("readyok")
check(True, "malformed input is survived")

e.send("position startpos", "go infinite")
time.sleep(0.05)
t0 = e.send("quit")
e.p.wait(timeout=3)
check(e.p.returncode == 0 and time.perf_counter() - t0 < 1, "quit during a search")

r = subprocess.run([path], input="position startpos\ngo depth 6\n", text=True, capture_output=True, timeout=20)
check("bestmove" in r.stdout and r.returncode == 0, "end of input after a finite search")

print(f"{failures} failures")
sys.exit(failures != 0)
