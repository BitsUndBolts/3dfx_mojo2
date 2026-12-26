#!/bin/sh
# Build MOJO2.EXE (DOS, one file) with Open Watcom 2.
# The DOS extender (DOS/32A, part of Open Watcom) is linked into the EXE.
#   WATCOM=/path/to/openwatcom ./build.sh
# Output: build/MOJO2.EXE, copied to dist/MOJO2.EXE
set -e
: "${WATCOM:?set WATCOM to your OpenWatcom 2 installation}"
for b in binl64 binl binnt64 binnt; do
  if [ -d "$WATCOM/$b" ]; then PATH="$WATCOM/$b:$PATH"; break; fi
done
PATH="$PATH:$WATCOM/binw"          # dos32a.exe, the stub wlink puts into the EXE
export PATH INCLUDE="$WATCOM/h"
ROOT=$(cd "$(dirname "$0")" && pwd)
OUT=$ROOT/build
mkdir -p "$OUT"
cd "$OUT"
CF="-bt=dos -5r -fp5 -mf -zq -ox -s -w3 -ei -zp4 -D__DOS32__ -D__DOS__ -DINIT_DOS -I$ROOT/inc -I$ROOT/sst1 -I$WATCOM/h"
# 3dfx SST-1 init code + fxpci
for f in sst1init info print parse gamma util sli video dac fxpci fxdpmi2 sst1_pci fxmsr fxinfo; do
  wcc386 $CF -fo=$f.obj "$ROOT/sst1/$f.c"
done
# MOJO2
for f in console hw wiring tests measure health mojo2; do
  wcc386 $CF -w4 -fo=$f.obj "$ROOT/src/$f.c"
done
OBJS=""
for o in *.obj; do OBJS="$OBJS file $o"; done
wlink system dos32a name MOJO2.EXE option stack=128k option quiet $OBJS
cp MOJO2.EXE "$ROOT/dist/MOJO2.EXE"
ls -l "$ROOT/dist/MOJO2.EXE"
