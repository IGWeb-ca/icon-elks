/*
 * who - who is logged in, as on the ICON's QNX:
 *
 *   who          the users of this machine
 *   who net      the users of the whole network
 *   who 21       the users of node 21
 *   who am i     you
 *
 * An A in the Flags column means an all-points bulletin (apb) is waiting to
 * be shown to that user: they see it when they next press Enter at the shell.
 * Only login shells are listed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <time.h>
#include "iconnet.h"

#define MAXLINES 80
static struct who_line lines[MAXLINES];
static int nlines;
static int mynode;

/* From the fileserver's netbootd: returns 0 if this is not a workstation */
static int from_net(void)
{
    static struct net_req r;
    unsigned idx = 0;
    int st, n, i;

    for (;;) {
        st = net_msg(&r, MSG_WHO, idx, 0, 0);
        if (st < 0)
            return 0;
        if (st > 0) {
            fprintf(stderr, "who: the fileserver did not answer (%02x)\n", st);
            exit(1);
        }
        mynode = r.p[5];
        n = r.p[6];
        for (i = 0; i < n && nlines < MAXLINES; i++)
            memcpy(&lines[nlines++], r.p + NET_HDR + i * WHO_LEN, WHO_LEN);
        idx += n;
        if (!r.p[7] || !n)
            return 1;
    }
}

/* From the files in /var/who: on the fileserver, or a machine on its own */
static void from_files(void)
{
    struct apb b;
    struct who_ent e;
    struct dirent *d;
    char path[40], *dot;
    DIR *dir;
    int fd;

    mynode = 1;
    fd = open(NODE_FILE, O_RDONLY);
    if (fd >= 0) {
        if (read(fd, path, 4) > 0)
            mynode = atoi(path);
        close(fd);
    }
    b.serial = 0;
    fd = open(APB_FILE, O_RDONLY);
    if (fd >= 0) {
        read(fd, &b, sizeof(b));
        close(fd);
    }
    dir = opendir(WHO_DIR);
    if (!dir)
        return;
    while ((d = readdir(dir)) != NULL && nlines < MAXLINES) {
        dot = strchr(d->d_name, '.');
        if (!dot || dot == d->d_name || strlen(dot + 1) > 7)
            continue;
        sprintf(path, WHO_DIR "/%s", d->d_name);
        fd = open(path, O_RDONLY);
        if (fd < 0)
            continue;
        if (read(fd, &e, sizeof(e)) == sizeof(e)) {
            struct who_line *l = &lines[nlines++];
            memset(l, 0, sizeof(*l));
            l->node = atoi(d->d_name);
            if (!l->node)
                l->node = mynode;
            l->waiting = (b.serial && e.seen != b.serial) || e.note[0].text[0];
            strcpy(l->tty, dot + 1);
            memcpy(l->user, e.user, sizeof(l->user) - 1);
            l->since = e.since;
        }
        close(fd);
    }
    closedir(dir);
}

static int by_node(const void *a, const void *b)
{
    const struct who_line *x = a, *y = b;

    if (x->node != y->node)
        return x->node - y->node;
    return strcmp(x->tty, y->tty);
}

static void show(struct who_line *l)
{
    static char mon[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    time_t t = l->since;
    struct tm *tm = localtime(&t);
    int h = tm->tm_hour % 12;

    printf("%4d  %-9s %-7s %.3s-%-2d %2d:%02d %s   %c\n", l->node, l->user, l->tty,
           mon + tm->tm_mon * 3, tm->tm_mday, h ? h : 12, tm->tm_min,
           tm->tm_hour < 12 ? "am" : "pm", l->waiting ? 'A' : '-');
}

int main(int argc, char **argv)
{
    int node = -1, me = 0, i, shown = 0;
    char *tty = NULL;

    if (argc == 2 && !strcmp(argv[1], "net"))
        node = 0;
    else if (argc == 2 && argv[1][0] >= '0' && argv[1][0] <= '9')
        node = atoi(argv[1]);
    else if (argc == 3 && !strcmp(argv[1], "am") && (argv[2][0] | 0x20) == 'i')
        me = 1;
    else if (argc != 1) {
        fprintf(stderr, "use: who [net | am i | node]\n");
        return 1;
    }
    if (!from_net())
        from_files();
    if (node < 0)
        node = mynode;
    if (me) {
        tty = ttyname(0);
        if (tty && strrchr(tty, '/'))
            tty = strrchr(tty, '/') + 1;
        node = mynode;
    }
    qsort(lines, nlines, sizeof(lines[0]), by_node);
    for (i = 0; i < nlines; i++) {
        if (node && lines[i].node != node)
            continue;
        if (me && (!tty || strcmp(lines[i].tty, tty)))
            continue;
        if (!shown++)
            printf("Node  User      TTY     Sign-On-Time    Flags\n");
        show(&lines[i]);
    }
    if (me && !shown) {
        char *u = getenv("USER");
        printf("%s on %s, node %d\n", u ? u : "?", tty ? tty : "?", mynode);
    }
    return 0;
}
