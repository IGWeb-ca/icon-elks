/*
 * gfxdemo - a tour of the ICON's graphics.
 *
 *   gfxdemo [SECONDS]
 *
 * Four screens: 640 x 240 in two colours, the palette's 16 colours,
 * 320 x 240 in four colours, and an animation drawn on the hidden page and
 * flipped in at each frame. On an ICON2 four more come before the
 * animation: 640 x 240 in 16 colours, its 4096-colour palette, 640 x 240
 * in 4 colours and 320 x 240 in 16, and the animation has 16 colours.
 * Any key moves to the next screen (q quits); with SECONDS each screen
 * also moves on by itself.
 */
#include <stdio.h>
#include <string.h>
#include "icon-gfx.h"

static int secs;

static const char *names[16] = {
    "black", "dark red", "dark green", "brown", "dark blue", "violet",
    "turquoise", "grey", "dark grey", "red", "green", "yellow",
    "blue", "magenta", "cyan", "white"
};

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

/* ---- the ICON2's modes -------------------------------------------- */

static int hi16(void)
{
    int i, x;

    if (gfx_init(GFX_HI | GFX_16) < 0)
        return 0;
    gfx_rect(0, 0, 639, 239, GFX_WHITE);
    centre(6, "ICON2: 640 x 240, 16 colours at once", GFX_WHITE, -1);
    for (i = 0; i < 16; i++) {              /* a bar of each */
        x = 8 + i * 39;
        gfx_fillrect(x, 24, x + 35, 110, i);
        gfx_rect(x, 24, x + 35, 110, i ? i : GFX_DARK_GREY);
        gfx_char(x + 10, 114, i < 10 ? '0' + i : 'A' + i - 10, GFX_WHITE, -1);
    }
    for (i = 1; i < 16; i++)                /* rings, a colour each */
        gfx_circle(110, 178, 4 * i, i);
    for (i = 0; i < 15; i++)                /* overlapping discs */
        gfx_fillcircle(240 + i * 22, 175, 26, 15 - i);
    for (i = 0; i < 60; i++)
        gfx_line(580, 135, 520 + i * 2, 225, 1 + i % 15);
    centre(226, "each pixel is 4 bits: 320 bytes a line, 75 KB a page", GFX_GREY, -1);
    return pause_screen();
}

/* hue h (0-95) at full brightness as red, green, blue 0-15 */
static void hue(int h, int *r, int *g, int *b)
{
    int s = h / 16, f = h % 16;
    h = 15 - f;
    switch (s) {
    case 0: *r = 15; *g = f;  *b = 0;  break;
    case 1: *r = h;  *g = 15; *b = 0;  break;
    case 2: *r = 0;  *g = 15; *b = f;  break;
    case 3: *r = 0;  *g = h;  *b = 15; break;
    case 4: *r = f;  *g = 0;  *b = 15; break;
    default: *r = 15; *g = 0; *b = h;  break;
    }
}

static int rgb4096(void)
{
    int i, k, r, g, b, t = 0;
    long frames = secs ? secs * 60L : -1;

    if (gfx_init(GFX_HI | GFX_16) < 0)
        return 0;
    for (i = 1; i < 15; i++) {              /* 14 rings, 14 colour numbers */
        gfx_fillcircle(320, 120, 120 - i * 8, i);
        gfx_fillrect(8 + i * 8, 20, 12 + i * 8, 219, i);
        gfx_fillrect(624 - i * 8, 20, 628 - i * 8, 219, i);
    }
    gfx_text(8, 4, "ICON2: any of 4096 colours in each of the 16 (gfx_rgb)", 15, 0);
    gfx_text(8, 226, "only the palette changes: nothing is redrawn", 15, 0);
    gfx_rgb(15, 15, 15, 15);
    while (frames) {                        /* turn the colour wheel */
        for (i = 1; i < 15; i++) {
            hue((t + i * 7) % 96, &r, &g, &b);
            gfx_rgb(i, r, g, b);
        }
        t = (t + 1) % 96;
        k = gfx_key();
        if (k == 'q' || k == 'Q' || k == 27)
            return 1;
        if (k >= 0)
            break;
        gfx_vsync();
        gfx_vsync();
        if (frames > 0)
            frames = frames > 2 ? frames - 2 : 0;
    }
    return 0;
}

static int hi4(void)
{
    int i;

    if (gfx_init(GFX_HI | GFX_4) < 0)
        return 0;
    gfx_palette(0, GFX_DARK_BLUE);
    gfx_palette(1, GFX_YELLOW);
    gfx_palette(2, GFX_CYAN);
    gfx_palette(3, GFX_WHITE);
    centre(6, "ICON2: 640 x 240, 4 colours", 3, -1);
    for (i = 0; i <= 600; i += 8) {         /* fine lines at full width */
        gfx_line(20 + i, 30, 320, 130, 1 + (i / 8) % 3);
        gfx_line(20 + i, 230, 320, 130, 1 + (i / 8 + 1) % 3);
    }
    gfx_fillcircle(320, 130, 40, 0);
    gfx_circle(320, 130, 40, 3);
    centre(125, "2 bits a pixel", 3, -1);
    return pause_screen();
}

static int lo16(void)
{
    int i, j;
    char buf[2] = "0";

    if (gfx_init(GFX_LO | GFX_16) < 0)
        return 0;
    centre(4, "ICON2: 320 x 240, 16 colours", GFX_WHITE, -1);
    for (j = 0; j < 4; j++)                 /* a 4 x 4 grid of the 16 */
        for (i = 0; i < 4; i++) {
            int c = j * 4 + i, x = 12 + i * 38, y = 24 + j * 50;
            gfx_fillrect(x, y, x + 32, y + 40, c);
            gfx_rect(x, y, x + 32, y + 40, GFX_GREY);
            buf[0] = c < 10 ? '0' + c : 'A' + c - 10;
            gfx_text(x + 12, y + 15, buf, c == GFX_WHITE || c == GFX_YELLOW || c == GFX_CYAN ? 0 : 15, -1);
        }
    for (i = 15; i > 0; i--)
        gfx_fillcircle(245, 125, i * 5, i);
    centre(226, "names: see gfx_palette", GFX_GREY, -1);
    return pause_screen();
}

#define BALLS 12

static int bounce(void)
{
    static const unsigned char bright[BALLS] = { 9, 10, 11, 12, 13, 14, 15, 1, 2, 3, 5, 6 };
    int x[BALLS], y[BALLS], dx[BALLS], dy[BALLS], i, frame, nb = 6, nc = 3;
    long frames = secs ? secs * 30L : -1;

    if (gfx_init(GFX_LO | GFX_16 | GFX_DOUBLE) == 0) {
        nb = BALLS;                         /* ICON2: 16 colours */
        nc = 16;
    } else {
        gfx_init(GFX_LO | GFX_DOUBLE);
        gfx_palette(0, GFX_BLACK);
        gfx_palette(1, GFX_GREEN);
        gfx_palette(2, GFX_MAGENTA);
        gfx_palette(3, GFX_YELLOW);
    }
    for (i = 0; i < nb; i++) {
        x[i] = 30 + (i * 45) % 260;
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
        gfx_rect(0, 0, 319, 239, nc == 3 ? 1 : GFX_GREEN);
        gfx_text(8, 226, "double buffered: drawn hidden, flipped in", nc == 3 ? 3 : GFX_WHITE, -1);
        for (i = 0; i < nb; i++) {
            x[i] += dx[i];
            y[i] += dy[i];
            if (x[i] < 14 || x[i] > 305) dx[i] = -dx[i];
            if (y[i] < 14 || y[i] > 210) dy[i] = -dy[i];
            gfx_fillcircle(x[i], y[i], 12, nc == 3 ? 1 + i % 3 : bright[i]);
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
    if (!hires() && !palette16() && !lores()
        && !hi16() && !rgb4096() && !hi4() && !lo16())
        bounce();
    gfx_exit();
    return 0;
}
