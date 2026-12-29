#!/usr/bin/env python3
"""SPSA tuning of search constants exposed by a -DQUILLON_TUNE=ON build.

Every iteration perturbs all parameters by +-c, plays one opening pair between
theta+ and theta- at fixed nodes, and moves theta towards the winner.
Parameter file lines: name value min max c
"""
import argparse
import multiprocessing as mp
import random
import threading
import time

from match import Engine, EngineFault, play_game, watchdog


def worker(index, args, tasks, results, stop_event):
    engines = []
    stop = threading.Event()
    threading.Thread(target=watchdog, args=(engines, stop), daemon=True).start()
    try:
        opts = {"Hash": args.hash, "Threads": 1}
        engines.extend([Engine(args.engine, opts, "plus"), Engine(args.engine, opts, "minus")])
        while not stop_event.is_set():
            try:
                task = tasks.get(timeout=1)
            except Exception:
                continue
            if task is None:
                break
            k, fen, plus, minus = task
            for eng, values in ((engines[0], plus), (engines[1], minus)):
                for name, v in values.items():
                    eng.send(f"setoption name {name} value {v}")
                eng.ready()
            score = 0.0
            try:
                for white, black, plus_white in ((engines[0], engines[1], True), (engines[1], engines[0], False)):
                    result = play_game(white, black, fen, args)[0]
                    w = {"1-0": 1.0, "0-1": -1.0, "1/2-1/2": 0.0}[result]
                    score += w if plus_white else -w
            except EngineFault as e:
                results.put((k, None, str(e)))
                return
            results.put((k, score, ""))
    finally:
        stop.set()
        for e in engines:
            e.close()


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("engine")
    ap.add_argument("--params", required=True)
    ap.add_argument("--openings", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--iterations", type=int, default=5000)
    ap.add_argument("--concurrency", type=int, default=8)
    ap.add_argument("--nodes", type=int, default=10000)
    ap.add_argument("--hash", type=int, default=16)
    ap.add_argument("--r-end", type=float, default=0.004)
    ap.add_argument("--resign", type=int, default=800)
    ap.add_argument("--max-plies", type=int, default=400)
    ap.add_argument("--seed", type=int, default=5)
    ap.add_argument("--max-seconds", type=float, default=3600)
    args = ap.parse_args()
    args.base, args.inc = 0, 0

    names, theta, lo, hi, c_end = [], {}, {}, {}, {}
    with open(args.params) as f:
        for line in f:
            if not line.strip() or line.startswith("#"):
                continue
            name, value, mn, mx, c = line.split()
            names.append(name)
            theta[name], lo[name], hi[name], c_end[name] = float(value), float(mn), float(mx), float(c)

    with open(args.openings) as f:
        fens = [line.strip() for line in f if line.strip()]
    rng = random.Random(args.seed)
    n_total = args.iterations
    big_a = 0.1 * n_total

    tasks, results = mp.Queue(), mp.Queue()
    stop_event = mp.Event()
    workers = [mp.Process(target=worker, args=(i, args, tasks, results, stop_event), daemon=True)
               for i in range(args.concurrency)]
    for w in workers:
        w.start()

    pending = {}
    issued = 0

    def issue():
        nonlocal issued
        k = issued + 1
        c_k = {p: c_end[p] * (n_total / k) ** 0.101 for p in names}
        delta = {p: rng.choice((-1, 1)) for p in names}
        clampp = lambda p, v: int(round(min(max(v, lo[p]), hi[p]) + rng.random() - 0.5))
        plus = {p: clampp(p, theta[p] + c_k[p] * delta[p]) for p in names}
        minus = {p: clampp(p, theta[p] - c_k[p] * delta[p]) for p in names}
        pending[k] = (c_k, delta)
        tasks.put((k, fens[rng.randrange(len(fens))], plus, minus))
        issued = k

    for _ in range(args.concurrency + 1):
        issue()
    done = 0
    start = time.time()
    last = start
    while done < n_total and time.time() - start < args.max_seconds:
        try:
            k, score, err = results.get(timeout=1)
        except Exception:
            if not any(w.is_alive() for w in workers):
                break
            continue
        if score is None:
            print("FAULT", err, flush=True)
            break
        c_k, delta = pending.pop(k)
        done += 1
        r_k = args.r_end * ((big_a + n_total) / (big_a + done)) ** 0.602
        for p in names:
            theta[p] = min(max(theta[p] + r_k * c_k[p] * score * delta[p], lo[p]), hi[p])
        if issued < n_total:
            issue()
        if time.time() - last > 60 or done == n_total:
            last = time.time()
            text = " ".join(f"{p}={theta[p]:.1f}" for p in names)
            print(f"iter {done}/{n_total} ({done / (time.time() - start):.1f}/s) {text}", flush=True)
            with open(args.out, "w") as f:
                for p in names:
                    f.write(f"{p} {theta[p]:.2f} {lo[p]:g} {hi[p]:g} {c_end[p]:g}\n")
    stop_event.set()
    with open(args.out, "w") as f:
        for p in names:
            f.write(f"{p} {theta[p]:.2f} {lo[p]:g} {hi[p]:g} {c_end[p]:g}\n")
    for w in workers:
        w.join(timeout=20)
        if w.is_alive():
            w.terminate()
    print(f"finished {done} iterations in {time.time() - start:.0f} s")


if __name__ == "__main__":
    mp.set_start_method("spawn", force=True)
    main()
