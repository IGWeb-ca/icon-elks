# Graphics on the ICON under ELKS

`icon-gfx.h` gives ELKS programs everything the ICON's display can do. It is a
single header: include it and compile with `apps/tools/icon-cc.sh`.

## What the hardware has

The same programs run on an ICON2: `gfx_init()` asks the BIOS which machine
it is on and drives the ICON2's display registers, palette words, frame flag
and trackball (from its keyboard stream, through the BIOS) instead. The modes,
colours and calls are the same, and the ICON2 has three more modes (below).

The ICON has no text mode. The screen is always a bitmap in main memory,
80 bytes a line and 240 lines, shown in one of two modes:

| Mode | Size | Colours | Bits a pixel |
|---|---|---|---|
| `GFX_HI` | 640 x 240 | 2 | 1 (the text console uses this) |
| `GFX_LO` | 320 x 240 | 4 | 2 (each pixel twice as wide) |

The ICON2 has these two and three more. They need bigger pages than the
BIOS keeps (160 or 320 bytes a line), so `gfx_init()` takes them from ELKS
with `fmemalloc` and they go back when the program ends:

| Mode | Size | Colours | Bits a pixel | Page |
|---|---|---|---|---|
| `GFX_HI \| GFX_4` | 640 x 240 | 4 | 2 | 37.5 KB |
| `GFX_HI \| GFX_16` | 640 x 240 | 16 | 4 | 75 KB |
| `GFX_LO \| GFX_16` | 320 x 240 | 16 | 4 | 37.5 KB |

On the ICON `gfx_init()` refuses these with -2 and leaves the screen alone,
so a program can ask for 16 colours and fall back to `GFX_LO` (-3 means the
ICON2 hadn't the memory; `GFX_DOUBLE` doubles it). In the 16-colour modes
colour number *i* starts as ICON colour *i*, so `GFX_RED` and the rest can be
drawn with directly. All modes are packed the same way, leftmost pixel in the
low bits, lines top to bottom.

- **Palette:** each on-screen colour is one of 16, set at any time with
  `gfx_palette(i, colour)`. Changing it recolours the screen at once.
  The 16 are black, dark red, dark green, brown, dark blue, violet, turquoise,
  grey, dark grey, red, green, yellow, blue, magenta, cyan and white
  (`GFX_BLACK` ... `GFX_WHITE`). On an ICON2 `gfx_rgb(i, r, g, b)` gives
  colour number *i* any of 4096 colours (red, green, blue 0-15); on the ICON
  it picks the nearest of the 16.
- **Two screen pages:** page 1 holds the console. With `GFX_DOUBLE` a program
  draws on the hidden page and `gfx_flip()` swaps them at the next frame, for
  animation without flicker.
- **Frame sync:** `gfx_vsync()` waits for the start of a frame (60 a second).
- **Trackball:** `gfx_mouse(&x, &y)` keeps a pointer on the screen, and
  `gfx_ball(&dx, &dy)` gives the raw movement. The ACTION keys and the keys
  beside the trackball arrive through `gfx_key()` as `GFX_KEY_ACTION_L`,
  `GFX_KEY_ACTION_R`, `GFX_KEY_BALL_L` and `GFX_KEY_BALL_R`.
- **Font:** `gfx_text()` draws with the ROM's own 8 x 10 font (on an ICON2,
  whose ROM has none, the BIOS's 8 x 9 one); `gfx_font()` copies it out.

All drawing is done by the program: points, lines, rectangles, circles
(outline and filled), 1-bit bitmaps and text, plus an XOR mode for
pointers and rubber-banding. The full list is at the top of `icon-gfx.h`.

## Example

```c
#include "icon-gfx.h"

int main(void)
{
    if (gfx_init(GFX_LO) < 0)
        return 1;                       /* not running on the ICON BIOS */
    gfx_palette(1, GFX_YELLOW);
    gfx_fillcircle(160, 120, 50, 1);
    gfx_text(100, 200, "Hello, ICON", 3, -1);
    while (gfx_key() < 0)
        gfx_vsync();
    gfx_exit();                         /* the console comes back as it was */
    return 0;
}
```

```
bash apps/tools/icon-cc.sh -o hello hello.c
```

## The console is kept safe

While a program has the screen the ICON BIOS keeps console text in memory
only, so both pages belong to the program and nothing scribbles on them.
`gfx_exit()` (also called at exit and on Ctrl-C) redraws the console exactly
as it was. This is a new BIOS call, INT 10h AH=40h:

| AL | Does |
|---|---|
| 0 | back to text: 640 x 240, console colours, page 1 shown, console redrawn |
| 1 | info: AX = page 1 segment, BX = page 2 segment, CX = `'IC'` (bytes `I`,`C`), ES:DX = the BIOS's accented-letter font |
| 2 | a program takes the screen |

To make room for page 2 (72BA0-7769F) the BIOS's own scratch memory moved
up to 77700-7AAFF.

## Programs

- `gfxdemo [SECONDS]`: a tour of both modes, the 16 colours and a
  double-buffered animation. On an ICON2 it also shows 640 x 240 in 16
  colours, the 4096-colour palette (a colour wheel turned by palette changes
  alone), 640 x 240 in 4 and 320 x 240 in 16, and the animation is in 16
  colours. A key moves on, `q` quits.
- `sketch`: draw with the trackball. Space or the left ACTION key lifts or
  lowers the pen, the right ACTION key draws a straight line, `1`-`3` pick a
  colour, `0` erases, `c` clears, `q` quits. Arrow keys move the pointer too.
  On an ICON2 it draws in 640 x 240 with 16 colours: `1`-`9` pick colours 1-9,
  `+` and `-` step through all 15, shown in a bar at the bottom right.
- `napview` (apps/naplps) shows NAPLPS pictures in 640 x 240 with their own
  16 colours on an ICON2.

Both are on the fileserver and workstation disks (`os/netboot/make-images.sh`).
`test-graphics.ps1` boots a headless network, runs them on the workstation and
saves screenshots; `-Icon2` makes the workstation an ICON2 and `-Napview` adds
napview. `samples/` has some.

## Limits

- Keys come as characters, so a program sees presses but not releases.
- Drawing is plain memory writes by an 8 MHz 80186: big fills use
  `gfx_hline`/`gfx_fillrect`, which write whole bytes.
- Page addresses assume the 512 KB memory setting (NVRAM option 2), which is
  what our disks use; `gfx_init` asks the BIOS for them.
