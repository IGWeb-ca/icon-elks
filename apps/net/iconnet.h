/*
 * iconnet.h - messages between the machines of an ICON network, as the
 * ICON's QNX had them: all-points bulletins (apb) and who is logged in where
 * (who net). See README.md here.
 *
 * Used by apb, who, netbootd and ELKS's shell (ash, see iconapb.c there).
 *
 * The fileserver keeps it all in files:
 *   /var/apb               the last APB_KEPT bulletins, a struct apb each;
 *                          number n is entry n % APB_KEPT
 *   /var/who/<node>.<tty>  one for each login shell, a struct who_ent, with
 *                          the notes for it from apb -n or -u; node 0 is the
 *                          fileserver itself
 *   /var/who/node          the fileserver's ICONNET node number, as text
 *                          (netbootd learns it from the packets it gets)
 * A workstation asks the fileserver's netbootd instead, with the MSG request
 * (os/netboot/PROTOCOL.md), through /dev/iconnet.
 */
#ifndef ICONNET_H
#define ICONNET_H

#include <dirent.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define ICONNET_DEV "/dev/iconnet"
#define ICONNET_REQ 0x4E01      /* its ioctl: one request, struct net_req */
#define APB_FILE    "/var/apb"
#define WHO_DIR     "/var/who"
#define NODE_FILE   "/var/who/node"
#define APB_MAX     63          /* characters in a bulletin, as on QNX */
#define APB_KEPT    8           /* bulletins kept, for those who haven't seen them yet */
#define APB_NOTES   3           /* messages kept for a login until it is shown them */

/* The request: 12-byte header, then data (PROTOCOL.md) */
#define NET_HDR     12
#define NET_MSG     6           /* op */
enum { MSG_CHECK, MSG_SEND, MSG_LOGIN, MSG_LOGOUT, MSG_WHO };

struct net_req {
    unsigned len;               /* bytes of p to send: NET_HDR + data */
    unsigned char p[NET_HDR + 256];     /* the request; then the reply */
};

/* one entry of /var/apb */
struct apb {
    unsigned serial;            /* 1, 2, ... (0: none yet) */
    unsigned char hour, min;    /* when it was sent */
    char text[APB_MAX + 1];
};

/* A message for one node or user (apb -n, apb -u), kept in their who_ent */
struct apb_note {
    unsigned char hour, min;    /* when it was sent */
    unsigned char node;         /* the sender's node */
    char from[10];              /* the sender's user name */
    char text[APB_MAX + 1];     /* "": none */
};

/* /var/who/<node>.<tty> */
struct who_ent {
    char user[10];
    unsigned long since;        /* time() of the login */
    unsigned seen;              /* the last bulletin shown to it */
    struct apb_note note[APB_NOTES];    /* waiting to be shown, oldest first */
};

/* One line of a WHO reply */
#define WHO_LEN     24
struct who_line {
    unsigned char node;
    unsigned char waiting;      /* 1: a bulletin or a note is waiting for this user */
    char tty[8];
    char user[10];
    unsigned long since;
};

/*
 * Send a MSG request with sub-request sub, the 16-bit arg at offset 6 and
 * dlen data bytes. Returns netbootd's status (0 = ok, 0FFh = no answer), or
 * -1 if this machine has no line to a fileserver: then it is the fileserver,
 * or a machine on its own, and the files above are its own. The reply is in
 * r->p: offset 5 is the asking workstation's node.
 */
static int __attribute__((unused))
net_msg(struct net_req *r, int sub, unsigned arg, const void *data, unsigned dlen)
{
    int fd, st;

    fd = open(ICONNET_DEV, O_RDWR);
    if (fd < 0)
        return -1;
    memset(r->p, 0, NET_HDR);
    r->p[2] = NET_MSG;
    r->p[5] = sub;
    r->p[6] = arg;
    r->p[7] = arg >> 8;
    if (dlen)
        memcpy(r->p + NET_HDR, data, dlen);
    r->len = NET_HDR + dlen;
    st = ioctl(fd, ICONNET_REQ, r);
    close(fd);
    return st < 0 ? -1 : st;
}

#define NET_U16(p)  ((p)[0] | (p)[1] << 8)

/*
 * The first bulletin after number seen that is still kept, into *b; b->serial
 * is 0 if there is none. Returns the number of the newest one (0: none yet).
 * Someone who has seen a later number than there is (/var/apb is a new one)
 * gets the newest.
 */
static unsigned __attribute__((unused))
apb_next(struct apb *b, unsigned seen)
{
    struct apb a;
    unsigned newest = 0;
    int d, best, fd = open(APB_FILE, O_RDONLY);

    b->serial = 0;
    if (fd < 0)
        return 0;
    for (;;) {
        best = 0;
        while (read(fd, &a, sizeof(a)) == sizeof(a)) {
            if (!a.serial)
                continue;
            if (!newest || (int)(a.serial - newest) > 0)
                newest = a.serial;
            d = a.serial - seen;
            if (d > 0 && (!best || d < best)) {
                best = d;
                *b = a;
            }
        }
        if (best || newest == seen || !newest)
            break;
        seen = newest - 1;
        lseek(fd, 0L, SEEK_SET);
    }
    close(fd);
    return newest;
}

/* Number bulletin *b and keep it, in place of the oldest. Returns 0 if it can't. */
static int __attribute__((unused))
apb_add(struct apb *b)
{
    struct apb old;
    int fd, ok;

    b->serial = apb_next(&old, 0) + 1;
    if (b->serial == 0)
        b->serial = 1;
    fd = open(APB_FILE, O_WRONLY | O_CREAT, 0666);  /* anyone may send one */
    if (fd < 0)
        return 0;
    ok = lseek(fd, (long)(b->serial % APB_KEPT) * sizeof(*b), SEEK_SET) >= 0
         && write(fd, b, sizeof(*b)) == sizeof(*b);
    return close(fd) == 0 && ok;
}

/* Move the oldest note of w to *n. Returns 0 if there is none. */
static int __attribute__((unused))
apb_take(struct who_ent *w, struct apb_note *n)
{
    if (!w->note[0].text[0])
        return 0;
    *n = w->note[0];
    memmove(w->note, w->note + 1, sizeof(w->note) - sizeof(w->note[0]));
    memset(&w->note[APB_NOTES - 1], 0, sizeof(w->note[0]));
    return 1;
}

/*
 * Leave note n for the login shells in /var/who of user (any user if "") on
 * node (any node if -1; 0 is the fileserver). Returns how many got it. Each
 * keeps the last APB_NOTES it has not been shown. Used by netbootd, and by apb
 * on the fileserver.
 */
static int __attribute__((unused))
apb_deliver(const struct apb_note *n, int node, const char *user)
{
    struct who_ent w;
    struct dirent *d;
    char path[32], *dot;
    DIR *dir = opendir(WHO_DIR);
    int fd, i, got = 0;

    while (dir && (d = readdir(dir)) != NULL) {
        dot = strchr(d->d_name, '.');
        if (!dot || dot == d->d_name || strlen(d->d_name) > 20)
            continue;
        if (node >= 0 && atoi(d->d_name) != node)
            continue;
        strcpy(path, WHO_DIR "/");
        strcat(path, d->d_name);
        fd = open(path, O_RDWR);
        if (fd < 0)
            continue;
        if (read(fd, &w, sizeof(w)) == sizeof(w)
            && (!*user || !strncmp(w.user, user, sizeof(w.user) - 1))) {
            struct apb_note old;

            if (w.note[APB_NOTES - 1].text[0])
                apb_take(&w, &old);     /* full: the oldest goes */
            for (i = 0; w.note[i].text[0]; i++)
                ;
            w.note[i] = *n;
            if (lseek(fd, 0L, SEEK_SET) == 0 && write(fd, &w, sizeof(w)) == sizeof(w))
                got++;
        }
        close(fd);
    }
    if (dir)
        closedir(dir);
    return got;
}

#endif
