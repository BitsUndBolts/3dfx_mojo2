#!/bin/bash
# MOJO2 (native test build) against every fake card of fake.c: /AUTO, and the
# whole menu driven by a key script. Prints one line per run; a run is clean
# when asan=none and hang=0. "virt" = seconds of register polling, counted as
# 1 microsecond per access (MOJO2's own estimate: 1,000,000 status reads = 1 s).
#   test/native/build.sh && test/native/run-fake.sh
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
BIN=${BIN:-$ROOT/build/native/mojo2n}
OUT=${OUT:-$ROOT/build/native/runs}
KEYS=' 1 P 2 W O F 3 4 5 6 7 8 R L\^51\^49\^50\^48\^47\^4F \eC123456789FFWW0W\eMDTS78S9~B~R~\eSL1230 S0FE07~xS0BO15~xS42~xS51~xSB~1~2~xS1~xS2~xS3~xS6~x\eSH~+~*~6~W~R~N~0~D~\e\eS9~T~F~A~R~\e\eV234567IOFQ\^4B\^48 \eMDTA R Q'
one() {   # name fake args keys [late] [one more variable, e.g. SST_BOARDS=0] [folder to make first]
  local D=$OUT/$1; rm -rf "$D"; mkdir -p "$D"
  [ -n "${7:-}" ] && mkdir "$D/$7"
  local S=$(date +%s.%N)
  ( cd "$D" && env -i PATH=. M2_FAKE="$2" M2_KEYS="$4" M2_LATE="${5:-}" M2_WALL=${M2_WALL:-900} ${6:-M2_X=} \
      ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$BIN" $3 > out.txt 2> err.txt )
  local RC=$?
  printf '%-22s rc=%-3s wall=%5.1fs virt=%8ss ubsan=%-2s hang=%s asan=%s %s\n' "$1" "$RC" \
    "$(echo "$(date +%s.%N) - $S" | bc)" \
    "$(grep -o 'virtual time [0-9.]* s' "$D/err.txt" | tail -1 | awk '{print $3}')" \
    "$(grep 'runtime error' "$D/err.txt" | grep -vc '/sst1/')" \
    "$(grep -c 'WALL-CLOCK TIMEOUT' "$D/err.txt")" \
    "$(grep -m1 'ERROR: AddressSanitizer' "$D/err.txt" | sed 's/.*AddressSanitizer: //; s/ on address.*//' | grep . || echo none)" \
    "$(grep -m1 -A6 'ERROR: AddressSanitizer' "$D/err.txt" | grep -m1 ' in [a-zA-Z_0-9]* /' | sed 's/.* in //')"
}
for p in ok alias busy tmuhang tmubusy fifofull ones zeros random nodac nopci novoodoo nearid nobar voodoo2 banshee voodoo3 voodoo5; do one auto_$p $p "/AUTO" ""; done
for n in 220000 300000 600000; do one auto_hang_after_$n busylate "/AUTO" "" $n; done
# SST_BOARDS must not change anything: same result as auto_ok, MOJO2.LOG the same but for one warning
for v in 0 -1 2 99; do one auto_boards_$v ok "/AUTO" "" "" SST_BOARDS=$v; done
# MOJO2.LOG cannot be created (a folder of that name is in the way): a warning on the screen, nothing else
one auto_nolog ok "/AUTO" "" "" "" MOJO2.LOG
one menu_nolog ok "" ' A L R V\e S\e Q' "" "" MOJO2.LOG
for s in 4 4b 4c 4d 5 6 7 9 10; do one sim_hang_$s ok "/AUTO /SIM:hang:$s" ""; done
for m in V S; do one menu_hang_$m ok "/SIM:hang:$m" ' V2\eS3~x\e  S3~x\e  R Q'; done
one hold ok "/HOLD:B:7:1:3" ""
one hold_tex ok "/HOLD:T2:12:0:2" ""
one hold_hang ok "/HOLD:B:7:1 /SIM:hang:S" ""
one warm ok "/WARM:1" ""
one warm_tmuhang tmuhang "/WARM:1" ""
one warm_busylate busylate "/WARM:1" "" 700000
one menu_hang ok "/SIM:hang:5" ' A 2 V\e S\e R A Q'
for s in fbopen:1:7 fbsel:3:0 fbsel:4:1 fbsel:2:3 dqdet:10:7:3 bridge:3:4 tmudead fbchip:1:7 rdpath:23:19 texshort:0:12:13; do
  one sim_$(echo $s | tr ':' '_') ok "/AUTO /SIM:$s" ""
done
for p in ok alias busy tmuhang tmubusy fifofull random nopci novoodoo nearid nobar nodac zeros voodoo2 voodoo3; do one menu_$p $p "" "$KEYS"; done
# A fault that is there in the first run and gone in the second one of the same
# session ("\!" in the key script switches /SIM off): the second report must be
# the one a session without any fault gives. "left over" lists what is not.
second() { awk '/^== SUMMARY/{c++} c==2' "$1" | grep -v '^  Time\|press a key'; }
one two_runs_ref ok "" ' A A Q' > /dev/null
second "$OUT/two_runs_ref/MOJO2.LOG" > "$OUT/two_runs_ref.txt"
left=
while IFS='|' read -r n o; do
  case "$n" in ''|'#'*|healthy) continue;; esac
  one two_$n ok "${o#/AUTO }" ' A \!A Q' > /dev/null
  second "$OUT/two_$n/MOJO2.LOG" | cmp -s - "$OUT/two_runs_ref.txt" || left="$left $n"
  grep -q 'ERROR: AddressSanitizer\|WALL-CLOCK TIMEOUT' "$OUT/two_$n/err.txt" && left="$left $n(asan/hang)"
done < "$ROOT/test/sims.list"
echo "two runs in one session, fault only in the first: left over in the second report:${left:- nothing}"
