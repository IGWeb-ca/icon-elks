/*
 * apb - send an all-points bulletin to every screen on the network, as the
 * ICON's QNX did, or a message to one node or one user:
 *
 *   apb Remember to back up your disks today
 *   apb -n 17 Your printout is ready
 *   apb -u rob Lunch?
 *   apb -n 17 -u rob Lunch?
 *
 * Everyone it is for sees it the next time they press Enter at the shell:
 *
 *   ** APB (14:05): Remember to back up your disks today **
 *   ** APB from root on node 16 (14:07): Lunch? **
 *
 * At most 63 characters. A new bulletin replaces one that has not been shown
 * yet; the last three messages for one person wait for them. `who net` shows
 * who is logged in on which node. On a workstation it goes to the
 * fileserver's netbootd; on the fileserver (or a machine on its own) apb
 * writes the files in /var itself (iconnet.h).
 */
#include <stdio.h>
#include <time.h>
#include "iconnet.h"

static int usage(void)
{
    fprintf(stderr, "use: apb [-n node] [-u user] message\n");
    return 1;
}

int main(int argc, char **argv)
{
    static struct net_req r;
    struct apb b;
    struct apb_note note;
    struct tm *tm;
    time_t now;
    char data[APB_MAX + 1 + 2 * 10], *user = "", *me = getenv("USER"), *p;
    int i, n = 0, fd, st, node = 0, self = 0;

    for (i = 1; i < argc - 1 && argv[i][0] == '-'; i += 2) {
        if (!strcmp(argv[i], "-n")) {
            node = atoi(argv[i + 1]);
            if (node < 1 || node > 255) {
                fprintf(stderr, "apb: nodes are 1 to 255 (see who net)\n");
                return 1;
            }
        } else if (!strcmp(argv[i], "-u")) {
            user = argv[i + 1];
            if (strlen(user) > 9)
                user[9] = 0;
        } else
            return usage();
    }
    if (i >= argc)
        return usage();
    memset(&b, 0, sizeof(b));
    for (st = i; i < argc; i++) {
        int len = strlen(argv[i]);
        if (n + len + (i > st) > APB_MAX) {
            fprintf(stderr, "APB: Message is too long.\n");
            return 1;
        }
        if (i > st)
            b.text[n++] = ' ';
        memcpy(b.text + n, argv[i], len);
        n += len;
    }
    if (!me || !*me)
        me = "?";

    /* to netbootd: the text, the user it is for and who sends it, each ended by a 0 */
    p = data;
    strcpy(p, b.text);
    p += strlen(p) + 1;
    strcpy(p, user);
    p += strlen(p) + 1;
    strncpy(p, me, 9);
    p[9] = 0;
    p += strlen(p) + 1;
    st = net_msg(&r, MSG_SEND, node, data, p - data);
    if (st == 0)
        return 0;
    if (st == 2)
        goto nobody;
    if (st > 0) {
        fprintf(stderr, "apb: the fileserver did not take it (%02x)\n", st);
        return 1;
    }

    /* the fileserver itself */
    now = time(NULL);
    tm = localtime(&now);
    if (node || *user) {
        fd = open(NODE_FILE, O_RDONLY);
        if (fd >= 0) {
            char num[8];
            memset(num, 0, sizeof(num));
            if (read(fd, num, sizeof(num) - 1) > 0)
                self = atoi(num);
            close(fd);
        }
        memset(&note, 0, sizeof(note));
        note.hour = tm->tm_hour;
        note.min = tm->tm_min;
        note.node = self;
        strncpy(note.from, me, sizeof(note.from) - 1);
        strcpy(note.text, b.text);
        if (apb_deliver(&note, !node ? -1 : node == self ? 0 : node, user))
            return 0;
        goto nobody;
    }
    fd = open(APB_FILE, O_RDONLY);
    if (fd >= 0) {
        struct apb old;
        if (read(fd, &old, sizeof(old)) == sizeof(old))
            b.serial = old.serial;
        close(fd);
    }
    if (++b.serial == 0)
        b.serial = 1;
    b.hour = tm->tm_hour;
    b.min = tm->tm_min;
    fd = open(APB_FILE, O_WRONLY | O_CREAT, 0666);  /* anyone may send one */
    if (fd < 0 || write(fd, &b, sizeof(b)) != sizeof(b) || close(fd) < 0) {
        perror("apb: " APB_FILE);
        return 1;
    }
    return 0;

nobody:
    if (*user && node)
        fprintf(stderr, "apb: %s is not logged in on node %d\n", user, node);
    else if (*user)
        fprintf(stderr, "apb: %s is not logged in\n", user);
    else
        fprintf(stderr, "apb: nobody is logged in on node %d\n", node);
    return 1;
}
