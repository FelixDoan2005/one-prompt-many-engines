#!/usr/bin/env python3
"""Paired UCI matches between two engines with pentanomial SPRT.

Each opening is played twice with colours swapped. Referee: python-chess.
Limits: --tc BASE+INC (milliseconds) or --nodes N per move.
"""
import argparse
import math
import multiprocessing as mp
import os
import random
import subprocess
import sys
import threading
import time

import chess
import chess.pgn


class EngineFault(Exception):
    pass


class Engine:
    def __init__(self, path, options, name):
        self.name = name
        self.proc = subprocess.Popen([os.path.abspath(path)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     text=True, bufsize=1)
        self.deadline = None
        self.send("uci")
        self.wait_for("uciok", 10)
        for k, v in options.items():
            self.send(f"setoption name {k} value {v}")
        self.ready(30)

    def send(self, line):
        try:
            self.proc.stdin.write(line + "\n")
            self.proc.stdin.flush()
        except OSError as e:
            raise EngineFault(f"{self.name}: write failed {e}")

    def readline(self):
        line = self.proc.stdout.readline()
        if not line:
            raise EngineFault(f"{self.name}: exited or killed by watchdog")
        return line.strip()

    def wait_for(self, token, seconds):
        self.deadline = time.monotonic() + seconds
        while self.readline() != token:
            pass
        self.deadline = None

    def ready(self, seconds=10):
        self.send("isready")
        self.wait_for("readyok", seconds)

    def go(self, position, limit, seconds):
        self.send(position)
        start = time.perf_counter()
        self.send(limit)
        self.deadline = time.monotonic() + seconds
        score = None
        while True:
            line = self.readline()
            if line.startswith("bestmove"):
                elapsed = (time.perf_counter() - start) * 1000
                self.deadline = None
                return line.split()[1], score, elapsed
            if line.startswith("info ") and " score " in line:
                f = line.split()
                i = f.index("score")
                if f[i + 1] == "cp":
                    score = int(f[i + 2])
                else:
                    m = int(f[i + 2])
                    score = 30000 - abs(m) if m > 0 else -30000 + abs(m)

    def close(self):
        try:
            self.send("quit")
            self.proc.wait(timeout=2)
        except Exception:
            self.proc.kill()


def watchdog(engines, stop):
    while not stop.wait(0.5):
        for e in list(engines):
            d = e.deadline
            if d is not None and time.monotonic() > d:
                e.proc.kill()


def play_game(white, black, fen, args):
    board = chess.Board(fen)
    start_fen = board.fen()
    clocks = {chess.WHITE: args.base, chess.BLACK: args.base}
    engines = {chess.WHITE: white, chess.BLACK: black}
    for e in (white, black):
        e.send("ucinewgame")
        e.ready()
    moves = []
    resign_count, resign_sign, draw_count = 0, 0, 0
    while True:
        outcome = board.outcome(claim_draw=False)
        if outcome:
            return outcome.result(), outcome.termination.name, board, moves
        if board.is_repetition(3) or board.halfmove_clock >= 100:
            return "1/2-1/2", "repetition or fifty moves", board, moves
        if board.ply() >= args.max_plies:
            return "1/2-1/2", "ply cap", board, moves
        side = board.turn
        engine = engines[side]
        pos = f"position fen {start_fen}" + (" moves " + " ".join(moves) if moves else "")
        if args.nodes:
            limit, budget = f"go nodes {args.nodes}", 60
        else:
            limit = (f"go wtime {int(clocks[chess.WHITE])} btime {int(clocks[chess.BLACK])} "
                     f"winc {args.inc} binc {args.inc}")
            budget = clocks[side] / 1000 + 10
        uci, score, elapsed = engine.go(pos, limit, budget)
        if not args.nodes:
            before = clocks[side]
            clocks[side] -= elapsed
            if clocks[side] < 0:
                print(f"FORFEIT {engine.name}: clock {before:.1f} ms, used {elapsed:.1f} ms, ply {board.ply()}, "
                      f"limit '{limit}'", flush=True)
                return ("0-1" if side == chess.WHITE else "1-0"), f"time forfeit {engine.name}", board, moves
            clocks[side] += args.inc
        try:
            move = chess.Move.from_uci(uci)
        except ValueError:
            move = None
        if move is None or move not in board.legal_moves:
            raise EngineFault(f"{engine.name}: illegal move {uci} in {board.fen()}")
        board.push(move)
        moves.append(uci)

        # adjudication from both engines' own scores (white point of view)
        if score is not None:
            w = score if side == chess.WHITE else -score
            sign = 1 if w >= args.resign else -1 if w <= -args.resign else 0
            resign_count = resign_count + 1 if sign and sign == resign_sign else (1 if sign else 0)
            resign_sign = sign
            draw_count = draw_count + 1 if abs(w) <= 8 and board.ply() >= 80 else 0
            if resign_count >= 6:
                return ("1-0" if resign_sign > 0 else "0-1"), "adjudicated win", board, moves
            if draw_count >= 12:
                return "1/2-1/2", "adjudicated draw", board, moves


def pgn_of(board, white, black, result, reason, fen, args):
    game = chess.pgn.Game.from_board(board)
    game.headers.update({"Event": "Quillon local match", "White": white, "Black": black,
                         "Result": result, "Termination": reason,
                         "TimeControl": f"nodes={args.nodes}" if args.nodes else f"{args.base/1000:g}+{args.inc/1000:g}"})
    return str(game) + "\n\n"


def worker(index, args, tasks, results, stop_event):
    random.seed(index)
    engines = []
    stop = threading.Event()
    watcher = threading.Thread(target=watchdog, args=(engines, stop), daemon=True)
    watcher.start()

    def launch(which):
        path = args.new if which == 0 else args.base_engine
        opts = {"Hash": args.hash, "Threads": 1}
        for kv in (args.opt_new if which == 0 else args.opt_base):
            k, v = kv.split("=", 1)
            opts[k] = v
        return Engine(path, opts, "new" if which == 0 else "base")

    try:
        engines.extend([launch(0), launch(1)])
        while not stop_event.is_set():
            try:
                task = tasks.get(timeout=1)
            except Exception:
                continue
            if task is None:
                break
            number, fen = task
            points, pgns, info = 0, "", []
            for game_index in range(2):
                new_white = game_index == 0
                white, black = (engines[0], engines[1]) if new_white else (engines[1], engines[0])
                try:
                    result, reason, board, _ = play_game(white, black, fen, args)
                except EngineFault as e:
                    result = None
                    reason = str(e)
                    results.put(("fault", reason))
                    for eng in engines:
                        eng.proc.kill()
                    engines.clear()
                    engines.extend([launch(0), launch(1)])
                    break
                score = {"1-0": 1.0, "0-1": 0.0, "1/2-1/2": 0.5}[result]
                new_score = score if new_white else 1 - score
                points += new_score
                info.append((new_score, reason))
                if args.pgn:
                    pgns += pgn_of(board, white.name, black.name, result, reason, fen, args)
            if len(info) == 2:
                results.put(("pair", int(round(points * 2)), info, pgns))
    except Exception as e:
        results.put(("fault", f"worker {index}: {type(e).__name__} {e}"))
    finally:
        stop.set()
        for e in engines:
            e.close()


def expected(elo):
    return 1 / (1 + 10 ** (-elo / 400))


def stats(counts):
    n = sum(counts)
    if n == 0:
        return 0.5, 0.0, 0
    scores = [0, 0.25, 0.5, 0.75, 1]
    reg = [c + 1e-3 for c in counts]
    total = sum(reg)
    mu = sum(r * s for r, s in zip(reg, scores)) / total
    var = sum(r * (s - mu) ** 2 for r, s in zip(reg, scores)) / total
    return mu, var, n


def llr(counts, elo0, elo1):
    mu, var, n = stats(counts)
    if n == 0 or var <= 0:
        return 0.0
    s0, s1 = expected(elo0), expected(elo1)
    return n * (s1 - s0) * (2 * mu - s0 - s1) / (2 * var)


def elo_of(p):
    p = min(max(p, 1e-6), 1 - 1e-6)
    return -400 * math.log10(1 / p - 1)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("new")
    ap.add_argument("base_engine")
    ap.add_argument("--openings", required=True, help="FEN file")
    ap.add_argument("--pairs", type=int, default=200)
    ap.add_argument("--concurrency", type=int, default=8)
    ap.add_argument("--tc", default="", help="base+inc in ms, e.g. 5000+50")
    ap.add_argument("--nodes", type=int, default=0)
    ap.add_argument("--hash", type=int, default=16)
    ap.add_argument("--opt-new", nargs="*", default=[])
    ap.add_argument("--opt-base", nargs="*", default=[])
    ap.add_argument("--sprt", nargs=2, type=float, metavar=("ELO0", "ELO1"))
    ap.add_argument("--resign", type=int, default=800)
    ap.add_argument("--max-plies", type=int, default=400)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--pgn", default="", help="append games to this file")
    ap.add_argument("--max-seconds", type=float, default=3600)
    ap.add_argument("--report", type=float, default=30)
    args = ap.parse_args()
    if args.tc:
        base, inc = args.tc.split("+")
        args.base, args.inc = int(base), int(inc)
    elif not args.nodes:
        ap.error("need --tc or --nodes")
    else:
        args.base, args.inc = 0, 0

    with open(args.openings) as f:
        fens = [line.strip() for line in f if line.strip()]
    rng = random.Random(args.seed)
    rng.shuffle(fens)
    pairs = min(args.pairs, len(fens))

    tasks, results = mp.Queue(), mp.Queue()
    stop_event = mp.Event()
    for i in range(pairs):
        tasks.put((i, fens[i]))
    for _ in range(args.concurrency):
        tasks.put(None)
    workers = [mp.Process(target=worker, args=(i, args, tasks, results, stop_event), daemon=True)
               for i in range(args.concurrency)]
    start = time.time()
    for w in workers:
        w.start()

    counts = [0] * 5
    wdl = [0, 0, 0]
    reasons = {}
    faults = []
    done = 0
    last = time.time()
    verdict = ""
    bound = math.log(19)

    def summary():
        mu, var, n = stats(counts)
        err = 1.96 * math.sqrt(var / n) if n else 0
        line = (f"pairs {n}  W/D/L {wdl[2]}/{wdl[1]}/{wdl[0]}  pentanomial {counts}  score {mu:.4f}  "
                f"Elo {elo_of(mu):+.1f} [{elo_of(mu - err):+.1f}, {elo_of(mu + err):+.1f}]")
        if args.sprt:
            line += f"  LLR {llr(counts, *args.sprt):.2f} (+-{bound:.2f}) for [{args.sprt[0]}, {args.sprt[1]}]"
        return line + f"  faults {len(faults)}  {time.time() - start:.0f}s"

    pgn_file = open(args.pgn, "a", encoding="utf-8") if args.pgn else None
    while done < pairs:
        if time.time() - start > args.max_seconds:
            verdict = "time limit"
            break
        try:
            item = results.get(timeout=1)
        except Exception:
            if not any(w.is_alive() for w in workers):
                break
            continue
        if item[0] == "fault":
            faults.append(item[1])
            print("FAULT", item[1], flush=True)
            if len(faults) >= 5:
                verdict = "too many faults"
                break
            done += 1
            continue
        _, pts, info, pgns = item
        done += 1
        counts[pts] += 1
        for s, reason in info:
            wdl[int(s * 2)] += 1
            key = reason if reason.startswith("time forfeit") else reason
            reasons[key] = reasons.get(key, 0) + 1
        if pgn_file and pgns:
            pgn_file.write(pgns)
            pgn_file.flush()
        if args.sprt:
            v = llr(counts, *args.sprt)
            if v >= bound:
                verdict = "H1 accepted (passed)"
                break
            if v <= -bound:
                verdict = "H0 accepted (failed)"
                break
        if time.time() - last >= args.report:
            last = time.time()
            print(summary(), flush=True)

    stop_event.set()
    for w in workers:
        w.join(timeout=10)
        if w.is_alive():
            w.terminate()
    print("FINAL " + summary())
    print("reasons", reasons)
    if verdict:
        print("verdict", verdict)
    if pgn_file:
        pgn_file.close()


if __name__ == "__main__":
    mp.set_start_method("spawn", force=True)
    main()
