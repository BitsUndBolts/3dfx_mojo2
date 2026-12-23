#!/bin/bash
# Native test build of MOJO2 (Linux, gcc -m32) with AddressSanitizer and UBSan.
# The real sources are compiled against a fake Voodoo (fake.c); see README.md.
#   test/native/build.sh            -> build/native/mojo2n and build/native/replay
# Needs: gcc with 32-bit support (Ubuntu: apt install gcc-multilib).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
OUT=${1:-$ROOT/build/native}
rm -rf "$OUT"; mkdir -p "$OUT/src" "$OUT/sst1"
cp "$ROOT"/src/*.c "$ROOT"/src/*.h "$OUT/src/"
cp "$ROOT"/sst1/*.c "$ROOT"/sst1/*.h "$OUT/sst1/"
rm -f "$OUT/sst1/fxdpmi2.c"                    # DOS platform layer: fake.c replaces it

# console.c writes to B800:0 and reads the BIOS data area: use two arrays
sed -i -e 's|static unsigned short \*vram = (unsigned short \*)0xB8000;|extern unsigned short fake_vram[]; extern unsigned char fake_bda[]; static unsigned short *vram = fake_vram;|' \
       -e 's|if (mode == 7) vram = (unsigned short \*)0xB0000;|(void)mode;|' \
       -e 's|\*(unsigned char \*)0x484|fake_bda[0x84]|; s|\*(unsigned short \*)0x44A|fake_bda[0x4A]|; s|\*(unsigned char \*)0x449|fake_bda[0x49]|; s|\*(unsigned char \*)0x450|fake_bda[0x50]|; s|\*(unsigned char \*)0x451|fake_bda[0x51]|' "$OUT/src/console.c"
grep -q fake_vram "$OUT/src/console.c" || { echo "console.c has changed: adapt the sed lines in $0"; exit 1; }
# every register access goes through sst1InitRead32/Write32: fake.c provides them
sed -i -e 's|FX_CSTYLE sst1InitWrite32(|FX_CSTYLE orig_sst1InitWrite32(|; s|FX_CSTYLE sst1InitRead32(|FX_CSTYLE orig_sst1InitRead32(|' "$OUT/sst1/util.c"
grep -q orig_sst1InitRead32 "$OUT/sst1/util.c" || { echo "util.c has changed: adapt the sed line in $0"; exit 1; }

CF="-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -U__linux__ -Ulinux -U__linux -m32 -g -O1 -fno-omit-frame-pointer"
CF="$CF -fsanitize=address,undefined -fno-sanitize=alignment -D__DOS32__ -D__DOS__ -DINIT_DOS"
CF="$CF -include $HERE/shim/pre.h -I$HERE/shim -I$ROOT/inc -I$OUT/sst1 -I$OUT/src"
WARN="-Wall -Wextra -Wformat-overflow=2 -Wformat-truncation=1 -Wstringop-overflow=4 -Warray-bounds=2"
WARN="$WARN -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers -Wno-builtin-declaration-mismatch"
OBJS=""
for f in "$OUT"/sst1/*.c; do
  o=${f%.c}.o
  gcc $CF -w -c "$f" -o "$o" || { echo "FAILED $f"; exit 1; }
  OBJS="$OBJS $o"
done
: > "$OUT/warnings.txt"
for f in "$OUT"/src/*.c; do
  o=${f%.c}.o
  gcc $CF $WARN -c "$f" -o "$o" 2>>"$OUT/warnings.txt" || { echo "FAILED $f"; tail -30 "$OUT/warnings.txt"; exit 1; }
  OBJS="$OBJS $o"
done
gcc $CF -w -I"$ROOT/sst1" -c "$HERE/fake.c" -o "$OUT/fake.o"
gcc -m32 -g -fsanitize=address,undefined $OBJS "$OUT/fake.o" -lm -o "$OUT/mojo2n"
# replay: MOJO2's main() renamed, replay.c calls verdict() and result_page()
gcc $CF -w -Dmain=mojo2_main -c "$OUT/src/mojo2.c" -o "$OUT/src/mojo2_r.o"
ROBJS=$(echo $OBJS | sed "s|$OUT/src/mojo2.o|$OUT/src/mojo2_r.o|")
gcc $CF -w -c "$HERE/replay.c" -o "$OUT/replay.o"
gcc -m32 -g -fsanitize=address,undefined $ROBJS "$OUT/fake.o" "$OUT/replay.o" -lm -o "$OUT/replay"
echo "built $OUT/mojo2n and $OUT/replay"
echo "gcc warnings about buffer sizes in src/ (worst cases, not all can happen):"
grep "warning" "$OUT/warnings.txt" | sed "s|$OUT/||" | sort -u || true
