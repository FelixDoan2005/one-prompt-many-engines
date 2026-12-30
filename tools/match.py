#!/usr/bin/env python3
"""Concurrent paired match runner for Tidewater development (own tool; python-chess for rules).
Each opening is played twice with colours swapped. Clocks are enforced strictly (time forfeit = loss).
Usage:
  match.py --a NEW.exe --b BASE.exe --openings tools/openings.txt --pairs 100 --tc 5000+50 --concurrency 10
Optional per-engine options: --a-opt "EvalFile=path" --b-opt "UseNNUE=false"
Reports W/D/L, pentanomial pair counts, Elo estimate with a 95% interval computed over pairs."""
import argparse
import math
import os
import queue
import random
import subprocess
import sys
import threading
import time

import chess
import chess.pgn


class EngineError(Exception):
    pass


class Engine:
    def __init__(self, path, options):
        self.path = path
        self.p = subprocess.Popen([os.path.abspath(path)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=subprocess.DEVNULL, text=True, bufsize=1)
        self.q = queue.Queue()
        threading.Thread(target=self._reader, daemon=True).start()
        self.send("uci")
        self.name = os.path.basename(path)
        while True:
            line = self.get(15)
            if line.startswith("id name "):
                self.name = line[8:]
            if line == "uciok":
                break
        for k, v in options:
            self.send(f"setoption name {k} value {v}")
        self.ready()

    def _reader(self):
        for line in self.p.stdout:
            self.q.put((time.perf_counter(), line.strip()))
        self.q.put((time.perf_counter(), None))

    def send(self, s):
        try:
            self.p.stdin.write(s + "\n")
            self.p.stdin.flush()
        except OSError as e:
            raise EngineError(f"write failed: {e}")

    def get(self, timeout):
        try:
            _, line = self.q.get(timeout=timeout)
        except queue.Empty:
            raise EngineError("timeout")
        if line is None:
            raise EngineError("engine exited")
        return line

    def ready(self):
        self.send("isready")
        while self.get(15) != "readyok":
            pass

    def newgame(self):
        self.send("ucinewgame")
        self.ready()

    def go(self, poscmd, wtime, btime, inc, timeout, nodes=0):
        self.send(poscmd)
        t0 = time.perf_counter()
        if nodes:
            self.send(f"go nodes {nodes}")
        else:
            self.send(f"go wtime {max(1, int(wtime))} btime {max(1, int(btime))} winc {inc} binc {inc}")
        score = None
        deadline = t0 + timeout
        while True:
            left = deadline - time.perf_counter()
            if left <= 0:
                raise EngineError("no bestmove before hard timeout")
            try:
                t, line = self.q.get(timeout=left)
            except queue.Empty:
                raise EngineError("no bestmove before hard timeout")
            if line is None:
                raise EngineError("engine exited")
            if line.startswith("info") and " score " in line:
                f = line.split()
                i = f.index("score")
                if f[i + 1] == "cp":
                    score = int(f[i + 2])
                elif f[i + 1] == "mate":
                    m = int(f[i + 2])
                    score = 30000 - abs(m) if m > 0 else -30000 + abs(m)
            elif line.startswith("bestmove"):
                return line.split()[1], t - t0, score

    def close(self):
        try:
            self.send("quit")
            self.p.wait(timeout=3)
        except Exception:
            self.p.kill()


def play(white, black, fen, base, inc, adjudicate, nodes=0):
    board = chess.Board(fen)
    clocks = [float(base), float(base)]  # index by chess.WHITE (True=1) -> use dict
    clock = {chess.WHITE: float(base), chess.BLACK: float(base)}
    moves = []
    white.newgame()
    black.newgame()
    win_count = {chess.WHITE: 0, chess.BLACK: 0}
    draw_count = 0
    result, reason = "*", ""
    max_think = {chess.WHITE: 0.0, chess.BLACK: 0.0}
    tstats = {"sum": {chess.WHITE: 0.0, chess.BLACK: 0.0}, "n": {chess.WHITE: 0, chess.BLACK: 0},
              "minclk": {chess.WHITE: float(base), chess.BLACK: float(base)}}
    while True:
        out = board.outcome(claim_draw=True)
        if out is not None:
            result, reason = out.result(), out.termination.name
            break
        if board.ply() >= 600:
            result, reason = "1/2-1/2", "ply cap"
            break
        side = board.turn
        eng = white if side == chess.WHITE else black
        cmd = f"position fen {fen}" + (" moves " + " ".join(moves) if moves else "")
        try:
            mv, el, score = eng.go(cmd, clock[chess.WHITE], clock[chess.BLACK], inc,
                                   (clock[side] / 1000 + 3) if not nodes else 60, nodes)
        except EngineError as e:
            result = "0-1" if side == chess.WHITE else "1-0"
            reason = f"{'white' if side else 'black'} fault: {e}"
            break
        if not nodes:
            clock[side] -= el * 1000
        max_think[side] = max(max_think[side], el * 1000)
        tstats["sum"][side] += el * 1000
        tstats["n"][side] += 1
        tstats["minclk"][side] = min(tstats["minclk"][side], clock[side])
        if clock[side] < 0:
            result = "0-1" if side == chess.WHITE else "1-0"
            reason = f"{'white' if side else 'black'} time forfeit ({clock[side]:.0f} ms)"
            break
        clock[side] += inc
        try:
            move = chess.Move.from_uci(mv)
        except ValueError:
            move = None
        if move is None or move not in board.legal_moves:
            result = "0-1" if side == chess.WHITE else "1-0"
            reason = f"illegal move {mv}"
            break
        board.push(move)
        moves.append(mv)
        if adjudicate and score is not None:
            # score is from the mover's point of view
            if score >= 1000:
                win_count[side] += 1
            else:
                win_count[side] = 0
            if score <= -1000:
                win_count[not side] += 1
            if win_count[side] >= 8 or win_count[not side] >= 8:
                w = side if win_count[side] >= 8 else (not side)
                result = "1-0" if w == chess.WHITE else "0-1"
                reason = "adjudicated win"
                break
            if board.ply() > 80 and abs(score) <= 5:
                draw_count += 1
            else:
                draw_count = 0
            if draw_count >= 16:
                result, reason = "1/2-1/2", "adjudicated draw"
                break
    max_think["stats"] = tstats
    return result, reason, board, moves, max_think


def elo_from_score(s):
    s = min(max(s, 1e-6), 1 - 1e-6)
    return -400 * math.log10(1 / s - 1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--a", required=True)
    ap.add_argument("--b", required=True)
    ap.add_argument("--a-opt", action="append", default=[])
    ap.add_argument("--b-opt", action="append", default=[])
    ap.add_argument("--openings", required=True)
    ap.add_argument("--pairs", type=int, default=50)
    ap.add_argument("--start", type=int, default=0, help="first opening index")
    ap.add_argument("--tc", default="5000+50", help="base_ms+inc_ms")
    ap.add_argument("--concurrency", type=int, default=8)
    ap.add_argument("--hash", type=int, default=32)
    ap.add_argument("--pgn", default="")
    ap.add_argument("--no-adjudicate", action="store_true")
    ap.add_argument("--nodes", type=int, default=0, help="fixed nodes per move instead of a clock")
    ap.add_argument("--time-limit", type=float, default=0, help="stop starting new pairs after this many seconds")
    args = ap.parse_args()
    base, inc = (int(x) for x in args.tc.split("+"))
    fens = [l.strip() for l in open(args.openings) if l.strip() and not l.startswith("#")]
    fens = fens[args.start:args.start + args.pairs]
    opts_a = [("Hash", args.hash), ("Threads", 1)] + [tuple(o.split("=", 1)) for o in args.a_opt]
    opts_b = [("Hash", args.hash), ("Threads", 1)] + [tuple(o.split("=", 1)) for o in args.b_opt]
    lock = threading.Lock()
    next_idx = [0]
    stats = {"w": 0, "d": 0, "l": 0, "pairs": [0] * 5, "faults": [], "games": 0, "maxthink": 0.0}
    pair_scores = []
    pgn_file = open(args.pgn, "w") if args.pgn else None
    t_start = time.time()

    def worker():
        try:
            ea = Engine(args.a, opts_a)
            eb = Engine(args.b, opts_b)
        except Exception as e:
            with lock:
                stats["faults"].append(f"startup: {e}")
            return
        while True:
            with lock:
                if next_idx[0] >= len(fens) or (args.time_limit and time.time() - t_start > args.time_limit):
                    break
                i = next_idx[0]
                next_idx[0] += 1
            fen = fens[i]
            pair_pts = 0.0
            for g in range(2):
                a_white = (g == 0)
                white, black = (ea, eb) if a_white else (eb, ea)
                try:
                    res, reason, board, moves, mt = play(white, black, fen, base, inc, not args.no_adjudicate, args.nodes)
                except Exception as e:  # unexpected runner problem
                    res, reason, moves, mt = "*", f"runner error {e}", [], {True: 0, False: 0}
                    board = chess.Board(fen)
                pts_white = {"1-0": 1.0, "0-1": 0.0, "1/2-1/2": 0.5}.get(res, 0.5)
                pts_a = pts_white if a_white else 1 - pts_white
                pair_pts += pts_a
                with lock:
                    stats["games"] += 1
                    if pts_a == 1:
                        stats["w"] += 1
                    elif pts_a == 0:
                        stats["l"] += 1
                    else:
                        stats["d"] += 1
                    ts = mt.pop("stats", None)
                    stats["maxthink"] = max(stats["maxthink"], max(mt.values()))
                    if ts:
                        for sd, is_a in ((chess.WHITE, a_white), (chess.BLACK, not a_white)):
                            key = "A" if is_a else "B"
                            stats.setdefault("tsum" + key, 0.0)
                            stats.setdefault("tn" + key, 0)
                            stats.setdefault("minclk" + key, 1e9)
                            stats["tsum" + key] += ts["sum"][sd]
                            stats["tn" + key] += ts["n"][sd]
                            stats["minclk" + key] = min(stats["minclk" + key], ts["minclk"][sd])
                    if "fault" in reason or "forfeit" in reason or "illegal" in reason or "error" in reason:
                        stats["faults"].append(f"opening {i} game {g}: {reason} ({'A' if (('white' in reason) == a_white) else 'B'})")
                    if pgn_file:
                        game = chess.pgn.Game.from_board(board)
                        game.headers["White"] = white.name + (" (A)" if a_white else " (B)")
                        game.headers["Black"] = black.name + (" (B)" if a_white else " (A)")
                        game.headers["Result"] = res
                        game.headers["Termination"] = reason
                        game.headers["FEN"] = fen
                        game.headers["SetUp"] = "1"
                        game.headers["TimeControl"] = f"{base/1000:g}+{inc/1000:g}"
                        print(game, file=pgn_file, end="\n\n", flush=True)
            with lock:
                stats["pairs"][int(round(pair_pts * 2))] += 1
                pair_scores.append(pair_pts / 2)
                n = len(pair_scores)
                if n % 10 == 0 or n == len(fens):
                    report(stats, pair_scores, time.time() - t_start)
        ea.close()
        eb.close()

    threads = [threading.Thread(target=worker) for _ in range(args.concurrency)]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    print("FINAL")
    report(stats, pair_scores, time.time() - t_start)
    for key in ("A", "B"):
        if stats.get("tn" + key):
            print(f"time {key}: avg think {stats['tsum' + key] / stats['tn' + key]:.1f} ms/move over {stats['tn' + key]} moves, "
                  f"min remaining clock {stats['minclk' + key]:.0f} ms")
    for f in stats["faults"]:
        print("FAULT", f)


def report(stats, pair_scores, secs):
    n = len(pair_scores)
    if n == 0:
        print("no pairs")
        return
    mean = sum(pair_scores) / n
    var = sum((x - mean) ** 2 for x in pair_scores) / max(1, n - 1)
    se = math.sqrt(var / n)
    lo, hi = mean - 1.96 * se, mean + 1.96 * se
    print(f"[{secs:6.0f}s] pairs {n} games {stats['games']}  A W/D/L {stats['w']}/{stats['d']}/{stats['l']}  "
          f"score {mean*100:.1f}%  Elo {elo_from_score(mean):+.1f} [{elo_from_score(lo):+.1f}, {elo_from_score(hi):+.1f}]  "
          f"penta {stats['pairs']}  faults {len(stats['faults'])}  max think {stats['maxthink']:.0f}ms", flush=True)


if __name__ == "__main__":
    main()
