/*
 * netbootd - ICONNET boot and disk server for ELKS on the Unisys ICON fileserver
 *
 * Answers two kinds of ARCNET packets (see PROTOCOL.md):
 *
 *  1. The ICON workstation ROM's boot request ("FF FF 00 03 n 00 s e g type").
 *     It is answered with /boot/ws_boot (the network ICON BIOS) in the ROM's
 *     own reply format, 224 bytes per packet, loaded at 7000:0000.
 *  2. Disk requests from that BIOS ('I' 'N' ...): INFO, READ and WRITE of
 *     256-byte half sectors. Each workstation has its own disks in
 *     /ws/<node>/: fd.img is drive A:, hd.img drive C:. A workstation seen for
 *     the first time gets a copy of /ws/default.
 *  3. Print jobs from its kernel's /dev/lp, through the same BIOS (PRINT).
 *     They go in lpd's queue in /var/spool, and lpd is started for them.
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

#define ARC_ST   0xF880
#define ARC_CMD  0xF882
#define RXPAGE   0x200          /* page 1 */
#define TXPAGE   0x000          /* page 0 */

#define BOOT_BLOCK 224          /* ROM reply payload per packet */
#define BOOT_SEG   0x0060       /* the ROM's own variables are at 7000:0 */
#define NP_HDR     12
#define MAXNODES   8
#define SPOOL      "/var/spool"
#define LPD        "/bin/lpd"

static unsigned char __far *arc = (unsigned char __far *)0xD8000000L;

static char *wsdir = "/ws";
static char *bootfile = "/boot/ws_boot";
static int verbose;

static void outb(unsigned char v, unsigned port)
{
    asm volatile ("outb %%al, %%dx" : : "a" (v), "d" (port));
}

static unsigned char inb(unsigned port)
{
    unsigned char v;
    asm volatile ("inb %%dx, %%al" : "=a" (v) : "d" (port));
    return v;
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
    t0 = time(NULL);
    for (;;) {
        unsigned char st = inb(ARC_ST);
        if (st & 0x01)
            return (st & 0x02) != 0;
        if (time(NULL) - t0 > 3) {      /* the node stopped listening */
            outb(0x01, ARC_CMD);
            return 0;
        }
    }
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

static unsigned char image[0x2000];

static void boot_reply(int node, int type)
{
    char path[64];
    unsigned char pkt[256];
    unsigned len, nblocks, b, entry, bx;
    int fd, n;

    sprintf(path, "%s.%d", bootfile, type);
    fd = open(path, O_RDONLY);
    if (fd < 0)
        fd = open(bootfile, O_RDONLY);
    if (fd < 0) {
        nlog("node %d: boot request (type %d), but no %s\n", node, type, bootfile);
        return;
    }
    n = read(fd, image, sizeof(image));
    close(fd);
    if (n < 16 || memcmp(image + 3, "ICONBIOS", 8) != 0 || get16(image + 11) == 0) {
        nlog("%s is not a network ICON BIOS\n", bootfile);
        return;
    }
    len = n;                    /* all of it: the BIOS's variables are in there */
    nblocks = (len + BOOT_BLOCK - 1) / BOOT_BLOCK;
    entry = get16(image + 11);
    bx = get16(image + 13);
    nlog("node %d: boot request (type %d), sending %u bytes\n", node, type, len);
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
        memcpy(pkt + 29, image + off, cnt);
        if (!arc_send(node, pkt, 29 + cnt)) {
            nlog("node %d: stopped listening at block %u\n", node, b);
            return;
        }
    }
}

/* ---- disks ---- */

struct ws {
    int node;
    int fd[2];                  /* A:, C: */
    unsigned long total[2];     /* sectors */
    unsigned copying;           /* waiting for its disks to be copied, or 0 */
    long joblen;                /* bytes of its unfinished print job, or -1 */
    long jobdone;               /* length of the last one it finished, or -1 */
};
static struct ws wstab[MAXNODES];
static int wsnext;

static char *imgname[2] = { "fd.img", "hd.img" };

/*
 * A new workstation's disks are copied a little at a time from the main loop,
 * so that the others are still answered: a workstation's ROM gives up on a
 * fileserver that doesn't take its boot request. One workstation's are copied
 * at a time, in the order they asked. /ws/<node>/copying exists until they are
 * complete, so a copy that was cut short is made again.
 */
static struct ws *cpw;          /* whose disks are being copied */
static int cpin, cpout = -1, cpnum, cpfailed;
static unsigned cporder;

static void ws_path(char *path, int node, const char *name)
{
    sprintf(path, "%s/%d/%s", wsdir, node, name);
}

static void ws_images(struct ws *w)
{
    char path[80];
    struct stat st;
    int i;

    for (i = 0; i < 2; i++) {
        ws_path(path, w->node, imgname[i]);
        w->fd[i] = open(path, O_RDWR);
        w->total[i] = 0;
        if (w->fd[i] >= 0 && fstat(w->fd[i], &st) == 0)
            w->total[i] = st.st_size / 512;
    }
}

/* Copy a little more. Returns 0 if there is nothing to copy. */
static int copy_step(void)
{
    static char buf[1024];
    char from[80], path[80];
    struct stat st;
    int i, n;

    if (!cpw) {
        for (i = 0; i < MAXNODES; i++)
            if (wstab[i].copying && (!cpw || wstab[i].copying < cpw->copying))
                cpw = &wstab[i];
        if (!cpw)
            return 0;
        cpnum = cpfailed = 0;
        nlog("node %d: new workstation, copying %s/default to %s/%d\n",
             cpw->node, wsdir, wsdir, cpw->node);
    }
    if (cpout >= 0) {                           /* in the middle of a file */
        n = read(cpin, buf, sizeof(buf));
        if (n > 0 && write(cpout, buf, n) == n)
            return 1;
        close(cpin);
        close(cpout);
        cpout = -1;
        if (n != 0)
            cpfailed = 1;
        cpnum++;
    } else if (cpnum < 2) {                     /* the next one */
        sprintf(from, "%s/default/%s", wsdir, imgname[cpnum]);
        ws_path(path, cpw->node, imgname[cpnum]);
        if (stat(from, &st) < 0) {
            cpnum++;                            /* they have no such drive */
            return 1;
        }
        cpin = open(from, O_RDONLY);
        if (cpin >= 0 && (cpout = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0)
            close(cpin);
        if (cpout < 0) {
            cpfailed = 1;
            cpnum++;
        }
    } else {
        if (cpfailed)
            nlog("node %d: could not copy its disks\n", cpw->node);
        else {
            ws_path(path, cpw->node, "copying");
            unlink(path);
            sync();
        }
        ws_images(cpw);
        cpw->copying = 0;
        cpw = NULL;
    }
    return 1;
}

static struct ws *ws_open(int node)
{
    char path[80];
    struct ws *w;
    struct stat st;
    int i;

    for (i = 0; i < MAXNODES; i++)
        if (wstab[i].node == node)
            return &wstab[i];
    if (&wstab[wsnext] == cpw)
        wsnext = (wsnext + 1) % MAXNODES;
    w = &wstab[wsnext];
    wsnext = (wsnext + 1) % MAXNODES;
    for (i = 0; i < 2; i++) {
        if (w->fd[i] >= 0)
            close(w->fd[i]);
        w->fd[i] = -1;
        w->total[i] = 0;
    }
    w->node = node;
    w->joblen = w->jobdone = -1;
    w->copying = 0;
    sprintf(path, "%s/%d", wsdir, node);
    if (stat(path, &st) < 0) {
        mkdir(path, 0755);
        ws_path(path, node, "copying");
        close(open(path, O_WRONLY | O_CREAT, 0644));
        w->copying = ++cporder;
    } else {
        ws_path(path, node, "copying");
        if (stat(path, &st) == 0)
            w->copying = ++cporder;
        else
            ws_images(w);
    }
    return w;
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
 * Only one unfinished job is kept open, the last one written to: 8
 * workstations' disks nearly use up the 20 files a program can have.
 */
static int jobfd = -1, jobnode;
static int lpds;                /* lpd processes to wait for */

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

/* Start lpd to print the queue. If one is busy, it will do this job too. */
static void start_lpd(void)
{
    int i, pid;

    pid = vfork();
    if (pid == 0) {
        for (i = 3; i < 20; i++)
            close(i);
        execl(LPD, LPD, (char *)0);
        _exit(1);
    }
    if (pid > 0)
        lpds++;
    else
        nlog("could not start " LPD "\n");
}

static void disk_request(int node, unsigned char *req, int len)
{
    static unsigned char rep[NP_HDR + 256];
    struct ws *w;
    unsigned long lba, pos;
    int op = req[2], d, n = NP_HDR;

    memcpy(rep, req, NP_HDR);
    rep[2] = op | 0x80;
    rep[3] = 0;
    w = ws_open(node);
    if (w->copying)                     /* ask again in a moment */
        rep[3] = 0x06;
    else if (op == 1) {                      /* INFO */
        time_t now = time(NULL);
        struct tm *tm = localtime(&now);
        job_discard(w);                 /* it has just started */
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
        if (w->fd[d] < 0 || lba >= w->total[d] || (op == 3 && len < NP_HDR + 256)) {
            rep[3] = 0x04;
        } else {
            pos = lba * 512 + (req[10] ? 256 : 0);
            if (lseek(w->fd[d], pos, SEEK_SET) != pos)
                rep[3] = 0x04;
            else if (op == 2) {
                if (read(w->fd[d], rep + NP_HDR, 256) != 256)
                    rep[3] = 0x10;
                n = NP_HDR + 256;
            } else if (write(w->fd[d], req + NP_HDR, 256) != 256)
                rep[3] = 0x03;
        }
        if (verbose > 1)
            nlog("node %d: %s %c: %lu/%d -> %02x\n", node, op == 2 ? "read" : "write",
                 d ? 'C' : 'A', lba, req[10], rep[3]);
    } else if (op == 4 && req[5] == 0 && get16(req + 10) - 1 < 256 && len >= NP_HDR + 256) {
        rep[3] = job_data(w, get32(req + 6), req + NP_HDR, get16(req + 10));
    } else if (op == 4 && req[5] == 1) {
        int queued = w->joblen >= 0;

        rep[3] = job_end(w, get32(req + 6));
        arc_send(node, rep, n);         /* answer before the slow part */
        if (queued && rep[3] == 0)
            start_lpd();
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

static unsigned char rxbuf[512];

int main(int argc, char **argv)
{
    int c, foreground = 0;
    unsigned idle = 0, busy = 0;

    while ((c = getopt(argc, argv, "fvd:b:")) != -1) {
        switch (c) {
        case 'f': foreground = 1; break;
        case 'v': verbose++; break;
        case 'd': wsdir = optarg; break;
        case 'b': bootfile = optarg; break;
        default:
            fprintf(stderr, "usage: netbootd [-f] [-v] [-d wsdir] [-b bootfile]\n");
            return 1;
        }
    }
    if (!arc_find()) {
        nlog("this is an ICON2: no workstations to serve\n");
        return 0;
    }
    nlog("serving %s and %s/<node>\n", bootfile, wsdir);
    if (!foreground && fork() > 0)
        return 0;
    signal(SIGINT, SIG_IGN);
    for (c = 0; c < MAXNODES; c++)
        wstab[c].fd[0] = wstab[c].fd[1] = -1;

    if (verbose)
        nlog("network RAM at %04x:0000\n", (unsigned)((unsigned long)arc >> 16));
    outb(0x01, ARC_CMD);        /* transmitter and receiver off */
    outb(0x02, ARC_CMD);
    outb(0x0D, ARC_CMD);        /* long packets too */
    outb(0x1E, ARC_CMD);        /* clear POR and RECON */
    outb(0x00, ARC_ST);         /* no interrupts: we poll */
    rx_enable();

    for (;;) {
        unsigned start, end, n, i;
        int sid;

        /* Copy when the network is quiet for a moment, or after 16 packets. */
        if (busy > 16) {
            busy = 0;
            copy_step();
        }
        if (!(inb(ARC_ST) & 0x80)) {
            if (++idle <= 200)
                continue;
            if (copy_step())
                busy = 0;
            else if (idle > 2000) {
                if (lpds && waitpid(-1, NULL, WNOHANG) > 0)
                    lpds--;
                usleep(20000L);
            }
            continue;
        }
        idle = 0;
        busy++;
        sid = RAM(RXPAGE);
        start = RAM(RXPAGE + 2);
        end = 256;
        if (start == 0) {
            start = RAM(RXPAGE + 3);
            end = 512;
        }
        n = end - start;
        for (i = 0; i < n; i++)
            rxbuf[i] = RAM(RXPAGE + start + i);
        rx_enable();

        if (n >= 10 && rxbuf[0] == 0xFF && rxbuf[1] == 0xFF && rxbuf[2] == 0x00 &&
            rxbuf[3] == 0x03 && memcmp(rxbuf + 6, "seg", 3) == 0)
            boot_reply(sid, rxbuf[9]);
        else if (n >= NP_HDR && rxbuf[0] == 'I' && rxbuf[1] == 'N')
            disk_request(sid, rxbuf, n);
        else if (verbose > 1)
            nlog("node %d: unknown packet, %u bytes\n", sid, n);
    }
}
