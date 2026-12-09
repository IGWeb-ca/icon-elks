# Sound on the ICON speaker

The ICON's speaker is a single bit (PPI A port C bit 3). The ICON build of
ELKS drives it from the 80186's spare timer 1: an interrupt flips the bit
twice per cycle, so a tone keeps playing in the background while a program
carries on. Programs ask for tones with the standard `KIOCSOUND` console
ioctl (the PC-speaker interface), which `icon-sound.h` wraps.

- **Ctrl-G** (the terminal bell) gives an 800 Hz beep for 1/8 second.
- **Range:** about 30 Hz to 4500 Hz. Higher requests play at 4500 Hz so the
  interrupts can't swamp the CPU.
- Hear it in the icon-emu window, with **sound** switched on (top right).
  Headless runs (`icon-cli serve`) can't record the ICON's speaker.
- **ICON2:** the driver asks the BIOS which machine it is on; on an ICON2 it
  flips the speaker bit of its sound control port (F7E0h bit 4) instead, so
  `tune` and the bell work there too (`icon-ci icon2-audio` records them).
  `sndtest` reads the ICON's PPI and only works on an ICON.

## Commands (in /bin on both disks)

The player is `tune`, not `play`: ELKS's own `/bin/play` is for /dev/dsp sound
cards and just reports `/dev/dsp: No such device` on the ICON. Ctrl-C stops
either command and silences the speaker.

```
beep                          800 Hz for 1/8 s
beep -f 440 -l 500            440 Hz for half a second
beep -f 1000 -r 3 -d 100      three beeps, 100 ms apart
tune                          a demo tune (Beethoven's Ode to Joy)
tune -t 160 'C4 E G C5/2 R/4 G4/8 C5/2.'
beep -f1059 -l300 -n -f1188 -l500     ELKS's own beep options work too
```

`tune` notes: a letter A-G (R = rest), optional `#` or `b`, an optional
octave digit (4 = middle C, kept for later notes), optional `/N` length
(1 whole, 2 half, 4 quarter, 8 eighth; kept for later notes), and `.` for
half as long again. `-t` is quarter notes per minute.

## In your own programs

```c
#include "icon-sound.h"

tone(440);                 /* starts, returns at once */
do_something_else();
nosound();
beep(880, 200);            /* blocks for 200 ms */
tone(note_hz("F#", 5));
```

Build with `..\icon-cc.ps1 mygame.c` from `apps` (see `apps/README.md`) and
keep `icon-sound.h` next to your source or add `-I` for this folder.

## Files

| File | What |
|---|---|
| `icon-sound.h` | `tone`, `nosound`, `beep`, `note_hz` |
| `beep.c`, `tune.c` | the two commands (`beep` replaces ELKS's, which drives PC timer ports the ICON lacks) |
| `sndtest.c` | checks the driver without listening: counts speaker-bit changes while a tone plays (reliable up to about 500 Hz) |

The driver is `os/elks/elks/arch/i86/drivers/char/bell-icon.c`.
`os/netboot/make-images.sh` builds `beep` and `tune` into the fileserver
and the workstation disk; for `disks\work\elks-icon.img` run
`.\icon-cc.ps1 sound\beep.c -Dir /bin` and the same for `tune.c`.
