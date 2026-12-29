#!/usr/bin/env bash
# Runs the public checks and records identity data for one engine executable.
# Usage (from the repository root): tools/release_check.sh ENGINE OUTDIR
set -u
engine=$1
out=$2
mkdir -p "$out"
status=0

run() {  # name, command...
    local name=$1
    shift
    if "$@" > "$out/$name.txt" 2>&1; then
        echo "PASS $name"
    else
        echo "FAIL $name (see $out/$name.txt)"
        status=1
    fi
}

run check_seed4049 timeout 600 python engine_lab.py check "$engine" --deep --positions 500
run check_seed17011 timeout 600 python engine_lab.py check "$engine" --positions 200 --seed 17011
run search_checks timeout 300 python search_checks.py "$engine"
run bench timeout 300 "$engine" bench 12
# startup from an unrelated directory: the network must be inside the binary
unrelated=$(mktemp -d)
absolute=$(cd "$(dirname "$engine")" && pwd)/$(basename "$engine")
(cd "$unrelated" && printf 'uci\nisready\nposition startpos\ngo movetime 500\nwait\nquit\n' |
    timeout 60 "$absolute") > "$out/unrelated_cwd.txt" 2>&1
if grep -q '^bestmove [a-h]' "$out/unrelated_cwd.txt"; then
    echo "PASS unrelated_cwd"
else
    echo "FAIL unrelated_cwd"
    status=1
fi
rmdir "$unrelated"
sha256sum "$engine" > "$out/sha256.txt"
cat "$out/sha256.txt"
tail -1 "$out/bench.txt"
exit $status
