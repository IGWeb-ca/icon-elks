# ICON BIOS: ELKS on the Unisys ICON

`iconbios.asm` is an 8 KB PC-style BIOS for the ICON. The ICON's Rel 2.11 ROM
loads it from the LEXICON hard disk. It serves two PC-style drives and boots one of
them as a PC would:

- **C: (80h)**: a hard-disk image kept on that same hard disk, 63 sectors x 16 heads (ELKS's 32 MB `hd32` image).
- **A: (00h)**: the LEXICON's diskette drive (drive 3 of its WD1002), or, if the
  hard disk was made with one, a 720 KB diskette image kept there. An ICON2 on its
  own has no A:, because icon-emu can't put a diskette in its Disk card.

With it, **ELKS (a small Linux-like OS) runs on the emulated ICON** from a 31 MB
root filesystem on C:, using an ICON build of ELKS (`CONFIG_HW_ICON`) that says
"Unisys ICON" at boot and whose `clock` reads the fileserver's MSM5832 clock.

![ELKS on the ICON, booted from C:](elks-icon-hd.png)

## Run it

Load `disks\work\elks-icon.img` as the fileserver's hard disk in the ICON
Emulator, switch the fileserver on, wait for the ROM self-test (about 25 s), and
log in as `root` (no password). To write your own programs, see `apps\README.md`.

## Diskettes

ELKS on the fileserver uses the LEXICON's diskette drive as `/dev/fd0`. Put a
diskette in with the emulator, then:

```
mkfs /dev/fd0 640          # only for a new one: makes an ELKS file system
mount /dev/fd0 /mnt        # then use it as /mnt
umount /mnt                # always before taking it out
```

The size (640 above) is the diskette's in KB. ELKS finds out the format each
time: 360, 640, 720 and 800 KB all work. PC (MS-DOS) diskettes of 360 and 720 KB
can be mounted too, to bring files from a PC or take them there. QNX diskettes,
from the ICON's own system software, aren't mounted: `qnxfs` copies files to
and from them (`qnxfs ls /dev/fd0`, see `apps/qnxfs/README.md`).

A workstation's `/dev/fd0` is the LEXICON's drive too: put the diskette in at the
LEXICON and use the same commands at the workstation. One machine at a time can
use the drive, from `mount` to `umount`. The others are told `fd0: in use by
another machine`. If a workstation is switched off with a diskette mounted, the
drive is free again when it has restarted, or after `netbootd -u` on the LEXICON.
Reading goes at about 9 KB a second and writing at about 5.

A write-protected diskette, which is what icon-emu makes of an IMD or A2R image,
is mounted read-only, and `mkfs`, `mkfat` and others that write to `/dev/fd0`
stop with `fd0: the diskette is write-protected`. Don't change the diskette while
it is mounted.

`mkfs /dev/fd0 720` makes an ELKS (Minix) diskette, which Windows can't read.
`mkfat /dev/fd0 720` makes a DOS one, which 7-Zip opens on Windows. Give the
diskette's own size (360, 640, 720 or 800), and don't have it mounted.

## Rebuild

1. ELKS (in WSL, Ubuntu 24.04, WSL 1):
   ```
   cd os/elks      # from the repository folder; os/elks-icon/get-elks.sh makes it
   source env.sh
   cp icon.config .config && make all     # -> image/<hostname>.img (32 MB hd32)
   ```
   The toolchain is the `gcc-ia16-elf` package from `ppa:tkchia/build-ia16`;
   ELKS's libc must also be installed for it once:
   `make -C libc DESTDIR=/usr install`. `philips-yes.config` builds the stock
   :YES 720 KB diskette instead.
2. Disk (PowerShell, in this folder):
   ```
   Copy-Item ..\elks\image\<your PC's name>.img ..\elks\image\hd32-icon.img
   .\make-disk.ps1 -Hd ..\elks\image\hd32-icon.img -Out ..\..\disks\work\elks-icon.img
   ```
   `-Floppy IMG` adds a 720 KB A:; `-Boot A|C` picks the boot drive (C: if given).

ICON changes in the ELKS tree: `elks/config.in` (the `CONFIG_HW_ICON` option),
`elks/arch/i86/kernel/system.c` (banner, and `icon_add_memory()`, called from
`elks/init/main.c`, which adds the RAM the BIOS reports above the screen), `elkscmd/sys_utils/clock.c` (MSM5832),
`elks/arch/i86/drivers/char/kbd-poll.c` (keyboard polling, 8-bit input, ICON key sequences),
`elks/arch/i86/drivers/char/console.c` (any ECMA-48 final byte ends an escape sequence),
`elks/arch/i86/drivers/char/bell-icon.c` and its `Makefile` line (speaker tones on 80186 timer 1; see `apps/sound`),
`elks/arch/i86/drivers/char/lp-icon.c` (`/dev/lp`: the printer port, or the fileserver's printer) and `elkscmd/minix2/lpd.c` (accents, printing in the background; see `apps/printer`).
After changing which driver files the ELKS `Makefile` builds, delete
`elks/arch/i86/drivers/char/chr_drv.a`: `ar` keeps old members, and a stale one wins at link time.
After switching a driver on in `icon.config`, delete `init.o` there too: `make` doesn't notice that the configuration changed.

## Disk layout

| Blocks (512 B) | Contents |
|---|---|
| 0 | ICON drive record (geometry, boot pointer; first sector number +1Eh = 1, which the ICON2 ROM needs and the ICON ROM ignores) and, at 40h, the ICON BIOS layout record `ICBI`: A: base/size/CHS at 44h, C: base/size/CHS at 50h, boot drive at 5Ch |
| 1-16 | ICON BIOS (loaded by the ROM to 7000:0000, or 5000:0000 with the 1 MB card, from where it moves itself to 7000:0000) |
| 17- | drive A: (if any), then drive C: |

The physical disk is 8 heads x 17 sectors with as many cylinders as needed.

## What the BIOS provides

| Service | Implementation |
|---|---|
| INT 10h | 80x25 text on the 640x240 bitmap, 8x9 cells from the ROM font (20h-7Eh; on an ICON2, whose ROM has no text font, our own `afont.inc` from `gen-afont.ps1`) plus our own accented letters and angle quotes (CP437 80h-AFh, `xfont.inc` from `gen-xfont.ps1`), software cursor, scroll, read/write char+attribute, inverse video |
| INT 13h | drives A: and C:, CHS translated to blocks of the hard disk: the LEXICON's WD1002 (FAA0, sectors from 0) or a standalone ICON2's Disk card AT disk (1F0, sectors from 1); read, write, parameters, type. On an ICON2 workstation with the I/O card, drive 81h is its SCSI CD-ROM drive (read only, see below) |
| INT 16h | ICON keyboard: shift, caps, ctrl, F1-F10, keypad cursor keys with CURSOR LOCK, 128-key buffer, and the ICON's own keys (below) |
| INT 08h | 80186 timer 0 at 100 Hz, BIOS tick count; ELKS chains it as on the :YES |
| INT 1Ah | ticks, and time/date from the MSM5832 (on a standalone ICON2: the Disk card's serial clock at F040/F042; on a workstation: the fileserver) |
| INT 11h/12h/15h/18h/19h | equipment, the RAM below the screen (448 KB at most), unsupported, no-boot message, boot |

Memory: the BIOS reads the memory option from NVRAM word 0 at start-up, as the
ICON ROM does, and puts the screen where the ROM put it: 7ABA0h on a 512 KB
board (option 2, the emulator's default fileserver), 5ABA0h with the CEMCORP
1 MB card (option 1). With that card the ROM loads the BIOS at 50000h, in memory
ELKS gives to programs, so the BIOS first moves itself up to 70000h. INT 12h reports the RAM below the screen (448 KB at most,
the BIOS sits at 70000h). With the 1 MB card the network RAM moves to the
80186 mid-range chip selects, and the BIOS finds it there.

## The ICON2 and the 1 MB card

The same disks boot on an ICON, on an ICON with the 1 MB card, and as ICON2
workstations. On an ICON2 (detected by its relocated 80186 registers at F600h)
the BIOS moves the registers back to FF00h, drives the ICON2 display (header
and palette, 1 bit per pixel), reads the ICON2 keyboard (key numbers mapped to
the ICON's) and uses the ICON2's network RAM at F7800h for the netboot.

## The ICON2's CD-ROM drive

An ICON2 with the I/O card has a SCSI bus (a WD33C93 controller at F000/F002),
and icon-emu can put a CD-ROM drive on it. The network BIOS looks for one when
it starts, only on an ICON2 whose card probe says I/O card (F046 reads 0 and
the PC printer port 378h doesn't echo): it resets the controller, asks IDs 0-6
with INQUIRY for a CD-ROM drive (type 5), and READ CAPACITY gives the disc's
size. The drive then becomes hard disk 81h (ELKS's `/dev/hdb`) with 512-byte
sectors, four to each 2 KB CD block, in a geometry of 64 heads x 32 sectors.
Writing to it fails with "write protected".

The BIOS runs each command by programmed I/O, one SCSI phase at a time, as
icon-emu models the chip (select 06h, transfer info 20h/A0h, negate ACK 03h),
and polls; no interrupts or DMA. A failed command with "check condition" is
retried twice after REQUEST SENSE (a real drive reports a new disc that way).
The last block read stays in a 2 KB buffer (at 9000h in the BIOS's segment,
below its stack), so ELKS's 1 KB reads cost one SCSI command per 2 KB:
about 48 KB/s in the emulator.

## Machines on their own

The fileserver disk also boots a machine with no network (icon-emu's "Solo
ICON" and "Standalone ICON2" networks):

- **Solo ICON**: icon-emu runs the LEXICON's board on its own, so the disk
  boots exactly as on a fileserver. icon-emu's solo set-up (`prepare_solo`)
  patches the QNX kernel and `sys.init` for this; ELKS needs none of it, so
  its "can't set this disk up" message can be ignored.
- **Standalone ICON2**: an ICON2 with the Disk card, node 1, booting its own
  AT hard disk. icon-emu's ICON2 ROM boots that disk as the ICON ROM boots the
  WD1002 (drive record in sector 0, loader at +2 for +4 blocks, to 7000:0000),
  but it numbers sectors from the drive record's +1Eh, so the disk has 1 there.
  The BIOS then reads and writes the AT disk at 1F0 (word data) and takes the
  time from the Disk card's serial clock. `netbootd` sees an ICON2 (INT 10h
  AX=4003h, DX = 1) and stops at once.

`test\test-standalone.ps1 -Disk IMG [-Icon2] [-Type ...] [-Png x.png]` boots
either one headless.

INT 10h AH=40h has these calls for ELKS, netbootd and the `apps/` programs:

| Call | Returns |
|---|---|
| AX=4003h | AX = network RAM segment, BX = KB below the screen, CX = 'IC', DX = 1 on an ICON2 |
| AX=4004h, BX = 0 or 1 | free RAM the OS may add, segments AX (start) to DX (end), CX = 'IC'; AX = 0 if there is none. On an ICON: between the screen and the BIOS, and above 80000h with the 1 MB card. On an ICON2: 80000h-F7000h |
| AX=4005h | ICON2 trackball: AX = total X movement, DX = total Y movement (down is +), CX = 'IC', ES:BX = the BIOS text font (9 bytes a character, 20h-7Eh). The ICON2 sends the trackball in its keyboard stream, so the BIOS adds it up |
| AX=4006h | network BIOS: print on the fileserver's printer. BL = 0: add CX bytes (1-256) at ES:DI to the job, at offset DX:SI in it; BL = 1: the job is complete, DX:SI bytes; BL = 2: ask whether there is network printing. Returns CX = 'IC' (else this BIOS has none), AX = 0 ok, 0FFh no answer, else the status in `os/netboot/PROTOCOL.md`. For the kernel only: it uses the disk requests' buffers |
| AX=4007h | network BIOS: a request to netbootd. ES:DI = the packet (its 12-byte header and data, see `os/netboot/PROTOCOL.md`; the BIOS fills in `IN`, the status and the sequence number), CX = its length (12-268). The reply replaces it (268 bytes). Returns CX = 'IC' (else this BIOS has none), AX as AX=4006h. For the kernel only (`/dev/iconnet`) |

The ICON build of ELKS adds those ranges to its memory (`icon_add_memory()`),
and `netbootd` finds the network RAM with AX=4003h. The graphics, sound and
speech programs in `apps/` use AX=4003h to tell an ICON2 from an ICON and then
drive either one's hardware.

## The ICON's own keys

| Key | INT 16h gives (AL / AH) | ELKS program reads |
|---|---|---|
| é, shifted É | 82h / 90h (CP437) | the same byte |
| ç, shifted Ç | 87h / 80h | the same byte |
| angle quotes: » , shifted « | AFh / AEh | the same byte |
| dead key ^ (shifted: ¨) | nothing; accents the next letter: â ê î ô û, ä ë ï ö ü ÿ Ä Ö Ü | the accented letter (CP437) |
| dead key `  ` (shifted: ´) | nothing; accents the next letter: à è ì ò ù, á é í ó ú É | the accented letter |
| dead key, then space | the accent itself: ^ " `  ` ' | that character |
| dead key, then a letter with no accented form | the plain letter | the plain letter |
| PAUSE (Alt: resume) | 13h Ctrl-S (11h Ctrl-Q) | that control code |
| HELP (either key) | 0 / E0h | ESC [ 2 8 ~ |
| ACTION left, right | 0 / E1h, 0 / E2h | ESC [ 3 1 ~, ESC [ 3 2 ~ |
| keys beside the trackball (46h, 51h) | 0 / E3h, 0 / E4h | ESC [ 3 3 ~, ESC [ 3 4 ~ |
| Alt+F1..F4 | 0 / 68h-6Bh | switches the ELKS console |

CAPS LOCK also capitalises é and ç; Ctrl only changes 40h-7Fh. The codes
are the ones the ICON keyboard produced under QNX (docs/input_video.md §2.4).
`test\keyboard-test.ps1 -Png keys.png` types every one of them and dumps the
special keys with `hd`.

## Tests

- `test\run-headless.ps1 -Disk IMG -Wait 100 -Type 'root','uname -a' -Png x.png`
  boots an image in a headless emulator, types commands and prints the screen.
  `test\ppm2png.ps1` converts its screenshot.
- `test\bootsect.asm` is a tiny boot sector that exercises INT 10h/13h/16h.

## Known limits

- The emulator's clock chip folds the year into 1990-1999, so dates show 1994.
- The keyboard is polled. The ICON build of ELKS reads every waiting key
  through INT 16h every 20 ms (stock ELKS: one key per 80 ms), so typing
  reaches about 32 characters a second (`test\typing-bench.ps1`; it was 13).
- No network or serial drivers; the :YES Ethernet probes fail harmlessly.
- ELKS's boot banner counts only the RAM below the screen; the ranges above
  are added after it.
