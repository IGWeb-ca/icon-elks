/*
 * netbootd - ICONNET boot and disk server for ELKS on the Unisys ICON fileserver
 *
 * Answers two kinds of ARCNET packets (see PROTOCOL.md):
 *
 *  1. The ICON workstation ROM's boot request ("FF FF 00 03 n 00 s e g type").
 *     It is answered with /boot/ws_boot (the network ICON BIOS) in the ROM's
 *     own reply format, 224 bytes per packet, loaded at 7000:0000.
 *  2. Disk requests from that BIOS ('I' 'N' ...): INFO, READ and WRITE of
 *     256-byte half sectors. All workstations share the disks in /ws/default
 *     (fd.img is drive A:, hd.img drive C:), and what each one changes is
 *     kept in its own /ws/<node>/. See "disks" below.
 *  3. Print jobs from its kernel's /dev/lp, through the same BIOS (PRINT).
 *     They go in lpd's queue in /var/spool, and lpd is started for them.
 *  4. Messages (MSG): all-points bulletins and who is logged in where, for
 *     apb, who net and the workstations' shells (apps/net).
 *  5. Files (FS): the fileserver's directories, which workstations mount
 *     with "mount -t net" (ELKS fs/iconfs).
 *
 * ELKS runs programs in real mode, so this talks to the COM9026 directly:
 * ports F880 (status / interrupt mask) and F882 (command), buffer RAM byte n
 * at D800:2n (with the 1 MB memory card the ICON BIOS reports another
 * segment, see arc_find). It polls, and sleeps 20 ms at a time when the
 * network is quiet.
 *
 * usage: netbootd [-f] [-v] [-d wsdir] [-b bootfile]
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <arch/hdreg.h>
#include <dirent.h>
#include "iconnet.h"            /* apps/net */
#include "../elks/elks/include/linuxmt/iconfs.h"     /* the ICON patch */
#include <utime.h>

#define ARC_ST   0xF880
#define ARC_CMD  0xF882
#define RXPAGE   0x200          /* page 1 */
#define TXPAGE   0x000          /* page 0 */

#define BOOT_BLOCK 224          /* ROM reply payload per packet */
#define BOOT_SEG   0x0060       /* the ROM's own variables are at 7000:0 */
#define NP_HDR     12
#define MAXNODES   32           /* workstations, as on the ICON's QNX network */
#define SPOOL      "/var/spool"
#define LPD        "/bin/lpd"
#define FLOPPY     "/dev/fd0"
#define PIDFILE    "/tmp/netbootd.pid"

static unsigned char __far *arc = (unsigned char __far *)0xD8000000L;

static char *wsdir = "/ws";
static char *bootfile = "/boot/ws_boot";
static int verbose;

static void outb(unsigned char v, unsigned port)
{
    asm volatile ("outb %%al, %%dx" : : "a" (v), "d" (port));
}

/* v is all of AX: with only AL, the compiler sometimes tests AH instead */
static unsigned inb(unsigned port)
{
    unsigned v;
    asm volatile ("inb %%dx, %%al\n\txorb %%ah, %%ah" : "=a" (v) : "d" (port));
    return v;
}

/* Copy between our own data and far memory, n even. */
static void far_move(void __far *to, const void __far *from, unsigned n)
{
    unsigned di = (unsigned)(unsigned long)to, si = (unsigned)(unsigned long)from;

    n /= 2;
    asm volatile ("push %%ds\n\tpush %%es\n\tmov %3, %%es\n\tmov %4, %%ds\n\tcld\n\t"
                  "rep movsw\n\tpop %%es\n\tpop %%ds"
                  : "+D" (di), "+S" (si), "+c" (n)
                  : "a" ((unsigned)((unsigned long)to >> 16)),
                    "d" ((unsigned)((unsigned long)from >> 16)) : "memory", "cc");
}

#define RAM(n)  arc[(unsigned)(n) << 1]

/*
 * Where the COM9026 RAM is: the ICON BIOS knows (INT 10h AX=4003h gives its
 * segment in AX and CX = 'IC'). It moves to the 80186's mid-range chip
 * selects with the CEMCORP 1 MB card, as on an ICON2 network's fileserver.
 * Returns 0 on an ICON2 (DX = 1), which this server does not drive: its
 * COM9026 has other ports, and D8000 is ordinary memory there.
 */
static int arc_find(void)
{
    unsigned ax = 0x4003, cx = 0, dx = 0;

    asm volatile ("push %%es\n\tpush %%bp\n\tint $0x10\n\tpop %%bp\n\tpop %%es"
                  : "+a" (ax), "+c" (cx), "+d" (dx) : : "bx", "si", "di", "memory", "cc");
    if (cx == ('C' << 8 | 'I') && dx == 0 && ax)
        arc = (unsigned char __far *)((unsigned long)ax << 16);
    return !(cx == ('C' << 8 | 'I') && dx == 1);
}

static void nlog(const char *fmt, ...);

/* ---- low level ---- */

static void rx_enable(void)
{
    outb(0x8C, ARC_CMD);        /* receive into page 1, broadcasts too */
}

/* Send n bytes to node did from TX page 0. Returns 1 if acknowledged. */
static int arc_send(int did, unsigned char *data, int n)
{
    unsigned start, i;
    unsigned long polls;
    time_t t0;

    t0 = time(NULL);
    while (!(inb(ARC_ST) & 0x01)) {     /* previous transmit still going */
        if (time(NULL) - t0 > 2) {
            outb(0x01, ARC_CMD);
            break;
        }
    }
    RAM(TXPAGE + 1) = did;
    if (n <= 253) {
        start = 256 - n;
        RAM(TXPAGE + 2) = start;
    } else {
        start = 512 - n;
        RAM(TXPAGE + 2) = 0;
        RAM(TXPAGE + 3) = start;
    }
    for (i = 0; i < n; i++)
        RAM(TXPAGE + start + i) = data[i];
    outb(0x03, ARC_CMD);
    for (polls = 0; polls < 60000L; polls++) {  /* about half a second */
        unsigned char st = inb(ARC_ST);
        if (st & 0x01)
            return (st & 0x02) != 0;
    }
    outb(0x01, ARC_CMD);        /* the node stopped listening */
    return 0;
}

/* ---- boot (the ROM's protocol) ---- */

static void put16(unsigned char *p, unsigned v)
{
    p[0] = v;
    p[1] = v >> 8;
}

static unsigned get16(unsigned char *p)
{
    return p[0] | (p[1] << 8);
}

static unsigned long get32(unsigned char *p)
{
    return get16(p) | ((unsigned long)get16(p + 2) << 16);
}

static void put32(unsigned char *p, unsigned long v)
{
    put16(p, (unsigned)v);
    put16(p + 2, (unsigned)(v >> 16));
}

static void boot_reply(int node, int type)
{
    char path[64];
    unsigned char pkt[256];
    unsigned len, nblocks, b, entry, bx;
    struct stat st;
    int fd;

    sprintf(path, "%s.%d", bootfile, type);
    fd = open(path, O_RDONLY);
    if (fd < 0)
        fd = open(bootfile, O_RDONLY);
    if (fd < 0) {
        nlog("node %d: boot request (type %d), but no %s\n", node, type, bootfile);
        return;
    }
    if (fstat(fd, &st) < 0 || st.st_size > 0x2000 || read(fd, pkt, 16) != 16 ||
        memcmp(pkt + 3, "ICONBIOS", 8) != 0 || get16(pkt + 11) == 0) {
        nlog("%s is not a network ICON BIOS\n", bootfile);
        close(fd);
        return;
    }
    len = st.st_size;                 /* all of it: the BIOS's variables are in there */
    nblocks = (len + BOOT_BLOCK - 1) / BOOT_BLOCK;
    entry = get16(pkt + 11);
    bx = get16(pkt + 13);
    nlog("node %d: boot request (type %d), sending %u bytes\n", node, type, len);
    lseek(fd, 0L, SEEK_SET);
    for (b = 0; b < nblocks; b++) {
        unsigned off = b * BOOT_BLOCK;
        unsigned cnt = len - off < BOOT_BLOCK ? len - off : BOOT_BLOCK;
        memset(pkt, 0xFF, 6);
        pkt[6] = 'b';
        pkt[7] = 'b';
        pkt[8] = type;
        put16(pkt + 9, b);
        put16(pkt + 11, b == nblocks - 1);      /* last block */
        put16(pkt + 13, BOOT_SEG);
        put16(pkt + 15, off);
        put16(pkt + 17, cnt);
        put16(pkt + 19, entry);
        put16(pkt + 21, BOOT_SEG);
        put16(pkt + 23, bx);
        put16(pkt + 25, BOOT_SEG);
        put16(pkt + 27, 0);
        if (read(fd, pkt + 29, cnt) != cnt) {
            nlog("can't read %s\n", bootfile);
            break;
        }
        if (!arc_send(node, pkt, 29 + cnt)) {
            nlog("node %d: stopped listening at block %u\n", node, b);
            break;
        }
    }
    close(fd);
}

/* ---- disks ---- */

/*
 * A LEXICON with 512 KB has little memory left for the programs run on it, so
 * this one keeps no big tables: what it needs for the workstations is
 * allocated when they start.
 *
 * A workstation's drive is one of two things:
 *
 *  - Its own file /ws/<node>/hd.img (or fd.img), if there is one: an ordinary
 *    disk image.
 *  - Else the shared /ws/default/hd.img, which is never written, with the
 *    blocks this workstation has changed in /ws/<node>/hd.own. So a new
 *    workstation starts at once, and takes only the room its own files need.
 *
 * hd.own is as long as the disk, but a block that was never written takes no
 * room in it (a hole). After the disk come a map, one bit for each KB that is
 * in this file, and a struct own_end, which ties it to the hd.img it belongs
 * to: with another one, the two would not fit together.
 *
 * The maps are kept in memory, so that reading the shared disk takes no more
 * than that: with many workstations the buffer cache is soon too small for
 * their own files' directories and block lists.
 */
enum { NONE, PLAIN, SHARED };

#define MAPMAX         512      /* bytes: shared disks of 4 MB together */
#define MAPLEN(total)  ((unsigned)(((total) + 15) / 16))

struct own_end {
    char magic[4];              /* "OWN1" */
    unsigned long total;        /* sectors */
    unsigned long mtime;        /* of the shared image */
};

struct ws {
    int node;
    char kind[2];               /* A:, C: */
    unsigned long total[2];     /* sectors */
    long cached;                /* which KB its cache holds (+ 10000h: of C:), or -1 */
    long joblen;                /* bytes of its unfinished print job, or -1 */
    long jobdone;               /* length of the last one it finished, or -1 */
    unsigned char fs_seq;       /* its last file request that changes something, */
    unsigned char fs_op;        /* (fs_op 0FFh: none since), and the answer, */
    unsigned char fs_st;        /* which a repeat of it gets again */
    struct nfs_attr fs_attr;
};
static struct ws wstab[MAXNODES];
static int wsnext;

/*
 * What a workstation needs: the KB it read last, because it asks for that in
 * four parts and reading it once is four times less work for a busy
 * fileserver, and after it the maps of its drives.
 */
#define GROUP   4               /* workstations that this is allocated for together */
#define CACHE   1024
static unsigned char __far *wsmem[(MAXNODES + GROUP - 1) / GROUP];
static unsigned mapsize;        /* a workstation's: of both drives, A: first */
static unsigned char kbuf[1024];

static struct {                 /* the shared images */
    int fd;
    struct own_end end;
} base[2];

/* A program can have only 20 files open, so the least used are closed. */
#define MAXOPEN 10
static struct dfile {
    struct ws *w;               /* or NULL */
    int drive;
    int fd;
    unsigned used;
} dfiles[MAXOPEN];
static unsigned dclock;

static char *imgname[2] = { "fd.img", "hd.img" };
static char *ownname[2] = { "fd.own", "hd.own" };

static void ws_path(char *path, int node, const char *name)
{
    sprintf(path, "%s/%d/%s", wsdir, node, name);
}

static void base_open(void)
{
    char path[80];
    struct stat st;
    int i;

    for (i = 0; i < 2; i++) {
        sprintf(path, "%s/default/%s", wsdir, imgname[i]);
        base[i].fd = open(path, O_RDONLY);
        if (base[i].fd >= 0 && fstat(base[i].fd, &st) == 0) {
            memcpy(base[i].end.magic, "OWN1", 4);
            base[i].end.total = st.st_size / 512;
            base[i].end.mtime = st.st_mtime;
            if (st.st_size / 8192 + mapsize >= MAPMAX) {
                nlog("%s is too big to share\n", path);
                close(base[i].fd);
                base[i].fd = -1;
            } else
                mapsize += MAPLEN(base[i].end.total);
        }
    }
    mapsize = (mapsize + 1) & ~1;
}

static void dfile_close(struct dfile *f)
{
    if (f->w)
        close(f->fd);
    f->w = NULL;
}

/* The file behind a workstation's drive, opened if need be, or NULL. */
static struct dfile *dfile_get(struct ws *w, int drive)
{
    char path[80];
    struct dfile *f, *old = dfiles;
    unsigned age = 0;

    for (f = dfiles; f < dfiles + MAXOPEN; f++) {
        if (f->w == w && f->drive == drive) {
            f->used = ++dclock;
            return f;
        }
        if (!f->w) {
            old = f;
            age = 0xFFFF;
        } else if (dclock - f->used > age) {
            old = f;
            age = dclock - f->used;
        }
    }
    dfile_close(old);
    ws_path(path, w->node, w->kind[drive] == PLAIN ? imgname[drive] : ownname[drive]);
    old->fd = open(path, O_RDWR);
    if (old->fd < 0)
        return NULL;
    old->w = w;
    old->drive = drive;
    old->used = ++dclock;
    return old;
}

/* A workstation's cache, or NULL if there is no memory for it. */
static unsigned char __far *ws_cache(struct ws *w)
{
    unsigned n = w - wstab;
    unsigned char __far *m = wsmem[n / GROUP];

    if (!m) {
        m = fmemalloc((unsigned long)(CACHE + mapsize) * GROUP);
        if (!m)
            return NULL;
        wsmem[n / GROUP] = m;
    }
    return m + n % GROUP * (CACHE + mapsize);
}

/* A shared drive's map, or NULL. */
static unsigned char __far *ws_map(struct ws *w, int drive)
{
    unsigned char __far *m = ws_cache(w);

    if (!m)
        return NULL;
    m += CACHE;
    return drive && base[0].fd >= 0 ? m + MAPLEN(base[0].end.total) : m;
}

/* Get ready the shared disk's changes file, made if it is the first time. */
static int own_ready(struct ws *w, int drive)
{
    int node = w->node;
    unsigned len = MAPLEN(base[drive].end.total);
    char path[80];
    struct own_end end;
    unsigned long pos = base[drive].end.total * 512;
    unsigned char __far *map = ws_map(w, drive);
    unsigned i;
    int fd, ok;

    if (!map) {
        nlog("node %d: not enough memory\n", node);
        return 0;
    }
    memset(kbuf, 0, len);
    ws_path(path, node, ownname[drive]);
    fd = open(path, O_RDONLY);
    if (fd >= 0) {
        ok = lseek(fd, pos, SEEK_SET) == pos &&
             read(fd, kbuf, len) == len && read(fd, &end, sizeof(end)) == sizeof(end) &&
             memcmp(&end, &base[drive].end, sizeof(end)) == 0;
        close(fd);
        for (i = 0; i < len; i++)
            map[i] = kbuf[i];
        if (!ok)
            nlog("node %d: %s is for another %s/default/%s. Delete it to start afresh\n",
                 node, path, wsdir, imgname[drive]);
        return ok;
    }
    nlog("node %d: new workstation\n", node);
    fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) {
        nlog("node %d: can't make %s\n", node, path);
        return 0;
    }
    for (i = 0; i < len; i++)
        map[i] = 0;
    ok = lseek(fd, pos, SEEK_SET) == pos &&
         write(fd, kbuf, len) == len &&
         write(fd, &base[drive].end, sizeof(end)) == sizeof(end);
    close(fd);
    if (!ok) {
        unlink(path);
        nlog("node %d: no room for %s\n", node, path);
    }
    return ok;
}

static void ws_close(struct ws *w)
{
    struct dfile *f;

    for (f = dfiles; f < dfiles + MAXOPEN; f++)
        if (f->w == w)
            dfile_close(f);
}

/* Find out what a workstation's drives are. */
static void ws_drives(struct ws *w)
{
    char path[80];
    struct stat st;
    int i;

    ws_close(w);
    w->cached = -1;
    sprintf(path, "%s/%d", wsdir, w->node);
    if (stat(path, &st) < 0)
        mkdir(path, 0755);
    for (i = 0; i < 2; i++) {
        w->kind[i] = NONE;
        w->total[i] = 0;
        ws_path(path, w->node, imgname[i]);
        if (stat(path, &st) == 0) {
            w->kind[i] = PLAIN;
            w->total[i] = st.st_size / 512;
        } else if (base[i].fd >= 0 && own_ready(w, i)) {
            w->kind[i] = SHARED;
            w->total[i] = base[i].end.total;
        }
    }
}

static struct ws *ws_open(int node)
{
    struct ws *w;
    int i;

    for (i = 0; i < MAXNODES; i++)
        if (wstab[i].node == node)
            return &wstab[i];
    w = &wstab[wsnext];
    wsnext = (wsnext + 1) % MAXNODES;
    ws_close(w);
    w->node = node;
    w->joblen = w->jobdone = -1;
    w->fs_op = 0xFF;
    ws_drives(w);
    return w;
}

/* ---- the diskette drive ---- */

/*
 * A workstation that has no fd.img uses the fileserver's own diskette drive,
 * one at a time. It takes the drive when it opens /dev/fd0, and gives it back
 * when it closes it or starts again. O_EXCL keeps the fileserver itself off
 * the drive meanwhile (see fd_take() in ELKS's bioshd.c).
 */
static int fl_fd = -1, fl_node, fl_seq;
static unsigned long fl_total;
static struct hd_geometry fl_geo;
static int fl_ro;               /* it is write-protected */
static int fl_free;             /* netbootd -u: free it */

static void floppy_close(void)
{
    if (fl_fd < 0)
        return;
    close(fl_fd);               /* this writes everything to the diskette */
    fl_fd = -1;
    nlog("node %d: done with the diskette\n", fl_node);
}

/* Returns the status for the reply. */
static int floppy_open(struct ws *w, int seq)
{
    if (fl_fd >= 0) {
        if (fl_node != w->node)
            return 0x07;
        if (fl_seq == seq)      /* our answer was lost */
            return 0;
        floppy_close();
    }
    fl_fd = open(FLOPPY, O_RDWR | O_EXCL);
    fl_ro = fl_fd < 0 && errno == EROFS;
    if (fl_ro)
        fl_fd = open(FLOPPY, O_RDONLY | O_EXCL);
    if (fl_fd < 0)
        return errno == EBUSY ? 0x07 : 0x08;
    if (ioctl(fl_fd, HDIO_GETGEO, &fl_geo) < 0) {
        close(fl_fd);
        fl_fd = -1;
        return 0x08;
    }
    fl_total = (unsigned long)fl_geo.cylinders * (fl_geo.heads * fl_geo.sectors);
    fl_node = w->node;
    fl_seq = seq;
    w->cached = -1;
    nlog("node %d: using the diskette%s\n", w->node, fl_ro ? " (write-protected)" : "");
    return 0;
}

static void on_usr1(int sig)
{
    signal(SIGUSR1, on_usr1);
    fl_free = 1;
}

/* netbootd -u: tell the running netbootd to free the drive. */
static int floppy_free(void)
{
    char text[8];
    int pid = 0, fd = open(PIDFILE, O_RDONLY);

    memset(text, 0, sizeof(text));
    if (fd >= 0 && read(fd, text, sizeof(text) - 1) > 0)
        pid = atoi(text);
    if (pid <= 1 || kill(pid, SIGUSR1) < 0) {
        fprintf(stderr, "netbootd is not running\n");
        return 1;
    }
    return 0;
}

/*
 * Something was written since the last sync. It is synced as soon as the
 * network is quiet: the fileserver may be switched off at any time, and a map
 * on the disk without the KBs it speaks of makes a workstation's disk useless.
 */
static int dirty;

/*
 * A workstation writes to a KB of the shared disk for the first time: copy it
 * to its own file, and note that. Returns 0 if that fails.
 */
static int own_kb(struct ws *w, int drive, int fd, unsigned kb)
{
    unsigned char __far *map = ws_map(w, drive) + kb / 8;
    unsigned char bits = *map | 1 << (kb & 7);
    unsigned long pos = (unsigned long)kb * 1024;
    unsigned long mappos = w->total[drive] * 512 + kb / 8;

    if (lseek(base[drive].fd, pos, SEEK_SET) != pos ||
        read(base[drive].fd, kbuf, sizeof(kbuf)) != sizeof(kbuf) ||
        lseek(fd, pos, SEEK_SET) != pos || write(fd, kbuf, sizeof(kbuf)) != sizeof(kbuf))
        return 0;
    if (lseek(fd, mappos, SEEK_SET) != mappos || write(fd, &bits, 1) != 1)
        return 0;
    *map = bits;
    return 1;
}

/* Read or write 256 bytes. Returns the status for the reply. */
static int half_io(struct ws *w, int drive, unsigned long half, unsigned char *buf, int wr)
{
    struct dfile *f;
    unsigned long pos = half * 256;
    unsigned kb = half / 4, part = (half & 3) * 256;
    long key = kb | (drive ? 0x10000L : 0);
    unsigned char __far *cache = ws_cache(w);
    int fd, own, n;
    int floppy = !drive && w->kind[0] == NONE;

    if (floppy && (fl_fd < 0 || fl_node != w->node))
        return 0x07;
    if (half / 2 >= (floppy ? fl_total : w->total[drive]))
        return 0x04;
    if (w->cached == key) {
        if (!wr) {
            far_move(buf, cache + part, 256);
            return 0;
        }
        w->cached = -1;
    }
    own = floppy || w->kind[drive] == PLAIN || (ws_map(w, drive)[kb / 8] >> (kb & 7) & 1);
    if (floppy) {
        fd = fl_fd;
    } else if (own || wr) {
        f = dfile_get(w, drive);
        if (!f)
            return 0x04;
        fd = f->fd;
        if (!own && !own_kb(w, drive, fd, kb))
            return 0x03;
    } else
        fd = base[drive].fd;
    if (!wr)
        pos -= part;
    if (lseek(fd, pos, SEEK_SET) != pos)
        return 0x04;
    if (wr) {
        dirty = 1;
        return write(fd, buf, 256) == 256 ? 0 : 0x03;
    }
    n = read(fd, kbuf, sizeof(kbuf));
    if (n < (int)part + 256)            /* the last KB may be half a one */
        return 0x10;
    memcpy(buf, kbuf + part, 256);
    if (n == CACHE && cache) {
        far_move(cache, kbuf, CACHE);
        w->cached = key;
    }
    return 0;
}

/* drive geometry from the image size */
static void geometry(unsigned long total, unsigned char *p)
{
    unsigned cyls, heads, spt;

    memset(p, 0, 12);
    if (!total)
        return;
    switch (total) {
    case 720:  cyls = 40; heads = 2; spt = 9; break;
    case 1440: cyls = 80; heads = 2; spt = 9; break;
    case 2400: cyls = 80; heads = 2; spt = 15; break;
    case 2880: cyls = 80; heads = 2; spt = 18; break;
    case 5760: cyls = 80; heads = 2; spt = 36; break;
    default:   heads = 16; spt = 63; cyls = total / (16 * 63); break;
    }
    put32(p + 4, total);        /* +0 base (unused), +4 total */
    put16(p + 8, cyls);
    p[10] = heads;
    p[11] = spt;
}

static unsigned char bcd(int v)
{
    return ((v / 10) << 4) | (v % 10);
}

/* ---- printing ---- */

/*
 * Only one unfinished job is kept open, the last one written to, because a
 * program can have only 20 files.
 */
static int jobfd = -1, jobnode;
static int lpd_on;              /* our lpd is running */
static int lpd_want;            /* jobs were queued since it started */

static void job_name(char *path, int node)
{
    sprintf(path, SPOOL "/ws%d.tmp", node);
}

static void job_close(void)
{
    if (jobfd >= 0)
        close(jobfd);
    jobfd = -1;
}

static void job_discard(struct ws *w)
{
    char path[32];

    if (jobnode == w->node)
        job_close();
    job_name(path, w->node);
    unlink(path);
    w->joblen = w->jobdone = -1;
}

static int job_data(struct ws *w, unsigned long pos, unsigned char *data, unsigned count)
{
    char path[32];

    if (pos != 0 && (w->joblen < 0 || pos > w->joblen))
        return 0x05;                    /* not a job we know */
    if (pos == 0 || jobfd < 0 || jobnode != w->node) {
        job_close();
        job_name(path, w->node);
        jobfd = open(path, pos == 0 ? O_WRONLY | O_CREAT | O_TRUNC : O_WRONLY, 0600);
        if (jobfd < 0)
            return errno == ENOSPC ? 0x03 : 0x04;
        jobnode = w->node;
    }
    if (pos == 0)
        w->joblen = 0;
    if (lseek(jobfd, pos, SEEK_SET) != pos || write(jobfd, data, count) != count) {
        nlog("node %d: no room for its print job\n", w->node);
        job_discard(w);
        return 0x03;
    }
    if (pos + count > w->joblen)
        w->joblen = pos + count;
    return 0;
}

/*
 * Put a complete job in lpd's queue, as lpd's own spool() does: the data, and
 * a control file "jobXXXXXX" with the data's file name, the user and the
 * original name. lpd prints files named "raw..." as they are, because the
 * workstation's lpd has already laid out the pages.
 */
static int job_end(struct ws *w, unsigned long total)
{
    static unsigned serial;
    static char job[] = SPOOL "/job000000", raw[] = SPOOL "/raw000000";
    char path[32], ctl[32], text[48];
    struct stat st;
    int fd, n, uid = 0;

    if (w->joblen < 0)                  /* our answer was lost: say it again */
        return w->jobdone >= 0 && w->jobdone == total ? 0 : 0x05;
    if (w->joblen != total) {
        job_discard(w);
        return 0x05;
    }
    if (jobnode == w->node)
        job_close();
    do {
        sprintf(job + sizeof(job) - 7, "%06u", ++serial);
        memcpy(raw + sizeof(raw) - 7, job + sizeof(job) - 7, 6);
    } while (stat(job, &st) == 0 || stat(raw, &st) == 0);
    job_name(path, w->node);
    sprintf(ctl, SPOOL "/ws%d.ctl", w->node);
    strcpy(text, raw + sizeof(SPOOL));
    n = strlen(text) + 1;
    memcpy(text + n, &uid, sizeof(uid));
    n += sizeof(uid);
    n += sprintf(text + n, "node %d", w->node) + 1;
    fd = open(ctl, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0 || write(fd, text, n) != n || close(fd) < 0 ||
        rename(path, raw) < 0 || rename(ctl, job) < 0) {
        nlog("node %d: could not queue its print job\n", w->node);
        unlink(ctl);
        unlink(raw);
        job_discard(w);
        return 0x03;
    }
    nlog("node %d: print job, %lu bytes\n", w->node, total);
    w->jobdone = w->joblen;
    w->joblen = -1;
    return 0;
}

/*
 * Have lpd print the queue. There is only one of ours at a time, because the
 * fileserver can run no more than 16 programs. It looks for new jobs before it
 * ends, but may just miss one, so after that it is started once more.
 */
static void run_lpd(void)
{
    int i, pid;

    if (lpd_on && waitpid(-1, NULL, WNOHANG) > 0)
        lpd_on = 0;
    if (lpd_on || !lpd_want)
        return;
    lpd_want = 0;
    pid = vfork();
    if (pid == 0) {
        for (i = 3; i < 20; i++)
            close(i);
        execl(LPD, LPD, (char *)0);
        _exit(1);
    }
    if (pid > 0)
        lpd_on = 1;
    else
        lpd_want = 1;           /* too many programs: try again later */
}

/* ---- messages: all-points bulletins and who net (apps/net) ---- */

/*
 * It is all kept in files (see iconnet.h), which the fileserver's own apb,
 * who and shell use too: /var/apb, and /var/who/<node>.<tty> for each
 * login shell. Node 0 there is the fileserver itself; its real node is the
 * one our packets are addressed to.
 */
static int self_node;

static void self_seen(int did)
{
    char text[8];
    int fd;

    if (!did || did == self_node)
        return;
    self_node = did;
    fd = open(NODE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write(fd, text, sprintf(text, "%d\n", did));
        close(fd);
    }
}

static int file_io(const char *path, void *buf, int n, int wr)
{
    int fd = wr ? open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666) : open(path, O_RDONLY);
    int ok;

    if (fd < 0)
        return 0;
    ok = (wr ? write(fd, buf, n) : read(fd, buf, n)) == n;
    return close(fd) == 0 && ok;
}

static void who_path(char *path, int node, unsigned char *tty)
{
    tty[7] = 0;
    sprintf(path, WHO_DIR "/%d.%s", node, (char *)tty);
}

/* Forget the login shells of a node (0: of every node but the fileserver) */
static void who_clear(int node)
{
    char path[40];
    struct dirent *d;
    DIR *dir = opendir(WHO_DIR);
    int n;

    if (!dir)
        return;
    while ((d = readdir(dir)) != NULL) {
        n = atoi(d->d_name);
        if (strchr(d->d_name, '.') && n && (!node || n == node)) {
            sprintf(path, WHO_DIR "/%s", d->d_name);
            unlink(path);
        }
    }
    closedir(dir);
}

/* Returns the length of the reply */
static int msg_request(int node, unsigned char *req, int len, unsigned char *rep)
{
    static struct apb b;
    struct who_ent e;
    struct who_line *l;
    struct tm *tm;
    struct dirent *d;
    DIR *dir;
    time_t now;
    char path[40], *dot;
    static unsigned char data[257];     /* the request's data, ended by a 0 */
    unsigned serial, idx, i;
    int n = NP_HDR;

    rep[5] = node;
    memset(data, 0, sizeof(data));
    if (len > NP_HDR)
        memcpy(data, req + NP_HDR, len - NP_HDR);
    switch (req[5]) {
    case MSG_CHECK:                     /* before a prompt: anything new? */
        serial = apb_next(&b, get16(req + 6));
        n += sizeof(b);
        who_path(path, node, data);
        i = file_io(path, &e, sizeof(e), 0);
        if (b.serial) {                 /* a bulletin: the shell asks again for the next */
            rep[8] = 1;
            memcpy(rep + NP_HDR, &b, sizeof(b));
            e.seen = serial = b.serial;
        }
        put16(rep + 6, serial);
        /* and the notes for this shell from apb -n or -u, two at a time */
        while (i && rep[9] < 2 && apb_take(&e, (struct apb_note *)(rep + n))) {
            rep[8] |= 2;
            rep[9]++;
            n += sizeof(struct apb_note);
        }
        if (i && rep[8])
            file_io(path, &e, sizeof(e), 1);
        break;
    case MSG_SEND:                      /* text, user it is for, sender: each ended by 0 */
        if (strlen((char *)data) > APB_MAX)
            return rep[3] = 0x01, n;
        if ((idx = get16(req + 6)) != 0 || data[strlen((char *)data) + 1]) {
            static struct apb_note note;
            char *user = (char *)data + strlen((char *)data) + 1;

            memset(&note, 0, sizeof(note));
            now = time(NULL);
            tm = localtime(&now);
            note.hour = tm->tm_hour;
            note.min = tm->tm_min;
            note.node = node;
            strncpy(note.from, user + strlen(user) + 1, sizeof(note.from) - 1);
            strcpy(note.text, (char *)data);
            user[9] = 0;
            if (!apb_deliver(&note, !idx ? -1 : idx == self_node ? 0 : (int)idx, user))
                rep[3] = 0x02;          /* nobody it is for is logged in */
            break;
        }
        memset(&b, 0, sizeof(b));
        now = time(NULL);
        tm = localtime(&now);
        b.hour = tm->tm_hour;
        b.min = tm->tm_min;
        strcpy(b.text, (char *)data);
        if (!apb_add(&b))
            rep[3] = 0x03;
        break;
    case MSG_LOGIN:                     /* tty[8], user[10] */
        memset(&e, 0, sizeof(e));
        memcpy(e.user, data + 8, sizeof(e.user) - 1);
        e.since = time(NULL);
        e.seen = apb_next(&b, 0);
        put16(rep + 6, e.seen);
        who_path(path, node, data);
        if (!file_io(path, &e, sizeof(e), 1))
            rep[3] = 0x03;
        break;
    case MSG_LOGOUT:
        who_path(path, node, data);
        unlink(path);
        break;
    case MSG_WHO:                       /* lines from number arg on */
        serial = apb_next(&b, 0);
        idx = get16(req + 6);
        dir = opendir(WHO_DIR);
        i = 0;
        while (dir && (d = readdir(dir)) != NULL) {
            dot = strchr(d->d_name, '.');
            if (!dot || dot == d->d_name || strlen(dot + 1) > 7 || i++ < idx)
                continue;
            if (n + WHO_LEN > NP_HDR + 256) {
                rep[7] = 1;             /* there are more */
                break;
            }
            sprintf(path, WHO_DIR "/%s", d->d_name);
            if (!file_io(path, &e, sizeof(e), 0)) {
                memset(&e, 0, sizeof(e));
                strcpy(e.user, "?");
            }
            l = (struct who_line *)(rep + n);
            memset(l, 0, WHO_LEN);
            l->node = atoi(d->d_name);
            if (!l->node)
                l->node = self_node ? self_node : 1;
            l->waiting = (serial && e.seen != serial) || e.note[0].text[0];
            strcpy(l->tty, dot + 1);
            memcpy(l->user, e.user, sizeof(l->user) - 1);
            l->since = e.since;
            n += WHO_LEN;
            rep[6]++;
        }
        if (dir)
            closedir(dir);
        break;
    default:
        rep[3] = 0x01;
    }
    return n;
}

/* ---- file sharing: the workstations' "mount -t net" (linuxmt/iconfs.h) ---- */

/*
 * A workstation names a file by its inode number on this disk. To use the
 * file, its path is needed: the paths of the files used last are kept, and
 * one that isn't is searched for under the directories that workstations
 * have mounted.
 */
#define NPATHS  48
#define PATHMAX 62
static struct fpath {
    unsigned ino;               /* 0: free */
    unsigned used;
    char path[PATHMAX];
} paths[NPATHS];
static unsigned pclock;

#define NROOTS  4
static char roots[NROOTS][PATHMAX];     /* the mounted directories */

#define NFDS    2               /* files kept open for reading and writing */
static struct { unsigned ino; int fd; } fds[NFDS];

static void path_put(unsigned ino, const char *path)
{
    struct fpath *p, *old = paths;

    for (p = paths; p < paths + NPATHS; p++) {
        if (p->ino == ino) {
            old = p;
            break;
        }
        if (pclock - p->used > pclock - old->used)
            old = p;
    }
    old->ino = ino;
    old->used = ++pclock;
    strcpy(old->path, path);
}

/* Forget path, and everything under it */
static void path_forget(const char *path)
{
    struct fpath *p;
    int n = strlen(path), i;

    for (p = paths; p < paths + NPATHS; p++)
        if (p->ino && !strncmp(p->path, path, n) && (!p->path[n] || p->path[n] == '/'))
            p->ino = 0;
    for (i = 0; i < NFDS; i++)
        if (fds[i].ino) {
            close(fds[i].fd);
            fds[i].ino = 0;
        }
}

/* Look for inode ino under dir (at most depth levels down) */
static int path_search(char *dir, unsigned ino, int depth)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    struct stat st;
    int n = strlen(dir), found = 0;

    if (!d)
        return 0;
    while (!found && (e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' && (!e->d_name[1] || (e->d_name[1] == '.' && !e->d_name[2])))
            continue;
        if (n + 1 + strlen(e->d_name) >= PATHMAX)
            continue;
        sprintf(dir + n, "%s%s", n > 1 ? "/" : "", e->d_name);
        if ((unsigned)e->d_ino == ino)
            found = 1;
        else if (depth && stat(dir, &st) == 0 && S_ISDIR(st.st_mode))
            found = path_search(dir, ino, depth - 1);
        if (!found)
            dir[n] = 0;
    }
    closedir(d);
    return found;
}

/* The path of inode ino into path. Returns 0 or an errno. */
static int path_of(unsigned ino, char *path)
{
    struct fpath *p;
    struct stat st;
    int i;

    for (p = paths; p < paths + NPATHS; p++)
        if (p->ino == ino && ino) {
            p->used = ++pclock;
            strcpy(path, p->path);
            return 0;
        }
    for (i = 0; i < NROOTS && roots[i][0]; i++) {
        strcpy(path, roots[i]);
        if (stat(path, &st) == 0 && (unsigned)st.st_ino == ino) {
            path_put(ino, path);
            return 0;
        }
        if (path_search(path, ino, 8)) {
            path_put(ino, path);
            return 0;
        }
    }
    return ENOENT;
}

/* path = dir's path + "/" + name. Returns 0 or an errno. */
static int path_join(unsigned dir, const char *name, char *path)
{
    char *s;
    int err = path_of(dir, path);

    if (err)
        return err;
    if (!*name || strchr(name, '/'))
        return EINVAL;
    if (!strcmp(name, "."))
        return 0;
    if (!strcmp(name, "..")) {
        s = strrchr(path, '/');
        if (s)
            *(s == path ? s + 1 : s) = 0;
        return 0;
    }
    if (strlen(path) + 1 + strlen(name) >= PATHMAX)
        return ENAMETOOLONG;
    if (strcmp(path, "/"))
        strcat(path, "/");
    strcat(path, name);
    return 0;
}

/* path's attributes into a. Returns 0 or an errno. */
static int fs_attr(const char *path, struct nfs_attr *a)
{
    struct stat st;

    if (stat(path, &st) < 0)
        return errno;
    a->ino = st.st_ino;
    a->mode = st.st_mode;
    a->nlink = st.st_nlink;
    a->uid = st.st_uid;
    a->gid = st.st_gid;
    a->size = st.st_size;
    a->mtime = st.st_mtime;
    path_put(a->ino, path);
    return 0;
}

/* An open file for inode ino, or -errno */
static int fs_fd(unsigned ino)
{
    static int next;
    char path[PATHMAX];
    int i, fd, err;

    for (i = 0; i < NFDS; i++)
        if (fds[i].ino == ino)
            return fds[i].fd;
    if ((err = path_of(ino, path)))
        return -err;
    fd = open(path, O_RDWR);
    if (fd < 0)
        fd = open(path, O_RDONLY);
    if (fd < 0)
        return -errno;
    i = next++ % NFDS;
    if (fds[i].ino)
        close(fds[i].fd);
    fds[i].ino = ino;
    fds[i].fd = fd;
    return fd;
}

static void fs_close(unsigned ino)
{
    int i;

    for (i = 0; i < NFDS; i++)
        if (fds[i].ino == ino) {
            close(fds[i].fd);
            fds[i].ino = 0;
        }
}

/* Returns the length of the reply; rep[3] = 0 or an errno */
static int fs_request(struct ws *w, unsigned char *req, int len, unsigned char *rep)
{
    static struct nfs_args a;
    struct nfs_attr *at = (struct nfs_attr *)(rep + NP_HDR);
    char path[PATHMAX], path2[PATHMAX];
    struct dirent *e;
    struct stat st;
    struct utimbuf ut;
    DIR *d;
    long pos;
    int op = req[5], err = 0, n = NP_HDR, fd, k, dlen = len - NP_HDR - NFS_ARGS;
    int changes = op >= NFS_CREATE && op <= NFS_LINK;

    memset(&a, 0, sizeof(a));
    if (len > NP_HDR)
        memcpy(&a, req + NP_HDR, len - NP_HDR);
    a.name[sizeof(a.name) - 1] = 0;
    memset(rep + 5, 0, NP_HDR - 5);
    if (changes && w->fs_op == op && w->fs_seq == req[4]) {
        rep[3] = w->fs_st;              /* our answer was lost: the same again */
        *at = w->fs_attr;
        return NP_HDR + sizeof(*at);
    }
    w->fs_op = 0xFF;
    switch (op) {
    case NFS_MOUNT:
        if (a.name[0] != '/' || strlen(a.name) >= PATHMAX)
            err = EINVAL;
        else if (!(err = fs_attr(a.name, at)) && !S_ISDIR(at->mode))
            err = ENOTDIR;
        if (!err) {
            for (k = 0; k < NROOTS && roots[k][0] && strcmp(roots[k], a.name); k++)
                ;
            strcpy(roots[k < NROOTS ? k : NROOTS - 1], a.name);
            nlog("node %d: mounted %s\n", w->node, a.name);
        }
        n += sizeof(*at);
        break;
    case NFS_GETATTR:
        if (!(err = path_of(a.ino, path)))
            err = fs_attr(path, at);
        n += sizeof(*at);
        break;
    case NFS_LOOKUP:
        if (!(err = path_join(a.ino, a.name, path)))
            err = fs_attr(path, at);
        n += sizeof(*at);
        break;
    case NFS_READ:
        if ((fd = fs_fd(a.ino)) < 0)
            err = -fd;
        else if (lseek(fd, a.pos, SEEK_SET) != a.pos)
            err = EINVAL;
        else if ((k = read(fd, rep + NP_HDR, a.count > 256 ? 256 : a.count)) < 0)
            err = errno;
        else {
            put16(rep + 6, k);
            n += k;
        }
        break;
    case NFS_WRITE:
        if ((fd = fs_fd(a.ino)) < 0)
            err = -fd;
        else if (lseek(fd, a.mode ? 0L : a.pos, a.mode ? SEEK_END : SEEK_SET) < 0)
            err = EINVAL;
        else if (dlen > 0 && write(fd, req + NP_HDR + NFS_ARGS, dlen) != dlen)
            err = errno ? errno : ENOSPC;
        else if (!(err = path_of(a.ino, path)))
            err = fs_attr(path, at);
        n += sizeof(*at);
        dirty = 1;
        break;
    case NFS_READDIR:
        if ((err = path_of(a.ino, path)))
            break;
        if (!(d = opendir(path))) {
            err = errno;
            break;
        }
        if (a.pos)
            seekdir(d, a.pos);
        for (;;) {
            pos = telldir(d);
            if (!(e = readdir(d)))
                break;
            k = strlen(e->d_name);
            if (n + NFS_DIRENT + k > NP_HDR + 256) {
                seekdir(d, pos);
                break;
            }
            put16(rep + n, e->d_ino);
            put32(rep + n + 2, telldir(d));
            rep[n + 6] = k;
            memcpy(rep + n + NFS_DIRENT, e->d_name, k);
            n += NFS_DIRENT + k;
        }
        closedir(d);
        put16(rep + 6, n - NP_HDR);
        break;
    case NFS_CREATE:
        if (!(err = path_join(a.ino, a.name, path))) {
            fd = open(path, O_WRONLY | O_CREAT | O_EXCL, a.mode & 07777);
            if (fd < 0)
                err = errno;
            else {
                close(fd);
                err = fs_attr(path, at);
            }
        }
        n += sizeof(*at);
        break;
    case NFS_MKDIR:
        if (!(err = path_join(a.ino, a.name, path)) && mkdir(path, a.mode & 07777) < 0)
            err = errno;
        break;
    case NFS_UNLINK:
    case NFS_RMDIR:
        if (!(err = path_join(a.ino, a.name, path))) {
            if (stat(path, &st) == 0)
                fs_close(st.st_ino);
            if ((op == NFS_UNLINK ? unlink(path) : rmdir(path)) < 0)
                err = errno;
            path_forget(path);
        }
        break;
    case NFS_LINK:
        if (!(err = path_of(a.ino, path2)) && !(err = path_join(a.ino2, a.name, path)) &&
            link(path2, path) < 0)
            err = errno;
        break;
    case NFS_TRUNC:
        if ((err = path_of(a.ino, path)) || stat(path, &st) < 0)
            err = err ? err : errno;
        else if (a.pos == 0 && st.st_size) {
            fs_close(a.ino);
            if ((fd = open(path, O_WRONLY | O_TRUNC)) < 0)
                err = errno;
            else
                close(fd);
        } else if (a.pos != st.st_size)
            err = EINVAL;               /* ELKS has no truncate() to do it with */
        dirty = 1;
        break;
    case NFS_SETATTR:
        if (!(err = path_of(a.ino, path))) {
            chmod(path, a.mode & 07777);
            ut.actime = ut.modtime = a.pos;
            utime(path, &ut);
        }
        break;
    default:
        err = EINVAL;
    }
    if (changes || op == NFS_TRUNC || op == NFS_SETATTR)
        dirty = 1;
    rep[3] = err > 0 && err < 0xFF ? err : err ? EIO : 0;
    if (changes) {
        w->fs_op = op;
        w->fs_seq = req[4];
        w->fs_st = rep[3];
        w->fs_attr = *at;
    }
    if (rep[3])
        n = NP_HDR + (op == NFS_READ || op == NFS_READDIR ? 0 : sizeof(*at));
    return n;
}

static void disk_request(int node, unsigned char *req, int len)
{
    static int msg_node, msg_len;       /* whose answer is kept (0: nobody's), its length, */
    static unsigned char msg_seq;       /* and the number of its request */
    static unsigned char rep[NP_HDR + 256];
    struct ws *w;
    unsigned long lba;
    int op = req[2], d, n = NP_HDR;

    memcpy(rep, req, NP_HDR);
    rep[2] = op | 0x80;
    rep[3] = 0;
    w = ws_open(node);
    if (req[2] != FS_OP)
        w->fs_op = 0xFF;                /* a repeat of its last file request can no longer come */
    if (msg_node == node && (op != 6 || req[4] != msg_seq))
        msg_node = 0;                   /* the answer came: this is another request */
    if (op == 1) {                      /* INFO */
        time_t now = time(NULL);
        struct tm *tm = localtime(&now);
        job_discard(w);                 /* it has just started */
        who_clear(node);
        if (fl_node == node)
            floppy_close();
        ws_drives(w);
        geometry(w->total[0], rep + NP_HDR);
        geometry(w->total[1], rep + NP_HDR + 12);
        rep[NP_HDR + 24] = w->total[1] ? 0x80 : 0x00;   /* boot C: if it has one */
        rep[NP_HDR + 25] = bcd(19 + tm->tm_year / 100);
        rep[NP_HDR + 26] = bcd(tm->tm_year % 100);
        rep[NP_HDR + 27] = bcd(tm->tm_mon + 1);
        rep[NP_HDR + 28] = bcd(tm->tm_mday);
        rep[NP_HDR + 29] = bcd(tm->tm_hour);
        rep[NP_HDR + 30] = bcd(tm->tm_min);
        rep[NP_HDR + 31] = bcd(tm->tm_sec);
        n = NP_HDR + 32;
        nlog("node %d: disks A: %lu, C: %lu sectors\n", node, w->total[0], w->total[1]);
    } else if (op == 2 || op == 3) {    /* READ, WRITE half a sector */
        d = req[5] & 0x80 ? 1 : 0;
        lba = get32(req + 6);
        if (op == 3 && len < NP_HDR + 256)
            rep[3] = 0x01;
        else if (lba >= 0x7FFFFFL)
            rep[3] = 0x04;
        else
            rep[3] = half_io(w, d, lba * 2 + (req[10] ? 1 : 0),
                             op == 2 ? rep + NP_HDR : req + NP_HDR, op == 3);
        if (op == 2)
            n = NP_HDR + 256;
        if (verbose > 1)
            nlog("node %d: %s %c: %lu/%d -> %02x\n", node, op == 2 ? "read" : "write",
                 d ? 'C' : 'A', lba, req[10], rep[3]);
    } else if (op == 5 && w->kind[0] == NONE) {     /* DISKETTE */
        if (req[5] == 0) {
            if (fl_node == node)
                floppy_close();
        } else {
            rep[3] = floppy_open(w, req[4]);
            if (rep[3] == 0) {
                put32(rep + NP_HDR, (long)fl_ro);
                put32(rep + NP_HDR + 4, fl_total);
                put16(rep + NP_HDR + 8, fl_geo.cylinders);
                rep[NP_HDR + 10] = fl_geo.heads;
                rep[NP_HDR + 11] = fl_geo.sectors;
                n = NP_HDR + 12;
            }
        }
    } else if (op == 4 && req[5] == 0 && get16(req + 10) - 1 < 256 && len >= NP_HDR + 256) {
        rep[3] = job_data(w, get32(req + 6), req + NP_HDR, get16(req + 10));
    } else if (op == FS_OP) {          /* files: mount -t net */
        n = fs_request(w, req, len, rep);
    } else if (op == 6) {               /* MSG */
        /* The last answer that can't be made twice (a message sent, or notes
         * handed over), in case it gets lost and the request comes again */
        static unsigned char kept[sizeof(rep)];

        if (msg_node == node) {
            memcpy(rep, kept, n = msg_len);
        } else {
            memset(rep + 5, 0, NP_HDR - 5);
            n = msg_request(node, req, len, rep);
            if (req[5] == MSG_SEND || (req[5] == MSG_CHECK && (rep[8] & 2))) {
                memcpy(kept, rep, msg_len = n);
                msg_node = node;
                msg_seq = req[4];
            }
        }
    } else if (op == 4 && req[5] == 1) {
        int queued = w->joblen >= 0;

        rep[3] = job_end(w, get32(req + 6));
        arc_send(node, rep, n);         /* answer before the slow part */
        if (queued && rep[3] == 0)
            lpd_want = 1;
        return;
    } else
        rep[3] = 0x01;
    arc_send(node, rep, n);
}

/* ---- main loop ---- */

static void nlog(const char *fmt, ...)
{
    va_list ap;

    if (!verbose)
        return;
    va_start(ap, fmt);
    fputs("netbootd: ", stderr);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

/*
 * Requests are taken in rounds: everything that is waiting to be sent to us is
 * received first, at most one request from each node, and then all of them are
 * answered. When our receiver is free, the waiting nodes don't take turns: one
 * that is early in the order can send again and again while a later one gets
 * no chance. But a node that waits for its answer sends nothing, so this way
 * everyone gets in. It matters most to a workstation that is switched on: its
 * ROM gives up if we don't take its boot request within 5 seconds.
 */
#define QUEUE   (MAXNODES + 1)
#define MAXBOOTS 3              /* ws_boot replies in a round */
#define QUIET   60              /* polls without a packet that end a round, about 0.5 ms */
static struct request {
    int node;                   /* or 0: it has asked again since */
    unsigned len;
    unsigned char *data;        /* in pool */
} queue[QUEUE];
static int queued;

/*
 * The requests themselves. Only a write is long, so there is room for one from
 * everybody unless more than a dozen write at once: the rest of them then wait
 * for the next round.
 */
#define MAXREQ  (NP_HDR + 256)
static unsigned char pool[12 * MAXREQ];
static unsigned pooled;
#define FULL    (queued == QUEUE || pooled > sizeof(pool) - MAXREQ)

/* Take the received packet into the queue. */
static void receive(void)
{
    struct request *q;
    unsigned start, end, n, i;
    int node = RAM(RXPAGE);

    self_seen(RAM(RXPAGE + 1));         /* DID: us, or 0 for a broadcast */
    start = RAM(RXPAGE + 2);
    end = 256;
    if (start == 0) {
        start = RAM(RXPAGE + 3);
        end = 512;
    }
    n = end - start;
    if (n <= MAXREQ) {
        for (q = queue; q < queue + queued; q++)
            if (q->node == node)        /* it asks again: forget the old one */
                q->node = 0;
        queued++;
        q->node = node;
        q->len = n;
        q->data = pool + pooled;
        pooled += n;
        for (i = 0; i < n; i++)
            q->data[i] = RAM(RXPAGE + start + i);
    }
    rx_enable();
}

static int is_boot(struct request *q)
{
    unsigned char *p = q->data;

    return q->len >= 10 && p[0] == 0xFF && p[1] == 0xFF && p[2] == 0x00 && p[3] == 0x03 &&
           memcmp(p + 6, "seg", 3) == 0;
}

static void answer(struct request *q)
{
    unsigned char *p = q->data;

    if (is_boot(q))
        boot_reply(q->node, p[9]);
    else if (q->len >= NP_HDR && p[0] == 'I' && p[1] == 'N')
        disk_request(q->node, p, q->len);
    else if (verbose > 1)
        nlog("node %d: unknown packet, %u bytes\n", q->node, q->len);
}

static void write_pid(void)
{
    char text[8];
    int fd = open(PIDFILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);

    if (fd >= 0) {
        write(fd, text, sprintf(text, "%d\n", getpid()));
        close(fd);
    }
}

int main(int argc, char **argv)
{
    struct request *q;
    int c, boots, left, foreground = 0;
    unsigned idle = 0;

    while ((c = getopt(argc, argv, "fuvd:b:")) != -1) {
        switch (c) {
        case 'f': foreground = 1; break;
        case 'u': return floppy_free();
        case 'v': verbose++; break;
        case 'd': wsdir = optarg; break;
        case 'b': bootfile = optarg; break;
        default:
            fprintf(stderr, "usage: netbootd [-f] [-v] [-d wsdir] [-b bootfile]\n"
                            "       netbootd -u    free the diskette drive\n");
            return 1;
        }
    }
    if (!arc_find()) {
        nlog("this is an ICON2: no workstations to serve\n");
        return 0;
    }
    nlog("serving %s and %s/<node>\n", bootfile, wsdir);
    if (!foreground) {
        int fd;

        if (fork() > 0)
            return 0;
        /* Let go of the console: else it stays this daemon's terminal, and
         * Ctrl-C from the login shell there goes to netbootd, not to the
         * program you meant. The log still goes to the console. */
        setsid();
        if ((fd = open("/dev/null", O_RDWR)) >= 0) {
            dup2(fd, 0);
            close(fd);
        }
        if ((fd = open("/dev/console", O_WRONLY | O_NOCTTY)) >= 0) {
            dup2(fd, 1);
            dup2(fd, 2);
            close(fd);
        }
    }
    signal(SIGINT, SIG_IGN);
    signal(SIGUSR1, on_usr1);
    write_pid();
    base_open();
    mkdir(WHO_DIR, 0777);
    who_clear(0);               /* the workstations are starting afresh */

    if (verbose)
        nlog("network RAM at %04x:0000\n", (unsigned)((unsigned long)arc >> 16));
    outb(0x01, ARC_CMD);        /* transmitter and receiver off */
    outb(0x02, ARC_CMD);
    outb(0x0D, ARC_CMD);        /* long packets too */
    outb(0x1E, ARC_CMD);        /* clear POR and RECON */
    outb(0x00, ARC_ST);         /* no interrupts: we poll */
    rx_enable();

    for (;;) {
        if (!(inb(ARC_ST) & 0x80) && !queued) {
            if (++idle > 2000) {
                run_lpd();
                if (fl_free)
                    floppy_close();
                fl_free = 0;
                if (dirty)
                    sync();
                dirty = 0;
                usleep(20000L);
            }
            continue;
        }
        idle = 0;
        while (idle < QUIET && !FULL) {
            if (inb(ARC_ST) & 0x80) {
                receive();
                idle = 0;
            } else
                idle++;
        }
        /* Sending the BIOS takes long, so some may have to wait a round. */
        for (c = boots = left = pooled = 0; c < queued; c++) {
            q = &queue[c];
            if (!q->node)
                continue;
            if (is_boot(q) && ++boots > MAXBOOTS) {
                memmove(pool + pooled, q->data, q->len);
                queue[left] = *q;
                queue[left].data = pool + pooled;
                pooled += q->len;
                left++;
            } else
                answer(q);
        }
        queued = left;
        if (lpd_want)
            run_lpd();
        idle = 0;
    }
}
