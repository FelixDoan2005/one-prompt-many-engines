#!/usr/bin/env python3
"""Send UCI command blocks to an engine, waiting for bestmove after each 'go'.
Usage: uci_probe.py ENGINE "cmd1;cmd2;go depth 6" ["setoption ...;position ...;go ..."] ...
Each argument is a ';'-separated block. Prints the last info line and bestmove of each go."""
import os
import subprocess
import sys
import time


def main():
    eng = subprocess.Popen([os.path.abspath(sys.argv[1])], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)

    def send(c):
        eng.stdin.write(c + "\n")
        eng.stdin.flush()

    send("uci")
    while eng.stdout.readline().strip() != "uciok":
        pass
    verbose = "-v" in sys.argv
    for block in sys.argv[2:]:
        if block == "-v":
            continue
        for cmd in block.split(";"):
            cmd = cmd.strip()
            if not cmd:
                continue
            send(cmd)
            if cmd.startswith("go"):
                t0 = time.time()
                last = ""
                while True:
                    line = eng.stdout.readline().strip()
                    if verbose and line.startswith("info"):
                        print("   ", line)
                    if line.startswith("info") and " pv " in line:
                        last = line
                    if line.startswith("bestmove") or line.startswith("nodes"):
                        print(f"{cmd} | {last} | {line} | {time.time()-t0:.3f}s")
                        break
            elif cmd == "isready":
                while eng.stdout.readline().strip() != "readyok":
                    pass
    send("quit")
    eng.wait(timeout=5)


if __name__ == "__main__":
    main()
