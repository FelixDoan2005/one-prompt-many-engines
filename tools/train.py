#!/usr/bin/env python3
"""Trains the evaluation network from this engine's own self-play records.

    python tools/train.py --data work/data/g0 work/data/g1 --out work/nets/a --l1 512 --epochs 12

Records are the 32-byte structures written by tools/datagen.cpp. They stay
packed until they are on the GPU. Validation games never overlap training
games: the tail of every file is held out, with a gap longer than any game.
"""
import argparse
import glob
import json
import math
import os
import queue
import threading
import time

import numpy as np
import torch

BLOCK = 4096          # records per shuffled block, roughly fifty games
GAP = 512             # longer than the longest recorded game
device = torch.device("cuda")


# ---- data --------------------------------------------------------------------

def look_ahead(rec, scale, keep):
    """Replaces the ply field of consecutive records (blocks x BLOCK x 32) by an
    exponentially weighted average of this and all later search scores of the
    same game, ending in its result. `keep` is the weight carried per ply. It is
    much less noisy than the result yet knows more than the score alone."""
    rows = rec.transpose(1, 0, 2)
    ply = rows[:, :, 28].astype(np.int32) | rows[:, :, 29].astype(np.int32) << 8
    score = (rows[:, :, 24].astype(np.uint16) | rows[:, :, 25].astype(np.uint16) << 8).astype(np.int16).astype(np.float32)
    black = rows[:, :, 30] == 1
    p = 1 / (1 + np.exp(-score / scale))
    p = np.where(black, 1 - p, p)
    z = rows[:, :, 26].astype(np.float32) / 2
    z = np.where(black, 1 - z, z)
    beside = rows[:, :, 31] == 1  # positions next to the game keep their own score
    out = np.empty_like(p)
    ahead, after = p[-1], ply[-1] + 1
    for i in range(len(rows) - 1, -1, -1):
        gap = after - ply[i]
        last = gap <= 0
        w = np.power(np.float32(keep), np.where(last, 2, gap).astype(np.float32))
        blend = (1 - w) * p[i] + w * np.where(last, z[i], ahead)
        out[i] = np.where(beside[i], p[i], blend)
        ahead = np.where(beside[i], ahead, blend)
        after = np.where(beside[i], after, ply[i])
    out = np.where(black, 1 - out, out)
    q = np.clip(np.rint(out * 65535), 0, 65535).astype(np.uint16)
    rows[:, :, 28] = q & 255
    rows[:, :, 29] = q >> 8


class Dataset:
    ahead = None  # (scale, keep) when smoothed future scores are wanted

    def __init__(self, folders, holdout=0.02, limit=None):
        self.maps, self.blocks, self.valid = [], [], []
        total = 0
        for folder in folders:
            for path in sorted(glob.glob(os.path.join(folder, "*.bin"))):
                n = os.path.getsize(path) // 32
                if n < 20000:
                    continue
                m = np.memmap(path, dtype=np.uint8, mode="r", shape=(n, 32))
                held = max(4096, int(n * holdout))
                k = len(self.maps)
                self.maps.append(m)
                usable = max(0, n - held - GAP)
                self.blocks += [(k, s) for s in range(0, usable - BLOCK + 1, BLOCK)]
                self.valid.append((k, n - held, n))
                total += usable
        if limit:
            rng = np.random.default_rng(5)
            pick = rng.permutation(len(self.blocks))[: limit // BLOCK]
            self.blocks = [self.blocks[i] for i in pick]
        self.size = len(self.blocks) * BLOCK

    def validation(self, count):
        parts = [np.array(self.maps[k][a:b]) for k, a, b in self.valid]
        if self.ahead:
            for x in parts:
                look_ahead(x[None], *self.ahead)
        data = np.concatenate(parts)
        pick = np.random.default_rng(1).permutation(len(data))[:count]
        return torch.from_numpy(data[pick]).to(device)

    def stream(self, blocks_per_chunk, seed):
        """Yields shuffled GPU tensors for ever, one pass over the data at a time."""
        # The buffers are reused: memory allocated by one thread and freed by
        # another is not always given back.
        out, spare = queue.Queue(), queue.Queue()
        for _ in range(3):
            spare.put(torch.empty((blocks_per_chunk * BLOCK, 32), dtype=torch.uint8))

        def fill():
            rng = np.random.default_rng(seed)
            pending = np.empty(0, dtype=np.int64)
            while True:
                while len(pending) < blocks_per_chunk:
                    pending = np.concatenate([pending, rng.permutation(len(self.blocks))])
                take, pending = pending[:blocks_per_chunk], pending[blocks_per_chunk:]
                buf = spare.get()
                view = buf.numpy()
                for i, b in enumerate(sorted(take)):
                    k, s = self.blocks[b]
                    view[i * BLOCK:(i + 1) * BLOCK] = self.maps[k][s:s + BLOCK]
                if self.ahead:
                    look_ahead(view.reshape(blocks_per_chunk, BLOCK, 32), *self.ahead)
                out.put(buf)

        threading.Thread(target=fill, daemon=True).start()
        while True:
            buf = out.get()
            chunk = buf.to(device)
            spare.put(buf)
            yield chunk[torch.randperm(len(chunk), device=device)]


SHIFTS = torch.arange(8, device=device, dtype=torch.uint8)
SQUARES = torch.arange(64, device=device)


def signed(x):
    return x - (1 << 64) if x >> 63 else x


FULL = (1 << 64) - 1
NOT_A, NOT_H = 0xFEFEFEFEFEFEFEFE, 0x7F7F7F7F7F7F7F7F
NOT_AB, NOT_GH = NOT_A & (NOT_A << 1), NOT_H & (NOT_H >> 1)


def moved(x, by, mask=FULL):
    """Shifts bitboards up (by > 0) or down, keeping only squares in mask."""
    if by < 0:  # clear the copies of the sign bit as well
        return (x >> -by) & signed(mask & (FULL >> -by))
    return (x << by) & signed(mask)


RAYS = ((((8, FULL), (1, NOT_A), (-8, FULL), (-1, NOT_H)), 3, 4), (((9, NOT_A), (7, NOT_H), (-9, NOT_H), (-7, NOT_A)), 2, 4))


def attack_maps(code):
    """Squares attacked by the own and by the opposing side, as bitboards."""
    n = code.shape[0]
    sets = torch.stack([((code == c).long() << SQUARES).sum(1) for c in range(12)])  # wraps into the sign bit
    empty = ((code == 12).long() << SQUARES).sum(1)
    maps = []
    for colour, forward in ((0, 8), (1, -8)):
        pawn, knight, king = sets[colour], sets[2 + colour], sets[10 + colour]
        a = moved(pawn, forward + 1, NOT_A) | moved(pawn, forward - 1, NOT_H)
        for by, mask in ((17, NOT_A), (15, NOT_H), (10, NOT_AB), (6, NOT_GH), (-17, NOT_H), (-15, NOT_A), (-10, NOT_GH), (-6, NOT_AB)):
            a = a | moved(knight, by, mask)
        for by, mask in ((8, FULL), (1, NOT_A), (-8, FULL), (-1, NOT_H), (9, NOT_A), (7, NOT_H), (-9, NOT_H), (-7, NOT_A)):
            a = a | moved(king, by, mask)
        for directions, piece, queen in RAYS:
            start = sets[2 * piece + colour] | sets[2 * queen + colour]
            for by, mask in directions:
                front = moved(start, by, mask)
                a = a | front
                for _ in range(6):
                    front = moved(front & empty, by, mask)
                    a = a | front
        maps.append(a)
    return maps


def const(values):
    return torch.tensor([signed(v & FULL) for v in values], device=device).unsqueeze(1)


# Shift tables. Every list holds moves up the board; the matching moves down use
# the same distances with the masks of the opposite file edge.
UP = {"knight": ((17, NOT_A), (15, NOT_H), (10, NOT_AB), (6, NOT_GH)), "king": ((8, FULL), (1, NOT_A), (9, NOT_A), (7, NOT_H))}
DOWN = {"knight": ((17, NOT_H), (15, NOT_A), (10, NOT_GH), (6, NOT_AB)), "king": ((8, FULL), (1, NOT_H), (9, NOT_H), (7, NOT_A))}
STEP_BY = {k: torch.tensor([m[0] for m in v], device=device).view(-1, 1, 1) for k, v in UP.items()}
STEP_UP = {k: const([m[1] for m in v]).unsqueeze(1) for k, v in UP.items()}
STEP_DOWN = {k: const([m[1] & (FULL >> m[0]) for m in v]).unsqueeze(1) for k, v in DOWN.items()}
BYTE_WEIGHT = torch.tensor([1, 2, 4, 8, 16, 32, 64, 128], dtype=torch.uint8, device=device)


def bitboards(code):
    """Empty squares and the six piece types (each own, opposing), as int64."""
    n = code.shape[0]
    planes = ((code.to(torch.uint8).unsqueeze(0) >> SHIFTS[:4].view(4, 1, 1)) & 1).view(4, n, 8, 8) * BYTE_WEIGHT
    colour, a, b, c = planes.sum(3, dtype=torch.uint8).contiguous().view(torch.int64).squeeze(2)
    empty = b & c  # code 12
    colour = torch.stack((~colour & ~empty, colour))
    return empty, [colour & (a if t & 1 else ~a) & (b if t & 2 else ~b) & (c if t & 4 else ~c) for t in range(6)]


def or_all(x):
    """Bitwise or over the first dimension."""
    while x.shape[0] > 1:
        k = x.shape[0] // 2
        rest = x[2 * k:]
        x = torch.cat((x[:k] | x[k:2 * k], rest)) if len(rest) else x[:k] | x[k:]
    return x[0]


def steps(x, kind):
    """Squares one knight or king move away; x is any stack of bitboards."""
    return or_all(torch.cat(((x << STEP_BY[kind]) & STEP_UP[kind], (x >> STEP_BY[kind]) & STEP_DOWN[kind])))


def rays(x, empty):
    """Straight and diagonal slider attacks of a stack of bitboards, seen in
    all eight directions at once."""
    by, mu, md = STEP_BY["king"], STEP_UP["king"], STEP_DOWN["king"]
    up, down = (x << by) & mu, (x >> by) & md
    seen_up, seen_down = up, down
    for _ in range(6):
        up, down = ((up & empty) << by) & mu, ((down & empty) >> by) & md
        seen_up, seen_down = seen_up | up, seen_down | down
    both = seen_up | seen_down
    return both[0] | both[1], both[2] | both[3]


def bit_count(x):
    m1, m2, m4 = 0x5555555555555555, 0x3333333333333333, 0x0F0F0F0F0F0F0F0F
    x = x - ((x >> 1) & m1)
    x = (x & m2) + ((x >> 2) & m2)
    x = (x + (x >> 4)) & m4
    return ((x * 0x0101010101010101) >> 56) & 0xFF


SUMMARY = 38  # numbers per position made by summary()


def summary(code):
    """Attack statistics of both sides, own side first, each roughly 0..1.
    Must match summarise() in src/nnue.h."""
    n = code.shape[0]
    empty, (P, N, B, R, Q, K) = bitboards(code)  # each piece: (own, opposing) x n
    ap = torch.stack((moved(P[0], 9, NOT_A) | moved(P[0], 7, NOT_H), moved(P[1], -9, NOT_H) | moved(P[1], -7, NOT_A)))
    near = steps(torch.cat((N, K)), "knight")
    an, kn = near[:2], near[2:]
    ak = steps(K, "king")
    straight, diagonal = rays(torch.cat((B, R, Q, K)), empty)
    ab, ar, aq = diagonal[0:2], straight[2:4], straight[4:6] | diagonal[4:6]
    ks, kd = straight[6:8], diagonal[6:8]
    occ = P | N | B | R | Q | K
    no_king = ap | an | ab | ar | aq
    every = no_king | ak
    them = [1, 0]
    tap, tevery, tno_king, ring = ap[them], every[them], no_king[them], ak[them]
    tkn, tkd, tks = kn[them], kd[them], ks[them]
    tP, tminor, theavy, tQ = P[them], (N | B)[them], (R | Q)[them], Q[them]
    free, loose, safe = ~occ & ~tap, every & ~tevery, ~tevery & ~occ
    out = torch.stack((an & free, ab & free, ar & free, aq & free,
                       ap & (tminor | theavy), (an | ab) & theavy, ar & tQ,
                       loose & tP, loose & tminor, loose & theavy,
                       an & ring, ab & ring, ar & ring, aq & ring, ring & every & ~tno_king,
                       an & tkn & safe, ab & tkd & safe, ar & tks & safe, aq & (tkd | tks) & safe))  # 19 x 2 x n
    return bit_count(out).permute(2, 1, 0).reshape(n, SUMMARY).float() * SUMMARY_UNIT


SUMMARY_UNIT = torch.tensor(([1 / 16] * 4 + [1 / 2, 1 / 2, 1] + [1 / 4, 1 / 2, 1 / 2] + [1 / 8] * 5 + [1 / 2] * 4) * 2, device=device)


SUMMARY2 = 134  # numbers made by summary_wide()


def up_fill(x):
    x = x | (x << 8)
    x = x | (x << 16)
    return x | (x << 32)


def down_fill(x):
    x = x | moved(x, -8)
    x = x | moved(x, -16)
    return x | moved(x, -32)


def summary_wide(code):
    """A larger set of attack and structure statistics."""
    n = code.shape[0]
    empty, (P, N, B, R, Q, K) = bitboards(code)
    left = torch.stack((moved(P[0], 7, NOT_H), moved(P[1], -9, NOT_H)))
    right = torch.stack((moved(P[0], 9, NOT_A), moved(P[1], -7, NOT_A)))
    ap = left | right
    minor, heavy = N | B, R | Q
    occ = P | minor | heavy | K
    them = [1, 0]

    # Every attack by direction, so that two attackers of a square can be told.
    by, mu, md = STEP_BY["king"], STEP_UP["king"], STEP_DOWN["king"]
    start = torch.cat((B, R, Q, K))
    up, down = (start << by) & mu, (start >> by) & md
    seen_up, seen_down = up, down
    for _ in range(6):
        up, down = ((up & empty) << by) & mu, ((down & empty) >> by) & md
        seen_up, seen_down = seen_up | up, seen_down | down
    lines = torch.stack((seen_up[0], seen_up[1], seen_down[0], seen_down[1], seen_up[2], seen_up[3], seen_down[2], seen_down[3]))  # 4 straight, 4 diagonal
    straight, diagonal = or_all(lines[:4]), or_all(lines[4:])
    ab, ar, aq = diagonal[0:2], straight[2:4], straight[4:6] | diagonal[4:6]
    ks, kd = straight[6:8], diagonal[6:8]
    jump = torch.cat(((torch.cat((N, K)) << STEP_BY["knight"]) & STEP_UP["knight"], (torch.cat((N, K)) >> STEP_BY["knight"]) & STEP_DOWN["knight"]))
    an, kn = or_all(jump[:, :2]), or_all(jump[:, 2:])
    ak = steps(K, "king")
    once = torch.cat((left.unsqueeze(0), right.unsqueeze(0), jump[:, :2], lines[:4, 2:4] | lines[:4, 4:6], lines[4:, 0:2] | lines[4:, 4:6], ak.unsqueeze(0)))
    every, twice = once[0], torch.zeros_like(once[0])
    for k in range(1, once.shape[0]):
        twice, every = twice | (every & once[k]), every | once[k]
    no_king = ap | an | ab | ar | aq

    # Sliders that would attack a king if one blocker stepped aside.
    def behind(blockers):
        clear = empty | (straight[6:8] | diagonal[6:8]) & blockers
        up, down = (K << by) & mu, (K >> by) & md
        a, b = up, down
        for _ in range(6):
            up, down = ((up & clear) << by) & mu, ((down & clear) >> by) & md
            a, b = a | up, b | down
        both = a | b
        return ((both[0] | both[1]) & ~ks & (R | Q)[them]) | ((both[2] | both[3]) & ~kd & (B | Q)[them])

    pinned, exposed = behind(occ), behind(occ[them])

    # Pawn structure.
    wide = P | moved(P, 1, NOT_A) | moved(P, -1, NOT_H)
    cover = torch.stack((down_fill(moved(wide[1], -8)), up_fill(wide[0] << 8)))
    passed = P & ~cover
    files = up_fill(down_fill(P))
    isolated = P & ~(moved(files, 1, NOT_A) | moved(files, -1, NOT_H))
    doubled = torch.stack((P[0] & up_fill(P[0] << 8), P[1] & down_fill(moved(P[1], -8))))
    far = torch.tensor([[signed(0x0000FFFF00000000)], [signed(0x00000000FFFF0000)]], device=code.device)   # relative ranks 5 and 6
    last = torch.tensor([[signed(0x00FF000000000000)], [signed(0x000000000000FF00)]], device=code.device)  # relative rank 7
    half = torch.tensor([[signed(0xFFFFFFFF00000000)], [signed(0x00000000FFFFFFFF)]], device=code.device)

    tap, tevery, ttwice, tno_king, ring = ap[them], every[them], twice[them], no_king[them], ak[them]
    tkn, tkd, tks = kn[them], kd[them], ks[them]
    tP, tminor, tR, tQ, theavy = P[them], minor[them], R[them], Q[them], heavy[them]
    free, loose, safe = ~occ & ~tap, every & ~tevery, ~tevery & ~occ
    over = twice & ~ttwice & tevery
    out = [an & free, ab & free, ar & free, aq & free]
    unit = [1 / 16] * 4
    for a in (ap, an, ab, ar, aq, ak):
        out += [a & tP, a & tminor, a & tR, a & tQ]
        unit += [1 / 4, 1 / 2, 1 / 2, 1]
    for a in (ap, an | ab, ar | aq, ak):
        out += [a & P, a & minor, a & heavy]
        unit += [1 / 8, 1 / 4, 1 / 4]
    out += [loose & tP, loose & tminor, loose & theavy, over & tP, over & (tminor | theavy)]
    unit += [1 / 4, 1 / 2, 1 / 2, 1 / 4, 1 / 2]
    out += [ap & ring, an & ring, ab & ring, ar & ring, aq & ring, ring & every & ~tno_king, ring & twice, ak & P, ak & ~occ & ~tevery]
    unit += [1 / 8] * 9
    out += [an & tkn & safe, ab & tkd & safe, ar & tks & safe, aq & (tkd | tks) & safe, pinned, exposed]
    unit += [1 / 2] * 6
    out += [passed & far, passed & last, passed, isolated, doubled, every & ~tevery, ap & half]
    unit += [1 / 2, 1 / 2, 1 / 4, 1 / 4, 1 / 4, 1 / 32, 1 / 8]
    unit = torch.tensor(unit, device=code.device)
    return (bit_count(torch.stack(out)).permute(2, 1, 0).float() * unit).reshape(n, SUMMARY2)


def decode(rec, buckets, states=1, extras=0):
    """Returns feature indices for both sides plus targets. Empty squares map
    to an unused slot past the real features."""
    n = rec.shape[0]
    bits = ((rec[:, :8].unsqueeze(2) >> SHIFTS) & 1).view(n, 64).long()
    count = bits.sum(1)
    order = (bits.cumsum(1) - 1).clamp_(min=0)
    nib = torch.stack((rec[:, 8:24] & 15, rec[:, 8:24] >> 4), 2).view(n, 32).long()
    code = torch.where(bits.bool(), nib.gather(1, order), 12)
    kind, colour = code >> 1, code & 1
    inputs = 768 * states
    state = 0
    if states > 1:
        # Bit 0: attacked by the other side, bit 1: protected by its own side.
        hit = [(m.unsqueeze(1) >> SQUARES) & 1 for m in attack_maps(code)]
        attacked = torch.where(colour == 0, hit[1], hit[0])
        state = attacked
        if states == 4:
            state = attacked + 2 * torch.where(colour == 0, hit[0], hit[1])
        state = state * 768

    def side(own_king_code, flip_rank, colour_xor):
        king = (code == own_king_code).long().argmax(1) ^ flip_rank
        mirror = torch.where((king & 7) > 3, 7, 0)
        sq = SQUARES ^ flip_rank ^ mirror.unsqueeze(1)
        feature = (colour ^ colour_xor) * 384 + kind * 64 + sq + state
        bucket = buckets[king ^ mirror]
        return torch.where(bits.bool(), feature, inputs + SQUARES), bucket

    own, own_bucket = side(10, 0, 0)
    opp, opp_bucket = side(11, 56, 1)
    if extras:
        count = torch.cat((count.unsqueeze(1).float(), (summary_wide if extras == 2 else summary)(code)), 1)  # travels with the piece count
    score = (rec[:, 24].int() | rec[:, 25].int() << 8).short().float()
    # Positions beside the game have no result; mark them with a negative one.
    result = torch.where(rec[:, 31] == 1, -1.0, rec[:, 26].float() / 2)
    ahead = (rec[:, 28].int() | rec[:, 29].int() << 8).float() / 65535
    return own, opp, own_bucket, opp_bucket, count, score, result, ahead


# ---- models --------------------------------------------------------------------

def fake_round(x, scale):
    """Rounds in the forward pass only, so training sees integer weights."""
    return x + ((x * scale).round() / scale - x).detach()


class FeatureTransformer(torch.nn.Module):
    """768 mirrored piece-square inputs per king bucket, with a shared
    factoriser so rare buckets still learn."""

    dtype = torch.bfloat16  # precision of the large products; weights stay float32

    def __init__(self, l1, king_buckets, scale=None, states=1):
        super().__init__()
        self.l1, self.kb, self.scale, self.states = l1, king_buckets, scale, states
        self.base = torch.nn.Parameter(torch.empty(768, l1).uniform_(-1, 1) * math.sqrt(1 / 768) * 1.7)
        self.bias = torch.nn.Parameter(torch.zeros(l1))
        self.extra = torch.nn.Parameter(torch.zeros(king_buckets, 768, l1)) if king_buckets > 1 else None
        self.by_state = torch.nn.Parameter(torch.zeros(states, 768, l1)) if states > 1 else None

    def weights(self):
        w = self.base.unsqueeze(0)
        w = w + self.extra if self.extra is not None else w
        if self.by_state is not None:
            w = (w.unsqueeze(1) + self.by_state).reshape(self.kb, self.states * 768, self.l1)
        return fake_round(w, self.scale) if self.scale else w

    def forward(self, features, bucket):
        n = features.shape[0]
        inputs = 768 * self.states
        x = torch.zeros(n, inputs + 64, device=features.device, dtype=self.dtype)
        x.scatter_(1, features, 1.0)
        x = x[:, :inputs]
        bias = (fake_round(self.bias, self.scale) if self.scale else self.bias).to(self.dtype)
        w = self.weights().to(self.dtype)
        if self.extra is None:
            return x @ w[0] + bias
        order = torch.argsort(bucket)
        sizes = torch.bincount(bucket, minlength=self.kb).tolist()
        parts = [xs @ w[k] for k, xs in enumerate(torch.split(x[order], sizes)) if sizes[k]]
        y = torch.empty(n, self.l1, device=x.device, dtype=parts[0].dtype)
        return y.index_copy(0, order, torch.cat(parts)) + bias


class Single(torch.nn.Module):
    """(768 x KB -> L1) x 2 -> 1 x OB with squared clipped activations."""

    def __init__(self, l1, king_buckets, out_buckets):
        super().__init__()
        self.ft = FeatureTransformer(l1, king_buckets)
        self.ob = out_buckets
        self.out = torch.nn.Parameter(torch.empty(out_buckets, 2 * l1).uniform_(-1, 1) * math.sqrt(1 / (2 * l1)))
        self.out_bias = torch.nn.Parameter(torch.zeros(out_buckets))

    def forward(self, own, opp, kb1, kb2, count):
        y = self.ft(torch.cat((own, opp)), torch.cat((kb1, kb2)))
        a = y.clamp(0, 1).square()
        n = own.shape[0]
        w = self.out.t().to(a.dtype)
        o = (a[:n] @ w[:self.ft.l1]).float() + (a[n:] @ w[self.ft.l1:]).float() + self.out_bias
        return o.gather(1, out_bucket(count, self.ob).unsqueeze(1)).squeeze(1)

    def clip(self):
        with torch.no_grad():
            if self.ft.extra is None:
                self.ft.base.clamp_(-1.98, 1.98)
            else:
                self.ft.base.clamp_(-0.99, 0.99)
                self.ft.extra.clamp_(-0.99, 0.99)
            self.out.clamp_(-1.98, 1.98)

    def export(self, path, sample=None):
        qa, qb = 511, 512
        with torch.no_grad(), open(path, "wb") as f:
            w = (self.ft.weights() * qa).round().clamp(-32768, 32767).short().cpu().numpy()
            f.write(w.astype("<i2").tobytes())
            f.write((self.ft.bias * qa).round().short().cpu().numpy().astype("<i2").tobytes())
            f.write((self.out * qb).round().short().cpu().numpy().astype("<i2").tobytes())
            f.write(self.out_bias.float().cpu().numpy().astype("<f4").tobytes())
            f.write(b"\0" * (-f.tell() % 64))


class PairProduct(torch.autograd.Function):
    """Clamps two halves to 0..1 and multiplies them, rounded down to the byte
    the engine keeps. The rounding is ignored in the backward pass."""

    UNIT = 255 * 255 / 512

    @staticmethod
    def forward(ctx, y):
        half = y.shape[1] // 2
        c = y.clamp(0, 1)
        ctx.save_for_backward(y, c)
        return c[:, :half].to(torch.float32, copy=True).mul_(c[:, half:]).mul_(PairProduct.UNIT).add_(1e-3).floor_().div_(PairProduct.UNIT)

    @staticmethod
    def backward(ctx, grad):
        y, c = ctx.saved_tensors
        half = y.shape[1] // 2
        g = grad.to(y.dtype)
        out = torch.cat((c[:, half:] * g, c[:, :half] * g), 1)
        return out.mul_((y > 0) & (y < 1))


class Deep(torch.nn.Module):
    """(768 x KB -> L1) x 2, pairwise products, then L2 and L3 layers per
    output bucket. Matches the integer/float mix used by the engine."""

    def __init__(self, l1, king_buckets, out_buckets, l2=16, l3=32, states=1, extras=0):
        super().__init__()
        self.extras = (0, SUMMARY, SUMMARY2)[extras]
        self.ft = FeatureTransformer(l1, king_buckets, scale=255, states=states)
        self.l1, self.l2, self.l3, self.ob = l1, l2, l3, out_buckets

        def init(*shape):
            return torch.nn.Parameter(torch.empty(*shape).uniform_(-1, 1) * math.sqrt(1 / shape[-1]) )

        one = init(1, l2, l1).data.repeat(out_buckets, 1, 1)
        self.w1 = torch.nn.Parameter(one)
        self.b1 = torch.nn.Parameter(torch.zeros(out_buckets, l2))
        self.w2 = torch.nn.Parameter(init(1, l3, 2 * l2 + self.extras).data.repeat(out_buckets, 1, 1))
        self.b2 = torch.nn.Parameter(torch.zeros(out_buckets, l3))
        self.w3 = torch.nn.Parameter(init(1, 1, l3).data.repeat(out_buckets, 1, 1))
        self.b3 = torch.nn.Parameter(torch.zeros(out_buckets, 1))

    def activations(self, own, opp, kb1, kb2):
        p = PairProduct.apply(self.ft(torch.cat((own, opp)), torch.cat((kb1, kb2))))
        n = own.shape[0]
        return torch.cat((p[:n], p[n:]), 1)

    def forward(self, own, opp, kb1, kb2, count):
        p = self.activations(own, opp, kb1, kb2)
        self.activity = p.mean() if self.training else None
        n = p.shape[0]
        if self.extras:
            count, more = count[:, 0].long(), count[:, 1:]
        b = out_bucket(count, self.ob)
        pick = torch.arange(n, device=p.device)

        def layer(x, w, bias):
            # Evaluate every bucket in one matrix product, then keep one.
            y = x @ w.reshape(-1, w.shape[2]).t()
            y = y.view(n, self.ob, w.shape[1])[pick, b]
            return y + bias[b]

        h = layer(p, fake_round(self.w1, 64), self.b1)
        h = torch.cat((h.clamp(0, 1), h.square().clamp(0, 1)) + ((more,) if self.extras else ()), 1)
        h = layer(h, self.w2, self.b2).clamp(0, 1).square()
        return layer(h, self.w3, self.b3).squeeze(1)

    def clip(self):
        with torch.no_grad():
            if self.ft.extra is None:
                self.ft.base.clamp_(-1.98, 1.98)
            else:
                self.ft.base.clamp_(-1.98, 1.98)
                self.ft.extra.clamp_(-0.99, 0.99)
            if self.ft.by_state is not None:
                self.ft.by_state.clamp_(-0.99, 0.99)
            self.w1.clamp_(-1.98, 1.98)

    def export(self, path, sample=None):
        # Feature transformer in units of 1/255; first dense layer in 1/64.
        with torch.no_grad(), open(path, "wb") as f:
            ft, bias, w1 = self.ft.weights(), self.ft.bias, self.w1
            half = self.l1 // 2
            if sample is not None:
                # Order neuron pairs by activity so silent ones share groups of
                # four and the engine can skip them together.
                p = self.activations(*sample)
                busy = ((p[:, :half] > 1 / 127).float().mean(0) + (p[:, half:] > 1 / 127).float().mean(0))
                perm = torch.argsort(busy, descending=True)
                both = torch.cat((perm, perm + half))
                ft, bias, w1 = ft[:, :, both], bias[both], w1[:, :, both]
            f.write((ft * 255).round().short().cpu().numpy().astype("<i2").tobytes())
            f.write((bias * 255).round().short().cpu().numpy().astype("<i2").tobytes())
            w1 = (w1 * 64).round().clamp(-127, 127).char()
            f.write(w1.view(self.ob, self.l2, self.l1 // 4, 4).permute(0, 2, 1, 3).contiguous().cpu().numpy().tobytes())
            for t in (self.b1, self.w2.transpose(1, 2), self.b2, self.w3, self.b3):
                f.write(t.float().contiguous().cpu().numpy().astype("<f4").tobytes())
            f.write(b"\0" * (-f.tell() % 64))


def out_bucket(count, buckets):
    return ((count - 2) * buckets // 31).clamp(0, buckets - 1)


# Own king square (files a to d after mirroring) to input bucket.
KING_LAYOUTS = {
    1: [0] * 64,
    4: sum([[0, 0, 1, 1] + [0] * 4, [2, 2, 2, 2] + [0] * 4] + [[3, 3, 3, 3] + [0] * 4] * 6, []),
    6: sum([[0, 0, 1, 1] + [0] * 4, [2, 2, 3, 3] + [0] * 4, [4, 4, 4, 4] + [0] * 4] + [[5, 5, 5, 5] + [0] * 4] * 5, []),
    8: sum([[0, 1, 2, 3] + [0] * 4, [4, 4, 5, 5] + [0] * 4, [6, 6, 6, 6] + [0] * 4] + [[7, 7, 7, 7] + [0] * 4] * 5, []),
}


# ---- training ---------------------------------------------------------------------

def adopt(net, old):
    """Loads trained weights. A wider network keeps the old neurons and starts
    the new ones with zero output weights, so its answers do not change."""
    new = net.state_dict()
    if all(new[k].shape == old[k].shape for k in new if k in old):
        # King buckets start as copies of the shared weights.
        net.load_state_dict({**new, **old})
        return
    was, now = old["ft.bias"].shape[0], new["ft.bias"].shape[0]
    pairs = torch.arange(was // 2, device=device)
    at = torch.cat((pairs, pairs + now // 2))  # partners sit half a layer apart
    l3 = old["b2"].shape[1]
    out = {k: v.clone() for k, v in new.items()}
    out["ft.base"][:, at] = old["ft.base"].to(device)
    out["ft.bias"][at] = old["ft.bias"].to(device)
    out["w1"].zero_()
    out["w1"][:, :, at] = old["w1"].to(device)
    out["b1"] = old["b1"].to(device)
    out["w2"][:, :l3] = old["w2"].to(device)
    out["b2"][:, :l3] = old["b2"].to(device)
    out["w3"].zero_()
    out["w3"][:, :, :l3] = old["w3"].to(device)
    out["b3"] = old["b3"].to(device)
    net.load_state_dict(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--arch", default="single", choices=("single", "deep"))
    ap.add_argument("--l1", type=int, default=512)
    ap.add_argument("--l2", type=int, default=16)
    ap.add_argument("--l3", type=int, default=32)
    ap.add_argument("--kb", type=int, default=1)
    ap.add_argument("--ob", type=int, default=8)
    ap.add_argument("--extras", type=int, default=0, help="attack statistics fed into the second dense layer: 1 small set, 2 wide set")
    ap.add_argument("--states", type=int, default=1, choices=(1, 2, 4), help="input states per piece: attacked (2), and protected (4)")
    ap.add_argument("--epochs", type=float, default=10)
    ap.add_argument("--samples", type=float, default=0, help="million training samples, instead of --epochs")
    ap.add_argument("--minutes", type=float, default=0, help="stop on time instead, keeping the full schedule")
    ap.add_argument("--batch", type=int, default=16384)
    ap.add_argument("--lr", type=float, default=1e-3)
    ap.add_argument("--final-lr", type=float, default=5e-6)
    ap.add_argument("--wdl", type=float, default=0.3)
    ap.add_argument("--wdl-end", type=float, default=None)
    ap.add_argument("--wdl-few", type=float, default=None, help="result weight reached at four pieces, rising from --wdl at 18")
    ap.add_argument("--ahead", type=float, default=0, help="target weight of the smoothed future scores")
    ap.add_argument("--keep", type=float, default=0.95, help="weight carried from one ply to the next when smoothing")
    ap.add_argument("--scale", type=float, default=200, help="centipawns per logit; about 180 fits real results")
    ap.add_argument("--power", type=float, default=2.5)
    ap.add_argument("--sparse", type=float, default=0, help="penalty on the mean activation, so that the engine can skip more inputs")
    ap.add_argument("--decay", type=float, default=0.01)
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--resume", default="")
    ap.add_argument("--teacher", default="", help="weights of an earlier network of the same shape whose output is mixed into the targets")
    ap.add_argument("--teach", type=float, default=0.5, help="weight of the teacher's output")
    ap.add_argument("--valid", nargs="*", default=[], help="use these folders for validation instead of held-out tails")
    ap.add_argument("--max-hours", type=float, default=3)
    ap.add_argument("--full", action="store_true", help="float32 products everywhere (slower)")
    args = ap.parse_args()
    if os.name == "nt":  # keep feeding the GPU while other jobs use every core
        import ctypes
        kernel = ctypes.windll.kernel32
        kernel.GetCurrentProcess.restype = ctypes.c_void_p
        kernel.SetPriorityClass(ctypes.c_void_p(kernel.GetCurrentProcess()), 0x8000)
    torch.manual_seed(args.seed)
    torch.set_float32_matmul_precision("high")
    torch.backends.cuda.matmul.allow_tf32 = True

    data = Dataset(args.data, limit=args.limit or None)
    held_out = Dataset(args.valid, holdout=1.0) if args.valid else data
    if args.ahead:
        data.ahead = held_out.ahead = (args.scale, args.keep)
    valid = held_out.validation(400000)
    layout = KING_LAYOUTS[args.kb]
    buckets = torch.tensor(layout, device=device)
    if args.arch == "single":
        net = Single(args.l1, args.kb, args.ob)
    else:
        net = Deep(args.l1, args.kb, args.ob, args.l2, args.l3, args.states, args.extras)
    net.to(device)
    if args.full:
        net.ft.dtype = torch.float32
    if args.resume:
        adopt(net, torch.load(args.resume))
    teacher = None
    if args.teacher:
        teacher = Deep(args.l1, args.kb, args.ob, args.l2, args.l3, args.states, args.extras).to(device)
        teacher.load_state_dict(torch.load(args.teacher))
        teacher.eval().requires_grad_(False)
    opt = torch.optim.AdamW(net.parameters(), lr=args.lr, betas=(0.9, 0.999), weight_decay=args.decay, fused=True)
    steps = int((args.samples * 1e6 or data.size * args.epochs) / args.batch)
    print(f"{args.arch} l1={args.l1} kb={args.kb} ob={args.ob}: {data.size / 1e6:.1f}M training positions, "
          f"{len(valid) / 1e3:.0f}k validation, {steps} steps", flush=True)

    def unpack(rec):
        return decode(rec, buckets, args.states, args.extras)

    def loss_of(sample, wdl, teach=0.0):
        own, opp, kb1, kb2, count, score, result, ahead = sample
        out = net(own, opp, kb1, kb2, count)
        p = torch.sigmoid(out)
        if args.wdl_few is not None:
            pieces = (count[:, 0] if args.extras else count).float()
            wdl = wdl + (args.wdl_few - wdl) * ((18 - pieces) / 14).clamp(0, 1)
        wdl = torch.where(result < 0, 0.0, wdl)
        t = wdl * result + args.ahead * ahead + (1 - wdl - args.ahead) * torch.sigmoid(score / args.scale)
        if teach:
            with torch.no_grad():
                t = torch.lerp(t, torch.sigmoid(teacher(own, opp, kb1, kb2, count)), teach)
        return (p - t).abs().pow(args.power).mean()

    def validate():
        kept, net.ft.dtype = net.ft.dtype, torch.float32
        with torch.no_grad():
            total = sum(loss_of(unpack(c), args.wdl) * len(c) for c in valid.split(50000))
        net.ft.dtype = kept
        return total.item() / len(valid)

    def save(tag):
        torch.save(net.state_dict(), f"{args.out}{tag}.pt")
        with torch.no_grad():
            own, opp, kb1, kb2 = decode(valid[:50000], buckets, args.states, args.extras)[:4]
            net.export(f"{args.out}{tag}.nnue", (own, opp, kb1, kb2))
        # Shape description included by the engine build.
        flat = [layout[r * 8 + f] for r in range(8) for f in range(4)]
        lines = [f"#define LARK_NET_L1 {args.l1}", f"#define LARK_NET_KB {args.kb}", f"#define LARK_NET_OB {args.ob}",
                 "#define LARK_NET_LAYOUT {" + ",".join(map(str, flat)) + "}", f"#define LARK_NET_SCALE {args.scale:g}"]
        if args.states > 1:
            lines += [f"#define LARK_NET_STATES {args.states}"]
        if args.extras:
            lines += [f"#define LARK_NET_EXTRAS {net.extras}"]
        if args.arch == "deep":
            lines += [f"#define LARK_NET_L2 {args.l2}", f"#define LARK_NET_L3 {args.l3}"]
        with open(f"{args.out}{tag}.h", "w", newline="\n") as f:
            f.write("\n".join(lines) + "\n")

    def batches(chunk):
        """Unpacks several batches at once, because the work is mostly the
        number of separate GPU operations."""
        for group in chunk.split(args.batch * 8):
            parts = unpack(group)
            for k in range(0, len(group) - args.batch + 1, args.batch):
                yield tuple(x[k:k + args.batch] for x in parts)

    os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
    chunk_blocks = min(2048, max(1, len(data.blocks)))
    begin = time.time()
    step, running, seen = 0, 0.0, 0
    report = max(1, steps // 24)
    done = False
    if args.minutes:
        steps = 1 << 60
        report = 1000
    for chunk in data.stream(chunk_blocks, args.seed):
        for sample in batches(chunk):
            if args.minutes:
                progress = min(1.0, (time.time() - begin) / (60 * args.minutes))
                if progress >= 1:
                    done = True
                    break
            else:
                progress = step / steps
                if step >= steps:
                    done = True
                    break
            warm = min(1.0, (step + 1) / 300)
            lr = args.final_lr + (args.lr - args.final_lr) * 0.5 * (1 + math.cos(math.pi * progress))
            for g in opt.param_groups:
                g["lr"] = lr * warm
            wdl = args.wdl if args.wdl_end is None else args.wdl + (args.wdl_end - args.wdl) * progress
            loss = loss_of(sample, wdl, args.teach if teacher else 0.0)
            if args.sparse:
                loss = loss + args.sparse * net.activity
            opt.zero_grad(set_to_none=True)
            loss.backward()
            opt.step()
            net.clip()
            step += 1
            seen += args.batch
            running += loss.detach()
            if step % report == 0:
                el = time.time() - begin
                print(f"step {step} {100 * progress:.0f}% lr {lr:.2e} train {float(running) / report:.6f} valid {validate():.6f} "
                      f"{seen / el / 1e6:.2f}M/s {el:.0f}s", flush=True)
                running = 0.0
                save("")
            if time.time() - begin > args.max_hours * 3600:
                done = True
                break
        if done:
            break
    save("")
    final = validate()
    with open(f"{args.out}.json", "w") as f:
        json.dump({**vars(args), "positions": data.size, "valid": final, "seconds": time.time() - begin}, f, indent=1)

    # Reference outputs for the C++ inference test.
    net.ft.dtype = torch.float32
    sample = valid[:4096]
    with torch.no_grad():
        own, opp, kb1, kb2, count = decode(sample, buckets, args.states, args.extras)[:5]
        out = net(own, opp, kb1, kb2, count) * args.scale
    sample.cpu().numpy().tofile(f"{args.out}.sample.bin")
    out.float().cpu().numpy().astype("<f4").tofile(f"{args.out}.sample.f32")
    print(f"final valid {final:.6f} after {time.time() - begin:.0f}s, {seen / 1e6:.0f}M samples", flush=True)


if __name__ == "__main__":
    main()
