/*
 * icon-gfx.h - the ICON's graphics from ELKS programs.
 *
 * The ICON has no text mode: its screen is always a bitmap in main memory,
 * 80 bytes a line, 240 lines, in one of two modes:
 *
 *   GFX_HI   640 x 240, 2 colours  (1 bit a pixel; the console uses this)
 *   GFX_LO   320 x 240, 4 colours  (2 bits a pixel, pixels twice as wide)
 *
 * Each colour is one of 16 (GFX_BLACK ... GFX_WHITE below), set with
 * gfx_palette(). There are two screen pages: page 1 holds the text console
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
 *   gfx_palette(i, colour)      colour number i (0-1 or 0-3) shows as colour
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
 * The ICON draws everything in software: this is plain memory writes,
 * so draw big shapes with hline/fillrect, which write a byte at a time.
 */
#ifndef ICON_GFX_H
#define ICON_GFX_H

#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <termios.h>

#define GFX_HI          0
#define GFX_LO          1
#define GFX_DOUBLE      2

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
GFX_FN int gfx_lo, gfx_double, gfx_xormode, gfx_active;
GFX_FN unsigned gfx_seg[2] = { GFX_PAGE1_SEG, GFX_PAGE2_SEG };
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

static inline gfx_ptr gfx_page(int pg)
{
    return (gfx_ptr) ((unsigned long) gfx_seg[pg] << 16);
}

/* PPI A port B: bits 7..5 = 111 (no Microwire chip selected), bit 2 = mode,
 * bit 0 = which page shows (1 = page 1) */
static unsigned char gfx_portb(void)
{
    return 0xF2 | (gfx_lo ? 0 : 4) | (gfx_showpg == 0 ? 1 : 0);
}

GFX_FN void gfx_palette(int i, int colour)
{
    colour &= 15;
    if (gfx_lo) {
        gfx_out(0xF900 + 2 * (i & 3), colour);
    } else if (i & 1) {                     /* 1 bit a pixel: 0 uses F900, 1 uses F906 */
        gfx_out(0xF904, colour);
        gfx_out(0xF906, colour);
    } else {
        gfx_out(0xF900, colour);
        gfx_out(0xF902, colour);
    }
}

/* fill `words` words of segment seg from offset off */
GFX_FN void gfx_fillw(unsigned seg, unsigned off, unsigned words, unsigned short val)
{
    asm volatile ("push %%es\n\tmov %%dx,%%es\n\tcld\n\trep stosw\n\tpop %%es"
                  : "+D" (off), "+c" (words) : "d" (seg), "a" (val) : "memory");
}

/* colour c repeated over a byte */
static inline unsigned char gfx_pattern(int c)
{
    if (gfx_lo)
        return (c & 3) * 0x55;
    return (c & 1) ? 0xFF : 0;
}

GFX_FN void gfx_cls(int c)
{
    unsigned char p = gfx_pattern(c);
    gfx_fillw(gfx_seg[gfx_drawpg], 0, 19200 / 2, p | (p << 8));
}

GFX_FN void gfx_vsync(void)
{
    unsigned n = 0;
    while ((gfx_in(0xF985) & 0x80) && --n)  /* in the sync pulse: let it end */
        ;
    n = 0;
    while (!(gfx_in(0xF985) & 0x80) && --n)
        ;
}

GFX_FN void gfx_flip(void)
{
    if (!gfx_double)
        return;
    gfx_showpg = gfx_drawpg;
    gfx_drawpg ^= 1;
    gfx_fb = gfx_page(gfx_drawpg);
    gfx_vsync();
    gfx_out(0xF983, gfx_portb());
}

GFX_FN void gfx_xor(int on)
{
    gfx_xormode = on;
}

/* write colour bits `bits` under mask `m` into byte p[off] */
static inline void gfx_put(unsigned off, unsigned char m, unsigned char bits)
{
    if (gfx_xormode)
        gfx_fb[off] ^= bits & m;
    else
        gfx_fb[off] = (gfx_fb[off] & ~m) | (bits & m);
}

GFX_FN void gfx_pset(int x, int y, int c)
{
    unsigned off;

    if ((unsigned) x >= (unsigned) gfx_w || (unsigned) y >= (unsigned) gfx_h)
        return;
    off = (y << 6) + (y << 4);
    if (gfx_lo)
        gfx_put(off + (x >> 2), 3 << ((x & 3) * 2), (c & 3) << ((x & 3) * 2));
    else
        gfx_put(off + (x >> 3), 1 << (x & 7), (c & 1) ? 0xFF : 0);
}

GFX_FN int gfx_pget(int x, int y)
{
    unsigned off;

    if ((unsigned) x >= (unsigned) gfx_w || (unsigned) y >= (unsigned) gfx_h)
        return 0;
    off = (y << 6) + (y << 4);
    if (gfx_lo)
        return (gfx_fb[off + (x >> 2)] >> ((x & 3) * 2)) & 3;
    return (gfx_fb[off + (x >> 3)] >> (x & 7)) & 1;
}

GFX_FN void gfx_hline(int x0, int x1, int y, int c)
{
    int t, ppb = gfx_lo ? 4 : 8;            /* pixels a byte */
    unsigned off, end;
    unsigned char pat = gfx_pattern(c);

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
    off = (y << 6) + (y << 4);
    end = off + (x1 + 1) / ppb;
    off += x0 / ppb;
    if (gfx_xormode) {
        for (; off < end; off++)
            gfx_fb[off] ^= pat;
    } else {
        for (; off < end; off++)
            gfx_fb[off] = pat;
    }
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

/* one character from the ROM font, top-left corner at x,y (8 x 10) */
GFX_FN void gfx_char(int x, int y, int ch, int fg, int bg)
{
    gfx_ptr g;
    int i, j;
    unsigned char row;

    if (ch < 0x20 || ch > 0x7E)
        ch = ' ';
    g = (gfx_ptr) (((unsigned long) GFX_FONT_SEG << 16) + GFX_FONT_OFF + (ch - 0x20) * 10);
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
    unsigned x = gfx_axis(0x40), y = gfx_axis(0x00);

    *dx = (int) (x - gfx_ball_last[0]);
    *dy = (int) (y - gfx_ball_last[1]);
    gfx_ball_last[0] = x;
    gfx_ball_last[1] = y;
}

GFX_FN void gfx_mouse(int *x, int *y)
{
    int dx, dy;

    gfx_ball(&dx, &dy);
    gfx_mx += gfx_lo ? dx / 2 : dx;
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

GFX_FN void gfx_exit(void)
{
    if (!gfx_active)
        return;
    gfx_active = 0;
    gfx_bios(0x4000, 0, 0);                 /* text console back, redrawn */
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
    unsigned bx, cx, ax;
    struct termios t;
    int i;
    static const unsigned char lo_pal[4] = { GFX_BLACK, GFX_CYAN, GFX_MAGENTA, GFX_WHITE };

    ax = gfx_bios(0x4001, &bx, &cx);
    if (cx != ('C' << 8 | 'I'))             /* NASM's 'IC'; anything else: no graphics */
        return -1;
    gfx_seg[0] = ax;
    gfx_seg[1] = bx;
    gfx_lo = mode & GFX_LO;
    gfx_double = (mode & GFX_DOUBLE) != 0;
    gfx_w = gfx_lo ? 320 : 640;
    gfx_h = 240;
    gfx_colours = gfx_lo ? 4 : 2;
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

    gfx_fillw(gfx_seg[0], 0, 19200 / 2, 0);
    gfx_fillw(gfx_seg[1], 0, 19200 / 2, 0);
    if (gfx_lo)
        for (i = 0; i < 4; i++)
            gfx_palette(i, lo_pal[i]);
    else {
        gfx_palette(0, GFX_BLACK);
        gfx_palette(1, GFX_WHITE);
    }
    gfx_vsync();
    gfx_out(0xF983, gfx_portb());
    gfx_ball(&i, &i);                       /* start the trackball from here */
    return 0;
}

#endif
