"""elsewhere.py EXE : starts the engine from an unrelated empty folder with a bare environment and plays a move"""
import os, subprocess, sys, tempfile
exe = os.path.abspath(sys.argv[1])
with tempfile.TemporaryDirectory() as d:
    env = {k: os.environ[k] for k in ("SYSTEMROOT",) if k in os.environ}
    p = subprocess.run([exe], input="uci\nsetoption name Hash value 32\nsetoption name Threads value 1\nisready\nucinewgame\nposition startpos moves e2e4\ngo movetime 200\n", capture_output=True, text=True, cwd=d, env=env, timeout=20)
    lines = p.stdout.splitlines()
    print("folder", d, "| exit", p.returncode, "|", [x for x in lines if x.startswith("id name")][0], "|", "readyok" in lines, "|", lines[-1], "| files left:", os.listdir(d))
