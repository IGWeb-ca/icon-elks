#!/usr/bin/env bash
# make-images.sh - build the ICONNET fileserver's drive C: image (run in WSL).
#
# Starts from the ICON ELKS hard-disk image and adds:
#   /bin/netbootd        the boot and disk server (started by /etc/rc.sys)
#   /boot/ws_boot        the network ICON BIOS that workstations boot
#   /ws/default/fd.img   the disk every new workstation gets a copy of (A:)
#   /bin/beep, /bin/tune the speaker programs (apps/sound), on both disks
#   /bin/say, /bin/spell, /lib/speech.dat   speech (apps/speech), on both disks
#   /lib/diphones.dat, /lib/tts.dic         text-to-speech data, on both disks
#   /bin/gfxdemo, /bin/sketch               graphics (apps/graphics), on both disks
#   /var/spool           the print queue of ELKS's lp and lpd (fileserver only: what
#                        a workstation prints goes into this queue)
#   /bin/napview, /lib/naplps/*.nap         NAPLPS viewer (apps/naplps), on both disks
# Output, here: fileserver-hd.img (the fileserver's drive C:), standalone-hd.img
# (the same without the boot server, for a standalone ICON2) and
# ICON-ELKS-workstation.img (the 1.44 MB workstation disk, also inside the
# fileserver as /ws/default/fd.img). Then, in PowerShell (os/iconbios):
#   .\make-disk.ps1 -Hd ..\netboot\fileserver-hd.img -Out ..\..\disks\release\LEXICON-ELKS-fileserver.img
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ELKS=$HERE/../elks
MFS=$ELKS/elks/tools/bin/mfs
HD=${HD:-$ELKS/image/hd32-icon.img}
WSDISK=${WSDISK:-$ELKS/image/fd1440-minix.img}
OUT=$HERE/fileserver-hd.img

bash "$HERE/../../apps/tools/icon-cc.sh" -o "$HERE/netbootd" "$HERE/netbootd.c"
SND=$HERE/../../apps/sound
bash "$HERE/../../apps/tools/icon-cc.sh" -o "$SND/beep" "$SND/beep.c"
bash "$HERE/../../apps/tools/icon-cc.sh" -o "$SND/tune" "$SND/tune.c"
SPK=$HERE/../../apps/speech
[ -f "$SPK/out/speech.dat" ] || bash "$SPK/make-vocab.sh"
[ -f "$SPK/out/tts.dic" ] || bash "$SPK/make-tts.sh"
bash "$HERE/../../apps/tools/icon-cc.sh" -o "$SPK/say" "$SPK/say.c"
bash "$HERE/../../apps/tools/icon-cc.sh" -o "$SPK/spell" "$SPK/spell.c"
GFX=$HERE/../../apps/graphics
bash "$HERE/../../apps/tools/icon-cc.sh" -o "$GFX/gfxdemo" "$GFX/gfxdemo.c"
bash "$HERE/../../apps/tools/icon-cc.sh" -o "$GFX/sketch" "$GFX/sketch.c" -Wno-strict-overflow
NAP=$HERE/../../apps/naplps
[ -f "$NAP/napfont.h" ] || python3 "$NAP/make-font.py"
bash "$HERE/../../apps/tools/icon-cc.sh" -o "$NAP/napview" "$NAP/napview.c" "$NAP/naplps.c" \
    -I"$GFX" -Wno-unused-parameter -maout-heap=1024 -maout-stack=3072
cp "$HD" "$OUT"
"$MFS" "$OUT" cp "$SND/beep" /bin/beep
"$MFS" "$OUT" cp "$SND/tune" /bin/tune
"$MFS" "$OUT" cp "$SPK/say" /bin/say
"$MFS" "$OUT" cp "$SPK/spell" /bin/spell
"$MFS" "$OUT" cp "$SPK/out/speech.dat" /lib/speech.dat
"$MFS" "$OUT" cp "$SPK/out/diphones.dat" /lib/diphones.dat
"$MFS" "$OUT" cp "$SPK/out/tts.dic" /lib/tts.dic
"$MFS" "$OUT" cp "$GFX/gfxdemo" /bin/gfxdemo
"$MFS" "$OUT" cp "$GFX/sketch" /bin/sketch
WS=$HERE/ICON-ELKS-workstation.img
cp "$WSDISK" "$WS"
"$MFS" "$WS" cp "$SND/beep" /bin/beep
"$MFS" "$WS" cp "$SND/tune" /bin/tune
"$MFS" "$WS" cp "$SPK/say" /bin/say
"$MFS" "$WS" cp "$SPK/spell" /bin/spell
"$MFS" "$WS" cp "$SPK/out/speech.dat" /lib/speech.dat
"$MFS" "$WS" cp "$SPK/out/diphones.dat" /lib/diphones.dat
"$MFS" "$WS" cp "$SPK/out/tts.dic" /lib/tts.dic
"$MFS" "$WS" cp "$GFX/gfxdemo" /bin/gfxdemo
"$MFS" "$WS" cp "$GFX/sketch" /bin/sketch
for D in "$OUT" "$WS"; do                  # NAPLPS viewer and its sample pictures
    "$MFS" "$D" cp "$NAP/napview" /bin/napview
    "$MFS" "$D" mkdir /lib/naplps
    for F in "$NAP"/samples/*.nap; do
        "$MFS" "$D" cp "$F" "/lib/naplps/$(basename "$F")"
    done
done
"$MFS" "$OUT" mkdir /boot /ws /ws/default /var/spool      # /var/spool: lpd's queue
"$MFS" "$OUT" cp "$HERE/netbootd" /bin/netbootd
"$MFS" "$OUT" cp "$HERE/../iconbios/ws_boot.bin" /boot/ws_boot
"$MFS" "$OUT" cp "$WS" /ws/default/fd.img

# start netbootd at boot, before the login prompt
RC=$(mktemp)
"$MFS" "$OUT" extract /etc/rc.sys "$RC"
if ! grep -q netbootd "$RC"; then
    sed -i '/^date$/i\
# ICONNET: boot and disk server for the workstations\
if test -f /bin/netbootd; then\
	netbootd -v\
fi\
' "$RC"
fi
if ! grep -q bin/lpd "$RC"; then           # whoever runs it, it prints everybody's jobs
    sed -i '/^date$/i chmod 4755 /bin/lpd' "$RC"
fi
"$MFS" "$OUT" rm /etc/rc.sys
"$MFS" "$OUT" cp "$RC" /etc/rc.sys
rm -f "$RC"
"$MFS" "$OUT" ls -l /boot /ws/default

# the standalone ICON2's disk: the same, without the boot server and its files
SA=$HERE/standalone-hd.img
cp "$OUT" "$SA"
"$MFS" "$SA" rm /bin/netbootd /boot/ws_boot /ws/default/fd.img
"$MFS" "$SA" rmdir /ws/default /ws
echo "built $OUT, $SA and $WS"
