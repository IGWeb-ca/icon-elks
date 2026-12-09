/*
 * naplps.c - a NAPLPS (Telidon) decoder. See naplps.h.
 *
 * Written from the public description of ANSI X3.110-1983 / CSA T500-1983.
 * Coordinates are kept as 16.16 fixed point fractions of the unit screen
 * (1.0 = 65536); the display area is x 0..1, y 0..0.75, origin bottom left.
 * Pixel rows count from the top.
 */
#include <string.h>
#include "naplps.h"
#include "napfont.h"

#define ONE     65536L
#define DISPH   (3 * ONE / 4)           /* top of the display area */

enum { S_ASCII, S_PDI, S_SUPP, S_MOSAIC, S_MACRO, S_DRCS, S_NONE };
enum { ST_NORMAL, ST_ESC, ST_APS1, ST_APS2, ST_NSR1, ST_NSR2, ST_REPEAT, ST_DEFCODE };

/* C1 codes (8-bit form) */
#define DEF_MACRO   0x80
#define DEFP_MACRO  0x81
#define DEFT_MACRO  0x82
#define DEF_DRCS    0x83
#define DEF_TEXTURE 0x84
#define END         0x85

/* Macros, DRCS characters and programmable textures are kept as the bytes
 * that define them, in one pool shared by all decoders. */
#define SLOT_MACRO  0
#define SLOT_DRCS   96
#define SLOT_TEX    192
#define SLOTS       196
static unsigned char pool[NAP_POOL];
static unsigned short slot_off[SLOTS], slot_len[SLOTS];
static unsigned pool_top, pool_gen;

/* the four programmable fill masks, drawn when they are defined */
#define MASKMAX 32
static unsigned char mask_bm[4][MASKMAX * MASKMAX / 8];
static int mask_w[4], mask_h[4];

/* a DRCS character is drawn into this bitmap each time it is shown */
#define CELLMAX 48
static unsigned char cell_bm[CELLMAX * CELLMAX / 8];
static struct nap saved;                /* state around a DRCS/texture drawing */
static int rendering;

/* polygon fill scratch */
static int xs[NAP_MAXV];

static void process(struct nap *n, int c);
static void pdi_end(struct nap *n);
static void c1(struct nap *n, int c);

/* ------------------------------------------------------------------ */
/* coordinates                                                         */

static long clampu(long u)
{
    if (u > 8 * ONE) return 8 * ONE;
    if (u < -8 * ONE) return -8 * ONE;
    return u;
}

static int PX(struct nap *n, long ux)
{
    return (int) ((clampu(ux) * n->sxp) >> 16);
}

static int PY(struct nap *n, long uy)
{
    return n->ch - 1 - (int) ((clampu(uy) * n->syp) >> 16);
}

static long labs_(long v)
{
    return v < 0 ? -v : v;
}

/* pixel size of a length along x / y, at least 1 */
static int pixw(struct nap *n, long u)
{
    long p = (labs_(clampu(u)) * n->sxp + ONE - 1) >> 16;
    return p < 1 ? 1 : (int) p;
}

static int pixh(struct nap *n, long u)
{
    long p = (labs_(clampu(u)) * n->syp + ONE - 1) >> 16;
    return p < 1 ? 1 : (int) p;
}

/* multi-value operand: len bytes of 6 bits; *x, *y in 16.16 */
static void mv_xy(struct nap *n, const unsigned char *b, int len, long *x, long *y)
{
    long vx = 0, vy = 0;
    int i, bits, sh;

    for (i = 0; i < len; i++) {
        unsigned v = b[i] & 0x3F;
        if (n->dim3) {
            vx = (vx << 2) | ((v >> 4) & 3);
            vy = (vy << 2) | ((v >> 2) & 3);
        } else {
            vx = (vx << 3) | ((v >> 3) & 7);
            vy = (vy << 3) | (v & 7);
        }
    }
    bits = len * (n->dim3 ? 2 : 3);
    if (vx & (1L << (bits - 1))) vx -= 1L << bits;
    if (vy & (1L << (bits - 1))) vy -= 1L << bits;
    sh = 17 - bits;                     /* value / 2^(bits-1), to 16 fraction bits */
    if (sh >= 0) { vx <<= sh; vy <<= sh; }
    else { vx >>= -sh; vy >>= -sh; }
    *x = vx;
    *y = vy;
}

/* bits of one colour channel to 0..255 */
static unsigned char chan8(unsigned long v, int bits)
{
    if (bits <= 0) return 0;
    if (bits >= 8) return (unsigned char) (v >> (bits - 8));
    return (unsigned char) (v * 255 / ((1UL << bits) - 1));
}

/* multi-value colour operand: bits 6..1 of each byte are G R B G R B */
static void mv_rgb(const unsigned char *b, int len, struct nap_rgb *c)
{
    unsigned long r = 0, g = 0, bl = 0;
    int i;

    if (len > 4) len = 4;               /* 8 bits a channel is plenty */
    for (i = 0; i < len; i++) {
        unsigned v = b[i] & 0x3F;
        g = (g << 2) | ((v >> 4) & 2) | ((v >> 2) & 1);
        r = (r << 2) | ((v >> 3) & 2) | ((v >> 1) & 1);
        bl = (bl << 2) | ((v >> 2) & 2) | (v & 1);
    }
    c->r = chan8(r, 2 * len);
    c->g = chan8(g, 2 * len);
    c->b = chan8(bl, 2 * len);
}

/* single-value operand as a colour number: its top 4 bits */
static int sv_index(struct nap *n, const unsigned char *b)
{
    unsigned long v = 0;
    int i;
    for (i = 0; i < n->svlen; i++)
        v = (v << 6) | (b[i] & 0x3F);
    return (int) (v >> (6 * n->svlen - 4)) & 15;
}

/* operand k of the instruction, padded with zeros if cut short */
static const unsigned char *operand(struct nap *n, int start, int len)
{
    static unsigned char tmp[8];
    int i;
    for (i = 0; i < len; i++)
        tmp[i] = start + i < n->nbuf ? n->buf[start + i] : 0;
    return tmp;
}

/* ------------------------------------------------------------------ */
/* pixels                                                              */

static void put_span(struct nap *n, int x0, int x1, int y, int c)
{
    if (c < 0 || y < 0 || y >= n->ch)
        return;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (x1 < 0 || x0 >= n->cw)
        return;
    if (x0 < 0) x0 = 0;
    if (x1 >= n->cw) x1 = n->cw - 1;
    if (n->bm) {                        /* 1-bit bitmap: anything but black sets */
        unsigned char *row = n->bm + y * ((n->cw + 7) >> 3);
        for (; x0 <= x1; x0++) {
            if (c) row[x0 >> 3] |= 1 << (x0 & 7);
            else row[x0 >> 3] &= ~(1 << (x0 & 7));
        }
        return;
    }
    n->dev->span(n, x0, x1, y, c);
}

static int fgc(struct nap *n)
{
    return n->transparent ? -1 : n->fg;
}

static int bgc(struct nap *n)
{
    return n->cmode == 2 ? n->bg : -1;
}

/* the logical pel at pixel x,y */
static void pel_rect(struct nap *n, int *x0, int *x1, int *y0, int *y1)
{
    int pw = pixw(n, n->pelw), ph = pixh(n, n->pelh);
    if (n->pelw >= 0) { *x0 = 0; *x1 = pw - 1; } else { *x0 = 1 - pw; *x1 = 0; }
    if (n->pelh >= 0) { *y0 = 1 - ph; *y1 = 0; } else { *y0 = 0; *y1 = ph - 1; }
}

static void pel_at(struct nap *n, int x, int y, int c)
{
    int a, b, d, e;
    pel_rect(n, &a, &b, &d, &e);
    for (; d <= e; d++)
        put_span(n, x + a, x + b, y + d, c);
}

static void fill_screen(struct nap *n, int c)
{
    int y;
    for (y = 0; y < n->ch; y++)
        put_span(n, 0, n->cw - 1, y, c);
}

/* ------------------------------------------------------------------ */
/* lines                                                               */

/* line texture: is step k (in pel lengths) drawn? */
static int tex_on(int ltex, int k)
{
    switch (ltex) {
    case 1: return !(k & 1);                    /* dotted */
    case 2: return (k & 3) != 3;                /* dashed: 3 on, 1 off */
    case 3: k %= 6; return k == 0 || (k >= 2 && k <= 4);   /* dot-dash */
    }
    return 1;
}

static void line_px(struct nap *n, int x0, int y0, int x1, int y1, int c, int textured)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y1 - y0 : y0 - y1, sy = y0 < y1 ? 1 : -1;
    int err = dx - dy, e2, k = 0, unit, ltex = textured ? n->ltex : 0;
    int pa, pb, pd, pe, one, b = bgc(n), cc;

    if (c < 0)
        return;
    if (ltex && ((n->pelw == 0 && dx) || (n->pelh == 0 && dy)))
        ltex = 0;                       /* a zero pel makes lines solid */
    pel_rect(n, &pa, &pb, &pd, &pe);
    one = pa == 0 && pb == 0 && pd == 0 && pe == 0;
    if (!ltex && y0 == y1) {            /* horizontal: whole spans */
        int lo = x0 < x1 ? x0 : x1, hi = x0 < x1 ? x1 : x0, d;
        for (d = pd; d <= pe; d++)
            put_span(n, lo + pa, hi + pb, y0 + d, c);
        return;
    }
    unit = dx >= dy ? pb - pa + 1 : pe - pd + 1;
    for (;;) {
        int last = x0 == x1 && y0 == y1;
        cc = (k == 0 || last || tex_on(ltex, k / unit)) ? c : b;
        if (cc >= 0) {
            if (one) put_span(n, x0, x0, y0, cc);
            else pel_at(n, x0, y0, cc);
        }
        if (last)
            break;
        e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
        k++;
    }
}

static void line_u(struct nap *n, long ax, long ay, long bx, long by, int c)
{
    line_px(n, PX(n, ax), PY(n, ay), PX(n, bx), PY(n, by), c, 1);
}

/* ------------------------------------------------------------------ */
/* filled areas                                                        */

static int mask_bit(int m, int x, int y)
{
    int w = mask_w[m], h = mask_h[m];
    x %= w; if (x < 0) x += w;
    y %= h; if (y < 0) y += h;
    return (mask_bm[m][y * ((w + 7) >> 3) + (x >> 3)] >> (x & 7)) & 1;
}

/* one row of a filled area in the current fill pattern */
static void fill_span(struct nap *n, int x0, int x1, int y)
{
    int c = fgc(n), b = bgc(n), pw, ph, yy, x, on, run;

    if (x0 > x1) { x = x0; x0 = x1; x1 = x; }
    if (n->fill == 0) {
        put_span(n, x0, x1, y, c);
        return;
    }
    pw = pixw(n, n->pelw);
    ph = pixh(n, n->pelh);
    yy = n->ch - 1 - y;                 /* patterns line up with the screen origin */
    if (n->fill <= 3) {
        int rowon = (n->fill & 2) && !((yy / ph) & 1);
        if (rowon || !(n->fill & 1)) {  /* the whole row is one colour */
            put_span(n, x0, x1, y, rowon ? c : b);
            return;
        }
        for (x = x0; x <= x1; x = run + 1) {    /* vertical hatching */
            on = !((x / pw) & 1);
            run = (x / pw + 1) * pw - 1;
            if (run > x1) run = x1;
            put_span(n, x, run, y, on ? c : b);
        }
        return;
    }
    if (!mask_w[n->fill - 4]) {         /* undefined mask: background only */
        put_span(n, x0, x1, y, b);
        return;
    }
    for (x = x0; x <= x1; x = run + 1) {
        on = mask_bit(n->fill - 4, x, yy);
        for (run = x; run < x1 && mask_bit(n->fill - 4, run + 1, yy) == on; run++)
            ;
        put_span(n, x, run, y, on ? c : b);
    }
}

static void isort(int *a, int k)
{
    int i, j, t;
    for (i = 1; i < k; i++) {
        t = a[i];
        for (j = i; j > 0 && a[j - 1] > t; j--)
            a[j] = a[j - 1];
        a[j] = t;
    }
}

/* even-odd fill of a polygon given in pixels */
static void fill_poly_px(struct nap *n, const struct nap_pt *p, int cnt)
{
    int ymin, ymax, y, i, k;

    if (cnt < 2 || (fgc(n) < 0 && bgc(n) < 0))
        return;
    ymin = ymax = p[0].y;
    for (i = 1; i < cnt; i++) {
        if (p[i].y < ymin) ymin = p[i].y;
        if (p[i].y > ymax) ymax = p[i].y;
    }
    if (ymin < 0) ymin = 0;
    if (ymax >= n->ch) ymax = n->ch - 1;
    for (y = ymin; y <= ymax; y++) {
        k = 0;
        for (i = 0; i < cnt && k < NAP_MAXV; i++) {
            const struct nap_pt *a = &p[i], *b = &p[i + 1 < cnt ? i + 1 : 0];
            if (a->y == b->y)
                continue;
            if (a->y > b->y) { const struct nap_pt *t = a; a = b; b = t; }
            if (y < a->y || y >= b->y)
                continue;
            xs[k++] = a->x + (int) (((long) (y - a->y) * (b->x - a->x) * 2 + (b->y - a->y))
                                    / (2L * (b->y - a->y)));
        }
        isort(xs, k);
        for (i = 0; i + 1 < k; i += 2)
            fill_span(n, xs[i], xs[i + 1], y);
    }
}

static void outline_px(struct nap *n, const struct nap_pt *p, int cnt, int closed, int c, int textured)
{
    int i;
    for (i = 0; i + 1 < cnt; i++)
        line_px(n, p[i].x, p[i].y, p[i + 1].x, p[i + 1].y, c, textured);
    if (closed && cnt > 2)
        line_px(n, p[cnt - 1].x, p[cnt - 1].y, p[0].x, p[0].y, c, textured);
    if (cnt == 1)
        line_px(n, p[0].x, p[0].y, p[0].x, p[0].y, c, 0);
}

/* a filled shape: the area, its edges in the fill colour if the fill is
 * solid, and the outline if TEXTURE asked for one */
static void filled(struct nap *n, const struct nap_pt *p, int cnt, int curve_only)
{
    fill_poly_px(n, p, cnt);
    if (n->fill == 0)
        outline_px(n, p, cnt, 1, fgc(n), 0);
    if (n->outline)
        outline_px(n, p, cnt, !curve_only, n->cmode == 2 ? n->bg : 0, 0);
}

/* ------------------------------------------------------------------ */
/* arcs: points in "fine" units (unit >> 4, 1.0 = 4096)                 */

static long isqrt_(long v)
{
    long r = 0, b = 1L << 30;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return r;
}

static void add_pt(struct nap *n, long fx, long fy)
{
    if (n->nv >= NAP_MAXV)
        return;
    n->v[n->nv].x = PX(n, fx << 4);
    n->v[n->nv].y = PY(n, fy << 4);
    if (n->nv && n->v[n->nv].x == n->v[n->nv - 1].x && n->v[n->nv].y == n->v[n->nv - 1].y)
        return;
    n->nv++;
}

/* append the arc from s through m to e (fine units) to n->v; s itself
 * is added first. e == s, or full: a circle with diameter s-m. */
static void arc_pts(struct nap *n, long sx, long sy, long mx, long my, long ex, long ey, int full)
{
    long long ax, ay, bx, by, d, a2, b2;
    long cx, cy, vx, vy, ux, uy, r, prev, cr, dt, lim, ex_, ey_;
    int k, dir, steps;

    add_pt(n, sx, sy);
    if (full || (sx == ex && sy == ey)) {
        cx = (sx + mx) / 2;
        cy = (sy + my) / 2;
        dir = 1;
        full = 1;
    } else {
        ax = mx - sx; ay = my - sy;
        bx = ex - sx; by = ey - sy;
        d = 2 * (ax * by - ay * bx);
        if (d == 0) {                   /* in a line */
            add_pt(n, ex, ey);
            return;
        }
        a2 = ax * ax + ay * ay;
        b2 = bx * bx + by * by;
        cx = sx + (long) ((by * a2 - ay * b2) / d);
        cy = sy + (long) ((ax * b2 - bx * a2) / d);
        dir = (mx - sx) * (long long) (ey - my) - (my - sy) * (long long) (ex - mx) > 0 ? 1 : -1;
    }
    ux = sx - cx; uy = sy - cy;
    r = isqrt_(ux * ux + uy * uy);
    if (r == 0) {
        add_pt(n, ex, ey);
        return;
    }
    for (k = 2; k < 5 && (r >> k) > 16; k++)
        ;
    ex_ = full ? ux : ex - cx;
    ey_ = full ? uy : ey - cy;
    vx = ux << 8; vy = uy << 8;
    prev = dir * (ux * ey_ - uy * ex_);
    lim = 7L << k;                      /* a little over a whole turn */
    for (steps = 0; steps < lim; steps++) {
        if (dir > 0) { vx -= vy >> k; vy += vx >> k; }
        else { vx += vy >> k; vy -= vx >> k; }
        ux = vx >> 8; uy = vy >> 8;
        cr = dir * (ux * ey_ - uy * ex_);
        dt = ux * ex_ + uy * ey_;
        if (prev > 0 && cr <= 0 && dt > 0)
            break;
        prev = cr;
        add_pt(n, cx + ux, cy + uy);
    }
    add_pt(n, full ? sx : ex, full ? sy : ey);
}

/* Catmull-Rom spline through the fine points p[0..k-1] into n->v */
static void spline_pts(struct nap *n, const long *px, const long *py, int k)
{
    int i, s;
    for (i = 0; i + 1 < k; i++) {
        long x0 = px[i > 0 ? i - 1 : 0], y0 = py[i > 0 ? i - 1 : 0];
        long x1 = px[i], y1 = py[i], x2 = px[i + 1], y2 = py[i + 1];
        long x3 = px[i + 2 < k ? i + 2 : k - 1], y3 = py[i + 2 < k ? i + 2 : k - 1];
        for (s = 0; s < 8; s++) {       /* t = s/8 */
            long t = s, t2 = t * t, t3 = t2 * t;
            long x = (2 * x1 * 512 + (-x0 + x2) * t * 64 + (2 * x0 - 5 * x1 + 4 * x2 - x3) * t2 * 8
                      + (-x0 + 3 * x1 - 3 * x2 + x3) * t3) / 1024;
            long y = (2 * y1 * 512 + (-y0 + y2) * t * 64 + (2 * y0 - 5 * y1 + 4 * y2 - y3) * t2 * 8
                      + (-y0 + 3 * y1 - 3 * y2 + y3) * t3) / 1024;
            add_pt(n, x, y);
        }
    }
    add_pt(n, px[k - 1], py[k - 1]);
}

/* ------------------------------------------------------------------ */
/* colour                                                              */

static void default_palette(struct nap *n)
{
    int i, a, d[3], p[3] = { 0, 120, 240 };     /* blue, red, green */
    unsigned char v[3];

    for (i = 0; i < 8; i++)
        n->pal[i].r = n->pal[i].g = n->pal[i].b = (unsigned char) (i * 255 / 7);
    for (i = 0; i < 8; i++) {
        int j, c1 = 0, c2 = 1, t;
        a = i * 45;
        for (j = 0; j < 3; j++) {
            d[j] = a - p[j];
            if (d[j] < 0) d[j] = -d[j];
            if (d[j] > 180) d[j] = 360 - d[j];
        }
        if (d[c2] < d[c1]) { t = c1; c1 = c2; c2 = t; }
        if (d[2] < d[c1]) { c2 = c1; c1 = 2; }
        else if (d[2] < d[c2]) c2 = 2;
        v[0] = v[1] = v[2] = 0;
        v[c1] = 255;
        v[c2] = (unsigned char) (d[c1] * 255 / 60);
        n->pal[8 + i].b = v[0];
        n->pal[8 + i].r = v[1];
        n->pal[8 + i].g = v[2];
    }
    n->used = 0;
    if (n->dev && n->dev->palette && !n->bm)
        for (i = 0; i < NAP_COLOURS; i++)
            n->dev->palette(n, i);
}

static void set_pal(struct nap *n, int i, const struct nap_rgb *c)
{
    n->pal[i] = *c;
    n->used |= 1u << i;
    if (n->dev->palette && !n->bm)
        n->dev->palette(n, i);
}

/* colour mode 0: draw in this colour, finding or making a palette entry */
static void use_rgb(struct nap *n, const struct nap_rgb *c)
{
    int i, best = 0;
    long bd = 0x7FFFFFFFL, d;

    n->transparent = 0;
    for (i = 0; i < NAP_COLOURS; i++)
        if (n->pal[i].r == c->r && n->pal[i].g == c->g && n->pal[i].b == c->b) {
            n->fg = i;
            n->used |= 1u << i;
            return;
        }
    for (i = 1; i < NAP_COLOURS; i++)
        if (i != 7 && !(n->used & (1u << i))) {
            set_pal(n, i, c);
            n->fg = i;
            return;
        }
    for (i = 0; i < NAP_COLOURS; i++) {
        long dr = n->pal[i].r - c->r, dg = n->pal[i].g - c->g, db = n->pal[i].b - c->b;
        d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
        if (d < bd) { bd = d; best = i; }
    }
    n->fg = best;
}

/* the next palette entry, counting with the bits reversed */
static int next_entry(int i)
{
    int b;
    for (b = 8; b; b >>= 1) {
        if (!(i & b))
            return i | b;
        i &= ~b;
    }
    return -1;                          /* was all ones */
}

/* ------------------------------------------------------------------ */
/* macros, DRCS, textures                                              */

static void slot_delete(int s)
{
    unsigned off = slot_off[s], len = slot_len[s];
    int i;

    if (!len)
        return;
    memmove(pool + off, pool + off + len, pool_top - off - len);
    pool_top -= len;
    for (i = 0; i < SLOTS; i++)
        if (slot_len[i] && slot_off[i] > off)
            slot_off[i] -= len;
    slot_len[s] = 0;
    pool_gen++;
}

static void slots_clear(int first, int count)
{
    int i;
    for (i = first; i < first + count; i++)
        slot_delete(i);
}

static void run_slot(struct nap *n, int s)
{
    unsigned i, gen = pool_gen;

    if (s < 0 || s >= SLOTS || !slot_len[s] || n->depth >= 8)
        return;
    if (n->defining == DEFP_MACRO && s == SLOT_MACRO + n->defcode)
        return;                         /* not defined yet */
    n->depth++;
    for (i = 0; i < slot_len[s] && !n->cancel && gen == pool_gen; i++)
        nap_putc(n, pool[slot_off[s] + i]);
    n->depth--;
    if (!n->depth)
        n->cancel = 0;
}

/* run slot s into a 1-bit bitmap bw x bh standing for a uw x uh area
 * (whose larger side is the unit), then put everything back */
static void render_slot(struct nap *n, int s, unsigned char *bm, int bw, int bh, long uw, long uh)
{
    unsigned i, gen = pool_gen;

    if (rendering)
        return;
    rendering = 1;
    memset(bm, 0, ((bw + 7) >> 3) * bh);
    memcpy(&saved, n, sizeof *n);
    uw = labs_(uw); uh = labs_(uh);
    if (!uw) uw = 1;
    if (!uh) uh = 1;
    n->bm = bm;
    n->cw = bw;
    n->ch = bh;
    if (uw >= uh) {
        n->sxp = bw;
        n->syp = (long) bh * uw / uh;
    } else {
        n->syp = bh;
        n->sxp = (long) bw * uh / uw;
    }
    n->px = n->py = n->cx = n->cy = 0;
    n->op = -1;
    n->nbuf = 0;
    n->state = ST_NORMAL;
    n->defining = 0;
    for (i = 0; i < slot_len[s] && gen == pool_gen; i++)
        nap_putc(n, pool[slot_off[s] + i]);
    pdi_end(n);
    memcpy(n, &saved, sizeof *n);
    rendering = 0;
}

static void def_start(struct nap *n, int c)
{
    int code = c & 0x7F, kind = n->arg;

    n->state = ST_NORMAL;
    if (kind == DEF_TEXTURE ? (code < 0x41 || code > 0x44) : code < 0x20) {
        n->defining = 0;
        return;                         /* bad code: both bytes dropped */
    }
    n->defining = kind;
    n->defcode = kind == DEF_TEXTURE ? code - 0x41 : code - 0x20;
    n->recesc = 0;
    slot_delete((kind == DEF_DRCS ? SLOT_DRCS : kind == DEF_TEXTURE ? SLOT_TEX : SLOT_MACRO) + n->defcode);
    n->defstart = pool_top;
}

static void def_end(struct nap *n)
{
    int kind = n->defining, s;

    n->defining = 0;
    s = (kind == DEF_DRCS ? SLOT_DRCS : kind == DEF_TEXTURE ? SLOT_TEX : SLOT_MACRO) + n->defcode;
    slot_off[s] = n->defstart;
    slot_len[s] = pool_top - n->defstart;
    pool_gen++;
    if (kind == DEF_TEXTURE) {
        int m = n->defcode, w = pixw(n, n->maskw), h = pixh(n, n->maskh);
        if (w > MASKMAX) w = MASKMAX;
        if (h > MASKMAX) h = MASKMAX;
        mask_w[m] = 0;
        if (slot_len[s]) {
            render_slot(n, s, mask_bm[m], w, h, n->maskw, n->maskh);
            mask_w[m] = w;
            mask_h[m] = h;
        }
        n->px = n->py = 0;
    }
    if (kind == DEF_DRCS)
        n->px = n->py = 0;
}

static void rec_byte(struct nap *n, int c)
{
    if (pool_top < NAP_POOL)
        pool[pool_top++] = c;
}

/* a byte arriving while a definition is open: 1 if it was only recorded */
static int record(struct nap *n, int c)
{
    int term = -1;

    if (n->recesc) {
        n->recesc = 0;
        if (c >= 0x40 && c <= 0x45)
            term = c + 0x40;
        else {
            rec_byte(n, 0x1B);
            if (n->defining == DEFP_MACRO)
                process(n, 0x1B);
        }
    }
    if (term < 0) {
        if (c == 0x1B) {
            n->recesc = 1;
            return 1;
        }
        if (c >= DEF_MACRO && c <= END)
            term = c;
    }
    if (term >= 0) {
        int kind = n->defining, code = n->defcode;
        if (kind == DEFP_MACRO)
            pdi_end(n);
        def_end(n);
        if (term == DEF_DRCS && kind == DEF_DRCS) {     /* the next character */
            n->arg = DEF_DRCS;
            def_start(n, 0x20 + (code + 1) % 96);
        } else
            c1(n, term);
        return 1;
    }
    rec_byte(n, c);
    return n->defining != DEFP_MACRO;
}

/* ------------------------------------------------------------------ */
/* text                                                                */

static long fact(int code, long v)     /* 1, 5/4, 3/2, 2 */
{
    switch (code) {
    case 1: return v + v / 4;
    case 2: return v + v / 2;
    case 3: return 2 * v;
    }
    return v;
}

/* the box text stays in: the active field if the cursor is in it, else
 * the unit screen; lines wrap round within the display area */
static void bounds_(struct nap *n, long *l, long *b, long *r, long *t, long top)
{
    long fl = n->fwid >= 0 ? n->fx : n->fx + n->fwid, fr = fl + labs_(n->fwid);
    long fb = n->fhgt >= 0 ? n->fy : n->fy + n->fhgt, ft = fb + labs_(n->fhgt);
    long w = labs_(n->fw), h = labs_(n->fh);

    if (n->cx >= fl && n->cx + w <= fr + 1 && n->cy >= fb && n->cy + h <= ft + 1) {
        *l = fl; *r = fr; *b = fb; *t = ft < top ? ft : top;
    } else {
        *l = 0; *r = ONE; *b = 0; *t = top;
    }
}

#define bounds(n, l, b, r, t) bounds_(n, l, b, r, t, DISPH)

static void sync_text(struct nap *n)
{
    if (n->link == 0 || n->link == 1) {
        n->px = n->cx;
        n->py = n->cy;
    }
}

static void sync_draw(struct nap *n)
{
    if (n->link == 0 || n->link == 2) {
        n->cx = n->px;
        n->cy = n->py;
    }
}

static void scroll_box(struct nap *n, long l, long b, long r, long t, long du)
{
    int c = n->cmode == 2 ? n->bg : 0;
    if (!n->bm && n->dev->scroll)
        n->dev->scroll(n, PX(n, l), PY(n, t) + 1, PX(n, r) - 1, PY(n, b), (int) ((du * n->syp) >> 16), c);
}

static void line_feed(struct nap *n, int up)
{
    long l, b, r, t, w = labs_(n->fw), h = labs_(n->fh);

    bounds(n, &l, &b, &r, &t);
    if (n->path >= 2) {                 /* vertical text: lines go across */
        n->cx += up ? -fact(n->interrow, w) : fact(n->interrow, w);
        if (n->cx + w > r) n->cx = l;
        if (n->cx < l) n->cx = r - w;
        sync_text(n);
        return;
    }
    n->cy += up ? fact(n->interrow, h) : -fact(n->interrow, h);
    if (n->cy < b) {
        if (n->scroll) {
            scroll_box(n, l, b, r, t, b - n->cy);
            n->cy = b;
        } else
            n->cy = t - h;
    } else if (n->cy + h > t) {
        if (n->scroll) {
            scroll_box(n, l, b, r, t, t - h - n->cy);
            n->cy = t - h;
        } else
            n->cy = b;
    }
    sync_text(n);
}

static void carriage_return(struct nap *n)
{
    long l, b, r, t;
    bounds(n, &l, &b, &r, &t);
    switch (n->path) {
    case 0: n->cx = l; break;
    case 1: n->cx = r - labs_(n->fw); break;
    case 2: n->cy = b; break;
    case 3: n->cy = t - labs_(n->fh); break;
    }
    sync_text(n);
}

static void home(struct nap *n)
{
    long l, b, r, t;
    bounds(n, &l, &b, &r, &t);
    n->cx = l;
    n->cy = t - labs_(n->fh);
    sync_text(n);
}

/* move along the character path; dir -1 backwards. 1 if it left the box */
static int advance(struct nap *n, int dir)
{
    long l, b, r, t, w = labs_(n->fw), h = labs_(n->fh);
    int sp = n->spacing == 3 ? 0 : n->spacing;

    bounds_(n, &l, &b, &r, &t, ONE);
    switch (n->path) {
    case 0: n->cx += dir * fact(sp, w); break;
    case 1: n->cx -= dir * fact(sp, w); break;
    case 2: n->cy += dir * fact(sp, h); break;
    case 3: n->cy -= dir * fact(sp, h); break;
    }
    sync_text(n);
    return n->cx < l || n->cx + w > r + 1 || n->cy < b || n->cy + h > t + 1;
}

typedef int (*cellfn)(struct nap *n, int u, int v, int w, int h, int code);

static int cell_font(struct nap *n, int u, int v, int w, int h, int code)
{
    const unsigned char *g;
    int col = (int) ((long) u * 8 / w), row = (int) ((long) v * 10 / h);
    if (code & 0x200) {                 /* a capital squeezed down to make room for an accent */
        int t = 9 - row;                /* lines from the top */
        if (t < 2)
            return 0;
        if (t <= 6)
            row = 9 - ((t - 2) * 6 + 2) / 4;
        code &= 0xFF;
    }
    if (code < 0x100) {
        if (!n->font)
            return row >= 1 && row <= 8 && col >= 1 && col <= 6;
        g = n->font + (code - 0x20) * 10;
    } else
        g = nap_supp_font[(code & 0xFF) - 0x20];
    return (g[row] >> col) & 1;
}

static int cell_mosaic(struct nap *n, int u, int v, int w, int h, int code)
{
    int col, row, bit;
    if (n->underline) {                 /* separated mosaics */
        int pw = pixw(n, n->pelw), ph = pixh(n, n->pelh);
        w -= pw;
        h -= ph;
        if (w <= 0 || h <= 0 || u >= w || v < ph)
            return 0;
        v -= ph;
        if ((u % ((w + 1) / 2)) >= (w + 1) / 2 - pw / 2 - 1 && pw > 1)
            return 0;
    }
    col = (int) ((long) u * 2 / w);
    row = 2 - (int) ((long) v * 3 / h);         /* 0 = top */
    if (col > 1) col = 1;
    if (row < 0) row = 0;
    bit = row * 2 + col;                /* 0..5: 1 2 / 4 8 / 10h 40h */
    return (code >> (bit == 5 ? 6 : bit)) & 1;
}

static int cell_drcs(struct nap *n, int u, int v, int w, int h, int code)
{
    int bw = code >> 8, bh = code & 0xFF;
    int x = (int) ((long) u * bw / w), y = bh - 1 - (int) ((long) v * bh / h);
    return (cell_bm[y * ((bw + 7) >> 3) + (x >> 3)] >> (x & 7)) & 1;
}

/* the character field in pixels: origin pixel, steps along u and v, size */
static void cell_geom(struct nap *n, int *ox, int *oy, int *ux, int *uy, int *vx, int *vy, int *w, int *h)
{
    long fw = labs_(n->fw), fh = labs_(n->fh), cx = n->cx, cy = n->cy;
    switch (n->rot) {
    case 0:
        *ox = PX(n, cx); *oy = PY(n, cy); *ux = 1; *uy = 0; *vx = 0; *vy = -1;
        *w = PX(n, cx + fw) - *ox; *h = *oy - PY(n, cy + fh);
        break;
    case 1:
        *ox = PX(n, cx) - 1; *oy = PY(n, cy); *ux = 0; *uy = -1; *vx = -1; *vy = 0;
        *w = *oy - PY(n, cy + fw); *h = *ox + 1 - PX(n, cx - fh);
        break;
    case 2:
        *ox = PX(n, cx) - 1; *oy = PY(n, cy) + 1; *ux = -1; *uy = 0; *vx = 0; *vy = 1;
        *w = *ox + 1 - PX(n, cx - fw); *h = PY(n, cy - fh) - *oy + 1;
        break;
    default:
        *ox = PX(n, cx); *oy = PY(n, cy) + 1; *ux = 0; *uy = 1; *vx = 1; *vy = 0;
        *w = PY(n, cy - fw) - *oy + 1; *h = PX(n, cx + fh) - *ox;
        break;
    }
    if (*w < 1) *w = 1;
    if (*h < 1) *h = 1;
}

/* draw one character field; overlay: only the set pixels (accents) */
static void draw_cell(struct nap *n, cellfn f, int code, int overlay, int underline)
{
    int ox, oy, ux, uy, vx, vy, w, h, u, v, fgx = fgc(n), bgx = bgc(n), ulh, on, c, run;

    cell_geom(n, &ox, &oy, &ux, &uy, &vx, &vy, &w, &h);
    ulh = underline ? pixh(n, n->pelh) : 0;
    if (n->reverse) {                   /* an accent takes the letter's colour */
        if (n->cmode == 2) { c = fgx; fgx = bgx; bgx = c; }
        else { bgx = fgx; fgx = -1; }
    }
    if (overlay)
        bgx = -1;
    for (v = 0; v < h; v++) {
        int sv = n->fh < 0 ? h - 1 - v : v;
        for (u = 0; u < w; u = run + 1) {
            int su = n->fw < 0 ? w - 1 - u : u;
            on = v < ulh || (f && f(n, su, sv, w, h, code));
            c = on ? fgx : bgx;
            run = u;
            if (n->rot == 0) {          /* a whole run in one span */
                while (run + 1 < w) {
                    int su2 = n->fw < 0 ? w - 2 - run : run + 1;
                    int on2 = v < ulh || (f && f(n, su2, sv, w, h, code));
                    if (on2 != on) break;
                    run++;
                }
                put_span(n, ox + u, ox + run, oy - v, c);
            } else
                put_span(n, ox + u * ux + v * vx, ox + u * ux + v * vx, oy + u * uy + v * vy, c);
        }
    }
}

static void end_text(struct nap *n, int set, int code)
{
    n->lastset = set;
    n->lastch = code;
    if (advance(n, 1)) {                /* off the end of the line */
        carriage_return(n);
        line_feed(n, 0);
        n->wrapped = 1;
    }
}

static void show_char(struct nap *n, int set, int v)
{
    int acc = n->accent;

    n->wrapped = 0;
    n->accent = -1;
    if (v == 0x7F && set != S_MOSAIC && set != S_DRCS)
        return;
    if (set == S_SUPP && v >= 0x40 && v <= 0x4F) {     /* accent: goes on the next letter */
        n->accent = v;
        return;
    }
    if (v == 0x20 && set != S_DRCS) {
        draw_cell(n, 0, 0, 0, n->underline);
    } else if (set == S_ASCII) {
        int top = acc >= 0 && acc != 0x4B && acc != 0x4C && acc != 0x4E && acc != 0x49;
        draw_cell(n, cell_font, (top && v >= 'A' && v <= 'Z' ? 0x200 : 0) | v, 0, n->underline);
    } else if (set == S_SUPP) {
        if (v == 0x24 || v == 0x26)     /* same as ASCII $ and # */
            draw_cell(n, cell_font, v == 0x24 ? '$' : '#', 0, n->underline);
        else
            draw_cell(n, cell_font, 0x100 | v, 0, n->underline);
    } else if (set == S_MOSAIC) {
        if (v == 0x5F) v = 0x7F;
        draw_cell(n, (v & 0x40) && v < 0x60 ? 0 : cell_mosaic, v, 0, 0);
    } else if (set == S_DRCS) {
        int s = SLOT_DRCS + v - 0x20, ox, oy, a, b, c, d, w, h;
        cell_geom(n, &ox, &oy, &a, &b, &c, &d, &w, &h);
        if (w > CELLMAX) w = CELLMAX;
        if (h > CELLMAX) h = CELLMAX;
        if (slot_len[s] && !rendering) {
            render_slot(n, s, cell_bm, w, h, n->fw, n->fh);
            draw_cell(n, cell_drcs, w << 8 | h, 0, n->underline);
        } else
            draw_cell(n, 0, 0, 0, n->underline);
    }
    if (acc >= 0)
        draw_cell(n, cell_font, 0x100 | acc, 1, 0);
    end_text(n, set, v);
}

static void repeat(struct nap *n, int count)
{
    int set = n->lastset, ch = n->lastch;
    if (set == S_NONE)
        return;
    while (count-- > 0) {
        show_char(n, set, ch);
        if (n->wrapped && n->lastset == S_NONE)
            break;
    }
}

static void repeat_eol(struct nap *n)
{
    int set = n->lastset, ch = n->lastch, i;
    if (set == S_NONE)
        return;
    for (i = 0; i < 128; i++) {
        show_char(n, set, ch);
        if (n->wrapped)
            break;
    }
}

static void set_textsize(struct nap *n, long w, long h)
{
    n->fw = w;
    n->fh = h;
}

/* ------------------------------------------------------------------ */
/* resets                                                              */

static void reset_domain(struct nap *n)
{
    n->mvlen = 3;
    n->svlen = 1;
    n->dim3 = 0;
    n->pelw = n->pelh = 0;
}

static void reset_text(struct nap *n)
{
    n->spacing = n->path = n->rot = n->cursor = n->link = n->interrow = 0;
    n->fw = ONE / 40;
    n->fh = 5 * ONE / 128;
    n->reverse = n->underline = n->scroll = 0;
    n->fx = n->fy = 0;
    n->fwid = n->fhgt = ONE;
}

static void reset_texture(struct nap *n)
{
    n->fill = n->outline = n->ltex = 0;
    n->maskw = ONE / 40;
    n->maskh = 5 * ONE / 128;
}

static void soft_reset(struct nap *n)
{
    pdi_end(n);
    n->g[0] = S_ASCII;
    n->g[1] = S_PDI;
    n->g[2] = S_SUPP;
    n->g[3] = S_MOSAIC;
    n->gl = 0;
    n->gr = 1;
    n->ss = -1;
    n->state = ST_NORMAL;
    reset_domain(n);
    reset_text(n);
    reset_texture(n);
    n->cmode = 0;
    n->fg = 7;
    n->bg = 0;
    n->transparent = 0;
    n->lastset = S_NONE;
    n->accent = -1;
    n->wrapped = 0;
    n->px = n->py = 0;
    home(n);
}

void nap_reset(struct nap *n)
{
    int i;
    n->op = -1;
    n->nbuf = 0;
    n->defining = 0;
    n->depth = n->cancel = 0;
    soft_reset(n);
    default_palette(n);
    slots_clear(0, SLOTS);
    pool_top = 0;
    for (i = 0; i < 4; i++)
        mask_w[i] = 0;
}

void nap_init(struct nap *n, const struct nap_dev *dev, int w, int h)
{
    const unsigned char *font = n->font;
    void *user = n->user;

    memset(n, 0, sizeof *n);
    n->font = font;
    n->user = user;
    n->dev = dev;
    n->w = n->cw = w;
    n->h = n->ch = h;
    n->sxp = w;
    n->syp = (long) h * 4 / 3;
    nap_reset(n);
}

/* ------------------------------------------------------------------ */
/* PDIs                                                                */

static void pdi_reset(struct nap *n)
{
    int a = n->nbuf > 0 ? n->buf[0] : 0, b = n->nbuf > 1 ? n->buf[1] : 0, scr;

    if (a & 1)
        reset_domain(n);
    switch ((a >> 1) & 3) {
    case 1: n->cmode = 0; default_palette(n); n->fg = 7; n->transparent = 0; break;
    case 2:
        if (n->cmode == 0) { n->cmode = 1; n->fg = 7; n->transparent = 0; }
        default_palette(n);
        break;
    case 3: n->cmode = 1; default_palette(n); n->fg = 7; n->transparent = 0; break;
    }
    scr = (a >> 3) & 7;
    if (scr == 1 || scr == 7) fill_screen(n, 0);
    if (scr == 2 || scr == 5 || scr == 6) fill_screen(n, n->fg);
    if (b & 1) { reset_text(n); home(n); }
    if (b & 8) reset_texture(n);
    if ((b & 0x10) && !n->defining) slots_clear(SLOT_MACRO, 96);
    if ((b & 0x20) && !n->defining) slots_clear(SLOT_DRCS, 96);
}

static void pdi_domain(struct nap *n)
{
    int a;
    if (!n->nbuf)
        return;
    a = n->buf[0];
    n->dim3 = (a >> 5) & 1;
    n->mvlen = ((a >> 2) & 7) + 1;
    n->svlen = (a & 3) + 1;
    if (n->nbuf > 1)
        mv_xy(n, operand(n, 1, n->mvlen), n->mvlen, &n->pelw, &n->pelh);
}

static void pdi_text(struct nap *n)
{
    if (n->nbuf > 0) {
        int a = n->buf[0];
        n->spacing = (a >> 4) & 3;
        n->path = (a >> 2) & 3;
        n->rot = a & 3;
    }
    if (n->nbuf > 1) {
        int b = n->buf[1];
        n->cursor = (b >> 4) & 3;
        n->link = (b >> 2) & 3;
        n->interrow = b & 3;
    }
    if (n->nbuf > 2)
        mv_xy(n, operand(n, 2, n->mvlen), n->mvlen, &n->fw, &n->fh);
}

static void pdi_texture(struct nap *n)
{
    if (n->nbuf > 0) {
        int a = n->buf[0];
        n->fill = (a >> 3) & 7;
        n->outline = (a >> 2) & 1;
        n->ltex = a & 3;
    }
    if (n->nbuf > 1)
        mv_xy(n, operand(n, 1, n->mvlen), n->mvlen, &n->maskw, &n->maskh);
}

static void pdi_select(struct nap *n)
{
    int k = (n->nbuf + n->svlen - 1) / n->svlen, a, b;
    if (k == 0) {
        n->cmode = 0;
        return;
    }
    n->transparent = 0;
    a = sv_index(n, operand(n, 0, n->svlen));
    if (k == 1) {
        n->cmode = 1;
        n->fg = a;
        n->used |= 1u << a;
        return;
    }
    b = sv_index(n, operand(n, n->svlen, n->svlen));
    n->cmode = 2;
    if (a != b)
        n->fg = a;
    n->bg = b;
    n->used |= (1u << a) | (1u << b);
}

static void pdi_wait(struct nap *n)
{
    int i, t = 0;
    if (n->nbuf < 1 || n->buf[0] != 0x1C)
        return;
    for (i = 1; i < n->nbuf; i++)
        t += n->buf[i];
    if (n->dev->wait && !n->bm)
        n->dev->wait(n, t);
}

static void pdi_field(struct nap *n)
{
    int k = (n->nbuf + n->mvlen - 1) / n->mvlen;
    if (k == 0) {
        n->fx = n->fy = 0;
        n->fwid = n->fhgt = ONE;
        return;
    }
    if (k >= 2) {
        mv_xy(n, operand(n, 0, n->mvlen), n->mvlen, &n->fx, &n->fy);
        mv_xy(n, operand(n, n->mvlen, n->mvlen), n->mvlen, &n->fwid, &n->fhgt);
    } else {
        n->fx = n->px;
        n->fy = n->py;
        mv_xy(n, operand(n, 0, n->mvlen), n->mvlen, &n->fwid, &n->fhgt);
    }
    n->px = n->fx;
    n->py = n->fy;
    sync_draw(n);
}

/* operands of a point, line, rectangle or SET COLOR instruction; final:
 * also the cut-short last one */
static void pdi_operands(struct nap *n, int final)
{
    int op = n->op, len = n->mvlen, i = 0;
    long x, y;
    struct nap_rgb rgb;

    if (op == 0x3C && n->nbuf == 0 && final && n->opn == 0) {
        n->transparent = 1;             /* SET COLOR alone: transparent */
        return;
    }
    while (n->nbuf - i >= len || (final && i < n->nbuf)) {
        const unsigned char *b = operand(n, i, len);
        int first = n->opn == 0;
        i += len;
        n->opn++;
        if (op == 0x3C) {
            mv_rgb(b, len, &rgb);
            if (n->cmode == 0) {
                use_rgb(n, &rgb);
            } else {
                static int entry;
                if (first) entry = n->fg;
                if (entry >= 0) set_pal(n, entry, &rgb);
                if (entry >= 0) entry = next_entry(entry);
            }
            continue;
        }
        mv_xy(n, b, len, &x, &y);
        if (first && (op == 0x2A || op == 0x2B || op == 0x32 || op == 0x33)) {
            n->px = x;                  /* SET: the start, absolute */
            n->py = y;
            continue;
        }
        switch (op) {
        case 0x24: n->px = x; n->py = y; break;
        case 0x25: n->px += x; n->py += y; break;
        case 0x26: n->px = x; n->py = y; pel_at(n, PX(n, n->px), PY(n, n->py), fgc(n)); break;
        case 0x27: n->px += x; n->py += y; pel_at(n, PX(n, n->px), PY(n, n->py), fgc(n)); break;
        case 0x28: case 0x2A:
            line_u(n, n->px, n->py, x, y, fgc(n));
            n->px = x; n->py = y;
            break;
        case 0x29: case 0x2B:
            line_u(n, n->px, n->py, n->px + x, n->py + y, fgc(n));
            n->px += x; n->py += y;
            break;
        case 0x30: case 0x32: case 0x31: case 0x33: {
            struct nap_pt p[4];
            p[0].x = PX(n, n->px);      p[0].y = PY(n, n->py);
            p[1].x = PX(n, n->px + x);  p[1].y = p[0].y;
            p[2].x = p[1].x;            p[2].y = PY(n, n->py + y);
            p[3].x = p[0].x;            p[3].y = p[2].y;
            if (op & 1)
                filled(n, p, 4, 0);
            else
                outline_px(n, p, 4, 1, fgc(n), 1);
            n->px += x;                 /* along the base, for bar charts */
            break;
        }
        }
    }
    if (i) {                            /* keep what is left of the buffer */
        if (i > n->nbuf) i = n->nbuf;
        memmove(n->buf, n->buf + i, n->nbuf - i);
        n->nbuf -= i;
    }
    sync_draw(n);
}

/* ARC: start, then intermediate and end points, relative to the point
 * before; more points make a spline */
static void pdi_arc(struct nap *n)
{
    int op = n->op, k = (n->nbuf + n->mvlen - 1) / n->mvlen, i, first = 0, filled_ = op & 1;
    long x, y;
    static long fx[34], fy[34];

    if (op >= 0x2E) {                   /* SET & ARC: the start, absolute */
        if (k < 1) return;
        mv_xy(n, operand(n, 0, n->mvlen), n->mvlen, &n->px, &n->py);
        first = 1;
    }
    fx[0] = n->px >> 4;
    fy[0] = n->py >> 4;
    x = n->px; y = n->py;
    for (i = first; i < k && i - first + 1 < 34; i++) {
        long dx, dy;
        mv_xy(n, operand(n, i * n->mvlen, n->mvlen), n->mvlen, &dx, &dy);
        x += dx; y += dy;
        fx[i - first + 1] = x >> 4;
        fy[i - first + 1] = y >> 4;
    }
    k = i - first + 1;                  /* points, with the start */
    if (k < 2)
        return;
    n->nv = 0;
    if (k == 2)
        arc_pts(n, fx[0], fy[0], fx[1], fy[1], 0, 0, 1);
    else if (k == 3)
        arc_pts(n, fx[0], fy[0], fx[1], fy[1], fx[2], fy[2], 0);
    else
        spline_pts(n, fx, fy, k);
    if (filled_) {
        fill_poly_px(n, n->v, n->nv);
        if (n->fill == 0)
            outline_px(n, n->v, n->nv, 1, fgc(n), 0);
        if (n->outline)
            outline_px(n, n->v, n->nv, 0, n->cmode == 2 ? n->bg : 0, 0);
    } else
        outline_px(n, n->v, n->nv, 0, fgc(n), 1);
    n->px = (long) fx[k == 2 ? 0 : k - 1] << 4;
    n->py = (long) fy[k == 2 ? 0 : k - 1] << 4;
    sync_draw(n);
}

static void pdi_poly(struct nap *n)
{
    int op = n->op, k = (n->nbuf + n->mvlen - 1) / n->mvlen, i, first = 0;
    long x, y, dx, dy;

    if (op >= 0x36) {
        if (k < 1) return;
        mv_xy(n, operand(n, 0, n->mvlen), n->mvlen, &n->px, &n->py);
        first = 1;
    }
    n->nv = 0;
    x = n->px; y = n->py;
    n->v[n->nv].x = PX(n, x);
    n->v[n->nv++].y = PY(n, y);
    for (i = first; i < k && n->nv < NAP_MAXV; i++) {
        mv_xy(n, operand(n, i * n->mvlen, n->mvlen), n->mvlen, &dx, &dy);
        x += dx; y += dy;
        n->v[n->nv].x = PX(n, x);
        n->v[n->nv++].y = PY(n, y);
    }
    if (op & 1)
        filled(n, n->v, n->nv, 0);
    else
        outline_px(n, n->v, n->nv, 1, fgc(n), 1);
    sync_draw(n);
}

/* INCREMENTAL POINT: a bitmap in the active field, one pel a pixel */
static void inc_pel(struct nap *n)
{
    int i, x0, x1, y0, y1;
    long ux0, ux1, uy0, uy1;

    if (n->cmode == 0) {
        struct nap_rgb c;
        c.g = chan8(n->inc_c[0], n->inc_cn[0]);
        c.r = chan8(n->inc_c[1], n->inc_cn[1]);
        c.b = chan8(n->inc_c[2], n->inc_cn[2]);
        use_rgb(n, &c);
    } else {
        int v = n->inc_c[0];
        if (n->inc_cn[0] < 4) v <<= 4 - n->inc_cn[0];
        n->fg = v & 15;
        n->transparent = 0;
        n->used |= 1u << n->fg;
    }
    for (i = 0; i < 3; i++)
        n->inc_c[i] = n->inc_cn[i] = 0;
    ux0 = n->px; ux1 = n->px + n->inc_pw;
    uy0 = n->py; uy1 = n->py + n->inc_ph;
    if (ux1 < ux0) { long t = ux0; ux0 = ux1; ux1 = t; }
    if (uy1 < uy0) { long t = uy0; uy0 = uy1; uy1 = t; }
    x0 = PX(n, ux0); x1 = PX(n, ux1) - 1;
    y0 = PY(n, uy1) + 1; y1 = PY(n, uy0);
    if (x1 < x0) x1 = x0;
    if (y0 > y1) y0 = y1;
    for (; y0 <= y1; y0++)
        put_span(n, x0, x1, y0, fgc(n));
}

/* field edges, smallest first */
static void field_box(struct nap *n, long *l, long *b, long *r, long *t)
{
    *l = n->fwid >= 0 ? n->fx : n->fx + n->fwid;
    *r = *l + labs_(n->fwid);
    *b = n->fhgt >= 0 ? n->fy : n->fy + n->fhgt;
    *t = *b + labs_(n->fhgt);
}

static int pel_inside(struct nap *n, long x, long y)
{
    long l, b, r, t, x1 = x + n->inc_pw, y1 = y + n->inc_ph, tol = 4;
    field_box(n, &l, &b, &r, &t);
    if (x1 < x) { long s = x; x = x1; x1 = s; }
    if (y1 < y) { long s = y; y = y1; y1 = s; }
    return x >= l - tol && x1 <= r + tol && y >= b - tol && y1 <= t + tol;
}

/* one data byte of INCREMENTAL POINT */
static void inc_point_byte(struct nap *n, int v)
{
    int bit;

    if (n->inc_pend && n->inc_ok) {     /* more data after a row: the next row */
        long l, b2, r, t;
        n->inc_pend = 0;
        field_box(n, &l, &b2, &r, &t);
        n->px = n->inc_pw >= 0 ? l : r;
        if (pel_inside(n, n->px, n->py + n->inc_ph))
            n->py += n->inc_ph;
        else
            scroll_box(n, l, b2, r, t, -n->inc_ph);
    }
    for (bit = 5; bit >= 0; bit--) {
        int b = (v >> bit) & 1, ch;
        if (!n->inc_ok)
            return;
        if (n->cmode == 0) {
            ch = n->inc_n % 3;
            if (n->inc_cn[ch] < 8) {
                n->inc_c[ch] = (n->inc_c[ch] << 1) | b;
                n->inc_cn[ch]++;
            }
        } else if (n->inc_cn[0] < 4) {
            n->inc_c[0] = (n->inc_c[0] << 1) | b;
            n->inc_cn[0]++;
        }
        if (++n->inc_n < n->inc_bits)
            continue;
        n->inc_n = 0;
        inc_pel(n);
        n->px += n->inc_pw;
        if (!pel_inside(n, n->px, n->py)) {     /* end of a row */
            n->inc_pend = 1;
            return;                     /* the rest of this byte is dropped */
        }
    }
}

/* one 2-bit code of INCREMENTAL LINE / POLY FILLED */
static void inc_code(struct nap *n, int code)
{
    long x = n->px, y = n->py;

    if (n->inc_pend) {
        n->inc_pend = 0;
        switch (code) {
        case 0: if (n->op == 0x3A) n->inc_draw = !n->inc_draw; break;
        case 1: n->inc_dx = -n->inc_dx; break;
        case 2: n->inc_dy = -n->inc_dy; break;
        case 3: n->inc_dx = -n->inc_dx; n->inc_dy = -n->inc_dy; break;
        }
        return;
    }
    if (code == 0) {
        n->inc_pend = 1;
        return;
    }
    if (code & 1) x += n->inc_dx;
    if (code & 2) y += n->inc_dy;
    if (n->op == 0x3A) {
        if (n->inc_draw)
            line_u(n, n->px, n->py, x, y, fgc(n));
    } else if (n->nv < NAP_MAXV) {
        n->v[n->nv].x = PX(n, x);
        n->v[n->nv++].y = PY(n, y);
    }
    n->px = x;
    n->py = y;
}

static void pdi_start(struct nap *n, int op)
{
    n->op = op;
    n->nbuf = 0;
    n->opn = 0;
    n->inc_ok = 0;
    n->lastset = S_NONE;
    if (op == 0x3B) {
        n->inc_pw = n->px;              /* the start, to go back to */
        n->inc_ph = n->py;
        n->nv = 0;
        n->v[n->nv].x = PX(n, n->px);
        n->v[n->nv++].y = PY(n, n->py);
    }
}

static int streams(int op)
{
    return (op >= 0x24 && op <= 0x2B) || (op >= 0x30 && op <= 0x33) || op == 0x3C;
}

static void pdi_data(struct nap *n, int v)
{
    int op = n->op;

    if (op < 0)
        return;
    if (op == 0x39) {                   /* INCREMENTAL POINT */
        if (n->nbuf == 0) {
            n->buf[n->nbuf++] = v;
            n->inc_bits = v;
            n->inc_n = 0;
            n->inc_pend = 0;
            n->inc_c[0] = n->inc_c[1] = n->inc_c[2] = 0;
            n->inc_cn[0] = n->inc_cn[1] = n->inc_cn[2] = 0;
            n->inc_pw = n->pelw ? n->pelw : (ONE >> (3 * n->mvlen - 1));
            n->inc_ph = n->pelh ? n->pelh : (ONE >> (3 * n->mvlen - 1));
            if (!n->inc_pw) n->inc_pw = 1;
            if (!n->inc_ph) n->inc_ph = 1;
            n->inc_ok = v >= 1 && v <= 48 && pel_inside(n, n->px, n->py);
            return;
        }
        inc_point_byte(n, v);
        return;
    }
    if (op == 0x3A || op == 0x3B) {     /* INCREMENTAL LINE / POLY FILLED */
        if (n->nbuf < n->mvlen) {
            n->buf[n->nbuf++] = v;
            if (n->nbuf == n->mvlen) {
                mv_xy(n, n->buf, n->mvlen, &n->inc_dx, &n->inc_dy);
                n->inc_draw = 1;
                n->inc_pend = 0;
                n->inc_ok = 1;
            }
            return;
        }
        inc_code(n, (v >> 4) & 3);
        inc_code(n, (v >> 2) & 3);
        inc_code(n, v & 3);
        return;
    }
    if (n->nbuf < NAP_BUF)
        n->buf[n->nbuf++] = v;
    if (n->nbuf >= NAP_BUF && streams(op))
        pdi_operands(n, 0);
}

static void pdi_end(struct nap *n)
{
    int op = n->op;

    if (op < 0)
        return;
    if (streams(op)) {
        pdi_operands(n, 1);
    } else switch (op) {
    case 0x20: pdi_reset(n); break;
    case 0x21: pdi_domain(n); break;
    case 0x22: pdi_text(n); break;
    case 0x23: pdi_texture(n); break;
    case 0x2C: case 0x2D: case 0x2E: case 0x2F: pdi_arc(n); break;
    case 0x34: case 0x35: case 0x36: case 0x37: pdi_poly(n); break;
    case 0x38: pdi_field(n); break;
    case 0x39:                          /* the drawing point goes back to the field */
        if (n->nbuf) {
            n->px = n->fx;
            n->py = n->fy;
            sync_draw(n);
        }
        break;
    case 0x3A: sync_draw(n); break;
    case 0x3B:                          /* closed: back where it started */
        if (n->inc_ok) {
            filled(n, n->v, n->nv, 0);
            n->px = n->inc_pw;
            n->py = n->inc_ph;
            sync_draw(n);
        }
        break;
    case 0x3D: pdi_wait(n); break;
    case 0x3E: pdi_select(n); break;
    case 0x3F: break;                   /* BLINK: not done */
    }
    n->op = -1;
    n->nbuf = 0;
}

/* ------------------------------------------------------------------ */
/* controls                                                            */

static void c1(struct nap *n, int c)
{
    switch (c) {
    case DEF_MACRO: case DEFP_MACRO: case DEFT_MACRO: case DEF_DRCS: case DEF_TEXTURE:
        n->arg = c;
        n->state = ST_DEFCODE;
        break;
    case END: break;
    case 0x86: n->state = ST_REPEAT; break;
    case 0x87: repeat_eol(n); break;
    case 0x88: n->reverse = 1; break;
    case 0x89: n->reverse = 0; break;
    case 0x8A: set_textsize(n, ONE / 80, 5 * ONE / 128); break;
    case 0x8B: set_textsize(n, ONE / 32, 3 * ONE / 64); break;
    case 0x8C: set_textsize(n, ONE / 40, 5 * ONE / 128); break;
    case 0x8D: set_textsize(n, ONE / 40, 5 * ONE / 64); break;
    case 0x8F: set_textsize(n, ONE / 20, 5 * ONE / 64); break;
    case 0x97: n->scroll = 1; break;
    case 0x98: n->scroll = 0; break;
    case 0x99: n->underline = 1; break;
    case 0x9A: n->underline = 0; break;
    }
    if (c != 0x86)
        n->lastset = S_NONE;
}

static void c0(struct nap *n, int c)
{
    long l, b, r, t;

    if (c <= 0x06 || (c >= 0x10 && c <= 0x17))
        return;                         /* other layers' codes: ignored */
    if (c == 0x19 || c == 0x1D) {       /* SS2, SS3: a macro may follow inside a PDI */
        n->ss = c == 0x19 ? 2 : 3;
        return;
    }
    pdi_end(n);
    if (c != 0x0D && c != 0x0A)
        n->wrapped = 0;
    if (c != 0x1B)                      /* ESC may be a 7-bit REPEAT */
        n->lastset = S_NONE;
    switch (c) {
    case 0x07: if (n->dev->bell && !n->bm) n->dev->bell(n); break;
    case 0x08:                          /* back a character */
        if (advance(n, -1)) {
            bounds(n, &l, &b, &r, &t);
            if (n->path == 0) n->cx = r - labs_(n->fw);
            if (n->path == 1) n->cx = l;
            line_feed(n, 1);
        }
        break;
    case 0x09:
        if (advance(n, 1)) { carriage_return(n); line_feed(n, 0); }
        break;
    case 0x0A:
        if (n->wrapped) { n->wrapped = 0; break; }
        line_feed(n, 0);
        break;
    case 0x0B: line_feed(n, 1); break;
    case 0x0C:
        fill_screen(n, n->cmode == 2 ? n->bg : 0);
        home(n);
        break;
    case 0x0D:
        if (n->wrapped) break;          /* already at the start of a line */
        carriage_return(n);
        break;
    case 0x0E: n->gl = 1; break;
    case 0x0F: n->gl = 0; break;
    case 0x18: if (n->depth) n->cancel = 1; break;
    case 0x1B: n->state = ST_ESC; n->nesc = 0; break;
    case 0x1C: n->state = ST_APS1; break;
    case 0x1E: home(n); break;
    case 0x1F: soft_reset(n); n->state = ST_NSR1; break;
    }
}

static void esc_final(struct nap *n, int c)
{
    int g = -1, s = -1, i0 = n->esc[0];

    n->state = ST_NORMAL;
    if (n->nesc == 0) {
        if (c >= 0x40 && c <= 0x5F) {   /* C1 in 7 bits */
            c1(n, c + 0x40);
            return;
        }
        switch (c) {
        case 0x6E: n->gl = 2; break;
        case 0x6F: n->gl = 3; break;
        case 0x7E: case 0x6B: n->gr = 1; break;
        case 0x7D: case 0x6C: n->gr = 2; break;
        case 0x7C: case 0x6D: n->gr = 3; break;
        }
        return;
    }
    if (i0 >= 0x28 && i0 <= 0x2B) g = i0 - 0x28;
    else if (i0 >= 0x2D && i0 <= 0x2F) g = i0 - 0x2C;
    if (g < 0)
        return;                         /* ESC 25 41 (NAPLPS on) and the like */
    if (n->nesc >= 2 && n->esc[1] == 0x20) {
        if (c == 0x7A) s = S_MACRO;
        if (c == 0x7B) s = S_DRCS;
    } else switch (c) {
    case 0x42: s = S_ASCII; break;
    case 0x7C: s = S_SUPP; break;
    case 0x57: s = S_PDI; break;
    case 0x7D: s = S_MOSAIC; break;
    case 0x7A: s = S_MACRO; break;
    case 0x7B: s = S_DRCS; break;
    }
    if (s >= 0)
        n->g[g] = s;
}

static void gbyte(struct nap *n, int c)
{
    int set, v = c & 0x7F;

    if (n->ss >= 0) {
        set = n->g[n->ss];
        n->ss = -1;
    } else
        set = n->g[(c & 0x80) ? n->gr : n->gl];
    if (set == S_MACRO) {               /* macros may sit inside a PDI */
        run_slot(n, SLOT_MACRO + v - 0x20);
        return;
    }
    if (set == S_PDI) {
        if (v >= 0x40) {
            pdi_data(n, v & 0x3F);
            return;
        }
        pdi_end(n);
        pdi_start(n, v);
        return;
    }
    pdi_end(n);
    show_char(n, set, v);
}

static void process(struct nap *n, int c)
{
    int ctl = c < 0x20 || (c >= 0x80 && c < 0xA0);

    switch (n->state) {
    case ST_ESC:
        if (c >= 0x20 && c <= 0x2F) {
            if (n->nesc < 4) n->esc[n->nesc++] = c;
            return;
        }
        if (c > 0x2F && c < 0x7F) {
            esc_final(n, c);
            return;
        }
        n->state = ST_NORMAL;           /* broken sequence: dropped */
        break;
    case ST_APS1:
        n->state = ST_NORMAL;
        if (ctl) break;
        n->arg = c & 0x7F;
        n->state = ST_APS2;
        return;
    case ST_APS2:
        n->state = ST_NORMAL;
        if (ctl) break;
        n->cy = (long) (n->arg - 0x20) * labs_(n->fh);
        n->cx = (long) ((c & 0x7F) - 0x20) * labs_(n->fw);
        sync_text(n);
        return;
    case ST_NSR1:
        n->state = ST_NORMAL;
        if (ctl || (c & 0x7F) < 0x40) break;
        n->arg = c & 0x3F;
        n->state = ST_NSR2;
        return;
    case ST_NSR2:
        n->state = ST_NORMAL;
        if (ctl || (c & 0x7F) < 0x40) break;
        n->cy = DISPH - (long) (n->arg + 1) * labs_(n->fh);
        n->cx = (long) (c & 0x3F) * labs_(n->fw);
        if (n->cy < 0) n->cy = 0;
        if (n->cx + labs_(n->fw) > ONE) n->cx = ONE - labs_(n->fw);
        sync_text(n);
        return;
    case ST_REPEAT:
        n->state = ST_NORMAL;
        if (!ctl && (c & 0x7F) >= 0x40) {
            repeat(n, c & 0x3F);
            return;
        }
        break;
    case ST_DEFCODE:
        def_start(n, c);
        return;
    }
    if (c < 0x20)
        c0(n, c);
    else if (c >= 0x80 && c < 0xA0) {
        pdi_end(n);
        c1(n, c);
    } else
        gbyte(n, c);
}

void nap_putc(struct nap *n, int c)
{
    c &= 0xFF;
    if (n->defining && n->state != ST_DEFCODE && record(n, c))
        return;
    process(n, c);
}

void nap_write(struct nap *n, const unsigned char *p, int len)
{
    while (len-- > 0)
        nap_putc(n, *p++);
}

void nap_flush(struct nap *n)
{
    if (n->defining)
        def_end(n);
    pdi_end(n);
}
