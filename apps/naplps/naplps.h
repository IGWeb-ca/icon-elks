/*
 * naplps.h - a NAPLPS (Telidon) decoder.
 *
 * NAPLPS, the North American Presentation Level Protocol Syntax (ANSI
 * X3.110-1983 / CSA T500-1983), describes a picture as a stream of drawing
 * instructions: points, lines, arcs, rectangles, polygons, bitmaps and text,
 * with colours, textures and macros. Canada's Telidon videotex service used
 * it, and so did the ICON.
 *
 * This decoder is written from the public description of the standard. It
 * keeps no picture of its own: it turns the stream into horizontal runs of
 * pixels in a palette colour, and the program that uses it draws them.
 *
 *   struct nap n;
 *   nap_init(&n, &my_device, 320, 240);
 *   nap_write(&n, buf, len);      ... as often as data arrives
 *   nap_flush(&n);                at the end: finishes the last instruction
 *
 * The device's span() is called with x0 <= x1, both on screen, and a colour
 * number 0-15; n->pal[] holds the colours (8 bits each of red, green, blue).
 * Colour 0 is nominal black and colour 7 nominal white.
 *
 * The screen given to nap_init is NAPLPS's display area: x 0..1 is the width,
 * y 0..0.75 the height (4:3), so 320 x 240 has square pixels and 640 x 240
 * has pixels twice as tall as they are wide.
 *
 * Supported: the whole PDI set (RESET, DOMAIN, TEXT, TEXTURE, POINT, LINE,
 * ARC (circles, arcs and splines), RECTANGLE, POLYGON, FIELD, INCREMENTAL
 * POINT/LINE/POLY, SET COLOR, SELECT COLOR, WAIT), colour modes 0, 1 and 2,
 * the ASCII, supplementary (accents), mosaic, macro and DRCS sets, 7-bit and
 * 8-bit codes with SI/SO/SS2/SS3 and the ISO 2022 escapes, the C0 and C1
 * controls (cursor, text sizes, reverse video, underline, scroll, REPEAT,
 * macros, DRCS, programmable textures). Not supported: BLINK (palette
 * animation), unprotected fields (user input), proportional spacing (all
 * text is fixed pitch), word wrap.
 */
#ifndef NAPLPS_H
#define NAPLPS_H

#define NAP_COLOURS 16          /* palette entries (4-bit colour numbers) */
#ifndef NAP_BUF
#define NAP_BUF     768         /* data bytes kept for one instruction */
#endif
#ifndef NAP_MAXV
#define NAP_MAXV    320         /* polygon vertices */
#endif
#ifndef NAP_POOL
#define NAP_POOL    4096        /* bytes for macros, DRCS and textures */
#endif

struct nap;

struct nap_dev {
    /* fill pixels x0..x1 of row y (0 = top) with colour c */
    void (*span)(struct nap *n, int x0, int x1, int y, int c);
    /* colour i of n->pal[] changed (may be 0) */
    void (*palette)(struct nap *n, int i);
    /* move rows y0..y1, columns x0..x1, by dy rows (+ = down), filling the
     * uncovered rows with colour c (may be 0: then the decoder does nothing) */
    void (*scroll)(struct nap *n, int x0, int y0, int x1, int y1, int dy, int c);
    /* WAIT: pause for tenths of a second (may be 0) */
    void (*wait)(struct nap *n, int tenths);
    /* BEL (may be 0) */
    void (*bell)(struct nap *n);
};

struct nap_rgb {
    unsigned char r, g, b;
};

struct nap_pt {
    int x, y;
};

struct nap {
    const struct nap_dev *dev;
    void *user;                 /* for the device */
    int w, h;                   /* display area in pixels */
    const unsigned char *font;  /* 8 x 10 font for 20h-7Eh, 10 bytes a character,
                                   bottom line first, bit 0 = left (0: built-in
                                   blocks); set by the program */

    /* code sets */
    unsigned char g[4];         /* the set designated as G0..G3 */
    unsigned char gl, gr;       /* G set invoked into GL and GR */
    signed char ss;             /* single shift pending (2, 3) or -1 */
    unsigned char state;        /* escape sequences and controls with operands */
    unsigned char esc[4];
    unsigned char nesc;
    unsigned char arg;          /* first operand byte of a two-byte control */

    /* the instruction being collected */
    signed char op;             /* PDI opcode 20h-3Fh, or -1 */
    int nbuf;
    int opn;                    /* operands already used (long instructions) */
    unsigned char buf[NAP_BUF];
    /* streaming state of INCREMENTAL POINT/LINE/POLY */
    int inc_bits, inc_n, inc_draw, inc_pend, inc_ok;
    unsigned char inc_c[3], inc_cn[3];
    long inc_dx, inc_dy, inc_pw, inc_ph;

    /* domain */
    unsigned char mvlen, svlen, dim3;
    long pelw, pelh;            /* logical pel, unit coordinates (16.16) */

    /* drawing point and text cursor, unit coordinates (16.16) */
    long px, py;
    long cx, cy;

    /* text */
    unsigned char spacing, path, rot, cursor, link, interrow;
    long fw, fh;                /* character field */
    unsigned char reverse, underline, scroll, wrapped;
    signed char accent;         /* non-spacing accent waiting for its letter */

    /* texture */
    unsigned char fill, outline, ltex;
    long maskw, maskh;

    /* colour */
    unsigned char cmode;        /* 0, 1 or 2 */
    unsigned char fg, bg;       /* colour numbers */
    unsigned char transparent;  /* SET COLOR without a value */
    unsigned used;              /* palette entries set since the palette reset */
    struct nap_rgb pal[NAP_COLOURS];

    /* active field */
    long fx, fy, fwid, fhgt;

    /* REPEAT */
    unsigned char lastset, lastch;

    /* macros, DRCS and textures being defined */
    unsigned char defining;     /* 0, or the C1 code that started it */
    unsigned char defcode;
    unsigned char recesc;
    int defstart;
    unsigned char depth;        /* macro/DRCS nesting */
    unsigned char cancel;

    /* where unit coordinates land: pixels a unit, and the clip size */
    long sxp, syp;
    int cw, ch;
    /* drawing into a 1-bit bitmap (DRCS and texture definitions) */
    unsigned char *bm;

    /* polygon being built */
    int nv;
    struct nap_pt v[NAP_MAXV];
};

void nap_init(struct nap *n, const struct nap_dev *dev, int w, int h);
void nap_reset(struct nap *n);              /* everything back as at nap_init */
void nap_putc(struct nap *n, int c);
void nap_write(struct nap *n, const unsigned char *p, int len);
void nap_flush(struct nap *n);              /* end of the stream */

#endif
