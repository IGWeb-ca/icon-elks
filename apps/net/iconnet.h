/*
 * iconnet.h - messages between the machines of an ICON network, as the
 * ICON's QNX had them: all-points bulletins (apb) and who is logged in where
 * (who net). See README.md here.
 *
 * Used by apb, who, netbootd and ELKS's shell (ash, see iconapb.c there).
 *
 * The fileserver keeps it all in files:
 *   /var/apb               the latest bulletin, a struct apb
 *   /var/who/<node>.<tty>  one for each login shell, a struct who_ent; node
 *                          0 is the fileserver itself
 *   /var/who/node          the fileserver's ICONNET node number, as text
 *                          (netbootd learns it from the packets it gets)
 * A workstation asks the fileserver's netbootd instead, with the MSG request
 * (os/netboot/PROTOCOL.md), through /dev/iconnet.
 */
#ifndef ICONNET_H
#define ICONNET_H

#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define ICONNET_DEV "/dev/iconnet"
#define ICONNET_REQ 0x4E01      /* its ioctl: one request, struct net_req */
#define APB_FILE    "/var/apb"
#define WHO_DIR     "/var/who"
#define NODE_FILE   "/var/who/node"
#define APB_MAX     63          /* characters in a bulletin, as on QNX */

/* The request: 12-byte header, then data (PROTOCOL.md) */
#define NET_HDR     12
#define NET_MSG     6           /* op */
enum { MSG_CHECK, MSG_SEND, MSG_LOGIN, MSG_LOGOUT, MSG_WHO };

struct net_req {
    unsigned len;               /* bytes of p to send: NET_HDR + data */
    unsigned char p[NET_HDR + 256];     /* the request; then the reply */
};

/* /var/apb */
struct apb {
    unsigned serial;            /* 1, 2, ... (0: none yet) */
    unsigned char hour, min;    /* when it was sent */
    char text[APB_MAX + 1];
};

/* /var/who/<node>.<tty> */
struct who_ent {
    char user[10];
    unsigned long since;        /* time() of the login */
    unsigned seen;              /* the last bulletin shown to it */
};

/* One line of a WHO reply */
#define WHO_LEN     24
struct who_line {
    unsigned char node;
    unsigned char waiting;      /* 1: a bulletin is waiting for this user */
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

#endif
