#!/usr/bin/env python3
"""Train the Quillon NNUE from this engine's own self-play records (GPU).

Records are 32 bytes (see src/datagen.h). All records live in GPU memory and the
features are expanded on the GPU. Files listed with --val-files (whole games)
are held out for validation. Writes a quantised .nnue file and a .pt checkpoint.
"""
import argparse
import glob
import math
import os
import struct
import time

import numpy as np
import torch
import torch.nn as nn

QA, QB, SCALE = 255, 64, 400
OUTPUT_BUCKETS = 8
# own king bucket on files a-d (files e-h are mirrored), rank 1 first
LAYOUTS = {
    1: [0] * 32,
    4: [0, 0, 1, 1,
        2, 2, 2, 2,
        3, 3, 3, 3,
        3, 3, 3, 3,
        3, 3, 3, 3,
        3, 3, 3, 3,
        3, 3, 3, 3,
        3, 3, 3, 3],
    7: [0, 1, 2, 3,
        4, 4, 5, 5,
        6, 6, 6, 6,
        6, 6, 6, 6,
        6, 6, 6, 6,
        6, 6, 6, 6,
        6, 6, 6, 6,
        6, 6, 6, 6],
    10: [0, 1, 2, 3,
         4, 4, 5, 5,
         6, 6, 7, 7,
         6, 6, 7, 7,
         8, 8, 9, 9,
         8, 8, 9, 9,
         8, 8, 9, 9,
         8, 8, 9, 9],
    13: [0, 1, 2, 3,
         4, 5, 6, 7,
         8, 8, 9, 9,
         8, 8, 9, 9,
         10, 10, 11, 11,
         10, 10, 11, 11,
         12, 12, 12, 12,
         12, 12, 12, 12],
}


def expand_files(patterns):
    files = []
    for p in patterns:
        files.extend(sorted(glob.glob(p)))
    return [f for f in dict.fromkeys(files) if os.path.getsize(f) >= 32]


def load(files, device):
    sizes = [os.path.getsize(f) // 32 for f in files]
    total = sum(sizes)
    data = torch.empty((total, 32), dtype=torch.uint8, device=device)
    pos = 0
    for f, n in zip(files, sizes):
        arr = np.fromfile(f, dtype=np.uint8, count=n * 32).reshape(n, 32)
        data[pos:pos + n] = torch.from_numpy(arr).to(device)
        pos += n
    return data


class Features:
    def __init__(self, layout, kb, device):
        self.kb = kb
        self.layout = torch.tensor(layout, dtype=torch.long, device=device)
        table = ((torch.arange(256, device=device)[:, None] >> torch.arange(8, device=device)) & 1).bool()
        self.byte_bits = table

    def __call__(self, batch):
        b = batch.shape[0]
        dev = batch.device
        bits = self.byte_bits[batch[:, :8].long()].reshape(b, 64)
        nz = bits.nonzero()
        row, sq = nz[:, 0], nz[:, 1]
        counts = bits.sum(1)
        starts = torch.cumsum(counts, 0) - counts
        k = torch.arange(row.shape[0], device=dev) - starts[row]
        nib = batch[row, 8 + (k >> 1)].long()
        piece = (nib >> (4 * (k & 1))) & 15
        color = (piece >= 6).long()
        ptype = piece - 6 * color
        wk = torch.zeros(b, dtype=torch.long, device=dev)
        bk = torch.zeros(b, dtype=torch.long, device=dev)
        m = piece == 5
        wk[row[m]] = sq[m]
        m = piece == 11
        bk[row[m]] = sq[m]

        out = []
        for persp, ksq in ((0, wk), (1, bk ^ 56)):
            flip = 0 if persp == 0 else 56
            mirror = ((ksq & 7) >= 4).long() * 7
            k4 = ksq ^ mirror
            bucket = self.layout[(k4 >> 3) * 4 + (k4 & 7)]
            s = sq ^ flip ^ mirror[row]
            out.append(bucket[row] * 768 + (color != persp).long() * 384 + ptype * 64 + s)
        offsets = starts

        score = batch[:, 24].long() | (batch[:, 25].long() << 8)
        score = torch.where(score >= 32768, score - 65536, score).float()
        result = batch[:, 26].float() / 2
        stm = batch[:, 27].long()
        bucket = torch.clamp((counts - 2) // 4, 0, OUTPUT_BUCKETS - 1)
        # order as (side to move, other side) before the large embedding
        white_to_move = stm[row] == 0
        us = torch.where(white_to_move, out[0], out[1])
        them = torch.where(white_to_move, out[1], out[0])
        return us, them, offsets, stm, bucket, score, result


class Net(nn.Module):
    def __init__(self, kb, hl):
        super().__init__()
        self.kb, self.hl = kb, hl
        # per bucket weights plus a shared factor added to every bucket
        self.ft = nn.Parameter(torch.empty(kb, 768, hl).uniform_(-0.05, 0.05))
        self.ft_shared = nn.Parameter(torch.zeros(768, hl))
        self.ft_bias = nn.Parameter(torch.zeros(hl))
        self.out = nn.Linear(2 * hl, OUTPUT_BUCKETS)

    def forward(self, us, them, offsets, bucket):
        table = (self.ft + self.ft_shared).reshape(self.kb * 768, self.hl)
        a = nn.functional.embedding_bag(us, table, offsets, mode="sum")
        b = nn.functional.embedding_bag(them, table, offsets, mode="sum")
        x = torch.cat([a, b], 1) + self.ft_bias.repeat(2)
        x = torch.clamp(x, 0.0, 1.0)
        x = x * x
        return self.out(x).gather(1, bucket[:, None]).squeeze(1)

    @torch.no_grad()
    def clip(self):
        lim = 127 / QB
        self.ft.clamp_(-lim, lim)
        self.ft_shared.clamp_(-lim, lim)
        self.ft_bias.clamp_(-lim, lim)
        self.out.weight.clamp_(-lim, lim)


def export(net, layout, path):
    with torch.no_grad():
        kb, hl = net.kb, net.hl
        real = (net.ft + net.ft_shared).cpu().double().numpy()
        lim = 127 / QB
        real = np.clip(real, -lim, lim)
        ft_w = np.round(real * QA).astype("<i2").reshape(-1)
        ft_b = np.round(net.ft_bias.cpu().double().numpy() * QA).astype("<i2")
        out_w = np.round(net.out.weight.cpu().double().numpy() * QB)
        out_w = np.clip(out_w, -127, 127).astype("<i2").reshape(-1)
        out_b = np.round(net.out.bias.cpu().double().numpy() * QA * QB)
        out_b = np.clip(out_b, -32767, 32767).astype("<i2")
    header = b"QNN1" + struct.pack("<7I", 1, hl, kb, OUTPUT_BUCKETS, QA, QB, SCALE) + bytes(layout)
    assert len(header) == 64
    with open(path, "wb") as f:
        f.write(header)
        f.write(ft_w.tobytes())
        f.write(ft_b.tobytes())
        f.write(out_w.tobytes())
        f.write(out_b.tobytes())


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--data", nargs="+", required=True, help="glob patterns of record files")
    ap.add_argument("--val-files", nargs="*", default=[], help="glob patterns held out for validation")
    ap.add_argument("--out", required=True)
    ap.add_argument("--hl", type=int, default=512)
    ap.add_argument("--buckets", type=int, default=4, choices=sorted(LAYOUTS))
    ap.add_argument("--epochs", type=float, default=10)
    ap.add_argument("--batch", type=int, default=16384)
    ap.add_argument("--lr", type=float, default=1e-3)
    ap.add_argument("--final-lr", type=float, default=2e-5)
    ap.add_argument("--wdl", type=float, default=0.35, help="weight of the game result in the target")
    ap.add_argument("--init", default="", help="checkpoint to start from")
    ap.add_argument("--power", type=float, default=2.0, help="exponent of the loss |p - target|^power")
    ap.add_argument("--weight-decay", type=float, default=0.005)
    ap.add_argument("--max-score", type=float, default=1e9, help="drop positions with a larger |score|")
    ap.add_argument("--scale", type=float, default=400.0, help="centipawns per unit of the loss sigmoid")
    ap.add_argument("--ema", type=float, default=0.0,
                    help="decay of a weight average; exported as OUT, the raw net as OUT.raw.nnue")
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--max-seconds", type=float, default=1e9)
    args = ap.parse_args()

    torch.manual_seed(args.seed)
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    t0 = time.time()
    val_files = expand_files(args.val_files)
    train_files = [f for f in expand_files(args.data) if f not in set(val_files)]
    train = load(train_files, device)
    val = load(val_files, device) if val_files else None
    if args.max_score < 1e8:
        def keep(data):
            score = data[:, 24].to(torch.int32) | (data[:, 25].to(torch.int32) << 8)
            score = torch.where(score >= 32768, score - 65536, score)
            return data[score.abs() <= args.max_score]
        train = keep(train)
        val = None if val is None else keep(val)
    n = train.shape[0]
    print(f"train {n} positions from {len(train_files)} files, val {0 if val is None else val.shape[0]}"
          f" from {len(val_files)} files, loaded in {time.time() - t0:.1f} s", flush=True)

    layout = LAYOUTS[args.buckets]
    feats = Features(layout, args.buckets, device)
    net = Net(args.buckets, args.hl).to(device)
    if args.init:
        state = torch.load(args.init, map_location=device)
        net.load_state_dict(state["model"])
        print(f"initialised from {args.init}")
    opt = torch.optim.AdamW(net.parameters(), lr=args.lr, weight_decay=args.weight_decay, fused=True)

    total_steps = max(1, int(args.epochs * n / args.batch))
    warmup = min(200, total_steps // 10)

    def lr_at(step):
        if step < warmup:
            return args.lr * (step + 1) / warmup
        x = (step - warmup) / max(1, total_steps - warmup)
        return args.final_lr + 0.5 * (args.lr - args.final_lr) * (1 + math.cos(math.pi * x))

    def loss_of(batch):
        us, them, offsets, stm, bucket, score, result = feats(batch)
        pred = net(us, them, offsets, bucket)
        sign = torch.where(stm == 0, 1.0, -1.0)
        target_score = torch.sigmoid(score * sign / args.scale)
        target_result = torch.where(stm == 0, result, 1.0 - result)
        target = target_score * (1 - args.wdl) + target_result * args.wdl
        p = torch.sigmoid(pred * (SCALE / args.scale))
        return torch.mean(torch.abs(p - target) ** args.power)

    ema = None
    if args.ema > 0:
        ema = {k: v.detach().clone() for k, v in net.state_dict().items()}
    step = 0
    epoch = 0
    report_every = max(1, total_steps // 40)
    perm = None
    pos = n
    running, count = 0.0, 0
    t_train = time.time()
    while step < total_steps and time.time() - t0 < args.max_seconds:
        if pos + args.batch > n:
            perm = torch.randperm(n, device=device)
            pos = 0
            epoch += 1
        idx = perm[pos:pos + args.batch]
        pos += args.batch
        for g in opt.param_groups:
            g["lr"] = lr_at(step)
        opt.zero_grad(set_to_none=True)
        loss = loss_of(train[idx])
        loss.backward()
        opt.step()
        net.clip()
        if ema is not None:
            with torch.no_grad():
                decay = min(args.ema, (step + 10) / (step + 100))
                for k, v in net.state_dict().items():
                    ema[k].lerp_(v, 1 - decay)
        running += loss.item()
        count += 1
        step += 1
        if step % report_every == 0 or step == total_steps:
            msg = f"step {step}/{total_steps} epoch {epoch} lr {lr_at(step - 1):.2e} loss {running / count:.6f}"
            if val is not None:
                with torch.no_grad():
                    vl, vc = 0.0, 0
                    for s in range(0, val.shape[0], args.batch):
                        chunk = val[s:s + args.batch]
                        vl += loss_of(chunk).item() * chunk.shape[0]
                        vc += chunk.shape[0]
                msg += f" val {vl / vc:.6f}"
            rate = step * args.batch / (time.time() - t_train)
            print(msg + f" ({rate / 1e6:.2f} M pos/s)", flush=True)
            running, count = 0.0, 0

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    if ema is not None:
        export(net, layout, os.path.splitext(args.out)[0] + ".raw.nnue")
        net.load_state_dict(ema)
        if val is not None:
            with torch.no_grad():
                vl = sum(loss_of(val[s:s + args.batch]).item() * val[s:s + args.batch].shape[0]
                         for s in range(0, val.shape[0], args.batch)) / val.shape[0]
            print(f"averaged weights val {vl:.6f}")
    export(net, layout, args.out)
    torch.save({"model": net.state_dict(), "hl": args.hl, "buckets": args.buckets},
               os.path.splitext(args.out)[0] + ".pt")
    print(f"wrote {args.out} after {time.time() - t0:.1f} s")


if __name__ == "__main__":
    main()
