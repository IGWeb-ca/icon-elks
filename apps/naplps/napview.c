/*
 * napview - show NAPLPS (Telidon) pictures on the ICON.
 *
 *   napview [-h | -4] [-s SECONDS] [-l] [FILE...]
 *
 * Draws each file as it is read, then waits for a key (q or ESC quits,
 * anything else shows the next file). With FILE "-", or no FILE when
 * standard input is not a terminal, it reads standard input, so a picture
 * can be piped in as it arrives:
 *   cat sunset.nap | napview
 * With no FILE at a terminal it shows the pictures in /lib/naplps, round
 * and round, until q.
 *
 *   -h   640 x 240 in two colours (dithered greys): sharper text
 *   -4   320 x 240 in four colours, dithered (the default on the ICON)
 *   -s N slide show: N seconds a picture instead of waiting for a key
 *   -l   loop: start again after the last file
 *
 * NAPLPS pictures use up to 16 colours of their own choosing; the ICON
 * shows 4 at once (320 x 240) out of its 16. napview keeps the picture
 * as the file's colour numbers, and when a picture is finished (and at
 * each WAIT in it) picks the 4 ICON colours that show it best, mixing
 * pairs of them in a 2 x 2 pattern for the colours in between.
 *
 * An ICON2 shows 16 at once out of 4096, so there (unless -h or -4) the
 * picture is drawn as it is: 640 x 240, the file's own 16 colours.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include "icon-gfx.h"
#include "naplps.h"

#define DEMODIR "/lib/naplps"           /* shown when run with no file */
#define MAXDEMO 16

static int by_name(const void *a, const void *b)
{
    return strcmp(*(char *const *) a, *(char *const *) b);
}

#define W 320
#define H 240

static int lo = 1;                          /* 320 x 240, 4 colours */
static int full;                            /* ICON2: 640 x 240, the file's 16 colours */
/* the picture as colour numbers, 2 a byte (LO); in two halves, as one
 * object can't pass 32 KB */
static unsigned char canvas_top[W / 2 * (H / 2)], canvas_bot[W / 2 * (H / 2)];
#define CROW(y) ((y) < H / 2 ? canvas_top + (unsigned) (y) * (W / 2) : canvas_bot + (unsigned) ((y) - H / 2) * (W / 2))
static unsigned char pat[NAP_COLOURS][4];   /* 2 x 2 pattern of slots, per colour */
static unsigned char hw[4] = { GFX_BLACK, GFX_WHITE, GFX_RED, GFX_BLUE };
static unsigned char conv[2][256];          /* canvas byte -> 2 screen pixels */
static int quit, skip;

/* the ICON's 16 colours as icon-emu shows them */
static const unsigned char icon_rgb[16][3] = {
    { 0x00, 0x00, 0x00 }, { 0xAA, 0x00, 0x00 }, { 0x00, 0x99, 0x00 }, { 0xAA, 0xBB, 0x00 },
    { 0x00, 0x00, 0xBB }, { 0x99, 0x00, 0x99 }, { 0x00, 0x99, 0x99 }, { 0x99, 0x99, 0x99 },
    { 0x33, 0x33, 0x33 }, { 0xFF, 0x00, 0x00 }, { 0x00, 0xFF, 0x00 }, { 0xFF, 0xFF, 0x00 },
    { 0x00, 0x00, 0xFF }, { 0xFF, 0x00, 0xFF }, { 0x00, 0xFF, 0xFF }, { 0xFF, 0xFF, 0xFF },
};
static const unsigned char bayer2[4] = { 0, 2, 3, 1 };   /* (y&1)*2 + (x&1) */
static const unsigned char bayer4[4][4] = {
    { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 }
};

static struct nap n;
static unsigned char font[95 * 10];

/* ---- colours ---------------------------------------------------- */

/* how far ICON colours a and b, mixed k/4 of b, are from c: 16-bit sums
   only (at most 9 * 63 * 63), as 32-bit multiplies are slow on the 80186 */
static unsigned mix_err(const struct nap_rgb *c, int a, int b, int k)
{
    int r = ((icon_rgb[a][0] * (4 - k) + icon_rgb[b][0] * k) >> 4) - (c->r >> 2);
    int g = ((icon_rgb[a][1] * (4 - k) + icon_rgb[b][1] * k) >> 4) - (c->g >> 2);
    int bl = ((icon_rgb[a][2] * (4 - k) + icon_rgb[b][2] * k) >> 4) - (c->b >> 2);
    return 3u * (unsigned) (r * r) + 4u * (unsigned) (g * g) + 2u * (unsigned) (bl * bl);
}

/* the best mix of the slots 0..ns-1 for colour c; p gets its pattern */
static unsigned best_mix(const struct nap_rgb *c, const unsigned char *set, int ns, unsigned char *p)
{
    unsigned best = 0xFFFF, e;
    int a, b, k, j, ba = 0, bb = 0, bk = 0;

    for (a = 0; a < ns; a++) {
        e = mix_err(c, set[a], set[a], 0);
        if (e < best) { best = e; ba = bb = a; bk = 0; }
        for (b = a + 1; b < ns; b++)
            for (k = 1; k < 4; k++) {
                e = mix_err(c, set[a], set[b], k);
                if (e < best) { best = e; ba = a; bb = b; bk = k; }
            }
    }
    if (p)
        for (j = 0; j < 4; j++)
            p[j] = bayer2[j] < bk ? bb : ba;
    return best;
}

static long set_cost(const unsigned *cnt, const unsigned char *set, int ns)
{
    long t = 0;
    int i;
    for (i = 0; i < NAP_COLOURS; i++)
        if (cnt[i])
            t += (long) cnt[i] * best_mix(&n.pal[i], set, ns, 0);
    return t;
}

static void make_conv(void)
{
    int p, b;
    for (p = 0; p < 2; p++)
        for (b = 0; b < 256; b++)
            conv[p][b] = pat[b & 15][p * 2] | (pat[b >> 4][p * 2 + 1] << 2);
}

/* choose the 4 ICON colours for colour counts cnt, and the patterns */
static void choose(const unsigned *cnt)
{
    unsigned char set[4];
    int ns, cand, i, pass, best_c, changed;
    long best, e;

    for (ns = 0; ns < 4; ns++) {        /* greedy, one colour at a time */
        best = -1;
        best_c = 0;
        for (cand = 0; cand < 16; cand++) {
            for (i = 0; i < ns && set[i] != cand; i++)
                ;
            if (i < ns)
                continue;
            set[ns] = cand;
            e = set_cost(cnt, set, ns + 1);
            if (best < 0 || e < best) { best = e; best_c = cand; }
        }
        set[ns] = best_c;
    }
    best = set_cost(cnt, set, 4);
    for (pass = 0, changed = 1; pass < 2 && changed; pass++)    /* then try swapping each */
        for (i = 0, changed = 0; i < 4; i++) {
            int keep = set[i], j;
            for (cand = 0; cand < 16; cand++) {
                for (j = 0; j < 4 && set[j] != cand; j++)
                    ;
                if (j < 4)
                    continue;
                set[i] = cand;
                e = set_cost(cnt, set, 4);
                if (e < best) { best = e; keep = cand; changed = 1; }
            }
            set[i] = keep;
        }
    memcpy(hw, set, 4);
    for (i = 0; i < NAP_COLOURS; i++)
        best_mix(&n.pal[i], hw, 4, pat[i]);
    make_conv();
}

/* redraw the screen from the canvas with the best 4 colours */
static void repaint(void)
{
    static unsigned cnt[NAP_COLOURS];
    unsigned i, y, x, off, co;

    if (!lo)
        return;
    memset(cnt, 0, sizeof cnt);
    for (i = 0; i < sizeof canvas_top; i++) {
        cnt[canvas_top[i] & 15]++;
        cnt[canvas_top[i] >> 4]++;
        cnt[canvas_bot[i] & 15]++;
        cnt[canvas_bot[i] >> 4]++;
    }
    for (i = 0; i < NAP_COLOURS; i++)   /* keep the sums in range */
        if (cnt[i])
            cnt[i] = (cnt[i] >> 4) + 1;
    choose(cnt);
    for (i = 0; i < 4; i++)
        gfx_palette(i, hw[i]);
    for (y = 0, off = 0; y < H; y++) {
        const unsigned char *cv = conv[y & 1], *row = CROW(y);
        for (x = 0, co = 0; x < 80; x++, off++, co += 2)
            gfx_fb[off] = cv[row[co]] | (cv[row[co + 1]] << 4);
    }
}

/* ---- the decoder's device ----------------------------------------- */

/* fill pixels x0..x1 of screen row y with a repeating byte pattern */
static void scr_fill(int x0, int x1, int y, unsigned char p)
{
    int sh = lo ? 1 : 0, ppb = lo ? 4 : 8;
    unsigned off = y * 80, b0 = x0 / ppb, b1 = x1 / ppb;
    unsigned char m0 = (unsigned char) (0xFF << ((x0 % ppb) << sh));
    unsigned char m1 = (unsigned char) (0xFF >> ((ppb - 1 - x1 % ppb) << sh));

    if (b0 == b1) {
        m0 &= m1;
        gfx_fb[off + b0] = (gfx_fb[off + b0] & ~m0) | (p & m0);
        return;
    }
    gfx_fb[off + b0] = (gfx_fb[off + b0] & ~m0) | (p & m0);
    for (b0++; b0 < b1; b0++)
        gfx_fb[off + b0] = p;
    gfx_fb[off + b1] = (gfx_fb[off + b1] & ~m1) | (p & m1);
}

static void dev_span(struct nap *d, int x0, int x1, int y, int c)
{
    if (full) {
        gfx_hline(x0, x1, y, c);
    } else if (lo) {
        unsigned char *row = CROW(y);
        unsigned char cc = c | (c << 4);
        const unsigned char *pp = pat[c] + (y & 1) * 2;
        int a = x0, b = x1;
        if (a & 1) { row[a >> 1] = (row[a >> 1] & 0x0F) | (c << 4); a++; }
        if (!(b & 1) && b >= a) { row[b >> 1] = (row[b >> 1] & 0xF0) | c; b--; }
        if (a <= b)
            memset(row + (a >> 1), cc, (b - a + 1) >> 1);
        scr_fill(x0, x1, y, pp[0] | (pp[1] << 2) | (pp[0] << 4) | (pp[1] << 6));
    } else {                            /* grey level, 4 x 4 ordered dither */
        const struct nap_rgb *p = &d->pal[c];
        int lev = (int) ((p->r * 77u + p->g * 150u + p->b * 29u) >> 8), i;  /* 16 bits: unsigned */
        unsigned char nib = 0;
        lev = (lev * 17 + 128) >> 8;    /* 0..16 */
        for (i = 0; i < 4; i++)
            if (bayer4[y & 3][i] < lev)
                nib |= 1 << i;
        scr_fill(x0, x1, y, nib | (nib << 4));
    }
}

static void dev_palette(struct nap *d, int i)
{
    if (full)                           /* as on a Telidon set: the screen recolours */
        gfx_rgb(i, d->pal[i].r >> 4, d->pal[i].g >> 4, d->pal[i].b >> 4);
    else if (lo) {                           /* new drawing uses the nearest mix now */
        best_mix(&d->pal[i], hw, 4, pat[i]);
        make_conv();
    }
}

static void dev_scroll(struct nap *d, int x0, int y0, int x1, int y1, int dy, int c)
{
    int y, x, src;
    (void) d;
    if (dy == 0)
        return;
    for (y = dy > 0 ? y1 : y0; dy > 0 ? y >= y0 : y <= y1; y += dy > 0 ? -1 : 1) {
        src = y - dy;
        if (src < y0 || src > y1) {
            dev_span(&n, x0, x1, y, c);
            continue;
        }
        for (x = x0; x <= x1; x++) {    /* slow but rare */
            int v;
            if (lo) {
                v = (CROW(src)[x >> 1] >> ((x & 1) * 4)) & 15;
                dev_span(&n, x, x, y, v);
            } else {
                gfx_pset(x, y, gfx_pget(x, src));
            }
        }
    }
}

static void keys(void)
{
    int k = gfx_key();
    if (k == 'q' || k == 'Q' || k == 27) quit = 1;
    else if (k == 'n' || k == ' ' || k == '\r' || k == '\n') skip = 1;
}

static void dev_wait(struct nap *d, int tenths)
{
    int f;
    (void) d;
    repaint();
    for (f = 0; f < tenths * 6 + 1 && !quit && !skip; f++) {
        gfx_vsync();
        keys();
    }
}

static void dev_bell(struct nap *d)
{
    (void) d;
    write(2, "\007", 1);
}

static const struct nap_dev dev = { dev_span, dev_palette, dev_scroll, dev_wait, dev_bell };

/* ---- main --------------------------------------------------------- */

static int show(int fd)
{
    static unsigned char buf[512];
    int len, i;

    static unsigned even[NAP_COLOURS];

    memset(canvas_top, 0, sizeof canvas_top);
    memset(canvas_bot, 0, sizeof canvas_bot);
    gfx_cls(0);
    nap_init(&n, &dev, lo ? W : 640, H);
    if (full)
        for (i = 0; i < NAP_COLOURS; i++)
            dev_palette(&n, i);
    if (lo) {                           /* until there is a picture: suit the default palette */
        for (i = 0; i < NAP_COLOURS; i++)
            even[i] = 1;
        choose(even);
        for (i = 0; i < 4; i++)
            gfx_palette(i, hw[i]);
    }
    skip = 0;
    while (!quit && !skip && (len = read(fd, buf, sizeof buf)) > 0) {
        for (i = 0; i < len && !quit && !skip; i++)
            nap_putc(&n, buf[i]);
        keys();
    }
    nap_flush(&n);
    repaint();
    return 0;
}

static void usage(void)
{
    fprintf(stderr, "usage: napview [-h | -4] [-s SECONDS] [-l] [FILE... | -]\n"
            "  no FILE: the pictures in " DEMODIR "; - or a pipe: standard input\n"
            "  keys: q or Esc quits, space skips\n");
    exit(2);
}

int main(int argc, char **argv)
{
    int i, first, secs = 0, loop = 0, fd, datafd = -1, k, four = 0;
    unsigned long frames;

    for (i = 1; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (!strcmp(argv[i], "-h")) lo = 0;
        else if (!strcmp(argv[i], "-4")) four = 1;
        else if (!strcmp(argv[i], "-l")) loop = 1;
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) secs = atoi(argv[++i]);
        else usage();
    }
    first = i;
    if (first == argc && isatty(0)) {   /* nothing given: show the samples */
        static char names[MAXDEMO][40], *list[MAXDEMO + 1];
        DIR *d = opendir(DEMODIR);
        struct dirent *e;
        int nn = 0, l;
        while (d && nn < MAXDEMO && (e = readdir(d)) != NULL) {
            l = strlen(e->d_name);
            if (l > 4 && l < 40 - (int) sizeof DEMODIR && !strcmp(e->d_name + l - 4, ".nap"))
                sprintf(list[nn] = names[nn], "%s/%s", DEMODIR, e->d_name), nn++;
        }
        if (d)
            closedir(d);
        if (!nn) {
            fprintf(stderr, "napview: no pictures in " DEMODIR "\n");
            usage();
        }
        qsort(list, nn, sizeof list[0], by_name);
        argv = list;
        argc = nn;
        first = 0;
        loop = 1;
    }
    if (first == argc || (first == argc - 1 && !strcmp(argv[first], "-"))) {
        /* the picture comes on standard input: keys from the terminal */
        datafd = dup(0);
        fd = open("/dev/tty", O_RDWR);
        if (fd < 0) fd = open("/dev/console", O_RDWR);
        if (fd >= 0) { dup2(fd, 0); close(fd); }
    }
    gfx_font(font);                     /* the ROM's (on an ICON2, the BIOS's) */
    n.font = font;
    if (lo && !four && gfx_init(GFX_HI | GFX_16) == 0) {
        full = 1;                       /* ICON2 */
        lo = 0;
    } else if (gfx_init(lo ? GFX_LO : GFX_HI) < 0) {
        fprintf(stderr, "napview: needs the ICON BIOS's graphics\n");
        return 1;
    }
    if (lo)
        for (i = 0; i < 4; i++)
            gfx_palette(i, hw[i]);
    else if (!full) {
        gfx_palette(0, GFX_BLACK);
        gfx_palette(1, GFX_WHITE);
    }
    do {
        for (i = first; (datafd >= 0 ? i == first : i < argc) && !quit; i++) {
            if (datafd >= 0)
                fd = datafd;
            else if ((fd = open(argv[i], O_RDONLY)) < 0)
                continue;
            show(fd);
            if (fd != datafd)
                close(fd);
            skip = 0;
            for (frames = 0; !quit && !skip; frames++) {    /* look at it */
                gfx_vsync();
                k = gfx_key();
                if (k == 'q' || k == 'Q' || k == 27) quit = 1;
                else if (k >= 0) skip = 1;
                if (secs && frames >= 60UL * secs) skip = 1;
            }
        }
    } while (loop && datafd < 0 && !quit);
    gfx_exit();
    return 0;
}
