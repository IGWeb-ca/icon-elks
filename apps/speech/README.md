# Speech on the ICON workstations

ICON workstations have a TI TMS5220 speech chip (fileservers don't). It
speaks LPC: every 25 ms a frame of energy, pitch and ten filter values.
The ICON's ROM holds no words (its power-on "test" sound is a 13-byte chip
check), and TI's own vocabularies (Speak & Spell, TI-99 and so on) are
copyright, so this folder makes its own.

**The ICON2 has no speech chip.** On an ICON2, `say`, `spell` and
`speak_data()` use the closest substitute: a software copy of the TMS5220
(the same frames, tables, interpolation and lattice filter as the chip, with
the constants as MAME's `tms5110r.hxx` lists them) that renders 8 kHz
samples and plays them through the ICON2's 16-bit sound DAC by DMA. It sounds
like the chip, but the 80186 renders more slowly than it speaks, so speech
starts a little later. A word spelled out with `speak_letters()` (`say -s`,
the answer in `spell`) is rendered as one stream: it waits once, about a
second for a five-letter word and two for nine, and then has the chip's own
timing between letters. Separate calls, such as the letters typed in `spell`,
each wait a little.
`speech_present()` is true on both.

The ICON can speak two ways:

- **Recorded phrases** (`/lib/speech.dat`, 85 phrases in about 11 KB): the
  letters A-Z (Z is "zed"), 0-10, the spelling game's phrases (named g_...,
  so `say hello` doesn't pick one) and 38 words
  to spell. These sound best.
- **Text-to-speech** for any English text, built on the ICON itself from
  sound-to-sound pieces (`/lib/diphones.dat`) and pronunciation rules plus
  a dictionary (`/lib/tts.dic`). `say` uses a recording when there is one
  and text-to-speech otherwise.

Hear both: `samples/tts-demo.wav` (text-to-speech, recorded from an
emulated workstation) and `samples/hello-on-icon.wav` (a recorded phrase).

## Programs (in /bin on the fileserver and the workstation disk)

```
say Hello, I am an ICON computer.   any text
say -                               read text from standard input, a line at a time
say apple                           a recorded word if there is one
say -r water                        recordings only (a word with none is spelled out)
say -s icon                         spell it out: I, C, O, N
say -p colour lieutenant            show the speech sounds a word is said with
say -o hi.lpc Hello there.          save the speech in a file ...
say -f hi.lpc                       ... and play it (or any pack_lpc.py file)
say -l                              list the recorded phrases
spell                               the spelling game, with the recorded words
spell cat dog house                 ... with your own words (text-to-speech)
spell -f words.txt                  ... with your own words from a file
```

**spell**: the ICON says a word, you type it (each letter is spoken as you
type), RETURN checks it. Two tries a word, up to ten words a game, then
your score. HELP or `?` repeats the word, Backspace rubs out, ESC stops.
Its recorded words include Canadian spellings: colour, centre, neighbour,
favourite, grey, metre, cheque, theatre.

Speed: `say` takes about 2 s to start (it loads over the network). Text-to-
speech then needs about half a second a sentence, except for the first
sentence after the workstation boots: about 4 s more while it reads the
speech data from the fileserver for the first time.

## How text-to-speech works

1. **Words to sounds.** Each word is looked up in the exception dictionary
   (`tts.dic`, 3,300 words); otherwise the letter-to-sound rules in
   `tts-rules.h` turn its spelling into sounds. The rules are the US Naval
   Research Laboratory's (Elovitz et al., NRL report 7948, 1976, a public
   domain US government work), with Canadian/British "-re" endings added.
   Numbers are read as words ("26" is "twenty six"), and a letter on its
   own is said by name, with Z as "zed".
2. **Sounds to speech.** The sounds are joined from diphones: recordings of
   every sound-to-sound join (41 x 41), each cut from the middle of one
   sound to the middle of the next, so "cat" is silence-k, k-a, a-t,
   t-silence. They are stored as ready-analysed TMS5220 frames.
3. **Intonation.** The pitch falls over each sentence and rises at the end of
   a question. The frames are packed into the chip's bitstream and spoken a
   sentence at a time.

**Canadian English.** `canadian.txt` holds pronunciations that win over the
US ones: zed, been ("bean"), again ("a-gain"), sorry, tomorrow, process,
progress, project, lieutenant ("left-tenant"), route ("root"), pasta,
khaki, anti, semi; the -our, -re and other Canadian spellings (colour,
neighbour, centre, metre, litre, cheque, grey, jewellery, defence, licence,
practise, travelled ...); and Canadian names (Ontario, Toronto, Ottawa,
Quebec, Saskatchewan, Mississauga, Newfoundland, Nunavut, toque, loonie,
toonie ...). Add a line there (`word<TAB>sounds`) and rebuild the
dictionary to change or add one. The sound names are listed at the top of
`make-diphones.py`.

## Where the voice comes from

Everything is made from **flite**, CMU's free speech synthesiser
(BSD-style licence, voices free for any use), and analysed for the chip by
the emulator's `lpc_encode.py` (MIT licence, in
`tools/src/icon-emu-main/scripts`). All of it runs in WSL
(`sudo apt install flite sox python3-numpy gcc`).

**Recorded phrases.** `make-vocab.sh` speaks each line of `vocab.txt`
(`NAME<TAB>what to say`; `w_` names are spelling-game words) with flite,
resamples to 8 kHz with sox, encodes it with `lpc_encode.py`, packs the
frames into the chip's bitstream with `pack_lpc.py` (checked: it reproduces
the ROM's self-test bytes exactly) and joins every phrase into one file
with `pack_vocab.py`.

```
wsl -d Ubuntu-24.04 -- bash make-vocab.sh            # voice rms (male)
wsl -d Ubuntu-24.04 -- bash make-vocab.sh slt        # or another flite voice: kal awb rms slt
```

`GAIN=0.3 bash make-vocab.sh` makes it quieter (0.4 is the default; louder
clips the chip's output).

**Text-to-speech data.** `make-tts.sh` runs:

- `make-diphones.py`: for each pair of sounds, flite says a nonsense word
  such as "t aa K AE aa t" and reports where each sound starts and ends; the
  stretch from the middle of the first sound to the middle of the second is
  analysed into frames. About 2.5 minutes. `GAIN` (default 0.5; the disk
  has 0.42) sets the loudness.
- `make-dict.py`: runs the ICON's own rules (compiled on the PC from the
  same `tts.h`, as `tts-host`) over the most frequent words in the local
  English text (man pages and `/usr/share/doc`), plus `common.txt`
  (everyday words) and the words in `vocab.txt`, and keeps the words whose
  rule pronunciation differs from flite's dictionary; then adds
  `canadian.txt`. `TOP` (default 6000; the disk has 5000) sets how many
  frequent words it checks. The dictionary must stay under 64 KB.

```
wsl -d Ubuntu-24.04 -- bash make-tts.sh      # builds out/diphones.dat if missing, and out/tts.dic
```

Delete `out/diphones.dat` to rebuild the diphones too.

## In your own programs

```c
#include "icon-speech.h"
#include "tts.h"

if (speech_present()) {
    speak_word("g_hello");                /* a recorded phrase */
    speak_letters("icon");                /* spelled out: I, C, O, N */
    tts_say("Good morning, class.");      /* any text */
}
```

The chip is polled on port FA01 (no interrupt needed): `speak_data` sends
Speak External (60h), then keeps the 16-byte FIFO topped up while the
status says "buffer low". It returns when the chip stops talking.

Note for inline assembly with ia16-elf-gcc: give `in`/`out` a 16-bit
variable for the `"a"` constraint. With a `char`, the compiler may put the
value in AH while `inb`/`outb` use AL; that made long phrases go silent at
random until `icon-speech.h` was fixed.

## Testing

`test-speech.ps1` boots the disk on a headless ICONNET, types commands on
the workstation and saves what the chip said as WAV files (the emulator
keeps only the last few seconds of speech, so it collects it in pieces):

```
.\test-speech.ps1 -Say 'Hello there.','zed' -Cmd 'say -p colour'
```

To try the rules and dictionary on the PC:

```
gcc -DTTS_HOST -DTTS_DIPHONES='"out/diphones.dat"' -DTTS_DICT='"out/tts.dic"' -o tts-host tts-host.c
echo colour | ./tts-host -p
```

## Files

| File | What |
|---|---|
| `vocab.txt` | the recorded phrases: name and text |
| `make-vocab.sh`, `pack_lpc.py`, `pack_vocab.py` | text -> flite -> sox -> lpc_encode -> bitstream -> `speech.dat` |
| `make-tts.sh` | builds the text-to-speech data |
| `make-diphones.py` | the diphone set, `diphones.dat` |
| `make-dict.py`, `common.txt`, `canadian.txt` | the exception dictionary, `tts.dic` |
| `tts-rules.h` | the letter-to-sound rules |
| `tts.h` | text-to-speech: `tts_say`, `tts_phones` |
| `tts-host.c` | text-to-speech on the PC, for testing and for `make-dict.py` |
| `icon-speech.h` | `speech_present`, `speak_data`, `speak_file`, `speak_word` |
| `say.c`, `spell.c` | the programs |
| `test-speech.ps1` | headless test with WAV capture |
| `samples/` | `tts-demo.wav`, `hello-on-icon.wav`, a screenshot of the game |
| `out/` | build output |

`os/netboot/make-images.sh` puts `say`, `spell` and the speech data on both
the fileserver and the workstation disk (the workstation disk is nearly
full: about 70 KB left).
