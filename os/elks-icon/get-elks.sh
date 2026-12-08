#!/usr/bin/env bash
# get-elks.sh - fetch ELKS at the commit this port is based on and apply the
# ICON changes (run in WSL, from anywhere). Result: os/elks, ready to build:
#   cd os/elks && source env.sh && cp icon.config .config && make all
#   make -C image fd1440-minix          # the workstation diskette image
# Optional: ELKS_REPO=URL-or-path (default https://github.com/ghaerr/elks.git)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
DEST=$HERE/../elks
REPO=${ELKS_REPO:-https://github.com/ghaerr/elks.git}
COMMIT=$(cat "$HERE/ELKS_COMMIT")

if [ -e "$DEST" ]; then
    echo "$DEST already exists; remove it first to fetch afresh" >&2
    exit 1
fi
git clone "$REPO" "$DEST"
git -C "$DEST" checkout -q "$COMMIT"
git -C "$DEST" apply "$HERE/icon.patch"
echo "ELKS $COMMIT with the ICON changes is in $DEST"
