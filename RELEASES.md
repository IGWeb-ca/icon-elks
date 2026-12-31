# Releases

## v0.2.3: messages, shared files, CD-ROMs and recorded sound

New disks for every network. They are new disks, so files saved on the v0.2.2
disks do not carry over: copy anything you want to keep before you switch.

**Files**

| File | Size | SHA-256 |
|---|---|---|
| `LEXICON-ELKS-fileserver.img` | 64 MB | `D056DCF59A879C3170DF77DC15C004EF4ED5D6549C2706B2C21C803694DDDE0F` |
| `ICON-ELKS-workstation.img` | 3.5 MB | `EDDF7C839628F84915CF24D62B67082DA9E05628968F41FE57DE7942AEEFE6B3` |
| `ICON2-ELKS-standalone.img` | 32 MB | `A0D4573E47F1C361AF5C4C046D21C139EA2C74836542E81C21AE804760976A19` |

**Which disk to use**

| icon-emu network | Hard disk |
|---|---|
| Standalone ICON2 | `ICON2-ELKS-standalone.img` |
| Solo ICON | `LEXICON-ELKS-fileserver.img` |
| ICON network, ICON2 network | `LEXICON-ELKS-fileserver.img`, on the fileserver |

Log in as `root`; there is no password. `ICON-ELKS-workstation.img` is the
workstations' hard disk, already inside the fileserver disk as
`/ws/default/hd.img`. You only need it to look inside that disk or change it.

**What's new**

- **Messages**: `apb TEXT` sends a bulletin to everyone who is logged in, on
  any machine of the network; it appears at their next Enter, as on the ICON's
  own QNX. If several come before that, all of them appear (up to the last
  eight). `apb -n NODE` and `apb -u USER` write to one workstation or one person,
  who is shown up to the last three. `who net` lists who is logged in where.
  See `apps/net/README.md`.
- **Shared files**: `/share` is the same folder on the fileserver and on every
  workstation. `mount -t net FOLDER DIR` mounts any other folder of the
  fileserver.
- **CD-ROMs on the ICON2**: a workstation with the I/O card reads ISO 9660
  discs, on `/mnt/cd`. icon-emu's desktop app can't put a disc in the drive yet
  (2.4.0); its command-line emulator can. See `apps/cdrom/README.md`.
- **16-colour graphics on the ICON2**: 640 x 240 and 320 x 240 in 16 of 4096
  colours, in `gfxdemo`, `sketch` and `napview`, on a workstation and on a
  standalone ICON2.
- **Recorded sound on the ICON2**: `play FILE.wav` plays WAV files of any
  length from a CD-ROM, a hard disk or `/share`; try `play /lib/hello.wav`.
  From `/share`, use 8000 Hz 8-bit mono files: it is too slow for more. The ICON
  has no sampled sound, and `play` says so there. See `apps/sound/README.md`.
- **QNX diskettes**: `qnxfs` lists, reads, writes and checks the diskettes of the
  ICON's own system software, at the fileserver or a workstation. See
  `apps/qnxfs/README.md`.
- **Write-protected diskettes**: ELKS and `qnxfs` now say that a diskette is
  write-protected before anything is written to it. `mount` then mounts it
  read-only. Before this, a file seemed to be saved, was lost, and the console
  filled with write errors.
- **Fixed**: Ctrl-C at the fileserver now stops the program that is running.
- **Known limit**: on a LEXICON with 512 KB, `vi` says "not enough memory" while
  something is being printed. Start it when the printer is done, or use the 1 MB
  memory card.

**With icon-emu 2.4.0**

- Networks can be shared between copies of icon-emu with its new ARCNET over
  IP, and the desktop app can both share one and join one. We tried two copies
  at separate network addresses on one Linux computer, with an ICON and an
  ICON2 on each side: all four booted from the fileserver, and `/share`,
  `who net` and `apb` worked both ways. That ran the desktop app's code without
  its window, with a test disk of ours, not this release's. It has also been
  tried on two separate computers, and works.
- Restart the workstations after a long break in that connection, or after the
  fileserver's icon-emu has been restarted. After a 45-second break one
  workstation couldn't use `/tmp`, and after a fileserver restart `/share`
  looked empty, until the workstation was restarted. No files were lost.
- It opens IMD diskette images, read-only; `qnxfs` listed, read and checked a QNX
  one. A2R images should open too, but we haven't tried one. To ELKS both are
  write-protected diskettes.
- A standalone ICON2 still has no way to take a diskette.

Source and licences are as for v0.2.0, at this release's tag.

## v0.2.2: printing, diskettes and 32 workstations

New disks for every network. They are new disks, so files saved on the v0.2.1
disks do not carry over: copy anything you want to keep before you switch.

**Files**

| File | Size | SHA-256 |
|---|---|---|
| `LEXICON-ELKS-fileserver.img` | 64 MB (was 32 MB) | `FFCF9431DAB998A2CB93B850B6CC2A3AB26A4002F62B0F350DD193C105407756` |
| `ICON-ELKS-workstation.img` | 3.5 MB (was 1.44 MB) | `80D5A3B750A083E6271CB55BF1C8E021080FA0BAA5E51534A8A9A7EFA19B09EA` |
| `ICON2-ELKS-standalone.img` | 32 MB | `2B55A5E53B834D6E05FE6B3516EFEAC5D189C223063CBDF57EFAFD82304B75B0` |

**Which disk to use**

| icon-emu network | Hard disk |
|---|---|
| Standalone ICON2 | `ICON2-ELKS-standalone.img` |
| Solo ICON | `LEXICON-ELKS-fileserver.img` |
| ICON network, ICON2 network | `LEXICON-ELKS-fileserver.img`, on the fileserver |

Log in as `root`; there is no password. `ICON-ELKS-workstation.img` is the
workstations' hard disk, already inside the fileserver disk as
`/ws/default/hd.img`. You only need it to look inside that disk or change it.

**What's new**

- **Printing**: the LEXICON's printer port is `/dev/lp`, and `lp file` prints,
  on the fileserver and on the workstations, which send their jobs to the
  fileserver's queue. Accented letters print. In icon-emu each printout becomes
  a PDF. See `apps/printer/README.md`.
- **Diskettes**: the LEXICON's diskette drive is `/dev/fd0`. Put the diskette
  in at the LEXICON, then `mount /dev/fd0 /mnt` on the LEXICON or on any
  workstation, and `umount /mnt` before you take it out. One machine at a time
  can use it; the others are told `fd0: in use by another machine`.
  360, 640, 720 and 800 KB diskettes work, ELKS ones and PC (DOS) ones.
  `mkfs /dev/fd0 720` makes an ELKS diskette, `mkfat /dev/fd0 720` a DOS one
  that Windows tools such as 7-Zip can open. A standalone ICON2 has no diskette
  drive in icon-emu.
- **Up to 32 workstations**: every workstation starts from one shared 3.5 MB
  disk and keeps only its own changes on the fileserver, with about 1.6 MB free
  each. 32 workstations with full disks still fit on the 64 MB fileserver.
- **More memory for programs**: `vi` and other large programs now run on a
  512 KB LEXICON.
- **Fixes**: switching the fileserver off without warning no longer leaves a
  workstation unable to start; a workstation starting for the first time no
  longer holds up the others; the ICON2's software voice no longer pauses
  between spelled-out letters; on the 1 MB card the BIOS keeps out of the
  memory programs use.

Source and licences are as for v0.2.0, at this release's tag.

## v0.2.1: the ICON2 on its own

A new disk for an **ICON2 with no network** (icon-emu's "Standalone ICON2").
The other two disks are the ones from v0.2.0, unchanged.

**Files**

| File | Size | SHA-256 |
|---|---|---|
| `ICON2-ELKS-standalone.img` (new) | 32 MB | `A8747FE45C2519AAFECBB7F5E6B467B6E2ECCBF3AD49D84676BF7BD07B3B8FAB` |
| `LEXICON-ELKS-fileserver.img` | 32 MB | `A16C4E16C0015008F290739FDB58349812D218D28F2242FCD09386F506B7E20F` |
| `ICON-ELKS-workstation.img` | 1.44 MB | `61F5DBF02E038B7B1D0D997CDA5273F058F2824F9C170DF997C866401FAB98C2` |

**Which disk to use**

| icon-emu network | Hard disk |
|---|---|
| Standalone ICON2 | `ICON2-ELKS-standalone.img` |
| Solo ICON | `LEXICON-ELKS-fileserver.img` |
| ICON network, ICON2 network | `LEXICON-ELKS-fileserver.img`, on the fileserver |

Log in as `root`; there is no password. icon-emu may say it can't set the
fileserver disk up for solo use: that set-up is only for QNX, and the disk boots
as it is. The fileserver disk does not boot a standalone ICON2, which stops at
"Starting from the hard disk...".

**What's new**

- **Standalone ICON2**: the BIOS reads and writes the ICON2's own hard disk and
  reads its clock. The disk has every program the fileserver has, without the
  boot server.

Source and licences are as for v0.2.0, at this release's tag.

## v0.2.0: the ICON2, and NAPLPS pictures

The same two disks now run on an **ICON2 network** too (a fileserver with the
1 MB card and ICON2 workstations), and on ICONs with the 1 MB card.

**Files**

| File | Size | SHA-256 |
|---|---|---|
| `LEXICON-ELKS-fileserver.img` | 32 MB | `A16C4E16C0015008F290739FDB58349812D218D28F2242FCD09386F506B7E20F` |
| `ICON-ELKS-workstation.img` | 1.44 MB | `61F5DBF02E038B7B1D0D997CDA5273F058F2824F9C170DF997C866401FAB98C2` |

Use them as for v0.1.0 (below): load the fileserver disk in icon-emu, switch on
the fileserver, then the workstations, and log in as `root`. For an ICON2
network, create the network with ICON2 workstations; nothing else changes.

**What's new**

- **ICON2 workstations** boot from the same fileserver: the BIOS finds the
  ICON2's screen, keyboard, network RAM and memory, and has its own text font
  (the ICON2's ROM has none).
- **The 1 MB card**: the BIOS and ELKS use the extra memory, on the
  fileserver and on workstations.
- **Graphics, sound and speech on the ICON2**: `gfxdemo`, `sketch` (with the
  ICON2's trackball), `napview`, `tune` and the bell work as on the ICON. The
  ICON2 has no speech chip, so `say` and `spell` use a software copy of the
  TMS5220 played through its sound DAC: it sounds like the chip, with slightly
  longer pauses between spelled-out letters.
- **NAPLPS (Telidon) pictures**: `napview` shows `.nap` pictures; run it with no
  file for the samples in `/lib/naplps`.
- **Fixes**: workstations take the date and time from the fileserver (an ICON2
  started at 31 December 1999); `say hello` says "hello" rather than the
  spelling game's greeting.

icon-emu keeps the fileserver's clock in 1994, for the ICON's own QNX 2, so
dates show 1994; the month, day and time are right.

Source and licences are as for v0.1.0, at this release's tag. The software
voice uses the TMS5220's tables as MAME's `tms5110r.hxx` lists them
(BSD-3-Clause), credited in `apps/speech/icon-speech.h`.

## v0.1.0: ELKS on the ICON

The first ready-to-run disks for icon-emu's ICONNET network: a LEXICON fileserver
and the ICON workstations it boots.

**Files**

| File | Size | SHA-256 |
|---|---|---|
| `LEXICON-ELKS-fileserver.img` | 32 MB | `4C182B1CB70ABB2F861334E95D406C372D9239C577ABDE72926CA8C49986D525` |
| `ICON-ELKS-workstation.img` | 1.44 MB | `3E7CAD651FEAD28D80264A291BADAC80B910BBB8BC09FC4DC2E6E0237A62C437` |

**Use**

1. In icon-emu, with every machine off, load `LEXICON-ELKS-fileserver.img` as the
   fileserver's hard disk. Its workstations need no disk of their own.
2. Switch on the fileserver. When it shows `login:`, switch on the workstations.
   They boot over the network.
3. On each machine, log in as `root`. There is no password.

**Commands to try:**

| Command | What it does |
|---|---|
| `tune` and `beep` | the speaker |
| `say Hello from Ontario` | text to speech (workstations only) |
| `spell` | a spelling game (workstations only) |
| `gfxdemo` | the graphics modes and colours |
| `sketch` | draw with the trackball |

`ICON-ELKS-workstation.img` is the same workstation disk that sits inside the
fileserver disk as `/ws/default/fd.img`. You only need it to look inside that
disk or change it.

**What's included**

- the ICON BIOS, with ICONNET network boot;
- ELKS 0.9.3-dev, with ICON support: clock, keyboard, speaker;
- the TMS5220 speech chip, with Canadian text to speech;
- graphics: 640×240 in 2 colours and 320×240 in 4, a 16-colour palette, page flipping and the trackball.

**Source and licences**

These images contain ELKS, which is GPL-2.0. Its source is ELKS commit
`os/elks-icon/ELKS_COMMIT` (github.com/ghaerr/elks) with `os/elks-icon/icon.patch`
from this repository, at this release's tag. `os/elks-icon/get-elks.sh` puts the two
together. Everything else is this repository's own code (MIT), except where
README.md says otherwise. To rebuild the images, run `os/netboot/make-release.ps1`.
