#!/bin/bash
# Build FlashBIOS (Kekule-OXC/Flashbios) on a modern Linux / WSL.
#
# Usage (inside WSL):
#   bash tools/build-flashbios.sh [repo] [outdir]
# For FlashBIOS 3.5 use ../build.sh instead; this builds upstream Kekule-OXC/Flashbios from git.
#     repo    source repo   (default /mnt/d/git-repos/Flashbios)
#     outdir  where to copy the results (default: build-<date>-<compiler> next to tools/)
#
# Needs: sudo apt install build-essential gcc-multilib perl python3
# Older compiler: sudo apt install gcc-9 gcc-9-multilib, then run with CC_BIN=gcc-9
# (Kekule's 2020 objects were built with GCC 9.3.0, Ubuntu 20.04).
# The source repo is not modified; the build happens in ~/fbbuild.

set -e

CC_BIN=${CC_BIN:-gcc}
REPO=${1:-/mnt/d/git-repos/Flashbios}
OUT=${2:-$(cd "$(dirname "$0")/.." && pwd)/build-$(date +%F)-$CC_BIN}
WORK=$HOME/fbbuild

# 32-bit headers present? (gcc-multilib)
if ! command -v "$CC_BIN" >/dev/null; then
	echo "$CC_BIN not found. Run: sudo apt install $CC_BIN ${CC_BIN}-multilib"
	exit 1
fi
if ! echo '#include <limits.h>' | "$CC_BIN" -m32 -E -x c - >/dev/null 2>&1; then
	echo "$CC_BIN -m32 cannot find 32-bit headers. Run: sudo apt install gcc-multilib ${CC_BIN}-multilib"
	exit 1
fi
echo "== compiler: $("$CC_BIN" --version | head -1)"

echo "== copying $REPO (HEAD $(git -C "$REPO" rev-parse --short HEAD)) to $WORK"
rm -rf "$WORK"
mkdir -p "$WORK"
git -C "$REPO" archive HEAD | tar -x -C "$WORK"
cd "$WORK"

# fix 1: missing quote in the XBE title breaks the link ("undefined reference to s44h44B44i44o44s440")
sed -i "s/'a',s','h'/'a','s','h'/" boot_xbe/xbe.S

# fix 2: GCC 10+ defaults to -fno-common -> "multiple definition of BufferIN" etc.
echo "== building (log: $WORK/build.log)"
if ! make all CC="$CC_BIN -fcommon" >build.log 2>&1 || [ ! -f image/cromwell.bin ]; then
	grep -nE ' Error |error:|multiple definition|undefined reference' build.log | head -20
	echo "BUILD FAILED - see $WORK/build.log"
	exit 1
fi

# imagebld does not check the 512-byte top area, so check it here
python3 - image/cromwell.bin obj/c.gz <<'EOF'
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
echo "== done:"
md5sum "$OUT"/flashbios-256k.bin "$OUT"/flashbios-1mb.bin "$OUT"/flashBIOS.xbe
