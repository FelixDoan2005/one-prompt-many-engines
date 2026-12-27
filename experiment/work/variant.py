"""variant.py NET NAME=... builds: reads work/variants.py dict VARIANTS{name: [(file, old, new), ...]} and builds each with NET."""
import sys, os, shutil, subprocess, importlib.util
from concurrent.futures import ThreadPoolExecutor
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(root)
net = sys.argv[1]
spec = importlib.util.spec_from_file_location("v", sys.argv[2]); mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
only = sys.argv[3:]
FLAGS = "-std=c++20 -O3 -march=native -mtune=skylake -DLARK_PEXT -DNDEBUG -static".split()
def build(item):
    name, edits = item
    d = f"work/var/{name}"
    shutil.rmtree(d, ignore_errors=True); shutil.copytree("src", d + "/src")
    flags = list(FLAGS); use = net
    for e in edits:
        if e[0] == "flag": flags.append(e[1]); continue
        if e[0] == "net": use = e[1]; continue
        p = f"{d}/src/{e[0]}"; s = open(p, encoding="utf-8").read()
        if s.count(e[1]) != 1: return f"{name}: pattern found {s.count(e[1])} times in {e[0]}: {e[1][:60]!r}"
        open(p, "w", encoding="utf-8", newline="\n").write(s.replace(e[1], e[2]))
    open(f"{d}/main.cpp", "w").write('#include "src/uci.h"\nint main(int c, char** v) { return LARK_NS::engine_main(c, v); }\n')
    f = flags + [f'-DLARK_NET_CONFIG="{root}/work/nets/{use}.h"'.replace("\\", "/"), f'-DLARK_NET_FILE="work/nets/{use}.nnue"']
    r = subprocess.run(["g++", *f, f"{d}/main.cpp", "src/net_data.cpp", "-o", f"work/bin/var_{name}.exe"], capture_output=True, text=True)
    if r.returncode: return f"{name}: BUILD FAILED {r.stderr[:1500]}"
    b = subprocess.run([os.path.abspath(f"work/bin/var_{name}.exe"), "bench", "11"], capture_output=True, text=True).stdout.strip().splitlines()[-1]
    return f"{name}: {b}"
items = [(k, v) for k, v in mod.VARIANTS.items() if not only or k in only]
with ThreadPoolExecutor(5) as ex:
    for r in ex.map(build, items): print(r, flush=True)
