#!/usr/bin/env python3
"""Check that the engine's quantised NNUE inference matches an independent
NumPy implementation of the same file format, over many positions.

Usage: python verify_net.py ENGINE NET [--positions 300]
"""
import argparse
import os
import random
import struct
import subprocess
import sys

import chess
import numpy as np


def read_net(path):
    with open(path, "rb") as f:
        data = f.read()
    assert data[:4] == b"QNN1"
    version, hl, kb, ob, qa, qb, scale = struct.unpack("<7I", data[4:32])
    layout = list(data[32:64])
    off = 64

    def take(n):
        nonlocal off
        a = np.frombuffer(data, dtype="<i2", count=n, offset=off).astype(np.int64)
        off += n * 2
        return a

    ft = take(kb * 768 * hl).reshape(kb * 768, hl)
    bias = take(hl)
    out_w = take(ob * 2 * hl).reshape(ob, 2 * hl)
    out_b = take(ob)
    return dict(hl=hl, kb=kb, qa=qa, qb=qb, scale=scale, layout=layout, ft=ft, bias=bias, out_w=out_w,
                out_b=out_b)


def evaluate(net, board):
    accs = {}
    for persp in (chess.WHITE, chess.BLACK):
        ksq = board.king(persp)
        k = ksq if persp == chess.WHITE else ksq ^ 56
        mirror = 7 if chess.square_file(k) >= 4 else 0
        k4 = k ^ mirror
        bucket = net["layout"][chess.square_rank(k4) * 4 + chess.square_file(k4)]
        flip = 0 if persp == chess.WHITE else 56
        acc = net["bias"].copy()
        for sq, piece in board.piece_map().items():
            own = piece.color == persp
            idx = bucket * 768 + (0 if own else 384) + (piece.piece_type - 1) * 64 + (sq ^ flip ^ mirror)
            acc += net["ft"][idx]
        accs[persp] = acc
    us, them = accs[board.turn], accs[not board.turn]
    x = np.concatenate([np.clip(us, 0, net["qa"]), np.clip(them, 0, net["qa"])])
    bucket = min((chess.popcount(board.occupied) - 2) // 4, 7)
    total = int(np.sum(x * x * net["out_w"][bucket]))
    # C++ integer division truncates toward zero
    v = int(total / net["qa"]) + int(net["out_b"][bucket])
    return int((v * net["scale"]) / (net["qa"] * net["qb"]))


def random_boards(count, seed):
    rng = random.Random(seed)
    board = chess.Board()
    out = []
    while len(out) < count:
        if board.is_game_over() or board.ply() > 160:
            board.reset()
        board.push(rng.choice(list(board.legal_moves)))
        if board.is_valid():
            out.append(board.copy(stack=False))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("engine")
    ap.add_argument("net")
    ap.add_argument("--positions", type=int, default=300)
    args = ap.parse_args()
    net = read_net(args.net)
    boards = random_boards(args.positions, 31)
    commands = [f"setoption name EvalFile value {args.net}"]
    for b in boards:
        commands.append("position fen " + b.fen())
        commands.append("eval")
    commands.append("quit")
    proc = subprocess.run([os.path.abspath(args.engine)], input="\n".join(commands) + "\n", capture_output=True, text=True,
                          timeout=120)
    got = [int(line.split()[1]) for line in proc.stdout.splitlines() if line.startswith("eval ")]
    if len(got) != len(boards):
        sys.exit(f"FAIL: expected {len(boards)} evals, got {len(got)}: {proc.stdout[-500:]}")
    bad = [(b.fen(), evaluate(net, b), g) for b, g in zip(boards, got) if evaluate(net, b) != g]
    if bad:
        sys.exit(f"FAIL: {len(bad)} mismatches, first {bad[0]}")
    print(f"PASS: {len(boards)} positions match, eval range {min(got)}..{max(got)}")


if __name__ == "__main__":
    main()
