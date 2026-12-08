#!/usr/bin/env bash
# icon-disk.sh - work on the ELKS root filesystem (drive C:) inside an ICON disk image.
#
#   icon-disk.sh DISK put  FILE... [-d DIR]   copy host files into DIR (default /root)
#   icon-disk.sh DISK get  PATH HOSTFILE      copy a file out of the image
#   icon-disk.sh DISK ls   [PATH]             list a directory
#   icon-disk.sh DISK rm   PATH...            delete files
#   icon-disk.sh DISK mkdir PATH...           make directories
#
# DISK is a LEXICON image made by os/iconbios/make-disk.ps1. Its block 0 holds the
# ICON BIOS layout record ('ICBI' at 40h; drive C: base at 50h, size at 54h, in
# 512-byte sectors). The C: region is pulled out, changed with ELKS's mfs tool,
# and written back in place. Stop the emulator first: it holds the image open.
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
TOP=$(cd "$HERE/../.." && pwd)
MFS=${MFS:-$TOP/os/elks/elks/tools/bin/mfs}

[ $# -ge 2 ] || { sed -n '2,10p' "$0"; exit 1; }
DISK=$1; CMD=$2; shift 2
[ -f "$DISK" ] || { echo "no such image: $DISK" >&2; exit 1; }

u32() { od -An -tu4 -j "$1" -N4 "$DISK" | tr -d ' '; }
[ "$(dd if="$DISK" bs=1 skip=64 count=4 status=none)" = ICBI ] ||
    { echo "$DISK has no ICON BIOS layout record" >&2; exit 1; }
BASE=$(u32 80); TOTAL=$(u32 84)
[ "$TOTAL" -gt 0 ] || { echo "$DISK has no drive C:" >&2; exit 1; }

TMP=$(mktemp /tmp/icon-c.XXXXXX)
trap 'rm -f "$TMP"' EXIT
dd if="$DISK" of="$TMP" bs=512 skip="$BASE" count="$TOTAL" status=none

writeback() { dd if="$TMP" of="$DISK" bs=512 seek="$BASE" conv=notrunc status=none; }

case $CMD in
put)
    DIR=/root; FILES=()
    while [ $# -gt 0 ]; do
        case $1 in -d) DIR=$2; shift 2;; *) FILES+=("$1"); shift;; esac
    done
    [ ${#FILES[@]} -gt 0 ] || { echo "put: no files" >&2; exit 1; }
    for f in "${FILES[@]}"; do
        dest="$DIR/$(basename "$f")"
        "$MFS" "$TMP" rm "$dest" >/dev/null 2>&1 || true
        "$MFS" "$TMP" cp "$f" "$dest"
        echo "copied $f -> C:$dest"
    done
    writeback ;;
get) "$MFS" "$TMP" extract "$1" "$2" ;;
ls)  "$MFS" "$TMP" ls -l "${1:-/root}" ;;
rm)  "$MFS" "$TMP" rm "$@"; writeback ;;
mkdir) "$MFS" "$TMP" mkdir "$@"; writeback ;;
*) echo "unknown command: $CMD" >&2; exit 1 ;;
esac
