#!/usr/bin/env bash
# make-images.sh - build the ICONNET hard-disk images (run in WSL, after the
# ELKS build: make all in os/elks).
#
# Output, here. Each is an ELKS hard disk with every program:
#   fileserver-hd.img          64 MB, the fileserver's drive C:
#   ICON-ELKS-workstation.img  3.5 MB, the workstations' drive C:. It is also
#                              inside the fileserver, as /ws/default/hd.img
#   standalone-hd.img          32 MB, for a standalone ICON2
# They are ELKS's own disk plus:
#   /bin/beep, /bin/tune       the speaker programs (apps/sound)
#   /bin/play, /lib/hello.wav  WAV files on an ICON2 (apps/sound)
#   /bin/say, /bin/spell, /lib/speech.dat   speech (apps/speech)
#   /lib/diphones.dat, /lib/tts.dic         text-to-speech data
#   /bin/gfxdemo, /bin/sketch               graphics (apps/graphics)
#   /bin/napview, /lib/naplps/*.nap         NAPLPS viewer (apps/naplps)
#   /dev/cdrom, /mnt/cd        an ICON2's CD-ROM drive (/dev/hdb), mounted at start
#   /bin/qnxfs                 the ICON's QNX 2 diskettes (apps/qnxfs)
#   /bin/apb, /bin/who         all-points bulletins and who net (apps/net), and
#   /dev/iconnet               their line to the fileserver from a workstation
#   /share                     shared files: the fileserver's own folder, which
#                              every workstation mounts (mount -t net)
#   /var/spool                 the print queue of ELKS's lp and lpd (not on the
#                              workstations: theirs is the fileserver's)
# and on the fileserver:
#   /bin/netbootd              the boot and disk server (started by /etc/rc.sys)
#   /boot/ws_boot              the network ICON BIOS that workstations boot
#
# The sizes: every workstation shares /ws/default/hd.img and needs room only
# for what it changes. 32 workstations, each with its disk filled up (about
# 1.7 MB), still fit on a 64 MB fileserver, the larger of the ICON's own disks.
#
# Then, in PowerShell (os/iconbios):
#   .\make-disk.ps1 -Hd ..\netboot\fileserver-hd.img -Out ..\..\disks\release\LEXICON-ELKS-fileserver.img
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ELKS=$(cd "$HERE/../elks" && pwd)
APPS=$(cd "$HERE/../../apps" && pwd)
MFS=$ELKS/elks/tools/bin/mfs
CC=$APPS/tools/icon-cc.sh
OUT=$HERE/fileserver-hd.img
WS=$HERE/ICON-ELKS-workstation.img
SA=$HERE/standalone-hd.img
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# ---- the programs ----
SND=$APPS/sound SPK=$APPS/speech GFX=$APPS/graphics NAP=$APPS/naplps NET=$APPS/net
QFS=$APPS/qnxfs
bash "$CC" -o "$HERE/netbootd" "$HERE/netbootd.c" -I"$NET" -maout-heap=512 -maout-stack=3072
bash "$CC" -o "$NET/apb" "$NET/apb.c"
bash "$CC" -o "$NET/who" "$NET/who.c"
bash "$CC" -o "$QFS/qnxfs" "$QFS/qnxfs.c"
bash "$CC" -o "$SND/beep" "$SND/beep.c"
bash "$CC" -o "$SND/tune" "$SND/tune.c"
bash "$CC" -o "$SND/play" "$SND/play.c"
[ -f "$SPK/out/speech.dat" ] || bash "$SPK/make-vocab.sh"
[ -f "$SPK/out/tts.dic" ] || bash "$SPK/make-tts.sh"
bash "$CC" -o "$SPK/say" "$SPK/say.c"
bash "$CC" -o "$SPK/spell" "$SPK/spell.c"
bash "$CC" -o "$GFX/gfxdemo" "$GFX/gfxdemo.c"
bash "$CC" -o "$GFX/sketch" "$GFX/sketch.c" -Wno-strict-overflow
[ -f "$NAP/napfont.h" ] || python3 "$NAP/make-font.py"
bash "$CC" -o "$NAP/napview" "$NAP/napview.c" "$NAP/naplps.c" \
    -I"$GFX" -Wno-unused-parameter -maout-heap=1024 -maout-stack=3072

# ---- the disks ----

# hd_image CYLINDERS INODES FILE: an ELKS hard disk (16 heads, 63 sectors) with
# every program
hd_image() {
    local cyl=$1 inodes=$2 file=$3 kb=$(($1 * 504)) o f
    [ "$kb" -le 65535 ] || kb=65535        # the MINIX file system's limit
    { for o in APPS_HD=y IMG_HD=y IMG_BLOCKS=$kb IMG_SECT=63 IMG_HEAD=16 \
               IMG_CYL=$cyl IMG_MINIX=y IMG_DEV=y IMG_BOOT=y; do echo "CONFIG_$o"; done
      grep CONFIG_TIME_ "$ELKS/.config" || true; } > "$TMP/config"
    ( set +u; source "$ELKS/env.sh" >/dev/null; export DESTDIR=$ELKS/target
      cd "$ELKS/image" &&
      make -f Make.image CONFIG="$TMP/config" NAME=iconnet-tmp \
           MINIX_MKFSOPTS="-1 -n14 -i$inodes -s$kb" ) > "$TMP/log" 2>&1 ||
        { tail -20 "$TMP/log"; echo "could not build $file"; exit 1; }
    mv "$ELKS/image/iconnet-tmp.img" "$file"
    "$MFS" "$file" cp "$NET/apb" /bin/apb
    "$MFS" "$file" cp "$NET/who" /bin/who
    "$MFS" "$file" cp "$QFS/qnxfs" /bin/qnxfs
    "$MFS" "$file" mknod /dev/iconnet c 6 1
    "$MFS" "$file" cp "$SND/beep" /bin/beep
    "$MFS" "$file" cp "$SND/tune" /bin/tune
    "$MFS" "$file" cp "$SND/play" /bin/play       # instead of ELKS's, for /dev/dsp
    "$MFS" "$file" cp "$SND/hello.wav" /lib/hello.wav
    "$MFS" "$file" cp "$SPK/say" /bin/say
    "$MFS" "$file" cp "$SPK/spell" /bin/spell
    for f in speech.dat diphones.dat tts.dic; do
        "$MFS" "$file" cp "$SPK/out/$f" "/lib/$f"
    done
    "$MFS" "$file" cp "$GFX/gfxdemo" /bin/gfxdemo
    "$MFS" "$file" cp "$GFX/sketch" /bin/sketch
    "$MFS" "$file" cp "$NAP/napview" /bin/napview
    "$MFS" "$file" mkdir /lib/naplps
    for f in "$NAP"/samples/*.nap; do
        "$MFS" "$file" cp "$f" "/lib/naplps/$(basename "$f")"
    done
}

# rc_add FILE < LINES: run them at the end of /etc/rc.sys, before the login prompt
rc_add() {
    cat > "$TMP/add"
    "$MFS" "$1" extract /etc/rc.sys "$TMP/rc"
    sed -i -e "/^date\$/{
r $TMP/add
N
}" "$TMP/rc"
    "$MFS" "$1" rm /etc/rc.sys
    "$MFS" "$1" cp "$TMP/rc" /etc/rc.sys
}

hd_image 7 512 "$WS"
# The CD-ROM drive of an ICON2 with the I/O card is the BIOS's drive 81h,
# /dev/hdb. A workstation that has one mounts its disc on /mnt/cd at start.
"$MFS" "$WS" mknod /dev/cdrom b 3 8
"$MFS" "$WS" mkdir /mnt/cd
rc_add "$WS" <<'END'
mount -t iso9660 -o ro /dev/cdrom /mnt/cd 2>/dev/null && echo 'CD-ROM: its disc is on /mnt/cd'
END
# The fileserver's /share, the same files on every machine (ELKS fs/iconfs).
# Everyone may send messages (apb) through /dev/iconnet; the kernel lets only
# root make the other requests there.
"$MFS" "$WS" mkdir /share
rc_add "$WS" <<'END'
chmod 666 /dev/iconnet
mount -t net /share /share && echo '/share: shared files on the fileserver'
END

for D in "$OUT" "$SA"; do
    if [ "$D" = "$OUT" ]; then hd_image 130 4096 "$D"; else hd_image 63 2048 "$D"; fi
    "$MFS" "$D" mkdir /var/spool
    "$MFS" "$D" mkdir /var/who
    "$MFS" "$D" mkdir /share
    # lpd is setuid root: whoever starts it, it prints everybody's jobs
    # anyone may send an apb; the fileserver's own login shells are 0.<tty>
    rc_add "$D" <<'END'
chmod 4755 /bin/lpd
chmod 777 /var/who /share; rm -f /var/who/0.*
>>/var/apb; chmod 666 /var/apb
END
done

"$MFS" "$OUT" mkdir /boot /ws /ws/default
"$MFS" "$OUT" cp "$HERE/netbootd" /bin/netbootd
"$MFS" "$OUT" cp "$HERE/../iconbios/ws_boot.bin" /boot/ws_boot
"$MFS" "$OUT" cp "$WS" /ws/default/hd.img
rc_add "$OUT" <<'END'
# ICONNET: boot and disk server for the workstations
netbootd -v
END
# A LEXICON with 512 KB has netbootd in memory too, and vi would not fit beside it
# while something is printed. So its disk buffers are 24 KB, not ELKS's 64, and
# the kernel's own heap 40000 bytes, not 50 KB.
"$MFS" "$OUT" extract /bootopts "$TMP/opts"
sed -i -e 's/^#task=16 buf=64.*/buf=24 heap=40000/' "$TMP/opts"
grep -q '^buf=24 heap=40000$' "$TMP/opts"
"$MFS" "$OUT" rm /bootopts
"$MFS" "$OUT" cp "$TMP/opts" /bootopts
for D in "$WS" "$OUT" "$SA"; do
    echo "$D:"
    "$MFS" "$D" stat | tail -1
done
