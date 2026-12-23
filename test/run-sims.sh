#!/bin/bash
# Every run of test/sims.list in DOSBox-X, two at a time (about 15 minutes).
#   test/run-sims.sh [output folder]              default build/sim
#   test/run-sims.sh <folder> <reference folder>  also compare the logs with an
#                                                 earlier run (run times ignored)
ROOT=$(cd "$(dirname "$0")/.." && pwd)
export OUT=${1:-$ROOT/build/sim}
REF=${2:-}
mkdir -p "$OUT"
grep -v '^#' "$ROOT/test/sims.list" | grep . | xargs -P 2 -I{} bash -c \
  'IFS="|" read n a <<< "{}"; "'"$ROOT"'/test/run-dosbox.sh" "$n" "$a"'
[ -z "$REF" ] && exit 0
norm() { sed 's/\r$//' "$1" | grep -v '^  Time [0-9]* s\.'; }
for f in "$OUT"/*.MOJO2.LOG; do
  n=$(basename "$f" .MOJO2.LOG)
  [ -f "$REF/$n.MOJO2.LOG" ] || { echo "$n: not in $REF"; continue; }
  d=$(diff <(norm "$REF/$n.MOJO2.LOG") <(norm "$f") | grep -c '^[<>]')
  echo "$n: $d lines differ"
done
