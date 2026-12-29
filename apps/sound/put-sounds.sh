#!/usr/bin/env bash
# put-sounds.sh DISK DIR FILE... - copy files from out/disc into DIR of one of
# our hard-disk images (for test-play.ps1; the ELKS disk starts at sector 17)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
DISK=$1 DIR=$2; shift 2
TMP=$(mktemp); trap 'rm -f "$TMP"' EXIT
dd if="$DISK" of="$TMP" bs=512 skip=17 status=none
for f in "$@"; do
    "$HERE/../../os/elks/elks/tools/bin/mfs" "$TMP" cp "$HERE/out/disc/$f" "$DIR/$f"
done
dd if="$TMP" of="$DISK" bs=512 seek=17 conv=notrunc status=none
