# ICONNET network boot for ELKS

ICON workstations boot ELKS over the network from the LEXICON fileserver, as
they booted QNX from it originally:

1. The workstation's own ROM sends its usual boot request over ICONNET.
2. `netbootd`, running under ELKS on the fileserver, answers it with
   `/boot/ws_boot`: the network edition of ICON BIOS, in the ROM's own format.
3. That BIOS asks `netbootd` for the workstation's disk (drive C:, 3.5 MB) and
   boots ELKS from it. Every disk read and write goes over the network.
4. All workstations share one copy of that disk, `/ws/default/hd.img` on the
   fileserver. What a workstation changes is kept in its own
   `/ws/<node>/hd.own`, so each one has its own files.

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

Several workstations can be switched on together. Each has about 1.6 MB free
for its own files.

On the fileserver, `netbootd` prints each boot request and each new
workstation on the console. A workstation's own files are in
`/ws/<node>/hd.own` there; after `sync` on both machines they are on the
fileserver's disk. Use **Hard disk > Download .img** to keep them. To
give a workstation a fresh disk, delete its `hd.own` while it is off.

`lp` on a workstation prints on the fileserver's printer: `netbootd` takes the
job and puts it in the fileserver's print queue (see `apps/printer`).

`apb` sends an all-points bulletin to every screen and `who net` lists who is
logged in on each node, as on the ICON's QNX (see `apps/net`).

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
| `make-images.sh` | builds `fileserver-hd.img`: the ICON ELKS hard disk (64 MB) with every program, `/bin/netbootd`, `/boot/ws_boot`, `/ws/default/hd.img` (also kept as `ICON-ELKS-workstation.img`) and a line in `/etc/rc.sys`; and `standalone-hd.img` (32 MB), with every program but no boot server, for a standalone ICON2 |
| `make-release.ps1` | the whole build (`ws_boot.bin`, `make-images.sh`, `make-disk.ps1`): writes `LEXICON-ELKS-fileserver.img`, `ICON-ELKS-workstation.img` and `ICON2-ELKS-standalone.img` to `disks\release` and prints their SHA-256 |
| `test-net.ps1` | boots a fileserver and a workstation headless and shows both screens (`-RamKb 1024` for the 1 MB card, `-Icon2` for an ICON2 workstation, `-NetLog` logs every packet, `-SaveHd` saves the fileserver's disk) |
| `test-writeprotect.ps1` | puts write-protected ELKS, DOS and QNX diskettes in the drive (IMD images made by `img2imd.py`; needs icon-emu 2.4.0's `icon-cli`) and shows what the fileserver and a workstation say when they write to them |
| `test-ctrlc.ps1` | checks that Ctrl-C at the fileserver's console stops a program while `netbootd` runs, and that a workstation still netboots |
| `PROTOCOL.md` | the ROM's boot protocol and the disk protocol |

## Rebuild

```
# PowerShell, os/iconbios
..\..\tools\nasm-2.16.03\nasm.exe -f bin -DNET -o ws_boot.bin iconbios.asm
# WSL, os/netboot (after the ICON ELKS build: make all in os/elks)
bash make-images.sh
# PowerShell, os/iconbios
.\make-disk.ps1 -Hd ..\netboot\fileserver-hd.img -Out ..\..\disks\release\LEXICON-ELKS-fileserver.img
```

## Limits

- `netbootd` serves up to 32 workstations, as many as the ICON's own network
  had. The sizes are chosen for that: the 64 MB fileserver disk (the larger of
  the two the LEXICON came with) has about 61 MB free, so 32 workstations that
  have each filled their disk still fit.
- The shared `/ws/default/hd.img` must stay as it is while workstations use it.
  If you replace it, for a newer ELKS say, delete every `/ws/<node>/hd.own`
  too, which deletes the workstations' files. `netbootd` says so on the console
  and doesn't serve a disk that doesn't fit.
- To give one workstation a bigger disk, put a bootable hard-disk image of any
  size in `/ws/<node>/hd.img`: it is used in place of the shared one.
- `netbootd` polls the controller; when the network is quiet it sleeps 20 ms
  at a time, so the fileserver stays responsive.
- Each workstation has its own disk, and they share files in `/share`, a
  folder on the fileserver (`mount -t net`). Messages between users are
  there too: see `apps/net`.
