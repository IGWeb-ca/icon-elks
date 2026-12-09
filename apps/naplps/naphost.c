/*
 * naphost.c - draw NAPLPS files on the PC (Linux/WSL) into PPM pictures,
 * with the decoder the ICON uses. For checking the decoder and making
 * previews; the colours are the file's own, not the ICON's four.
 *
 *   gcc -O2 -o naphost naphost.c naplps.c
 *   ./naphost [-s WxH] [-f ROM] [-z N] -o out.ppm file.nap
 *
 * -s  display size in pixels (default 320x240)
 * -f  the ICON ROM, for its 8 x 10 font (at 3019h); without it text is
 *     drawn as blocks
 * -z  scale the picture up N times (default 2; 640x240 is drawn 2x taller)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "naplps.h"

#define MAXW 1024
#define MAXH 768
static unsigned char pix[MAXH][MAXW];
static int W = 320, H = 240;

static void span(struct nap *n, int x0, int x1, int y, int c)
{
    (void) n;
    memset(&pix[y][x0], c, x1 - x0 + 1);
}

static void scroll(struct nap *n, int x0, int y0, int x1, int y1, int dy, int c)
{
    int y;
    (void) n;
    if (dy > 0) {
        for (y = y1; y >= y0; y--)
            if (y - dy >= y0) memcpy(&pix[y][x0], &pix[y - dy][x0], x1 - x0 + 1);
            else memset(&pix[y][x0], c, x1 - x0 + 1);
    } else if (dy < 0) {
        for (y = y0; y <= y1; y++)
            if (y - dy <= y1) memcpy(&pix[y][x0], &pix[y - dy][x0], x1 - x0 + 1);
            else memset(&pix[y][x0], c, x1 - x0 + 1);
    }
}

static void wait_(struct nap *n, int t)
{
    (void) n;
    fprintf(stderr, "WAIT %d.%d s\n", t / 10, t % 10);
}

static const struct nap_dev dev = { span, 0, scroll, wait_, 0 };
static struct nap n;
static unsigned char font[95 * 10];

int main(int argc, char **argv)
{
    const char *out = "out.ppm", *rom = 0;
    int i, x, y, z = 2, zx, zy, c;
    FILE *f;

    for (i = 1; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (!strcmp(argv[i], "-o") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "-f") && i + 1 < argc) rom = argv[++i];
        else if (!strcmp(argv[i], "-z") && i + 1 < argc) z = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) sscanf(argv[++i], "%dx%d", &W, &H);
        else { fprintf(stderr, "usage: naphost [-s WxH] [-f ROM] [-z N] -o out.ppm file.nap\n"); return 2; }
    }
    if (i >= argc || W > MAXW || H > MAXH) {
        fprintf(stderr, "usage: naphost [-s WxH] [-f ROM] [-z N] -o out.ppm file.nap\n");
        return 2;
    }
    if (rom) {
        f = fopen(rom, "rb");
        if (!f || fseek(f, 0x3019, SEEK_SET) || fread(font, 1, sizeof font, f) != sizeof font) {
            perror(rom);
            return 1;
        }
        fclose(f);
        n.font = font;
    }
    nap_init(&n, &dev, W, H);
    f = strcmp(argv[i], "-") ? fopen(argv[i], "rb") : stdin;
    if (!f) { perror(argv[i]); return 1; }
    while ((c = getc(f)) != EOF)
        nap_putc(&n, c);
    nap_flush(&n);
    fclose(f);

    zx = z;
    zy = W > 2 * H ? 2 * z : z;
    f = fopen(out, "wb");
    if (!f) { perror(out); return 1; }
    fprintf(f, "P6\n%d %d\n255\n", W * zx, H * zy);
    for (y = 0; y < H * zy; y++)
        for (x = 0; x < W * zx; x++) {
            struct nap_rgb *p = &n.pal[pix[y / zy][x / zx]];
            putc(p->r, f); putc(p->g, f); putc(p->b, f);
        }
    fclose(f);
    return 0;
}
