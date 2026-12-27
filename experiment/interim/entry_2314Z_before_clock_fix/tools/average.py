#!/usr/bin/env python3
"""Averages the weights of networks fine-tuned from the same parent.

    python tools/average.py work/nets/a work/nets/b --valid work/data/v --out work/nets/mean

Prints loss and rank agreement on the validation folders. With --out the average
is written in the formats that train.py writes.
"""
import argparse
import json
import shutil

import torch

import train as T


def ranks(x):
    return x.argsort().argsort().float()


def judge(net, records, buckets, extras, scale):
    """Loss as in training with result weight 0.12, and the rank correlation of
    outputs and search scores."""
    outs, scores, total = [], [], 0.0
    with torch.no_grad():
        for chunk in records.split(25000):
            own, opp, kb1, kb2, count, score, result, _ = T.decode(chunk, buckets, 1, extras)
            out = net(own, opp, kb1, kb2, count)
            target = 0.12 * result + 0.88 * torch.sigmoid(score / scale)
            total += (torch.sigmoid(out) - target).abs().pow(2.5).sum().item()
            outs.append(out)
            scores.append(score.float())
    pair = torch.stack((ranks(torch.cat(outs)), ranks(torch.cat(scores))))
    return total / len(records), torch.corrcoef(pair)[0, 1].item()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("nets", nargs="+", help="path of each network without extension")
    ap.add_argument("--valid", nargs="+", required=True, help="validation folders")
    ap.add_argument("--out", default="", help="path of the average without extension")
    args = ap.parse_args()

    shape = json.load(open(args.nets[0] + ".json"))
    mean = None
    for name in args.nets:
        weights = torch.load(name + ".pt")
        if mean is None:
            mean = {k: torch.zeros_like(v, dtype=torch.float64) for k, v in weights.items()}
        for k, v in weights.items():
            mean[k] += v.double() / len(args.nets)

    net = T.Deep(shape["l1"], shape["kb"], shape["ob"], shape["l2"], shape["l3"], 1, shape["extras"]).to(T.device)
    net.load_state_dict({k: v.float() for k, v in mean.items()})
    net.ft.dtype = torch.float32
    net.eval()
    buckets = torch.tensor(T.KING_LAYOUTS[shape["kb"]], device=T.device)
    sets = [T.Dataset([folder], holdout=1.0).validation(200000) for folder in args.valid]
    for folder, records in zip(args.valid, sets):
        loss, rank = judge(net, records, buckets, shape["extras"], shape["scale"])
        print(f"{folder}: loss {loss:.6f} rank correlation {rank:.5f} over {len(records)} positions", flush=True)

    if args.out:
        torch.save(net.state_dict(), args.out + ".pt")
        with torch.no_grad():
            net.export(args.out + ".nnue", T.decode(sets[0][:50000], buckets, 1, shape["extras"])[:4])
            sample = sets[0][:4096]
            own, opp, kb1, kb2, count = T.decode(sample, buckets, 1, shape["extras"])[:5]
            out = net(own, opp, kb1, kb2, count) * shape["scale"]
        sample.cpu().numpy().tofile(args.out + ".sample.bin")
        out.float().cpu().numpy().astype("<f4").tofile(args.out + ".sample.f32")
        shutil.copy(args.nets[0] + ".h", args.out + ".h")
        with open(args.out + ".json", "w") as f:
            json.dump({**shape, "out": args.out, "average_of": args.nets}, f, indent=1)


if __name__ == "__main__":
    main()
