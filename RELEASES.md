# Releases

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
