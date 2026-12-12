/*
 * apb - send an all-points bulletin to every screen on the network, as the
 * ICON's QNX did:
 *
 *   apb Remember to back up your disks today
 *
 * Everyone who is logged in sees it the next time they press Enter at the
 * shell:
 *
 *   ** APB (14:05): Remember to back up your disks today **
 *
 * At most 63 characters. A new bulletin replaces one that has not been shown
 * yet. On a workstation it goes to the fileserver's netbootd; on the
 * fileserver (or a machine on its own) it is written to /var/apb directly.
 */
#include <stdio.h>
#include <time.h>
#include "iconnet.h"

int main(int argc, char **argv)
{
    struct net_req r;
    struct apb b;
    struct tm *tm;
    time_t now;
    int i, n = 0, fd, st;

    if (argc < 2) {
        fprintf(stderr, "use: apb message\n");
        return 1;
    }
    memset(&b, 0, sizeof(b));
    for (i = 1; i < argc; i++) {
        int len = strlen(argv[i]);
        if (n + len + (i > 1) > APB_MAX) {
            fprintf(stderr, "APB: Message is too long.\n");
            return 1;
        }
        if (i > 1)
            b.text[n++] = ' ';
        memcpy(b.text + n, argv[i], len);
        n += len;
    }

    st = net_msg(&r, MSG_SEND, 0, b.text, n + 1);
    if (st == 0)
        return 0;
    if (st > 0) {
        fprintf(stderr, "apb: the fileserver did not take it (%02x)\n", st);
        return 1;
    }

    /* the fileserver itself */
    fd = open(APB_FILE, O_RDONLY);
    if (fd >= 0) {
        struct apb old;
        if (read(fd, &old, sizeof(old)) == sizeof(old))
            b.serial = old.serial;
        close(fd);
    }
    if (++b.serial == 0)
        b.serial = 1;
    now = time(NULL);
    tm = localtime(&now);
    b.hour = tm->tm_hour;
    b.min = tm->tm_min;
    fd = open(APB_FILE, O_WRONLY | O_CREAT, 0666);  /* anyone may send one */
    if (fd < 0 || write(fd, &b, sizeof(b)) != sizeof(b) || close(fd) < 0) {
        perror("apb: " APB_FILE);
        return 1;
    }
    return 0;
}
