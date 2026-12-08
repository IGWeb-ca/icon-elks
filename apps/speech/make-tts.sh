#!/usr/bin/env bash
# make-tts.sh - build the text-to-speech data (run in WSL; needs flite, sox,
# python3 with numpy, gcc):
#   out/diphones.dat   every sound-to-sound join as TMS5220 frames (make-diphones.py)
#   out/tts.dic        the exception dictionary (make-dict.py)
# GAIN (default 0.5) sets the loudness; TOP (default 6000) how many frequent
# words make-dict.py checks.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
cd "$HERE"
mkdir -p out
[ -f out/diphones.dat ] || python3 make-diphones.py out/diphones.dat --gain "${GAIN:-0.5}"
RULES=$(mktemp)
gcc -O2 -DTTS_HOST -DTTS_DIPHONES='"out/diphones.dat"' -DTTS_DICT='"/nonexistent"' -o "$RULES" tts-host.c
python3 make-dict.py "$RULES" out/tts.dic --top "${TOP:-6000}"
rm -f "$RULES"
