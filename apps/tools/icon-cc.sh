#!/usr/bin/env bash
# icon-cc.sh - compile C for ELKS on the ICON, optionally copy the program onto a disk.
#
#   icon-cc.sh [-o OUT] [--disk DISK [-d DIR]] SOURCE.c... [extra gcc options]
#
# Uses ia16-elf-gcc with the ELKS C library (small model, 8086 code, which the
# ICON's 80186 runs). With --disk the program is copied into DIR (default /root)
# on drive C: of the ICON disk image; run it on the ICON as ./NAME or DIR/NAME.
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
export PATH="$HERE/../../os/elks/elks/tools/bin:$PATH"     # elf2elks
OUT=""; DISK=""; DIR=/root; ARGS=()
while [ $# -gt 0 ]; do
    case $1 in
    -o) OUT=$2; shift 2 ;;
    --disk) DISK=$2; shift 2 ;;
    -d) DIR=$2; shift 2 ;;
    *) ARGS+=("$1"); shift ;;
    esac
done
[ ${#ARGS[@]} -gt 0 ] || { sed -n '2,8p' "$0"; exit 1; }
if [ -z "$OUT" ]; then
    for a in "${ARGS[@]}"; do case $a in *.c) OUT=${a%.c}; break ;; esac; done
fi

ia16-elf-gcc -melks-libc -mcmodel=small -mtune=i8086 -Os -Wall \
    -o "$OUT" "${ARGS[@]}"
echo "built $OUT ($(stat -c %s "$OUT") bytes)"

if [ -n "$DISK" ]; then
    "$HERE/icon-disk.sh" "$DISK" put "$OUT" -d "$DIR"
fi
