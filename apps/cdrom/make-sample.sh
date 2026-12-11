#!/usr/bin/env bash
# make-sample.sh - build a sample CD-ROM image for the ICON2 (run in WSL):
#   bash make-sample.sh [OUT.iso]      default: disks/work/cdrom/ELKS-sample-cd.iso
# On it: a readme, the NAPLPS sample pictures, and hello (an ELKS program,
# built by apps/tools/icon-cc.sh if it isn't there yet).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
APPS=$(cd "$HERE/.." && pwd)
OUT=${1:-$HERE/../../disks/work/cdrom/ELKS-sample-cd.iso}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

[ -f "$APPS/hello/hello" ] || bash "$APPS/tools/icon-cc.sh" -o "$APPS/hello/hello" "$APPS/hello/hello.c"
mkdir -p "$TMP/disc/pictures" "$TMP/disc/programs"
cat > "$TMP/disc/readme.txt" <<'END'
A sample CD-ROM for ELKS on the ICON2.

  ls /mnt/cd                          what is on it
  napview /mnt/cd/pictures/*.nap      the pictures (q to stop)
  /mnt/cd/programs/hello              a program, run from the disc

The disc is read only. Make your own with apps/cdrom/mkiso.py.
END
cp "$APPS"/naplps/samples/*.nap "$TMP/disc/pictures/"
cp "$APPS/hello/hello" "$TMP/disc/programs/hello"
chmod 755 "$TMP/disc/programs/hello"
chmod 644 "$TMP/disc/readme.txt" "$TMP"/disc/pictures/*
mkdir -p "$(dirname "$OUT")"
python3 "$HERE/mkiso.py" -V ELKS_SAMPLE "$OUT" "$TMP/disc"
