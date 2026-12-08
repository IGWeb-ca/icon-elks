#!/usr/bin/env bash
# make-vocab.sh - build the ICON speech vocabulary (run in WSL).
#
# For each line of vocab.txt (NAME<TAB>text): speak the text with flite (CMU's
# free synthesiser, BSD-style licence), resample to 8 kHz with sox, encode it
# as TMS5220 LPC frames with the emulator's lpc_encode.py, and pack the frames
# into the chip's bitstream: out/speech/NAME. Then joins them into one library,
# out/speech.dat, which goes on the ICON as /lib/speech.dat.
# Needs: flite sox python3-numpy.
#
#   bash make-vocab.sh [VOICE]        VOICE: a flite voice (default rms)
#   bash make-vocab.sh rms "hello there"     just one phrase, to out/test.lpc
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ENC=$HERE/../../tools/src/icon-emu-main/scripts/lpc_encode.py
VOICE=${1:-rms}
GAIN=${GAIN:-0.4}
OUT=$HERE/out
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$OUT/speech" "$OUT/frames"

encode() {      # TEXT OUTFILE
    flite -voice "$VOICE" -t "$1" -o "$TMP/raw.wav"
    sox -q "$TMP/raw.wav" -r 8000 -c 1 -b 16 "$TMP/w.wav" highpass 100 norm -1
    python3 "$ENC" "$TMP/w.wav" --gain "$GAIN" > "$TMP/f.txt"
    python3 "$HERE/pack_lpc.py" "$TMP/f.txt" "$2"
    cp "$TMP/f.txt" "${3:-/dev/null}"
}

if [ $# -ge 2 ]; then
    encode "$2" "$OUT/test.lpc"
    echo "wrote $OUT/test.lpc ($(stat -c %s "$OUT/test.lpc") bytes)"
    exit
fi

rm -f "$OUT/speech/"*
n=0; bytes=0
while IFS=$'\t' read -r name text; do
    case $name in ''|\#*) continue ;; esac
    encode "$text" "$OUT/speech/$name" "$OUT/frames/$name.txt"
    n=$((n + 1)); bytes=$((bytes + $(stat -c %s "$OUT/speech/$name")))
done < <(sed 's/\r$//' "$HERE/vocab.txt")
echo "built $n phrases, $bytes bytes, in $OUT/speech (voice $VOICE)"
python3 "$HERE/pack_vocab.py" "$OUT/speech" "$OUT/speech.dat"
