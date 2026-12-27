"""Keeps one copy of every position that was generated repeatedly by the old seeding."""
import numpy as np, glob, os, re, collections
def keys(r):
    v = r[:, :24].copy().view('<u8').astype(np.uint64)
    with np.errstate(over='ignore'):
        return v[:, 0] * np.uint64(0x9E3779B97F4A7C15) ^ v[:, 1] * np.uint64(0xBF58476D1CE4E5B9) ^ (v[:, 2] + np.uint64(1)) * np.uint64(0x94D049BB133111EB)
os.makedirs("work/data/u", exist_ok=True)
files = collections.defaultdict(list)
for d in ("g0", "g1", "g2n1", "g2n2", "g3", "val3", "g3s", "g3a", "g4"):
    for f in glob.glob(f"work/data/{d}/*.bin"):
        s, t = map(int, re.search(r"s(\d+)_t(\d+)\.bin", f).groups())
        if d == "g4" and s not in (1016, 1017, 3016): continue
        files[t].append((d, s, f))
total = collections.Counter(); kept = collections.Counter()
if os.name == "nt":
    import ctypes
    k32 = ctypes.windll.kernel32; k32.GetCurrentProcess.restype = ctypes.c_void_p; k32.SetPriorityClass(ctypes.c_void_p(k32.GetCurrentProcess()), 0x8000)
for t in sorted(files):
    rows, names = [], []
    for d, s, f in files[t]:
        r = np.fromfile(f, dtype=np.uint8); rows.append(r[:len(r) // 32 * 32].reshape(-1, 32)); names.append("g3" if d == "val3" else d)
    r = np.concatenate(rows)
    first = np.zeros(len(r), bool); first[np.unique(keys(r), return_index=True)[1]] = True
    out = collections.defaultdict(list); at = 0
    for name, x in zip(names, rows):
        fresh = first[at:at + len(x)]; at += len(x)
        total[name] += len(x); kept[name] += int(fresh.sum()); out[name].append(x[fresh])
    for d, parts in out.items():
        np.concatenate(parts).tofile(f"work/data/u/{d}_t{t}.bin")
    print("stream", t, len(r), int(first.sum()), flush=True)
for d in total: print(d, "had", round(total[d] / 1e6, 2), "M, unique", round(kept[d] / 1e6, 2), "M")
print("all", round(sum(kept.values()) / 1e6, 2), "M unique")
