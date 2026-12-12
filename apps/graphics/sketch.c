/*
 * sketch - draw with the ICON's trackball.
 *
 * Roll the trackball to move the pointer. The left ACTION key (or the key
 * left of the trackball, or the space bar) puts the pen down or lifts it;
 * the right one draws a line from the last point. 1, 2 and 3 pick the
 * colour, 0 the eraser, c clears, q quits. The arrow keys move the pointer
 * too, for keyboards without a trackball.
 *
 * On an ICON2 it draws 640 x 240 in 16 colours: 1-9 pick colours 1-9 and
 * + and - step through all 15 (the bar at the bottom shows them).
 */
#include <stdio.h>
#include "icon-gfx.h"

static int fg;                              /* the brightest colour number */

static void pointer(int x, int y)           /* XOR cross: drawing it again removes it */
{
    gfx_xor(1);
    gfx_hline(x - 5, x - 2, y, fg);
    gfx_hline(x + 2, x + 5, y, fg);
    gfx_vline(x, y - 5, y - 2, fg);
    gfx_vline(x, y + 2, y + 5, fg);
    gfx_xor(0);
}

static void status(int colour, int pen)
{
    char buf[48];
    int i;

    gfx_fillrect(0, 230, gfx_w - 1, 239, 0);
    if (gfx_colours == 16) {
        sprintf(buf, "pen %s  colour %2d   1-9 + - 0 c q", pen ? "down" : "up  ", colour);
        gfx_text(4, 230, buf, fg, 0);
        for (i = 0; i < 16; i++) {          /* the palette, the colour in use marked */
            gfx_fillrect(380 + i * 16, 231, 393 + i * 16, 238, i);
            if (i == colour)
                gfx_rect(379 + i * 16, 230, 394 + i * 16, 239, fg);
        }
        return;
    }
    sprintf(buf, "pen %s  colour %d   1-3 0 c q", pen ? "down" : "up  ", colour);
    gfx_text(4, 230, buf, 3, 0);
    gfx_fillrect(300, 230, 315, 238, colour);
}

int main(void)
{
    int x, y, ox, oy, lx, ly, k, colour = 1, pen = 0, moved;

    if (gfx_init(GFX_HI | GFX_16) == 0) {   /* ICON2: colour n is ICON colour n */
        fg = GFX_WHITE;
        colour = GFX_YELLOW;
    } else if (gfx_init(GFX_LO) < 0) {
        fprintf(stderr, "sketch: needs the ICON BIOS\n");
        return 1;
    } else {
        fg = 3;
        gfx_palette(0, GFX_BLACK);
        gfx_palette(1, GFX_YELLOW);
        gfx_palette(2, GFX_CYAN);
        gfx_palette(3, GFX_WHITE);
    }
    gfx_mouse(&x, &y);
    lx = x; ly = y;
    status(colour, pen);
    pointer(x, y);
    for (;;) {
        ox = x; oy = y;
        gfx_mouse(&x, &y);
        moved = 0;
        while ((k = gfx_key()) >= 0) {
            switch (k) {
            case 'q': case 'Q': case 27:
                gfx_exit();
                return 0;
            case '0': case '1': case '2': case '3':
            case '4': case '5': case '6': case '7': case '8': case '9':
                if (k - '0' < gfx_colours)
                    colour = k - '0';
                break;
            case '+': case '=':
                colour = colour % (gfx_colours - 1) + 1;
                break;
            case '-':
                colour = colour > 1 ? colour - 1 : gfx_colours - 1;
                break;
            case 'c': case 'C':
                pointer(ox, oy);
                gfx_cls(0);
                pointer(ox, oy);
                break;
            case ' ': case GFX_KEY_ACTION_L: case GFX_KEY_BALL_L:
                pen = !pen;
                lx = x; ly = y;
                break;
            case GFX_KEY_ACTION_R: case GFX_KEY_BALL_R: case '\r': case '\n':
                pointer(ox, oy);
                gfx_line(lx, ly, x, y, colour);
                pointer(ox, oy);
                lx = x; ly = y;
                break;
            case GFX_KEY_UP:    y -= 4; moved = 1; break;
            case GFX_KEY_DOWN:  y += 4; moved = 1; break;
            case GFX_KEY_LEFT:  x -= 4; moved = 1; break;
            case GFX_KEY_RIGHT: x += 4; moved = 1; break;
            }
            status(colour, pen);
        }
        if (moved) {                         /* keys move the trackball's pointer too */
            if (x < 0) x = 0;
            if (x >= gfx_w) x = gfx_w - 1;
            if (y < 0) y = 0;
            if (y > 223) y = 223;
            gfx_mx = x; gfx_my = y;
        }
        if (y > 223) y = 223;
        if (x != ox || y != oy) {
            pointer(ox, oy);
            if (pen) {
                gfx_line(lx, ly, x, y, colour);
                lx = x; ly = y;
            }
            pointer(x, y);
        }
        gfx_vsync();
    }
}
