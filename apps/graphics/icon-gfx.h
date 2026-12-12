/*
 * icon-gfx.h - the ICON's graphics from ELKS programs.
 *
 * The ICON has no text mode: its screen is always a bitmap in main memory,
 * 80 bytes a line, 240 lines, in one of two modes:
 *
 *   GFX_HI   640 x 240, 2 colours  (1 bit a pixel; the console uses this)
 *   GFX_LO   320 x 240, 4 colours  (2 bits a pixel, pixels twice as wide)
 *
 * The ICON2 has these and three more, with 160 or 320 bytes a line:
 *
 *   GFX_HI | GFX_4    640 x 240, 4 colours   (2 bits a pixel)
 *   GFX_HI | GFX_16   640 x 240, 16 colours  (4 bits a pixel)
 *   GFX_LO | GFX_16   320 x 240, 16 colours  (4 bits a pixel)
 *
 * On the ICON gfx_init() refuses these (-2) and changes nothing, so a
 * program can try one and fall back. Their pages are too big for the
 * BIOS's, so gfx_init() takes them from ELKS (fmemalloc) and they go back
 * when the program ends; -3 if there isn't the memory.
 *
 * Each colour is one of 16 (GFX_BLACK ... GFX_WHITE below), set with
 * gfx_palette(); in the 16-colour modes colour number i starts as ICON
 * colour i, so GFX_RED etc. can be drawn with directly. On an ICON2 any of
 * 4096 colours can be had with gfx_rgb(). There are two screen pages: page 1 holds the text console
 * and page 2 is free. While a program has the screen the ICON BIOS keeps
 * console text in memory only, so both pages are the program's, and
 * gfx_exit() redraws the console as it was.
 *
 *   gfx_init(mode)              take the screen; mode GFX_HI or GFX_LO, plus
 *                               GFX_DOUBLE to draw on the hidden page
 *                               (gfx_flip() shows it). 0 on success, -1
 *                               without the ICON BIOS. Call again to change
 *                               mode (it clears both pages).
 *   gfx_exit()                  back to the text console (also at exit and
 *                               on Ctrl-C)
 *   gfx_palette(i, colour)      colour number i (0 to gfx_colours-1) shows
 *                               as ICON colour `colour`
 *   gfx_rgb(i, r, g, b)         ... or as red, green, blue 0-15 each (ICON2:
 *                               exactly; ICON: the nearest of its 16)
 *   gfx_cls(c)                  fill the page being drawn with colour c
 *   gfx_pset(x, y, c)           gfx_pget(x, y)
 *   gfx_hline(x0, x1, y, c)     gfx_vline(x, y0, y1, c)
 *   gfx_line(x0, y0, x1, y1, c)
 *   gfx_rect(x0, y0, x1, y1, c) gfx_fillrect(x0, y0, x1, y1, c)
 *   gfx_circle(x, y, r, c)      gfx_fillcircle(x, y, r, c)
 *   gfx_text(x, y, s, fg, bg)   the ROM's 8 x 10 font; bg < 0 leaves the
 *                               background as it is
 *   gfx_bitmap(x, y, w, h, bits, c)   1-bit image, LSB = left, (w+7)/8 bytes
 *                               a row; set bits drawn in colour c
 *   gfx_xor(on)                 1: drawing XORs colour bits (draw twice to undo)
 *   gfx_flip()                  GFX_DOUBLE: show what was drawn, draw on the
 *                               other page
 *   gfx_vsync()                 wait for the start of the next frame (60 Hz)
 *   gfx_mouse(&x, &y)           the trackball: a pointer kept on the screen
 *   gfx_ball(&dx, &dy)          the trackball: raw counts moved since last time
 *   gfx_key()                   a key, or -1 if none waiting; never waits.
 *                               Arrows, ACTION and the trackball keys come
 *                               as GFX_KEY_... codes
 *
 * gfx_w and gfx_h hold the size; gfx_colours the number of colours.
 *
 * The same programs run on an ICON2 (gfx_icon2 is then 1). Its frame buffer
 * has the same layout in the ICON's two modes; the differences are below: the
 * mode and page (F700, F708), the palette (words in each page's header), the
 * frame flag (F7FC), the trackball (counted by the ICON BIOS from the
 * keyboard line) and the font (the ICON BIOS's, as the ICON2 ROM has none).
 * The ICON draws everything in software: this is plain memory writes,
 * so draw big shapes with hline/fillrect, which write a byte at a time.
 */
#ifndef ICON_GFX_H
#define ICON_GFX_H

#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <termios.h>
#include <malloc.h>

#define GFX_HI          0
#define GFX_LO          1
#define GFX_DOUBLE      2
#define GFX_4           4           /* ICON2: 640 x 240 in 4 colours */
#define GFX_16          8           /* ICON2: 16 colours (640 or 320 wide) */

/* The ICON's 16 colours (palette nibble: intensity, blue, green, red) */
#define GFX_BLACK           0
#define GFX_DARK_RED        1
#define GFX_DARK_GREEN      2
#define GFX_BROWN           3   /* dark yellow */
#define GFX_DARK_BLUE       4
#define GFX_VIOLET          5
#define GFX_TURQUOISE       6
#define GFX_GREY            7
#define GFX_DARK_GREY       8
#define GFX_RED             9
#define GFX_GREEN           10
#define GFX_YELLOW          11
#define GFX_BLUE            12
#define GFX_MAGENTA         13  /* bright violet */
#define GFX_CYAN            14  /* bright turquoise */
#define GFX_WHITE           15

/* gfx_key() codes for keys that send escape sequences */
#define GFX_KEY_UP          0x101
#define GFX_KEY_DOWN        0x102
#define GFX_KEY_RIGHT       0x103
#define GFX_KEY_LEFT        0x104
#define GFX_KEY_HOME        0x105
#define GFX_KEY_END         0x106
#define GFX_KEY_HELP        0x110
#define GFX_KEY_ACTION_L    0x111   /* the two ACTION keys */
#define GFX_KEY_ACTION_R    0x112
#define GFX_KEY_BALL_L      0x113   /* the keys beside the trackball */
#define GFX_KEY_BALL_R      0x114

#define GFX_FONT_SEG    0xF800      /* ROM font: 10 bytes a character from 20h, */
#define GFX_FONT_OFF    0x3019      /* bottom line first, LSB = left pixel */
#define GFX_PAGE1_SEG   0x7ABA      /* with the 512 KB memory option */
#define GFX_PAGE2_SEG   0x72BA

typedef unsigned char __far *gfx_ptr;
#define GFX_FN static __attribute__((unused))

GFX_FN int gfx_w = 640, gfx_h = 240, gfx_colours = 2;
GFX_FN int gfx_lo, gfx_double, gfx_xormode, gfx_active, gfx_icon2;
GFX_FN int gfx_bpp = 1;                    /* bits a pixel: 1, 2 or 4 */
GFX_FN unsigned gfx_bpl = 80, gfx_ppl = 5; /* bytes and paragraphs a line */
GFX_FN unsigned char gfx_hwmode;           /* ICON2 F700 bits 0-2 */
GFX_FN unsigned gfx_seg[2] = { GFX_PAGE1_SEG, GFX_PAGE2_SEG };
GFX_FN unsigned gfx_mem[2];                /* pages from fmemalloc (header segment), or 0 */
GFX_FN int gfx_drawpg, gfx_showpg;         /* 0 = page 1, 1 = page 2 */
static gfx_ptr gfx_fb;                     /* the page being drawn */
GFX_FN int gfx_mx, gfx_my;                 /* gfx_mouse() pointer */
GFX_FN unsigned gfx_ball_last[2];
static struct termios gfx_tio;

/* Port values go through 16-bit variables: with a char, ia16-elf-gcc may
 * pick AH for the "a" constraint, while IN and OUT use AL. */
static inline void gfx_out(unsigned port, unsigned short v)
{
    asm volatile ("outb %%al,%%dx" : : "a" (v), "d" (port));
}

static inline unsigned gfx_in(unsigned port)
{
    unsigned short v;
    asm volatile ("inb %%dx,%%al" : "=a" (v) : "d" (port));
    return v & 0xFF;
}

/* INT 10h AH=40h, the ICON BIOS's graphics call. Returns AX; *cx gets CX. */
GFX_FN unsigned gfx_bios(unsigned ax, unsigned *bx, unsigned *cx)
{
    unsigned b = 0, c = 0;
    asm volatile ("push %%es\n\tpush %%bp\n\tint $0x10\n\tpop %%bp\n\tpop %%es"
                  : "+a" (ax), "+b" (b), "+c" (c) : : "dx", "memory", "cc");
    if (bx) *bx = b;
    if (cx) *cx = c;
    return ax;
}

static inline void gfx_outw(unsigned port, unsigned v)
{
    asm volatile ("outw %%ax,%%dx" : : "a" (v), "d" (port));
}

/* INT 10h AX=4005h (ICON2): the trackball's counts, and the BIOS font */
GFX_FN unsigned gfx_bios5(unsigned *dx, gfx_ptr *font)
{
    unsigned ax = 0x4005, b = 0, c = 0, d = 0, es;
    asm volatile ("push %%es\n\tpush %%bp\n\tint $0x10\n\tpop %%bp\n\tmov %%es,%%si\n\tpop %%es"
                  : "+a" (ax), "+b" (b), "+c" (c), "+d" (d), "=S" (es) : : "di", "memory", "cc");
    if (dx) *dx = d;
    if (font) *font = (gfx_ptr) (((unsigned long) es << 16) + b);
    return ax;
}

static inline gfx_ptr gfx_page(int pg)
{
    return (gfx_ptr) ((unsigned long) gfx_seg[pg] << 16);
}

/* line y of the page being drawn: every mode's lines are whole paragraphs,
 * so each line gets a segment of its own and pages may pass 64 KB */
static inline gfx_ptr gfx_row(int y)
{
    return (gfx_ptr) ((unsigned long) (gfx_seg[gfx_drawpg] + (unsigned) y * gfx_ppl) << 16);
}

/* PPI A port B: bits 7..5 = 111 (no Microwire chip selected), bit 2 = mode,
 * bit 0 = which page shows (1 = page 1) */
static unsigned char gfx_portb(void)
{
    return 0xF2 | (gfx_lo ? 0 : 4) | (gfx_showpg == 0 ? 1 : 0);
}

/* ICON colour -> ICON2 palette word (0BGR0h), as the ICON2's own ICON
 * emulator shows them */
static const unsigned short gfx_i2col[16] = {
    0x0000, 0x00A0, 0x0900, 0x0BA0, 0xB000, 0x9090, 0x9900, 0x9990,
    0x3330, 0x00F0, 0x0F00, 0x0FF0, 0xF000, 0xF0F0, 0xFF00, 0xFFF0
};

/* ICON2: palette word w (0BGR0h) for colour number i, in both pages' headers */
GFX_FN void gfx_palword(int i, unsigned w)
{
    i &= gfx_colours - 1;
    ((unsigned short __far *) ((unsigned long) (gfx_seg[0] - 2) << 16))[i] = w;
    ((unsigned short __far *) ((unsigned long) (gfx_seg[1] - 2) << 16))[i] = w;
}

GFX_FN void gfx_palette(int i, int colour)
{
    colour &= 15;
    if (gfx_icon2) {
        gfx_palword(i, gfx_i2col[colour]);
    } else if (gfx_lo) {
        gfx_out(0xF900 + 2 * (i & 3), colour);
    } else if (i & 1) {                     /* 1 bit a pixel: 0 uses F900, 1 uses F906 */
        gfx_out(0xF904, colour);
        gfx_out(0xF906, colour);
    } else {
        gfx_out(0xF900, colour);
        gfx_out(0xF902, colour);
    }
}

/* colour number i as red, green, blue (0-15 each) */
GFX_FN void gfx_rgb(int i, int r, int g, int b)
{
    int c, best = 0, d, e, be = 9999;

    r &= 15; g &= 15; b &= 15;
    if (gfx_icon2) {
        gfx_palword(i, (b << 12) | (g << 8) | (r << 4));
        return;
    }
    for (c = 0; c < 16; c++) {              /* the ICON: its nearest colour */
        d = ((gfx_i2col[c] >> 4) & 15) - r;
        e = d * d * 3;
        d = ((gfx_i2col[c] >> 8) & 15) - g;
        e += d * d * 4;
        d = (gfx_i2col[c] >> 12) - b;
        e += d * d * 2;
        if (e < be) { be = e; best = c; }
    }
    gfx_palette(i, best);
}

/* fill `words` words of segment seg from offset off */
GFX_FN void gfx_fillw(unsigned seg, unsigned off, unsigned words, unsigned short val)
{
    asm volatile ("push %%es\n\tmov %%dx,%%es\n\tcld\n\trep stosw\n\tpop %%es"
                  : "+D" (off), "+c" (words) : "d" (seg), "a" (val) : "memory");
}

/* fill `n` bytes of segment seg from offset off */
static inline void gfx_fillb(unsigned seg, unsigned off, unsigned n, unsigned short val)
{
    asm volatile ("push %%es\n\tmov %%dx,%%es\n\tcld\n\trep stosb\n\tpop %%es"
                  : "+D" (off), "+c" (n) : "d" (seg), "a" (val) : "memory");
}

/* fill a whole page (any size) from segment seg */
GFX_FN void gfx_fillpage(unsigned seg, unsigned short val)
{
    unsigned paras = gfx_ppl * 240, n;

    for (; paras; paras -= n, seg += n) {
        n = paras > 0x800 ? 0x800 : paras;  /* 32 KB at a time */
        gfx_fillw(seg, 0, n * 8, val);
    }
}

/* colour c repeated over a byte */
static inline unsigned char gfx_pattern(int c)
{
    if (gfx_bpp == 4)
        return (c & 15) * 0x11;
    if (gfx_bpp == 2)
        return (c & 3) * 0x55;
    return (c & 1) ? 0xFF : 0;
}

GFX_FN void gfx_cls(int c)
{
    unsigned char p = gfx_pattern(c);
    gfx_fillpage(gfx_seg[gfx_drawpg], p | (p << 8));
}

GFX_FN void gfx_vsync(void)
{
    unsigned n = 0;
    if (gfx_icon2) {                        /* F7FC bit 2: a frame began (reading clears it) */
        gfx_in(0xF7FC);
        while (!(gfx_in(0xF7FC) & 4) && --n)
            ;
        return;
    }
    while ((gfx_in(0xF985) & 0x80) && --n)  /* in the sync pulse: let it end */
        ;
    n = 0;
    while (!(gfx_in(0xF985) & 0x80) && --n)
        ;
}

/* show page gfx_showpg in the current mode */
GFX_FN void gfx_show(void)
{
    if (gfx_icon2) {
        gfx_outw(0xF708, gfx_seg[gfx_showpg] - 2);
        gfx_out(0xF700, 0x20 | gfx_hwmode);      /* picture on, and the mode */
    } else
        gfx_out(0xF983, gfx_portb());
}

GFX_FN void gfx_flip(void)
{
    if (!gfx_double)
        return;
    gfx_showpg = gfx_drawpg;
    gfx_drawpg ^= 1;
    gfx_fb = gfx_page(gfx_drawpg);
    gfx_vsync();
    gfx_show();
}

GFX_FN void gfx_xor(int on)
{
    gfx_xormode = on;
}

/* write colour bits `bits` under mask `m` into byte *p */
static inline void gfx_put(gfx_ptr p, unsigned char m, unsigned char bits)
{
    if (gfx_xormode)
        *p ^= bits & m;
    else
        *p = (*p & ~m) | (bits & m);
}

/* pixels are packed with the leftmost in the low bits, in every mode */
GFX_FN void gfx_pset(int x, int y, int c)
{
    gfx_ptr p;
    int sh;

    if ((unsigned) x >= (unsigned) gfx_w || (unsigned) y >= (unsigned) gfx_h)
        return;
    p = gfx_row(y);
    if (gfx_bpp == 1)
        gfx_put(p + (x >> 3), 1 << (x & 7), (c & 1) ? 0xFF : 0);
    else if (gfx_bpp == 2) {
        sh = (x & 3) * 2;
        gfx_put(p + (x >> 2), 3 << sh, (c & 3) << sh);
    } else {
        sh = (x & 1) * 4;
        gfx_put(p + (x >> 1), 15 << sh, (c & 15) << sh);
    }
}

GFX_FN int gfx_pget(int x, int y)
{
    gfx_ptr p;

    if ((unsigned) x >= (unsigned) gfx_w || (unsigned) y >= (unsigned) gfx_h)
        return 0;
    p = gfx_row(y);
    if (gfx_bpp == 1)
        return (p[x >> 3] >> (x & 7)) & 1;
    if (gfx_bpp == 2)
        return (p[x >> 2] >> ((x & 3) * 2)) & 3;
    return (p[x >> 1] >> ((x & 1) * 4)) & 15;
}

GFX_FN void gfx_hline(int x0, int x1, int y, int c)
{
    int t, ppb = 8 / gfx_bpp;               /* pixels a byte */
    unsigned off, end;
    unsigned char pat = gfx_pattern(c);
    gfx_ptr row;

    if (x0 > x1) { t = x0; x0 = x1; x1 = t; }
    if ((unsigned) y >= (unsigned) gfx_h || x1 < 0 || x0 >= gfx_w)
        return;
    if (x0 < 0) x0 = 0;
    if (x1 >= gfx_w) x1 = gfx_w - 1;
    while (x0 <= x1 && (x0 & (ppb - 1)))    /* up to a byte boundary */
        gfx_pset(x0++, y, c);
    while (x1 >= x0 && ((x1 + 1) & (ppb - 1)))
        gfx_pset(x1--, y, c);
    if (x0 > x1)
        return;
    row = gfx_row(y);
    end = (x1 + 1) / ppb;
    off = x0 / ppb;
    if (gfx_xormode) {
        for (; off < end; off++)
            row[off] ^= pat;
    } else if (off < end)
        gfx_fillb(gfx_seg[gfx_drawpg] + (unsigned) y * gfx_ppl, off, end - off, pat);
}

GFX_FN void gfx_vline(int x, int y0, int y1, int c)
{
    int t;
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; }
    for (; y0 <= y1; y0++)
        gfx_pset(x, y0, c);
}

GFX_FN void gfx_line(int x0, int y0, int x1, int y1, int c)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2;

    for (;;) {
        gfx_pset(x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

GFX_FN void gfx_rect(int x0, int y0, int x1, int y1, int c)
{
    int t;
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; }
    gfx_hline(x0, x1, y0, c);
    if (y1 != y0)
        gfx_hline(x0, x1, y1, c);
    if (y1 - y0 > 1) {
        gfx_vline(x0, y0 + 1, y1 - 1, c);
        if (x1 != x0)
            gfx_vline(x1, y0 + 1, y1 - 1, c);
    }
}

GFX_FN void gfx_fillrect(int x0, int y0, int x1, int y1, int c)
{
    int t;
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; }
    for (; y0 <= y1; y0++)
        gfx_hline(x0, x1, y0, c);
}

GFX_FN void gfx_circle(int xc, int yc, int r, int c)
{
    int x = r, y = 0, err = 1 - r;

    while (x >= y) {
        gfx_pset(xc + x, yc + y, c);
        gfx_pset(xc - x, yc + y, c);
        if (y) {
            gfx_pset(xc + x, yc - y, c);
            gfx_pset(xc - x, yc - y, c);
        }
        if (x != y) {
            gfx_pset(xc + y, yc + x, c);
            gfx_pset(xc + y, yc - x, c);
            if (y) {
                gfx_pset(xc - y, yc + x, c);
                gfx_pset(xc - y, yc - x, c);
            }
        }
        y++;
        if (err < 0)
            err += 2 * y + 1;
        else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

GFX_FN void gfx_fillcircle(int xc, int yc, int r, int c)
{
    int x = r, y;
    long rr = (long) r * r + r;

    for (y = 0; y <= r; y++) {              /* each row once, so XOR works */
        while (x > 0 && (long) x * x + (long) y * y > rr)
            x--;
        gfx_hline(xc - x, xc + x, yc + y, c);
        if (y)
            gfx_hline(xc - x, xc + x, yc - y, c);
    }
}
GFX_FN void gfx_bitmap(int x, int y, int w, int h, const unsigned char *bits, int c)
{
    int i, j, stride = (w + 7) >> 3;

    for (j = 0; j < h; j++, bits += stride)
        for (i = 0; i < w; i++)
            if (bits[i >> 3] & (1 << (i & 7)))
                gfx_pset(x + i, y + j, c);
}

/* the font in the ROM's form: 95 characters from 20h, 10 bytes each,
 * bottom line first. On an ICON2, made from the ICON BIOS's 9-line font. */
GFX_FN void gfx_font(unsigned char *dst)
{
    gfx_ptr f;
    unsigned cx = 0;
    int i, j;

    gfx_bios(0x4001, 0, &cx);
    if (cx == ('2' << 8 | 'I')) {
        gfx_bios5(0, &f);
        for (i = 0; i < 95; i++, dst += 10) {
            dst[0] = 0;                     /* the 10th line, blank */
            for (j = 0; j < 9; j++)
                dst[9 - j] = f[i * 9 + j];
        }
        return;
    }
    f = (gfx_ptr) (((unsigned long) GFX_FONT_SEG << 16) + GFX_FONT_OFF);
    for (i = 0; i < 95 * 10; i++)
        dst[i] = f[i];
}

static unsigned char gfx_fontbuf[95 * 10];
GFX_FN int gfx_font_ok;

/* one character of the font, top-left corner at x,y (8 x 10) */
GFX_FN void gfx_char(int x, int y, int ch, int fg, int bg)
{
    const unsigned char *g;
    int i, j;
    unsigned char row;

    if (ch < 0x20 || ch > 0x7E)
        ch = ' ';
    if (!gfx_font_ok) {
        gfx_font(gfx_fontbuf);
        gfx_font_ok = 1;
    }
    g = gfx_fontbuf + (ch - 0x20) * 10;
    for (j = 0; j < 10; j++) {
        row = g[9 - j];                     /* bottom line first */
        for (i = 0; i < 8; i++) {
            if (row & (1 << i))
                gfx_pset(x + i, y + j, fg);
            else if (bg >= 0)
                gfx_pset(x + i, y + j, bg);
        }
    }
}

GFX_FN void gfx_text(int x, int y, const char *s, int fg, int bg)
{
    for (; *s; s++, x += 8)
        gfx_char(x, y, (unsigned char) *s, fg, bg);
}

/*
 * Trackball. Each axis is a Microwire counter chip (COP452 type) chosen by
 * PPI A port B bits 7..6 (00 Y, 01 X) while bit 5 (enable, active low) is 0.
 * Data in is PC0, the clock PC1 (set through the PPI's bit set/reset
 * register F987), data out is F985 bit 6. An instruction is 6 bits, MSB
 * first, with a leading 1: 26h/27h copy counter A/B to its register, 22h/23h
 * read register A/B (16 bits, MSB first). The position is A - B; it grows
 * to the right and downwards.
 */
GFX_FN void gfx_mw_cmd(unsigned char sel, unsigned char cmd)
{
    int i;
    unsigned char pb = gfx_portb() & 0x1F;

    gfx_out(0xF983, pb | sel | 0x20);       /* an enable pulse frames each instruction */
    gfx_out(0xF983, pb | sel);
    for (i = 5; i >= 0; i--) {
        gfx_out(0xF987, (cmd >> i) & 1);     /* PC0 = data */
        gfx_out(0xF987, 3);                  /* PC1 = clock high */
        gfx_out(0xF987, 2);                  /* clock low */
    }
}

GFX_FN unsigned gfx_mw_read16(void)
{
    unsigned v = 0;
    int i;

    for (i = 0; i < 16; i++) {
        v = (v << 1) | ((gfx_in(0xF985) >> 6) & 1);
        gfx_out(0xF987, 3);
        gfx_out(0xF987, 2);
    }
    return v;
}

GFX_FN unsigned gfx_axis(unsigned char sel)
{
    unsigned a, b;

    gfx_mw_cmd(sel, 0x26);
    gfx_mw_cmd(sel, 0x27);
    gfx_mw_cmd(sel, 0x22);
    a = gfx_mw_read16();
    gfx_mw_cmd(sel, 0x23);
    b = gfx_mw_read16();
    gfx_out(0xF983, gfx_portb());           /* deselect */
    return a - b;
}

GFX_FN void gfx_ball(int *dx, int *dy)
{
    unsigned x, y;

    if (gfx_icon2)
        x = gfx_bios5(&y, 0);
    else {
        x = gfx_axis(0x40);
        y = gfx_axis(0x00);
    }

    *dx = (int) (x - gfx_ball_last[0]);
    *dy = (int) (y - gfx_ball_last[1]);
    gfx_ball_last[0] = x;
    gfx_ball_last[1] = y;
}

GFX_FN void gfx_mouse(int *x, int *y)
{
    int dx, dy;

    gfx_ball(&dx, &dy);
    gfx_mx += gfx_w == 320 ? dx / 2 : dx;
    gfx_my += dy;
    if (gfx_mx < 0) gfx_mx = 0;
    if (gfx_mx >= gfx_w) gfx_mx = gfx_w - 1;
    if (gfx_my < 0) gfx_my = 0;
    if (gfx_my >= gfx_h) gfx_my = gfx_h - 1;
    *x = gfx_mx;
    *y = gfx_my;
}

GFX_FN int gfx_getc(void)
{
    unsigned char ch;
    return read(0, &ch, 1) == 1 ? ch : -1;
}

GFX_FN int gfx_key(void)
{
    int c = gfx_getc(), n, tries;
    char seq[6];

    if (c != 27)
        return c;
    for (n = 0, tries = 0; n < 5 && tries < 5; ) {    /* the rest of an escape sequence */
        c = gfx_getc();
        if (c < 0) { usleep(10000); tries++; continue; }
        seq[n++] = c;
        if (n >= 2 && seq[0] == '[' && ((seq[n - 1] >= 'A' && seq[n - 1] <= 'Z') || seq[n - 1] == '~'))
            break;
    }
    if (n < 2 || seq[0] != '[')
        return 27;
    switch (seq[1]) {
    case 'A': return GFX_KEY_UP;
    case 'B': return GFX_KEY_DOWN;
    case 'C': return GFX_KEY_RIGHT;
    case 'D': return GFX_KEY_LEFT;
    case 'H': return GFX_KEY_HOME;
    case 'F': return GFX_KEY_END;
    }
    if (n >= 4 && seq[3] == '~') {
        switch ((seq[1] - '0') * 10 + seq[2] - '0') {
        case 28: return GFX_KEY_HELP;
        case 31: return GFX_KEY_ACTION_L;
        case 32: return GFX_KEY_ACTION_R;
        case 33: return GFX_KEY_BALL_L;
        case 34: return GFX_KEY_BALL_R;
        }
    }
    return 27;
}

/* the ICON2 pages taken from ELKS go back (the screen must not show them) */
GFX_FN void gfx_freemem(void)
{
    int i;
    for (i = 0; i < 2; i++)
        if (gfx_mem[i]) {
            _fmemfree(gfx_mem[i]);
            gfx_mem[i] = 0;
        }
}

GFX_FN void gfx_exit(void)
{
    if (!gfx_active)
        return;
    gfx_active = 0;
    gfx_bios(0x4000, 0, 0);                 /* text console back, redrawn */
    gfx_freemem();
    tcsetattr(0, TCSANOW, &gfx_tio);
}

GFX_FN void gfx_on_signal(int sig)
{
    (void) sig;
    gfx_exit();
    _exit(1);
}

GFX_FN int gfx_init(int mode)
{
    unsigned bx, cx, ax, seg[2], bpl, i2;
    struct termios t;
    int i, lo, bpp, hw;
    static const unsigned char lo_pal[4] = { GFX_BLACK, GFX_CYAN, GFX_MAGENTA, GFX_WHITE };

    ax = gfx_bios(0x4001, &bx, &cx);
    i2 = cx == ('2' << 8 | 'I');            /* NASM's 'I2' */
    if (cx != ('C' << 8 | 'I') && !i2)      /* 'IC'; anything else: no graphics */
        return -1;
    lo = mode & GFX_LO;
    if (mode & GFX_16) {                    /* ICON2 modes 5 and 2 */
        bpp = 4; hw = lo ? 5 : 2; bpl = lo ? 160 : 320;
    } else if ((mode & GFX_4) && !lo) {     /* mode 1 */
        bpp = 2; hw = 1; bpl = 160;
    } else if (lo) {                        /* the ICON's two: modes 4 and 0 */
        bpp = 2; hw = 4; bpl = 80;
    } else {
        bpp = 1; hw = 0; bpl = 80;
    }
    if (bpl > 80 && !i2)
        return -2;                          /* not on the ICON */

    if (gfx_active && gfx_icon2)            /* off the old pages before they go */
        gfx_out(0xF700, 0);
    gfx_freemem();
    seg[0] = ax;
    seg[1] = bx;
    if (bpl > 80) {                         /* the BIOS's pages are too small */
        for (i = 0; i < ((mode & GFX_DOUBLE) ? 2 : 1); i++) {
            unsigned short s;
            if (_fmemalloc(2 + bpl / 16 * 240, &s) != 0) {   /* 32-byte palette header first */
                gfx_freemem();
                gfx_exit();                 /* the old pages may be gone: text back */
                return -3;
            }
            gfx_mem[i] = s;
            seg[i] = s + 2;
        }
        if (!(mode & GFX_DOUBLE))
            seg[1] = seg[0];
    }
    gfx_icon2 = i2;
    gfx_seg[0] = seg[0];
    gfx_seg[1] = seg[1];
    gfx_bpp = bpp;
    gfx_bpl = bpl;
    gfx_ppl = bpl / 16;
    gfx_hwmode = hw;
    gfx_lo = lo;
    gfx_double = (mode & GFX_DOUBLE) != 0;
    gfx_w = lo ? 320 : 640;
    gfx_h = 240;
    gfx_colours = 1 << bpp;
    gfx_showpg = 1;                         /* page 2 first */
    gfx_drawpg = gfx_double ? 0 : 1;
    gfx_fb = gfx_page(gfx_drawpg);
    gfx_xormode = 0;
    gfx_mx = gfx_w / 2;
    gfx_my = gfx_h / 2;

    if (!gfx_active) {                      /* first call: take the screen and keyboard */
        static int registered;
        tcgetattr(0, &gfx_tio);
        t = gfx_tio;
        t.c_lflag &= ~(ICANON | ECHO);
        t.c_iflag &= ~ICRNL;
        t.c_cc[VMIN] = 0;
        t.c_cc[VTIME] = 0;
        tcsetattr(0, TCSANOW, &t);
        gfx_bios(0x4002, 0, 0);
        gfx_active = 1;
        if (!registered) {
            registered = 1;
            atexit(gfx_exit);
            signal(SIGINT, gfx_on_signal);
            signal(SIGTERM, gfx_on_signal);
            signal(SIGHUP, gfx_on_signal);
        }
    }

    gfx_fillpage(gfx_seg[0], 0);
    gfx_fillpage(gfx_seg[1], 0);
    if (gfx_colours == 16)
        for (i = 0; i < 16; i++)
            gfx_palette(i, i);
    else if (gfx_colours == 4)
        for (i = 0; i < 4; i++)
            gfx_palette(i, lo_pal[i]);
    else {
        gfx_palette(0, GFX_BLACK);
        gfx_palette(1, GFX_WHITE);
    }
    gfx_vsync();
    gfx_show();
    gfx_ball(&i, &i);                       /* start the trackball from here */
    return 0;
}

#endif
