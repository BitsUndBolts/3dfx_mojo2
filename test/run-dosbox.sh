#!/bin/bash
# One MOJO2 run in DOSBox-X without a window (needs dosbox-x and xvfb-run).
#   test/run-dosbox.sh <name> "<MOJO2 options>" [MOJO2.CFG to use]
# Result: $OUT/<name>.MOJO2.LOG (and M2INIT.LOG, MOJO2.CFG, M2R.BIN if written).
# Environment: EXE (default dist/MOJO2.EXE), OUT (default build/sim),
#   VOODOO=software|false (false: no Voodoo in the PC), MAXMEM=true (4 + 4 MB),
#   EXTRA_FILES="file ..." (copied next to MOJO2.EXE, e.g. a VOODOO.INI), TMO (seconds).
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
NAME=$1; ARGS=${2:-/AUTO}; CFG=${3:-}
EXE=${EXE:-$ROOT/dist/MOJO2.EXE}; OUT=${OUT:-$ROOT/build/sim}; TMO=${TMO:-300}
W=$(mktemp -d /tmp/mojo2.XXXXXX)
mkdir -p "$W/c" "$OUT"
cp "$EXE" "$W/c/MOJO2.EXE"
[ -n "$CFG" ] && [ -f "$CFG" ] && cp "$CFG" "$W/c/MOJO2.CFG"
for x in ${EXTRA_FILES:-}; do cp "$x" "$W/c/"; done
sed -e '/^\[autoexec\]/,$d' -e "s/^voodoo_card=.*/voodoo_card=${VOODOO:-software}/" \
    -e "s/^voodoo_maxmem=.*/voodoo_maxmem=${MAXMEM:-false}/" "$ROOT/test/dosbox-x.conf" > "$W/db.conf"
cat >> "$W/db.conf" <<CONF
[autoexec]
mount c $W/c
c:
MOJO2 $ARGS
if errorlevel 1 echo 1 >> EXIT1.TXT
exit
CONF
S=$(date +%s)
# a DOSBox-X that is told to stop asks a question on its hidden screen and writes
# messages without end: kill it for good after 5 s, no file larger than 64 MB
ulimit -f 65536
timeout -k 5 "$TMO" xvfb-run -a dosbox-x -conf "$W/db.conf" -nomenu -nogui -fastlaunch -exit >"$W/dosbox.out" 2>&1
RC=$?
for f in MOJO2.LOG M2INIT.LOG MOJO2.CFG M2R.BIN; do
  [ -f "$W/c/$f" ] && cp "$W/c/$f" "$OUT/$NAME.$f"
done
printf '%-14s dosbox rc=%s  %3ss  MOJO2 exit code %s  log %s bytes\n' "$NAME" "$RC" "$(( $(date +%s) - S ))" \
  "$([ -s "$W/c/EXIT1.TXT" ] && echo '>= 1' || echo 0)" "$(stat -c %s "$W/c/MOJO2.LOG" 2>/dev/null || echo none)"
rm -rf "$W"
