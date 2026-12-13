#!/bin/bash
# Build FlashBIOS 3.5 and put the release files next to the README.
#
# Usage (WSL):
#   bash build.sh [outdir]
#     outdir  where the release files go (default: Flashbios3.5 next to this script)
#
# Needs once: sudo apt install build-essential gcc-9 gcc-9-multilib perl python3
# Use GCC 9: a GCC 13 build boots but loses D-pad navigation in the menu.
# CC_BIN=gcc-13 bash build.sh overrides the compiler (test builds only).
#
# The source folder is not modified: it is copied to ~/fbbuild35 and built there
# (building on /mnt/... is slow and the source has CRLF line endings).

set -e

SRC=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$SRC/Flashbios3.5}
CC_BIN=${CC_BIN:-gcc-9}
WORK=$HOME/fbbuild35

if ! command -v "$CC_BIN" >/dev/null; then
	echo "$CC_BIN not found. Run: sudo apt install $CC_BIN ${CC_BIN}-multilib"
	exit 1
fi
if ! echo '#include <limits.h>' | "$CC_BIN" -m32 -E -x c - >/dev/null 2>&1; then
	echo "$CC_BIN -m32 cannot find 32-bit headers. Run: sudo apt install ${CC_BIN}-multilib"
	exit 1
fi
echo "== compiler: $("$CC_BIN" --version | head -1)"
case "$CC_BIN" in gcc-9*) ;; *) echo "== WARNING: not gcc-9, do not release this build" ;; esac

echo "== copying $SRC to $WORK"
rm -rf "$WORK"
mkdir -p "$WORK"
tar -C "$SRC" \
	--exclude=./Flashbios3.5 --exclude=./extracted --exclude=./tools --exclude='./ANALYSIS*.md' \
	--exclude=./.vscode --exclude=./.settings \
	--exclude=./.project --exclude=./.cproject --exclude='./2026-*.txt' \
	--exclude=./obj --exclude=./bin --exclude=./xbe --exclude=./build.sh --exclude='./build-*' \
	-cf - . | tar -C "$WORK" -xf -
cd "$WORK"

# CRLF -> LF for everything the build reads
find . -type f \( -name '*.c' -o -name '*.h' -o -name '*.S' -o -name '*.s' -o -name 'Makefile*' \
	-o -name '*.make' -o -name '*.pl' -o -name '*.py' -o -name '*.ld' -o -name '*.lds' -o -name '*.sh' \) \
	-exec sed -i 's/\r$//' {} +

# fix 1: missing quote in the XBE title breaks the link ("undefined reference to s44h44B44i44o44s440")
sed -i "s/'a',s','h'/'a','s','h'/" boot_xbe/xbe.S

# fix 2: GCC 10+ defaults to -fno-common ("multiple definition of BufferIN" etc.); harmless on GCC 9
echo "== building (log: $WORK/build.log)"
if ! make all CC="$CC_BIN -fcommon" >build.log 2>&1 || [ ! -f image/cromwell.bin ]; then
	grep -nE ' Error |error:|multiple definition|undefined reference' build.log | head -20
	echo "BUILD FAILED - see $WORK/build.log"
	exit 1
fi

# imagebld does not check the 512-byte top-of-ROM boot area, so check it here
python3 -I - image/cromwell.bin obj/c.gz <<'EOF'
import sys
rom = open(sys.argv[1], 'rb').read()
gz = open(sys.argv[2], 'rb').read()
start = rom.find(gz[:16])
end = start + len(gz)
print('== compressed image 0x%x-0x%x, %d bytes free before 0x3FE00' % (start, end, 0x3fe00 - end))
if start < 0 or end > 0x3fe00 or rom[start:end] != gz:
	sys.exit('ERROR: compressed image overlaps the top-of-ROM boot area - do not flash')
EOF

mkdir -p "$OUT"
cp image/cromwell.bin "$OUT/flashbios-256k.bin"
cat image/cromwell.bin image/cromwell.bin image/cromwell.bin image/cromwell.bin >"$OUT/flashbios-1mb.bin"
cp xbe/flashBIOS.xbe "$OUT/flashBIOS.xbe"
echo "== done: $OUT"
md5sum "$OUT"/flashbios-256k.bin "$OUT"/flashbios-1mb.bin "$OUT"/flashBIOS.xbe
echo "== update the build date in $OUT/README.md (Files section) if this is a release"
