/*
 * qnxfs - read and write the ICON's QNX 2 file system on diskettes (and on
 * hard-disk images), from ELKS or from a PC.
 *
 *   qnxfs ls [-l] DEV [PATH]          list a folder (default /)
 *   qnxfs cat DEV PATH                print a text file (RS line ends -> LF)
 *   qnxfs get [-t] [-r] DEV PATH [LOCAL]   copy a file (or, with -r, a folder) out
 *   qnxfs put [-t] [-x] [-f] DEV LOCAL [PATH]   copy a file onto the disk
 *   qnxfs mkdir DEV PATH              make a folder
 *   qnxfs rm DEV PATH                 delete a file or an empty folder
 *   qnxfs df DEV                      free space
 *   qnxfs check DEV                   check the folders against the bitmap
 *   qnxfs dinit DEV [KB]              make an empty QNX diskette (default 640 KB)
 *
 * DEV is a device such as /dev/fd0 or an image file. A hard-disk image's first
 * QNX partition is used (-p N for another). -t converts text: QNX ends lines
 * with RS (0x1E), the host with LF. -x makes a file runnable on the ICON.
 * -f replaces a file that is already there.
 *
 * The format, as the ICON's QNX 2.05 writes it (all numbers little-endian,
 * blocks of 512 bytes numbered from 1):
 *
 *   A file is a chain of extents: runs of blocks. The first block of each
 *   extent starts with a 16-byte header: previous extent, next extent (0 =
 *   none), bytes of the file in this extent, blocks in it minus one. The
 *   file's bytes follow, running on into the extent's other blocks. The
 *   size of a file is the sum of its extents' byte counts. QNX makes no
 *   extent longer than 128 blocks (65,520 bytes); its chkfsys rejects them.
 *
 *   A folder is a file: 4 bytes (the first block of the folder that holds
 *   its entry, 16 bits, and that entry's number, 16 bits), then 48-byte
 *   entries, which may run across extents:
 *      0   status: 0x40 in use, 0x10 modified since backed up; 0 = free
 *      1   first extent's block           5   last extent's block
 *      9   blocks used minus one         13   number of extents (16 bits)
 *     15   owner group, member           17   (7 bytes, 0)
 *     24   group, other, owner permissions (owner | 0x20 = a folder)
 *          file: r 1, w 2, a 4, e 8, m 0x10   folder: r 1, c 4, b 8, m 0x10
 *     27   date: (year-1980)<<12 | month<<8 | day<<1 | pm, then the
 *          seconds since midnight or noon (two 16-bit words)
 *     31   name, up to 16 characters and a 0
 *
 *   Block 1 is a small folder of its own: entry 0 holds the volume's date,
 *   entry 1 is the root folder's entry. The root folder (block 3 on a
 *   diskette) has the file "bitmap", which starts at block 2: one bit per
 *   block, block 1 = bit 0 of byte 0, 1 = in use. Bits past the end of the
 *   volume are 1. A 640 KB ICON diskette is 80 tracks x 2 sides x 8 sectors
 *   = 1280 blocks, with no boot sector.
 *
 * Copyright (c) 2026 the icon-elks authors. MIT licence.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>

#define BS      512
#define HDR     16
#define ESZ     48
#define S_USED  0x40
#define S_MOD   0x10
#define P_DIR   0x20
#define MAXEXT  128                     /* blocks in an extent, as QNX makes them */

typedef unsigned char u8;

static int fd = -1;
static long base;                       /* byte offset of block 1 */
static long nblocks;                    /* blocks in the volume */
static u8 *bitmap;                      /* the bitmap file's bytes */
static long bmbytes;
static int bmdirty, writing;
static const char *prog = "qnxfs";

/* ---- little-endian fields ---- */
static unsigned g16(const u8 *p) { return p[0] | (unsigned)p[1] << 8; }
static long g32(const u8 *p) { return (long)g16(p) | (long)g16(p + 2) << 16; }
static void p16(u8 *p, unsigned v) { p[0] = v; p[1] = v >> 8; }
static void p32(u8 *p, long v) { p16(p, (unsigned)v); p16(p + 2, (unsigned)(v >> 16)); }

static void die(const char *a, const char *b)
{
    fprintf(stderr, "%s: %s%s%s\n", prog, a, b ? ": " : "", b ? b : "");
    exit(1);
}

static void die_open(const char *dev)
{
    if (errno == EROFS) die(dev, "write-protected, so nothing was changed");
    die("can't open", dev);
}

/* ---- blocks, through a small write-back cache ---- */
#define NCACHE 4
static struct { long blk; int dirty; unsigned age; u8 d[BS]; } cache[NCACHE];
static unsigned clock_;

static void io(long blk, u8 *buf, int wr)
{
    if (blk < 1 || blk > nblocks)
        die("block out of range (damaged file system?)", NULL);
    if (lseek(fd, base + (blk - 1) * BS, SEEK_SET) < 0 ||
        (wr ? write(fd, buf, BS) : read(fd, buf, BS)) != BS)
        die(wr ? "write error" : "read error", NULL);
}

static u8 *blk_get(long blk, int wr)
{
    int i, v = 0;
    for (i = 0; i < NCACHE; i++)
        if (cache[i].blk == blk)
            goto hit;
    for (i = 1; i < NCACHE; i++)
        if (cache[i].age < cache[v].age)
            v = i;
    i = v;
    if (cache[i].blk && cache[i].dirty)
        io(cache[i].blk, cache[i].d, 1);
    cache[i].blk = blk;
    cache[i].dirty = 0;
    if (wr == 2)
        memset(cache[i].d, 0, BS);      /* a new block: no need to read it */
    else
        io(blk, cache[i].d, 0);
hit:
    cache[i].age = ++clock_;
    if (wr)
        cache[i].dirty = 1;
    return cache[i].d;
}

static void flush(void)
{
    int i;
    for (i = 0; i < NCACHE; i++)
        if (cache[i].blk && cache[i].dirty) {
            io(cache[i].blk, cache[i].d, 1);
            cache[i].dirty = 0;
        }
}

/* ---- extents and streams ---- */

/* Read (wr 0) or write (wr 1) n bytes at pos of the file whose first extent
 * is at first. Writing never goes past the extent's own byte count. */
static void stream_rw(long first, long pos, u8 *buf, int n, int wr)
{
    long b = first, size, at;
    u8 *h;
    while (n > 0) {
        if (!b)
            die("past the end of a file (damaged file system?)", NULL);
        h = blk_get(b, 0);
        size = g32(h + 8);
        if (pos >= size) {
            pos -= size;
            b = g32(h + 4);
            continue;
        }
        at = pos + HDR;                 /* byte offset from the extent's start */
        {
            long blk = b + at / BS;
            int off = (int)(at % BS), k = BS - off;
            u8 *d;
            if (k > n) k = n;
            if (k > size - pos) k = (int)(size - pos);
            d = blk_get(blk, wr);
            if (wr) memcpy(d + off, buf, k);
            else memcpy(buf, d + off, k);
            buf += k; pos += k; n -= k;
        }
    }
}

static long file_size(long first, long *exts)
{
    long s = 0, n = 0;
    while (first) {
        u8 *h = blk_get(first, 0);
        s += g32(h + 8);
        first = g32(h + 4);
        if (++n > nblocks) die("extent loop (damaged file system?)", NULL);
    }
    if (exts) *exts = n;
    return s;
}

/* ---- the bitmap ---- */
static int bm_get(long b) { b--; return bitmap[b >> 3] >> (b & 7) & 1; }
static void bm_set(long b, int v)
{
    b--;
    if (v) bitmap[b >> 3] |= 1 << (b & 7);
    else bitmap[b >> 3] &= ~(1 << (b & 7));
    bmdirty = 1;
}

static long free_blocks(void)
{
    long b, n = 0;
    for (b = 1; b <= nblocks; b++)
        if (!bm_get(b)) n++;
    return n;
}

/* ---- opening a volume ---- */
static long bmfirst;                    /* the bitmap file's first block */

static int looks_qnx(long off)
{
    u8 b[BS];
    if (lseek(fd, off, SEEK_SET) < 0 || read(fd, b, BS) != BS)
        return 0;
    return g32(b) == 0 && g32(b + 4) == 0 && g32(b + 8) == 100 && g32(b + 12) == 0 &&
           b[0x44] & S_USED && b[0x44 + 26] & P_DIR && g32(b + 0x45) > 1;
}

static void open_vol(const char *dev, int part, int wr)
{
    u8 b[BS], ent[ESZ];
    long rootdir, pos, n;
    int i, k = 0;

    writing = wr;
    fd = open(dev, wr ? O_RDWR : O_RDONLY);
    if (fd < 0) die_open(dev);
    base = -1;
    if (!part && looks_qnx(0))
        base = 0;
    else if (lseek(fd, 0, SEEK_SET) >= 0 && read(fd, b, BS) == BS &&
             b[510] == 0x55 && b[511] == 0xAA)
        /* A hard disk: a PC-style partition table, QNX 2 types 07-09.
         * Release 4.10 stores starts 1-based, release 5.00 0-based. */
        for (i = 0; i < 4 && base < 0; i++) {
            u8 *e = b + 0x1BE + 16 * i;
            long start = g32(e + 8);
            if (e[4] < 7 || e[4] > 9 || start < 1 || (part && ++k != part))
                continue;
            if (looks_qnx(start * BS)) base = start * BS;
            else if (looks_qnx((start - 1) * BS)) base = (start - 1) * BS;
        }
    if (base < 0)
        die(dev, "no QNX 2 file system here (an empty diskette needs `qnxfs dinit')");
    /* the root folder's entry, then the bitmap's entry in it */
    nblocks = 0x7fffffffL / BS;         /* until the bitmap says */
    rootdir = g32(blk_get(1, 0) + 0x45);
    n = file_size(rootdir, NULL);
    for (pos = 4; pos + ESZ <= n; pos += ESZ) {
        stream_rw(rootdir, pos, ent, ESZ, 0);
        if (ent[0] & S_USED && !strcmp((char *)ent + 31, "bitmap")) {
            bmfirst = g32(ent + 1);
            break;
        }
    }
    if (!bmfirst) die(dev, "no bitmap in the root folder");
    bmbytes = file_size(bmfirst, &pos);
    if (pos != 1) die(dev, "the bitmap is in pieces; not supported");
    if (bmbytes > (sizeof(int) == 2 ? 32767L : 0x7fffffffL) ||
        !(bitmap = malloc((size_t)bmbytes)))
        die(dev, "the bitmap is too big for memory");
    stream_rw(bmfirst, 0, bitmap, (int)bmbytes, 0);
    /* bits past the end of the volume are 1, so they are never handed out */
    nblocks = bmbytes * 8;
}

static void close_vol(void)
{
    if (writing) {
        if (bmdirty)
            stream_rw(bmfirst, 0, bitmap, (int)bmbytes, 1);
        flush();
        sync();
    }
    close(fd);
}

/* ---- dates ---- */
static void qdate(u8 *p, time_t t)
{
    struct tm *tm = localtime(&t);
    int y = tm->tm_year + 1900 - 1980;
    long s = tm->tm_hour * 3600L + tm->tm_min * 60 + tm->tm_sec;
    int pm = s >= 43200L;
    if (y < 0) y = 0;
    if (y > 15) y = 14;     /* QNX 2 keeps 1980-1995; the ICON's clock says 1994 */
    p16(p, (unsigned)(y << 12 | (tm->tm_mon + 1) << 8 | tm->tm_mday << 1 | pm));
    p16(p + 2, (unsigned)(s - (pm ? 43200L : 0)));
}

static void show_date(const u8 *p)
{
    unsigned d = g16(p);
    long s = (long)g16(p + 2) + (d & 1 ? 43200L : 0);
    printf("%04u-%02u-%02u %02ld:%02ld", 1980 + (d >> 12), d >> 8 & 15, d >> 1 & 31,
           s / 3600, s / 60 % 60);
}

/* ---- folders ---- */
struct loc { long dir; long idx; };     /* folder's first block, entry number */

static void ent_rw(struct loc *l, u8 *e, int wr)
{
    stream_rw(l->dir, 4 + l->idx * ESZ, e, ESZ, wr);
}

static long dir_count(long dir) { return (file_size(dir, NULL) - 4) / ESZ; }

static int valid_name(const char *s)
{
    int n = 0;
    for (; *s; s++, n++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') ||
              (*s >= '0' && *s <= '9') || *s == '_' || *s == '.' || *s == '$'))
            return 0;
    return n >= 1 && n <= 16;
}

/* Find name in folder dir; 1 if found (entry in e, place in l). */
static int dir_find(long dir, const char *name, u8 *e, struct loc *l)
{
    long i, n = dir_count(dir);
    l->dir = dir;
    for (i = 0; i < n; i++) {
        l->idx = i;
        ent_rw(l, e, 0);
        if (e[0] & S_USED && !strncmp((char *)e + 31, name, 17))
            return 1;
    }
    return 0;
}

/* Look up path. Returns 1 and the entry if it exists. If the last part
 * doesn't exist but its folder does, returns 0 with *parent = that folder's
 * entry place and *last = the last name. Dies otherwise. */
static int lookup(const char *path, u8 *e, struct loc *l, struct loc *parent, char *last)
{
    char part[40];
    const char *p = path;
    struct loc here;
    /* drive prefixes as QNX writes them: [1]2:/x or 2:/x */
    if (*p == '[') { while (*p && *p != ']') p++; if (*p) p++; }
    if (*p >= '0' && *p <= '9' && p[1] == ':') p += 2;
    here.dir = 1; here.idx = 1;         /* the root's entry, in block 1 */
    ent_rw(&here, e, 0);
    *l = here;
    for (;;) {
        int n = 0;
        while (*p == '/') p++;
        if (!*p) return 1;
        while (*p && *p != '/') {
            if (n < 39) part[n++] = *p;
            p++;
        }
        part[n] = 0;
        if (!(e[26] & P_DIR)) die(path, "not a folder");
        if (parent) *parent = *l;
        if (last) strcpy(last, part);
        if (!dir_find(g32(e + 1), part, e, l)) {
            while (*p == '/') p++;
            if (*p || !last) die(path, "not found");
            return 0;
        }
    }
}

/* ---- allocating ---- */

/* Grow a stream's last extent by up to want bytes of room, or add an extent.
 * owner is the stream's entry, which is updated. Returns the new last block. */
static long first_free(long from)
{
    long b;
    for (b = from; b <= nblocks; b++)
        if (!bm_get(b)) return b;
    die("the disk is full", NULL);
    return 0;
}

/* Append n bytes from buf to the folder whose entry is at l (entry e). */
static void dir_append(struct loc *l, u8 *e, u8 *buf, int n)
{
    long last = g32(e + 5);
    u8 *h;
    while (n > 0) {
        long size, cap, nb;
        int k;
        h = blk_get(last, 0);
        size = g32(h + 8);
        nb = g32(h + 12) + 1;
        cap = nb * BS - HDR;
        if (size == cap) {
            /* full: take the next block if it is free, else a new extent */
            long nxt = last + nb;
            if (nb < MAXEXT && nxt <= nblocks && !bm_get(nxt)) {
                bm_set(nxt, 1);
                blk_get(nxt, 2);
                h = blk_get(last, 1);
                p32(h + 12, nb);
            } else {
                long nb2 = first_free(1);
                u8 *h2;
                bm_set(nb2, 1);
                h2 = blk_get(nb2, 2);
                p32(h2, last);
                h = blk_get(last, 1);
                p32(h + 4, nb2);
                p16(e + 13, g16(e + 13) + 1);
                p32(e + 5, nb2);
                last = nb2;
            }
            p32(e + 9, g32(e + 9) + 1);
            continue;
        }
        k = n;
        if (k > cap - size) k = (int)(cap - size);
        h = blk_get(last, 1);
        p32(h + 8, size + k);
        stream_rw(last, size, buf, k, 1);
        buf += k;
        n -= k;
    }
    ent_rw(l, e, 1);
}

/* Put a new entry e into folder dl (its entry de). Returns its place. */
static struct loc dir_add(struct loc *dl, u8 *de, u8 *e)
{
    long i, dir = g32(de + 1), n = dir_count(dir), del = -1;
    struct loc l;
    u8 t[ESZ];
    l.dir = dir;
    for (i = 0; i < n; i++) {
        int j;
        l.idx = i;
        ent_rw(&l, t, 0);
        if (t[0] & S_USED) continue;
        for (j = 0; j < ESZ && !t[j]; j++) ;
        if (j == ESZ) { ent_rw(&l, e, 1); return l; }   /* an empty slot */
        if (del < 0) del = i;                           /* a deleted entry */
    }
    if (del >= 0) {
        l.idx = del;
        ent_rw(&l, e, 1);
        return l;
    }
    dir_append(dl, de, e, ESZ);
    l.idx = n;
    return l;
}

static void free_file(long first)
{
    while (first) {
        u8 *h = blk_get(first, 0);
        long nb = g32(h + 12) + 1, nxt = g32(h + 4), b;
        for (b = 0; b < nb; b++) bm_set(first + b, 0);
        first = nxt;
    }
}

/* ---- commands ---- */
static int text_mode;

static void perms(char *s, int v, int dir)
{
    const char *l = dir ? "r-cbm" : "rwaem";
    int i;
    for (i = 0; i < 5; i++)
        s[i] = v >> i & 1 ? l[i] : '-';
    s[5] = 0;
}

static void ls_entry(u8 *e, int lng)
{
    char o[6], g[6], x[6];
    int dir = e[26] & P_DIR;
    if (lng) {
        perms(o, e[26], dir); perms(g, e[24], dir); perms(x, e[25], dir);
        if (dir) printf("%8s ", "");
        else printf("%8ld ", file_size(g32(e + 1), NULL));
        show_date(e + 27);
        printf(" %3u.%-3u %s %s %s ", e[15], e[16], o, g, x);
    }
    printf("%s%s\n", e + 31, dir ? "/" : "");
}

static int cmd_ls(int lng, const char *path)
{
    u8 e[ESZ];
    struct loc l;
    long i, n, dir;
    lookup(path, e, &l, NULL, NULL);
    if (!(e[26] & P_DIR)) { ls_entry(e, lng); return 0; }
    dir = g32(e + 1);
    n = dir_count(dir);
    for (i = 0; i < n; i++) {
        l.dir = dir; l.idx = i;
        ent_rw(&l, e, 0);
        if (e[0] & S_USED) ls_entry(e, lng);
    }
    return 0;
}

static void copy_out(u8 *e, int out)
{
    long first = g32(e + 1), size = file_size(first, NULL), pos;
    u8 buf[BS];
    for (pos = 0; pos < size; ) {
        int k = size - pos > BS ? BS : (int)(size - pos), i;
        stream_rw(first, pos, buf, k, 0);
        if (text_mode)
            for (i = 0; i < k; i++)
                if (buf[i] == 0x1E) buf[i] = '\n';
        if (write(out, buf, k) != k) die("write error", NULL);
        pos += k;
    }
}

static void get_tree(u8 *e, const char *local)
{
    if (e[26] & P_DIR) {
        long i, dir = g32(e + 1), n = dir_count(dir);
        char *sub = malloc(strlen(local) + 20);
        struct loc l;
        u8 c[ESZ];
        if (!sub) die("out of memory", NULL);
        mkdir(local, 0777);
        for (i = 0; i < n; i++) {
            l.dir = dir; l.idx = i;
            ent_rw(&l, c, 0);
            if (!(c[0] & S_USED)) continue;
            sprintf(sub, "%s/%s", local, (char *)c + 31);
            get_tree(c, sub);
        }
        free(sub);
    } else {
        int out = open(local, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (out < 0) die("can't create", local);
        copy_out(e, out);
        close(out);
        printf("%s\n", local);
    }
}

static const char *base_name(const char *p)
{
    const char *s = strrchr(p, '/');
    return s ? s + 1 : p;
}

static int cmd_get(int rec, const char *path, const char *local)
{
    u8 e[ESZ];
    struct loc l;
    lookup(path, e, &l, NULL, NULL);
    if (e[26] & P_DIR) {
        if (!rec) die(path, "a folder (use -r)");
        get_tree(e, local ? local : (e[31] ? (char *)e + 31 : "qnx"));
        return 0;
    }
    if (!local || !strcmp(local, "-")) {
        copy_out(e, 1);
        return 0;
    }
    {
        struct stat st;
        char *buf = NULL;
        if (stat(local, &st) == 0 && S_ISDIR(st.st_mode)) {
            buf = malloc(strlen(local) + 20);
            if (!buf) die("out of memory", NULL);
            sprintf(buf, "%s/%s", local, (char *)e + 31);
            local = buf;
        }
        get_tree(e, local);
        free(buf);
    }
    return 0;
}

static void new_entry(u8 *e, const char *name, int dir, int exec)
{
    memset(e, 0, ESZ);
    e[0] = S_USED | S_MOD;
    e[15] = e[16] = 255;                /* owner: the superuser, 255.255 */
    if (dir) {
        e[24] = e[25] = P_DIR | 1;      /* group, other: r */
        e[26] = P_DIR | 0x15;           /* owner: rc-m */
    } else {
        e[24] = e[25] = exec ? 0x09 : 0x01;    /* r (and e) */
        e[26] = exec ? 0x1F : 0x17;     /* rwa-m (and e) */
    }
    qdate(e + 27, time(NULL));
    strncpy((char *)e + 31, name, 16);
}

/* Bytes of the local file as it will be stored. */
static long stored_size(int in)
{
    u8 buf[BS];
    long n = 0;
    int k, i, cr = 0;
    while ((k = read(in, buf, BS)) > 0) {
        if (!text_mode) { n += k; continue; }
        for (i = 0; i < k; i++) {
            if (cr && buf[i] != '\n') n++;      /* a lone CR stays */
            cr = buf[i] == '\r';
            if (!cr) n++;
        }
    }
    if (cr) n++;
    lseek(in, 0, SEEK_SET);
    return n;
}

/* Next stored byte from in, or -1. */
static u8 ibuf[BS];
static int ik, ii;

static int next_byte(int in)
{
    int c;
    if (ii >= ik) {
        ik = read(in, ibuf, BS);
        ii = 0;
        if (ik <= 0) { ik = 0; return -1; }
    }
    c = ibuf[ii++];
    if (text_mode) {
        if (c == '\n') return 0x1E;
        if (c == '\r') {
            if (ii >= ik) {
                ik = read(in, ibuf, BS);
                ii = 0;
                if (ik <= 0) { ik = 0; return '\r'; }
            }
            if (ibuf[ii] == '\n') { ii++; return 0x1E; }
        }
    }
    return c;
}

static int cmd_put(int force, int exec, const char *local, const char *path)
{
    u8 e[ESZ], pe[ESZ];
    struct loc l, pl;
    char name[40];
    long size, left, prev = 0, first = 0, total = 0, nx = 0;
    int in = open(local, O_RDONLY), found;
    struct stat st;

    if (in < 0) die("can't open", local);
    if (fstat(in, &st) == 0 && S_ISDIR(st.st_mode)) die(local, "a folder");
    if (!path) path = "/";
    found = lookup(path, e, &l, &pl, name);
    if (found && e[26] & P_DIR) {
        /* into that folder, under the local file's name */
        pl = l;
        strcpy(name, base_name(local));
        found = dir_find(g32(e + 1), name, e, &l);
    }
    if (!valid_name(name))
        die(name, "QNX names are 1-16 of A-Z a-z 0-9 _ . $");
    ent_rw(&pl, pe, 0);
    if (found) {
        if (e[26] & P_DIR) die(name, "a folder is there");
        if (!force) die(name, "already there (use -f to replace it)");
        free_file(g32(e + 1));
        e[0] = 0;
        ent_rw(&l, e, 1);
    }
    size = stored_size(in);
    /* the data, in runs of free blocks */
    left = size;
    do {
        long b = first_free(1), nb = 0, want = (left + HDR + BS - 1) / BS, pos = 0;
        u8 *h;
        if (want < 1) want = 1;
        while (nb < want && nb < MAXEXT && b + nb <= nblocks && !bm_get(b + nb)) {
            bm_set(b + nb, 1);
            nb++;
        }
        {
            long here = (nb * BS - HDR < left) ? nb * BS - HDR : left;
            h = blk_get(b, 2);
            p32(h, prev);
            p32(h + 8, here);
            p32(h + 12, nb - 1);
            for (pos = 0; pos < here; ) {
                long at = pos + HDR;
                int off = (int)(at % BS);
                u8 *d = blk_get(b + at / BS, off ? 1 : 2);
                for (; off < BS && pos < here; off++, pos++) {
                    int c = next_byte(in);
                    if (c < 0) die(local, "changed while being copied");
                    d[off] = (u8)c;
                }
            }
            if (prev) { h = blk_get(prev, 1); p32(h + 4, b); }
            left -= here;
        }
        if (!first) first = b;
        prev = b;
        total += nb;
        nx++;
    } while (left > 0);
    close(in);
    new_entry(e, name, 0, exec);
    p32(e + 1, first);
    p32(e + 5, prev);
    p32(e + 9, total - 1);
    p16(e + 13, (unsigned)nx);
    dir_add(&pl, pe, e);
    return 0;
}

static int cmd_mkdir(const char *path)
{
    u8 e[ESZ], pe[ESZ], *h;
    struct loc l, pl, at;
    char name[40];
    long b;
    if (lookup(path, e, &l, &pl, name)) die(path, "already there");
    if (!valid_name(name)) die(name, "QNX names are 1-16 of A-Z a-z 0-9 _ . $");
    ent_rw(&pl, pe, 0);
    b = first_free(1);
    bm_set(b, 1);
    new_entry(e, name, 1, 0);
    p32(e + 1, b);
    p32(e + 5, b);
    p16(e + 13, 1);
    /* write the folder's block before its entry, then point it at the entry */
    h = blk_get(b, 2);
    p32(h + 8, 4 + 10 * ESZ);           /* room for 10 entries, as QNX makes it */
    at = dir_add(&pl, pe, e);
    h = blk_get(b, 1);
    p16(h + HDR, (unsigned)at.dir);
    p16(h + HDR + 2, (unsigned)at.idx);
    return 0;
}

static int cmd_rm(const char *path)
{
    u8 e[ESZ];
    struct loc l;
    lookup(path, e, &l, NULL, NULL);
    if (l.dir == 1) die(path, "the root folder can't be deleted");
    if (!strcmp((char *)e + 31, "bitmap") && l.dir == g32(blk_get(1, 0) + 0x45))
        die(path, "the bitmap can't be deleted");
    if (e[26] & P_DIR) {
        long i, dir = g32(e + 1), n = dir_count(dir);
        struct loc c;
        u8 t[ESZ];
        for (i = 0; i < n; i++) {
            c.dir = dir; c.idx = i;
            ent_rw(&c, t, 0);
            if (t[0] & S_USED) die(path, "the folder isn't empty");
        }
    }
    free_file(g32(e + 1));
    e[0] = 0;                           /* QNX keeps the rest, for undelete */
    ent_rw(&l, e, 1);
    return 0;
}

/* check: every block in use once, the bitmap agrees */
static u8 *seen;
static long problems;

static void mark(long b, const char *what)
{
    b--;
    if (seen[b >> 3] & 1 << (b & 7)) {
        printf("block %ld used twice (%s)\n", b + 1, what);
        problems++;
    }
    seen[b >> 3] |= 1 << (b & 7);
}

static void check_file(u8 *e, const char *path, long *files, long *dirs)
{
    long b = g32(e + 1), prev = 0, nx = 0, tot = 0, last = 0;
    while (b) {
        u8 *h = blk_get(b, 0);
        long nb = g32(h + 12) + 1, i;
        if (g32(h) != prev) { printf("%s: extent %ld links back wrongly\n", path, b); problems++; }
        if (g32(h + 8) > nb * BS - HDR) { printf("%s: extent %ld too full\n", path, b); problems++; }
        if (nb > MAXEXT) { printf("%s: extent %ld longer than %d blocks\n", path, b, MAXEXT); problems++; }
        for (i = 0; i < nb; i++) mark(b + i, path);
        prev = last = b;
        b = g32(h + 4);
        nx++;
        tot += nb;
    }
    if (last != g32(e + 5) || nx != (long)g16(e + 13) || tot - 1 != g32(e + 9)) {
        printf("%s: entry disagrees with its extents\n", path);
        problems++;
    }
    if (e[26] & P_DIR) {
        long i, dir = g32(e + 1), n = dir_count(dir);
        struct loc l;
        u8 c[ESZ];
        char *sub = malloc(strlen(path) + 20);
        (*dirs)++;
        for (i = 0; i < n; i++) {
            l.dir = dir; l.idx = i;
            ent_rw(&l, c, 0);
            if (!(c[0] & S_USED)) continue;
            sprintf(sub, "%s/%s", path, (char *)c + 31);
            check_file(c, sub, files, dirs);
        }
        free(sub);
    } else
        (*files)++;
}

static int cmd_check(void)
{
    u8 e[ESZ];
    struct loc l;
    long b, files = 0, dirs = 0, bad = 0;
    seen = calloc(1, (size_t)bmbytes);
    if (!seen) die("out of memory", NULL);
    mark(1, "block 1");
    l.dir = 1; l.idx = 1;
    ent_rw(&l, e, 0);
    check_file(e, "", &files, &dirs);
    for (b = 1; b <= nblocks; b++) {
        int s = seen[(b - 1) >> 3] >> ((b - 1) & 7) & 1;
        if (s && !bm_get(b)) { printf("block %ld in use but free in the bitmap\n", b); problems++; }
        if (!s && bm_get(b)) bad++;
    }
    printf("%ld files, %ld folders, %ld of %ld blocks free", files, dirs - 1,
           free_blocks(), nblocks);
    if (bad) printf(", %ld blocks marked used but in no file", bad);
    printf("; %s\n", problems ? "PROBLEMS" : "clean");
    return problems ? 1 : 0;
}

/* dinit: an empty volume of kb KB, as QNX's dinit writes a diskette */
static int cmd_dinit(const char *dev, long kb)
{
    long n = kb * 2, bm = (n + 7) / 8, bmb = (bm + HDR + BS - 1) / BS, b, root, i;
    u8 *d;
    time_t now = time(NULL);
    if (n < 16 || bm > 8192) die("unsupported size", NULL);
    fd = open(dev, O_RDWR | O_CREAT, 0666);
    if (fd < 0) die_open(dev);
    writing = 1;
    base = 0;
    nblocks = n;
    root = 2 + bmb;
    /* block 1: the volume's date, and the root folder's entry */
    d = blk_get(1, 2);
    p32(d + 8, 100);
    p16(d + 16, 1); p16(d + 18, 1);
    qdate(d + 0x14, now);
    d[0x44] = S_USED;
    p32(d + 0x45, root); p32(d + 0x49, root);
    p16(d + 0x51, 1);
    d[0x53] = d[0x54] = 255;
    d[0x5C] = d[0x5D] = d[0x5E] = P_DIR | 5;    /* rc for all */
    qdate(d + 0x5F, now);
    /* the bitmap, from block 2: the volume's blocks, then 1s to the end */
    d = blk_get(2, 2);
    p32(d + 8, bm);
    p32(d + 12, bmb - 1);
    for (i = 0; i < bmb * BS - HDR; i++) {
        long at = i + HDR, bit;
        int v = 0xFF;
        if (i < bm) {
            v = 0;
            for (bit = 0; bit < 8; bit++) {
                b = i * 8 + bit + 1;
                if (b <= root || b > n) v |= 1 << bit;
            }
        }
        blk_get(2 + at / BS, at % BS ? 1 : 2)[at % BS] = (u8)v;
    }
    /* the root folder: the bitmap's entry */
    d = blk_get(root, 2);
    p32(d + 8, 4 + ESZ);
    p16(d + 16, 1); p16(d + 18, 1);
    d += 20;
    d[0] = S_USED;
    p32(d + 1, 2); p32(d + 5, 2); p32(d + 9, bmb - 1);
    p16(d + 13, 1);
    d[15] = d[16] = 255;
    d[24] = d[25] = d[26] = 1;
    qdate(d + 27, now);
    strcpy((char *)d + 31, "bitmap");
    /* zero the rest, so an image file gets its full size */
    for (b = root + 1; b <= n; b++) blk_get(b, 2);
    flush();
    sync();
    close(fd);
    return 0;
}

static void usage(void)
{
    fprintf(stderr,
        "usage: qnxfs ls [-l] DEV [PATH]       list a folder\n"
        "       qnxfs cat DEV PATH             print a text file\n"
        "       qnxfs get [-t] [-r] DEV PATH [LOCAL]   copy out (-r: a folder)\n"
        "       qnxfs put [-t] [-x] [-f] DEV LOCAL [PATH]   copy in\n"
        "       qnxfs mkdir DEV PATH | rm DEV PATH | df DEV | check DEV\n"
        "       qnxfs dinit DEV [KB]           make an empty QNX disk (640)\n"
        "DEV: /dev/fd0 or an image (-p N: hard-disk partition N)\n"
        "-t: text, QNX's RS line ends <-> LF; -x: runnable; -f: replace\n");
    exit(2);
}

int main(int argc, char **argv)
{
    const char *cmd;
    int i, j, lng = 0, rec = 0, force = 0, exec = 0, part = 0, rc = 0;
    char *a[4];
    int na = 0;

    if (argc < 3) usage();
    cmd = argv[1];
    for (i = 2; i < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1]) {
            for (j = 1; argv[i][j]; j++)
                switch (argv[i][j]) {
                case 'l': lng = 1; break;
                case 'r': rec = 1; break;
                case 't': text_mode = 1; break;
                case 'f': force = 1; break;
                case 'x': exec = 1; break;
                case 'p':
                    if (++i >= argc) usage();
                    part = atoi(argv[i]);
                    goto next;
                default: usage();
                }
        } else if (na < 4)
            a[na++] = argv[i];
        else
            usage();
    next:;
    }
    if (na < 1) usage();
    if (!strcmp(cmd, "dinit"))
        return cmd_dinit(a[0], na > 1 ? atol(a[1]) : 640);
    if (!strcmp(cmd, "ls")) {
        open_vol(a[0], part, 0);
        rc = cmd_ls(lng, na > 1 ? a[1] : "/");
    } else if (!strcmp(cmd, "cat")) {
        if (na < 2) usage();
        text_mode = 1;
        open_vol(a[0], part, 0);
        rc = cmd_get(0, a[1], NULL);
    } else if (!strcmp(cmd, "get")) {
        if (na < 2) usage();
        open_vol(a[0], part, 0);
        rc = cmd_get(rec, a[1], na > 2 ? a[2] : NULL);
    } else if (!strcmp(cmd, "put")) {
        if (na < 2) usage();
        open_vol(a[0], part, 1);
        rc = cmd_put(force, exec, a[1], na > 2 ? a[2] : NULL);
    } else if (!strcmp(cmd, "mkdir")) {
        if (na < 2) usage();
        open_vol(a[0], part, 1);
        rc = cmd_mkdir(a[1]);
    } else if (!strcmp(cmd, "rm")) {
        if (na < 2) usage();
        open_vol(a[0], part, 1);
        rc = cmd_rm(a[1]);
    } else if (!strcmp(cmd, "df")) {
        open_vol(a[0], part, 0);
        printf("%ld of %ld blocks free (%ld KB)\n", free_blocks(), nblocks, free_blocks() / 2);
    } else if (!strcmp(cmd, "check")) {
        open_vol(a[0], part, 0);
        rc = cmd_check();
    } else
        usage();
    close_vol();
    return rc;
}
