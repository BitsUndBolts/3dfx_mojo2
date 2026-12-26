#!/bin/bash
# The one frame buffer fault with a known answer, as a fixed test: the Diamond
# Monster 3D of docs/REPAIRS.md. FB_DATA_23 (FB-B bit 7) carried no data, and
# the reason was the FBI chip. /SIM:fbopen:1:7 fails at the rates of the real
# card (samples/monster3d/22_v2.5_orig_drams.LOG). This script runs it with
# MOJO2.CFG as it was after each repair step and checks that
#   - the line is found and called open, not a leak or a short,
#   - the share of the FBI grows with every step and leads after the last one,
#   - the health rating names the same part as MOST LIKELY CAUSE.
#   test/repair-steps.sh        needs what run-dosbox.sh needs, about 2 minutes
ROOT=$(cd "$(dirname "$0")/.." && pwd)
export OUT=${OUT:-$ROOT/build/steps}
mkdir -p "$OUT"
step() { printf 'CARD=monster3d\r\nREPLACED=%s\r\nREWORKED=%s\r\nCOLD=%s\r\n' "$2" "$3" "$4" > "$OUT/$1.in"; }
step 1new      ""       ""                    ""
step 2joints   ""       "fbipins,fbdrampins"  ""
step 3drams    "fbdram" "fbipins,fbdrampins"  ""
step 4cold     "fbdram" "fbipins,fbdrampins"  "nochange"
step 5fbi      "fbdram,fbi" "fbipins,fbdrampins" "nochange"
printf '%s\n' 1new 2joints 3drams 4cold 5fbi | xargs -P 2 -I{} "$ROOT/test/run-dosbox.sh" {} "/AUTO /SIM:fbopen:1:7" "$OUT/{}.in"
bad=0; last=0
say() { echo "  WRONG: $*"; bad=1; }
for n in 1new 2joints 3drams 4cold 5fbi; do
  L=$(tr -d '\r' < "$OUT/$n.MOJO2.LOG")
  R=$(awk '/^== RESULT/{p=1} p' <<< "$L")
  C=$(awk '/^== MOST LIKELY CAUSE/{p=1} /Most likely OK/{p=0} p' <<< "$L")
  fbi=$(awk '/%  FBI chip/{gsub("%","",$1); print $1; exit}' <<< "$C")
  health=$(sed -n 's/^  FBI \([0-9]*\)%.*/\1/p' <<< "$R" | head -1)
  top=$(grep -m1 -E '^ +[0-9]+%  ' <<< "$C")
  echo "$n: FBI share ${fbi:-0}%, FBI health ${health:-?}%, first cause:$top"
  grep -q 'FB-B bit 7 carries NO DATA' <<< "$L" || say "$n: the line is not called open"
  grep -q 'INTERFERE' <<< "$L" && say "$n: called a leak between two lines"
  [ $((${fbi:-0} + ${health:-0})) -ge 99 ] && [ $((${fbi:-0} + ${health:-0})) -le 101 ] || say "$n: rating and cause disagree"
  case $n in
    5fbi) grep -q 'FBI chip' <<< "$top" && say "$n: blames the FBI that was just replaced" ;;
    *) [ "${fbi:-0}" -ge "$last" ] || say "$n: the FBI's share went down"; last=${fbi:-0} ;;
  esac
  [ $n = 4cold ] && { grep -q 'FBI chip' <<< "$top" || say "$n: the FBI does not lead"; }
done
[ $bad = 0 ] && echo "repair steps: all as expected"
exit $bad
