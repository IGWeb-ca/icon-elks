# icon-elks: ELKS on the Unisys ICON

ELKS (a small Linux-like OS for 8086-class machines) running on the Unisys
ICON, the Ontario Ministry of Education school computer, as emulated by
[icon-emu](https://github.com/danifunker/icon-emu). It includes an ICON BIOS,
ICONNET network booting, and programs that use the ICON's own hardware: the
speaker, the TMS5220 speech chip, and its graphics and trackball.

## Layout

| Folder | What |
|---|---|
| `os/iconbios/` | the ICON BIOS (NASM): PC-style services ELKS needs, on ICON hardware. Also the network BIOS (`-DNET`) |
| `os/elks-icon/` | our changes to ELKS, as `icon.patch` on the ELKS commit in `ELKS_COMMIT`, and `get-elks.sh` to fetch and patch |
| `os/netboot/` | ICONNET: the boot and disk server and the build of the fileserver disk |
| `os/hello/` | the first bare-metal test program |
| `apps/` | ELKS programs: `sound/` (speaker, and `play` for WAV files on the ICON2), `speech/` (speech chip, text-to-speech), `graphics/` (graphics library, demos), `naplps/` (NAPLPS/Telidon decoder and the `napview` viewer), `printer/` (printing with `lp`), `cdrom/` (CD-ROMs on the ICON2: making discs, test), `qnxfs/` (files on the ICON's QNX diskettes), `tools/` (compiler wrapper, disk tool) |

Each folder has a README with the details.

## Not in this repository

- **ELKS itself.** `os/elks-icon/get-elks.sh` clones it into `os/elks` and applies the ICON patch.
- **icon-emu.** That includes the emulator, its command-line tools (`icon-cli`, `icon-ci`) and its source. Download them from its GitHub page into `tools/`.
- **The ICON's ROMs.** icon-emu ships with them.
- **Disk images.** These are built by the scripts below. Ready-made ones are on the GitHub Releases page:
  - `LEXICON-ELKS-fileserver.img` (64 MB; 32 MB up to v0.2.1) is the fileserver's hard disk. It holds the ICON BIOS, ELKS, the boot server and every program.
  - `ICON-ELKS-workstation.img` (3.5 MB; a 1.44 MB diskette up to v0.2.1) is the ELKS hard disk that the workstations share. It is already inside the fileserver disk, so it is only needed to update or inspect that disk.
  - `ICON2-ELKS-standalone.img` (32 MB) is the hard disk for an ICON2 on its own, with no network. It has ELKS and every program, without the boot server.
- **NASM.** Put it in `tools/nasm-2.16.03/`.

## Building

You need Windows with WSL running Ubuntu 24.04. WSL 1 is enough. In WSL, install:

- the `gcc-ia16-elf` toolchain from `ppa:tkchia/build-ia16`;
- `flite`, `sox` and `python3-numpy`, for the speech data.

Folders used by the build:

- **icon-emu:** unpack its source into `tools/src/icon-emu-main`. The speech build uses its `scripts/lpc_encode.py`.
- **Command-line tools:** put `icon-cli` and `icon-ci` into `tools/icon-cli`.

Steps:

1. **ELKS.** In WSL, run:
   ```
   bash os/elks-icon/get-elks.sh
   cd os/elks && source env.sh && cp icon.config .config && make all
   make -C libc DESTDIR=/usr install          # once, for building programs
   ```
2. **BIOS.** In PowerShell, in `os/iconbios`, build the network BIOS `ws_boot.bin`:
   ```
   ..\..\tools\nasm-2.16.03\nasm.exe -f bin -DNET -i "$PWD\" -o ws_boot.bin iconbios.asm
   ```
3. **Disk images.** In PowerShell, in `os/netboot`, run `.\make-release.ps1`. It:
   - builds the network BIOS (step 2 is included);
   - runs `make-images.sh` in WSL, which compiles netbootd and every program, builds the speech data if it is missing, and makes the three hard disks;
   - runs `make-disk.ps1`, which builds `iconbios.bin` and makes the two bootable hard disks.

   The images go to `disks\release`: `LEXICON-ELKS-fileserver.img`, `ICON-ELKS-workstation.img` and `ICON2-ELKS-standalone.img`.

To try it, load `LEXICON-ELKS-fileserver.img` in icon-emu as the fileserver's hard disk, with one or more workstations on the network. Log in as `root`.

ELKS also runs on one machine with no network:

- **Solo ICON:** make a "Solo ICON" network in icon-emu and open `LEXICON-ELKS-fileserver.img` as its hard disk. icon-emu's solo set-up only patches QNX, so it says it can't set this disk up; that is expected, and the disk boots as it is.
- **Standalone ICON2:** make a "Standalone ICON2" network and open `ICON2-ELKS-standalone.img` as its hard disk. (The v0.2.0 fileserver disk stops there at "Starting from the hard disk...".)

Headless: `os\iconbios\test\test-standalone.ps1 -Disk IMG [-Icon2]`.

## Licences

| Part | Licence |
|---|---|
| **Our own code and data** (BIOS, netboot, programs, scripts, fonts, speech files, docs) | MIT, the same as icon-emu. See `LICENSE`. |
| **`os/elks-icon/icon.patch`** | GPL-2.0, because it changes ELKS, which is GPL-2.0. |
| **ELKS** (not included) | Kernel: GPL-2.0. C library: mixed free licences. The disk images contain ELKS, so a Release must link to this repository's patch and to ELKS's source at `ELKS_COMMIT`. |
| **Speech data** (`apps/speech/out/`, `apps/sound/hello.wav`) | Made from the output of CMU Flite with its `rms` voice. Flite's licence allows use and redistribution if the notices are kept and changes are marked. The data is a re-encoding for the TMS5220 chip. Credit: Carnegie Mellon University and the University of Edinburgh. |
| **Pronunciation dictionary** (`tts.dic`) | Comes from Flite's CMU lexicon, which has a BSD-style licence. |
| **Letter-to-sound rules** | From NRL Report 7948 (Elovitz et al., 1976), a US government work in the public domain. |
| **icon-emu** (not included) | MIT. The speech build runs its `lpc_encode.py`, but none of its files are copied here. |
| **NASM** (not included) | BSD-2-Clause, used as a tool only. |

No ICON ROM contents are copied. The BIOS and programs read the ROM's font from
the machine at run time. The accented letters in `os/iconbios/xfont.inc` are
drawn by `gen-xfont.ps1`.

## The emulator on this PC (as found 2026-12-07)

- icon-emu v2.0.1, MIT licence. It's installed at `%LOCALAPPDATA%\Programs\ICON Emulator\icon-win32.exe`.
- Its settings are in `%APPDATA%\ICON Emulator\`.
- The bundled `default-network-2.img` is a blank, factory-formatted 64 MB LEXICON disk.
