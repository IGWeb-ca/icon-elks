# ICONNET network boot for ELKS

ICON workstations boot ELKS over the network from the LEXICON fileserver, as
they booted QNX from it originally:

1. The workstation's own ROM sends its usual boot request over ICONNET.
2. `netbootd`, running under ELKS on the fileserver, answers it with
   `/boot/ws_boot`: the network edition of ICON BIOS, in the ROM's own format.
3. That BIOS asks `netbootd` for the workstation's disks and boots ELKS from
   them. Every disk read and write goes over the network to a file on the
   fileserver: `/ws/<node>/fd.img` is the workstation's drive A:.
4. A workstation seen for the first time gets its own copy of `/ws/default`,
   so its files are kept on the fileserver under its node number.

![The fileserver](fileserver.png) ![A workstation booted over the network](workstation.png)

## Use it in icon-emu

1. Load `disks\release\LEXICON-ELKS-fileserver.img` as the fileserver's hard disk.
2. Leave both machines on the built-in NVRAM settings (fileserver node 1;
   workstations nodes 16, 17, … booting from the fileserver with boot file 1).
   A workstation with its own NVRAM needs loaders `network`, server `1`,
   boot file `1`.
3. Switch the fileserver on and wait for `login:`. `netbootd` reports itself just before the prompt.
4. Switch a workstation on. After its self-test it loads the BIOS, asks for
   its disks and boots ELKS; log in as `root`.

The **first** start of a new workstation copies a 1.44 MB disk on the
fileserver: the workstation prints a dot every few seconds while it waits.
Several workstations can be switched on together. Their disks are copied one
after another, so each waits a little longer than the one before. Later starts
skip the copy.

On the fileserver, `netbootd` prints each boot request and each new
workstation on the console. A workstation's own files are in
`/ws/<node>/fd.img` there; after `sync` on both machines they are on the
fileserver's disk. Use **Hard disk > Download .img** to keep them.

`lp` on a workstation prints on the fileserver's printer: `netbootd` takes the
job and puts it in the fileserver's print queue (see `apps/printer`).

The same disks work on an **ICON2 network** (a fileserver with the 1 MB card
and ICON2 workstations), and on ICON workstations with 1 MB: the BIOS finds
the screen, network RAM and extra memory for each board, and `netbootd` asks
the BIOS where the fileserver's network RAM is (INT 10h AX=4003h). An ICON2
asks for boot file type 16; `netbootd` serves `/boot/ws_boot` for any type.
The graphics, sound and speech programs in `apps/` work on both. The ICON2 has
no speech chip, so there `say` and `spell` speak through its sound DAC with a
software copy of the chip.

## Files

| File | What it is |
|---|---|
| `netbootd.c` | the boot and disk server (ELKS program, real-mode port I/O) |
| `../iconbios/iconbios.asm` | `nasm -DNET` builds `ws_boot.bin`, the network BIOS |
| `make-images.sh` | builds `fileserver-hd.img`: the ICON ELKS hard disk plus `/bin/netbootd`, `/boot/ws_boot`, `/ws/default/fd.img` (also kept as `ICON-ELKS-workstation.img`), every program, and a line in `/etc/rc.sys`; and `standalone-hd.img`, the same without the boot server, for a standalone ICON2 |
| `make-release.ps1` | the whole build (`ws_boot.bin`, `make-images.sh`, `make-disk.ps1`): writes `LEXICON-ELKS-fileserver.img`, `ICON-ELKS-workstation.img` and `ICON2-ELKS-standalone.img` to `disks\release` and prints their SHA-256 |
| `test-net.ps1` | boots a fileserver and a workstation headless and shows both screens (`-RamKb 1024` for the 1 MB card, `-Icon2` for an ICON2 workstation, `-NetLog` logs every packet, `-SaveHd` saves the fileserver's disk) |
| `PROTOCOL.md` | the ROM's boot protocol and the disk protocol |

## Rebuild

```
# PowerShell, os/iconbios
..\..\tools\nasm-2.16.03\nasm.exe -f bin -DNET -o ws_boot.bin iconbios.asm
# WSL, os/netboot (needs image/hd32-icon.img and image/fd1440-minix.img from the
# ICON ELKS build: make -C image fd1440-minix)
bash make-images.sh
# PowerShell, os/iconbios
.\make-disk.ps1 -Hd ..\netboot\fileserver-hd.img -Out ..\..\disks\release\LEXICON-ELKS-fileserver.img
```

## Limits

- The workstation disk is a 1.44 MB diskette image with about 230 KB free.
  `netbootd` also serves `/ws/<node>/hd.img` as drive C: (and boots from it),
  so a larger hard-disk image can replace it.
- `netbootd` polls the controller; when the network is quiet it sleeps 20 ms
  at a time, so the fileserver stays responsive.
- There is no file sharing between machines yet: each workstation has its own
  disk. Sharing files (as QNX did) needs an ELKS network file system over
  ICONNET.
