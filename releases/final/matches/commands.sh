#!/usr/bin/env bash
# Timed matches for the release binary (run from anywhere): release_matches.sh EXE OUTDIR
cd "$(dirname "$0")/.."
exe=$1; out=$2
mkdir -p "$out"
op=work/openings/release.fen
echo "== smoke (supplied engine_lab.py, 2000+20)"
timeout 600 python engine_lab.py match "$exe" releases/baseline/quillon-baseline.exe --pairs 6 --base-ms 2000 \
    --inc-ms 20 --out "$out/smoke_2s+20ms.pgn" > "$out/smoke.txt" 2>&1
tail -3 "$out/smoke.txt"
echo "== vs fallback-net3, 5+0.05"
timeout 1500 python tools/match.py "$exe" releases/fallback-net3/quillon.exe --openings $op --pairs "${P1:-200}" \
    --concurrency 12 --tc 5000+50 --hash 32 --seed 11 --pgn "$out/vs_fallback_5s+50ms.pgn" \
    > "$out/vs_fallback.txt" 2>&1
tail -3 "$out/vs_fallback.txt"
echo "== vs baseline, 5+0.05"
timeout 900 python tools/match.py "$exe" releases/baseline/quillon-baseline.exe --openings $op --pairs "${P2:-50}" \
    --concurrency 12 --tc 5000+50 --hash 32 --seed 12 --pgn "$out/vs_baseline_5s+50ms.pgn" \
    > "$out/vs_baseline.txt" 2>&1
tail -3 "$out/vs_baseline.txt"
echo "== vs fallback-net3, 30+0.3"
timeout 900 python tools/match.py "$exe" releases/fallback-net3/quillon.exe --openings $op --pairs "${P3:-24}" \
    --concurrency 12 --tc 30000+300 --hash 32 --seed 13 --pgn "$out/vs_fallback_30s+300ms.pgn" \
    > "$out/vs_fallback_long.txt" 2>&1
tail -3 "$out/vs_fallback_long.txt"
