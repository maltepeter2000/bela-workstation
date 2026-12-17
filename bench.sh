#!/bin/sh
# usage: sh bench.sh "<image in the library>" "<instrument>" [more eps_bench options]
# Runs eps_bench with the library /root/eps-lib, block 64 at 44.1 kHz, and keeps the output.
D=$(cd "$(dirname "$0")" && pwd)
LIB=${EPS_LIB:-/root/eps-lib}
[ $# -ge 2 ] || { echo "usage: sh bench.sh <image> <instrument> [options]"; exit 2; }
IMG=$1; INST=$2; shift 2
OUT="$D/bench-$(date +%Y%m%d-%H%M%S).txt"
chmod +x "$D/eps_bench"
command -v clang++ >/dev/null || command -v g++ >/dev/null || echo "no clang++/g++: no compiled effects"
"$D/eps_bench" --lib "$LIB" --image "$IMG" --file "$INST" --block 64 --sr 44100 --cache "$LIB/esp-cache" "$@" 2>&1 | tee "$OUT"
echo "-> $OUT"
