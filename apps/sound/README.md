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

`tune` plays notes on the speaker; `play` is for recorded sound, and only on an
ICON2 (below). Ctrl-C stops any of them and silences the machine.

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

## Recorded sound: `play` (ICON2)

```
play /lib/hello.wav           a sample that is on every disk
play one.wav two.wav          one after the other
play /mnt/cd/story.wav        straight from a CD-ROM, however long
play - < hello.wav            standard input
```

The ICON2 has a sound DAC, which `play` feeds with WAV files: PCM, 8 or 16
bits, mono or stereo (mixed to mono), 2000 to 48000 samples a second. Other
kinds (MP3, ADPCM) must be converted first, for example with
`sox in.mp3 -r 8000 -c 1 -b 8 out.wav`.

The file is read while it plays, so its length doesn't matter if the disk
keeps up. A file the disk can't keep up with has pauses, and `play` says so at
the end. Up to 128 KB goes into memory first (65536 samples: 8 seconds at 8000 Hz), so
short sounds play at any rate from any disk. In the emulator:

| From | Played without a gap |
|---|---|
| CD-ROM (about 48 KB a second) | 8000 Hz 8-bit and 16-bit, 11025 Hz 16-bit (22 KB a second) |
| a standalone ICON2's hard disk | the same |
| the fileserver's `/share` (about 12 KB a second) | 8000 Hz 8-bit (8 KB a second), starting after some 7 seconds |

icon-emu's desktop app can't put a CD in an ICON2 yet (2.4.0). There, a WAV can
come in on a PC diskette at the LEXICON: `mount /dev/fd0 /mnt`, copy it to
`/share`, and `play` it at the ICON2.

The ICON has no sampled sound: there `play` says so and stops (exit status 1).
It takes the place of ELKS's own `/bin/play`, which needs a PC sound card.
Programs can use `icon-dac.h` to play samples from memory. `say` drives the
same DAC, so only one of them can sound at a time.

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
| `icon-dac.h`, `play.c` | the ICON2's sampled sound, and the WAV player |
| `hello.wav` | the sample, spoken by CMU Flite (`rms` voice; see Licences in the top README) |
| `test-play.ps1`, `check-play.py`, `put-sounds.sh` | play test sounds on a headless ICON2, record its DAC and compare |
| `sndtest.c` | checks the driver without listening: counts speaker-bit changes while a tone plays (reliable up to about 500 Hz) |

The driver is `os/elks/elks/arch/i86/drivers/char/bell-icon.c`.
`os/netboot/make-images.sh` builds `beep`, `tune` and `play` into the fileserver
and the workstation disk; for `disks\work\elks-icon.img` run
`.\icon-cc.ps1 sound\beep.c -Dir /bin` and the same for `tune.c`.
