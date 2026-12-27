"""waitfor.py SECONDS FILE TEXT : returns when TEXT appears in FILE (last lines printed), or after SECONDS"""
import sys, time
end = time.time() + float(sys.argv[1]); path, text = sys.argv[2], sys.argv[3]
found = False
while time.time() < end and not found:
    try:
        found = text in open(path, errors="ignore").read()
    except OSError:
        pass
    if not found: time.sleep(1)
print("found" if found else "not yet", time.strftime("%H:%M:%SZ", time.gmtime()))
try:
    print("\n".join(x[:300] for x in open(path, errors="ignore").read().splitlines()[-3:]))
except OSError: pass
