# Writing programs for ELKS on the ICON

Programs are C, compiled in WSL (Ubuntu-24.04) with `ia16-elf-gcc` and the ELKS C
library, and copied onto drive C: of the ICON disk image
`disks\work\elks-icon.img`.

## Build a program and put it on the disk

Close icon-emu first, or at least switch the fileserver off (see "Getting files
in and out of the emulator" below). Then, in PowerShell:

```powershell
cd $HOME\Documents\icon-emu\apps
.\icon-cc.ps1 hello\hello.c
```

That builds `hello\hello` and copies it to `/root/hello` on the disk. More options:

```powershell
.\icon-cc.ps1 foo.c util.c -Out foo -Dir /usr/bin    # several sources, install in /usr/bin
.\icon-cc.ps1 foo.c -NoCopy                           # build only
.\icon-cc.ps1 foo.c -Disk ..\disks\work\other.img     # another ICON disk
```

Then load `disks\work\elks-icon.img` in icon-emu (**Hard disk > Load .imgâ€¦**),
switch the fileserver on, log in as `root` and run `./hello`.

## Other files

`tools/icon-disk.sh` copies any file in or out (run it in WSL from this folder):

```
bash tools/icon-disk.sh ../disks/work/elks-icon.img put notes.txt -d /root
bash tools/icon-disk.sh ../disks/work/elks-icon.img ls /root
bash tools/icon-disk.sh ../disks/work/elks-icon.img get /root/x x.txt
bash tools/icon-disk.sh ../disks/work/elks-icon.img rm /root/x
```

## Getting files in and out of the emulator

- **icon-emu (the app)** reads the image when you load it and keeps its own copy.
  What ELKS writes is kept in that copy, not in `elks-icon.img`. To bring it back,
  switch the fileserver off and use **Hard disk > Download .img**, saving over
  `disks\work\elks-icon.img` (or to a new name).
- **Headless** (`icon-cli serve`): the file is never written unless you send
  `icon-ci hd-save FILE`.
- Copy files onto the image only while the emulator is not using it.

## Notes for programs

- Target: 8086 code (the 80186 runs it), small model: 64 KB code + 64 KB data.
  ELKS gives a program up to about 400 KB of free RAM in total.
- The screen is 80x25 through the ICON BIOS and understands ANSI escape codes.
- `time()` reads the ICON's MSM5832 clock. The emulator's clock chip only holds
  years 1990-1999, so the year shows as 1994.
- Sample: `hello/hello.c`.
- Sound: `sound/` has the speaker library `icon-sound.h` and the `beep` and `tune` commands, and `play` for WAV files on an ICON2 (see `sound/README.md`).
- Printing: `lp FILE` on the fileserver, or write to `/dev/lp` (see `printer/README.md`).
- Messages and shared files: `apb` (all-points bulletins), `who net` and `/share`, between all the machines of a network (see `net/README.md`).
- QNX diskettes: `qnxfs` copies files to and from the diskettes of the ICON's own QNX system (see `qnxfs/README.md`).
- NAPLPS: `naplps/` has a NAPLPS (Telidon) decoder library and the `napview` picture viewer (see `naplps/README.md`).
