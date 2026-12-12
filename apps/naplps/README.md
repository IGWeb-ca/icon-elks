# NAPLPS (Telidon) pictures on the ICON

NAPLPS, the North American Presentation Level Protocol Syntax (ANSI X3.110-1983 /
CSA T500-1983), is the picture format of Canada's Telidon videotex service. A
NAPLPS file is a stream of drawing instructions: points, lines, arcs, rectangles,
polygons, bitmaps and text, with colours, textures and macros. It is small and
draws at any screen size.

This folder has a decoder library for it, the `napview` viewer for ELKS, a
preview tool for the PC and some sample pictures. Everything here is written
from the public description of the standard. None of it comes from the
original ICON software.

## napview

`napview` and the samples are on both release disks: `/bin/napview` and
`/lib/naplps/*.nap`.

```
napview                               the pictures in /lib/naplps, round and round, until q
napview /lib/naplps/*.nap             show each picture in turn
napview -h /lib/naplps/telidon.nap    640 x 240 in two colours, instead of 320 x 240 in four
napview -4 /lib/naplps/telidon.nap    on an ICON2: the ICON's 320 x 240 in four, not 16 colours
napview -s 5 -l /lib/naplps/*.nap     a slide show: 5 seconds each, round and round
cat picture.nap | napview             read the picture from standard input
napview - < picture.nap               the same
```

Keys: **q** or **Esc** quits. **Space**, **n** or **Enter** skips the picture
that is drawing. Once a picture is finished, any key goes to the next one.
A NAPLPS WAIT in a picture pauses for its time (a skip key also skips the rest).

### Colours

A NAPLPS picture has 16 colours of its own, chosen from 2^18. The ICON shows 4 at
a time in 320 x 240 (from its fixed 16) and 2 in 640 x 240. So in four-colour mode
`napview` keeps the picture's colour numbers in memory, and at the end of the
picture (and at each WAIT) it picks the 4 ICON colours that best match what is on
the screen. It then redraws the screen, mixing those 4 in 2 x 2 patterns to make
the other colours. While a picture draws, the colours are only approximate. In
640 x 240 mode the colours become grey levels, drawn as dot patterns.

An ICON2 shows 16 colours at once out of 4096, so there `napview` draws the
picture as it is, in 640 x 240 with the file's own 16 colours (each rounded to
the ICON2's 4 bits a primary). A palette change in the picture recolours the
screen at once, as on a Telidon terminal. It is also faster than the
four-colour mode, which has to redraw at the end. `-h` and `-4` still give the
ICON's modes.

## The samples

All made for this project by `make-samples.py` (MIT, like the rest):

| File | What it shows |
|---|---|
| `testcard.nap` | every kind of drawing: circles, arcs, polygons, textures, accented text, mosaics, a colour bar |
| `canada.nap` | the flag: three rectangles and a polygon for the leaf |
| `lake.nap` | a sunset, with the trees drawn by a macro |
| `telidon.nap` | a Telidon-style weather page: colour modes 1 and 2, a DRCS snowflake character, REPEAT, a WAIT |

`napwrite.py` is a small NAPLPS encoder in Python, which `make-samples.py` uses.
To make your own pictures, write a script like `make-samples.py`.

## The library

`naplps.h` and `naplps.c` are plain C and do not depend on ELKS. The decoder
keeps no picture of its own: it calls the program back with runs of pixels in
a colour number. See the comment at the top of `naplps.h`.

```c
struct nap n;
n.font = rom_font;                 /* optional: 8 x 10 font for ASCII text */
nap_init(&n, &my_device, 320, 240);
nap_write(&n, buf, len);           /* as often as data arrives */
nap_flush(&n);                     /* at the end */
```

**Supported:** the whole picture description set (RESET, DOMAIN, TEXT, TEXTURE,
POINT, LINE, ARC, RECTANGLE, POLYGON, FIELD, INCREMENTAL POINT/LINE/POLY,
SET COLOR, SELECT COLOR, WAIT), colour modes 0, 1 and 2, the ASCII,
supplementary (accents), mosaic, macro and DRCS character sets, 7-bit and 8-bit
codes, and the cursor, text size, reverse video, underline, scroll, REPEAT and
texture controls.

**Not supported:** BLINK (palette animation), unprotected fields (user input),
proportional spacing (all text is fixed pitch) and word wrap.

The supplementary characters (accented letters, ½, £, °, and so on) use the 8 x 10
glyphs in `supp-font.txt`, drawn for this project. `make-font.py` turns them into
`napfont.h`. The ASCII characters use the font the program gives in `n.font`
(95 characters of 10 bytes, bottom row first), which for `napview` is the ICON
ROM's. Without one, ASCII characters are drawn as solid blocks.

### Memory

ELKS gives a program 64 KB of data in all, including its heap and stack.
`napview`'s 4-bit copy of the picture (37.5 KB) takes most of it, so it is built
with a 1 KB heap and a 3 KB stack, and the decoder's macro/DRCS/texture store is
4 KB (`NAP_POOL`). ia16-gcc also limits any one array to 32 KB, which is why
the picture is kept in two halves.

## On the PC

`preview.sh`, in WSL, builds `naphost`, a PC version, and renders each sample to
`out/NAME.ppm` (using the ICON ROM font if `roms/` has it):

```
bash apps/naplps/preview.sh
out/naphost -s 640x480 -o picture.ppm picture.nap
```

`test-naplps.ps1` boots the release disks headless, runs `napview` on every
sample in both modes and through a pipe, and saves screenshots in `out/test`.

## Building

`os/netboot/make-images.sh` (run by `make-release.ps1`) builds `napview` and puts
it and the samples on both disks. On its own:

```
bash apps/tools/icon-cc.sh -o apps/naplps/napview apps/naplps/napview.c apps/naplps/naplps.c \
    -Iapps/graphics -Wno-unused-parameter -maout-heap=1024 -maout-stack=3072
```
