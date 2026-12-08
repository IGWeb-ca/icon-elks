/*
 * gfxdemo - a tour of the ICON's graphics.
 *
 *   gfxdemo [SECONDS]
 *
 * Four screens: 640 x 240 in two colours, the palette's 16 colours,
 * 320 x 240 in four colours, and an animation drawn on the hidden page and
 * flipped in at each frame. Any key moves to the next screen (q quits);
 * with SECONDS each screen also moves on by itself.
 */
#include <stdio.h>
#include <string.h>
#include "icon-gfx.h"

static int secs;

/* wait for a key or `secs` seconds; 1 if q was pressed */
static int pause_screen(void)
{
    long frames = secs ? secs * 60L : -1;
    int k;

    while (frames) {
        k = gfx_key();
        if (k == 'q' || k == 'Q' || k == 27)
            return 1;
        if (k >= 0)
            return 0;
        gfx_vsync();
        if (frames > 0)
            frames--;
    }
    return 0;
}

static void centre(int y, const char *s, int fg, int bg)
{
    gfx_text((gfx_w - 8 * (int) strlen(s)) / 2, y, s, fg, bg);
}

static int hires(void)
{
    int i;

    gfx_init(GFX_HI);
    gfx_palette(0, GFX_DARK_BLUE);
    gfx_palette(1, GFX_WHITE);
    gfx_rect(0, 0, 639, 239, 1);
    centre(6, "ICON graphics: 640 x 240, 2 colours", 1, -1);
    for (i = 0; i <= 200; i += 10) {        /* a fan of lines */
        gfx_line(20, 220, 20 + i, 30, 1);
        gfx_line(20, 220, 220, 230 - i, 1);
    }
    for (i = 10; i <= 90; i += 10)
        gfx_circle(330, 125, i, 1);
    gfx_fillcircle(330, 125, 5, 1);
    gfx_fillrect(450, 40, 610, 100, 1);
    gfx_text(466, 66, "fillrect", 0, -1);
    gfx_rect(450, 120, 610, 200, 1);
    gfx_xor(1);
    gfx_fillcircle(530, 160, 34, 1);        /* XOR: the half outside the box shows */
    gfx_fillrect(440, 150, 620, 170, 1);
    gfx_xor(0);
    centre(222, "any key: next    q: quit", 1, -1);
    if (pause_screen())
        return 1;
    /* the same picture in each of the 16 colours */
    for (i = 0; i < 16; i++) {
        static const char *names[16] = {
            "black", "dark red", "dark green", "brown", "dark blue", "violet",
            "turquoise", "grey", "dark grey", "red", "green", "yellow",
            "blue", "magenta", "cyan", "white"
        };
        char buf[40];
        sprintf(buf, " colour %2d: %-10s ", i, names[i]);
        gfx_palette(0, i == 0 ? GFX_GREY : GFX_BLACK);
        gfx_palette(1, i);
        gfx_text(8, 222, buf, 1, 0);
        if (secs) {
            int f;
            for (f = 0; f < 20; f++) gfx_vsync();
            if (gfx_key() >= 0) break;
        } else if (pause_screen())
            return 1;
    }
    return 0;
}

static int palette16(void)
{
    int i, x;
    char buf[4];

    /* four colours on the screen at once, so the 16 take turns in fours */
    gfx_init(GFX_LO);
    for (i = 0; i < 4; i++) {
        x = 16 + i * 76;
        gfx_fillrect(x, 40, x + 64, 200, i);
        gfx_rect(x, 40, x + 64, 200, 3);
    }
    gfx_rect(0, 0, 319, 239, 3);
    for (i = 0; i < 16; i += 4) {
        int j;
        for (j = 0; j < 4; j++) {
            gfx_palette(j, i + j);
            sprintf(buf, "%2d", i + j);
            gfx_text(16 + j * 76 + 24, 210, buf, 3, 0);
        }
        gfx_text(8, 12, "the 16 colours, 4 at a time", 3, 0);
        if (pause_screen())
            return 1;
    }
    return 0;
}

static int lores(void)
{
    int i;

    gfx_init(GFX_LO);
    gfx_palette(0, GFX_DARK_BLUE);
    gfx_palette(1, GFX_YELLOW);
    gfx_palette(2, GFX_RED);
    gfx_palette(3, GFX_WHITE);
    centre(4, "320 x 240, 4 colours", 3, -1);
    for (i = 0; i < 40; i++)
        gfx_hline(10 + i, 150 - i, 30 + i * 4, 1 + i % 3);
    gfx_fillcircle(220, 90, 50, 2);
    gfx_fillcircle(250, 120, 35, 1);
    gfx_circle(220, 90, 60, 3);
    for (i = 0; i < 300; i += 6)
        gfx_line(10 + i, 230, 160, 190, 1 + (i / 6) % 3);
    if (pause_screen())
        return 1;
    return 0;
}

#define BALLS 6

static int bounce(void)
{
    int x[BALLS], y[BALLS], dx[BALLS], dy[BALLS], i, frame;
    long frames = secs ? secs * 30L : -1;

    gfx_init(GFX_LO | GFX_DOUBLE);
    gfx_palette(0, GFX_BLACK);
    gfx_palette(1, GFX_GREEN);
    gfx_palette(2, GFX_MAGENTA);
    gfx_palette(3, GFX_YELLOW);
    for (i = 0; i < BALLS; i++) {
        x[i] = 30 + i * 45;
        y[i] = 30 + (i * 37) % 160;
        dx[i] = (i & 1) ? 3 : -2;
        dy[i] = (i & 2) ? 2 : -3;
    }
    for (frame = 0; frames; frame++) {
        int k = gfx_key();
        if (k == 'q' || k == 'Q' || k == 27)
            return 1;
        if (k >= 0)
            break;
        gfx_cls(0);
        gfx_rect(0, 0, 319, 239, 1);
        gfx_text(8, 226, "double buffered: drawn hidden, flipped in", 3, -1);
        for (i = 0; i < BALLS; i++) {
            x[i] += dx[i];
            y[i] += dy[i];
            if (x[i] < 14 || x[i] > 305) dx[i] = -dx[i];
            if (y[i] < 14 || y[i] > 210) dy[i] = -dy[i];
            gfx_fillcircle(x[i], y[i], 12, 1 + i % 3);
        }
        gfx_flip();
        if (frames > 0)
            frames--;
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 1)
        secs = atoi(argv[1]);
    if (gfx_init(GFX_HI) < 0) {
        fprintf(stderr, "gfxdemo: needs the ICON BIOS\n");
        return 1;
    }
    if (!hires() && !palette16() && !lores())
        bounce();
    gfx_exit();
    return 0;
}
