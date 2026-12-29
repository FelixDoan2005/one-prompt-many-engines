#!/usr/bin/env bash
# Builds the competition binary from nets/quillon.nnue in a fresh directory
# (profile guided), stores it with a source snapshot under releases/NAME and
# runs the public checks on exactly that file.
# Usage (from the repository root, Git Bash or MSYS2 with GCC on PATH):
#   tools/make_release.sh NAME
set -euo pipefail
cd "$(dirname "$0")/.."
name=$1
build=work/release-$name
out=releases/$name
[ -f nets/quillon.nnue ] || { echo "nets/quillon.nnue is missing"; exit 1; }
[ -e "$out" ] && { echo "$out already exists"; exit 1; }
rm -rf "$build"
tools/build_pgo.sh "$build"
mkdir -p "$out"
cp "$build/quillon.exe" "$out/quillon.exe"
mkdir -p "$out/source/nets"
cp -r CMakeLists.txt src tests tools "$out/source/"
rm -rf "$out/source/tools/__pycache__"
cp nets/quillon.nnue "$out/source/nets/"
{
    echo "Build: tools/make_release.sh $name (PGO, -march=x86-64-v3, $(g++ --version | head -1))"
    echo "Source snapshot and embedded network: source/"
} > "$out/BUILD.txt"
(cd "$out" && sha256sum quillon.exe source/nets/quillon.nnue > SHA256.txt)
tools/release_check.sh "$out/quillon.exe" "$out/checks"
cat "$out/SHA256.txt"
