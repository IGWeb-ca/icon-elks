#!/usr/bin/env bash
# preview.sh - draw NAPLPS files on the PC with the ICON's decoder (run in WSL).
#   bash preview.sh [-s 640x240] [FILE.nap...]     (default: samples/*.nap)
# Writes out/NAME.ppm (true colours, scaled up 2x). Uses the ICON ROM's font
# from ../../roms if it is there.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
SIZE=()
if [ "${1:-}" = -s ]; then SIZE=(-s "$2"); shift 2; fi
FILES=("$@")
[ ${#FILES[@]} -gt 0 ] || FILES=("$HERE"/samples/*.nap)
mkdir -p "$HERE/out"
gcc -O2 -Wall -Wno-unused-parameter -o "$HERE/out/naphost" "$HERE/naphost.c" "$HERE/naplps.c"
ROM=$HERE/../../roms/icon1_rom_rel2.11_combined.bin
FONT=()
[ -f "$ROM" ] && FONT=(-f "$ROM")
for f in "${FILES[@]}"; do
    b=$(basename "$f" .nap)
    "$HERE/out/naphost" "${SIZE[@]}" "${FONT[@]}" -o "$HERE/out/$b.ppm" "$f"
    echo "out/$b.ppm"
done
