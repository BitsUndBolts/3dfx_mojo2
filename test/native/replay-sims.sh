#!/bin/bash
# The verdict code under ASan for real results: builds MOJO2.EXE with the dump
# hook (dump-r.patch, in a temporary copy of the tree), runs every simulation of
# test/sims.list in DOSBox-X, and feeds each result to build/native/replay, which
# calls verdict() and result_page() for all 9216 combinations of the menu C
# settings (card, replaced, reworked, freeze spray, own chip names).
#   WATCOM=/path/to/openwatcom test/native/replay-sims.sh
# Needs: Open Watcom 2, dosbox-x, xvfb-run, and test/native/build.sh done.
set -e
: "${WATCOM:?set WATCOM to your OpenWatcom 2 installation}"
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d /tmp/mojo2dump.XXXXXX)
git -C "$ROOT" ls-files -z | (cd "$ROOT" && xargs -0 tar -cf - ) | tar -xf - -C "$T"
patch -s -p1 -d "$T" < "$HERE/dump-r.patch"
( cd "$T" && sh build.sh >/dev/null 2>&1 ) || { echo "build of the dump variant failed"; exit 1; }
export EXE=$T/dist/MOJO2.EXE OUT=${OUT:-$ROOT/build/native/dump}
"$ROOT/test/run-sims.sh" "$OUT"
for f in "$OUT"/*.M2R.BIN; do
  n=$(basename "$f" .M2R.BIN)
  if env -i PATH=. ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$ROOT/build/native/replay" "$f" > "$OUT/$n.replay" 2>&1
  then echo "$n: $(tail -1 "$OUT/$n.replay" | sed 's/.*BIN: //')"
  else echo "$n: FAILED - see $OUT/$n.replay"; fi
done
rm -rf "$T"
